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
| Time forfeits, illegal moves or crashes by TekoEngine in all 11,572 recorded match games below | **0** (Stockfish lost on time 11 times, in fast games) |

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

**Final engine** (defensive defaults, book off), 10s+0.1s, balanced
openings, 60 games per level:

| Opponent | W / D / L | Score | Elo diff [95% CI] |
|---|---|---|---|
| Stockfish limited 2800 | +31 =21 −8 | 69.2% | +140 [+73, +220] |
| Stockfish limited 3000 | +15 =35 −10 | 54.2% | +29 [−29, +89] |
| Stockfish limited 3190 | +10 =33 −17 | 44.2% | −41 [−103, +19] |

That puts TekoEngine at roughly 3,050-3,150 on Stockfish's limited-strength
scale at this time control. It is a strong engine, though far below
full-strength Stockfish.

**Multi-core search:** 2 threads against 1 thread, 100 games at 5s+0.05s:
+15 =79 −6, **+31 Elo** [0, +63].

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

### Ablations: is every remaining feature pulling its weight?

Starting from the default, each feature was switched off on its own (or
changed). Setup: same test (worse side of the same 200 UHO openings against
Stockfish limited to 3190, 5s+0.05s). The default was run twice to measure
run-to-run noise. Loss-rate differences are paired against the mean of the
two default runs on the same openings. Positive means the variant loses more
often than the default.

| Configuration | W / D / L | Survival | Loss rate vs default (paired, 95% CI) |
|---|---|---|---|
| default (run 1) | +19 =81 −100 | 50.0% | (reference) |
| default (run 2) | +29 =64 −107 | 46.5% | (reference) |
| neutral twin (whole layer off) | +24 =54 −122 | 39.0% | **+9.2 pp [+1.4, +17.1]** |
| + paranoid search + quiescence checks | +16 =73 −111 | 44.5% | +3.8 pp [−5.1, +12.6] |
| DrawValue 0 | +19 =71 −110 | 45.0% | +3.2 pp [−4.7, +11.2] |
| DrawPull 0 (no draw-aware evaluation) | +26 =60 −114 | 43.0% | +5.2 pp [−3.3, +13.8] |
| symmetric weights (no asymmetry) | +18 =65 −117 | 41.5% | +6.8 pp [−1.2, +14.7] |
| no mate-threat extension | +20 =62 −118 | 41.0% | +7.2 pp [−1.0, +15.5] |
| no panic time | +19 =71 −110 | 45.0% | +3.2 pp [−5.4, +11.9] |
| DrawValue 80 | +20 =75 −105 | 47.5% | +0.8 pp [−8.0, +9.5] |

What this shows:

* Switching the whole layer off costs about 9 points of loss rate, which is
  statistically significant.
* Every single-feature removal moves in the same direction, costing 3 to 7
  points. Each interval alone includes zero, because 200 games per variant
  cannot separate effects that small. The consistency across all six,
  together with the significant combined effect, is the evidence that the
  features help together.
* Doubling the draw value to 80 gives nothing extra, so 40 stays.

A few of these runs include a single game in which Stockfish lost on time.
TekoEngine never lost on time.

## 4. Final battery (10s+0.1s, default configuration)

Here the defensive engine and its neutral twin each play the *same* openings
against the same opponent, Stockfish limited to 3190, which is slightly
stronger than TekoEngine.

| Test | Defensive W / D / L | Neutral W / D / L | Loss rate, defensive vs neutral | Paired difference [95% CI] |
|---|---|---|---|---|
| Worse side of UHO openings (150) | +6 =56 −88 | +9 =55 −86 | 58.7% vs 57.3% | +1.3 pp [−9.8, +12.5] |
| Worse endgames (120) | +1 =59 −60 | +0 =50 −70 | **50.0% vs 58.3%** | **−8.3 pp** [−19.1, +2.4] |
| Balanced openings (120) | +16 =56 −48 | +19 =55 −46 | 40.0% vs 38.3% | +1.7 pp [−10.6, +13.9] |

Head to head against the neutral twin (200 games): +17 =161 −22,
−9 Elo [−30, +13], with 80% draws.

### Only-move defence suite

Holding moves found in the 200 positions of `tests/data/defense_suite.epd`:

