// TekoEngine - defense.h: configuration of the defensive layer.
//
// Every part of the defensive layer has its own UCI option so that it can be
// switched off and measured on its own. DefensiveMode=false turns the whole
// layer off at once; the result is the "neutral twin" used as the baseline in
// the tests.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "types.h"

namespace teko {

struct DefenseConfig {
    bool enabled = true;  // DefensiveMode (master switch)

    // Draw value in centipawns from the engine's point of view. Positive means
    // the engine prefers a draw to any position it rates below this value.
    int drawValue = 40;

    // Draw-aware evaluation: e' = DV + (e - DV) * (1 - alpha * D), with D the
    // drawishness of the position in [0, 1]. alpha in percent.
    int drawPull = 50;

    // Asymmetric weights, in percent (100 = symmetric). Raised in round 2 from
    // 125/120/115/110: the stronger caution lost no more often when defending
    // (docs/RESULTS.md, section 6).
    int ownKingSafety = 175;  // danger to the engine's own king
    int oppThreats = 160;     // opponent's threats against the engine's pieces
    int oppPassers = 145;     // opponent's passed pawns
    int oppMobility = 130;    // opponent's piece mobility (restraint)

    // Paranoid search and quiescence checks are available but off by default:
    // measured at real time controls they slow the search more than they help
    // (docs/RESULTS.md).
    bool paranoid = false;      // no pruning of the opponent's attacking tries near our king
    bool mateThreatExt = true;  // extend when a null move reveals a mate threat
    bool qsearchChecks = false; // quiet checks at the first quiescence ply
    bool panicTime = true;      // more time when the score drops

    // Effective values (neutral when the master switch is off)
    int draw_value() const { return enabled ? drawValue : 0; }
    int draw_pull() const { return enabled ? drawPull : 0; }
    int own_king_safety() const { return enabled ? ownKingSafety : 100; }
    int opp_threats() const { return enabled ? oppThreats : 100; }
    int opp_passers() const { return enabled ? oppPassers : 100; }
    int opp_mobility() const { return enabled ? oppMobility : 100; }
    bool use_paranoid() const { return enabled && paranoid; }
    bool use_mate_threat_ext() const { return enabled && mateThreatExt; }
    bool use_qsearch_checks() const { return enabled && qsearchChecks; }
    bool use_panic_time() const { return enabled && panicTime; }
    bool asymmetric() const {
        return enabled && (drawValue != 0 || drawPull != 0 || ownKingSafety != 100 || oppThreats != 100 ||
                           oppPassers != 100 || oppMobility != 100);
    }
};

// Global settings, written by the UCI layer between searches.
extern DefenseConfig Defense;

}  // namespace teko
