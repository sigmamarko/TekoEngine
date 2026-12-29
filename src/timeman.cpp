// TekoEngine - timeman.cpp
//
// The optimum time is a fair share of the remaining time; the search may use
// up to the maximum when the best move is unstable or, with the defensive
// "panic time" option, when the score is dropping. A configurable move
// overhead keeps the engine from losing on time.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "timeman.h"

#include <algorithm>

#include "search.h"

namespace teko {

void TimeManager::init(const SearchLimits& limits, Color us, int ply, int moveOverhead) {
    startTime = limits.startTime;
    if (!limits.use_time_management()) {
        optimumTime = maximumTime = 0;
        return;
    }

    const TimePoint time = limits.time[us];
    const TimePoint inc = limits.inc[us];
    const int mtg = limits.movestogo ? std::clamp(limits.movestogo, 1, 50) : 40;

    // Time we can count on for the next `mtg` moves, keeping the overhead aside.
    TimePoint timeLeft = std::max<TimePoint>(1, time + inc * (mtg - 1) - TimePoint(moveOverhead) * (2 + mtg));

    double share = limits.movestogo ? 1.0 / mtg : 1.0 / mtg + std::min(ply, 40) / 40.0 * 0.006;
    TimePoint opt = TimePoint(share * double(timeLeft));
    TimePoint hardCap = std::max<TimePoint>(1, TimePoint(time * (limits.movestogo == 1 ? 0.8 : 0.55)) - moveOverhead);
    TimePoint max = std::min<TimePoint>(hardCap, opt * 5);

    maximumTime = std::max<TimePoint>(1, max);
    optimumTime = std::clamp<TimePoint>(opt, 1, maximumTime);
}

}  // namespace teko