| Nodes per position | Defensive | Neutral |
|---|---|---|
| 5,000 | 86.0% | 87.0% |
| 20,000 | 96.0% | 94.0% |
| 100,000 | 98.5% | 97.0% |
| 1,000,000 | 100.0% | 100.0% |

The suite turned out easy for TekoEngine. With a normal search budget it
finds almost every holding move in either mode, so it mainly confirms that
the defensive layer does not hurt tactical defence.

## 5. Conclusions

Four independent tests had TekoEngine defend a worse position against a
stronger opponent. Defensive minus neutral loss rate in each:

| Test | Loss rate difference [95% CI] |
|---|---|
| UHO openings, 5s+0.05s (400 defensive games vs 200 neutral) | −9.2 pp [−17.1, −1.4] |
| UHO openings, 10s+0.1s (150 vs 150) | +1.3 pp [−9.8, +12.5] |
| Worse endgames, 10s+0.1s (120 vs 120) | −8.3 pp [−19.1, +2.4] |
| Fresh UHO openings and worse endgames, 5s+0.05s (520 vs 520, section 6) | −5.0 pp [−10.9, +0.9] |
| **Pooled (inverse-variance)** | **−5.7 pp [−9.8, −1.7]** |

* **When defending a worse position, the defensive layer loses less often.**
  The pooled reduction is about 6 percentage points of loss rate, and it is
  statistically significant. The effect was clearest in fast games and in
  endgames. In UHO openings at 10s+0.1s it was not detectable. The fourth
  test, run later on positions not used before, repeated the result.
* **From equal positions it changes little.** Against the neutral twin and
  against Stockfish from balanced openings, the differences are within
  noise: −9 Elo, and +1.7 pp loss rate. Draw-seeking turns some wins and some
  losses into draws.
* **Strength is the biggest lever.** Evaluation tuning gained 101 Elo, which
  is worth far more than any single defensive feature. The first version of
  the defensive layer was slower and therefore *lost more* (−33 Elo). The
  search-side features were made opt-in for that reason.
* **Zero defects in testing.** Across all match games TekoEngine never lost on
  time, never played an illegal move and never crashed. Stockfish lost on time
  in a handful of fast games.

What would make TekoEngine more defensive still:

* calibrate the drawishness estimate D against real draw rates, using the
  existing self-play data;
* run longer time controls and more games, to pin down the effect at
  10s+0.1s and above;
* use the 5-6 piece Syzygy tables (download them and set `SyzygyPath`);
* add a neural-network evaluation, the biggest strength gain available,
  which helps defence most.

Section 6 tried the simplest lever first: turning the existing dials further.

## 6. Round 2: more caution

The question was whether TekoEngine can be made more defensive still by
turning its defensive dials further. The test is the same as in the
ablations: the worse side of UHO openings against Stockfish limited to 3190,
at 5s+0.05s. The engine build is current, so the default was measured again
as the baseline. The weights are listed as OwnKingSafety / OppThreats /
OppPassers / OppMobility, in percent.

**Stage 1: screening.** 200 openings (seed 11), each setting paired against
the default:

| Setting | W / D / L | Loss rate | vs default (paired, 95% CI) |
|---|---|---|---|
| default: 125/120/115/110, DrawPull 50 | +23 =68 −109 | 54.5% | (reference) |
| a2: 150/140/130/120 | +16 =70 −114 | 57.0% | +2.5 pp [−7.1, +12.1] |
| a3: 175/160/145/130 | +14 =83 −103 | 51.5% | −3.0 pp [−13.1, +7.1] |
| p80: DrawPull 80 | +15 =70 −115 | 57.5% | +3.0 pp [−6.8, +12.8] |
| a2p80: a2 and DrawPull 80 | +32 =69 −99 | 49.5% | −5.0 pp [−14.6, +4.6] |

No difference was significant. The best setting, a2p80, went forward, with
a3 as the fallback.

**Stage 2: confirmation on positions the screening had not used.**

* Fresh games: two new sets of 200 UHO openings (seeds 12 and 13) and the
  120 worse endgames of `tests/data/endgame_defense.epd`, all at 5s+0.05s.
  That is 520 paired games per configuration.
