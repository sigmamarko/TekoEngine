// TekoEngine - move generation, make/unmake and FEN tests.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include "movegen.h"
#include "position.h"
#include "test.h"

using namespace teko;

namespace {

struct PerftCase {
    const char* fen;
    int depth;
    uint64_t nodes;
};

// Standard positions from the Chess Programming Wiki plus Martin Sedlak's
// collection of tricky cases (en passant pins, castling through check,
// promotions out of check, stalemates).
const PerftCase FastCases[] = {
    {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 4, 197281},
    {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 3, 97862},
    {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
    {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
    {"r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1", 4, 422333},
    {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 3, 62379},
    {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 3, 89890},
    {"3k4/3p4/8/K1P4r/8/8/8/8 b - - 0 1", 6, 1134888},
    {"8/8/4k3/8/2p5/8/B2P2K1/8 w - - 0 1", 6, 1015133},
    {"8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1", 6, 1440467},
    {"5k2/8/8/8/8/8/8/4K2R w K - 0 1", 6, 661072},
    {"3k4/8/8/8/8/8/8/R3K3 w Q - 0 1", 6, 803711},
    {"r3k2r/1b4bq/8/8/8/8/7B/R3K2R w KQkq - 0 1", 4, 1274206},
    {"r3k2r/8/3Q4/8/8/5q2/8/R3K2R b KQkq - 0 1", 4, 1720476},
    {"2K2r2/4P3/8/8/8/8/8/3k4 w - - 0 1", 6, 3821001},
    {"8/8/1P2K3/8/2n5/1q6/8/5k2 b - - 0 1", 5, 1004658},
    {"4k3/1P6/8/8/8/8/K7/8 w - - 0 1", 6, 217342},
    {"8/P1k5/K7/8/8/8/8/8 w - - 0 1", 6, 92683},
    {"K1k5/8/P7/8/8/8/8/8 w - - 0 1", 6, 2217},
    {"8/k1P5/8/1K6/8/8/8/8 w - - 0 1", 7, 567584},
    {"8/8/2k5/5q2/5n2/8/5K2/8 b - - 0 1", 4, 23527},
};

const PerftCase SlowCases[] = {
    {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 6, 119060324},
    {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 5, 193690690},
    {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 6, 11030083},
    {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 5, 15833292},
    {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 5, 89941194},
    {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 5, 164075551},
};

void run_cases(const PerftCase* begin, const PerftCase* end) {
    for (const PerftCase* c = begin; c != end; ++c) {
        Position pos;
        CHECK(pos.set(c->fen));
        std::string before = pos.fen();
        uint64_t n = perft(pos, c->depth);
        CHECK_MSG(n == c->nodes, c->fen << " depth " << c->depth << ": got " << n << " expected " << c->nodes);
        CHECK_EQ(pos.fen(), before);
    }
}

// Walks the tree and checks that every incremental key/score matches a full
// recomputation, and that make/unmake restores the position exactly.
void verify_tree(Position& pos, int depth, int& checked) {
    std::string why;
    if (!pos.pos_is_ok(&why)) {
        CHECK_MSG(false, "inconsistent position " << pos.fen() << ": " << why);
        return;
    }
    ++checked;
    if (depth == 0) return;
    for (const auto& em : MoveList<LEGAL>(pos)) {
        std::string before = pos.fen();
        Key keyBefore = pos.key();
        CHECK(pos.pseudo_legal(em.move));
        CHECK(pos.legal(em.move));
        bool gc = pos.gives_check(em.move);
        pos.do_move(em.move);
        CHECK_EQ(gc, pos.in_check());
        verify_tree(pos, depth - 1, checked);
        pos.undo_move(em.move);
        CHECK_EQ(pos.fen(), before);
        CHECK_EQ(pos.key(), keyBefore);
    }
}

}  // namespace

TEST(perft_standard_and_tricky_positions) {
    run_cases(std::begin(FastCases), std::end(FastCases));
}

SLOW_TEST(perft_deep) {
    run_cases(std::begin(SlowCases), std::end(SlowCases));
}

TEST(fen_round_trip) {
    const char* fens[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        "8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 0 1",
    };
    for (const char* f : fens) {
        Position pos;
        CHECK(pos.set(f));
        CHECK_EQ(pos.fen(), std::string(f));
    }
}

TEST(fen_rejects_garbage_and_illegal_ep) {
    Position pos;
    CHECK(!pos.set("not a fen"));
    CHECK(!pos.set("8/8/8/8/8/8/8/8 w - - 0 1"));     // no kings
    CHECK(!pos.set("k7/8/8/8/8/8/8/K6r b - - 0 1"));  // side not to move in check
    // An en passant square without a capturing pawn is dropped.
    CHECK(pos.set("rnbqkbnr/ppp1pppp/8/3p4/8/8/PPPPPPPP/RNBQKBNR w KQkq d6 0 2"));
    CHECK(pos.ep_square() == SQ_NONE);
}

TEST(incremental_state_is_consistent) {
    const char* fens[] = {
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    };
    for (const char* f : fens) {
        Position pos;
        pos.set(f);
        int checked = 0;
        verify_tree(pos, 3, checked);
        CHECK(checked > 1000);
    }
}

TEST(repetition_and_fifty_move_draws) {
    Position pos;
    pos.set("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    const char* moves[] = {"g1f3", "g8f6", "f3g1", "f6g8"};
    for (const char* m : moves) pos.do_move(uci_to_move(pos, m));
    // Second occurrence of the start position: a draw inside the search tree
    // (ply 5 > distance 4) but not yet a draw counted from the root (ply 1).
    CHECK(pos.is_draw(5));
    CHECK(!pos.is_draw(1));
    for (const char* m : moves) pos.do_move(uci_to_move(pos, m));
    CHECK(pos.is_draw(1));  // third occurrence

    Position p2;
    p2.set("8/8/8/4k3/8/8/4K3/4R3 w - - 99 80");
    CHECK(!p2.is_draw(1));
    p2.do_move(uci_to_move(p2, "e1d1"));
    CHECK(p2.is_draw(1));
}

TEST(insufficient_material) {
    Position pos;
    pos.set("8/8/4k3/8/8/4K3/8/8 w - - 0 1");
    CHECK(pos.is_insufficient_material());
    pos.set("8/8/4k3/8/8/4KN2/8/8 w - - 0 1");
    CHECK(pos.is_insufficient_material());
    pos.set("8/8/4kb2/8/8/4B3/4K3/8 w - - 0 1");  // f6 and e3: both dark squares
    CHECK(pos.is_insufficient_material());
    pos.set("8/8/4k1b1/8/8/4B3/4K3/8 w - - 0 1");  // g6 light, e3 dark: mate is possible
    CHECK(!pos.is_insufficient_material());
    pos.set("8/8/4k3/8/8/4KNN1/8/8 w - - 0 1");
    CHECK(!pos.is_insufficient_material());
}

TEST(see_values) {
    struct SeeCase {
        const char* fen;
        const char* move;
        Value threshold;
        bool expected;
    };
    const SeeCase cases[] = {
        // Pawn takes undefended knight: wins a knight
        {"4k3/8/8/3n4/4P3/8/8/4K3 w - - 0 1", "e4d5", KnightValue, true},
        {"4k3/8/8/3n4/4P3/8/8/4K3 w - - 0 1", "e4d5", KnightValue + 1, false},
        // Queen takes pawn defended by pawn: loses the queen for a pawn
        {"4k3/8/2p5/3p4/8/8/3Q4/4K3 w - - 0 1", "d2d5", 0, false},
        {"4k3/8/2p5/3p4/8/8/3Q4/4K3 w - - 0 1", "d2d5", PawnValue - QueenValue, true},
        // Rook takes a defended rook with a second rook behind (x-ray): wins a rook
        {"3rk3/8/8/3r4/8/8/3R4/3RK3 w - - 0 1", "d2d5", RookValue, true},
        {"3rk3/8/8/3r4/8/8/3R4/3RK3 w - - 0 1", "d2d5", RookValue + 1, false},
        // Without the second rook it is an even trade
        {"3rk3/8/8/3r4/8/8/3R4/4K3 w - - 0 1", "d2d5", 0, true},
        {"3rk3/8/8/3r4/8/8/3R4/4K3 w - - 0 1", "d2d5", 1, false},
        // Quiet move to an attacked square
        {"4k3/8/8/8/2p5/8/3N4/4K3 w - - 0 1", "d2b3", 0, false},
    };
    for (const auto& c : cases) {
        Position pos;
        pos.set(c.fen);
        Move m = uci_to_move(pos, c.move);
        CHECK_MSG(m != MOVE_NONE, c.fen << " " << c.move);
        if (m != MOVE_NONE) CHECK_MSG(pos.see_ge(m, c.threshold) == c.expected, c.fen << " " << c.move << " >= " << c.threshold);
    }
}
