// TekoEngine - uci.h: Universal Chess Interface front end.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

namespace teko {

class Position;

namespace UCI {
void loop(int argc, char* argv[]);
}  // namespace UCI

}  // namespace teko
