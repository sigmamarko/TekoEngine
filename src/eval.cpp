// TekoEngine - eval.cpp
//
// Tapered hand-crafted evaluation. All weights come from the Params table
// (params.h) so that they can be tuned. On top of the symmetric evaluation the
// defensive layer applies two transforms when enabled:
//   1. asymmetric weights: the engine's own king danger, the opponent's
//      threats, passed pawns and mobility count more than their mirror terms;
//   2. draw-aware scoring: e' = DV + (e - DV) * (1 - alpha * D), pulling the
//      score towards the engine's draw value in drawish positions.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "eval.h"

#include <algorithm>
#include <cstring>
#include <iomanip>
#include <sstream>

#include "bitboard.h"
#include "defense.h"
#include "endgame.h"

namespace teko {

namespace Eval {

void init() {
    for (PieceType pt = PAWN; pt <= KING; ++pt)
        for (Square s = SQ_A1; s <= SQ_H8; ++s) {
            Score v = PARAM_AT(PieceValue, pt - 1) + PARAM_AT(PSQT, (pt - 1) * 64 + s);
            PSQT::psq[make_piece(WHITE, pt)][s] = v;
            PSQT::psq[make_piece(BLACK, pt)][flip_rank(s)] = -v;
        }
}

namespace {

constexpr int PawnTableSize = 1 << 14;
constexpr int KingDangerDivisor = 720;

inline Score scaled(Score s, int pct) {
    return pct == 100 ? s : make_score(mg_value(s) * pct / 100, eg_value(s) * pct / 100);
}

template<bool T>
inline void add(Trace* tr, int idx, Color c, int n = 1) {
    if constexpr (T) tr->coef[idx][c] = int16_t(tr->coef[idx][c] + n);
}

// Pawn structure terms of one colour (pawn-only, so they can be cached).
template<bool T, Color Us>
void pawn_terms(const Position& pos, PawnEntry& e, Trace* tr) {
    constexpr Color Them = ~Us;
    constexpr Direction Up = pawn_push(Us);

    const Bitboard ourPawns = pos.pieces(Us, PAWN);
    const Bitboard theirPawns = pos.pieces(Them, PAWN);
    Score structure = SCORE_ZERO, passedBase = SCORE_ZERO;

    e.passed[Us] = 0;
    e.attackSpan[Us] = 0;
    e.attacks[Us] = pawn_attacks_bb<Us>(ourPawns);

    Bitboard b = ourPawns;
    while (b) {
        Square s = pop_lsb(b);
        Rank r = relative_rank(Us, s);
        e.attackSpan[Us] |= pawn_attack_span(Us, s);

        Bitboard blocked = theirPawns & square_bb(s + Up);
        Bitboard stoppers = theirPawns & passed_pawn_span(Us, s);
        Bitboard leverPush = theirPawns & pawn_attacks_bb(Us, s + Up);
        Bitboard doubled = ourPawns & square_bb(s - Up);
        Bitboard neighbours = ourPawns & adjacent_files_bb(s);
        Bitboard phalanx = neighbours & rank_bb(s);
        Bitboard support = neighbours & rank_bb(s - Up);
        bool backward = !(neighbours & forward_ranks_bb(Them, s + Up)) && (leverPush | blocked);

        if (!stoppers && !(ourPawns & forward_file_bb(Us, s))) {
            e.passed[Us] |= square_bb(s);
            passedBase += PARAM_AT(PassedPawn, r);
            add<T>(tr, P_PassedPawn + r, Us);
        }
        if (support | phalanx) {
            structure += PARAM_AT(PawnConnected, r);
            add<T>(tr, P_PawnConnected + r, Us);
        } else if (!neighbours) {
            structure += PARAM(PawnIsolated);
            add<T>(tr, P_PawnIsolated, Us);
        } else if (backward) {
            structure += PARAM(PawnBackward);
            add<T>(tr, P_PawnBackward, Us);
        }
        if (doubled && !support) {
            structure += PARAM(PawnDoubled);
            add<T>(tr, P_PawnDoubled, Us);
        }
    }
    e.structure[Us] = structure;
    e.passedBase[Us] = passedBase;
}

// Pawn statistics used by the drawishness estimate.
void pawn_stats(const Position& pos, PawnEntry& e) {
    Bitboard wp = pos.pieces(WHITE, PAWN), bp = pos.pieces(BLACK, PAWN);
    int wf = 0, bf = 0;
    for (File f = FILE_A; f <= FILE_H; ++f) {
        if (wp & file_bb(f)) wf |= 1 << f;
        if (bp & file_bb(f)) bf |= 1 << f;
    }
    e.symmetricFiles = int8_t(popcount(Bitboard(wf & bf)));
    e.asymmetricFiles = int8_t(popcount(Bitboard(wf ^ bf)));
    e.rammed = int8_t(popcount(shift<NORTH>(wp) & bp));
    Bitboard empty = ~(wp | bp);
    int levers = popcount(pawn_attacks_bb<WHITE>(wp) & bp) +
                 popcount(pawn_attacks_bb<WHITE>(shift<NORTH>(wp) & empty) & bp) +
                 popcount(pawn_attacks_bb<BLACK>(shift<SOUTH>(bp) & empty) & wp);
    e.levers = int8_t(std::min(levers, 100));
}

template<bool T>
void evaluate_pawns(const Position& pos, PawnEntry& e, Trace* tr) {
    e.key = pos.pawn_key();
    pawn_terms<T, WHITE>(pos, e, tr);
    pawn_terms<T, BLACK>(pos, e, tr);
    pawn_stats(pos, e);
}

}  // namespace

// ---------------------------------------------------------------------------
// The evaluation proper. T = true records feature coefficients for the tuner
// (no caches, no defensive transforms).
// ---------------------------------------------------------------------------
template<bool T>
class EvalImpl {
  public:
    EvalImpl(const Position& p, Evaluator* e, Trace* t) : pos(p), ev(e), tr(t) {
        std::memset(attackedBy, 0, sizeof(attackedBy));
        std::memset(kingAttackersByType, 0, sizeof(kingAttackersByType));
    }

