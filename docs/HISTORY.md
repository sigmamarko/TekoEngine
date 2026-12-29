# How TekoEngine was built

The project went through the steps below, and the commits on `main` follow the same
order. Every number here comes from [RESULTS.md](RESULTS.md), which also has the
methods. The design itself is in [DEFENSE.md](DEFENSE.md).

## The engine

1. **Research.** The sources pointed to several levers: the value of a draw
   ("contempt"), Lc0's win/draw/loss contempt, asymmetric evaluation as in Komodo's
   "Defensive" personality, mate-threat extensions, fortress detection, endgame
   tables, and Stockfish's testing methods.

   Nobody can certify "the most defensive engine in the world". So the goal became
   making defensiveness **measurable**: the loss rate, the survival rate from worse
   positions, and a suite of positions with only one or two moves that hold.
2. **Board and moves.** Bitboards with magic lookups, making and unmaking moves with
   incremental keys, exchange evaluation, repetitions and the 50-move rule. Move
   counts are exact on 21 standard test positions, up to 119,060,324 positions at
   depth 6 from the start. The legal moves agree with python-chess on 100,000 random
   positions.
3. **Search and UCI.** Principal variation search with a lock-free hash table, staged
   move ordering, the usual pruning and extensions, a time manager, several threads
   (Lazy SMP), and the UCI protocol.
4. **Evaluation and endgames.** 575 tunable weights for material, mobility, pawns,
   king safety and threats, starting from PeSTO's published values. An endgame part
   with an exact king-and-pawn table and rules for drawn endings.
5. **Opening book and tablebases.** A built-in repertoire of 55 lines. Every line
   leaves the side it is meant for no worse than −0.50 by Stockfish's assessment.
   Syzygy tables are read through the Fathom library.
6. **Tuning.** 16,000 games against itself gave 1.2 million positions. Stockfish
   scored 450,000 of them, and a Texel tuner fitted all the weights to those scores
   and the game results. That was worth **+101 Elo**.

## The defensive layer

7. **The first design lost more.** With every defensive feature switched on, the
   engine did worse than its neutral twin (−33 Elo). Two features, paranoid search and
   quiescence checks, had made the search 30% slower. Measuring each feature alone,
   then several combinations, led to the default of today. Those two features became
   optional, and switching off any of the others raised the loss rate by 3 to 7
   points.
8. **The final measurements.** Strength against Stockfish at several levels, games
   against the neutral twin, and defence against a stronger Stockfish: 6,396 games by
   this point.
9. **A second round.** The aim was to make it more defensive still. The best of four
   stronger settings turned out to be luck: on 520 new positions it lost more often.
   Raising only the weights for its own king and the opponent's play lost no more than
   before, so those weights became the default. None of the settings saved measurably
   more games, so the earlier ones were already near the best these dials allow. This
   took 3,480 games.

## The browser page

10. **Game review and a chosen strength.** The review uses a neutral analysis with the
    two best lines, rates every move, and estimates a game rating from the accuracy.
    That estimate was measured on 168 games at known strengths. The strength limit was
    measured against Stockfish's rated levels, and checked at 1600 and 2400 Elo (54%
    and 48% against Stockfish set to the same Elo), in 1,696 games.
11. **Human-like play.** A player rated 800 to 1200 on Chess.com found the measured
    levels about 600 Elo too strong for their numbers, so the page got a second scale.
    * Each move is judged in three ways: at a glance, by a quick look and by a deeper
      search. Like a person, the engine considers only some of the moves. Weak levels
      go by the glance, so they grab material and hang pieces.
    * Reading its games led to three repairs: odd first moves, random moves when far
      ahead, and no mate against a lone king.
    * A second report found Club (1200) too weak. The levels were raised, and they now
      open from a book of common club openings. They were then measured again.
12. **A coach and your games.** Moves rated as you play, with the reasons in a speech
    bubble; deeper reviews that name tactics and threats; finished games kept in the
    browser; boards, piece styles and themes.
13. **Going public.** The page was split into files by topic, the licence and credits
    were completed, and the builds for Windows, macOS and Linux were automated.

## What could come next

* A neural-network (NNUE) evaluation, which would be the biggest gain in strength.
* Calibrating the estimate of how drawish a position is against real draw rates.
* Tests at longer time controls, and with endgame tables for 5 and 6 pieces. So far
  only those for 3 and 4 were available.

## Reading

* Chess Programming Wiki:
  [contempt](https://www.chessprogramming.org/Contempt_Factor),
  [draws](https://www.chessprogramming.org/Draw),
  [asymmetric evaluation](https://www.chessprogramming.org/Asymmetric_Evaluation),
  [king safety](https://www.chessprogramming.org/King_Safety)
* Lc0's contempt:
  [Matthew Sadler's article](https://lczero.org/blog/2024/03/gm-matthew-sadler-on-wdl-contempt),
  [how it works](https://draft.lczero.org/blog/2023/07/the-lc0-v0.30.0-wdl-rescale/contempt-implementation)
* [Mate-threat extensions](https://talkchess.com/viewtopic.php?p=227568) and
  [Optimizing Selective Search in Chess](https://arxiv.org/pdf/1009.0550)
* Guid and Bratko, [Detecting Fortresses in Chess](https://ev.fe.uni-lj.si/1-2-2012/Guid.pdf)
* [The mathematics of engine tests](https://official-stockfish.github.io/docs/fishtest-wiki/Fishtest-Mathematics.html)
  and Stefan Pohl's [unbalanced openings](https://www.sp-cc.de/uho_2024.htm) (UHO)
