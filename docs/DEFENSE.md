# How TekoEngine defends

TekoEngine is a UCI chess engine built around one goal: **not losing**. This
document explains what that means in practice, the research behind each
design choice, and the setting that controls it. The measured effect of
every feature is in [RESULTS.md](RESULTS.md).

## What "defensive" means here

Nobody can certify an engine as "the most defensive in the world". What we
can do is make defensiveness measurable and optimise for it:

* **Loss rate**: the fraction of games lost, with a 95% confidence interval.
* **Survival rate**: the fraction of games *not* lost when the engine starts
  from the worse side of an unbalanced opening (UHO positions where White is
  clearly better) or endgame.
* **Only-move defence**: the fraction of positions in which the engine finds
  one of the at most two moves that hold, when most moves lose
  (`tools/defense_suite.py`).

Every defensive feature can be switched off, so it can be compared with an
otherwise identical **neutral twin** (`DefensiveMode=false`).

The single biggest cause of losing is simply being weaker, so the defensive
layer sits on top of a fast, strong core engine. That core uses bitboards with
magic move generation, principal variation search, a lock-free transposition
table, null move, LMR, singular extensions, Lazy SMP, a tuned hand-crafted
evaluation, endgame knowledge and Syzygy tablebases.

## The defensive layer

| Feature | UCI option (default) | What it does | Background |
|---|---|---|---|
| Draw value | `DrawValue` (40) | Every draw (repetition, stalemate, 50-move rule, dead or tablebase-drawn ending) scores +0.40 for the engine. The engine prefers a draw to any position it rates below +0.40, and plays on only when it is clearly better. | Contempt factor / draw score ([CPW: Contempt](https://www.chessprogramming.org/Contempt_Factor), [CPW: Draw](https://www.chessprogramming.org/Draw)). The "never lose first" default is negative contempt. |
| Draw-aware evaluation | `DrawPull` (50) | `e' = DV + (e − DV)·(1 − α·D)`, where D is an estimate of how drawish the position is (see below). When the engine is worse, drawish positions look less bad, so it steers into them. When it is better, they look less good, so it keeps winning chances. | Lc0's WDL contempt: the choice between playing for a draw or a win should depend on draw probability, not only on the centipawn score ([Lc0 blog](https://lczero.org/blog/2024/03/gm-matthew-sadler-on-wdl-contempt), [implementation](https://draft.lczero.org/blog/2023/07/the-lc0-v0.30.0-wdl-rescale/contempt-implementation)). |
| Asymmetric king safety | `OwnKingSafety` (175%) | Danger to the engine's own king counts 75% more than the same pattern against the opponent's king. | Asymmetric evaluation ("don't start a wild attack, but worry a lot if the opponent does") ([CPW](https://www.chessprogramming.org/Asymmetric_Evaluation)). Komodo's "Defensive" personality makes king safety the top priority. |
| Respect for the opponent's threats | `OppThreats` (160%), `OppPassers` (145%), `OppMobility` (130%) | Hanging pieces and threats against the engine, the opponent's passed pawns and the opponent's mobility are weighted up. This produces prophylaxis and restraint. | The CPW asymmetric-evaluation example weights the opponent's mobility to "encourage playing for restraint". |
| Paranoid search | `ParanoidSearch` (off, see below) | When the engine's king is under pressure: (1) on the opponent's move, its quiet attacking tries are never pruned by futility or move-count pruning, and its checks and king-zone attacks are reduced less; (2) on the engine's move, reverse futility pruning is off. | Selective search mostly loses games by pruning the opponent's quiet attacking moves. |
| Mate-threat extension | `MateThreatExtension` (on) | If a null-move search shows the engine would be mated after passing, the node is searched one ply deeper. | Mate-threat extensions ([talkchess](https://talkchess.com/viewtopic.php?p=227568), [arXiv:1009.0550](https://arxiv.org/pdf/1009.0550)). |
| Quiet checks in quiescence | `QSearchChecks` (off, see below) | The first quiescence ply also searches quiet checking moves, so mating attacks just past the horizon are seen. | |
| Panic time | `PanicTime` (on) | If the score drops by 0.30 pawns or more between iterations, the engine spends up to 2.5× the planned time (never beyond the hard limit). | |
| Endgame safety | `SyzygyPath` | KPK bitbase (verified exhaustively against Syzygy), drawn-ending recognition and scale factors (wrong rook pawn, opposite-coloured bishops, Philidor/third-rank defence, KRvKB, KRvKN, KQvKRP fortress), 50-move damping. With tablebases, the engine keeps only moves that preserve the best result, and when lost it plays the move with the **longest resistance**. | Guid and Bratko on fortress detection ([2012](https://ev.fe.uni-lj.si/1-2-2012/Guid.pdf)); Fathom ([MIT](https://github.com/jdart1/Fathom)). |
| Solid opening book | `OwnBook` (on) | Berlin, Queen's Gambit Declined, Slav and Caro-Kann as Black; Queen's Gambit and fianchetto systems as White. Every line ends at most −0.50 for the book side by Stockfish's assessment. | |

`DefensiveMode=false` switches the whole layer off: draw value 0, no
draw-aware evaluation, symmetric weights, no paranoid rules, no mate-threat
extension, no quiescence checks, no panic time. The book and tablebases are
separate options.

### What the measurements changed

The first version had every feature on, and testing showed that it lost
*more* often than its neutral twin (−33 Elo head to head). The reason was
speed: paranoid search and quiescence checks made the search about 30% slower
to the same depth. At a fixed time, that costs more depth than it buys
safety.

With those two features switched off, defending the worse side of
unbalanced openings against a stronger Stockfish:

* the default configuration survived 50% of games against the neutral twin's
  39%, cutting the loss rate by 11 percentage points [−20, −2];
* switching on paranoid search and quiescence checks again lowered survival
  to 44.5%.

Both remain available as options, for example for analysis with long
thinking times. All numbers are in [RESULTS.md](RESULTS.md).

Round 2 asked whether turning the dials further makes the engine more
defensive still. Four stronger settings were screened, and the two best were
retested on positions they had not seen.

* **Stronger draw pull plus raised weights** (DrawPull 80, weights
  150/140/130/120): this looked best in the screening, but it lost more
  often on fresh positions and was 44 Elo weaker head to head.
* **Weights 175/160/145/130 alone:** these lost no more often than the old
  125/120/115/110, and head to head they were not significantly weaker
  (−19 Elo [−41, +2]). They became the default.

The engine is now more cautious by design, and it holds worse positions as
well as before. None of the settings tried saved measurably more games
([RESULTS.md, section 6](RESULTS.md#6-round-2-more-caution)).

### Drawishness D

D (0 to 1) combines:

* **knowledge**: the endgame scale factor, which already encodes opposite-coloured
  bishops, rook endings with pawns on one wing, material without pawns, and
  the strong side having few pawns;
* **structure** (with roughly balanced material): missing queens, pawn files
  shared by both sides, locked pawn chains, and a fortress bonus when at
  least three pawn pairs are locked with no pawn levers and no passed pawns;
  passed pawns and files with pawns of only one side reduce D;
* **reduced material**: fewer pieces on the board.

Known theoretical draws (KNNvK, the wrong rook pawn, insufficient material)
score exactly the draw value.

## Why these choices and not others

* **Contempt alone is not enough.** Minimax is invariant under monotonic
  transformations of the evaluation, so a WDL utility such as "maximise
  W + λD" only changes decisions through its draw value. The draw-aware
  evaluation adds information the centipawn score lacks: *how drawish* a
  position is. Two −0.8 positions are not equally dangerous if one is an
  opposite-coloured-bishop ending.
* **Asymmetric terms cost a little strength.** Rodent's asymmetric
  personalities rarely beat its default. So the multipliers are kept modest,
  and each one is ablation-tested on loss rate.
* **Strength first.** Every defensive feature is measured against the
  neutral twin under identical conditions, and the evaluation is tuned
  (Texel method) on self-play results and Stockfish scores.
