// TekoEngine - tt.cpp
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tt.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <new>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <malloc.h>
#endif

namespace teko {

TranspositionTable TT;

namespace {

// data layout: move 0-15 | value 16-31 | eval 32-47 | depth+2 48-55 | genbound 56-63
// genbound: bound bits 0-1, pv bit 2, generation bits 3-7
inline uint64_t pack(Move m, Value v, Value ev, int depth, uint8_t genBound) {
    return uint64_t(m) | (uint64_t(uint16_t(int16_t(v))) << 16) | (uint64_t(uint16_t(int16_t(ev))) << 32) |
           (uint64_t(uint8_t(depth - DEPTH_NONE)) << 48) | (uint64_t(genBound) << 56);
}
inline Move data_move(uint64_t d) { return Move(d & 0xFFFF); }
inline Value data_value(uint64_t d) { return int16_t(uint16_t(d >> 16)); }
inline Value data_eval(uint64_t d) { return int16_t(uint16_t(d >> 32)); }
inline int data_depth(uint64_t d) { return int(uint8_t(d >> 48)) + DEPTH_NONE; }
inline uint8_t data_genbound(uint64_t d) { return uint8_t(d >> 56); }

// Memory that starts at a multiple of 64 bytes, so that a bucket fits a cache line
void* aligned_memory(size_t bytes) {
#ifdef _WIN32
    return _aligned_malloc(bytes, 64);
#else
    return std::aligned_alloc(64, bytes);
#endif
}

void free_aligned(void* p) {
#ifdef _WIN32
    _aligned_free(p);
#else
    std::free(p);
#endif
}

}  // namespace

TranspositionTable::~TranspositionTable() { free_aligned(table); }

void TranspositionTable::resize(size_t megabytes) {
    free_aligned(table);
    bucketCount = std::max<size_t>(1, megabytes * 1024 * 1024 / sizeof(Bucket));
    table = static_cast<Bucket*>(aligned_memory(bucketCount * sizeof(Bucket)));
    if (!table) throw std::bad_alloc();
    clear();
}

void TranspositionTable::clear() {
#ifdef TEKO_SINGLE_THREAD
    std::memset(static_cast<void*>(table), 0, bucketCount * sizeof(Bucket));
    generation8 = 0;
    return;
#endif
    // Clear in parallel for large tables
    size_t threads = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
    std::vector<std::thread> workers;
    size_t stride = bucketCount / threads;
    for (size_t i = 0; i < threads; ++i)
        workers.emplace_back([this, i, stride, threads] {
            size_t start = i * stride;
            size_t len = i + 1 == threads ? bucketCount - start : stride;
            std::memset(static_cast<void*>(&table[start]), 0, len * sizeof(Bucket));
        });
    for (auto& w : workers) w.join();
    generation8 = 0;
}

bool TranspositionTable::probe(Key key, TTData& out) const {
    const Bucket& b = table[index(key)];
    for (const Entry& e : b.entries) {
        uint64_t d = e.data;
        if ((e.keyXorData ^ d) == key && d) {
            out.move = data_move(d);
            out.value = data_value(d);
            out.eval = data_eval(d);
            out.depth = data_depth(d);
            out.bound = Bound(data_genbound(d) & 3);
            out.pv = data_genbound(d) & 4;
            return true;
        }
    }
    return false;
}

void TranspositionTable::store(Key key, Value value, bool pv, Bound bound, int depth, Move move, Value eval) {
    Bucket& b = table[index(key)];
    Entry* replace = nullptr;
    for (Entry& e : b.entries)
        if ((e.keyXorData ^ e.data) == key && e.data) {
            replace = &e;
            break;
        }
    if (!replace) {
        // Replace the least valuable entry: shallow and from old searches.
        int bestWorth = 1 << 30;
        for (Entry& e : b.entries) {
            uint64_t d = e.data;
            int age = (256 + generation8 - data_genbound(d)) & 0xF8;
            int worth = d ? data_depth(d) - age : -(1 << 20);
            if (worth < bestWorth) {
                bestWorth = worth;
                replace = &e;
            }
        }
    }

    uint64_t old = replace->data;
    bool sameKey = (replace->keyXorData ^ old) == key && old;
    if (move == MOVE_NONE && sameKey) move = data_move(old);
    if (bound == BOUND_EXACT || !sameKey || depth + 4 > data_depth(old) ||
        (data_genbound(old) & 0xF8) != generation8) {
        uint64_t d = pack(move, value, eval, depth, uint8_t(generation8 | (pv ? 4 : 0) | bound));
        replace->data = d;
        replace->keyXorData = key ^ d;
    }
}

int TranspositionTable::hashfull() const {
    int cnt = 0;
    size_t samples = std::min<size_t>(250, bucketCount);
    for (size_t i = 0; i < samples; ++i)
        for (const Entry& e : table[i].entries)
            cnt += e.data && (data_genbound(e.data) & 0xF8) == generation8;
    return int(cnt * 1000 / (samples * 4));
}

Value value_to_tt(Value v, int ply) {
    if (v == VALUE_NONE) return VALUE_NONE;
    return v >= VALUE_TB_WIN_IN_MAX_PLY ? v + ply : v <= VALUE_TB_LOSS_IN_MAX_PLY ? v - ply : v;
}

Value value_from_tt(Value v, int ply, int rule50) {
    if (v == VALUE_NONE) return VALUE_NONE;
    if (v >= VALUE_TB_WIN_IN_MAX_PLY) {
        // Do not trust a mate/TB score that the 50-move rule may cut short
        if (v >= VALUE_MATE_IN_MAX_PLY && VALUE_MATE - v > 99 - rule50) return VALUE_MATE_IN_MAX_PLY - 1;
        if (v < VALUE_MATE_IN_MAX_PLY && VALUE_TB_WIN - v > 99 - rule50) return VALUE_TB_WIN_IN_MAX_PLY - 1;
        return v - ply;
    }
    if (v <= VALUE_TB_LOSS_IN_MAX_PLY) {
        if (v <= VALUE_MATED_IN_MAX_PLY && VALUE_MATE + v > 99 - rule50) return VALUE_MATED_IN_MAX_PLY + 1;
        if (v > VALUE_MATED_IN_MAX_PLY && VALUE_TB_WIN + v > 99 - rule50) return VALUE_TB_LOSS_IN_MAX_PLY + 1;
        return v + ply;
    }
    return v;
}

}  // namespace teko
