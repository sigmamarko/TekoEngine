// TekoEngine - endgame.cpp
//
// Knowledge of theoretical endgames matters a lot for a defensive engine: it
// tells the search which simplifications hold the draw (wrong rook pawn,
// opposite bishops, Philidor/third-rank defence, rook against minor piece)
// and which ones lose.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "endgame.h"

#include <bitset>
#include <unordered_map>
#include <vector>

#include "bitboard.h"
#include "movegen.h"

namespace teko {
namespace Endgames {

namespace {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
inline int edge_distance(int x) { return std::min(x, 7 - x); }
inline int push_to_edge(Square s) {
    int fd = edge_distance(file_of(s)), rd = edge_distance(rank_of(s));
    return 90 - (7 * fd * fd / 2 + 7 * rd * rd / 2);
}
inline int push_to_corner(Square s) { return std::abs(7 - rank_of(s) - file_of(s)); }  // max at a1/h8
inline int push_close(Square a, Square b) { return 140 - 20 * distance(a, b); }
inline int push_away(Square a, Square b) { return 120 - push_close(a, b); }
inline Square flip_file(Square s) { return Square(s ^ 7); }
inline bool opposite_colors(Square a, Square b) {
    return bool(DarkSquares & square_bb(a)) != bool(DarkSquares & square_bb(b));
}

// Maps the position so that the strong side is white with the (only) pawn of
// `pawnSide` on files A-D.
Square normalize(const Position& pos, Color strong, Square s) {
    Square psq = lsb(pos.pieces(PAWN));
    if (file_of(psq) >= FILE_E) s = flip_file(s);
    return relative_square(strong, s);
}

// ---------------------------------------------------------------------------
// KPK bitbase, computed at start-up by retrograde analysis.
// Index: bits 0-5 white king, 6-11 black king, 12 side to move,
//        13-14 pawn file (A-D), 15-17 RANK_7 - pawn rank.
// ---------------------------------------------------------------------------
constexpr unsigned KPK_SIZE = 2 * 24 * 64 * 64;
std::bitset<KPK_SIZE> KPKBitbase;

inline unsigned kpk_index(Color stm, Square bksq, Square wksq, Square psq) {
    return unsigned(wksq) | (unsigned(bksq) << 6) | (unsigned(stm) << 12) | (unsigned(file_of(psq)) << 13) |
           (unsigned(RANK_7 - rank_of(psq)) << 15);
}

enum KPKResult : uint8_t { KPK_INVALID = 0, KPK_UNKNOWN = 1, KPK_DRAW = 2, KPK_WIN = 4 };

struct KPKPosition {
    Color stm;
    Square ksq[COLOR_NB], psq;
    uint8_t result;

    explicit KPKPosition(unsigned idx) {
        ksq[WHITE] = Square(idx & 0x3F);
        ksq[BLACK] = Square((idx >> 6) & 0x3F);
        stm = Color((idx >> 12) & 1);
        psq = make_square(File((idx >> 13) & 3), Rank(RANK_7 - ((idx >> 15) & 7)));

        if (distance(ksq[WHITE], ksq[BLACK]) <= 1 || ksq[WHITE] == psq || ksq[BLACK] == psq ||
            (stm == WHITE && (pawn_attacks_bb(WHITE, psq) & square_bb(ksq[BLACK]))))
            result = KPK_INVALID;
        // Immediate promotion that cannot be stopped
        else if (stm == WHITE && rank_of(psq) == RANK_7 && ksq[WHITE] != psq + NORTH &&
                 (distance(ksq[BLACK], psq + NORTH) > 1 || distance(ksq[WHITE], psq + NORTH) == 1))
            result = KPK_WIN;
        // Stalemate, or the black king captures the undefended pawn
        else if (stm == BLACK &&
                 (!(attacks_bb<KING>(ksq[BLACK]) & ~(attacks_bb<KING>(ksq[WHITE]) | pawn_attacks_bb(WHITE, psq))) ||
                  (attacks_bb<KING>(ksq[BLACK]) & ~attacks_bb<KING>(ksq[WHITE]) & square_bb(psq))))
            result = KPK_DRAW;
        else
            result = KPK_UNKNOWN;
    }

