// TekoEngine - evaluation and endgame knowledge tests.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include <string>

#include "defense.h"
#include "endgame.h"
#include "eval.h"
#include "movegen.h"
#include "position.h"
#include "test.h"

using namespace teko;

namespace {

// Colour-flipped FEN: mirror the board vertically and swap colours.
std::string mirror_fen(const std::string& fen) {
    std::string placement, side, castle, ep, rest;
    size_t p1 = fen.find(' ');
    placement = fen.substr(0, p1);
    size_t p2 = fen.find(' ', p1 + 1);
    side = fen.substr(p1 + 1, p2 - p1 - 1);
    size_t p3 = fen.find(' ', p2 + 1);
    castle = fen.substr(p2 + 1, p3 - p2 - 1);
    size_t p4 = fen.find(' ', p3 + 1);
    ep = fen.substr(p3 + 1, p4 == std::string::npos ? std::string::npos : p4 - p3 - 1);
    rest = p4 == std::string::npos ? "0 1" : fen.substr(p4 + 1);

    std::vector<std::string> ranks;
    size_t start = 0;
    for (size_t i = 0; i <= placement.size(); ++i)
        if (i == placement.size() || placement[i] == '/') {
            ranks.push_back(placement.substr(start, i - start));
            start = i + 1;
        }
    std::string out;
    for (int i = int(ranks.size()) - 1; i >= 0; --i) {
        for (char c : ranks[i]) out += std::isalpha(static_cast<unsigned char>(c)) ? char(c ^ 32) : c;
        if (i) out += '/';
    }
    std::string newCastle;
    for (char c : castle) newCastle += c == '-' ? c : char(c ^ 32);
    std::string order;
    for (char c : std::string("KQkq"))
        if (newCastle.find(c) != std::string::npos) order += c;
    if (order.empty()) order = "-";
    std::string newEp = ep;
    if (ep != "-") newEp[1] = ep[1] == '3' ? '6' : '3';
    return out + (side == "w" ? " b " : " w ") + order + " " + newEp + " " + rest;
}

const char* EvalFens[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "2r3k1/pp3ppp/2n5/3p4/3P4/2N2N2/PP3PPP/2R3K1 b - - 4 20",
    "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1",
    "8/8/4k3/8/3PK3/8/8/8 w - - 0 1",
    "4k3/8/8/8/8/8/8/4KBN1 w - - 0 1",
    "r1bq1rk1/ppp2ppp/2n2n2/3pp3/1bPP4/2N1PN2/PP1B1PPP/R2QKB1R w KQ - 0 7",
    "8/5pk1/6p1/2B5/8/1b4P1/5PK1/8 w - - 0 50",
};

}  // namespace

TEST(eval_is_colour_symmetric_without_defense) {
    DefenseConfig off;
    off.enabled = false;
    Eval::Evaluator ev;
    for (const char* f : EvalFens) {
        Position a, b;
        CHECK(a.set(f));
        std::string m = mirror_fen(f);
        CHECK_MSG(b.set(m), m);
        ev.configure(a.side_to_move(), off);
        Value va = ev.evaluate(a);
        ev.configure(b.side_to_move(), off);
        Value vb = ev.evaluate(b);
        CHECK_MSG(va == vb, f << " eval " << va << " vs mirrored " << vb);
    }
}

TEST(eval_trace_matches_evaluation) {
    // The traced evaluation (no caches) must equal the normal one with the
    // defensive layer off.
    DefenseConfig off;
    off.enabled = false;
    Eval::Evaluator ev;
    ev.configure(WHITE, off);
    for (const char* f : EvalFens) {
        Position pos;
        pos.set(f);
        Eval::Trace tr;
        Value traced = Eval::evaluate_trace(pos, tr);
        Value normal = ev.evaluate(pos);
        Value normalWhite = pos.side_to_move() == WHITE ? normal : -normal;
        CHECK_MSG(traced == normalWhite, f << " traced " << traced << " normal " << normalWhite);
    }
}

TEST(defensive_layer_pulls_drawish_positions_towards_draw_value) {
    // Opposite-coloured bishops with an extra pawn for white: drawish.
    Position pos;
    pos.set("8/5pk1/6p1/2B5/8/1b4P1/5PKP/8 w - - 0 50");
    DefenseConfig off;
    off.enabled = false;
    DefenseConfig on;  // defaults
    Eval::Evaluator ev;
    ev.configure(BLACK, off);
    Value neutral = ev.evaluate(pos);  // white to move, white better
    ev.configure(BLACK, on);           // engine plays black (the defender)
    Value defensive = ev.evaluate(pos);
    CHECK(ev.drawishness() > 40);
    // Seen from white's side the advantage shrinks towards -DrawValue.
    CHECK_MSG(defensive < neutral, "neutral " << neutral << " defensive " << defensive);
    CHECK(defensive > -on.drawValue - 50);
}

