// TekoEngine - browser entry point for the WebAssembly build (web/build.sh).
//
// The page keeps the game as a list of UCI moves and asks the engine about it
// through three functions that return JSON:
//   teko_state(moves)  legal moves (UCI + SAN), check, game status, move history in SAN
//   teko_think(moves, movetimeMs, depth, defensive)  the engine's move and its analysis
//   teko_new_game()    forget the hash table and histories
// The build is single-threaded (TEKO_SINGLE_THREAD): a search runs to the end
// inside teko_think, so the page calls it from a Web Worker.
#include <emscripten/emscripten.h>

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "defense.h"
#include "engine.h"
#include "misc.h"
#include "movegen.h"
#include "position.h"
#include "search.h"
#include "tt.h"

using namespace teko;

namespace {

const char* StartFEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
std::string Out;  // returned to JavaScript; valid until the next call

bool build_position(Position& pos, const char* moves) {
    pos.set(StartFEN);
    std::istringstream is(moves ? moves : "");
    std::string tok;
    while (is >> tok) {
        Move m = uci_to_move(pos, tok);
        if (m == MOVE_NONE) return false;
        pos.do_move(m);
    }
    return true;
}

// Standard algebraic notation of a legal move.
std::string to_san(Position& pos, Move m) {
    std::string s;
    Square from = from_sq(m), to = to_sq(m);
    PieceType pt = type_of(pos.moved_piece(m));
    if (type_of(m) == CASTLING)
        s = to > from ? "O-O" : "O-O-O";
    else {
        if (pt == PAWN) {
            if (pos.capture(m)) s += char('a' + file_of(from));
        } else {
            s += " PNBRQK"[pt];
            bool other = false, sameFile = false, sameRank = false;
            for (const auto& em : MoveList<LEGAL>(pos)) {
                Move o = em.move;
                if (o == m || to_sq(o) != to || type_of(o) == CASTLING || type_of(pos.moved_piece(o)) != pt) continue;
                other = true;
                sameFile |= file_of(from_sq(o)) == file_of(from);
                sameRank |= rank_of(from_sq(o)) == rank_of(from);
            }
            if (other) {
                if (!sameFile) s += char('a' + file_of(from));
                else if (!sameRank) s += char('1' + rank_of(from));
                else s += square_to_string(from);
            }
        }
        if (pos.capture(m)) s += 'x';
        s += square_to_string(to);
        if (type_of(m) == PROMOTION) {
            s += '=';
            s += " PNBRQK"[promotion_type(m)];
        }
    }
    pos.do_move(m);
    if (pos.checkers()) s += MoveList<LEGAL>(pos).size() ? "+" : "#";
    pos.undo_move(m);
    return s;
}

std::string game_status(const Position& pos, size_t legalMoves) {
    if (!legalMoves) return pos.checkers() ? "checkmate" : "stalemate";
    if (pos.is_threefold()) return "threefold";
    if (pos.rule50_count() >= 100) return "fifty";
    if (pos.is_insufficient_material()) return "material";
    return "playing";
}

std::string quoted(const std::string& s) { return "\"" + s + "\""; }

}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE const char* teko_init() {
    init_engine();
    TT.resize(32);
    Out = std::string(engine_name()) + " " + engine_version();
    return Out.c_str();
}

EMSCRIPTEN_KEEPALIVE void teko_new_game() {
    TT.clear();
    Threads.clear();
}

EMSCRIPTEN_KEEPALIVE const char* teko_state(const char* moves) {
    // Replay the game, recording each move in SAN
    Position pos;
    pos.set(StartFEN);
    std::vector<std::string> history;
    std::istringstream is(moves ? moves : "");
    std::string tok;
    while (is >> tok) {
        Move m = uci_to_move(pos, tok);
        if (m == MOVE_NONE) {
            Out = "{\"ok\":false,\"error\":\"illegal move " + tok + "\"}";
            return Out.c_str();
        }
        history.push_back(to_san(pos, m));
        pos.do_move(m);
    }

    MoveList<LEGAL> legal(pos);
    std::ostringstream os;
    os << "{\"ok\":true,\"fen\":" << quoted(pos.fen()) << ",\"turn\":\"" << (pos.side_to_move() == WHITE ? 'w' : 'b')
       << "\",\"check\":" << (pos.checkers() ? "true" : "false") << ",\"status\":" << quoted(game_status(pos, legal.size()))
       << ",\"legal\":[";
    bool first = true;
    for (const auto& em : legal) {
        os << (first ? "" : ",") << "{\"uci\":" << quoted(move_to_uci(em.move)) << ",\"san\":" << quoted(to_san(pos, em.move))
           << "}";
        first = false;
    }
    os << "],\"history\":[";
    for (size_t i = 0; i < history.size(); ++i) os << (i ? "," : "") << quoted(history[i]);
    os << "]}";
    Out = os.str();
    return Out.c_str();
}

EMSCRIPTEN_KEEPALIVE const char* teko_think(const char* moves, int movetimeMs, int depth, int defensive) {
    Position pos;
    if (!build_position(pos, moves) || !MoveList<LEGAL>(pos).size()) {
        Out = "{\"ok\":false}";
        return Out.c_str();
    }

    Defense = DefenseConfig{};
    Defense.enabled = defensive != 0;
    Threads.useBook = true;

    SearchLimits limits;
    limits.startTime = now();
    if (depth > 0) limits.depth = depth;
    else limits.movetime = std::max(50, movetimeMs);
    SearchResult r = Search::run(pos, limits);

    // Principal variation in SAN, stopping at the first move that is not legal
    std::vector<std::string> pv;
    Position line = pos;
    for (Move m : r.pv) {
        if (!is_ok(m) || !MoveList<LEGAL>(line).contains(m) || pv.size() >= 8) break;
        pv.push_back(to_san(line, m));
        line.do_move(m);
    }

    int mate = 0;
    Value v = r.score == VALUE_NONE || r.score == -VALUE_INFINITE ? VALUE_DRAW : r.score;
    if (std::abs(v) >= VALUE_MATE_IN_MAX_PLY && std::abs(v) <= VALUE_MATE)
        mate = v > 0 ? (VALUE_MATE - v + 1) / 2 : -(VALUE_MATE + v) / 2;
    bool book = r.depth == 0 && r.nodes == 0;

    std::ostringstream os;
    os << "{\"ok\":true,\"best\":" << quoted(move_to_uci(r.bestMove)) << ",\"san\":" << quoted(to_san(pos, r.bestMove))
       << ",\"score\":" << (mate ? 0 : v) << ",\"mate\":" << mate << ",\"depth\":" << r.depth << ",\"nodes\":" << r.nodes
       << ",\"book\":" << (book ? "true" : "false") << ",\"pv\":[";
    for (size_t i = 0; i < pv.size(); ++i) os << (i ? "," : "") << quoted(pv[i]);
    os << "]}";
    Out = os.str();
    return Out.c_str();
}

}  // extern "C"
