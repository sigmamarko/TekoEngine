// TekoEngine - eval.h: hand-crafted, tapered evaluation with the defensive
// transforms (asymmetric safety weights and draw-aware scoring).
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

#include "params.h"
#include "position.h"
#include "types.h"

namespace teko {

struct DefenseConfig;

namespace Eval {

// Rebuilds the incremental piece-square tables from Params.
void init();

// Feature coefficients of one position, used by the Texel tuner.
struct Trace {
    int16_t coef[NUM_PARAMS][COLOR_NB];
    bool ksActive[COLOR_NB];  // king danger formula applied to this colour's king
    int phase;                // 0..24
    int scale;                // endgame scale factor, 0..64
    int rule50;
    bool special;             // value came from a specialised endgame function
};

struct PawnEntry {
    Key key;
    Score structure[COLOR_NB];
    Score passedBase[COLOR_NB];
    Bitboard passed[COLOR_NB];
    Bitboard attacks[COLOR_NB];
    Bitboard attackSpan[COLOR_NB];
    int8_t symmetricFiles, asymmetricFiles, rammed, levers;
};

// Per-thread evaluator: owns the pawn hash table and the defensive settings
// of the current search.
class Evaluator {
  public:
    Evaluator();
    void clear();

    // Prepares the defensive layer for a search in which `root` is the
    // engine's colour.
    void configure(Color root, const DefenseConfig& cfg);

    // Static evaluation from the side to move's point of view.
    Value evaluate(const Position& pos);

    // Draw score for the side to move (DrawValue from the engine's view).
    Value draw_value(Color stm) const { return stm == root ? drawValue : -drawValue; }
    Color root_color() const { return root; }

    // Information about the last evaluate() call
    int drawishness() const { return lastDrawishness; }  // 0..128

  private:
    template<bool T>
    friend class EvalImpl;

    std::vector<PawnEntry> pawnTable;
    Color root = WHITE;
    bool defenseOn = false;
    int drawValue = 0, drawPull = 0;
    int multKS[COLOR_NB] = {100, 100};
    int multThreats[COLOR_NB] = {100, 100};
    int multPassers[COLOR_NB] = {100, 100};
    int multMobility[COLOR_NB] = {100, 100};
    int lastDrawishness = 0;
};

// Evaluation without caches or defensive transforms that records the feature
// coefficients. Returns the value from white's point of view.
Value evaluate_trace(const Position& pos, Trace& trace);

// Pressure on the king of colour c: weighted count of enemy pieces attacking
// its surroundings (cheap; used by the paranoid search rules).
int king_pressure(const Position& pos, Color c);

// Human readable summary for the UCI "eval" command.
std::string describe(const Position& pos, Evaluator& ev);

}  // namespace Eval
}  // namespace teko
