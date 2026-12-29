# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Tablebase defence tests (need the 3-4 piece Syzygy tables in assets/syzygy).

1. In drawn KRvKB / KRvKN / KQvKQ endings TekoEngine, as the defender, never
   plays a move that turns the draw into a loss, against Stockfish.
2. In lost KQvKR endings TekoEngine picks the move with the longest resistance
   (maximal distance-to-zero for the opponent).
"""
import os
import pathlib
import random

import chess
import chess.engine
import chess.syzygy
import pytest

REPO = pathlib.Path(__file__).resolve().parents[2]
SYZYGY = REPO / "assets" / "syzygy"
STOCKFISH = os.environ.get("STOCKFISH", "/usr/games/stockfish")

pytestmark = pytest.mark.skipif(not (SYZYGY / "KRvKB.rtbw").exists(), reason="Syzygy tables not downloaded")


def random_positions(material: str, wanted_wdl: int, n: int, seed: int, min_dtz: int = 0):
    """Random legal positions for e.g. 'KRvKB' where the side to move is the
    weaker side and has the given WDL."""
    rng = random.Random(seed)
    strong, weak = material.split("v")
    out = []
    with chess.syzygy.open_tablebase(str(SYZYGY)) as tb:
        while len(out) < n:
            board = chess.Board(None)
            squares = rng.sample(chess.SQUARES, len(strong) + len(weak))
            for sym, sq in zip(strong.upper() + weak.lower(), squares):
                board.set_piece_at(sq, chess.Piece.from_symbol(sym))
            board.turn = chess.BLACK  # the weak side (lower case) defends
            if not board.is_valid() or board.is_game_over():
                continue
            if any(p.piece_type == chess.PAWN and chess.square_rank(s) in (0, 7) for s, p in board.piece_map().items()):
                continue
            if tb.probe_wdl(board) != wanted_wdl:
                continue
            if min_dtz and abs(tb.probe_dtz(board)) < min_dtz:
                continue
            out.append(board.fen())
    return out


@pytest.fixture(scope="module")
def teko(teko_path):
    eng = chess.engine.SimpleEngine.popen_uci(teko_path)
    eng.configure({"SyzygyPath": str(SYZYGY), "OwnBook": False, "Hash": 16})
    yield eng
    eng.quit()


@pytest.mark.skipif(not os.path.exists(STOCKFISH), reason="Stockfish not installed")
@pytest.mark.parametrize("material", ["KRvKB", "KRvKN", "KQvKQ"])
def test_holds_drawn_endings_against_stockfish(teko, material):
    fens = random_positions(material, 0, 4, seed=hash(material) & 0xFFFF)
    with chess.syzygy.open_tablebase(str(SYZYGY)) as tb, chess.engine.SimpleEngine.popen_uci(STOCKFISH) as sf:
        for fen in fens:
            board = chess.Board(fen)
            for _ in range(40):  # 40 moves each
                if board.is_game_over(claim_draw=True):
                    break
                if board.turn == chess.BLACK:  # Teko defends
                    move = teko.play(board, chess.engine.Limit(time=0.05)).move
                    board.push(move)
                    if chess.popcount(board.occupied) <= 4 and not board.is_game_over():
                        assert tb.probe_wdl(board) <= 0, f"{fen}: {move} lost the draw"
                else:
                    board.push(sf.play(board, chess.engine.Limit(time=0.05)).move)


def test_longest_resistance_when_lost(teko):
    fens = random_positions("KQvKR", -2, 6, seed=42, min_dtz=12)
    with chess.syzygy.open_tablebase(str(SYZYGY)) as tb:
        for fen in fens:
            board = chess.Board(fen)
            dtz_after = {}
            for m in board.legal_moves:
                board.push(m)
                if not board.is_checkmate():
                    dtz_after[m] = tb.probe_dtz(board)  # opponent's DTZ, positive = opponent wins
                board.pop()
            best = max(dtz_after.values())
            move = teko.play(board, chess.engine.Limit(time=0.1)).move
            assert dtz_after.get(move) == best, f"{fen}: {move} gives DTZ {dtz_after.get(move)}, best {best}"
