# Testing TekoEngine

GitHub runs the correctness tests and the page's tests on every change.

* [Correctness](#correctness)
* [The browser page](#the-browser-page)
* [Matches](#matches)
* [Only-move defence suite](#only-move-defence-suite)
* [Tuning the evaluation](#tuning-the-evaluation)
* [The full evaluation battery](#the-full-evaluation-battery)

## Correctness

The Python tests need python-chess and pytest. Some tests also use Stockfish and the
endgame tables, and are left out when those are missing:

```bash
python3 -m venv .venv && .venv/bin/pip install -r requirements.txt
```

```bash
tools/fetch_assets.sh
```

Then build ([README](../README.md#build-it-yourself)) and run the tests:

```bash
ctest --test-dir build --output-on-failure -j4 -LE slow
```

```bash
ctest --test-dir build --output-on-failure -L slow
```

The first command runs the fast suite, the second the slow checks: deep perft and
the exhaustive KPK bitbase check.

| Test | What it checks |
|---|---|
| `teko_tests` perft | 21 standard and tricky positions (CPW, Martin Sedlak's list: en passant pins, castling through check, promotions out of check, stalemates); deep perft to 119 million nodes |
| `teko_tests` state | Incremental Zobrist, pawn and material keys and PSQ score equal a full recomputation after every move; make/unmake restores the position exactly |
| `teko_tests` eval | Colour symmetry of the evaluation, tuner trace = evaluation, drawn endings, SEE values |
| `kpk_bitbase_matches_syzygy` | All 150k+ legal KPK positions agree with the Syzygy tables |
| `test_movegen_fuzz.py` | 100,000 random positions: legal move lists identical to python-chess; perft(3) agreement |
| `test_uci.py` | Mates in 1-3 found with the exact distance, `movetime` respected, no time forfeit on a 2-second clock, stop/infinite, ponder, no-legal-move positions |
| `test_book.py` | Every book line legal; every line ends no worse than −0.50 for the book side (Stockfish depth 16) |
| `test_repo.py` | Every source file names its licence; every link between the documents leads somewhere |
| `test_tablebases.py` | Holds drawn KRvKB/KRvKN/KQvKQ endings against Stockfish; longest resistance (maximal DTZ) in lost KQvKR endings |

The test `bench` runs `teko bench`, which searches a fixed set of positions. It must
report **938465** nodes on every computer. A change that is not meant to alter the play
keeps that number. A change that is meant to brings a new one, which goes into
`CMakeLists.txt`, `.github/workflows/programs.yml` and this page.

A build with `-DTEKO_SANITIZE=ON` runs the unit tests under AddressSanitizer and
UndefinedBehaviorSanitizer.

## The browser page

[web/README.md](../web/README.md) says how to build and serve the page, and how to
start these tests.

* `tests/web/test_node.js` checks the engine as the page uses it: legal moves, book,
  strength levels, the review's ratings and explanations, the human opening book.
* `tests/web/test_ui.js` opens the page in a headless browser and plays: moving,
  premoves, hints, resigning, the whole review, retrying mistakes, exploring, your
  games, the looks, phones, and saved games from earlier versions. It also checks that
  nothing on the page jumps while it loads on a slow connection. Its parts run side by
  side; a third argument picks parts by name.

## Matches

`tools/match.py` plays engine-vs-engine matches with python-chess:

```bash
tools/match.py --engine name=teko,cmd=build/teko,option.OwnBook=false \
  --engine name=sf2600,cmd=/usr/games/stockfish,option.UCI_LimitStrength=true,option.UCI_Elo=2600 \
  --openings assets/books/8moves_v3.pgn --games 200 --tc 10+0.1 --concurrency 4 \
  --syzygy assets/syzygy --json runs/x.json --pgn runs/x.pgn
```

* `--mode pairs` (default) plays each opening twice with colours reversed and
  reports Elo with pentanomial statistics.
* `--mode defend` makes the first engine always play one side. By default
  that is the side not to move, i.e. the worse side of UHO openings. This
  measures the **survival rate** (wins + draws).
* Adjudication is conservative: 3-4 piece tablebases, or both engines
  agreeing on a score above 15 pawns for 6 moves each.
* `tools/match.py compare a.json b.json` compares two runs played on the same
  openings and seed, giving the difference in loss rate and score with 95%
  confidence intervals.
* Every run reports engine errors, time forfeits and illegal moves. A correct
  engine has zero of each.

## Only-move defence suite

```bash
tools/defense_suite.py generate --positions 200
```

```bash
tools/defense_suite.py run --engine build/teko --nodes 400000
```

`generate` mines positions from Stockfish self-play (started from UHO
openings) where the side to move is under pressure, at most two moves hold
(within 0.60 of the best) and most moves lose at least 2.50 pawns. `run`
reports the percentage of positions where the engine plays a holding move.

## Tuning the evaluation

```bash
tools/gen_tuning_data.py selfplay --games 16000 --procs 4 --nodes 5000
```

```bash
tools/gen_tuning_data.py label data/selfplay_*.txt --out data/labeled.txt
```

```bash
build/teko-tune data/labeled.txt --epochs 30 --out src/params_values.inc
```

1. The engine plays fast self-play games with the defensive layer off and
   writes quiet positions with the game result and its own search score.
2. Stockfish scores every position. The score becomes the training label,
   blended with the game result.
3. The Texel tuner traces every evaluation feature once, then fits all
   weights with mini-batch Adam, including the non-linear king danger term.
   It rewrites `src/params_values.inc`; rebuild afterwards.

## The full evaluation battery

```bash
OPP=3190 STAGES="ladder h2h balanced uho endgame suite smp" tools/run_battery.sh build/teko runs/final
```

```bash
tools/report.py runs/final
```

The battery runs every stage behind [RESULTS.md](RESULTS.md):

* **ladder**: strength against Stockfish at several limited levels;
* **h2h**: defensive engine against its neutral twin;
* **balanced** and **uho**: the defensive and neutral engines each play the
  same balanced openings, and the worse side of the same unbalanced openings,
  against a common stronger opponent;
* **endgame**: survival in worse endgames;
* **suite**: the only-move suite at four node budgets;
* **smp**: 2 threads against 1.

The `ablation` stage switches off one feature at a time. `report.py` prints
the Markdown tables, including paired differences.

`tools/analyze_draws.py` checks drawn games for missed wins: it asks
Stockfish how the position stood a few moves before each draw by repetition
or by the 50-move rule.
