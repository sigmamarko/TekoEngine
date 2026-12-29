# Tools

Scripts for testing, measuring and tuning TekoEngine, and for making some of its files.
None of them is needed to build or play. Each one explains its options in its first
lines.

[docs/TESTING.md](../docs/TESTING.md) shows the common ones at work. The Python tools
need `pip install -r requirements.txt`, and most need Stockfish and the test books,
which `fetch_assets.sh` downloads into `assets/`.

**Playing strength**

| Script | What it does |
|---|---|
| `match.py` | Plays matches between engines and works out the Elo difference, the loss rate and the survival rate, with intervals |
| `run_battery.sh`, `report.py` | Play all the matches behind [docs/RESULTS.md](../docs/RESULTS.md), and turn them into tables |
| `defense_suite.py` | Finds positions with only one or two moves that hold, and counts how often an engine finds them |
| `analyze_draws.py` | Looks for missed wins in drawn games |
| `select_positions.py` | Picks test positions by Stockfish's evaluation |
| `calibrate_strength.py` | Measures the `Skill` settings against Stockfish's rated levels |

**The browser version**

| Script | What it does |
|---|---|
| `human_feel.js` | Measures the human-like levels |
| `game_rating.js` | Measures which accuracy goes with which strength, for the review's game rating |
| `make_openings.py` | Makes `web/page/shared/openings.js`, the opening names |
| `make_fonts.py` | Makes `web/page/fonts.css`, the page's fonts |
| `make_images.js` | Makes the icon, the preview for shared links and the README's pictures |

**The downloads**

| File | What it is |
|---|---|
| `package-readme.txt` | The note inside each download |

**Tuning the evaluation**

| Script | What it does |
|---|---|
| `gen_tuning_data.py` | Plays games of the engine against itself and has Stockfish score the positions |
| `tune/tune.cpp` | The tuner (built as `build/teko-tune`): fits all the weights and writes `src/params_values.inc` |
