# TekoEngine

[![CI](https://github.com/sigmamarko/TekoEngine/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/sigmamarko/TekoEngine/actions/workflows/ci.yml)

TekoEngine is a chess engine built to be as hard to beat as possible. It
speaks the UCI protocol, so it plugs into any chess GUI. It defaults to
**"never lose first"**: a draw counts as almost as good as a win, and the
engine plays on for a win only when it is clearly better.

This repository contains everything built for the project: the engine, its
endgame knowledge, the tuned evaluation, and the tools and tests behind
every number below.

## At a glance

| | |
|---|---|
| **Strength** | About 3,050–3,150 on Stockfish 16's limited-strength scale at 10s+0.1s. It scored 69% against Stockfish limited to 2800, 54% against 3000 and 44% against 3190. It can also play at a chosen strength, from 400 to 3,100 Elo, measured and checked in 1,408 games. |
| **Evaluation tuning** | +101 Elo [+73, +131], from Texel tuning on 445k positions |
| **Defensive effect** | When defending a worse position against a stronger opponent, the defensive layer lowers the loss rate by **5.7 percentage points**. This is pooled over four tests, 95% CI [−9.8, −1.7]. |
| **Reliability** | 0 time forfeits, illegal moves or crashes in 11,572 test games. CI runs the full test suite, a sanitizer build and the browser build on every push. |
| **Size** | About 5,700 lines of C++20 engine code, 1,300 lines of tests and 1,500 lines of test tooling |

## Play it in your browser

**[Play TekoEngine](https://claude.ai/artifact/X3kDuu4SNTh4DBC6Fn4XJX)** is a
chessboard page with the engine compiled to WebAssembly. The engine runs on
your own device. The page is hosted on claude.ai and is public: anyone with
the link can open it.

* **Moving:**
  * Press a piece to pick it up and drop it on a square, or click a piece
    and then a square.
  * Dots mark the legal moves, and the square under a dragged piece is
    outlined. A piece dropped where it cannot go flies back.
  * Pieces slide into place with a short sound. Moves, captures, castling,
    promotion, checks and illegal drops each sound different. The speaker
    button turns the sound off.
  * Promotion opens a strip of pieces on the promotion square's file.
* **Premoves:** while TekoEngine thinks, move a piece as usual to queue a
  premove. Its squares turn red, and it is played the moment the engine has
  moved, if it is still legal. A right-click or Esc cancels it.
* **Marks:** right-click a square to mark it, or right-drag to draw an arrow.
  Knight moves get an L-shaped arrow. Hold Shift, Ctrl or Alt for other
  colours; a left click clears them.
* Under the board:
  * **Take back** undoes your last move and the engine's reply.
  * **Hint** draws an arrow for the move the engine would play in your
    place.
  * **Flip** turns the board around.
  * **Resign** ends the game; it asks you to click twice.
* The bars above and below the board show each side's captured pieces and
  material lead. While the engine thinks, its bar shows a progress line.
* **Moves** lists the game. Click a move, or use the arrow buttons or the
  ← → Home End keys, to step through earlier positions. **Copy PGN** copies
  the game for any chess program.
* **Game review:** when a game ends, **Review game** has TekoEngine go back
  over every move.
  * **Depth:** Quick, Standard (the default) or Deep, searching 250,000,
    1 million or 2.5 million positions a move.
    * A quick pass always comes first, about 0.2 seconds a move, and the
      review is ready when it ends.
    * At Standard or Deep, every move is then analysed again, and the
      ratings and numbers sharpen as you watch (about 0.6 or 1.5 seconds a
      move).
  * **Ratings:** every move gets one of these ratings, each with its own
    symbol in a coloured circle. The symbol shows on the corner of the moved
    piece's square, next to the move in the move list and in the
    explanation.
    * **Brilliant (!!):** a sound sacrifice.
    * **Great (!):** the only good move.
    * **Best (★)**, **Excellent (thumbs-up)** and **Good (✓)**.
    * **Book (an open book):** known opening theory.
    * **Inaccuracy (?!)**, **Mistake (?)** and **Blunder (??)**.
    * **Miss (✗):** the opponent's error left a chance, and the move let it
      go.
    * **Only move (→):** there was no choice.
  * **Accuracy and game rating:** each side gets an accuracy figure, and the
    rating that accuracy goes with. The ratings were measured on TekoEngine
    games of known strength ([docs/RESULTS.md](docs/RESULTS.md), section 8).
  * **Game phases:** accuracy in the opening, middlegame and endgame.
  * **Graph and key moments:** White's winning chances over the game, with
    the key moves marked. Click or drag along the graph, or jump from one
    key moment to the next.
  * **Explanations:** for the shown move, the panel gives:
    * why it got its rating, with the tactic named when there is one:
      * "It leaves the knight on e5 hanging: Bxe5 takes it";
      * "It allows a fork: Nc7+ hits the king and the rook";
      * "It allows a pin", "It allows a back-rank mate";
      * "It misses a fork", "It allows mate in 2";
    * the threat the move ignored, found by letting the opponent move twice
      ("It ignores the threat of mate: Qxf7#");
    * what the best move does ("Best was g6, which stops Qxf7#", "Best was
      Nxe5, winning a pawn", "moving the knight to safety");
    * the best line, the line after the move played, and how the winning
      chances changed.

    A green arrow shows the better move. **Show best line** plays it out on
    the board, move by move.
  * **Engine lines:** the engine's three best lines for the position shown.
  * **Explore:** move a piece on the board of a reviewed game to try a line
    of your own. The engine's lines and evaluation follow as you go.
  * **Retry your mistakes:** go back to each of your mistakes and look for a
    better move, or show the solution.
  * **Opening names:** from the ECO classification.
  * **Annotated PGN:** **Copy PGN** adds the ratings, the evaluations and the
    best moves as comments.
  * **How it works:** the review uses the neutral engine, without the draw
    value or the cautious weights, so the ratings are not slanted.
    * It searches two lines per position, which the Great rating needs.
    * Every position gets the same fixed amount of search, so a game always
      gets the same review.
    * The review is kept with the game.
* **Settings**:
  * **You play** picks your colour. When you play Black, the engine moves
    first.
  * **Strength** has two scales, each with its own slider, presets and
    remembered setting.
    * **Chess.com feel** is the default. Its numbers are meant to feel like
      online players of that rating.
      * The slider runs from 400 to 2,400, plus Full.
      * Presets: Beginner (400), Casual (800), Club (1200), Strong (1600),
        Expert (2000) and Full.
      * It plays like a person: natural moves, but it grabs material, hangs
        pieces and misses tactics at the lower levels.
      * It opens like one too, from a hand-made book of common club openings
        (the Italian, Ruy Lopez, Sicilian, French, Caro-Kann, Queen's Gambit,
        London and more). Weaker levels leave it sooner: after 3 plies at
        Beginner, 6 at Club and 11 at Expert.
      * The numbers are an estimate anchored on a player's feedback, not an
        official rating ([docs/RESULTS.md](docs/RESULTS.md), section 9).
        They were retuned after a second report that Club (1200) felt like an
        800.
    * **Real feel** is the measured engine scale.
      * The slider runs from 400 to 2,950 Elo, plus Full.
      * Presets: Beginner (600), Casual (1000), Club (1600), Strong (2200)
        and Full.
      * Below full strength it searches less and now and then picks a weaker
        move.
      * The Elo figures were measured against Stockfish's rated levels
        (section 7).
    * Below full strength the engine takes a moment before moving, as a
      player would. Full thinks for 3 seconds a move.
  * **Defensive mode** turns the defensive layer on or off. Off gives the
    neutral engine.
  * **Rate moves as you play** rates every move during the game, yours and
    TekoEngine's, with the review's rules.
    * **Symbols:** each move's symbol pops in on the corner of the moved
      piece's square once it lands, and next to the move in the move list.
    * **Coach:** a speech bubble notes your last move: its rating, why, and
      the better move ("3… Nf6 is a blunder. It allows mate in 1: Qxf7#.
      Best was g6."). While your move is being rated, the coach is
      "typing". TekoEngine's reply gets a note too when it stands out ("Look
      for a way to punish it").
    * **Sounds:** a chime for a brilliant or great move, a low tone for a
      blunder.
    * Each new position is analysed as it arrives. Your move is checked
      before the engine starts thinking.
* **After a game:** move any piece to explore from any position of a
  finished game, with or without a review. The engine's three best lines and
  its evaluation follow your line, and **Back to the game** returns.
* **Animation:**
  * Pieces float to their square in 0.25 to 0.45 seconds, longer moves
    taking a little longer, and a captured piece fades as the capturing piece
    lands.
  * The board is updated in place, so nothing redraws it mid-move: a piece
    never jumps, even when a rating or the engine's reply arrives during its
    slide.
  * Highlights (last move, selection, check) fade in and out. Rating symbols
    pop in once the piece has landed and shrink away when the next move is
    made. Arrows fade in and out, new moves fade into the move list, and the
    list scrolls smoothly.
  * **Flip** glides every piece, and the rating symbol, to its new square.
  * A win ends in confetti. A retried move makes the board glow when right
    and shake when wrong.
  * All of this follows the system's reduced-motion setting.
* The bar beside the board shows the engine's evaluation from White's side,
  with the score at the end of the side ahead, and the panel shows the line
  it expects.
* **Your games** (the clock button at the top):
  * every finished game is kept in your browser: the last 50, with the
    reviews of the 10 most recent;
  * the panel lists them with the result, the opening, the date and your
    accuracy, under your record ("18 games: 7 wins, 3 draws, 8 losses");
  * **Open** puts a game back on the board to step through, explore,
    review or retry. A reviewed game comes back with its review.
* **Looks** (in Settings):
  * five board colours: Green, Brown, Blue, Grey and Purple;
  * four piece styles: Classic, Flat, Wood and Glass (the same shapes, with
    different finishes);
  * the page theme: Auto, Light or Dark.
* **On phones** the header is compact and the moves are one strip that
  scrolls to the newest move. Settings fold behind their heading: folded on
  phones and open on wide screens, unless you change it.
* The game and the settings are remembered in your browser.

The browser version is the same engine and opening book, with three
differences: it searches on one thread, its hash table is 32 MB, and it has
no tablebases. In testing under Node, a 1-second search reached depth 16
at about 1.3 million positions a second.

To build it yourself you need Emscripten. On Ubuntu 24.04:

```bash
sudo apt-get install emscripten
```

```bash
web/build.sh
```

```bash
python3 -m http.server -d web/dist 8000
```

Then open http://localhost:8000.

To test it:
* `node tests/web/test_node.js` tests the engine build;
* `tests/web/test_ui.js` plays through the page in a headless browser. It needs
  Playwright; its header says how to run it.

* `web/build.sh` compiles the engine with `TEKO_SINGLE_THREAD`, which runs
  each search on the calling thread instead of a thread pool.
* `web/teko_web.cpp` gives the page a small JSON API: legal moves in
  algebraic notation, game status, searches, and the neutral analysis used
  by the game review.
* `web/page/` is the page: markup, styles, and `js/` with one file per topic.
* `web/page/engine/engine-worker.js` runs the engine in a Web Worker, so the board stays
  responsive while it thinks.

## What makes it defensive

The defensive layer sits on top of a strong conventional engine. Each part
has its own UCI option, and `DefensiveMode=false` switches all of them off.
That gives an otherwise identical **neutral twin**, which every feature was
measured against.

**On by default:**

* **Draw value (+0.40).** Every draw is worth +0.40 pawns to the engine:
  repetition, stalemate, the 50-move rule, dead positions and tablebase
  draws. The engine therefore takes a safe draw unless it is clearly better.
* **Draw-aware evaluation.** The score is pulled toward the draw value in
  proportion to how drawish the position is: opposite-coloured bishops, rook
  endings with pawns on one wing, locked pawn chains, missing queens and so
  on. When worse, the engine steers into fortress-like positions; when
  better, it avoids them. The idea comes from Lc0's win/draw/loss contempt.
* **Asymmetric weights.** Danger to its own king counts 175%, the
  opponent's threats 160%, the opponent's passed pawns 145% and the
  opponent's mobility 130%. This produces prophylaxis and restraint. As a
  side effect, the engine's own score is cautious: it rates its side lower
  than a neutral engine would.
* **Mate-threat extension.** If passing the move would get the engine mated,
  it searches that position deeper.
* **Panic time.** When the score drops between iterations, the engine thinks
  up to 2.5× longer, never past its hard time limit.
* **Endgame safety.** A KPK bitbase, recognition of drawn endings, and
  Syzygy tablebases. In lost tablebase endings it plays the move with the
  **longest resistance**.
* **Solid opening book.** As Black: Berlin, Queen's Gambit Declined, Slav
  and Caro-Kann. As White: the Queen's Gambit and fianchetto systems.

**Available but off by default:** *paranoid search* never prunes the
opponent's attacking tries near the engine's own king, and *quiescence
checks* search quiet checks at the edge of the search. Both are good ideas
on paper, but they slow the search by about 30% and cost more than they save
(see [How it was built](#how-it-was-built)).

Design and research notes are in [docs/DEFENSE.md](docs/DEFENSE.md).

## How it was built

The project went through these phases, and the commit history on `main`
follows the same order.

1. **Research.** The sources pointed to several levers:
   * draw scores ("contempt") decide when an engine accepts a draw;
   * Lc0's WDL contempt shows that draw *probability*, not just the score,
     should drive draw-seeking;
   * asymmetric evaluation, as in Komodo's "Defensive" personality and the
     Rodent engine;
   * mate-threat extensions;
   * fortress detection (Guid and Bratko);
   * tablebases for perfect endgames;
   * Stockfish's testing methods: unbalanced "UHO" openings and pentanomial
     statistics.

   Nobody can certify "the most defensive engine in the world", so the goal
   became making defensiveness **measurable**: the loss rate, the survival
   rate from worse positions, and an only-move defence suite.
2. **Board and move generation.** This covers:
   * bitboards with magic lookups, found at start-up with a fixed seed;
   * make/unmake with incremental Zobrist keys;
   * static exchange evaluation (SEE), repetition and the 50-move rule.

   Move counts are exact on 21 standard perft positions, including all
   119,060,324 positions at depth 6 from the start. Legal moves agree with
   python-chess on 100,000 random positions.
3. **Search and UCI.** This covers:
   * principal variation search with aspiration windows, and quiescence search;
   * a lock-free transposition table;
   * staged move ordering with history heuristics;
   * null move, late-move reductions, futility and SEE pruning, singular extensions;
   * a time manager and Lazy SMP multi-threading;
   * the full UCI protocol, plus `bench`, `perft` and `eval` commands.
4. **Evaluation and endgame knowledge.** The evaluation is tapered between
   middlegame and endgame and has 575 tunable weights. They cover material
   and piece-square tables (starting from PeSTO), mobility, pawn structure,
   passed pawns, king safety and threats. The endgame module includes:
   * a KPK bitbase built at start-up, checked against Syzygy on every legal
     position with 0 mismatches;
   * specialised evaluation for KXK, KBNK, KRKP, KQKR and others;
   * scaling for drawn endings: wrong rook pawn, Philidor defence,
     opposite-coloured bishops, queen against a rook fortress.
5. **Opening book and tablebases.** The 55-line built-in repertoire is
   checked so that every line leaves the book side no worse than −0.50 by
   Stockfish's assessment. Syzygy support comes through the MIT-licensed
   Fathom library, and is tested by holding drawn endings against Stockfish.
6. **Tuning.** The engine played 16,000 self-play games, producing 1.2 million
   positions. Stockfish scored 450,000 of them, and a Texel tuner fitted all
   575 weights with the Adam optimiser. Result: **+101 Elo** over the
   starting values.
7. **Designing the defensive layer.** The first version had every defensive
   feature switched on, and it **lost more** than its neutral twin
   (−33 Elo). Paranoid search and quiescence checks had made the search 30%
   slower. Three sets of measurements found the best combination:
   * screening each feature on its own;
   * comparing candidate configurations;
   * defending the worse side of unbalanced openings against Stockfish.

   Those two features became opt-in, and the rest became the default. In
   ablations, every remaining feature pointed the same way: switching off
   any one of them raised the loss rate by 3–7 points.
8. **Final battery.** A strength ladder, head-to-head games against the
   neutral twin, and defence tests against a stronger Stockfish at
   10s+0.1s. By this point, 6,396 test games had been recorded.
9. **Round 2: more caution.** The aim was to make it more defensive still.
   * Four stronger settings were screened, and the two best were retested
     on 520 positions they had not seen.
   * The screening winner, a stronger draw pull plus higher weights, turned
     out to be luck: on fresh positions it lost more often, and it was
     44 Elo weaker.
   * Raising only the asymmetric weights, to 175/160/145/130, lost no more
     often than before. These weights became the default.

   The engine is now more cautious by design. None of the settings saved
   measurably more games, so the earlier defaults were already near the
   best these dials allow. The round added 3,480 games.
10. **Game review and a chosen strength.** These were added for the browser
    page.
    * **The game review** uses a neutral analysis call with the two best
      lines. It rates every move from Brilliant to Blunder, explains the
      ratings, and estimates a game rating from accuracy. That estimate was
      measured on 168 self-play games at known strengths
      ([docs/RESULTS.md](docs/RESULTS.md), section 8).
    * **The strength limit** (Skill 0-100) combines a node budget, several
      candidate moves (MultiPV) and Gaussian noise on their scores.
    * **Calibration:** each Skill setting played Stockfish's rated levels,
      or its stronger neighbour below 1,320. The resulting table maps an
      Elo to a Skill setting.
    * **Checks:** at 1,600 and 2,400 Elo the engine scored 54% and 48%
      against Stockfish set to the same Elo. The calibration and checks took
      1,696 games.
11. **Human-like play (Chess.com feel).** A player rated 800 to 1200 on
    chess.com found the measured levels about 600 Elo too strong for their
    numbers, so the page got a second scale.
    * **The model** rates each move three ways: a glance (the static
      evaluation after it), a quick one-ply look and a deeper search. Like a
      person, it considers only some moves: the natural-looking ones, those
      that win or save material and, at higher levels, the deep search's
      best. Weak levels go by the glance, so they grab material and hang
      pieces.
    * **Calibration:** levels −25 to 90 played TekoEngine's measured levels,
      or a stronger level below 450, in 1,406 games. A chess.com-feel number
      plays 650 Elo below the same Real-feel number up to 1,200, narrowing
      to 250 at 2,400. That gap comes from the player's report, not from an
      official mapping ([docs/RESULTS.md](docs/RESULTS.md), section 9).
    * **Three fixes came from reading its games:** odd openings (1.h4,
      1…Nh6), random moves when far ahead, and no mate against a lone
      king. Each was fixed and the levels measured again.
    * **Retuned:** a second report found Club (1200) played like an 800.
      The gap is now 250 up to 1,200, narrowing to 100 at 2,400. The levels
      now open from a human opening book, and they were measured again with
      it.

## Results

Every number, with its method, is in [docs/RESULTS.md](docs/RESULTS.md). The
opponent is Stockfish 16 with `UCI_LimitStrength`. Brackets are 95%
confidence intervals.

**Strength** (final engine, 10s+0.1s, 60 games per level)

| Opponent | W / D / L | Score |
|---|---|---|
| Stockfish limited to 2800 | +31 =21 −8 | 69.2% |
| Stockfish limited to 3000 | +15 =35 −10 | 54.2% |
| Stockfish limited to 3190 | +10 =33 −17 | 44.2% |

Two threads beat one thread by +31 Elo [0, +63].

**Defence:** the defensive engine against its neutral twin. Both play the
same openings against Stockfish limited to 3190, which is slightly stronger
than TekoEngine.

| Test | Loss rate, defensive vs neutral | Paired difference |
|---|---|---|
| Worse side of UHO openings, 5s+0.05s | 51.8% vs 61.0% | −9.2 pp [−17.1, −1.4] |
| Worse side of UHO openings, 10s+0.1s | 58.7% vs 57.3% | +1.3 pp [−9.8, +12.5] |
| Worse endgames, 10s+0.1s | 50.0% vs 58.3% | −8.3 pp [−19.1, +2.4] |
| Fresh UHO openings and worse endgames, 5s+0.05s (round 2) | 55.8% vs 60.8% | −5.0 pp [−10.9, +0.9] |
| **Pooled over the four defence tests** | | **−5.7 pp [−9.8, −1.7]** |
| Balanced openings, 10s+0.1s | 40.0% vs 38.3% | +1.7 pp [−10.6, +13.9] |

Head to head, the defensive engine scores −9 Elo [−30, +13] against the
neutral twin, with 80% draws. It mostly turns decisive games into draws.

**What this means.** When TekoEngine defends a worse position against a
stronger opponent, the defensive layer saves games. The effect is clear in
fast games and in endgames, but was not detectable from 10-second opening
positions. From equal positions it neither helps nor hurts. Raw strength
remains the biggest defence of all; tuning alone was worth +101 Elo. Round 2
turned the defensive dials further. That made the engine more cautious, but
it saved no extra games.

**Correctness**

| Check | Result |
|---|---|
| Perft: 21 positions, plus depth 6 from the start | exact |
| Move generation vs python-chess (100,000 random positions) | 0 differences |
| KPK bitbase vs Syzygy (every legal position) | 0 mismatches |
| UCI conformance: mates, clock handling, ponder, stop | pass |
| Book exits (Stockfish, depth 16) | all ≥ −0.50 |
| Drawn tablebase endings against Stockfish; longest resistance when lost | pass |
| Time forfeits, illegal moves or crashes in 6,396 games | 0 |

## Project layout

```
src/                        the engine (C++20)
  bitboard, position, movegen   board representation, make/unmake, move generation
  search, movepick, tt          search, move ordering, transposition table
  timeman                       time management
  eval, params                  evaluation; its 575 tuned weights are in params_values.inc
  endgame, tb                   KPK bitbase, endgame rules, Syzygy probing
  defense                       settings of the defensive layer
  book                          built-in opening book (compiled from book/solid.txt)
  uci, datagen                  UCI protocol; self-play data generation for tuning
book/solid.txt              the opening repertoire
tests/unit/                 C++ tests: perft, state consistency, evaluation, KPK vs Syzygy
tests/python/               python-chess tests: move generator fuzz, UCI, book, tablebases
tests/data/                 only-move defence suite (200) and worse endgames (150)
tools/                      match runner, test battery, data generation, tuner, reports
tests/web/                  tests of the browser version
web/                        browser version: build script, JSON API, and the page (web/page/)
third_party/fathom/         Syzygy probing library (MIT licence)
docs/                       DEFENSE.md (design), RESULTS.md (results), TESTING.md (how to test)
.github/workflows/ci.yml    CI: build, tests, sanitizer build
```

## Building

You need CMake 3.16+ and a C++20 compiler (GCC 11+ or Clang 14+).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build -j
```

The binary is `build/teko`. The default build is optimised for the machine
it is built on. To get a binary that runs on other machines, add
`-DTEKO_NATIVE=OFF` to the first command.

## Using it

The quickest way to play is the [browser version](#play-it-in-your-browser).
For the full engine, with all threads and tablebases, use the UCI binary.
TekoEngine speaks UCI, so it works in any chess GUI (Cute Chess, Arena,
BanksiaGUI, Nibbler) and with lichess-bot. Useful commands outside a GUI:

```bash
./build/teko bench
```

```bash
echo -e "position startpos\ngo depth 15\nquit" | ./build/teko
```

`eval` prints the evaluation of the current position, `d` prints the board,
and `perft N` counts the move paths N plies deep.

### Options

| Option | Default | Meaning |
|---|---|---|
| `Hash` | 64 | Transposition table size in MB |
| `MultiPV` | 1 | Number of best lines to search and report |
| `UCI_LimitStrength` / `UCI_Elo` | false / 3100 | Play at a given Elo, 400-3100, measured on Stockfish's limited-strength scale |
| `Skill` | 100 | Playing strength 0-100, where 100 is full strength (used when `UCI_LimitStrength` is off) |
| `Threads` | 1 | Search threads (Lazy SMP) |
| `MoveOverhead` | 50 | Milliseconds kept aside per move to absorb GUI and network lag |
| `OwnBook` / `BookFile` | true / built-in | Opening book (format in `book/solid.txt`) |
| `SyzygyPath` | empty | Directory (or `:`-separated list) of Syzygy tablebases |
| `SyzygyProbeDepth`, `Syzygy50MoveRule`, `SyzygyProbeLimit` | 1, true, 7 | Tablebase probing controls |
| `DefensiveMode` | true | Master switch for the defensive layer (false = neutral twin) |
| `DrawValue` | 40 | Centipawn value of a draw for the engine (positive = draw-seeking) |
| `DrawPull` | 50 | Strength (%) of the draw-aware evaluation |
| `OwnKingSafety` | 175 | Weight (%) of danger to the engine's own king |
| `OppThreats` / `OppPassers` / `OppMobility` | 160 / 145 / 130 | Weight (%) of the opponent's threats, passed pawns and mobility |
| `ParanoidSearch` | false | No pruning of the opponent's attacking tries near our king (costs speed) |
| `MateThreatExtension` | true | Extend when a null move reveals a mate threat |
| `QSearchChecks` | false | Quiet checks at the first quiescence ply (costs speed) |
| `PanicTime` | true | Spend more time when the score drops |

To make the engine play for a win more often, lower `DrawValue`: 0 is
neutral, and negative values avoid draws. For perfect endgame defence,
download the 5-6 piece Syzygy tables and set `SyzygyPath`.

## Testing and reproducing the results

```bash
tools/fetch_assets.sh
```

```bash
ctest --test-dir build --output-on-failure
```

The first command downloads the test books, the 3-4 piece Syzygy tables and
Stockfish. The second runs:
* unit tests and perft;
* the python-chess move-generator fuzz test;
* UCI conformance;
* the book and tablebase tests.

Matches run through `tools/match.py`, which reports pentanomial Elo, loss
rate and survival rate. The whole battery behind the results above is one
command, plus one to summarise it:

```bash
OPP=3190 STAGES="ladder h2h balanced uho endgame suite smp" tools/run_battery.sh build/teko runs/final
```

```bash
tools/report.py runs/final
```

[docs/TESTING.md](docs/TESTING.md) explains each stage. It also covers the
only-move defence suite (`tools/defense_suite.py`) and the draw analysis
(`tools/analyze_draws.py`).

## Tuning the evaluation

```bash
tools/gen_tuning_data.py selfplay --games 16000 --procs 4 --nodes 5000
```

```bash
tools/gen_tuning_data.py label data/selfplay_*.txt --out data/labeled.txt
```

```bash
build/teko-tune data/labeled.txt --epochs 30 --result-weight 0.3 --out src/params_values.inc
```

These three commands:
1. play self-play games and keep quiet positions;
2. score the positions with Stockfish;
3. fit every evaluation weight and rewrite `src/params_values.inc`.

Rebuild afterwards.

## Limitations and next steps

* "The most defensive engine in the world" cannot be proven. What *is*
  shown is a measurable drop in losses when defending, and full-strength
  Stockfish is still far stronger.
* The defensive benefit shows up when the engine is worse. From equal
  positions it is neutral.
* Only the 3-4 piece Syzygy tables were available for testing.
* Next steps:
  * calibrate the drawishness estimate against real draw rates, using the
    self-play data;
  * test at longer time controls;
  * test with 5-6 piece tables;
  * add a neural-network (NNUE) evaluation, which would be the biggest
    strength gain.

## Credits and licences

TekoEngine is free software under the [GNU General Public License](LICENSE),
version 3 or any later version. [THIRD_PARTY.md](THIRD_PARTY.md) has the full
list of the work it builds on.

* **Stockfish:** parts of the engine are based on
  [Stockfish](https://github.com/official-stockfish/Stockfish) (GPL), in places
  line for line. The files say so in their first lines.
* **Starting piece-square values:** PeSTO by Ronald Friederich (Chess
  Programming Wiki).
* **Syzygy probing:** [Fathom](https://github.com/jdart1/Fathom), MIT
  licence, included in `third_party/fathom` with its licence.
* **Test opponent and position labelling:** Stockfish 16. Test opening books
  come from [official-stockfish/books](https://github.com/official-stockfish/books),
  and the test tablebases from python-chess's test data. Both are downloaded
  by `tools/fetch_assets.sh` and not included in this repository.
* **Test framework:** [python-chess](https://github.com/niklasf/python-chess)
  for matches and as a move-generation oracle.
* **Opening names:** the ECO classification from the npm package
  [eco-chess](https://www.npmjs.com/package/eco-chess) 1.0.3 (MIT licence,
  Copyright (c) Harijs Deksnis). `tools/make_openings.py` converts it into
  `web/page/shared/openings.js`.
* **Win-probability and accuracy formulas:** the models lichess publishes for
  its analysis, reimplemented in `web/page/shared/review-core.js`.
* **Research:**
  * Chess Programming Wiki on [contempt](https://www.chessprogramming.org/Contempt_Factor),
    [draws](https://www.chessprogramming.org/Draw),
    [asymmetric evaluation](https://www.chessprogramming.org/Asymmetric_Evaluation)
    and [king safety](https://www.chessprogramming.org/King_Safety);
  * Lc0 on WDL contempt ([GM Matthew Sadler](https://lczero.org/blog/2024/03/gm-matthew-sadler-on-wdl-contempt),
    [implementation](https://draft.lczero.org/blog/2023/07/the-lc0-v0.30.0-wdl-rescale/contempt-implementation));
  * [mate-threat extensions](https://talkchess.com/viewtopic.php?p=227568);
  * [Optimizing Selective Search in Chess](https://arxiv.org/pdf/1009.0550);
  * Guid and Bratko, [Detecting Fortresses in Chess](https://ev.fe.uni-lj.si/1-2-2012/Guid.pdf);
  * [Fishtest mathematics](https://official-stockfish.github.io/docs/fishtest-wiki/Fishtest-Mathematics.html);
  * Stefan Pohl's [UHO openings](https://www.sp-cc.de/uho_2024.htm).
