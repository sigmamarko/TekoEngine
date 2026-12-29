// TekoEngine - bitboard.h: bitboard constants, attack tables and magic lookups.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

#include "types.h"

namespace teko {

constexpr Bitboard FileABB = 0x0101010101010101ULL;
constexpr Bitboard FileBBB = FileABB << 1;
constexpr Bitboard FileCBB = FileABB << 2;
constexpr Bitboard FileDBB = FileABB << 3;
constexpr Bitboard FileEBB = FileABB << 4;
constexpr Bitboard FileFBB = FileABB << 5;
constexpr Bitboard FileGBB = FileABB << 6;
constexpr Bitboard FileHBB = FileABB << 7;

constexpr Bitboard Rank1BB = 0xFFULL;
constexpr Bitboard Rank2BB = Rank1BB << 8;
constexpr Bitboard Rank3BB = Rank1BB << 16;
constexpr Bitboard Rank4BB = Rank1BB << 24;
constexpr Bitboard Rank5BB = Rank1BB << 32;
constexpr Bitboard Rank6BB = Rank1BB << 40;
constexpr Bitboard Rank7BB = Rank1BB << 48;
constexpr Bitboard Rank8BB = Rank1BB << 56;

constexpr Bitboard DarkSquares = 0xAA55AA55AA55AA55ULL;
constexpr Bitboard LightSquares = ~DarkSquares;
constexpr Bitboard QueenSide = FileABB | FileBBB | FileCBB | FileDBB;
constexpr Bitboard KingSide = FileEBB | FileFBB | FileGBB | FileHBB;
constexpr Bitboard CenterFiles = FileCBB | FileDBB | FileEBB | FileFBB;
constexpr Bitboard Center = (FileDBB | FileEBB) & (Rank4BB | Rank5BB);

extern uint8_t SquareDistance[SQUARE_NB][SQUARE_NB];
extern Bitboard BetweenBB[SQUARE_NB][SQUARE_NB];  // strictly between, if aligned
extern Bitboard LineBB[SQUARE_NB][SQUARE_NB];     // full line through both, if aligned
extern Bitboard PseudoAttacks[PIECE_TYPE_NB][SQUARE_NB];
extern Bitboard PawnAttacks[COLOR_NB][SQUARE_NB];
extern Bitboard ForwardFileBB[COLOR_NB][SQUARE_NB];
extern Bitboard PawnAttackSpan[COLOR_NB][SQUARE_NB];
extern Bitboard PassedPawnSpan[COLOR_NB][SQUARE_NB];
extern Bitboard AdjacentFilesBB[FILE_NB];
extern Bitboard KingFlank[FILE_NB];

struct Magic {
    Bitboard mask;
    Bitboard magic;
    Bitboard* attacks;
    unsigned shift;
    unsigned index(Bitboard occupied) const { return unsigned(((occupied & mask) * magic) >> shift); }
};

extern Magic RookMagics[SQUARE_NB];
extern Magic BishopMagics[SQUARE_NB];

constexpr Bitboard square_bb(Square s) { return 1ULL << s; }

inline int popcount(Bitboard b) { return __builtin_popcountll(b); }
inline Square lsb(Bitboard b) {
    assert(b);
    return Square(__builtin_ctzll(b));
}
inline Square msb(Bitboard b) {
    assert(b);
    return Square(63 ^ __builtin_clzll(b));
}
inline Square pop_lsb(Bitboard& b) {
    Square s = lsb(b);
    b &= b - 1;
    return s;
}
constexpr bool more_than_one(Bitboard b) { return b & (b - 1); }

constexpr Bitboard file_bb(File f) { return FileABB << f; }
constexpr Bitboard file_bb(Square s) { return file_bb(file_of(s)); }
constexpr Bitboard rank_bb(Rank r) { return Rank1BB << (8 * r); }
constexpr Bitboard rank_bb(Square s) { return rank_bb(rank_of(s)); }

template<Direction D>
constexpr Bitboard shift(Bitboard b) {
    return D == NORTH        ? b << 8
         : D == SOUTH        ? b >> 8
         : D == NORTH + NORTH ? b << 16
         : D == SOUTH + SOUTH ? b >> 16
         : D == EAST         ? (b & ~FileHBB) << 1
         : D == WEST         ? (b & ~FileABB) >> 1
         : D == NORTH_EAST   ? (b & ~FileHBB) << 9
         : D == NORTH_WEST   ? (b & ~FileABB) << 7
         : D == SOUTH_EAST   ? (b & ~FileHBB) >> 7
         : D == SOUTH_WEST   ? (b & ~FileABB) >> 9
                             : 0;
}

template<Color C>
constexpr Bitboard pawn_attacks_bb(Bitboard b) {
    return C == WHITE ? shift<NORTH_WEST>(b) | shift<NORTH_EAST>(b)
                      : shift<SOUTH_WEST>(b) | shift<SOUTH_EAST>(b);
}
inline Bitboard pawn_attacks_bb(Color c, Bitboard b) {
    return c == WHITE ? pawn_attacks_bb<WHITE>(b) : pawn_attacks_bb<BLACK>(b);
}
inline Bitboard pawn_attacks_bb(Color c, Square s) { return PawnAttacks[c][s]; }

// Squares attacked by two pawns of the given colour.
template<Color C>
constexpr Bitboard pawn_double_attacks_bb(Bitboard b) {
    return C == WHITE ? shift<NORTH_WEST>(b) & shift<NORTH_EAST>(b)
                      : shift<SOUTH_WEST>(b) & shift<SOUTH_EAST>(b);
}

inline int distance(Square a, Square b) { return SquareDistance[a][b]; }
inline int file_distance(Square a, Square b) { return std::abs(file_of(a) - file_of(b)); }
inline int rank_distance(Square a, Square b) { return std::abs(rank_of(a) - rank_of(b)); }
inline Bitboard between_bb(Square a, Square b) { return BetweenBB[a][b]; }
inline Bitboard line_bb(Square a, Square b) { return LineBB[a][b]; }
inline bool aligned(Square a, Square b, Square c) { return LineBB[a][b] & square_bb(c); }

inline Bitboard forward_ranks_bb(Color c, Square s) {
    return c == WHITE ? ~Rank1BB << 8 * rank_of(s) : ~Rank8BB >> 8 * (RANK_8 - rank_of(s));
}
inline Bitboard forward_file_bb(Color c, Square s) { return ForwardFileBB[c][s]; }
inline Bitboard pawn_attack_span(Color c, Square s) { return PawnAttackSpan[c][s]; }
inline Bitboard passed_pawn_span(Color c, Square s) { return PassedPawnSpan[c][s]; }
inline Bitboard adjacent_files_bb(Square s) { return AdjacentFilesBB[file_of(s)]; }

template<PieceType Pt>
inline Bitboard attacks_bb(Square s) {
    static_assert(Pt != PAWN, "use pawn_attacks_bb");
    return PseudoAttacks[Pt][s];
}

template<PieceType Pt>
inline Bitboard attacks_bb(Square s, Bitboard occupied) {
    static_assert(Pt != PAWN, "use pawn_attacks_bb");
    switch (Pt) {
    case BISHOP: return BishopMagics[s].attacks[BishopMagics[s].index(occupied)];
    case ROOK: return RookMagics[s].attacks[RookMagics[s].index(occupied)];
    case QUEEN: return attacks_bb<BISHOP>(s, occupied) | attacks_bb<ROOK>(s, occupied);
    default: return PseudoAttacks[Pt][s];
    }
}

inline Bitboard attacks_bb(PieceType pt, Square s, Bitboard occupied) {
    assert(pt != PAWN);
    switch (pt) {
    case BISHOP: return attacks_bb<BISHOP>(s, occupied);
    case ROOK: return attacks_bb<ROOK>(s, occupied);
    case QUEEN: return attacks_bb<QUEEN>(s, occupied);
    default: return PseudoAttacks[pt][s];
    }
}

namespace Bitboards {
void init();
std::string pretty(Bitboard b);
}  // namespace Bitboards

}  // namespace teko
