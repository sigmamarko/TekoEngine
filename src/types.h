// TekoEngine - a defensive chess engine
// types.h: basic types, squares, pieces, moves, values and packed scores.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace teko {

using Bitboard = uint64_t;
using Key = uint64_t;

constexpr int MAX_PLY = 128;   // maximum search ply
constexpr int MAX_MOVES = 256; // maximum legal moves in any position

enum Color : int { WHITE = 0, BLACK = 1, COLOR_NB = 2 };
constexpr Color operator~(Color c) { return Color(c ^ 1); }

enum PieceType : int {
    NO_PIECE_TYPE = 0, ALL_PIECES = 0,
    PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING,
    PIECE_TYPE_NB = 7
};

enum Piece : int {
    NO_PIECE = 0,
    W_PAWN = 1, W_KNIGHT, W_BISHOP, W_ROOK, W_QUEEN, W_KING,
    B_PAWN = 9, B_KNIGHT, B_BISHOP, B_ROOK, B_QUEEN, B_KING,
    PIECE_NB = 16
};

constexpr Piece make_piece(Color c, PieceType pt) { return Piece((c << 3) + pt); }
constexpr PieceType type_of(Piece p) { return PieceType(p & 7); }
constexpr Color color_of(Piece p) { return Color(p >> 3); }

// clang-format off
enum Square : int {
    SQ_A1, SQ_B1, SQ_C1, SQ_D1, SQ_E1, SQ_F1, SQ_G1, SQ_H1,
    SQ_A2, SQ_B2, SQ_C2, SQ_D2, SQ_E2, SQ_F2, SQ_G2, SQ_H2,
    SQ_A3, SQ_B3, SQ_C3, SQ_D3, SQ_E3, SQ_F3, SQ_G3, SQ_H3,
    SQ_A4, SQ_B4, SQ_C4, SQ_D4, SQ_E4, SQ_F4, SQ_G4, SQ_H4,
    SQ_A5, SQ_B5, SQ_C5, SQ_D5, SQ_E5, SQ_F5, SQ_G5, SQ_H5,
    SQ_A6, SQ_B6, SQ_C6, SQ_D6, SQ_E6, SQ_F6, SQ_G6, SQ_H6,
    SQ_A7, SQ_B7, SQ_C7, SQ_D7, SQ_E7, SQ_F7, SQ_G7, SQ_H7,
    SQ_A8, SQ_B8, SQ_C8, SQ_D8, SQ_E8, SQ_F8, SQ_G8, SQ_H8,
    SQ_NONE = 64,
    SQUARE_NB = 64
};
// clang-format on

enum File : int { FILE_A, FILE_B, FILE_C, FILE_D, FILE_E, FILE_F, FILE_G, FILE_H, FILE_NB };
enum Rank : int { RANK_1, RANK_2, RANK_3, RANK_4, RANK_5, RANK_6, RANK_7, RANK_8, RANK_NB };

enum Direction : int {
    NORTH = 8, EAST = 1, SOUTH = -8, WEST = -1,
    NORTH_EAST = 9, NORTH_WEST = 7, SOUTH_EAST = -7, SOUTH_WEST = -9
};

#define TEKO_INCR_OPERATORS(T)                                                \
    inline T& operator++(T& d) { return d = T(int(d) + 1); }                  \
    inline T& operator--(T& d) { return d = T(int(d) - 1); }
TEKO_INCR_OPERATORS(Square)
TEKO_INCR_OPERATORS(File)
TEKO_INCR_OPERATORS(Rank)
TEKO_INCR_OPERATORS(PieceType)
#undef TEKO_INCR_OPERATORS

constexpr Square operator+(Square s, Direction d) { return Square(int(s) + int(d)); }
constexpr Square operator-(Square s, Direction d) { return Square(int(s) - int(d)); }
inline Square& operator+=(Square& s, Direction d) { return s = s + d; }
inline Square& operator-=(Square& s, Direction d) { return s = s - d; }
constexpr Direction operator*(int i, Direction d) { return Direction(i * int(d)); }

constexpr bool is_ok(Square s) { return s >= SQ_A1 && s <= SQ_H8; }
constexpr Square make_square(File f, Rank r) { return Square((r << 3) + f); }
constexpr File file_of(Square s) { return File(s & 7); }
constexpr Rank rank_of(Square s) { return Rank(s >> 3); }
constexpr Square flip_rank(Square s) { return Square(s ^ SQ_A8); }
constexpr Square relative_square(Color c, Square s) { return Square(s ^ (c * 56)); }
constexpr Rank relative_rank(Color c, Rank r) { return Rank(r ^ (c * 7)); }
constexpr Rank relative_rank(Color c, Square s) { return relative_rank(c, rank_of(s)); }
constexpr Direction pawn_push(Color c) { return c == WHITE ? NORTH : SOUTH; }

