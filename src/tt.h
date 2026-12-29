// TekoEngine - tt.h: shared, lock-free transposition table.
//
// Each entry stores its key XOR-ed with its data, so that a torn write by a
// concurrent thread shows up as a key mismatch (a miss) instead of returning
// a corrupted entry.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>

#include "types.h"

namespace teko {

enum Bound : uint8_t { BOUND_NONE = 0, BOUND_UPPER = 1, BOUND_LOWER = 2, BOUND_EXACT = 3 };

constexpr int DEPTH_QS = 0;
constexpr int DEPTH_QS_NO_CHECKS = -1;
constexpr int DEPTH_NONE = -2;

struct TTData {
    Move move;
    Value value;
    Value eval;
    int depth;
    Bound bound;
    bool pv;
};

class TranspositionTable {
  public:
    ~TranspositionTable();
    void resize(size_t megabytes);
    void clear();
    void new_search() { generation8 = uint8_t(generation8 + 8); }

    bool probe(Key key, TTData& out) const;
    void store(Key key, Value value, bool pv, Bound bound, int depth, Move move, Value eval);
    int hashfull() const;  // permille of entries used in the current search
    void prefetch(Key key) const { __builtin_prefetch(&table[index(key)]); }

  private:
    struct Entry {
        uint64_t keyXorData;
        uint64_t data;
    };
    struct alignas(64) Bucket {
        Entry entries[4];
    };

    size_t index(Key key) const { return size_t((unsigned __int128)key * bucketCount >> 64); }

    Bucket* table = nullptr;
    size_t bucketCount = 0;
    uint8_t generation8 = 0;  // upper 5 bits: search generation
};

extern TranspositionTable TT;

// Mate scores are stored relative to the node, not the root.
Value value_to_tt(Value v, int ply);
Value value_from_tt(Value v, int ply, int rule50);

}  // namespace teko
