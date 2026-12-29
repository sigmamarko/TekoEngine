// TekoEngine - params.h: every tunable evaluation weight lives in one flat
// table of packed (middlegame, endgame) scores so that the Texel tuner can
// read, trace and rewrite all of them generically.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "types.h"

namespace teko {

// X(name, number of entries, group). Group 0 terms add linearly to the
// evaluation; group 1 terms are "king danger units" that go through the
// non-linear king safety formula (see eval.cpp).
#define TEKO_EVAL_PARAMS(X)        \
    X(PieceValue, 6, 0)            \
    X(PSQT, 384, 0)                \
    X(KnightMobility, 9, 0)        \
    X(BishopMobility, 14, 0)       \
    X(RookMobility, 15, 0)         \
    X(QueenMobility, 28, 0)        \
    X(PawnDoubled, 1, 0)           \
    X(PawnIsolated, 1, 0)          \
    X(PawnBackward, 1, 0)          \
    X(PawnConnected, 8, 0)         \
    X(PassedPawn, 8, 0)            \
    X(PassedSafePush, 8, 0)        \
    X(PassedOwnKingDist, 8, 0)     \
    X(PassedEnemyKingDist, 8, 0)   \
    X(PassedUnstoppable, 1, 0)     \
    X(KnightOutpost, 1, 0)         \
    X(BishopOutpost, 1, 0)         \
    X(MinorBehindPawn, 1, 0)       \
    X(BishopPair, 1, 0)            \
    X(BishopPawns, 1, 0)           \
    X(RookOpenFile, 1, 0)          \
    X(RookSemiOpenFile, 1, 0)      \
    X(RookOn7th, 1, 0)             \
    X(TrappedRook, 1, 0)           \
    X(ThreatByPawn, 1, 0)          \
    X(ThreatByMinor, 6, 0)         \
    X(ThreatByRook, 6, 0)          \
    X(ThreatByKing, 1, 0)          \
    X(Hanging, 1, 0)               \
    X(ThreatPawnPush, 1, 0)        \
    X(KingShelter, 16, 0)          \
    X(KingStorm, 16, 0)            \
    X(Tempo, 1, 0)                 \
    X(KSAttackerWeight, 6, 1)      \
    X(KSAttacks, 1, 1)             \
    X(KSWeakRing, 1, 1)            \
    X(KSFriendlyPawns, 1, 1)       \
    X(KSNoQueen, 1, 1)             \
    X(KSSafeCheck, 6, 1)           \
    X(KSBase, 1, 1)

enum ParamIndex : int {
#define TEKO_PARAM_ENUM(name, n, g) P_##name, P_##name##_LAST = P_##name + (n) - 1,
    TEKO_EVAL_PARAMS(TEKO_PARAM_ENUM)
#undef TEKO_PARAM_ENUM
    NUM_PARAMS
};

struct ParamInfo {
    const char* name;
    int start;
    int size;
    int group;
};

extern const ParamInfo ParamTable[];
extern const int ParamTableSize;

// Current weights. Mutable so that the tuner can change them at run time;
// call Eval::init() afterwards to rebuild derived tables.
extern Score Params[NUM_PARAMS];

#define PARAM(name) (::teko::Params[::teko::P_##name])
#define PARAM_AT(name, i) (::teko::Params[::teko::P_##name + (i)])

}  // namespace teko
