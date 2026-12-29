# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Opening book tests: every line is legal, the engine plays book moves, and
every line ends in a position that is acceptable for the book side."""
import os
import pathlib
from concurrent.futures import ThreadPoolExecutor

import chess
import chess.engine
import pytest

REPO = pathlib.Path(__file__).resolve().parents[2]
BOOK = REPO / "book" / "solid.txt"
STOCKFISH = os.environ.get("STOCKFISH", "/usr/games/stockfish")


def book_lines():
    for line in BOOK.read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        sides, weight, *moves = line.split()
        yield sides, int(weight), moves


def test_all_book_lines_are_legal():
    n = 0
    for sides, weight, moves in book_lines():
        assert sides in ("W", "B", "*")
        assert weight > 0
        board = chess.Board()
        for uci in moves:
            move = chess.Move.from_uci(uci)
            assert move in board.legal_moves, f"illegal {uci} in {' '.join(moves)}"
            board.push(move)
        n += 1
    assert n >= 40


def test_engine_plays_book_moves(teko_path):
    white_first = {moves[0] for sides, _, moves in book_lines() if "W" in sides or sides == "*"}
    with chess.engine.SimpleEngine.popen_uci(teko_path) as eng:
        eng.configure({"OwnBook": True})
        result = eng.play(chess.Board(), chess.engine.Limit(time=1.0))
        assert result.move.uci() in white_first
        # As Black after 1.e4 the book answers 1...e5 or 1...c6
        board = chess.Board()
        board.push_uci("e2e4")
        result = eng.play(board, chess.engine.Limit(time=1.0))
        assert result.move.uci() in ("e7e5", "c7c6")


@pytest.mark.skipif(not os.path.exists(STOCKFISH), reason="Stockfish not installed")
def test_book_exits_are_not_worse_than_half_a_pawn():
    lines = list(book_lines())

    def check(part):  # one Stockfish for a third of the lines, each analysed from an empty hash table
        worst = []
        with chess.engine.SimpleEngine.popen_uci(STOCKFISH) as sf:
            sf.configure({"Threads": 1, "Hash": 64})
            for sides, _, moves in part:
                board = chess.Board()
                for uci in moves:
                    board.push_uci(uci)
                info = sf.analyse(board, chess.engine.Limit(depth=16), game=object())
                side = chess.WHITE if sides == "W" else chess.BLACK
                cp = info["score"].pov(side).score(mate_score=10000)
                if cp < -50:
                    worst.append((cp, " ".join(moves)))
        return worst

    with ThreadPoolExecutor(3) as pool:
        worst = sum(pool.map(check, (lines[i::3] for i in range(3))), [])
    assert not worst, f"book lines that leave the book side worse than -0.50: {worst}"
