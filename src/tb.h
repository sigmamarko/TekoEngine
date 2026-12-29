// TekoEngine - tb.h: Syzygy tablebase support (via the Fathom library).
//
// Perfect endgame knowledge is the strongest defensive tool there is: with
// tables available the engine never misjudges a drawn ending it can steer
// into, and in a lost ending it plays the move that resists longest.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

#include "position.h"
#include "types.h"

namespace teko {

struct RootMove;

namespace Tablebases {

enum WDLScore { WDLLoss = -2, WDLBlessedLoss = -1, WDLDraw = 0, WDLCursedWin = 1, WDLWin = 2 };

// Largest number of pieces covered by the loaded tables (0 = none loaded).
int max_cardinality();

// Loads tables from a path list (separated by ':' on Unix, ';' on Windows).
// An empty path or "<empty>" unloads them.
void init(const std::string& path);

// Probes the WDL tables. Only valid with no castling rights and rule50 == 0.
bool probe_wdl(const Position& pos, WDLScore& result);

// Ranks the root moves with the DTZ tables (falling back to WDL), and keeps
// only the moves with the best rank: the shortest win, any drawing move, or
// the longest resistance when lost. Returns true if the root is in the
// tables; `dtzUsed` tells whether DTZ information was available.
bool rank_root_moves(const Position& pos, std::vector<RootMove>& rootMoves, bool useRule50, bool& dtzUsed);

}  // namespace Tablebases
}  // namespace teko
