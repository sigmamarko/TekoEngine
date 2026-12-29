#!/usr/bin/env bash
# Builds the browser version of TekoEngine into web/dist/, ready for any static
# web server (e.g. `python3 -m http.server -d web/dist`):
#   everything in web/page/   the page, as it is
#   engine/teko.js, .wasm     the engine compiled to WebAssembly (single-threaded)
#   LICENSE.txt, THIRD_PARTY.txt   the licence, and the notices of the work it builds on
# Requires Emscripten (e.g. `sudo apt-get install emscripten`).
#
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/web/dist"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# Embed the opening book the same way the CMake build does.
python3 - "$ROOT/src/book_data.h.in" "$ROOT/book/solid.txt" "$TMP/book_data.h" <<'PY'
import sys
template, book, out = sys.argv[1:4]
text = open(template).read().replace("@TEKO_BOOK_CONTENT@", open(book).read())
open(out, "w").write(text)
PY

# Compile the sources side by side, then link them.
SOURCES=() OBJECTS=()
for name in src/{bitboard,book,defense,endgame,engine,eval,misc,movegen,movepick,params,position,search,tb,timeman,tt} web/teko_web; do
  SOURCES+=("$ROOT/$name.cpp")
  OBJECTS+=("$TMP/$(basename "$name").o")
done
printf '%s\0' "${SOURCES[@]}" | xargs -0 -P "$(getconf _NPROCESSORS_ONLN)" -I{} bash -c \
  'em++ -std=c++20 -O3 -DNDEBUG -DTEKO_SINGLE_THREAD -Wno-deprecated-enum-enum-conversion \
     -I"$1/src" -I"$2" -c "$3" -o "$2/$(basename "$3" .cpp).o"' _ "$ROOT" "$TMP" {}

rm -rf "$OUT"
cp -R "$ROOT/web/page" "$OUT"
cp "$ROOT/LICENSE" "$OUT/LICENSE.txt"
cp "$ROOT/THIRD_PARTY.md" "$OUT/THIRD_PARTY.txt"
cat > "$TMP/notice.js" <<'JS'
// TekoEngine, compiled to WebAssembly.
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later
// Source code: https://github.com/sigmamarko/TekoEngine
// Contains code of Stockfish, Emscripten, musl and LLVM: see THIRD_PARTY.txt.
JS
em++ -O3 "${OBJECTS[@]}" -o "$OUT/engine/teko.js" --extern-pre-js "$TMP/notice.js" \
  -sMODULARIZE=1 -sEXPORT_NAME=createTeko -sENVIRONMENT=web,worker,node \
  -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 -sTOTAL_STACK=16777216 \
  -sDYNAMIC_EXECUTION=0 \
  -sEXPORTED_FUNCTIONS="['_teko_init','_teko_new_game','_teko_state','_teko_think','_teko_analyse','_teko_threat']" \
  -sEXPORTED_RUNTIME_METHODS="['cwrap']"

ls -l "$OUT/engine"