* Head to head: 200 games against the default from balanced openings.
* The rule was fixed in advance. A candidate is adopted only if it loses no
  more often than the default on the fresh games, and is not significantly
  weaker head to head.

| Configuration | UHO seed 12 | UHO seed 13 | Worse endgames | Losses of 520 | Loss rate vs default (paired) |
|---|---|---|---|---|---|
| default | +16 =72 −112 | +14 =81 −105 | +1 =46 −73 | 290 (55.8%) | (reference) |
| a2p80 | +25 =65 −110 | +21 =68 −111 | +0 =38 −82 | 303 (58.3%) | +2.5 pp [−3.4, +8.4] |
| a3 | +17 =76 −107 | +18 =69 −113 | +3 =49 −68 | 288 (55.4%) | −0.4 pp [−6.0, +5.2] |
| neutral twin | +16 =56 −128 | +25 =63 −112 | +3 =41 −76 | 316 (60.8%) | +5.0 pp [−0.9, +10.9] |

| Head to head against the default | Result | Elo |
|---|---|---|
| a2p80 | +12 =151 −37 | **−44** [−66, −22] |
| a3 | +15 =159 −26 | −19 [−41, +2] |

What this shows:

* **The screening winner was luck.** On fresh positions a2p80 lost more
  often than the default, and head to head it was clearly weaker. Over all
  720 paired games, screening included, it came out level: +0.4 pp
  [−4.6, +5.4]. Raising the weights and pulling harder toward draws, both
  at once, bends the evaluation far enough to cost strength.
* **a3 passed the rule, narrowly.**
  * It lost no more often than the default: −0.4 pp on the fresh games, and
    −1.1 pp [−6.0, +3.8] over all 720.
  * Head to head it was not significantly weaker. At −19 Elo it was close
    to the line, so it may be slightly weaker against equal opposition.
* **No setting saved measurably more games than the old default.** The
  defaults from section 3 were already close to the best that these dials
  can reach.
* **The neutral twin lost more often again.** On the same fresh games it
  lost 5.0 points more often than the old default (the fourth test in
  section 5). Against the new default the gap was 5.4 points
  [−0.6, +11.4].

**Decision.** a3's weights (175/160/145/130) became the new default. DrawValue
40 and DrawPull 50 are unchanged.

The new default is the more cautious engine by construction:

* danger to its own king counts 75% more than the same danger to the
  opponent's king;
* the opponent's threats, passed pawns and mobility count 60%, 45% and 30%
  more.

It holds worse positions as well as the old default, but not measurably
better. One side effect: the engine's own score is more pessimistic about
its side than before, for example −1.43 instead of −0.83 in the same
middlegame.

Round 2 added 3,480 games. TekoEngine had 0 time losses, illegal moves or
crashes in them, and Stockfish lost on time 5 times.

## 7. Playing at a chosen strength

TekoEngine can play weaker on purpose, so that people can play it at their
own level: the browser page's Strength slider, and the UCI options
`UCI_LimitStrength` with `UCI_Elo` (or `Skill`, 0 to 100). Below Skill 100
the engine does three things:

* **Node budget:** it searches at most 200 × 3000^(Skill/100) nodes: 200 at
  Skill 0, 13,400 at Skill 50 and 600,000 near 100.
* **Candidate moves:** it keeps the best 4 to 20 moves (MultiPV), with more
  candidates at lower Skill.
* **Noise:** it adds Gaussian noise of 200 × (1 − Skill/100)^1.5 centipawns
  to each candidate's score and plays the highest. The noise is 200 at
  Skill 0, 71 at Skill 50 and 0 at 100. The best move stays the most likely,
  but weaker moves get played now and then. Mates count as 15 pawns, so the
  weakest settings can miss them.

**Calibration** (`tools/calibrate_strength.py`):

* **Matches:** each Skill value played a 16-game pilot, then 80 games against
  the opponent closest to the pilot's estimate.
* **Conditions:** 10s+0.1s, balanced openings (`8moves_v3`), both colours,
  book off.
* **Opponent:** Stockfish 16 limited to a UCI_Elo near the expected strength.
  Below Stockfish's lowest level (1320), the opponent was the next stronger
  Skill value, so those figures are chained.