TEST(known_draws_score_as_draw_value) {
    DefenseConfig on;
    Eval::Evaluator ev;
    Position pos;
    // KNN v K and a wrong rook pawn: theoretical draws.
    const char* draws[] = {"8/8/4k3/8/8/2NNK3/8/8 w - - 0 1", "7k/8/6K1/7P/8/8/8/1B6 w - - 0 1"};
    for (const char* f : draws) {
        pos.set(f);
        ev.configure(WHITE, on);
        CHECK_MSG(ev.evaluate(pos) == on.drawValue, f << " got " << ev.evaluate(pos));
        ev.configure(BLACK, on);
        CHECK_MSG(ev.evaluate(pos) == -on.drawValue, f);
    }
}

TEST(kpk_bitbase_known_positions) {
    // White: Ke6, Pe5... standard cases (normalised: pawn on files A-D, white to move)
    // Opposition: white king in front of the pawn with the opposition wins.
    CHECK(Endgames::kpk_probe(SQ_D6, SQ_D5, SQ_D8, WHITE));
    // Black king in front of the pawn with the opposition: draw.
    CHECK(!Endgames::kpk_probe(SQ_D5, SQ_D4, SQ_D7, WHITE));
    // Rook pawn with the defending king in the corner: draw.
    CHECK(!Endgames::kpk_probe(SQ_B6, SQ_A6, SQ_A8, WHITE));
    // Pawn far ahead, black king out of the square: win.
    CHECK(Endgames::kpk_probe(SQ_H1, SQ_A5, SQ_H8, WHITE));
}

TEST(scale_factors_recognise_drawn_endings) {
    DefenseConfig off;
    off.enabled = false;
    Eval::Evaluator ev;
    ev.configure(WHITE, off);
    Position pos;
    // KBP v K with the wrong bishop and the king in the corner
    pos.set("7k/8/8/7P/8/8/8/3BK3 w - - 0 1");
    CHECK(std::abs(ev.evaluate(pos)) < 30);
    // Philidor position (third-rank defence)
    pos.set("4k3/8/r7/4P3/4K3/8/8/7R b - - 0 1");
    CHECK_MSG(std::abs(ev.evaluate(pos)) < 60, "philidor " << ev.evaluate(pos));
    // Same material without the defence is clearly better for white
    pos.set("8/8/8/4P3/r3K3/8/2k5/7R w - - 0 1");
    CHECK(ev.evaluate(pos) > 60);
}

#include <fstream>

#include "tb.h"

// Exhaustive comparison of the KPK bitbase with the Syzygy tables.
SLOW_TEST(kpk_bitbase_matches_syzygy) {
#ifdef TEKO_HAS_FATHOM
    std::string path = std::string(TEKO_SOURCE_DIR) + "/assets/syzygy";
    if (!std::ifstream(path + "/KPvK.rtbw")) {
        std::cout << "  (skipped: tablebases not downloaded)\n";
        return;
    }
    Tablebases::init(path);
    int checked = 0, mismatches = 0;
    for (Square wk = SQ_A1; wk <= SQ_H8; ++wk)
        for (Square bk = SQ_A1; bk <= SQ_H8; ++bk)
            for (File pf = FILE_A; pf <= FILE_D; ++pf)
                for (Rank pr = RANK_2; pr <= RANK_7; ++pr)
                    for (Color stm : {WHITE, BLACK}) {
                        Square ps = make_square(pf, pr);
                        if (wk == bk || wk == ps || bk == ps || distance(wk, bk) <= 1) continue;
                        char board[64];
                        for (char& c : board) c = 0;
                        board[wk] = 'K';
                        board[bk] = 'k';
                        board[ps] = 'P';
                        std::string fen;
                        for (int r = 7; r >= 0; --r) {
                            int empty = 0;
                            for (int f = 0; f < 8; ++f) {
                                char c = board[r * 8 + f];
                                if (!c) ++empty;
                                else {
                                    if (empty) fen += char('0' + empty);
                                    empty = 0;
                                    fen += c;
                                }
                            }
                            if (empty) fen += char('0' + empty);
                            if (r) fen += '/';
                        }
                        fen += stm == WHITE ? " w - - 0 1" : " b - - 0 1";
                        Position pos;
                        if (!pos.set(fen) || !MoveList<LEGAL>(pos).size()) continue;
                        Tablebases::WDLScore wdl;
                        if (!Tablebases::probe_wdl(pos, wdl)) continue;
                        bool tbWhiteWins = stm == WHITE ? wdl >= Tablebases::WDLCursedWin : wdl <= Tablebases::WDLBlessedLoss;
                        bool ours = Endgames::kpk_probe(wk, ps, bk, stm);
                        ++checked;
                        if (ours != tbWhiteWins && ++mismatches <= 5)
                            std::cout << "  mismatch " << fen << " bitbase " << ours << " tb " << tbWhiteWins << "\n";
                    }
    Tablebases::init("");
    CHECK(checked > 150000);
    CHECK_EQ(mismatches, 0);
#endif
}
