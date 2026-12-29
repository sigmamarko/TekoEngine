# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Differential test: TekoEngine's legal move generator against python-chess.

Random games are played with a bias towards captures, checks, promotions,
castling and en passant so that the rare move types are well covered. At every
position the engine's legal move list must equal python-chess's exactly.
"""
import os
import random

import chess

N_POSITIONS = int(os.environ.get("TEKO_FUZZ_POSITIONS", "100000"))

START_FENS = [
    chess.STARTING_FEN,
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "4k3/1P6/8/8/8/8/K7/8 w - - 0 1",
    "r3k2r/8/8/8/3pPp2/8/8/R3K2R b KQkq e3 0 1",
]


def pick_move(board: chess.Board, rng: random.Random) -> chess.Move:
    moves = list(board.legal_moves)
    special = [
        m
        for m in moves
        if board.is_capture(m)
        or m.promotion
        or board.is_castling(m)
        or board.is_en_passant(m)
        or board.gives_check(m)
    ]
    if special and rng.random() < 0.35:
        return rng.choice(special)
    return rng.choice(moves)


def test_legal_moves_match_python_chess(raw_engine):
    rng = random.Random(20261214)
    checked = 0
    while checked < N_POSITIONS:
        board = chess.Board(rng.choice(START_FENS))
        for _ in range(rng.randint(10, 160)):
            if board.is_game_over():
                break
            fen = board.fen(en_passant="fen")
            raw_engine.send(f"position fen {fen}")
            raw_engine.send("moves")
            got = sorted(raw_engine.read_until("moves").split()[1:])
            expected = sorted(m.uci() for m in board.legal_moves)
            assert got == expected, f"move list mismatch for {fen}"
            checked += 1
            board.push(pick_move(board, rng))
    assert checked >= N_POSITIONS


def test_perft_matches_python_chess_on_random_positions(raw_engine):
    rng = random.Random(7)
    for _ in range(40):
        board = chess.Board()
        for _ in range(rng.randint(5, 60)):
            if board.is_game_over():
                break
            board.push(pick_move(board, rng))
        if board.is_game_over():
            continue

        def perft(b: chess.Board, depth: int) -> int:
            if depth == 1:
                return b.legal_moves.count()
            total = 0
            for m in b.legal_moves:
                b.push(m)
                total += perft(b, depth - 1)
                b.pop()
            return total

        raw_engine.send(f"position fen {board.fen(en_passant='fen')}")
        raw_engine.send("perft 3")
        line = raw_engine.read_until("Nodes searched")
        assert int(line.split(":")[1]) == perft(board, 3), board.fen()
