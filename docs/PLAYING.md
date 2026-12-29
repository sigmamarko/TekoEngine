# Playing TekoEngine in your browser

**[Play TekoEngine](https://sigmamarko.github.io/TekoEngine/)**, or the same page
[on claude.ai](https://claude.ai/artifact/X3kDuu4SNTh4DBC6Fn4XJX).

The page holds the whole engine and runs it on your own device. Your game, your
finished games and your settings stay in your browser, so the two addresses don't
share them.

* [Moving the pieces](#moving-the-pieces)
* [Around the board](#around-the-board)
* [Strength](#strength)
* [Rate moves as you play](#rate-moves-as-you-play)
* [Game review](#game-review)
* [Exploring](#exploring)
* [Your games](#your-games)
* [Looks and sounds](#looks-and-sounds)
* [What differs from the program](#what-differs-from-the-program)

## Moving the pieces

* **Drag** a piece to a square, or **click** the piece and then the square. Dots
  mark the legal moves. A piece dropped where it cannot go flies back.
* **Promotion:** choose the new piece from the strip that opens on the promotion
  square.
* **Premoves:** while TekoEngine thinks, move as usual to queue your next move. Its
  squares turn red, and it is played the moment the engine has moved, if it is
  still legal. A right-click or Esc cancels it.
* **Marks:** right-click a square to mark it, or right-drag to draw an arrow. Hold
  Shift, Ctrl (or Cmd) or Alt for other colours. A left click clears them.

## Around the board

* **The bar beside the board** shows who stands better, from White's side. The
  number is at the end of the side that is ahead. Once the game is over it shows
  the result, or the value of the position you are looking at.
* **The bars above and below** show the captured pieces and who is ahead in
  material. While TekoEngine thinks, its bar shows a moving line.
* **The panel at the side** says whose move it is, what TekoEngine played and how
  it expects the game to go on.
* **Take back** undoes your last move and TekoEngine's reply.
* **Hint** draws an arrow for the move the engine would play in your place.
* **Flip** turns the board around.
* **Resign** ends the game; it asks once more. After a game, **New game** takes its
  place.
* **Moves** lists the game. Click a move, or use the buttons below the list or the
  ← → Home End keys, to look at earlier positions. **Copy PGN** copies the game for
  any chess program.

You choose your colour in the settings. When you play Black, TekoEngine moves
first.

## Strength

There are two scales. Each has its own slider and presets, and remembers its own
setting.

**Chess.com feel**, the default, is meant to feel like online players of that
rating.

* The slider runs from 400 to 2400, then Full.
* The presets are Beginner (400), Casual (800), Club (1200), Strong (1600),
  Expert (2000) and Full.
* It plays like a person: natural moves, but at the lower levels it grabs
  material, hangs pieces and misses tactics.
* It opens like one too, from a hand-made book of common club openings. Weaker
  levels leave it sooner: after 3 half-moves at Beginner, 6 at Club and 11 at
  Expert.
* The numbers are an estimate that rests on one player's feedback, not an official
  rating ([RESULTS.md](RESULTS.md), section 9).

**Real feel** is the measured engine scale.

* The slider runs from 400 to 2950 Elo, then Full.
* The presets are Beginner (600), Casual (1000), Club (1600), Strong (2200) and
  Full.
* Below full strength it searches less, and now and then picks a weaker move.
* The Elo figures were measured against Stockfish's rated levels
  ([RESULTS.md](RESULTS.md), section 7). Levels on this scale feel stronger than
  people with the same number.

Below full strength TekoEngine takes a moment before it moves, as a player would.
At full strength it thinks for 3 seconds a move.

**Defensive mode** turns the defensive layer on or off. Off gives the neutral
engine ([DEFENSE.md](DEFENSE.md)).

## Rate moves as you play

Switch this on in the settings, and every move, yours and TekoEngine's, is rated
by the rules of the game review.

* **Symbols:** each move's symbol pops in on the corner of the moved piece's
  square, and next to the move in the list.
* **The coach** notes your last move: its rating, why, and the better move
  ("3… Nf6 is a blunder. It allows mate in 1: Qxf7#. Best was g6."). TekoEngine's
  reply gets a note too when it stands out.
* **Sounds:** a chime for a brilliant or great move, a low tone for a blunder.

## Game review

When a game ends, **Review game** goes back over every move.

**Depth.** A quick pass always comes first, at about 0.2 seconds a move. At
Standard (the default) or Deep, every move is then analysed again, and the ratings
sharpen as you watch: about 0.6 or 1.5 seconds more a move.

| Symbol | Rating | Meaning |
|---|---|---|
| !! | Brilliant | a sound sacrifice |
| ! | Great | the only good move |
| ★ | Best | the engine's own choice |
| thumbs-up | Excellent | nearly as good as the best |
| ✓ | Good | fine, though something was a little better |
| open book | Book | known opening theory |
| ?! | Inaccuracy | gave away some of the winning chances |
| ? | Mistake | gave away more of them |
| ?? | Blunder | gave away a lot of them |
| ✗ | Miss | the opponent's error left a chance, and the move let it go |
| → | Only move | there was no choice |

What the review shows:

* **Why a move got its rating**, naming the tactic when there is one: "It leaves
  the knight on e5 hanging: Bxe5 takes it", "It allows a fork: Nc7+ hits the king
  and the rook", "It ignores the threat of mate: Qxf7#".
* **What was better, and why:** "Best was g6, which stops Qxf7#". A green arrow
  shows the move, and **Show best line** plays it out on the board.
* **Accuracy** for both sides, and the game rating that such an accuracy usually
  goes with ([RESULTS.md](RESULTS.md), section 8).
* **The graph** of White's winning chances, with the key moments marked. Click or
  drag along it, or jump from one key moment to the next.
* **Game phases:** accuracy in the opening, middlegame and endgame.
* **Your mistakes. Retry your mistakes** takes you back to each one to look for a
  better move, or shows the solution.
* **The opening's name.**

After a review, **Copy PGN** adds the ratings, the evaluations and the best moves
as comments.

The review uses the neutral engine, so the ratings are not slanted toward
defending. Every position gets the same fixed amount of search, so a game always
gets the same review.

## Exploring

Once a game is over, move any piece, from any of its positions, to try a line of
your own. The engine's three best lines and the evaluation follow you. **Back to
the game** returns.

## Your games

The clock button at the top opens your finished games: the last 50, with the
reviews of the 10 most recent. **Open** puts a game back on the board to step
through, explore, review or retry.

## Looks and sounds

* **Board:** Green, Brown, Blue, Grey or Purple.
* **Pieces:** Classic, Flat, Wood or Glass.
* **Theme:** Auto (follows your device), Light or Dark.
* **Sounds:** moves, captures, castling, promotion, checks and illegal drops each
  sound different. The speaker button turns them off.
* **Motion:** if your device is set to reduce motion, the page does too.

On a phone the moves are one strip that scrolls to the newest move, and the
settings fold behind their heading.

## What differs from the program

The page runs the same engine with the same opening book, but it searches on one
thread, its hash table is 32 MB and it has no endgame tables. The
[program](UCI.md) is stronger. Chess.com feel, the ratings and the review exist
only on the page.
