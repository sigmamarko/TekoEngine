// TekoEngine - timeman.h: time allocation for a move.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "misc.h"
#include "types.h"

namespace teko {

struct SearchLimits;

class TimeManager {
  public:
    void init(const SearchLimits& limits, Color us, int ply, int moveOverhead);
    TimePoint optimum() const { return optimumTime; }
    TimePoint maximum() const { return maximumTime; }
    TimePoint elapsed() const { return now() - startTime; }

  private:
    TimePoint startTime = 0;
    TimePoint optimumTime = 0;
    TimePoint maximumTime = 0;
};

}  // namespace teko
