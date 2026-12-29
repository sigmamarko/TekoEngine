// TekoEngine - misc.h: PRNG, clock and small utilities.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace teko {

// xorshift64* pseudo random number generator (Vigna). Deterministic for a seed.
class PRNG {
    uint64_t s;
    uint64_t rand64() {
        s ^= s >> 12, s ^= s << 25, s ^= s >> 27;
        return s * 2685821657736338717ULL;
    }

  public:
    explicit PRNG(uint64_t seed) : s(seed) {}
    template<typename T = uint64_t>
    T rand() { return T(rand64()); }
    // Random number with about 1/8th of the bits set (for magic search).
    uint64_t sparse_rand() { return rand64() & rand64() & rand64(); }
};

using TimePoint = int64_t;  // milliseconds

inline TimePoint now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::vector<std::string> split(const std::string& s, char delim = ' ');
std::string trim(const std::string& s);
std::string to_lower(std::string s);

// Thread-safe line output to stdout.
void sync_println(const std::string& line);

const char* engine_name();
const char* engine_version();

}  // namespace teko