enum CastlingRights : int {
    NO_CASTLING = 0,
    WHITE_OO = 1, WHITE_OOO = 2, BLACK_OO = 4, BLACK_OOO = 8,
    KING_SIDE = WHITE_OO | BLACK_OO,
    QUEEN_SIDE = WHITE_OOO | BLACK_OOO,
    WHITE_CASTLING = WHITE_OO | WHITE_OOO,
    BLACK_CASTLING = BLACK_OO | BLACK_OOO,
    ANY_CASTLING = 15,
    CASTLING_RIGHT_NB = 16
};

// A move is 16 bits: bits 0-5 destination, 6-11 origin, 12-13 promotion piece
// (KNIGHT..QUEEN minus KNIGHT), 14-15 special move flag. Castling is encoded as
// the king moving two squares (e1g1, e1c1, e8g8, e8c8).
enum MoveType : int { NORMAL = 0, PROMOTION = 1 << 14, EN_PASSANT = 2 << 14, CASTLING = 3 << 14 };

using Move = uint16_t;
constexpr Move MOVE_NONE = 0;
constexpr Move MOVE_NULL = 65;

constexpr Square from_sq(Move m) { return Square((m >> 6) & 0x3F); }
constexpr Square to_sq(Move m) { return Square(m & 0x3F); }
constexpr int from_to(Move m) { return m & 0xFFF; }
constexpr MoveType type_of(Move m) { return MoveType(m & (3 << 14)); }
constexpr PieceType promotion_type(Move m) { return PieceType(((m >> 12) & 3) + KNIGHT); }
constexpr Move make_move(Square from, Square to) { return Move((from << 6) + to); }
template<MoveType T>
constexpr Move make(Square from, Square to, PieceType pt = KNIGHT) {
    return Move(T + ((pt - KNIGHT) << 12) + (from << 6) + to);
}
// MOVE_NONE and MOVE_NULL have the same origin and destination square.
constexpr bool is_ok(Move m) { return from_sq(m) != to_sq(m); }

using Value = int;
constexpr Value VALUE_ZERO = 0;
constexpr Value VALUE_DRAW = 0;
constexpr Value VALUE_MATE = 32000;
constexpr Value VALUE_INFINITE = 32001;
constexpr Value VALUE_NONE = 32002;
constexpr Value VALUE_MATE_IN_MAX_PLY = VALUE_MATE - MAX_PLY;
constexpr Value VALUE_MATED_IN_MAX_PLY = -VALUE_MATE_IN_MAX_PLY;
constexpr Value VALUE_TB_WIN = VALUE_MATE_IN_MAX_PLY - 1;
constexpr Value VALUE_TB_WIN_IN_MAX_PLY = VALUE_TB_WIN - MAX_PLY;
constexpr Value VALUE_TB_LOSS_IN_MAX_PLY = -VALUE_TB_WIN_IN_MAX_PLY;
constexpr Value VALUE_KNOWN_WIN = 10000;  // specialised endgame wins

constexpr Value mate_in(int ply) { return VALUE_MATE - ply; }
constexpr Value mated_in(int ply) { return -VALUE_MATE + ply; }
constexpr bool is_decisive(Value v) { return v >= VALUE_TB_WIN_IN_MAX_PLY || v <= VALUE_TB_LOSS_IN_MAX_PLY; }
constexpr bool is_mate_score(Value v) { return v >= VALUE_MATE_IN_MAX_PLY || v <= VALUE_MATED_IN_MAX_PLY; }

// Fixed piece values used by SEE, move ordering and material bookkeeping.
// (The tunable evaluation weights live in params.h.)
constexpr Value PawnValue = 100;
constexpr Value KnightValue = 320;
constexpr Value BishopValue = 330;
constexpr Value RookValue = 500;
constexpr Value QueenValue = 950;

constexpr Value PieceValue[PIECE_NB] = {
    0, PawnValue, KnightValue, BishopValue, RookValue, QueenValue, 0, 0,
    0, PawnValue, KnightValue, BishopValue, RookValue, QueenValue, 0, 0};

// Game phase weights (24 = full opening material).
constexpr int PhaseWeight[PIECE_TYPE_NB] = {0, 0, 1, 1, 2, 4, 0};
constexpr int PHASE_MAX = 24;

// A Score packs a middlegame and an endgame value into one int:
// the endgame value in the upper 16 bits, the middlegame value in the lower 16.
using Score = int;
constexpr Score SCORE_ZERO = 0;
constexpr Score make_score(int mg, int eg) { return int((unsigned int)eg << 16) + mg; }
inline int eg_value(Score s) {
    union { uint16_t u; int16_t s; } eg = {uint16_t(unsigned(s + 0x8000) >> 16)};
    return eg.s;
}
inline int mg_value(Score s) {
    union { uint16_t u; int16_t s; } mg = {uint16_t(unsigned(s))};
    return mg.s;
}
#define S(mg, eg) make_score(mg, eg)

}  // namespace teko
