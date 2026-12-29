# Work by others in TekoEngine

TekoEngine is Copyright (C) 2026 sigmamarko and free software: you can use,
change and share it under the [GNU General Public License](LICENSE), version 3
or (at your option) any later version. It comes with no warranty.

It builds on the work below. Thank you to everyone who made it.

## Stockfish

Parts of the engine are based on [Stockfish](https://stockfishchess.org),
in places line for line: compared with Stockfish 14.1, about a fifth of the code
lines in `src/` are the same. That is why TekoEngine is under Stockfish's
licence, the GPL.

    Stockfish, a UCI chess playing engine derived from Glaurung 2.1
    Copyright (C) 2004-2021 The Stockfish developers
    Licence: GNU General Public License, version 3 or any later version
    Source and authors: https://github.com/official-stockfish/Stockfish

The files that build on it say so in their first lines. They were changed for
TekoEngine in 2026:

| Files in `src/` | What follows Stockfish |
| --- | --- |
| `types`, `bitboard` | basic types, attack tables, magic bitboards |
| `position` | the board, making and unmaking moves, exchange evaluation, repetitions |
| `movegen`, `movepick` | move generation and staged move ordering |
| `search` | the shape of the search, many pruning and reduction rules, the threads |
| `eval`, `endgame` | some evaluation terms, the king and pawn endgame table |
| `tt`, `timeman`, `misc`, `uci`, `engine` | parts of the hash table, clock, random numbers, UCI commands and benchmark |

No Stockfish neural network is used or included.

TekoEngine's own work is the defensive layer (`defense` and its parts in the
evaluation and the search), the tuned evaluation weights and their tuner, the
strength limits and human-like play, the opening books, the game review and
the browser page with its pieces, icons and sounds.

## Fathom

Reads the Syzygy endgame tables. Included in `third_party/fathom`, with its
licence (MIT).

    Copyright (c) 2013-2018 Ronald de Man
    Copyright (c) 2015 basil00
    Copyright (c) 2016-2025 by Jon Dart
    Source: https://github.com/jdart1/Fathom

## Fonts

`web/page/fonts.css` holds the browser page's two fonts, trimmed to the signs
the page uses by `tools/make_fonts.py`:

* [Inter](https://github.com/rsms/inter): Copyright 2016-2020 The Inter Project
  Authors
* [Archivo](https://github.com/Omnibus-Type/Archivo): Copyright 2020 The Archivo
  Project Authors

Both are under the SIL Open Font License, version 1.1, which is in
`web/page/fonts-license.txt`.

## Opening names

`web/page/shared/openings.js` is made from the ECO classification in the npm
package [eco-chess](https://www.npmjs.com/package/eco-chess) 1.0.3 (MIT
licence, Copyright (c) Harijs Deksnis). `tools/make_openings.py` converts it.

## Numbers and formulas

* The evaluation's first piece values and piece-square tables were those of
  PeSTO by Ronald Friederich, as published on the
  [Chess Programming Wiki](https://www.chessprogramming.org/PeSTO%27s_Evaluation_Function).
  Tuning has changed them since.
* The game review's win chances and accuracy use the formulas that lichess
  [publishes](https://lichess.org/page/accuracy), written anew in
  `web/page/shared/review-core.js`.

## Test positions

* `tests/data/endgame_defense.epd`: positions from an endgame book of Stefan
  Pohl's UHO openings, taken from
  [official-stockfish/books](https://github.com/official-stockfish/books).
* `tests/data/defense_suite.epd`: positions from games that Stockfish 16 played
  against itself, starting from UHO openings.

`tools/fetch_assets.sh` downloads more test material: opening books, endgame
tables from [python-chess](https://github.com/niklasf/python-chess), and Stockfish 16
as an opponent and to score positions. The Python tests and tools use python-chess
too. None of this is part of TekoEngine.

## In the browser version

The files that `web/build.sh` makes also contain parts of the tools that make
them:

* [Emscripten](https://emscripten.org): Copyright (c) 2010-2022 The Emscripten
  Authors (MIT licence)
* [musl](https://musl.libc.org), the C library: Copyright (c) 2005-2020 Rich
  Felker, et al. (MIT licence); with mathematical functions that are Copyright
  (c) 2017-2018 Arm Limited (MIT licence), and others under this notice:

      Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
      Developed at SunSoft, a Sun Microsystems, Inc. business.
      Permission to use, copy, modify, and distribute this software is freely
      granted, provided that this notice is preserved.

* The C++ library and compiler support code of [LLVM](https://llvm.org)
  (Apache licence 2.0 with LLVM exceptions)
* dlmalloc by Doug Lea (public domain)

## In the downloadable programs

The programs for Linux and Windows contain parts of the tools that make them. The
one for macOS uses the system's own libraries.

* The C++ library and support code of [GCC](https://gcc.gnu.org): Copyright (C) Free
  Software Foundation, Inc. (GPL, version 3 or later, with the GCC Runtime Library
  Exception)
* Linux: the [GNU C Library](https://sourceware.org/glibc/): Copyright (C) Free
  Software Foundation, Inc. (LGPL, version 2.1 or later; used here under the GPL)
* Windows: the [mingw-w64](https://www.mingw-w64.org) runtime, under the licences in
  `third_party/mingw-w64/COPYING.txt` (in the download: `WINDOWS_RUNTIME.txt`)

## The MIT licence

This is the licence of the parts marked MIT above, together with their
copyright lines:

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.

TekoEngine is not affiliated with Stockfish, Chess.com or Lichess.
