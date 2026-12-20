#!/usr/bin/env bash
# Builds the browser version of TekoEngine into web/dist/:
#   index.html, engine-worker.js  the page and the worker that runs the engine
#   teko.js, teko.wasm            the engine compiled to WebAssembly (single-threaded)
# Requires Emscripten (e.g. `sudo apt-get install emscripten`). Serve web/dist
# with any static web server, e.g. `python3 -m http.server -d web/dist`.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/web/dist"
GEN="$OUT/gen"
mkdir -p "$OUT" "$GEN"

# Embed the opening book the same way the CMake build does.
python3 - "$ROOT/src/book_data.h.in" "$ROOT/book/solid.txt" "$GEN/book_data.h" <<'EOF'
import sys
template, book, out = sys.argv[1:4]
text = open(template).read().replace("@TEKO_BOOK_CONTENT@", open(book).read())
open(out, "w").write(text)
EOF

SOURCES=()
for name in bitboard book defense endgame engine eval misc movegen movepick params position search tb timeman tt; do
  SOURCES+=("$ROOT/src/$name.cpp")
done
em++ -std=c++20 -O3 -DNDEBUG -DTEKO_SINGLE_THREAD -Wno-deprecated-enum-enum-conversion \
  -I"$ROOT/src" -I"$GEN" \
  "${SOURCES[@]}" \
  "$ROOT/web/teko_web.cpp" \
  -o "$OUT/teko.js" \
  -sMODULARIZE=1 -sEXPORT_NAME=createTeko -sENVIRONMENT=web,worker,node \
  -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 -sTOTAL_STACK=16777216 \
  -sDYNAMIC_EXECUTION=0 \
  -sEXPORTED_FUNCTIONS="['_teko_init','_teko_new_game','_teko_state','_teko_think','_teko_analyse','_teko_threat']" \
  -sEXPORTED_RUNTIME_METHODS="['cwrap']"

cp "$ROOT/web/index.html" "$ROOT/web/engine-worker.js" "$ROOT/web/review-core.js" "$ROOT/web/openings.js" "$ROOT/web/human-book.js" "$OUT/"
rm -rf "$GEN"
ls -l "$OUT"