    // Value from white's point of view.
    Value value();

  private:
    template<Color Us>
    void init_attacks();
    template<Color Us, PieceType Pt>
    void pieces();
    template<Color Us>
    void king_shelter();
    template<Color Us>
    Score king_danger();
    template<Color Us>
    void threats();
    template<Color Us>
    void passed();
    int scale_factor(int eg);
    int drawishness(int sf) const;
    Value finish(Value v, bool exactDraw, int drawish);

    const Position& pos;
    Evaluator* ev;
    Trace* tr;
    PawnEntry* pe = nullptr;
    PawnEntry localPawns;

    Bitboard attackedBy[COLOR_NB][PIECE_TYPE_NB];
    Bitboard attackedBy2[COLOR_NB] = {};
    Bitboard mobilityArea[COLOR_NB] = {};
    Bitboard kingRing[COLOR_NB] = {};
    int kingAttackersCount[COLOR_NB] = {};
    int kingAttackersByType[COLOR_NB][PIECE_TYPE_NB];
    int kingAttacksCount[COLOR_NB] = {};

    Score mobility[COLOR_NB] = {};
    Score piecesS[COLOR_NB] = {};
    Score kingS[COLOR_NB] = {};
    Score threatsS[COLOR_NB] = {};
    Score passedS[COLOR_NB] = {};
};

template<bool T>
template<Color Us>
void EvalImpl<T>::init_attacks() {
    constexpr Color Them = ~Us;
    constexpr Direction Down = Us == WHITE ? SOUTH : NORTH;
    constexpr Bitboard LowRanks = Us == WHITE ? Rank2BB | Rank3BB : Rank7BB | Rank6BB;

    const Square ksq = pos.king_square(Us);
    Bitboard dblAttackByPawn = pawn_double_attacks_bb<Us>(pos.pieces(Us, PAWN));
    Bitboard b = pos.pieces(Us, PAWN) & (shift<Down>(pos.pieces()) | LowRanks);

    mobilityArea[Us] = ~(b | pos.pieces(Us, KING, QUEEN) | pos.blockers_for_king(Us) | pe->attacks[Them]);
    attackedBy[Us][KING] = attacks_bb<KING>(ksq);
    attackedBy[Us][PAWN] = pe->attacks[Us];
    attackedBy[Us][ALL_PIECES] = attackedBy[Us][KING] | attackedBy[Us][PAWN];
    attackedBy2[Us] = dblAttackByPawn | (attackedBy[Us][KING] & attackedBy[Us][PAWN]);

    Square s = make_square(std::clamp(file_of(ksq), FILE_B, FILE_G), std::clamp(rank_of(ksq), RANK_2, RANK_7));
    kingRing[Us] = attacks_bb<KING>(s) | square_bb(s);
    kingAttackersCount[Them] = popcount(kingRing[Us] & pe->attacks[Them]);
    kingAttackersByType[Them][PAWN] = kingAttackersCount[Them];
    kingAttacksCount[Them] = 0;
    kingRing[Us] &= ~dblAttackByPawn;
}

template<bool T>
template<Color Us, PieceType Pt>
void EvalImpl<T>::pieces() {
    constexpr Color Them = ~Us;
    constexpr Direction Down = Us == WHITE ? SOUTH : NORTH;
    constexpr Bitboard OutpostRanks = Us == WHITE ? Rank4BB | Rank5BB | Rank6BB : Rank5BB | Rank4BB | Rank3BB;
    constexpr int MobParam = Pt == KNIGHT ? P_KnightMobility
                           : Pt == BISHOP ? P_BishopMobility
                           : Pt == ROOK   ? P_RookMobility
                                          : P_QueenMobility;

    Bitboard bb = pos.pieces(Us, Pt);
    while (bb) {
        Square s = pop_lsb(bb);
        Bitboard b = Pt == BISHOP ? attacks_bb<BISHOP>(s, pos.pieces() ^ pos.pieces(QUEEN))
                   : Pt == ROOK   ? attacks_bb<ROOK>(s, pos.pieces() ^ pos.pieces(QUEEN) ^ pos.pieces(Us, ROOK))
                                  : attacks_bb<Pt>(s, pos.pieces());
        if (pos.blockers_for_king(Us) & square_bb(s)) b &= line_bb(pos.king_square(Us), s);

        attackedBy2[Us] |= attackedBy[Us][ALL_PIECES] & b;
        attackedBy[Us][Pt] |= b;
        attackedBy[Us][ALL_PIECES] |= b;

        if (b & kingRing[Them]) {
            kingAttackersCount[Us]++;
            kingAttackersByType[Us][Pt]++;
            kingAttacksCount[Us] += popcount(b & attackedBy[Them][KING]);
        }

        int mob = popcount(b & mobilityArea[Us]);
        mobility[Us] += Params[MobParam + mob];
        add<T>(tr, MobParam + mob, Us);

        if constexpr (Pt == KNIGHT || Pt == BISHOP) {
            if ((OutpostRanks & square_bb(s)) && (attackedBy[Us][PAWN] & square_bb(s)) &&
                !(pe->attackSpan[Them] & square_bb(s))) {
                piecesS[Us] += Pt == KNIGHT ? PARAM(KnightOutpost) : PARAM(BishopOutpost);
                add<T>(tr, Pt == KNIGHT ? P_KnightOutpost : P_BishopOutpost, Us);
            }
            if (shift<Down>(pos.pieces(PAWN)) & square_bb(s)) {
                piecesS[Us] += PARAM(MinorBehindPawn);
                add<T>(tr, P_MinorBehindPawn, Us);
            }
            if constexpr (Pt == BISHOP) {
                Bitboard sameColor = (DarkSquares & square_bb(s)) ? DarkSquares : ~DarkSquares;
                int n = popcount(pos.pieces(Us, PAWN) & sameColor);
                piecesS[Us] += PARAM(BishopPawns) * n;
                add<T>(tr, P_BishopPawns, Us, n);
            }
        }

        if constexpr (Pt == ROOK) {
            if (!(pos.pieces(Us, PAWN) & file_bb(s))) {
                if (pos.pieces(Them, PAWN) & file_bb(s)) {
                    piecesS[Us] += PARAM(RookSemiOpenFile);
                    add<T>(tr, P_RookSemiOpenFile, Us);
                } else {
                    piecesS[Us] += PARAM(RookOpenFile);
                    add<T>(tr, P_RookOpenFile, Us);
                }
            } else if (mob <= 3) {
                File kf = file_of(pos.king_square(Us));
                if ((kf < FILE_E) == (file_of(s) < kf)) {
                    piecesS[Us] += PARAM(TrappedRook);
                    add<T>(tr, P_TrappedRook, Us);
                }
            }
            if (relative_rank(Us, s) == RANK_7 &&
                (relative_rank(Us, pos.king_square(Them)) == RANK_8 ||
                 (pos.pieces(Them, PAWN) & rank_bb(relative_rank(Us, RANK_7))))) {
                piecesS[Us] += PARAM(RookOn7th);
                add<T>(tr, P_RookOn7th, Us);
            }
        }
    }
}

template<bool T>
template<Color Us>
void EvalImpl<T>::king_shelter() {
    constexpr Color Them = ~Us;
    const Square ksq = pos.king_square(Us);
    Bitboard b = pos.pieces(PAWN) & ~forward_ranks_bb(Them, ksq);
    Bitboard ours = b & pos.pieces(Us), theirs = b & pos.pieces(Them);
    File center = std::clamp(file_of(ksq), FILE_B, FILE_G);
    Score sc = SCORE_ZERO;
    for (File f = File(center - 1); f <= File(center + 1); ++f) {
        Bitboard fb = ours & file_bb(f);
        int ourRank = fb ? relative_rank(Us, Us == WHITE ? lsb(fb) : msb(fb)) : 0;
        fb = theirs & file_bb(f);
        int theirRank = fb ? relative_rank(Us, Us == WHITE ? lsb(fb) : msb(fb)) : 0;
        int kf = f == file_of(ksq);
        sc += PARAM_AT(KingShelter, kf * 8 + ourRank);
        add<T>(tr, P_KingShelter + kf * 8 + ourRank, Us);
        int blocked = ourRank && ourRank == theirRank - 1;
        sc += PARAM_AT(KingStorm, blocked * 8 + theirRank);
        add<T>(tr, P_KingStorm + blocked * 8 + theirRank, Us);
    }
    kingS[Us] += sc;
}

// Non-linear king danger: returns the penalty for the king of colour Us.
template<bool T>
template<Color Us>
Score EvalImpl<T>::king_danger() {
    constexpr Color Them = ~Us;
    const Square ksq = pos.king_square(Us);

    Bitboard weak = attackedBy[Them][ALL_PIECES] & ~attackedBy2[Us] &
                    (~attackedBy[Us][ALL_PIECES] | attackedBy[Us][KING] | attackedBy[Us][QUEEN]);
    Bitboard safe = ~pos.pieces(Them) & (~attackedBy[Us][ALL_PIECES] | (weak & attackedBy2[Them]));
    Bitboard b1 = attacks_bb<ROOK>(ksq, pos.pieces() ^ pos.pieces(Us, QUEEN));
    Bitboard b2 = attacks_bb<BISHOP>(ksq, pos.pieces() ^ pos.pieces(Us, QUEEN));
    Bitboard rookChecks = b1 & attackedBy[Them][ROOK] & safe;
    Bitboard queenChecks = (b1 | b2) & attackedBy[Them][QUEEN] & safe & ~attackedBy[Us][QUEEN] & ~rookChecks;
    Bitboard bishopChecks = b2 & attackedBy[Them][BISHOP] & safe & ~queenChecks;
    Bitboard knightChecks = attacks_bb<KNIGHT>(ksq) & attackedBy[Them][KNIGHT] & safe;

    if (kingAttackersCount[Them] <= 1 - pos.count(Them, QUEEN)) return SCORE_ZERO;

    Score units = SCORE_ZERO;
    for (PieceType pt = PAWN; pt <= QUEEN; ++pt) {
        int n = kingAttackersByType[Them][pt];
        units += PARAM_AT(KSAttackerWeight, pt - 1) * n;
        add<T>(tr, P_KSAttackerWeight + pt - 1, Us, n);
    }
    units += PARAM(KSAttacks) * kingAttacksCount[Them];
    add<T>(tr, P_KSAttacks, Us, kingAttacksCount[Them]);

    int nWeak = popcount(weak & kingRing[Us]);
    units += PARAM(KSWeakRing) * nWeak;
    add<T>(tr, P_KSWeakRing, Us, nWeak);

    int nFriendly = popcount(pos.pieces(Us, PAWN) & kingRing[Us] & ~weak);
    units += PARAM(KSFriendlyPawns) * nFriendly;
    add<T>(tr, P_KSFriendlyPawns, Us, nFriendly);

    int noQueen = !pos.count(Them, QUEEN);
    units += PARAM(KSNoQueen) * noQueen;
    add<T>(tr, P_KSNoQueen, Us, noQueen);

    const Bitboard checks[4] = {knightChecks, bishopChecks, rookChecks, queenChecks};
    for (int i = 0; i < 4; ++i) {
        int n = popcount(checks[i]);
        units += PARAM_AT(KSSafeCheck, KNIGHT - 1 + i) * n;
        add<T>(tr, P_KSSafeCheck + KNIGHT - 1 + i, Us, n);
    }
    units += PARAM(KSBase);
    add<T>(tr, P_KSBase, Us);

    if constexpr (T) tr->ksActive[Us] = true;

    int mgU = std::clamp(mg_value(units), 0, 2000);
    int egU = std::clamp(eg_value(units), 0, 2000);
    return make_score(mgU * mgU / KingDangerDivisor, egU / 20);
}

template<bool T>
template<Color Us>
void EvalImpl<T>::threats() {
    constexpr Color Them = ~Us;
    constexpr Direction Up = pawn_push(Us);
    constexpr Bitboard TRank3BB = Us == WHITE ? Rank3BB : Rank6BB;

    Score sc = SCORE_ZERO;
    Bitboard nonPawnEnemies = pos.pieces(Them) & ~pos.pieces(PAWN);
    Bitboard stronglyProtected = attackedBy[Them][PAWN] | (attackedBy2[Them] & ~attackedBy2[Us]);
    Bitboard defended = nonPawnEnemies & stronglyProtected;
    Bitboard weak = pos.pieces(Them) & ~stronglyProtected & attackedBy[Us][ALL_PIECES];

    if (defended | weak) {
        Bitboard b = (defended | weak) & (attackedBy[Us][KNIGHT] | attackedBy[Us][BISHOP]);
        while (b) {
            PieceType victim = type_of(pos.piece_on(pop_lsb(b)));
            sc += PARAM_AT(ThreatByMinor, victim - 1);
            add<T>(tr, P_ThreatByMinor + victim - 1, Us);
        }
        b = weak & attackedBy[Us][ROOK];
        while (b) {
            PieceType victim = type_of(pos.piece_on(pop_lsb(b)));
            sc += PARAM_AT(ThreatByRook, victim - 1);
            add<T>(tr, P_ThreatByRook + victim - 1, Us);
        }
        if (weak & attackedBy[Us][KING]) {
            sc += PARAM(ThreatByKing);
            add<T>(tr, P_ThreatByKing, Us);
        }
        b = ~attackedBy[Them][ALL_PIECES] | (nonPawnEnemies & attackedBy2[Us]);
        int n = popcount(weak & b);
        sc += PARAM(Hanging) * n;
        add<T>(tr, P_Hanging, Us, n);
    }

    Bitboard safe = ~attackedBy[Them][ALL_PIECES] | attackedBy[Us][ALL_PIECES];
    Bitboard b = pawn_attacks_bb<Us>(pos.pieces(Us, PAWN) & safe) & nonPawnEnemies;
    int n = popcount(b);
    sc += PARAM(ThreatByPawn) * n;
    add<T>(tr, P_ThreatByPawn, Us, n);

    b = shift<Up>(pos.pieces(Us, PAWN)) & ~pos.pieces();
    b |= shift<Up>(b & TRank3BB) & ~pos.pieces();
    b &= ~attackedBy[Them][PAWN] & safe;
    n = popcount(pawn_attacks_bb<Us>(b) & nonPawnEnemies);
    sc += PARAM(ThreatPawnPush) * n;
    add<T>(tr, P_ThreatPawnPush, Us, n);

    threatsS[Us] += sc;
}

template<bool T>
template<Color Us>
void EvalImpl<T>::passed() {
    constexpr Color Them = ~Us;
    constexpr Direction Up = pawn_push(Us);
    Score sc = SCORE_ZERO;
    Bitboard b = pe->passed[Us];
    while (b) {
        Square s = pop_lsb(b);
        Rank r = relative_rank(Us, s);
        if (r >= RANK_4) {
            Square blockSq = s + Up;
            int ownD = std::min(distance(pos.king_square(Us), blockSq), 5);
            int enemyD = std::min(distance(pos.king_square(Them), blockSq), 5);
            sc += PARAM_AT(PassedOwnKingDist, r) * ownD;
            add<T>(tr, P_PassedOwnKingDist + r, Us, ownD);
            sc += PARAM_AT(PassedEnemyKingDist, r) * enemyD;
            add<T>(tr, P_PassedEnemyKingDist + r, Us, enemyD);
            if (pos.empty(blockSq) && !(attackedBy[Them][ALL_PIECES] & square_bb(blockSq))) {
                sc += PARAM_AT(PassedSafePush, r);
                add<T>(tr, P_PassedSafePush + r, Us);
            }
        }
        if (!pos.non_pawn_material(Them)) {
            Square queening = make_square(file_of(s), relative_rank(Us, RANK_8));
            int pawnMoves = std::min(5, 7 - int(r));
            int kingMoves = distance(pos.king_square(Them), queening) - (pos.side_to_move() == Them);
            if (kingMoves > pawnMoves && !(forward_file_bb(Us, s) & pos.pieces())) {
                sc += PARAM(PassedUnstoppable);
                add<T>(tr, P_PassedUnstoppable, Us);
            }
        }
    }
    passedS[Us] += sc;
}

template<bool T>
int EvalImpl<T>::scale_factor(int eg) {
    Color strong = eg >= 0 ? WHITE : BLACK;
    Color weak = ~strong;
    int sf = Endgames::probe_scale(pos, strong);
    if (sf != Endgames::SCALE_NONE) return sf;

    sf = 64;
    Value npmS = pos.non_pawn_material(strong), npmW = pos.non_pawn_material(weak);
    int pawnsS = pos.count(strong, PAWN);
    if (!pawnsS && npmS - npmW <= BishopValue)
        sf = npmS < RookValue ? 0 : (npmW <= BishopValue ? 4 : 14);
    else if (pawnsS == 1 && npmS - npmW <= BishopValue)
        sf = 48;

    if (sf == 64) {
        bool bothFlanks = (pos.pieces(PAWN) & QueenSide) && (pos.pieces(PAWN) & KingSide);
        if (pos.opposite_bishops()) {
            if (pos.non_pawn_material(WHITE) == BishopValue && pos.non_pawn_material(BLACK) == BishopValue)
                sf = 18 + 4 * popcount(pe->passed[strong]);
            else
                sf = 22 + 3 * popcount(pos.pieces(strong));
        } else if (pos.non_pawn_material(WHITE) == RookValue && pos.non_pawn_material(BLACK) == RookValue &&
                   pawnsS - pos.count(weak, PAWN) <= 1 &&
                   bool(KingSide & pos.pieces(strong, PAWN)) != bool(QueenSide & pos.pieces(strong, PAWN)) &&
                   (attacks_bb<KING>(pos.king_square(weak)) & pos.pieces(weak, PAWN)))
            sf = 36;
        else if (pos.count(QUEEN) == 1)
            sf = 37 + 3 * (pos.count(WHITE, QUEEN) == 1 ? pos.count(BLACK, BISHOP) + pos.count(BLACK, KNIGHT)
                                                       : pos.count(WHITE, BISHOP) + pos.count(WHITE, KNIGHT));
        else
            sf = std::min(sf, 36 + 7 * pawnsS);
        if (!bothFlanks) sf -= 4;
    }
    return std::clamp(sf, 0, 64);
}

// Drawishness estimate in [0, 128]. Knowledge-based scale factors carry most
// of the weight; with balanced material, pawn symmetry, locked pawns without
// levers, missing queens and reduced material add to it, passed pawns and
// asymmetric pawn files subtract.
template<bool T>
int EvalImpl<T>::drawishness(int sf) const {
    int D = (64 - sf) * 2;
    Value npmW = pos.non_pawn_material(WHITE), npmB = pos.non_pawn_material(BLACK);
    bool balanced = std::abs(npmW - npmB) <= 100 && std::abs(pos.count(WHITE, PAWN) - pos.count(BLACK, PAWN)) <= 1;
    if (balanced) {
        int passedCount = popcount(pe->passed[WHITE] | pe->passed[BLACK]);
        if (!pos.count(QUEEN)) D += 12;
        D += 4 * pe->symmetricFiles - 6 * pe->asymmetricFiles + 4 * pe->rammed - 8 * passedCount;
        D += 2 * (PHASE_MAX - pos.phase());
        if (pe->rammed >= 3 && pe->levers == 0 && passedCount == 0) D += 24;
    }
    return std::clamp(D, 0, 115);
}

// Applies the 50-move damping and the defensive transforms to a white-POV value.
template<bool T>
Value EvalImpl<T>::finish(Value v, bool exactDraw, int drawish) {
    v = v * (200 - std::min(pos.rule50_count(), 100)) / 200;
    if constexpr (!T) {
        ev->lastDrawishness = exactDraw ? 128 : drawish;
        if (ev->defenseOn) {
            int ve = ev->root == WHITE ? v : -v;
            if (exactDraw)
                ve = ev->drawValue;
            else if (ev->drawPull && drawish) {
                const int DV = ev->drawValue;
                ve = DV + (ve - DV) * (12800 - ev->drawPull * drawish) / 12800;
            }
            v = ev->root == WHITE ? ve : -ve;
        } else if (exactDraw)
            v = VALUE_DRAW;
    } else if (exactDraw)
        v = VALUE_DRAW;
    return std::clamp(v, -(VALUE_TB_WIN_IN_MAX_PLY - 1), VALUE_TB_WIN_IN_MAX_PLY - 1);
}

template<bool T>
Value EvalImpl<T>::value() {
    // Specialised endgames
    if (popcount(pos.pieces()) <= 6 || !more_than_one(pos.pieces(WHITE)) || !more_than_one(pos.pieces(BLACK))) {
        Value v;
        bool isDraw;
        int drawish;
        if (Endgames::probe_value(pos, v, isDraw, drawish)) {
            if constexpr (T) tr->special = true;
            return finish(v, isDraw, drawish);
        }
    }

    if (pos.is_insufficient_material()) {
        if constexpr (T) tr->special = true;
        return finish(VALUE_DRAW, true, 128);
    }

    // Pawn structure (cached outside of tracing)
    if constexpr (T) {
        pe = &localPawns;
        evaluate_pawns<true>(pos, *pe, tr);
    } else {
        pe = &ev->pawnTable[pos.pawn_key() & (PawnTableSize - 1)];
        if (pe->key != pos.pawn_key()) evaluate_pawns<false>(pos, *pe, nullptr);
    }

    init_attacks<WHITE>();
    init_attacks<BLACK>();

    Score score = pos.psq_score();
    if constexpr (T) {
        for (Bitboard b = pos.pieces(); b;) {
            Square s = pop_lsb(b);
            Piece pc = pos.piece_on(s);
            Color c = color_of(pc);
            PieceType pt = type_of(pc);
            add<T>(tr, P_PieceValue + pt - 1, c);
            add<T>(tr, P_PSQT + (pt - 1) * 64 + relative_square(c, s), c);
        }
    }

    Color stm = pos.side_to_move();
    score += stm == WHITE ? PARAM(Tempo) : -PARAM(Tempo);
    add<T>(tr, P_Tempo, stm);

    pieces<WHITE, KNIGHT>();
    pieces<BLACK, KNIGHT>();
    pieces<WHITE, BISHOP>();
    pieces<BLACK, BISHOP>();
    pieces<WHITE, ROOK>();
    pieces<BLACK, ROOK>();
    pieces<WHITE, QUEEN>();
    pieces<BLACK, QUEEN>();

    for (Color c : {WHITE, BLACK})
        if (pos.count(c, BISHOP) >= 2) {
            piecesS[c] += PARAM(BishopPair);
            add<T>(tr, P_BishopPair, c);
        }

    king_shelter<WHITE>();
    king_shelter<BLACK>();
    Score danger[COLOR_NB] = {king_danger<WHITE>(), king_danger<BLACK>()};
    threats<WHITE>();
    threats<BLACK>();
    passed<WHITE>();
    passed<BLACK>();

    // Combine, with the defensive asymmetric weights (all 100 when tracing)
    for (Color c : {WHITE, BLACK}) {
        int ks = 100, thr = 100, pas = 100, mob = 100;
        if constexpr (!T) {
            ks = ev->multKS[c];
            thr = ev->multThreats[c];
            pas = ev->multPassers[c];
            mob = ev->multMobility[c];
        }
        Score side = pe->structure[c] + piecesS[c] + scaled(mobility[c], mob) + scaled(threatsS[c], thr) +
                     scaled(pe->passedBase[c] + passedS[c], pas) + scaled(kingS[c] - danger[c], ks);
        score += c == WHITE ? side : -side;
    }

    int mg = mg_value(score), eg = eg_value(score);
    int phase = pos.phase();
    int sf = scale_factor(eg);
    Value v = (mg * phase + eg * (PHASE_MAX - phase) * sf / 64) / PHASE_MAX;

    if constexpr (T) {
        tr->phase = phase;
        tr->scale = sf;
        tr->rule50 = pos.rule50_count();
        return finish(v, false, 0);
    } else {
        bool exactDraw = sf == 0 && phase <= 2;
        int D = ev->defenseOn && ev->drawPull ? drawishness(sf) : 0;
        return finish(v, exactDraw, D);
    }
}

template class EvalImpl<true>;
template class EvalImpl<false>;

// ---------------------------------------------------------------------------
// Evaluator
// ---------------------------------------------------------------------------
Evaluator::Evaluator() : pawnTable(PawnTableSize) { clear(); }

void Evaluator::clear() {
    for (auto& e : pawnTable) e.key = 0;
}

void Evaluator::configure(Color rootColor, const DefenseConfig& cfg) {
    root = rootColor;
    defenseOn = cfg.enabled;
    drawValue = cfg.draw_value();
    drawPull = cfg.draw_pull();
    Color us = rootColor, them = ~rootColor;
    multKS[us] = cfg.own_king_safety();
    multKS[them] = 100;
    multThreats[us] = 100;
    multThreats[them] = cfg.opp_threats();
    multPassers[us] = 100;
    multPassers[them] = cfg.opp_passers();
    multMobility[us] = 100;
    multMobility[them] = cfg.opp_mobility();
}

Value Evaluator::evaluate(const Position& pos) {
    EvalImpl<false> impl(pos, this, nullptr);
    Value v = impl.value();
    return pos.side_to_move() == WHITE ? v : -v;
}

Value evaluate_trace(const Position& pos, Trace& trace) {
    std::memset(&trace, 0, sizeof(trace));
    trace.scale = 64;
    EvalImpl<true> impl(pos, nullptr, &trace);
    return impl.value();
}

int king_pressure(const Position& pos, Color c) {
    Color them = ~c;
    Square ksq = pos.king_square(c);
    Bitboard zone = attacks_bb<KING>(ksq) | square_bb(ksq);
    Bitboard occ = pos.pieces();
    int units = 0;
    for (Bitboard b = pos.pieces(them, KNIGHT); b;)
        if (attacks_bb<KNIGHT>(pop_lsb(b)) & zone) units += 2;
    for (Bitboard b = pos.pieces(them, BISHOP); b;)
        if (attacks_bb<BISHOP>(pop_lsb(b), occ) & zone) units += 2;
    for (Bitboard b = pos.pieces(them, ROOK); b;)
        if (attacks_bb<ROOK>(pop_lsb(b), occ) & zone) units += 3;
    for (Bitboard b = pos.pieces(them, QUEEN); b;) {
        Square s = pop_lsb(b);
        if (attacks_bb<QUEEN>(s, occ) & zone) units += 5;
        else if (distance(s, ksq) <= 3) units += 2;
    }
    return units;
}

std::string describe(const Position& pos, Evaluator& ev) {
    std::ostringstream ss;
    Value v = ev.evaluate(pos);
    Value white = pos.side_to_move() == WHITE ? v : -v;
    ss << "Evaluation (white's view): " << std::showpos << std::fixed << std::setprecision(2) << white / 100.0
       << std::noshowpos << "\nPhase: " << pos.phase() << "/24"
       << "\nDrawishness: " << ev.drawishness() << "/128"
       << "\nKing pressure: white " << king_pressure(pos, WHITE) << ", black " << king_pressure(pos, BLACK);
    return ss.str();
}

}  // namespace Eval
}  // namespace teko
