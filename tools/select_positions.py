#!/usr/bin/env python3
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Selects test positions by Stockfish evaluation.

Writes the positions of an EPD file in which the side to move stands between
--lo and --hi centipawns (Stockfish, fixed nodes). Used to build the endgame
survival set: positions where the side to move is clearly worse but not lost.

  tools/select_positions.py assets/books/UHO_endgames_4555_v2.epd \\
      --lo -250 --hi -90 --count 200 --out tests/data/endgame_defense.epd
"""
import argparse
import multiprocessing as mp
import random

import chess
import chess.engine

_sf = None


def _init(path, nodes):
    global _sf, _nodes
    _sf = chess.engine.SimpleEngine.popen_uci(path)
    _sf.configure({"Threads": 1, "Hash": 32})
    _nodes = nodes


def _eval(fen):
    board = chess.Board(fen)
    if board.is_game_over():
        return fen, None
    info = _sf.analyse(board, chess.engine.Limit(nodes=_nodes))
    return fen, info["score"].pov(board.turn).score(mate_score=10000)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("epd")
    ap.add_argument("--lo", type=int, required=True)
    ap.add_argument("--hi", type=int, required=True)
    ap.add_argument("--count", type=int, default=200)
    ap.add_argument("--nodes", type=int, default=300000)
    ap.add_argument("--procs", type=int, default=4)
    ap.add_argument("--seed", type=int, default=3)
    ap.add_argument("--out", required=True)
    ap.add_argument("--stockfish", default="/usr/games/stockfish")
    args = ap.parse_args()

    fens = []
    for line in open(args.epd):
        f = line.split()
        if len(f) >= 4:
            fens.append(" ".join(f[:4]) + " 0 1")
    random.Random(args.seed).shuffle(fens)

    chosen = []
    with mp.Pool(args.procs, initializer=_init, initargs=(args.stockfish, args.nodes)) as pool:
        for fen, cp in pool.imap(_eval, fens[: args.count * 12], chunksize=4):
            if cp is not None and args.lo <= cp <= args.hi:
                chosen.append((fen, cp))
                if len(chosen) >= args.count:
                    pool.terminate()
                    break
    with open(args.out, "w") as f:
        f.write(f"# Side to move stands between {args.lo} and {args.hi} cp (Stockfish 16, {args.nodes} nodes).\n")
        for fen, cp in chosen:
            f.write(f'{" ".join(fen.split()[:4])} c0 "sf {cp}";\n')
    print(f"wrote {len(chosen)} positions to {args.out}")


if __name__ == "__main__":
    main()
