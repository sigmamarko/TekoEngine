#!/usr/bin/env python3
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generates and labels training data for the Texel tuner.

  tools/gen_tuning_data.py selfplay --games 18000 --procs 4 --nodes 5000 --out data/selfplay
      runs `teko datagen` in parallel processes (popular Lichess positions and
      UHO openings as starting points) and writes data/selfplay_<i>.txt

  tools/gen_tuning_data.py label data/selfplay_*.txt --out data/labeled.txt --nodes 5000 --procs 4
      adds a Stockfish score (white's view) as a fourth field to every line;
      teko-tune then uses it as the score label.

Line format: <fen> | <result> | <teko score> [| <stockfish score>]
"""
import argparse
import multiprocessing as mp
import os
import pathlib
import subprocess
import sys

import chess
import chess.engine

REPO = pathlib.Path(__file__).resolve().parents[1]


def selfplay(args) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    books = [REPO / "assets/books/popularpos_lichess_v3.epd", REPO / "assets/books/UHO_4060_v4.epd"]
    procs = []
    per = args.games // args.procs
    for i in range(args.procs):
        book = books[1] if i % 4 == 3 else books[0]  # one in four processes starts from UHO positions
        out = f"{args.out}_{i}.txt"
        cmd = [args.engine, "datagen", "games", str(per), "nodes", str(args.nodes), "seed", str(args.seed + i),
               "out", out, "book", str(book), "random", "4"]
        procs.append(subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True))
    for p in procs:
        for line in p.stdout:
            if "done" in line or "000/" in line:
                print(line.strip(), flush=True)
        p.wait()


_engine = None


def _init(path: str, nodes: int) -> None:
    global _engine, _nodes
    _engine = chess.engine.SimpleEngine.popen_uci(path)
    _engine.configure({"Threads": 1, "Hash": 16})
    _nodes = nodes


def _label(line: str) -> str:
    fen = line.split("|")[0].strip()
    board = chess.Board(fen)
    info = _engine.analyse(board, chess.engine.Limit(nodes=_nodes))
    cp = info["score"].white().score(mate_score=2000)
    cp = max(-2000, min(2000, cp))
    return f"{line.rstrip()} | {cp}"


def label(args) -> None:
    lines = []
    for path in args.files:
        with open(path) as f:
            lines.extend(l for l in f if l.count("|") == 2)
    print(f"labelling {len(lines)} positions with {args.procs} Stockfish processes", flush=True)
    with mp.Pool(args.procs, initializer=_init, initargs=(args.stockfish, args.nodes)) as pool, \
            open(args.out, "w") as out:
        for i, res in enumerate(pool.imap(_label, lines, chunksize=256)):
            out.write(res + "\n")
            if (i + 1) % 100000 == 0:
                print(f"  {i + 1}/{len(lines)}", flush=True)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("selfplay")
    s.add_argument("--games", type=int, default=16000)
    s.add_argument("--procs", type=int, default=4)
    s.add_argument("--nodes", type=int, default=5000)
    s.add_argument("--seed", type=int, default=1)
    s.add_argument("--engine", default=str(REPO / "build" / "teko"))
    s.add_argument("--out", default=str(REPO / "data" / "selfplay"))
    l = sub.add_parser("label")
    l.add_argument("files", nargs="+")
    l.add_argument("--out", default=str(REPO / "data" / "labeled.txt"))
    l.add_argument("--nodes", type=int, default=5000)
    l.add_argument("--procs", type=int, default=4)
    l.add_argument("--stockfish", default="/usr/games/stockfish")
    args = ap.parse_args()
    selfplay(args) if args.cmd == "selfplay" else label(args)


if __name__ == "__main__":
    main()
