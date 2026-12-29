// TekoEngine - engine.h: one-time initialisation of all engine tables.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace teko {

void init_engine();      // bitboards, zobrist keys, evaluation tables, bitbases, threads
void shutdown_engine();  // stop and join helper threads, free tablebases

}  // namespace teko
