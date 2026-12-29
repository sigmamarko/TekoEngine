// TekoEngine - movegen.h: pseudo-legal and legal move generation.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>

#include "position.h"
#include "types.h"

namespace teko {

enum GenType {
    CAPTURES,      // captures (incl. capture-underpromotions) and queen push-promotions
    QUIETS,        // non-captures incl. castling and underpromotion pushes
    EVASIONS,      // check evasions (pseudo-legal)
    NON_EVASIONS,  // CAPTURES + QUIETS, when not in check
    LEGAL          // all legal moves
};

struct ExtMove {
    Move move;
    int value;
};

inline bool operator<(const ExtMove& a, const ExtMove& b) { return a.value < b.value; }

template<GenType>
ExtMove* generate(const Position& pos, ExtMove* moveList);

template<GenType T>
struct MoveList {
    explicit MoveList(const Position& pos) : last(generate<T>(pos, moveList)) {}
    const ExtMove* begin() const { return moveList; }
    const ExtMove* end() const { return last; }
    size_t size() const { return size_t(last - moveList); }
    bool contains(Move m) const {
        return std::find_if(begin(), end(), [m](const ExtMove& e) { return e.move == m; }) != end();
    }

  private:
    ExtMove moveList[MAX_MOVES], *last;
};

uint64_t perft(Position& pos, int depth);

}  // namespace teko
