// TekoEngine - book.cpp
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include "book.h"

#include <fstream>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <vector>

#include "book_data.h"
#include "misc.h"
#include "movegen.h"

namespace teko {
namespace Book {

namespace {

struct Entry {
    Move move;
    int weight;
};

std::unordered_map<Key, std::vector<Entry>> Table;
std::mutex BookMutex;
PRNG Rng(uint64_t(now()) ^ 0x2545F4914F6CDD1DULL);

const char* StartFEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

}  // namespace

void clear() {
    std::lock_guard<std::mutex> lk(BookMutex);
    Table.clear();
}

size_t size() {
    std::lock_guard<std::mutex> lk(BookMutex);
    return Table.size();
}

size_t load_text(const std::string& text, std::string* errors) {
    std::lock_guard<std::mutex> lk(BookMutex);
    Table.clear();
    std::istringstream in(text);
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ls(line);
        std::string sides;
        int weight = 1;
        ls >> sides >> weight;
        bool white = sides.find('W') != std::string::npos || sides == "*";
        bool black = sides.find('B') != std::string::npos || sides == "*";
        Position pos;
        pos.set(StartFEN);
        std::string tok;
        while (ls >> tok) {
            Move m = uci_to_move(pos, tok);
            if (m == MOVE_NONE) {
                if (errors) *errors += "line " + std::to_string(lineNo) + ": illegal move " + tok + "\n";
                break;
            }
            bool ours = pos.side_to_move() == WHITE ? white : black;
            if (ours) {
                auto& v = Table[pos.key()];
                bool found = false;
                for (auto& e : v)
                    if (e.move == m) {
                        e.weight += weight;
                        found = true;
                    }
                if (!found) v.push_back({m, weight});
            }
            pos.do_move(m);
        }
    }
    return Table.size();
}

size_t load_file(const std::string& path) {
    std::ifstream f(path);
    if (!f) return 0;
    std::stringstream ss;
    ss << f.rdbuf();
    return load_text(ss.str());
}

void load_builtin() { load_text(EmbeddedBook); }

Move probe(const Position& pos) {
    std::lock_guard<std::mutex> lk(BookMutex);
    auto it = Table.find(pos.key());
    if (it == Table.end()) return MOVE_NONE;
    int total = 0;
    for (const auto& e : it->second) total += e.weight;
    if (total <= 0) return MOVE_NONE;
    int pick = int(Rng.rand<uint64_t>() % uint64_t(total));
    for (const auto& e : it->second) {
        if (pick < e.weight) {
            // Paranoia: the stored move must be legal here
            if (MoveList<LEGAL>(pos).contains(e.move)) return e.move;
            return MOVE_NONE;
        }
        pick -= e.weight;
    }
    return MOVE_NONE;
}

std::vector<Move> moves(const Position& pos) {
    std::lock_guard<std::mutex> lk(BookMutex);
    std::vector<Move> out;
    auto it = Table.find(pos.key());
    if (it == Table.end()) return out;
    MoveList<LEGAL> legal(pos);
    for (const auto& e : it->second)
        if (legal.contains(e.move)) out.push_back(e.move);
    return out;
}

}  // namespace Book
}  // namespace teko
