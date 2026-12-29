#!/usr/bin/env python3
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks drawn games for missed wins: for every draw by repetition or the
50-move rule, Stockfish evaluates the position a few plies before the end. A
draw where one side was clearly better shows who gave the advantage away.

  tools/analyze_draws.py runs/pre_h2h.pgn --engine defensive
"""
import argparse

import chess
import chess.engine
import chess.pgn


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pgn")
    ap.add_argument("--engine", required=True, help="player name to report from")
    ap.add_argument("--plies-before", type=int, default=6)
    ap.add_argument("--nodes", type=int, default=300000)
    ap.add_argument("--threshold", type=int, default=100)
    args = ap.parse_args()

    stats = {"draws": 0, "ahead": 0, "behind": 0, "level": 0}
    with chess.engine.SimpleEngine.popen_uci("/usr/games/stockfish") as sf, open(args.pgn) as f:
        while True:
            game = chess.pgn.read_game(f)
            if game is None:
                break
            if game.headers["Result"] != "1/2-1/2":
                continue
            if game.headers.get("Termination") not in ("threefold_repetition", "fifty_moves", "fivefold_repetition"):
                continue
            moves = list(game.mainline_moves())
            board = game.board()
            for m in moves[: max(0, len(moves) - args.plies_before)]:
                board.push(m)
            info = sf.analyse(board, chess.engine.Limit(nodes=args.nodes))
            white_cp = info["score"].white().score(mate_score=10000)
            ours_white = game.headers["White"] == args.engine
            cp = white_cp if ours_white else -white_cp
            stats["draws"] += 1
            if cp >= args.threshold:
                stats["ahead"] += 1
            elif cp <= -args.threshold:
                stats["behind"] += 1
            else:
                stats["level"] += 1
    print(f"{args.engine}: {stats['draws']} draws by repetition/50 moves; Stockfish {args.plies_before} plies "
          f"before the end: ahead by >= {args.threshold} cp in {stats['ahead']}, behind in {stats['behind']}, "
          f"level in {stats['level']}")


if __name__ == "__main__":
    main()
