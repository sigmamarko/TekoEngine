// TekoEngine - main.cpp
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine.h"
#include "uci.h"

int main(int argc, char* argv[]) {
    teko::init_engine();
    teko::UCI::loop(argc, argv);
    teko::shutdown_engine();
    return 0;
}
