// TekoEngine - endgame.h: endgame knowledge (KPK bitbase, specialised
// evaluation and scaling functions for known material configurations).
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "position.h"
#include "types.h"

namespace teko {
namespace Endgames {

constexpr int SCALE_NONE = -1;   // no specialised scale factor applies
constexpr int SCALE_DRAW = 0;
constexpr int SCALE_NORMAL = 64;

void init();

// Specialised evaluation for a known material configuration. Returns true and
// stores the value from WHITE's point of view in `v`. `isDraw` is set for
// known theoretical draws; `drawish` (0..128) marks endings that are mostly
// drawn (for example rook against minor piece).
bool probe_value(const Position& pos, Value& v, bool& isDraw, int& drawish);

// Specialised scale factor (0..64) for the given strong side, or SCALE_NONE.
int probe_scale(const Position& pos, Color strong);

// KPK bitbase lookup for a normalised position: white king, white pawn on
// files A-D, black king, side to move. True when white wins.
bool kpk_probe(Square wksq, Square wpsq, Square bksq, Color stm);

}  // namespace Endgames
}  // namespace teko
