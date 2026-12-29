// TekoEngine - movepick.h: staged move ordering and history tables.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <cstring>

#include "movegen.h"
#include "position.h"
#include "types.h"

namespace teko {

constexpr int HISTORY_MAX = 16384;

// History entries saturate at +-HISTORY_MAX using the "gravity" update.
template<typename T>
inline void update_history(T& entry, int bonus) {
    bonus = std::clamp(bonus, -HISTORY_MAX, HISTORY_MAX);
    entry += bonus - entry * std::abs(bonus) / HISTORY_MAX;
}

using ButterflyHistory = int16_t[COLOR_NB][SQUARE_NB * SQUARE_NB];      // [color][from_to]
using CaptureHistory = int16_t[PIECE_NB][SQUARE_NB][PIECE_TYPE_NB];     // [piece][to][captured]
using PieceToHistory = int16_t[PIECE_NB][SQUARE_NB];                    // [piece][to]
using ContinuationHistory = PieceToHistory[PIECE_NB][SQUARE_NB];        // [prev piece][prev to]
using CounterMoveTable = Move[PIECE_NB][SQUARE_NB];

class MovePicker {
  public:
    // Main search
    MovePicker(const Position& pos, Move ttMove, int depth, const ButterflyHistory* mh, const CaptureHistory* ch,
               const PieceToHistory** contHist, const Move* killers, Move counterMove);
    // Quiescence search (quiet checks are generated when `checks` is true)
    MovePicker(const Position& pos, Move ttMove, const ButterflyHistory* mh, const CaptureHistory* ch,
               const PieceToHistory** contHist, bool checks);

    Move next_move(bool skipQuiets = false);

  private:
    template<GenType T>
    void score();

    const Position& pos;
    const ButterflyHistory* mainHistory;
    const CaptureHistory* captureHistory;
    const PieceToHistory** continuationHistory;
    Move ttMove;
    Move refutations[3];  // killer 1, killer 2, counter move
    int refIdx = 0;
    int stage;
    int depth;
    bool genChecks = false;
    ExtMove *cur, *endMoves, *endBadCaptures;
    ExtMove moves[MAX_MOVES];
};

}  // namespace teko
