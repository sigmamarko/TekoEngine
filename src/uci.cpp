// TekoEngine - uci.cpp (phase 2 skeleton: position handling and perft)
#include "uci.h"

#include <iostream>
#include <sstream>
#include <string>

#include "misc.h"
#include "movegen.h"
#include "position.h"

namespace teko {

namespace {

const char* StartFEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

void cmd_position(Position& pos, std::istringstream& is) {
    std::string token, fen;
    is >> token;
    if (token == "startpos") {
        fen = StartFEN;
        is >> token;  // consume "moves" if present
    } else if (token == "fen") {
        while (is >> token && token != "moves") fen += token + " ";
    } else
        return;
    pos.set(fen);
    while (is >> token) {
        Move m = uci_to_move(pos, token);
        if (m == MOVE_NONE) break;
        pos.do_move(m);
    }
}

void cmd_perft(Position& pos, int depth) {
    TimePoint start = now();
    uint64_t total = 0;
    for (const auto& em : MoveList<LEGAL>(pos)) {
        uint64_t n = 1;
        if (depth > 1) {
            pos.do_move(em.move);
            n = perft(pos, depth - 1);
            pos.undo_move(em.move);
        }
        total += n;
        sync_println(move_to_uci(em.move) + ": " + std::to_string(n));
    }
    TimePoint elapsed = std::max<TimePoint>(1, now() - start);
    sync_println("\nNodes searched: " + std::to_string(total));
    sync_println("Time (ms): " + std::to_string(elapsed) + "  nps: " + std::to_string(total * 1000 / elapsed));
}

}  // namespace

void UCI::loop(int argc, char* argv[]) {
    Position pos;
    std::string line, token;
    std::string args;
    for (int i = 1; i < argc; ++i) args += std::string(argv[i]) + " ";

    do {
        if (argc == 1 && !std::getline(std::cin, line)) line = "quit";
        else if (argc > 1) line = args;
        std::istringstream is(line);
        token.clear();
        is >> std::skipws >> token;

        if (token == "quit") break;
        else if (token == "uci") {
            sync_println(std::string("id name ") + engine_name() + " " + engine_version());
            sync_println("id author the TekoEngine authors");
            sync_println("uciok");
        } else if (token == "isready") sync_println("readyok");
        else if (token == "position") cmd_position(pos, is);
        else if (token == "d") sync_println(pos.pretty());
        else if (token == "moves") {
            std::string out = "moves";
            for (const auto& em : MoveList<LEGAL>(pos)) out += " " + move_to_uci(em.move);
            sync_println(out);
        }
        else if (token == "perft") {
            int depth = 1;
            is >> depth;
            cmd_perft(pos, depth);
        } else if (token == "go") {
            std::string sub;
            is >> sub;
            if (sub == "perft") {
                int depth = 1;
                is >> depth;
                cmd_perft(pos, depth);
            }
        } else if (!token.empty())
            sync_println("info string unknown command: " + token);
    } while (argc == 1);
}

}  // namespace teko
