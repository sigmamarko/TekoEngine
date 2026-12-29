// TekoEngine - movegen.cpp
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "movegen.h"

namespace teko {

namespace {

template<GenType Type, Direction D, bool Enemy>
ExtMove* make_promotions(ExtMove* moveList, Square to) {
    constexpr bool all = Type == EVASIONS || Type == NON_EVASIONS;
    if constexpr (Type == CAPTURES || all)
        (moveList++)->move = make<PROMOTION>(to - D, to, QUEEN);
    if constexpr ((Type == CAPTURES && Enemy) || (Type == QUIETS && !Enemy) || all) {
        (moveList++)->move = make<PROMOTION>(to - D, to, ROOK);
        (moveList++)->move = make<PROMOTION>(to - D, to, BISHOP);
        (moveList++)->move = make<PROMOTION>(to - D, to, KNIGHT);
    }
    return moveList;
}

template<Color Us, GenType Type>
ExtMove* generate_pawn_moves(const Position& pos, ExtMove* moveList, Bitboard target) {
    constexpr Color Them = ~Us;
    constexpr Bitboard TRank7BB = (Us == WHITE ? Rank7BB : Rank2BB);
    constexpr Bitboard TRank3BB = (Us == WHITE ? Rank3BB : Rank6BB);
    constexpr Direction Up = pawn_push(Us);
    constexpr Direction UpRight = (Us == WHITE ? NORTH_EAST : SOUTH_WEST);
    constexpr Direction UpLeft = (Us == WHITE ? NORTH_WEST : SOUTH_EAST);

    const Bitboard emptySquares = ~pos.pieces();
    const Bitboard enemies = Type == EVASIONS ? pos.checkers() : pos.pieces(Them);

    Bitboard pawnsOn7 = pos.pieces(Us, PAWN) & TRank7BB;
    Bitboard pawnsNotOn7 = pos.pieces(Us, PAWN) & ~TRank7BB;

    // Single and double pushes (no promotions)
    if constexpr (Type != CAPTURES) {
        Bitboard b1 = shift<Up>(pawnsNotOn7) & emptySquares;
        Bitboard b2 = shift<Up>(b1 & TRank3BB) & emptySquares;
        if constexpr (Type == EVASIONS) {  // only blocking squares
            b1 &= target;
            b2 &= target;
        }
        while (b1) {
            Square to = pop_lsb(b1);
            (moveList++)->move = make_move(to - Up, to);
        }
        while (b2) {
            Square to = pop_lsb(b2);
            (moveList++)->move = make_move(to - Up - Up, to);
        }
    }

    // Promotions and underpromotions
    if (pawnsOn7) {
        Bitboard b1 = shift<UpRight>(pawnsOn7) & enemies;
        Bitboard b2 = shift<UpLeft>(pawnsOn7) & enemies;
        Bitboard b3 = shift<Up>(pawnsOn7) & emptySquares;
        if constexpr (Type == EVASIONS) b3 &= target;
        while (b1) moveList = make_promotions<Type, UpRight, true>(moveList, pop_lsb(b1));
        while (b2) moveList = make_promotions<Type, UpLeft, true>(moveList, pop_lsb(b2));
        while (b3) moveList = make_promotions<Type, Up, false>(moveList, pop_lsb(b3));
    }

    // Standard and en passant captures
    if constexpr (Type == CAPTURES || Type == EVASIONS || Type == NON_EVASIONS) {
        Bitboard b1 = shift<UpRight>(pawnsNotOn7) & enemies;
        Bitboard b2 = shift<UpLeft>(pawnsNotOn7) & enemies;
        while (b1) {
            Square to = pop_lsb(b1);
            (moveList++)->move = make_move(to - UpRight, to);
        }
        while (b2) {
            Square to = pop_lsb(b2);
            (moveList++)->move = make_move(to - UpLeft, to);
        }
        if (pos.ep_square() != SQ_NONE) {
            // An en passant capture cannot resolve a discovered check through
            // the pawn's original square.
            if (Type == EVASIONS && (target & square_bb(pos.ep_square() + Up))) return moveList;
            b1 = pawnsNotOn7 & pawn_attacks_bb(Them, pos.ep_square());
            while (b1) (moveList++)->move = make<EN_PASSANT>(pop_lsb(b1), pos.ep_square());
        }
    }
    return moveList;
}

template<Color Us, PieceType Pt>
ExtMove* generate_moves(const Position& pos, ExtMove* moveList, Bitboard target) {
    Bitboard bb = pos.pieces(Us, Pt);
    while (bb) {
        Square from = pop_lsb(bb);
        Bitboard b = attacks_bb<Pt>(from, pos.pieces()) & target;
        while (b) (moveList++)->move = make_move(from, pop_lsb(b));
    }
    return moveList;
}

template<Color Us, GenType Type>
ExtMove* generate_all(const Position& pos, ExtMove* moveList) {
    const Square ksq = pos.king_square(Us);
    Bitboard target = 0;

    // Only king moves can answer a double check
    if (Type != EVASIONS || !more_than_one(pos.checkers())) {
        target = Type == EVASIONS     ? between_bb(ksq, lsb(pos.checkers())) | pos.checkers()
               : Type == NON_EVASIONS ? ~pos.pieces(Us)
               : Type == CAPTURES     ? pos.pieces(~Us)
                                      : ~pos.pieces();  // QUIETS
        moveList = generate_pawn_moves<Us, Type>(pos, moveList, target);
        moveList = generate_moves<Us, KNIGHT>(pos, moveList, target);
        moveList = generate_moves<Us, BISHOP>(pos, moveList, target);
        moveList = generate_moves<Us, ROOK>(pos, moveList, target);
        moveList = generate_moves<Us, QUEEN>(pos, moveList, target);
    }

    Bitboard b = attacks_bb<KING>(ksq) & (Type == EVASIONS ? ~pos.pieces(Us) : target);
    while (b) (moveList++)->move = make_move(ksq, pop_lsb(b));

    if constexpr (Type == QUIETS || Type == NON_EVASIONS) {
        constexpr CastlingRights OO = Us == WHITE ? WHITE_OO : BLACK_OO;
        constexpr CastlingRights OOO = Us == WHITE ? WHITE_OOO : BLACK_OOO;
        if (pos.can_castle(OO) && !pos.castling_impeded(OO))
            (moveList++)->move = make<CASTLING>(ksq, relative_square(Us, SQ_G1));
        if (pos.can_castle(OOO) && !pos.castling_impeded(OOO))
            (moveList++)->move = make<CASTLING>(ksq, relative_square(Us, SQ_C1));
    }
    return moveList;
}

}  // namespace

template<GenType Type>
ExtMove* generate(const Position& pos, ExtMove* moveList) {
    static_assert(Type != LEGAL, "Unsupported type in generate()");
    assert((Type == EVASIONS) == bool(pos.checkers()));
    return pos.side_to_move() == WHITE ? generate_all<WHITE, Type>(pos, moveList)
                                       : generate_all<BLACK, Type>(pos, moveList);
}

template ExtMove* generate<CAPTURES>(const Position&, ExtMove*);
template ExtMove* generate<QUIETS>(const Position&, ExtMove*);
template ExtMove* generate<EVASIONS>(const Position&, ExtMove*);
template ExtMove* generate<NON_EVASIONS>(const Position&, ExtMove*);

template<>
ExtMove* generate<LEGAL>(const Position& pos, ExtMove* moveList) {
    Color us = pos.side_to_move();
    Bitboard pinned = pos.blockers_for_king(us) & pos.pieces(us);
    Square ksq = pos.king_square(us);
    ExtMove* cur = moveList;

    moveList = pos.checkers() ? generate<EVASIONS>(pos, moveList) : generate<NON_EVASIONS>(pos, moveList);
    while (cur != moveList)
        if (((pinned & square_bb(from_sq(cur->move))) || from_sq(cur->move) == ksq ||
             type_of(cur->move) == EN_PASSANT) &&
            !pos.legal(cur->move))
            cur->move = (--moveList)->move;
        else
            ++cur;
    return moveList;
}

uint64_t perft(Position& pos, int depth) {
    if (depth <= 0) return 1;
    MoveList<LEGAL> ml(pos);
    if (depth == 1) return ml.size();
    uint64_t nodes = 0;
    for (const auto& em : ml) {
        pos.do_move(em.move);
        nodes += perft(pos, depth - 1);
        pos.undo_move(em.move);
    }
    return nodes;
}

}  // namespace teko