| Skill | Opponent | Result | Elo [95% CI] |
|---|---|---|---|
| 90 | Stockfish 2730 | +24 =35 −21 | 2743 [2683, 2804] |
| 80 | Stockfish 2580 | +25 =23 −32 | 2550 [2479, 2618] |
| 70 | Stockfish 2230 | +39 =14 −27 | 2283 [2209, 2361] |
| 60 | Stockfish 1900 | +31 =9 −40 | 1861 [1785, 1933] |
| 50 | Stockfish 1490 | +28 =8 −44 | 1420 [1351, 1483] |
| 45 | Stockfish 1380 | +32 =5 −43 | 1332 [1252, 1407] |
| 40 | Skill 45 | +19 =8 −53 | 1174 [1095, 1241] |
| 35 | Skill 40 | +21 =8 −51 | 1037 [941, 1116] |
| 30 | Skill 35 | +21 =6 −53 | 890 [809, 959] |
| 25 | Skill 30 | +29 =9 −42 | 833 [749, 911] |
| 20 | Skill 25 | +20 =5 −55 | 670 [582, 742] |
| 10 | Skill 20 | +16 =7 −57 | 473 [384, 544] |
| 0 | Skill 10 | +25 =8 −47 | 375 [291, 450] |

* **Full strength:** Skill 100 is about 3,100 (section 2).
* **Chained rows:** each interval is relative to the row above it, so the
  errors add up towards Skill 0.
* **A discarded first round:** it used steps of 20 below Skill 60. Each
  setting met an opponent about 600 Elo stronger and scored 3%, and a score
  that lopsided pins down very little.

**Use.** `UCI_Elo` (400 to 3100) and the page's slider (400 to 2950, plus
Full) interpolate linearly between these points (`SkillElo` in
`src/search.cpp`). At a limited strength the page also turns the book off,
as in the calibration.

**Check** at two points between the measured ones, against Stockfish at
the same UCI_Elo (80 games each, 10s+0.1s, new openings):

| UCI_Elo | Result | Score | Elo difference [95% CI] |
|---|---|---|---|
| 1600 | +40 =7 −33 | 54.4% | +30 [−39, +102] |
| 2400 | +26 =25 −29 | 48.1% | −13 [−80, +53] |

Both are within the noise of an even score.

**Caveats.**

* **Engine Elo, not online or FIDE ratings:** Stockfish's limited-strength
  scale is calibrated against engines at longer time controls.
* **Below 1,320 the figures are rough:** they come from self-play, where
  rating gaps between versions of one engine tend to be exaggerated.

TekoEngine had no time losses, illegal moves or crashes in these 1,696 games.
Stockfish lost on time once.

## 8. Game review: estimated game rating

After a game, the browser page's review gives each side an accuracy, and a
**game rating**: the strength that accuracy usually goes with.

**Method** (`tools/game_rating.js`):

* **Games:** TekoEngine played itself at 14 known strengths (UCI_Elo 400 to
  3000, section 7), 12 games each and up to 200 plies, with the browser build
  and the book off.
* **Review:** every game was reviewed exactly as the page does it. The
  neutral engine gave every position 250,000 nodes and two lines, and the
  accuracies used `web/page/shared/review-core.js`.
* **Samples:** both sides of each game count, so each strength has 24
  accuracy samples. There were 168 games, about 144 plies each.

| UCI_Elo | Mean accuracy | Standard deviation |
|---|---|---|
| 400 | 69.6 | 12.3 |
| 600 | 73.5 | 10.7 |
| 800 | 78.5 | 6.8 |
| 1000 | 84.2 | 6.4 |
| 1200 | 80.9 | 10.3 |
| 1400 | 87.1 | 7.3 |
| 1600 | 89.7 | 4.2 |
| 1800 | 90.4 | 2.4 |
| 2000 | 92.1 | 2.2 |
| 2200 | 92.3 | 2.6 |
| 2400 | 94.8 | 1.6 |
| 2600 | 95.3 | 3.3 |
| 2800 | 98.3 | 0.9 |
| 3000 | 98.7 | 0.7 |

The page maps a game's accuracy to a rating by interpolating this table. The
1000 and 1200 rows are out of order, so they are pooled into one point
(82.5 → 1100), which keeps the table rising.

**Caveats.**

