// TekoEngine - browser entry point for the WebAssembly build (web/build.sh).
//
// The page keeps the game as a list of UCI moves and asks the engine about it
// through these functions, which return JSON:
//   teko_state(moves)  legal moves (UCI + SAN), check, game status, move history in SAN
//   teko_think(moves, movetimeMs, depth, defensive, elo)  the engine's move and its analysis;
//                      elo > 0 plays at that strength (the strength limit), 0 at full strength
//   teko_analyse(moves, nodes, lines)  a neutral, book-free analysis for the game review,
//                      with up to 5 best lines (MultiPV)
//   teko_new_game()    forget the hash table and histories
// The build is single-threaded (TEKO_SINGLE_THREAD): a search runs to the end
// inside teko_think, so the page calls it from a Web Worker.
#include <emscripten/emscripten.h>

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "book.h"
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

// JSON fields for a search result: the best move (UCI and SAN), the score for
// the side to move in centipawns (0 when `mate` is set), mate in moves
// (negative: being mated), depth and nodes.
std::string result_fields(Position& pos, const SearchResult& r) {
    int mate = 0;
    Value v = r.score == VALUE_NONE || r.score == -VALUE_INFINITE ? VALUE_DRAW : r.score;
    if (std::abs(v) >= VALUE_MATE_IN_MAX_PLY && std::abs(v) <= VALUE_MATE)
        mate = v > 0 ? (VALUE_MATE - v + 1) / 2 : -(VALUE_MATE + v) / 2;
    std::ostringstream os;
    os << "\"best\":" << quoted(move_to_uci(r.bestMove)) << ",\"san\":" << quoted(to_san(pos, r.bestMove))
       << ",\"score\":" << (mate ? 0 : v) << ",\"mate\":" << mate << ",\"depth\":" << r.depth << ",\"nodes\":" << r.nodes;
    return os.str();
}

// The principal variation in SAN as a JSON array, stopping at the first move
// that is not legal, at most 8 moves.
std::string pv_json(const Position& pos, const SearchResult& r) {
    std::ostringstream os;
    os << "[";
    Position line = pos;
    int n = 0;
    for (Move m : r.pv) {
        if (!is_ok(m) || !MoveList<LEGAL>(line).contains(m) || n >= 8) break;
        os << (n++ ? "," : "") << quoted(to_san(line, m));
        line.do_move(m);
    }
    os << "]";
    return os.str();
}

// One analysis line as JSON fields: its first move (UCI and SAN), its score for
// the side to move (0 when `mate` is set), mate in moves (negative: being
// mated), and the line in SAN and in UCI (at most 12 moves).
std::string line_fields(const Position& pos, Value score, const std::vector<Move>& pv) {
    int mate = 0;
    Value v = score == VALUE_NONE || score == -VALUE_INFINITE ? VALUE_DRAW : score;
    if (std::abs(v) >= VALUE_MATE_IN_MAX_PLY && std::abs(v) <= VALUE_MATE)
        mate = v > 0 ? (VALUE_MATE - v + 1) / 2 : -(VALUE_MATE + v) / 2;
    std::ostringstream san, uci;
    Position line = pos;
    int n = 0;
    for (Move m : pv) {
        if (!is_ok(m) || !MoveList<LEGAL>(line).contains(m) || n >= 12) break;
        san << (n ? "," : "") << quoted(to_san(line, m));
        uci << (n ? "," : "") << quoted(move_to_uci(m));
        line.do_move(m);
        ++n;
    }
    Position first = pos;
    std::ostringstream os;
    os << "\"best\":" << quoted(move_to_uci(pv[0])) << ",\"san\":" << quoted(to_san(first, pv[0]))
       << ",\"score\":" << (mate ? 0 : v) << ",\"mate\":" << mate << ",\"pv\":[" << san.str() << "],\"pvUci\":["
       << uci.str() << "]";
    return os.str();
}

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

