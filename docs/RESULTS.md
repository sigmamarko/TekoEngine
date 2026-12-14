# TekoEngine: test results

All numbers come from this repository's tools, run on a 4-core cloud
machine. The opponent is Stockfish 16 (Ubuntu package). "Limited" means
`UCI_LimitStrength` with the given `UCI_Elo`; Stockfish calibrates that scale
to CCRL at longer time controls, so treat the Elo labels as rough.

* Unless stated otherwise, TekoEngine runs with one thread, 16-32 MB hash and
  its book off, so it plays the test openings.
* Intervals are 95% confidence intervals.
* "Survival" means the game was not lost (win or draw).
* "Paired" comparisons play the same openings with the same seed, so the
  per-opening differences cancel out.

## 1. Correctness

| Check | Result |
|---|---|
| Perft: 21 standard and tricky positions, plus deep perft (start position depth 6 = 119,060,324) | all exact |
| Differential fuzz test against python-chess: legal moves in 100,000 random positions, and perft(3) on random positions | 0 differences |
| Incremental hashes and scores vs full recomputation (every node of depth-3 trees) | consistent |
| KPK bitbase vs Syzygy (every legal KPK position, 150,000+) | 0 mismatches |
| UCI conformance (python-chess): mates in 1-3 found at the exact distance, `movetime`, 2-second clock game, stop/infinite, ponder, no-move positions | pass |
| Book: every line legal, every exit ≥ −0.50 for the book side (Stockfish depth 16) | pass |
| Tablebases: holds drawn KRvKB/KRvKN/KQvKQ endings against Stockfish; longest resistance (maximal DTZ) in lost KQvKR | pass |
| Engine errors, illegal moves or time forfeits in all match games listed below (6,000+ games) | **0** |

## 2. Strength

Untuned engine (PeSTO starting values), 10s+0.1s, balanced openings
(`8moves_v3`), 40 games per level:

| Opponent | W / D / L | Score |
|---|---|---|
| Stockfish limited 1800 | +40 =0 −0 | 100% |
| Stockfish limited 2200 | +38 =2 −0 | 97.5% |
| Stockfish limited 2600 | +30 =7 −3 | 83.8% |

**Evaluation tuning.** The Texel tuner was trained on 445k quiet self-play
positions, labelled 70% by Stockfish scores and 30% by game results.

| Match | Games | Result | Elo |
|---|---|---|---|
| Tuned vs untuned (both neutral), 5s+0.05s | 300 | +127 =131 −42 | **+101** [+73, +131] |

After tuning, the neutral engine scored 41% against Stockfish limited to 3190
at 5s+0.05s (40 games), about 3,130 on that scale.

FINAL_LADDER

## 3. How the defensive layer was chosen

The defensive layer described in [DEFENSE.md](DEFENSE.md) was first built
with every feature on. Measurement showed that this hurt:

| Experiment (5s+0.05s) | Games | Result |
|---|---|---|
| Full original layer vs neutral twin, head to head | 300 | +27 =218 −55, **−33 Elo** [−53, −13]; loss rate 18.3% vs 9.0% |
| Time to depth 12 on the bench, full layer vs neutral | 19 positions | **+30%** (1,115 ms vs 855 ms) |

Screening each feature on its own (neutral engine + one feature, fixed 25k
nodes per move, 300 games each against the neutral twin) found nothing
significant on its own:

| Feature added | Elo vs neutral |
|---|---|
| DrawValue 40 | −14 [−40, +12] |
| DrawPull 50 | −2 [−28, +23] |
| Asymmetric weights | +5 [−25, +34] |
| Paranoid search | −8 [−33, +17] |
| Mate-threat extension | +1 [−23, +25] |
| Quiescence checks | +27 [−2, +56] |

At fixed nodes the search features are not harmful. At a fixed time,
though, paranoid search and quiescence checks make the search 30% slower.
The two candidate configurations without them, played head to head against
the neutral twin at 5s+0.05s (300 games each):

| Candidate | Result | Elo vs neutral |
|---|---|---|
| D1: draw value, draw-aware eval, mate-threat extension, panic time | +32 =222 −46 | −16 [−35, +2] |
| D2: D1 + asymmetric weights | +30 =234 −36 | −7 [−24, +10] |

Against equals, draw-seeking mostly trades wins for draws. The real test of
a defensive engine is **defending against a stronger opponent**. Here the
engine plays the worse side of 200 UHO openings (White is about +1 better)
against Stockfish limited to 3190, at 5s+0.05s, with the same 200 openings
for every configuration:

| Configuration | W / D / L | Survival | Loss rate |
|---|---|---|---|
| Neutral twin | +24 =54 −122 | 39.0% | 61.0% |
| Full original layer | +16 =73 −111 | 44.5% | 55.5% |
| **D2 (the new default)** | +19 =81 −100 | **50.0%** | **50.0%** |

Paired difference, D2 minus neutral: loss rate **−11.0 percentage points**
[−20.4, −1.6]; score +4.2 pp [−2.2, +10.7].

**Decision:** D2 became the default. Paranoid search and quiescence checks
stay available as options but are off by default.

ABLATIONS

FINAL_BATTERY
