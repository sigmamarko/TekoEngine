// TekoEngine - book.h: a small opening book of solid, drawish lines.
//
// Book file format (one line per variation, moves in UCI notation from the
// start position):
//     <sides> <weight> <move> <move> ...
// <sides> is W (only White's moves are book moves), B (only Black's) or *
// (both). Lines starting with '#' are comments.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

#include "position.h"
#include "types.h"

namespace teko {
namespace Book {

// Loads the book from text; returns the number of positions. Errors (illegal
// moves) are reported through `errors`.
size_t load_text(const std::string& text, std::string* errors = nullptr);
size_t load_file(const std::string& path);
void load_builtin();
void clear();
size_t size();

// A weighted random book move for the position, or MOVE_NONE.
Move probe(const Position& pos);

// Every book move stored for the position that is legal there (empty if the
// position is not in the book). Used by the browser page's game review.
std::vector<Move> moves(const Position& pos);

}  // namespace Book
}  // namespace teko
