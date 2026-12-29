# Using TekoEngine in a chess program

TekoEngine speaks UCI, the language most chess programs use to talk to engines. It
works in Cute Chess, Arena, BanksiaGUI, Nibbler and many others, and with
lichess-bot.

* [Setting it up](#setting-it-up)
* [Options](#options)
* [Settings that help](#settings-that-help)
* [Commands](#commands)

## Setting it up

1. Download the file for your system from the
   [latest release](https://github.com/sigmamarko/TekoEngine/releases/latest) and
   unpack it, or [build it yourself](../README.md#build-it-yourself).
2. In your chess program, look for *Add engine* or *Install new engine*, and choose
   the `teko` file (`teko.exe` on Windows). If it asks for the engine's type or
   protocol, choose UCI.
3. Start a game against it, or let it analyse one.

The program has no window of its own. Started by itself it waits for typed
commands; `quit` ends it.

**The first start.** The downloads are not signed with a paid certificate, so
Windows and macOS don't know them and may refuse them once.

* **Windows:** right-click the zip before you unpack it, choose *Properties*, tick
  *Unblock* and press OK. If a blue window says "Windows protected your PC", choose
  *More info*, then *Run anyway*.
* **macOS:** open Terminal, type `xattr -d com.apple.quarantine ` with a space at
  the end, drag the `teko` file into the window, and press Enter.

Each release lists its files' checksums, so you can check that a download is
complete and unchanged.

## Options

Your chess program shows these in the engine's settings.

| Option | Default | Meaning |
|---|---|---|
| `Hash` | 64 | Memory for positions it has seen, in MB |
| `Threads` | 1 | Processor cores to use |
| `MultiPV` | 1 | How many best lines to search and report |
| `Ponder` | false | Your program sets this when the engine should think on your time |
| `MoveOverhead` | 50 | Milliseconds kept aside per move for delays in the program or the network |
| `OwnBook` | true | Play the opening from TekoEngine's own book |
| `BookFile` | empty | Another book to use instead (same format as `book/solid.txt`) |
| `SyzygyPath` | empty | Folder of Syzygy endgame tables; separate several with `:` (`;` on Windows) |
| `SyzygyProbeDepth`, `Syzygy50MoveRule`, `SyzygyProbeLimit` | 1, true, 7 | When and how the tables are used |

**Playing below full strength**

| Option | Default | Meaning |
|---|---|---|
| `UCI_LimitStrength`, `UCI_Elo` | false, 3100 | Play at a given Elo from 400 to 3100, measured on Stockfish's limited-strength scale |
| `Skill` | 100 | Strength from 0 to 100, used when `UCI_LimitStrength` is off |

**The defensive layer** ([DEFENSE.md](DEFENSE.md) explains each part)

| Option | Default | Meaning |
|---|---|---|
| `DefensiveMode` | true | Switches the whole layer; false gives the neutral twin |
| `DrawValue` | 40 | What a draw is worth to the engine, in hundredths of a pawn |
| `DrawPull` | 50 | How strongly drawish positions pull the score toward a draw, in % |
| `OwnKingSafety` | 175 | Weight of danger to its own king, in % |
| `OppThreats`, `OppPassers`, `OppMobility` | 160, 145, 130 | Weight of the opponent's threats, passed pawns and mobility, in % |
| `MateThreatExtension` | true | Look deeper when passing would get it mated |
| `PanicTime` | true | Think longer when the score drops |
| `ParanoidSearch` | false | Never skip the opponent's attacking tries near its own king; makes the search slower |
| `QSearchChecks` | false | Look at quiet checks at the edge of the search; makes the search slower |

## Settings that help

* **Stronger play:** set `Threads` to the number of cores you want to give it, and
  `Hash` to 256 or more for long games.
* **More wins, fewer draws:** lower `DrawValue`. At 0 a draw is worth nothing, and
  below 0 the engine avoids draws.
* **Perfect endgames:** download [Syzygy tables](https://syzygy-tables.info/) and
  set `SyzygyPath` to their folder. The tables for up to five pieces take about 1 GB.

## Commands

Besides the UCI commands, the program understands these when you type them:

| Command | What it does |
|---|---|
| `bench` | Searches a fixed set of positions. The number of positions searched is the same on every computer, so it shows that a build plays exactly as it should |
| `d` | Prints the board |
| `eval` | Prints the evaluation of the position |
| `perft 5` | Counts the move sequences of the given length |

You can also give `bench` straight away:

```bash
./teko bench
```
