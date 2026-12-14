# TekoEngine

A UCI chess engine designed to be as hard to beat as possible. TekoEngine
defaults to **never lose first**: a draw counts as almost as good as a win,
and the engine plays on for a win only when it is clearly better.

* **Defensive layer**: draw value, draw-aware evaluation, asymmetric king
  safety and threat weights, mate-threat extension and panic time. A
  paranoid search near its own king and quiet checks in quiescence are
  available as options. Every part has its own UCI option, so it can be
  measured against a neutral twin. See [docs/DEFENSE.md](docs/DEFENSE.md).
* **Strong core**: bitboards with magic lookups, PVS with aspiration windows,
  a lock-free transposition table, null move, LMR, futility and SEE pruning,
  singular extensions, multi-threaded Lazy SMP search, and a Texel-tuned
  hand-crafted evaluation.
* **Endgame knowledge**: a KPK bitbase (exhaustively verified against
  Syzygy), drawn-ending recognition, and Syzygy tablebase support with
  longest-resistance play in lost endings.
* **Solid opening book** built into the binary (Berlin, QGD, Slav, Caro-Kann).

The measured results (strength, loss rate, survival rate, only-move
defence) are in [docs/RESULTS.md](docs/RESULTS.md). In short:

* about 3,050-3,150 on Stockfish's limited-strength scale at 10s+0.1s;
* evaluation tuning gained +101 Elo;
* when defending a worse position against a stronger opponent, the defensive
  layer lowers the loss rate by about 6 percentage points
  (pooled, 95% CI [−11.9, −0.9]);
* zero time forfeits, illegal moves or crashes in 6,396 test games.

## Building

Requires CMake 3.16+ and a C++20 compiler (GCC 11+ or Clang 14+).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build -j
```

The binary is `build/teko`. For a binary that runs on other machines, add
`-DTEKO_NATIVE=OFF` (the default optimises for the build machine).

## Using it

TekoEngine speaks UCI, so it works in any chess GUI (Cute Chess, Arena,
BanksiaGUI, Nibbler) and with lichess-bot. Useful commands outside a GUI:

```bash
./build/teko bench
```

```bash
echo -e "position startpos\ngo depth 15\nquit" | ./build/teko
```

`eval` prints the evaluation of the current position, `d` prints the board,
and `perft N` counts move paths.

### Options

| Option | Default | Meaning |
|---|---|---|
| `Hash` | 64 | Transposition table size in MB |
| `Threads` | 1 | Search threads (Lazy SMP) |
| `MoveOverhead` | 50 | Milliseconds kept aside per move to absorb GUI and network lag |
| `OwnBook` / `BookFile` | true / built-in | Opening book (format in `book/solid.txt`) |
| `SyzygyPath` | empty | Directory (or `:`-separated list) of Syzygy tablebases |
| `SyzygyProbeDepth`, `Syzygy50MoveRule`, `SyzygyProbeLimit` | 1, true, 7 | Tablebase probing controls |
| `DefensiveMode` | true | Master switch for the defensive layer (false = neutral twin) |
| `DrawValue` | 40 | Centipawn value of a draw for the engine (positive = draw-seeking) |
| `DrawPull` | 50 | Strength (%) of the draw-aware evaluation |
| `OwnKingSafety` | 125 | Weight (%) of danger to the engine's own king |
| `OppThreats` / `OppPassers` / `OppMobility` | 120 / 115 / 110 | Weight (%) of the opponent's threats, passed pawns and mobility |
| `ParanoidSearch` | false | No pruning of the opponent's attacking tries near our king (costs speed; off by default) |
| `MateThreatExtension` | true | Extend when a null move reveals a mate threat |
| `QSearchChecks` | false | Quiet checks at the first quiescence ply (costs speed; off by default) |
| `PanicTime` | true | Spend more time when the score drops |

To make the engine play for a win more often, lower `DrawValue` (0 is
neutral; negative values avoid draws).

## Testing

```bash
tools/fetch_assets.sh
```

```bash
ctest --test-dir build --output-on-failure
```

The first command downloads test books, the 3-4 piece Syzygy tables and
Stockfish. The second runs the unit tests, perft, the python-chess move
generator fuzz test, UCI conformance, book and tablebase tests.
[docs/TESTING.md](docs/TESTING.md) describes the match and defence
benchmarks (`tools/match.py`, `tools/defense_suite.py`) and how the
evaluation is tuned (`tools/gen_tuning_data.py`, `teko-tune`).

## Credits

* Initial piece-square values: PeSTO by Ronald Friederich (Chess Programming Wiki).
* Syzygy probing: [Fathom](https://github.com/jdart1/Fathom) (MIT licence, in `third_party/fathom`).
* Many techniques are described on the [Chess Programming Wiki](https://www.chessprogramming.org);
  testing methodology follows Stockfish's Fishtest (pentanomial statistics, UHO openings).
