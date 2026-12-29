# TekoEngine

[![CI](https://github.com/sigmamarko/TekoEngine/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/sigmamarko/TekoEngine/actions/workflows/ci.yml)

A free chess engine that plays not to lose. It takes a safe draw over a risky win,
guards its king first, and digs in when it stands worse. It plays on for a win only
when it is clearly better.

* **[Play it in your browser](https://sigmamarko.github.io/TekoEngine/)** at any
  strength, from beginner to full. There is nothing to install.
* **[Download it](https://github.com/sigmamarko/TekoEngine/releases/latest)** for
  Windows, macOS or Linux, to use in a chess program.

<p align="center">
  <img src="docs/images/review.png" width="69%" alt="A finished game under review: the knight sacrifice 6. Nxf7 is rated brilliant, with the reason, the engine's best lines and a rating symbol on every move">
  <img src="docs/images/phone.png" width="25.5%" alt="A game on a phone, with every move rated as it is played and a coach explaining the last one">
</p>

## On the page

* **Play at your strength.** One scale is meant to feel like online players rated
  400 to 2400. The other is a measured engine scale from 400 to 2950 Elo. Both
  end in full strength.
* **Review your games.** Every move is rated from brilliant to blunder, with the
  reason and the better move. You also get your accuracy, the key moments and
  your mistakes to retry.
* **Get coached.** Have your moves rated and explained while you play.

The engine runs on your own device, and your games stay in your browser.
[docs/PLAYING.md](docs/PLAYING.md) explains every button and setting.

## What makes it defensive

* **A draw is worth +0.40 pawns.** It takes a safe draw unless it is clearly
  better.
* **It looks for shelter.** When it stands worse, it steers toward positions that
  tend to be drawn: opposite-coloured bishops, locked pawns, no queens.
* **It worries first.** Danger to its own king counts 175%, the opponent's threats
  160% and the opponent's passed pawns 145%.
* **It takes care in trouble.** It looks deeper when it could be mated, and thinks
  up to 2.5 times longer when its position gets worse.
* **It knows its endgames.** It can use Syzygy endgame tables, and in a lost ending
  it then plays the move that holds out longest.
* **It opens solidly:** the Berlin, Slav, Caro-Kann and Queen's Gambit.

One switch (`DefensiveMode`) turns all of this off, except the openings and the
endgame knowledge. That gives a neutral twin, and every feature was measured
against it. [docs/DEFENSE.md](docs/DEFENSE.md) has the design and the research
behind it.

## How well it works

| | Measured |
|---|---|
| **Strength** | About 3,050 to 3,150 on Stockfish 16's limited-strength scale, at 10 seconds a game plus 0.1 a move |
| **Defence** | 5.7 fewer losses per hundred games than its neutral twin when defending a worse position against a stronger opponent (pooled over four tests, 95% interval 1.7 to 9.8) |
| **Chosen strengths** | At 1600 and 2400 Elo it scored 54% and 48% against Stockfish set to the same Elo |
| **Reliability** | No crash, illegal move or loss on time in 11,572 test games |

Nobody can prove that an engine is the most defensive in the world. What is shown
here is a measured drop in losses when TekoEngine defends. From equal positions the
defensive layer neither helps nor hurts, and full-strength Stockfish is still far
stronger. Every number and its method is in [docs/RESULTS.md](docs/RESULTS.md).

## Use it in a chess program

1. Download the file for your system from the
   [latest release](https://github.com/sigmamarko/TekoEngine/releases/latest) and
   unpack it.
2. In your chess program (Cute Chess, Arena, BanksiaGUI, Nibbler or any other that
   speaks UCI), add a new engine and choose the `teko` file.

[docs/UCI.md](docs/UCI.md) covers the first start on Windows and macOS, the
options, and endgame tables.

## Build it yourself

You need CMake 3.16 or newer and a C++20 compiler (GCC 11 or Clang 14, or newer). On
Windows, use [MinGW-w64](https://www.mingw-w64.org) and add `-G "MinGW Makefiles"` to
the first command.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build -j
```

The engine is `build/teko`, optimised for the computer it was built on. Add
`-DTEKO_NATIVE=OFF` to the first command if it should run on others too.
[web/README.md](web/README.md) explains how to build the browser version.

## Find your way around

| Document | What is in it |
|---|---|
| [docs/PLAYING.md](docs/PLAYING.md) | The browser page: every button and setting |
| [docs/UCI.md](docs/UCI.md) | The program: setting it up, options and commands |
| [docs/DEFENSE.md](docs/DEFENSE.md) | How it defends, and the research behind it |
| [docs/RESULTS.md](docs/RESULTS.md) | Every measurement, with its method |
| [docs/HISTORY.md](docs/HISTORY.md) | How it was built, step by step, and what could come next |
| [docs/TESTING.md](docs/TESTING.md) | Running the tests, matches and the tuner |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Reporting a bug, sharing an idea, changing something |

```
src/            the engine (C++20)
book/           its opening repertoire
third_party/    Fathom, which reads the endgame tables, and licences
web/            the browser version: page and build script
tests/          tests of the engine and the page
tools/          matches, measurements, tuning, pictures
docs/           the documents above
```

## Licence

TekoEngine is free software. You may use, change and share it under the
[GNU General Public License](LICENSE), version 3 or any later version: whoever
shares a changed version shares its source under the same licence. It comes with
no warranty.

Parts of the engine are based on
[Stockfish](https://github.com/official-stockfish/Stockfish), in places line for
line. [THIRD_PARTY.md](THIRD_PARTY.md) lists them, and everything else TekoEngine
builds on. TekoEngine is not affiliated with Stockfish, Chess.com or Lichess.
