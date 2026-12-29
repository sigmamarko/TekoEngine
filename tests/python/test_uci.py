# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""UCI protocol conformance tests driven by python-chess."""
import os
import time

import chess
import chess.engine
import pytest


@pytest.fixture(scope="module")
def engine(teko_path):
    eng = chess.engine.SimpleEngine.popen_uci(teko_path, timeout=20)
    eng.configure({"Hash": 16})
    yield eng
    eng.quit()


def test_identification_and_options(engine):
    assert engine.id["name"].startswith("TekoEngine")
    for name in ["Hash", "Threads", "MoveOverhead", "DefensiveMode", "DrawValue", "DrawPull",
                 "OwnKingSafety", "ParanoidSearch", "MateThreatExtension", "QSearchChecks", "PanicTime",
                 "MultiPV", "Skill", "UCI_LimitStrength", "UCI_Elo"]:
        assert name in engine.options, name


MATES = [
    # (fen, mate in N moves); all verified with Stockfish 16 at depth 24
    ("r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4", 1),
    ("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", 1),
    ("r2q1k1r/ppp1bB1p/2np4/6N1/3PP1bP/8/PPP5/RNB2RK1 w - - 0 1", 2),
    ("r5rk/5p1p/5R2/4B3/8/8/7P/7K w - - 0 1", 3),
    ("2r3k1/p4p2/3Rp2p/1p2P1pK/8/1P4P1/P3Q2P/1q6 b - - 0 1", 3),
    ("1k1r4/pp1b1R2/3q2pp/4p3/2B5/4Q3/PPP2B2/2K5 b - - 0 1", 3),
    ("3r1r1k/1p3p1p/p2p4/4n1NN/6bQ/1BPq4/P3p1PP/1R5K w - - 0 1", 3),
]


@pytest.mark.parametrize("fen,n", MATES)
def test_finds_forced_mates(engine, fen, n):
    board = chess.Board(fen)
    info = engine.analyse(board, chess.engine.Limit(depth=2 * n + 10))
    score = info["score"].pov(board.turn)
    assert score.is_mate() and score.mate() == n, f"{fen}: {score}"


def test_no_legal_moves_returns_null_move(raw_engine):
    # Checkmated and stalemated positions: the engine must still answer.
    for fen in ["7k/6Q1/6K1/8/8/8/8/8 b - - 0 1", "7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"]:
        raw_engine.send(f"position fen {fen}")
        raw_engine.send("go depth 3")
        assert raw_engine.read_until("bestmove") == "bestmove 0000"


def test_legal_moves_from_many_positions(engine):
    board = chess.Board()
    for _ in range(60):
        if board.is_game_over():
            break
        result = engine.play(board, chess.engine.Limit(nodes=2000))
        assert result.move in board.legal_moves
        board.push(result.move)


def test_movetime_is_respected(engine):
    board = chess.Board("r1bq1rk1/ppp2ppp/2n2n2/3pp3/1bPP4/2N1PN2/PP1B1PPP/R2QKB1R w KQ - 0 7")
    start = time.monotonic()
    result = engine.play(board, chess.engine.Limit(time=0.5))
    elapsed = time.monotonic() - start
    assert result.move in board.legal_moves
    assert elapsed < 0.9, elapsed


def test_clock_management_never_flags(engine):
    """Fast self-play with a tight clock: no move may exceed the remaining time."""
    board = chess.Board()
    clocks = [2.0, 2.0]
    inc = 0.02
    while not board.is_game_over(claim_draw=True) and board.ply() < 160:
        side = 0 if board.turn == chess.WHITE else 1
        start = time.monotonic()
        result = engine.play(
            board,
            chess.engine.Limit(white_clock=clocks[0], black_clock=clocks[1], white_inc=inc, black_inc=inc),
        )
        used = time.monotonic() - start
        clocks[side] -= used
        assert clocks[side] > 0, f"flagged at ply {board.ply()}"
        clocks[side] += inc
        board.push(result.move)


def test_infinite_and_stop(engine):
    board = chess.Board()
    with engine.analysis(board) as analysis:
        time.sleep(0.5)
        analysis.stop()
        best = analysis.wait()
    assert best.move in board.legal_moves


def test_ponder_and_ponderhit(engine):
    board = chess.Board()
    result = engine.play(board, chess.engine.Limit(time=0.2), ponder=True)
    assert result.move in board.legal_moves
    board.push(result.move)
    # python-chess handles ponderhit/stop internally on the next play() call
    if result.ponder is not None:
        board.push(result.ponder)
        result2 = engine.play(board, chess.engine.Limit(time=0.2), ponder=True)
        assert result2.move in board.legal_moves


@pytest.mark.skipif(os.name != "posix", reason="limits the stack the Unix way")
def test_deep_search_with_a_small_default_stack(teko_path):
    """macOS gives a thread only 512 KB unless it asks for more. A deep search must work even with less."""
    import resource

    def small_stack():
        resource.setrlimit(resource.RLIMIT_STACK, (160 * 1024, resource.getrlimit(resource.RLIMIT_STACK)[1]))

    with chess.engine.SimpleEngine.popen_uci(teko_path, timeout=20, preexec_fn=small_stack) as eng:
        info = eng.analyse(chess.Board("8/8/1p1k4/pP1p1p1p/P2P1P1P/3K4/8/8 w - - 0 1"), chess.engine.Limit(depth=70))
        assert info["depth"] >= 70


def test_defensive_mode_can_be_switched_off(engine):
    engine.configure({"DefensiveMode": False})
    board = chess.Board()
    result = engine.play(board, chess.engine.Limit(depth=6))
    assert result.move in board.legal_moves
    engine.configure({"DefensiveMode": True})
