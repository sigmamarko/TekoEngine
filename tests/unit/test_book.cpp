// TekoEngine - opening book unit tests.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <vector>

#include "book.h"
#include "movegen.h"
#include "position.h"
#include "test.h"

using namespace teko;

namespace {
const char* StartFEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

bool has(const std::vector<Move>& v, const Position& pos, const char* uci) {
    Move m = uci_to_move(pos, uci);
    return m != MOVE_NONE && std::find(v.begin(), v.end(), m) != v.end();
}
}  // namespace

TEST(book_moves_lists_every_stored_move) {
    Book::clear();
    // W lines store only White's moves, B lines only Black's.
    Book::load_text("W 3 d2d4 d7d5 c2c4\nW 1 c2c4 e7e5\nB 2 e2e4 e7e5\nB 1 e2e4 c7c6\n");

    Position pos;
    pos.set(StartFEN);
    std::vector<Move> start = Book::moves(pos);
    CHECK(start.size() == 2);
    CHECK(has(start, pos, "d2d4"));
    CHECK(has(start, pos, "c2c4"));

    pos.do_move(uci_to_move(pos, "e2e4"));  // Black to move: both replies are stored
    std::vector<Move> replies = Book::moves(pos);
    CHECK(replies.size() == 2);
    CHECK(has(replies, pos, "e7e5"));
    CHECK(has(replies, pos, "c7c6"));

    Position other;  // not in the book
    other.set("rnbqkbnr/pppppppp/8/8/8/5P2/PPPPP1PP/RNBQKBNR b KQkq - 0 1");
    CHECK(Book::moves(other).empty());

    Book::clear();
    Book::load_builtin();
    pos.set(StartFEN);
    CHECK(!Book::moves(pos).empty());
}
