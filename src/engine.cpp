// TekoEngine - engine.cpp
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine.h"

#include "bitboard.h"
#include "book.h"
#include "endgame.h"
#include "eval.h"
#include "position.h"
#include "search.h"
#include "tt.h"

namespace teko {

void init_engine() {
    static bool done = false;
    if (done) return;
    done = true;
    Bitboards::init();
    Position::init();
    Eval::init();
    Endgames::init();
    Search::init();
    Book::load_builtin();
    TT.resize(16);
    Threads.set(1);
}

void shutdown_engine() { Threads.set(0); }

}  // namespace teko