    // White to move: a move to a WIN makes this a WIN; all moves to DRAW make it a DRAW.
    // Black to move: a move to a DRAW makes this a DRAW; all moves to WIN make it a WIN.
    uint8_t classify(const std::vector<KPKPosition>& db) {
        const uint8_t Good = stm == WHITE ? KPK_WIN : KPK_DRAW;
        const uint8_t Bad = stm == WHITE ? KPK_DRAW : KPK_WIN;
        uint8_t r = KPK_INVALID;
        Bitboard b = attacks_bb<KING>(ksq[stm]);
        while (b)
            r |= stm == WHITE ? db[kpk_index(BLACK, ksq[BLACK], pop_lsb(b), psq)].result
                              : db[kpk_index(WHITE, pop_lsb(b), ksq[WHITE], psq)].result;
        if (stm == WHITE) {
            if (rank_of(psq) < RANK_7) r |= db[kpk_index(BLACK, ksq[BLACK], ksq[WHITE], psq + NORTH)].result;
            if (rank_of(psq) == RANK_2 && psq + NORTH != ksq[WHITE] && psq + NORTH != ksq[BLACK])
                r |= db[kpk_index(BLACK, ksq[BLACK], ksq[WHITE], psq + NORTH + NORTH)].result;
        }
        return result = (r & Good) ? Good : (r & KPK_UNKNOWN) ? uint8_t(KPK_UNKNOWN) : Bad;
    }
};

void init_kpk() {
    std::vector<KPKPosition> db;
    db.reserve(KPK_SIZE);
    for (unsigned idx = 0; idx < KPK_SIZE; ++idx) db.emplace_back(idx);
    bool repeat = true;
    while (repeat) {
        repeat = false;
        for (unsigned idx = 0; idx < KPK_SIZE; ++idx)
            if (db[idx].result == KPK_UNKNOWN && db[idx].classify(db) != KPK_UNKNOWN) repeat = true;
    }
    for (unsigned idx = 0; idx < KPK_SIZE; ++idx)
        if (db[idx].result == KPK_WIN) KPKBitbase.set(idx);
}

// ---------------------------------------------------------------------------
// Specialised evaluation functions. They return the value from the strong
// side's point of view.
// ---------------------------------------------------------------------------
using ValueFn = Value (*)(const Position&, Color strong, bool& isDraw, int& drawish);
using ScaleFn = int (*)(const Position&, Color strong);

// Lone king against enough material to mate.
Value kxk(const Position& pos, Color strong, bool& isDraw, int&) {
    Color weak = ~strong;
    if (pos.side_to_move() == weak && !pos.checkers() && !MoveList<LEGAL>(pos).size()) {
        isDraw = true;  // stalemate
        return VALUE_DRAW;
    }
    Square wk = pos.king_square(strong), lk = pos.king_square(weak);
    Value result = pos.non_pawn_material(strong) + pos.count(strong, PAWN) * PawnValue + push_to_edge(lk) +
                   push_close(wk, lk);
    if (pos.count(strong, QUEEN) || pos.count(strong, ROOK) ||
        (pos.count(strong, BISHOP) && pos.count(strong, KNIGHT)) ||
        ((pos.pieces(strong, BISHOP) & DarkSquares) && (pos.pieces(strong, BISHOP) & ~DarkSquares)))
        result = std::min(result + VALUE_KNOWN_WIN, VALUE_TB_WIN_IN_MAX_PLY - 1);
    return result;
}

// Bishop and knight: drive the king to a corner of the bishop's colour.
Value kbnk(const Position& pos, Color strong, bool&, int&) {
    Square wk = pos.king_square(strong), lk = pos.king_square(~strong);
    Square bsq = lsb(pos.pieces(strong, BISHOP));
    Square target = (DarkSquares & square_bb(bsq)) ? lk : flip_file(lk);
    return VALUE_KNOWN_WIN + push_close(wk, lk) + 420 * push_to_corner(target);
}

Value kpk(const Position& pos, Color strong, bool& isDraw, int&) {
    Square wk = normalize(pos, strong, pos.king_square(strong));
    Square bk = normalize(pos, strong, pos.king_square(~strong));
    Square psq = normalize(pos, strong, lsb(pos.pieces(strong, PAWN)));
    Color us = strong == pos.side_to_move() ? WHITE : BLACK;
    if (!kpk_probe(wk, psq, bk, us)) {
        isDraw = true;
        return VALUE_DRAW;
    }
    return VALUE_KNOWN_WIN + PawnValue + 20 * int(rank_of(psq));
}

// Rook against pawn
Value krkp(const Position& pos, Color strong, bool&, int& drawish) {
    Color weak = ~strong;
    Square wk = relative_square(strong, pos.king_square(strong));
    Square lk = relative_square(strong, pos.king_square(weak));
    Square rsq = relative_square(strong, lsb(pos.pieces(strong, ROOK)));
    Square psq = relative_square(strong, lsb(pos.pieces(weak, PAWN)));
    Square queening = make_square(file_of(psq), RANK_1);
    Value result;
    if (forward_file_bb(WHITE, wk) & square_bb(psq))  // strong king in front of the pawn
        result = RookValue - distance(wk, psq);
    else if (distance(lk, psq) >= 3 + (pos.side_to_move() == weak) && distance(lk, rsq) >= 3)
        result = RookValue - distance(wk, psq);
    else if (rank_of(lk) <= RANK_3 && distance(lk, psq) == 1 && rank_of(wk) >= RANK_4 &&
             distance(wk, psq) > 2 + (pos.side_to_move() == strong)) {
        result = 80 - 8 * distance(wk, psq);
        drawish = 100;
    } else
        result = 200 - 8 * (distance(wk, psq + SOUTH) - distance(lk, psq + SOUTH) - distance(psq, queening));
    return result;
}

// Rook against bishop: generally drawn
Value krkb(const Position& pos, Color strong, bool&, int& drawish) {
    drawish = 110;
    return push_to_edge(pos.king_square(~strong));
}

// Rook against knight: generally drawn, dangerous when the knight is cut off
Value krkn(const Position& pos, Color strong, bool&, int& drawish) {
    Square lk = pos.king_square(~strong);
    Square nsq = lsb(pos.pieces(~strong, KNIGHT));
    drawish = 100;
    return push_to_edge(lk) + push_away(lk, nsq);
}

// Queen against pawn: won unless a rook or bishop pawn on the 7th is
// supported by its king.
Value kqkp(const Position& pos, Color strong, bool&, int& drawish) {
    Color weak = ~strong;
    Square wk = pos.king_square(strong), lk = pos.king_square(weak);
    Square psq = lsb(pos.pieces(weak, PAWN));
    Value result = push_close(wk, lk);
    if (relative_rank(weak, psq) != RANK_7 || distance(lk, psq) != 1 ||
        ((FileBBB | FileDBB | FileEBB | FileGBB) & square_bb(psq)))
        result += QueenValue - PawnValue;
    else
        drawish = 90;
    return result;
}

Value kqkr(const Position& pos, Color strong, bool&, int&) {
    Square wk = pos.king_square(strong), lk = pos.king_square(~strong);
    return QueenValue - RookValue + push_to_edge(lk) + push_close(wk, lk);
}

// Two knights cannot force mate
Value knnk(const Position&, Color, bool& isDraw, int&) {
    isDraw = true;
    return VALUE_DRAW;
}

// Two knights against pawn: mostly drawn, occasionally won
Value knnkp(const Position& pos, Color strong, bool&, int& drawish) {
    Color weak = ~strong;
    drawish = 90;
    return PawnValue + 2 * push_to_edge(pos.king_square(weak)) - 10 * relative_rank(weak, lsb(pos.pieces(weak, PAWN)));
}

// ---------------------------------------------------------------------------
// Scaling functions: return a scale factor for the strong side.
// ---------------------------------------------------------------------------

// Bishop and pawn against bishop
int kbpkb(const Position& pos, Color strong) {
    Color weak = ~strong;
    Square psq = lsb(pos.pieces(strong, PAWN));
    Square sb = lsb(pos.pieces(strong, BISHOP));
    Square wb = lsb(pos.pieces(weak, BISHOP));
    Square lk = pos.king_square(weak);
    // The defending king blocks the pawn and cannot be driven away
    if ((forward_file_bb(strong, psq) & square_bb(lk)) &&
        (opposite_colors(lk, sb) || relative_rank(strong, lk) <= RANK_6))
        return SCALE_DRAW;
    if (opposite_colors(sb, wb)) return SCALE_DRAW;
    return SCALE_NONE;
}

// Bishop and pawn against knight
int kbpkn(const Position& pos, Color strong) {
    Color weak = ~strong;
    Square psq = lsb(pos.pieces(strong, PAWN));
    Square sb = lsb(pos.pieces(strong, BISHOP));
    Square lk = pos.king_square(weak);
    if (file_of(lk) == file_of(psq) && relative_rank(strong, psq) < relative_rank(strong, lk) &&
        (opposite_colors(lk, sb) || relative_rank(strong, lk) <= RANK_6))
        return SCALE_DRAW;
    return SCALE_NONE;
}

// Knight and pawn against king: a rook pawn on the 7th with the defending
// king in the corner is a draw.
int knpk(const Position& pos, Color strong) {
    Square psq = normalize(pos, strong, lsb(pos.pieces(strong, PAWN)));
    Square lk = normalize(pos, strong, pos.king_square(~strong));
    if (psq == SQ_A7 && distance(SQ_A8, lk) <= 1) return SCALE_DRAW;
    return SCALE_NONE;
}

// Rook and pawn against rook: the main drawing methods (third-rank defence,
// checking from behind, defending king in front of the pawn).
int krpkr(const Position& pos, Color strong) {
    Color weak = ~strong;
    Square wk = normalize(pos, strong, pos.king_square(strong));
    Square bk = normalize(pos, strong, pos.king_square(weak));
    Square wr = normalize(pos, strong, lsb(pos.pieces(strong, ROOK)));
    Square br = normalize(pos, strong, lsb(pos.pieces(weak, ROOK)));
    Square wp = normalize(pos, strong, lsb(pos.pieces(strong, PAWN)));
    File f = file_of(wp);
    Rank r = rank_of(wp);
    Square queening = make_square(f, RANK_8);
    int tempo = (pos.side_to_move() == strong);

    // Third-rank (Philidor) defence
    if (r <= RANK_5 && distance(bk, queening) <= 1 && rank_of(wk) <= RANK_5 &&
        (rank_of(br) == RANK_6 || (r <= RANK_3 && rank_of(wr) != RANK_6)))
        return SCALE_DRAW;
    // Pawn on the 6th, defending king in front: check from behind
    if (r == RANK_6 && distance(bk, queening) <= 1 && rank_of(wk) + tempo <= RANK_6 &&
        (rank_of(br) == RANK_1 || (!tempo && file_distance(br, wp) >= 3)))
        return SCALE_DRAW;
    if (r >= RANK_6 && bk == queening && rank_of(br) == RANK_1 && (!tempo || distance(wk, wp) >= 2))
        return SCALE_DRAW;
    // Pawn on a7, rook on a8, defending king on g7/h7 with its rook behind
    if (wp == SQ_A7 && wr == SQ_A8 && (bk == SQ_H7 || bk == SQ_G7) && file_of(br) == FILE_A &&
        (rank_of(br) <= RANK_3 || file_of(wk) >= FILE_D || rank_of(wk) <= RANK_5))
        return SCALE_DRAW;
    // Defending king blocks the pawn and the attacking king is far away
    if (r <= RANK_5 && bk == wp + NORTH && distance(wk, wp) - tempo >= 2 && distance(wk, br) - tempo >= 2)
        return SCALE_DRAW;
    return SCALE_NONE;
}

// Bishop and rook pawn(s) against king: the wrong bishop draws if the
// defending king reaches the corner.
int kbpsk(const Position& pos, Color strong) {
    Color weak = ~strong;
    Bitboard pawns = pos.pieces(strong, PAWN);
    if (pos.pieces(weak, PAWN)) return SCALE_NONE;
    File pf = file_of(lsb(pawns));
    if ((pf != FILE_A && pf != FILE_H) || (pawns & ~file_bb(pf))) return SCALE_NONE;
    Square queening = relative_square(strong, make_square(pf, RANK_8));
    Square bsq = lsb(pos.pieces(strong, BISHOP));
    if (opposite_colors(queening, bsq) && distance(queening, pos.king_square(weak)) <= 1) return SCALE_DRAW;
    return SCALE_NONE;
}

// Pawns on one rook file against a king standing in front of them.
int kpsk(const Position& pos, Color strong) {
    Color weak = ~strong;
    Bitboard pawns = pos.pieces(strong, PAWN);
    Square lk = pos.king_square(weak);
    if (!(pawns & ~(FileABB | FileHBB)) && !(pawns & ~passed_pawn_span(weak, lk))) return SCALE_DRAW;
    return SCALE_NONE;
}

// Queen against rook and pawn(s): the rook defended by a pawn near the
// king forms a fortress.
int kqkrps(const Position& pos, Color strong) {
    Color weak = ~strong;
    Square lk = pos.king_square(weak), wk = pos.king_square(strong);
    Square rsq = lsb(pos.pieces(weak, ROOK));
    if (relative_rank(weak, lk) <= RANK_2 && relative_rank(weak, wk) >= RANK_4 && relative_rank(weak, rsq) == RANK_3 &&
        (pos.pieces(weak, PAWN) & attacks_bb<KING>(lk) & pawn_attacks_bb(strong, rsq)))
        return SCALE_DRAW;
    return SCALE_NONE;
}

// ---------------------------------------------------------------------------
// Registry keyed by material signature
// ---------------------------------------------------------------------------
struct ValueEntry {
    ValueFn fn;
    Color strong;
};
struct ScaleEntry {
    ScaleFn fn;
    Color strong;
};
std::unordered_map<Key, ValueEntry> ValueMap;
std::unordered_map<Key, ScaleEntry> ScaleMap;

// Material key for a code such as "KBPKN" (strong side first).
Key material_key(const std::string& code, Color strong) {
    int counts[COLOR_NB][PIECE_TYPE_NB] = {};
    size_t second = code.find('K', 1);
    for (size_t i = 0; i < code.size(); ++i) {
        Color c = i < second ? strong : ~strong;
        PieceType pt = PieceType(std::string(" PNBRQK").find(code[i]));
        counts[c][pt]++;
    }
    Key k = 0;
    for (Color c : {WHITE, BLACK})
        for (PieceType pt = PAWN; pt <= KING; ++pt)
            for (int n = 0; n < counts[c][pt]; ++n) k ^= Zobrist::psq[make_piece(c, pt)][n];
    return k;
}

void add_value(const std::string& code, ValueFn fn) {
    for (Color c : {WHITE, BLACK}) ValueMap[material_key(code, c)] = {fn, c};
}
void add_scale(const std::string& code, ScaleFn fn) {
    for (Color c : {WHITE, BLACK}) ScaleMap[material_key(code, c)] = {fn, c};
}

}  // namespace

void init() {
    init_kpk();
    add_value("KPK", kpk);
    add_value("KBNK", kbnk);
    add_value("KRKP", krkp);
    add_value("KRKB", krkb);
    add_value("KRKN", krkn);
    add_value("KQKP", kqkp);
    add_value("KQKR", kqkr);
    add_value("KNNK", knnk);
    add_value("KNNKP", knnkp);
    add_scale("KBPKB", kbpkb);
    add_scale("KBPKN", kbpkn);
    add_scale("KNPK", knpk);
    add_scale("KRPKR", krpkr);
}

bool kpk_probe(Square wksq, Square wpsq, Square bksq, Color stm) {
    assert(file_of(wpsq) <= FILE_D);
    return KPKBitbase[kpk_index(stm, bksq, wksq, wpsq)];
}

bool probe_value(const Position& pos, Value& v, bool& isDraw, int& drawish) {
    isDraw = false;
    drawish = 0;
    auto it = ValueMap.find(pos.material_key());
    if (it != ValueMap.end()) {
        Value r = it->second.fn(pos, it->second.strong, isDraw, drawish);
        v = it->second.strong == WHITE ? r : -r;
        return true;
    }
    for (Color c : {WHITE, BLACK})
        if (!more_than_one(pos.pieces(~c)) && pos.non_pawn_material(c) >= RookValue) {
            Value r = kxk(pos, c, isDraw, drawish);
            v = c == WHITE ? r : -r;
            return true;
        }
    return false;
}

int probe_scale(const Position& pos, Color strong) {
    auto it = ScaleMap.find(pos.material_key());
    if (it != ScaleMap.end() && it->second.strong == strong) {
        int sf = it->second.fn(pos, strong);
        if (sf != SCALE_NONE) return sf;
    }
    Color weak = ~strong;
    if (pos.non_pawn_material(strong) == BishopValue && pos.count(strong, BISHOP) == 1 && pos.count(strong, PAWN) &&
        !pos.non_pawn_material(weak)) {
        int sf = kbpsk(pos, strong);
        if (sf != SCALE_NONE) return sf;
    }
    if (!pos.non_pawn_material(strong) && pos.count(strong, PAWN) >= 2 && !more_than_one(pos.pieces(weak))) {
        int sf = kpsk(pos, strong);
        if (sf != SCALE_NONE) return sf;
    }
    if (pos.non_pawn_material(strong) == QueenValue && pos.count(strong, QUEEN) == 1 && !pos.count(strong, PAWN) &&
        pos.non_pawn_material(weak) == RookValue && pos.count(weak, ROOK) == 1 && pos.count(weak, PAWN)) {
        int sf = kqkrps(pos, strong);
        if (sf != SCALE_NONE) return sf;
    }
    return SCALE_NONE;
}

}  // namespace Endgames
}  // namespace teko
