#!/usr/bin/env python3
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds web/page/shared/openings.js, the opening names used by the browser page.

Source: the ECO classification as shipped in the npm package eco-chess 1.0.3
(tree-with-moves.json, MIT License, Copyright (c) Harijs Deksnis). Unpack the
package and run:

  .venv/bin/python tools/make_openings.py package/tree-with-moves.json web/page/shared/openings.js

The page identifies positions by a key: the 64 squares from a1 to h8 (piece
letter or '.') followed by the side to move. Keys are stored as 32-bit FNV-1a
hashes, so transpositions are recognised:
  names   hash of a named position -> its name
  theory  hashes of every position on a named line (a move into one is "book")
"""
import json
import sys

import chess


def key(board: chess.Board) -> str:
    squares = "".join((p.symbol() if (p := board.piece_at(sq)) else ".") for sq in chess.SQUARES)
    return squares + ("w" if board.turn == chess.WHITE else "b")


def fnv1a(s: str) -> str:
    h = 0x811C9DC5
    for ch in s.encode():
        h ^= ch
        h = (h * 0x01000193) & 0xFFFFFFFF
    return format(h, "08x")


# The file's first lines: what it is made from, and its licence
HEADER = """\
// Opening names for the TekoEngine page, made by tools/make_openings.py from the
// ECO classification in the npm package eco-chess 1.0.3 under this licence:
//
// SPDX-License-Identifier: MIT
// Copyright (c) Harijs Deksnis
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
"""

# Typos in the source data
FIXES = {"Steinit Z": "Steinitz ", "CLassical": "Classical", "Chigorin defence, Janowski variation": "Chigorin Defense, Janowski Variation"}


def clean(name: str) -> str:
    for bad, good in FIXES.items():
        name = name.replace(bad, good)
    return name.strip()


def main() -> None:
    src, out = sys.argv[1], sys.argv[2]
    tree = json.load(open(src))
    names: dict[str, tuple[int, str]] = {}  # hash -> (line length, name)
    theory: set[str] = set()
    bad = 0

    def visit(node: dict) -> None:
        nonlocal bad
        if "name" in node and "moves" in node:
            for line in node["moves"].split(","):
                board = chess.Board()
                ok = True
                for tok in line.split():
                    if tok.endswith(".") or tok[0].isdigit():
                        continue
                    try:
                        board.push_san(tok)
                    except ValueError:
                        ok = False
                        break
                    theory.add(fnv1a(key(board)))
                if not ok or not board.move_stack:
                    bad += 1
                    continue
                h, n = fnv1a(key(board)), len(board.move_stack)
                if h not in names or n > names[h][0]:  # the most specific name for a position
                    names[h] = (n, clean(node["name"]))
        for k, v in node.items():
            if isinstance(v, dict):
                visit(v)

    visit(tree)
    data = {"names": {h: v[1] for h, v in sorted(names.items())}, "theory": ",".join(sorted(theory))}
    with open(out, "w") as f:
        f.write(HEADER + "(function (root) {\n  const data = ")
        json.dump(data, f, separators=(",", ":"), ensure_ascii=False)
        f.write(";\n  if (typeof module === 'object' && module.exports) module.exports = data;\n"
                "  else root.TEKO_OPENINGS = data;\n})(this);\n")
    print(f"{len(names)} named positions, {len(theory)} theory positions, {bad} lines skipped")


if __name__ == "__main__":
    main()