* **One game says little.** At low strength the spread is over 10 accuracy
  points, which is several hundred Elo.
* **The top end saturates.** At 2800 and above the review's own search
  rarely finds an error, so accuracies bunch near 99.
* **It is TekoEngine's scale.** The games were engine against engine. A
  human with the same accuracy need not have the same rating.

**Deeper reviews.** The page's review can sharpen its quick pass (250,000
nodes a position, the table above) with a Standard (1 million) or Deep
(2.5 million) pass. A deeper search judges the same moves a little
differently, so each depth has its own table.

* **Method** (`tools/game_rating.js --rereview` and `--paired`): 42 of the 168
  games above were reviewed again, and both sides of each game were compared with
  their quick review.
  * Standard: all 42 games, 3 at each of the 14 strengths, which gives 84 pairs.
  * Deep: 14 of them, 2 at each of 7 strengths (400 to 2800), which gives 28 pairs.
* **The table:** the quick table, shifted by a straight-line fit of the
  accuracy change over Elo (the pairs are few at each strength).

| Depth | Pairs | Mean accuracy change | Change per 1000 Elo |
|---|---|---|---|
| Standard | 84 | −0.59 | −0.19 |
| Deep | 28 | −0.70 | −0.15 |

* **Small changes:** the fitted shift runs from −0.35 accuracy points at 400 Elo to
  −0.84 at 3000 for Standard, and from −0.52 to −0.91 for Deep.
* **Single strengths are noisy:** one ranged from +0.6 to −2.5. The
  straight-line fit smooths them.

## 9. Chess.com feel: human-like play at an online-rating number

The page has two strength scales. **Real feel** is the measured engine scale
of section 7. **Chess.com feel**, the default, plays like a person and puts
a number on it that is meant to feel like an online rating.

**Why a second scale.**

* **Too strong for the number.** A player rated 800 to 1200 on chess.com
  found the Real-feel levels about 600 Elo or more stronger than their
  number. That fits section 7's caveat: Stockfish's limited levels are an
  engine scale, calibrated against engines.
* **Not human errors.** At Real feel the engine mostly plays sound moves and
  loses through small slips. In the self-play games of section 8, Real 1000
  made 0.3 blunders per player per game, and only 21% of the players
  blundered at all.

**The human-like move choice** (`human_move` in `web/teko_web.cpp`, level
−50 to 100; x is the level divided by 100, and 0 below 0). Every legal move
gets three values from the mover's side:

* **glance:** the static evaluation after the move. It sees material and
  piece activity but not the opponent's answers, so a piece left hanging
  looks fine.
* **quick:** a one-ply search with captures. It sees direct recaptures.
* **deep:** a search of the 6 best moves within 2,000 × 250^x nodes (2,000
  at level 0, 32,000 at 50, 500,000 at 100). The other moves take the lower
  of their quick value and the sixth deep value.

Like a person, it considers only some of the moves:

* the 6 most natural-looking ones (the best glance values);
* the 2 best at a quick look (material won or saved);
* the deep search's best, more of them the stronger the level (6x,
  rounded).

Of these it plays the one with the highest (1 − x)² · glance +
2x(1 − x) · quick + x² · deep, plus Gaussian noise of 15 + 50(1 − x)
centipawns. Below level 0 the noise grows by 4 centipawns per level (100
more at −25), and one more natural-looking move is considered per 2
levels. Scores are capped at ±15 pawns, and a mate in n plies the searches
see counts 20 pawns less n centipawns. The engine's own book is off: the
openings come from a human book (below).

* **Level 0** goes by appearances: it takes material and develops to active
  squares, and hangs pieces and walks into tactics.
* **Level 50** weighs the three views equally: it sees recaptures and short
  tactics, and misses longer ones.
* **Level 100** is close to a node-limited search.

**Openings** (`web/page/shared/human-book.js`, used by the page and by the measuring
tools alike):

* **The book:** a hand-made tree of common club openings, with a relative
  frequency at every branch: 1.e4 55, 1.d4 30, 1.Nf3 5, 1.c4 5 and a few
  rarer moves.
  * Against 1.e4: 1…e5, the Sicilian, French, Caro-Kann and Scandinavian.
  * After 1.e4 e5: the Italian, Ruy Lopez, Scotch and others.
  * Against 1.d4: the Queen's Gambit, London, Nimzo-Indian, King's Indian,
    Grünfeld and Dutch.
  * It holds 179 lines and 320 positions, and transpositions meet.
