# Contributing to TekoEngine

Thank you for your interest. Bug reports and ideas help as much as code.

## A bug or an idea

Open an [issue](https://github.com/sigmamarko/TekoEngine/issues/new/choose). For a
bug, the most useful things are the position or game (Copy PGN on the page), what
happened, what you expected, and which browser or chess program you use.

## Changing something

1. Fork the repository and make a branch.
2. Build and run the tests that belong to what you change:

   | You change | Run |
   |---|---|
   | `src/`, `book/` | the native tests in [docs/TESTING.md](docs/TESTING.md) |
   | `web/`, or `src/` as well | `web/build.sh`, then the two page tests in [web/README.md](web/README.md) |

3. Open a pull request that says what changes for the player, and why. GitHub runs
   every test on it, on Linux, Windows and macOS.

Small, separate changes are easier to check than one large one.

**Changes to how the engine plays** need a measurement, because most good ideas turn
out to lose strength.

* Run `build/teko bench` before and after. The number of positions stays the same only
  if the play does, so mention the new number in the pull request.
* Play a match against the version before, with `tools/match.py`
  ([docs/TESTING.md](docs/TESTING.md) shows how), and give the result with its
  interval. For the defensive layer, use `--mode defend` as well.

## Style

* C++ and Python are indented with 4 spaces, everything else with 2. The
  [.editorconfig](.editorconfig) tells your editor.
* The page is plain HTML, CSS and JavaScript modules, without a framework and without
  anything loaded from other sites.
* Comments say why, not what.
* Every source file starts with what it is for, the copyright line and
  `SPDX-License-Identifier: GPL-3.0-or-later`. Files that build on other work name it.

## A new version

For whoever looks after the repository:

1. Raise the version in `CMakeLists.txt` and `src/misc.cpp`.
2. Write what is new in `docs/releases/<version>.md`.
3. On GitHub, open *Actions*, choose *Release* and press *Run workflow*. That builds and
   checks the program for each system, and puts the downloads under *Releases*.

The page needs none of this. Every change on `main` that passes the engine's and the
page's checks goes to its web address by itself.

## Licence

By contributing you agree that your work is shared under the project's licence, the
[GNU GPL](LICENSE), version 3 or any later version. Bring in other people's code only
if its licence allows that, and add it to [THIRD_PARTY.md](THIRD_PARTY.md).