EMSCRIPTEN_KEEPALIVE const char* teko_think(const char* moves, int movetimeMs, int depth, int defensive, int elo) {
    Position pos;
    if (!build_position(pos, moves) || !MoveList<LEGAL>(pos).size()) {
        Out = "{\"ok\":false}";
        return Out.c_str();
    }

    Defense = DefenseConfig{};
    Defense.enabled = defensive != 0;
    // A limited strength plays without the book: its calibration played without it.
    Threads.skill = elo > 0 ? Search::skill_for_elo(elo) : 100;
    Threads.useBook = Threads.skill == 100;
    Threads.multiPV = 1;

    SearchLimits limits;
    limits.startTime = now();
    if (depth > 0) limits.depth = depth;
    else limits.movetime = std::max(50, movetimeMs);
    SearchResult r = Search::run(pos, limits);
    bool book = r.depth == 0 && r.nodes == 0;

    std::ostringstream os;
    os << "{\"ok\":true," << result_fields(pos, r) << ",\"book\":" << (book ? "true" : "false")
       << ",\"pv\":" << pv_json(pos, r) << "}";
    Out = os.str();
    return Out.c_str();
}

// Analysis of one position for the game review. The search is neutral (the
// defensive layer is off, so the score is symmetric and draws count 0) and
// ignores the book; it stops after `nodes` nodes, so the same game gets the
// same review on any device once the hash table is cleared. Also reports the
// book moves stored for the position. A position without legal moves comes
// back with `terminal` set to "checkmate" or "stalemate" and no search.
EMSCRIPTEN_KEEPALIVE const char* teko_analyse(const char* moves, int nodes, int lines) {
    Position pos;
    if (!build_position(pos, moves)) {
        Out = "{\"ok\":false}";
        return Out.c_str();
    }
    MoveList<LEGAL> legal(pos);
    std::vector<Move> book = Book::moves(pos);

    std::ostringstream os;
    os << "{\"ok\":true,\"turn\":\"" << (pos.side_to_move() == WHITE ? 'w' : 'b') << "\",\"legal\":" << legal.size()
       << ",\"check\":" << (pos.checkers() ? "true" : "false") << ",\"inBook\":" << (book.empty() ? "false" : "true")
       << ",\"book\":[";
    for (size_t i = 0; i < book.size(); ++i) os << (i ? "," : "") << quoted(move_to_uci(book[i]));
    os << "]";
    if (!legal.size()) {
        os << ",\"terminal\":" << quoted(pos.checkers() ? "checkmate" : "stalemate") << "}";
        Out = os.str();
        return Out.c_str();
    }

    Defense = DefenseConfig{};
    Defense.enabled = false;
    Threads.useBook = false;
    Threads.skill = 100;
    Threads.multiPV = size_t(std::clamp(lines, 1, 5));
    SearchLimits limits;
    limits.startTime = now();
    limits.nodes = uint64_t(std::clamp(nodes, 1000, 5000000));
    SearchResult r = Search::run(pos, limits);
    const bool several = Threads.multiPV > 1;
    Threads.multiPV = 1;
    Threads.useBook = true;

    // With several lines, all of them come from the last full iteration, so
    // their scores compare; with one, the result is the search's own.
    std::vector<std::pair<Value, std::vector<Move>>> top;
    const auto& last = Threads.main()->lastLines;
    if (several && !last.empty())
        for (const RootMove& rm : last) top.emplace_back(rm.score, rm.pv);
    else
        top.emplace_back(r.score, r.pv.empty() ? std::vector<Move>{r.bestMove} : r.pv);

    os << ",\"terminal\":\"\",\"depth\":" << r.depth << ",\"nodes\":" << r.nodes << ","
       << line_fields(pos, top[0].first, top[0].second) << ",\"lines\":[";
    for (size_t i = 0; i < top.size(); ++i) os << (i ? "," : "") << "{" << line_fields(pos, top[i].first, top[i].second) << "}";
    os << "]}";
    Out = os.str();
    return Out.c_str();
}

}  // extern "C"