* **How deep:** a level plays from the book for its first round(3 + level/8)
  plies, between 2 and 14, while the position is in it. It then works the
  moves out as above.
* **The frequencies** are an estimate of what club players choose, not
  counted from a game database.

Three rules came from looking at the first version's games:

* **Only some moves considered.** The first version chose among all legal
  moves. In quiet positions the noise outweighed the small differences
  between natural and odd moves.
  * In 23 games at the presets, 20 of the 46 first moves pushed a rook's or
    knight's pawn or put a knight on the rim (1.h4, 1.g4, 1.Na3, 1…Nh6).
  * With the filter, 18 of 120 did.
  * With the filter and the book, 4 of 120 did, in the 60 games below. White
    opened 1.e4 or 1.d4 in 54 of them.
* **Mates beat material.** A first version capped mates at 15 pawns too.
  When it was already far ahead, every safe move looked the same, so it
  moved at random.
* **Against a lone king** it plays the engine's move (100,000 nodes). In the
  first version's games at level 16, four of six reached 200 plies with one
  side a queen or more up against a bare king. With this rule, 12 of 12
  games at level 16 ended in mate, and at −25, 10 of 12 (one stalemate, one
  repetition).

**Measuring the levels** (`tools/human_feel.js`, with the book):

* **Matches:** each level played a pilot, then a match against TekoEngine at
  the measured Real-feel Elo nearest the pilot's estimate.
  * Levels −25 to 40: two passes, each a 16-game pilot and 60 games.
  * Level 50: two passes, of 40 and 60 games.
  * Levels 60 to 90: one pass, an 8- or 16-game pilot and 30 or 40 games.
* **Below Real 450:** the opponent was the next stronger level already
  measured, so those rows are chained.
* **Conditions:** the browser build, two engine instances (no shared hash
  table), the start position with colours alternating, and the levels'
  randomness varying the games. A game still going after 200 plies was
  adjudicated by a neutral analysis: a win at 5 pawns or more, otherwise a
  draw.
* **Fit:** each row is the maximum-likelihood fit to its matches. A chained
  opponent counts at its own row's fit.

| Level | Opponents | Results | Real-feel Elo [95% CI] |
|---|---|---|---|
| 90 | Real 2350 | +20 =5 −5 | 2541 [2397, 2684] |
| 80 | Real 2350 | +3 =9 −18 | 2159 [2016, 2303] |
| 70 | Real 2150 | +12 =6 −22 | 2061 [1950, 2172] |
| 60 | Real 1700 | +13 =4 −13 | 1700 [1576, 1824] |
| 50 | Real 1600, Real 1550 | +15 =5 −20, +23 =9 −28 | 1535 [1466, 1604] |
| 40 | Real 1250, Real 1250 | +28 =0 −32, +30 =2 −28 | 1244 [1182, 1306] |
| 30 | Real 1000, Real 950 | +36 =2 −22, +34 =3 −23 | 1049 [985, 1113] |
| 20 | Real 700, Real 750 | +30 =2 −28, +32 =4 −24 | 754 [692, 817] |
| 10 | Level 20, level 20 | +5 =1 −54, +10 =3 −47 | 441 [352, 530] |
| 5 | Level 10, level 10 | +15 =4 −41, +11 =4 −45 | 250 [179, 322] |
| 0 | Level 5, level 5 | +9 =3 −48, +9 =6 −45 | −4 [−84, 75] |
| −25 | Level 0, level 0 | +5 =8 −47, +6 =9 −45 | −289 [−373, −205] |

* **Chained rows:** an interval leaves out the uncertainty of the row it was
  measured against, so the errors add up towards −25.
* **Noise between passes:** the two passes of one level differed by up to
  about 85 Elo against the Real-feel levels (level 20: 712 and 797), and up
  to about 150 in the chained rows. One pass is only a rough guide. Levels
  80 and 90 had one 30-game match each, and their order is uncertain.
