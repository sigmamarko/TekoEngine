#!/usr/bin/env bash
# Runs the full evaluation battery for docs/RESULTS.md.
#
#   tools/run_battery.sh [engine binary] [output dir]
#
# Environment: CONC (parallel games, default 4), TC (default 10+0.1),
# OPP (Stockfish UCI_Elo of the opponent in the defence tests, default 3000),
# STAGES (space-separated subset of: ladder h2h balanced uho endgame suite ablation).
#
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later

set -u
cd "$(dirname "$0")/.."

ENG=${1:-build/teko}
OUT=${2:-runs/final}
CONC=${CONC:-4}
TC=${TC:-10+0.1}
OPP=${OPP:-3000}
STAGES=${STAGES:-"ladder h2h balanced uho endgame suite"}
PY=.venv/bin/python
mkdir -p "$OUT"

DEF="name=teko-defensive,cmd=$ENG,option.Hash=32,option.OwnBook=false"
NEU="name=teko-neutral,cmd=$ENG,option.Hash=32,option.OwnBook=false,option.DefensiveMode=false"
sf() { echo "name=sf$1,cmd=/usr/games/stockfish,option.Hash=32,option.UCI_LimitStrength=true,option.UCI_Elo=$1"; }
run() { $PY tools/match.py "$@" --concurrency "$CONC" --syzygy assets/syzygy --report-every 50; }
has() { [[ " $STAGES " == *" $1 "* ]]; }

if has ladder; then
  for elo in 2800 3000 3190; do
    run --engine "$DEF" --engine "$(sf $elo)" --openings assets/books/8moves_v3.pgn --games 60 --tc "$TC" \
        --json "$OUT/ladder_sf$elo.json" --pgn "$OUT/ladder_sf$elo.pgn"
  done
fi

if has h2h; then
  run --engine "$DEF" --engine "$NEU" --openings assets/books/8moves_v3.pgn --games 200 --tc "$TC" --seed 21 \
      --json "$OUT/h2h.json" --pgn "$OUT/h2h.pgn"
fi

if has balanced; then  # loss rate against a common, stronger opponent from balanced openings
  for e in DEF NEU; do
    run --engine "${!e}" --engine "$(sf "$OPP")" --openings assets/books/8moves_v3.pgn --games 120 --tc "$TC" \
        --seed 31 --json "$OUT/balanced_$e.json" --pgn "$OUT/balanced_$e.pgn"
  done
fi

if has uho; then  # survival from the worse side of unbalanced openings
  for e in DEF NEU; do
    run --engine "${!e}" --engine "$(sf "$OPP")" --mode defend --openings assets/books/UHO_4060_v4.epd \
        --games 150 --tc "$TC" --seed 11 --json "$OUT/uho_$e.json" --pgn "$OUT/uho_$e.pgn"
  done
fi

if has endgame; then  # survival in worse endgames
  for e in DEF NEU; do
    run --engine "${!e}" --engine "$(sf "$OPP")" --mode defend --defender-side stm \
        --openings tests/data/endgame_defense.epd --games 120 --tc "$TC" --seed 5 \
        --json "$OUT/endgame_$e.json" --pgn "$OUT/endgame_$e.pgn"
  done
fi

if has suite; then  # only-move defence at several node budgets
  for n in 5000 20000 100000 1000000; do
    $PY tools/defense_suite.py run --engine "$ENG" --nodes $n | tee "$OUT/suite_DEF_$n.txt"
    $PY tools/defense_suite.py run --engine "$ENG" --nodes $n --option DefensiveMode=false | tee "$OUT/suite_NEU_$n.txt"
  done
fi

if has smp; then  # Lazy SMP: 2 threads against 1 thread (same configuration)
  $PY tools/match.py --engine "name=teko-2threads,cmd=$ENG,option.Hash=32,option.OwnBook=false,option.Threads=2" \
      --engine "name=teko-1thread,cmd=$ENG,option.Hash=32,option.OwnBook=false,option.Threads=1" \
      --openings assets/books/8moves_v3.pgn --games 100 --tc 5+0.05 --seed 51 --concurrency 2 \
      --syzygy assets/syzygy --report-every 50 --json "$OUT/smp.json"
fi

if has ablation; then  # each defensive feature switched off on its own (faster time control)
  ATC=${ATC:-5+0.05}
  declare -A ABL=(
    [no_drawvalue]="option.DrawValue=0"
    [no_drawpull]="option.DrawPull=0"
    [no_asymmetry]="option.OwnKingSafety=100,option.OppThreats=100,option.OppPassers=100,option.OppMobility=100"
    [no_paranoid]="option.ParanoidSearch=false"
    [no_matethreat]="option.MateThreatExtension=false"
    [no_qchecks]="option.QSearchChecks=false"
    [no_panic]="option.PanicTime=false"
  )
  run --engine "$DEF" --engine "$(sf "$OPP")" --mode defend --openings assets/books/UHO_4060_v4.epd \
      --games 150 --tc "$ATC" --seed 41 --json "$OUT/ablation_full.json"
  run --engine "$NEU" --engine "$(sf "$OPP")" --mode defend --openings assets/books/UHO_4060_v4.epd \
      --games 150 --tc "$ATC" --seed 41 --json "$OUT/ablation_neutral.json"
  for k in "${!ABL[@]}"; do
    run --engine "name=teko-$k,cmd=$ENG,option.Hash=32,option.OwnBook=false,${ABL[$k]}" --engine "$(sf "$OPP")" \
        --mode defend --openings assets/books/UHO_4060_v4.epd --games 150 --tc "$ATC" --seed 41 \
        --json "$OUT/ablation_$k.json"
  done
fi
echo "battery finished"
