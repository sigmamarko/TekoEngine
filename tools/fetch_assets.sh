#!/usr/bin/env bash
# Downloads the third-party test assets into assets/ (git-ignored):
#   - opening/endgame test books from official-stockfish/books
#   - the 3-4 piece Syzygy tablebases (from python-chess's test data)
#   - Stockfish (opponent for testing), via apt when running as root
# Usage: tools/fetch_assets.sh [--no-syzygy] [--no-stockfish]
#
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ASSETS="$ROOT/assets"
BOOKS_URL="https://raw.githubusercontent.com/official-stockfish/books/master"
SYZYGY_URL="https://raw.githubusercontent.com/niklasf/python-chess/master/data/syzygy/regular"

WANT_SYZYGY=1
WANT_STOCKFISH=1
for arg in "$@"; do
  case "$arg" in
    --no-syzygy) WANT_SYZYGY=0 ;;
    --no-stockfish) WANT_STOCKFISH=0 ;;
    *) echo "unknown option $arg" >&2; exit 2 ;;
  esac
done

mkdir -p "$ASSETS/books" "$ASSETS/syzygy"

fetch() {  # url dest
  local url="$1" dest="$2"
  if [[ -s "$dest" ]]; then return 0; fi
  for attempt in 1 2 3 4; do
    if curl -fsSL --retry 2 -o "$dest.part" "$url"; then
      mv "$dest.part" "$dest"
      return 0
    fi
    sleep $((attempt * 2))
  done
  rm -f "$dest.part"
  echo "warning: could not download $url" >&2
  return 1
}

echo "== Test books (official-stockfish/books)"
for book in UHO_4060_v4.epd UHO_endgames_4555_v2.epd endgames.epd 8moves_v3.pgn popularpos_lichess_v3.epd; do
  if [[ ! -s "$ASSETS/books/$book" ]]; then
    fetch "$BOOKS_URL/$book.zip" "$ASSETS/books/$book.zip" || continue
    python3 - "$ASSETS/books/$book.zip" "$ASSETS/books" <<'EOF'
import sys, zipfile
zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])
EOF
    rm -f "$ASSETS/books/$book.zip"
  fi
  echo "  $book"
done

if [[ $WANT_SYZYGY == 1 ]]; then
  echo "== Syzygy 3-4 piece tablebases"
  tables=(KQvK KRvK KBvK KNvK KPvK
          KQQvK KQRvK KQBvK KQNvK KQPvK KRRvK KRBvK KRNvK KRPvK KBBvK KBNvK KBPvK KNNvK KNPvK KPPvK
          KQvKQ KQvKR KQvKB KQvKN KQvKP KRvKR KRvKB KRvKN KRvKP KBvKB KBvKN KBvKP KNvKN KNvKP KPvKP)
  n=0
  for t in "${tables[@]}"; do
    for ext in rtbw rtbz; do
      fetch "$SYZYGY_URL/$t.$ext" "$ASSETS/syzygy/$t.$ext" && n=$((n + 1)) || true
    done
  done
  echo "  $n files in assets/syzygy"
fi

if [[ $WANT_STOCKFISH == 1 ]]; then
  echo "== Stockfish"
  if command -v stockfish >/dev/null 2>&1 || [[ -x /usr/games/stockfish ]]; then
    echo "  already installed: $(command -v stockfish || echo /usr/games/stockfish)"
  elif [[ $(id -u) == 0 ]] && command -v apt-get >/dev/null 2>&1; then
    apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq stockfish
  else
    echo "  please install Stockfish (e.g. 'sudo apt-get install stockfish') for the match tests" >&2
  fi
fi
echo "done"