* **Earlier versions:** each change was followed by a new measurement. The
  table is for the final version.
  * The move filter made levels 30 and up about 200 Elo stronger (level
    70: 1803 without it, 2018 with it).
  * Before the mate rules, games that neither side could win ended in
    draws, so the weak levels were closer together. Level −25 drew 14 of
    30 games against level 0 then, and 17 of 120 later.
  * The book made the weakest levels stronger (level 0: −62 without it, −4
    with it). The others moved within the noise.

**The chess.com-feel mapping.** A chess.com-feel number C plays at the
Real-feel Elo C − gap(C), and the page interpolates the level from the
table above (`HUMAN_LEVELS` in `web/page/js/config.js`).

* **The gap** is 250 up to C = 1200, then narrows in a straight line to 100
  at C = 2400. It comes from two reports from the same player, rated 800 to
  1200 on chess.com.
  * **First report:** the Real-feel levels felt about 600 or more stronger
    than their number. The first gap was 650 up to 1200, narrowing to 250 at
    2400.
  * **Second report:** with that gap, Club (1200) played at Real 550, level
    14. It felt like a chess.com 800, about 400 too weak.
  * So Real 550 felt like 800, a gap of about 250. The human-like play
    loses the way people do, which people punish, so it feels weaker than
    its Elo measured against engines.
  * The narrowing above 1200 is an assumption, not a measurement.
* **The presets:**

| Preset | Chess.com feel | Plays at Real feel | Level | Book plies |
|---|---|---|---|---|
| Beginner | 400 | 150 | 3 | 3 |
| Casual | 800 | 550 | 13 | 5 |
| Club | 1200 | 950 | 27 | 6 |
| Strong | 1600 | 1400 | 45 | 9 |
| Expert | 2000 | 1850 | 64 | 11 |
| Full | – | full strength | – | the engine's own book |

**How it errs** (`tools/game_rating.js --human`): 12 self-play games per
preset, with the book, reviewed as the page does. Each figure is per player
per game, and both sides of each game count. The Real-feel rows come from
the games of section 8.

| Strength | Accuracy | Blunders | Mistakes | Misses | Inaccuracies | Players with a blunder |
|---|---|---|---|---|---|---|
| Beginner (400, level 3) | 76.7 | 1.4 | 0.6 | 0.1 | 1.3 | 67% |
| Casual (800, level 13) | 80.0 | 1.1 | 1.0 | 0.3 | 1.6 | 63% |
| Club (1200, level 27) | 80.7 | 0.9 | 0.6 | 0.4 | 2.1 | 46% |
| Strong (1600, level 45) | 90.9 | 0.1 | 0.3 | 0.2 | 1.6 | 8% |
| Expert (2000, level 64) | 93.2 | 0.1 | 0.1 | 0.0 | 0.8 | 8% |
| Real 400 | 69.6 | 1.5 | 3.0 | 2.6 | 6.8 | 83% |
| Real 800 | 78.5 | 1.0 | 1.3 | 1.1 | 5.6 | 67% |
| Real 1200 | 80.9 | 0.7 | 1.0 | 0.8 | 3.8 | 46% |
| Real 1600 | 89.7 | 0.0 | 0.5 | 0.3 | 2.9 | 4% |
| Real 2000 | 92.1 | 0.0 | 0.3 | 0.1 | 2.0 | 0% |

* **Fewer odd moves:** at every preset it makes fewer inaccuracies than the
  Real-feel engine at the same number (Casual 1.6, Real 800 5.6). Its
  errors are hung pieces and missed threats.
* **The blunders fade with the level:** 1.4 a game at Beginner, 1.1 at
  Casual, 0.9 at Club, then 0.1 at Strong and Expert.
* **Endings:** 50 of the 60 games ended in mate, 8 in draws (stalemate,
  repetition or too little material), and 2 reached 200 plies.

**Caveats.**

* **Not an official rating.** No published mapping between an engine scale
  and chess.com ratings was found. The anchor is two reports from one
  player, and the gap is a single, easily changed function (`cfGap` in the
  page).
* **A simple model of a person.** Its opening knowledge is a small
  hand-made book, and it has no clock or mood. Its errors come from looking
  too briefly, not from misjudging a position.
* **The game rating** in the review still comes from section 8's
  engine-scale table. On the Chess.com-feel scale the page adds the same
  gap to it.
