// TekoEngine - bitboard.cpp: attack table initialisation and magic number search.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "bitboard.h"

#include <algorithm>

#include "misc.h"

namespace teko {

uint8_t SquareDistance[SQUARE_NB][SQUARE_NB];
Bitboard BetweenBB[SQUARE_NB][SQUARE_NB];
Bitboard LineBB[SQUARE_NB][SQUARE_NB];
Bitboard PseudoAttacks[PIECE_TYPE_NB][SQUARE_NB];
Bitboard PawnAttacks[COLOR_NB][SQUARE_NB];
Bitboard ForwardFileBB[COLOR_NB][SQUARE_NB];
Bitboard PawnAttackSpan[COLOR_NB][SQUARE_NB];
Bitboard PassedPawnSpan[COLOR_NB][SQUARE_NB];
Bitboard AdjacentFilesBB[FILE_NB];
Bitboard KingFlank[FILE_NB];

Magic RookMagics[SQUARE_NB];
Magic BishopMagics[SQUARE_NB];

namespace {

Bitboard RookTable[0x19000];   // rook attacks, indexed by magic
Bitboard BishopTable[0x1480];  // bishop attacks, indexed by magic

// Returns the bitboard of the target square if it is on the board (used to
// build the non-sliding attack tables without wrap-around).
Bitboard safe_destination(Square s, int step) {
    Square to = Square(s + step);
    return is_ok(to) && distance(s, to) <= 2 ? square_bb(to) : 0;
}

Bitboard sliding_attack(PieceType pt, Square sq, Bitboard occupied) {
    Bitboard attacks = 0;
    const Direction RookDirections[4] = {NORTH, SOUTH, EAST, WEST};
    const Direction BishopDirections[4] = {NORTH_EAST, SOUTH_EAST, SOUTH_WEST, NORTH_WEST};
    for (Direction d : (pt == ROOK ? RookDirections : BishopDirections)) {
        Square s = sq;
        while (safe_destination(s, d)) {
            s += d;
            attacks |= square_bb(s);
            if (occupied & square_bb(s)) break;
        }
    }
    return attacks;
}

// Finds magic numbers with a fixed-seed PRNG so start-up is deterministic.
void init_magics(PieceType pt, Bitboard table[], Magic magics[]) {
    // Seeds that find magics quickly, one per rank.
    const uint64_t seeds[RANK_NB] = {728, 10316, 55013, 32803, 12281, 15100, 16645, 255};
    Bitboard occupancy[4096], reference[4096];
    int epoch[4096] = {}, cnt = 0;
    int size = 0;

    for (Square s = SQ_A1; s <= SQ_H8; ++s) {
        // Board edges are not part of the relevant occupancy unless the
        // slider is on that edge.
        Bitboard edges = ((Rank1BB | Rank8BB) & ~rank_bb(s)) | ((FileABB | FileHBB) & ~file_bb(s));
        Magic& m = magics[s];
        m.mask = sliding_attack(pt, s, 0) & ~edges;
        m.shift = 64 - popcount(m.mask);
        m.attacks = s == SQ_A1 ? table : magics[s - 1].attacks + size;

        // Enumerate all subsets of the mask (Carry-Rippler).
        Bitboard b = 0;
        size = 0;
        do {
            occupancy[size] = b;
            reference[size] = sliding_attack(pt, s, b);
            size++;
            b = (b - m.mask) & m.mask;
        } while (b);

        PRNG rng(seeds[rank_of(s)]);
        for (int i = 0; i < size;) {
            for (m.magic = 0; popcount((m.magic * m.mask) >> 56) < 6;)
                m.magic = rng.sparse_rand();
            // Verify the magic maps every occupancy to a consistent slot. The
            // epoch trick avoids clearing the table between attempts.
            for (++cnt, i = 0; i < size; ++i) {
                unsigned idx = m.index(occupancy[i]);
                if (epoch[idx] < cnt) {
                    epoch[idx] = cnt;
                    m.attacks[idx] = reference[i];
                } else if (m.attacks[idx] != reference[i])
                    break;
            }
        }
    }
}

}  // namespace

void Bitboards::init() {
    for (Square s1 = SQ_A1; s1 <= SQ_H8; ++s1)
        for (Square s2 = SQ_A1; s2 <= SQ_H8; ++s2)
            SquareDistance[s1][s2] = uint8_t(std::max(file_distance(s1, s2), rank_distance(s1, s2)));

    for (File f = FILE_A; f <= FILE_H; ++f)
        AdjacentFilesBB[f] = (f > FILE_A ? file_bb(File(f - 1)) : 0) | (f < FILE_H ? file_bb(File(f + 1)) : 0);

    KingFlank[FILE_A] = QueenSide ^ FileDBB;
    KingFlank[FILE_B] = QueenSide;
    KingFlank[FILE_C] = QueenSide;
    KingFlank[FILE_D] = CenterFiles;
    KingFlank[FILE_E] = CenterFiles;
    KingFlank[FILE_F] = KingSide;
    KingFlank[FILE_G] = KingSide;
    KingFlank[FILE_H] = KingSide ^ FileEBB;

    for (Square s = SQ_A1; s <= SQ_H8; ++s) {
        PawnAttacks[WHITE][s] = pawn_attacks_bb<WHITE>(square_bb(s));
        PawnAttacks[BLACK][s] = pawn_attacks_bb<BLACK>(square_bb(s));

        for (int step : {-9, -8, -7, -1, 1, 7, 8, 9})
            PseudoAttacks[KING][s] |= safe_destination(s, step);
        for (int step : {-17, -15, -10, -6, 6, 10, 15, 17})
            PseudoAttacks[KNIGHT][s] |= safe_destination(s, step);
    }

    init_magics(ROOK, RookTable, RookMagics);
    init_magics(BISHOP, BishopTable, BishopMagics);

    for (Square s1 = SQ_A1; s1 <= SQ_H8; ++s1) {
        PseudoAttacks[BISHOP][s1] = attacks_bb<BISHOP>(s1, 0);
        PseudoAttacks[ROOK][s1] = attacks_bb<ROOK>(s1, 0);
        PseudoAttacks[QUEEN][s1] = PseudoAttacks[BISHOP][s1] | PseudoAttacks[ROOK][s1];

        for (PieceType pt : {BISHOP, ROOK})
            for (Square s2 = SQ_A1; s2 <= SQ_H8; ++s2) {
                if (!(PseudoAttacks[pt][s1] & square_bb(s2))) continue;
                LineBB[s1][s2] = (attacks_bb(pt, s1, 0) & attacks_bb(pt, s2, 0)) | square_bb(s1) | square_bb(s2);
                BetweenBB[s1][s2] = attacks_bb(pt, s1, square_bb(s2)) & attacks_bb(pt, s2, square_bb(s1));
            }

        for (Color c : {WHITE, BLACK}) {
            ForwardFileBB[c][s1] = forward_ranks_bb(c, s1) & file_bb(s1);
            PawnAttackSpan[c][s1] = forward_ranks_bb(c, s1) & adjacent_files_bb(s1);
            PassedPawnSpan[c][s1] = ForwardFileBB[c][s1] | PawnAttackSpan[c][s1];
        }
    }
}

std::string Bitboards::pretty(Bitboard b) {
    std::string s = "+---+---+---+---+---+---+---+---+\n";
    for (Rank r = RANK_8; r >= RANK_1; --r) {
        for (File f = FILE_A; f <= FILE_H; ++f)
            s += (b & square_bb(make_square(f, r))) ? "| X " : "|   ";
        s += "| " + std::to_string(1 + r) + "\n+---+---+---+---+---+---+---+---+\n";
    }
    s += "  a   b   c   d   e   f   g   h\n";
    return s;
}

}  // namespace teko
