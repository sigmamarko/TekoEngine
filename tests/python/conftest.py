# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Shared fixtures for the TekoEngine Python test-suite.

The engine binary is taken from the TEKO_BIN environment variable (set by
ctest) or defaults to build/teko in the repository.
"""
import os
import pathlib
import subprocess

import pytest

REPO = pathlib.Path(__file__).resolve().parents[2]


def engine_path() -> str:
    path = os.environ.get("TEKO_BIN", str(REPO / "build" / "teko"))
    if not pathlib.Path(path).exists():
        pytest.skip(f"engine binary not found at {path}; build first")
    return path


class RawEngine:
    """Line-oriented access to the engine for debug commands (moves, perft)."""

    def __init__(self, path: str):
        self.proc = subprocess.Popen(
            [path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1
        )

    def send(self, line: str) -> None:
        assert self.proc.stdin is not None
        self.proc.stdin.write(line + "\n")
        self.proc.stdin.flush()

    def read_until(self, prefix: str) -> str:
        assert self.proc.stdout is not None
        while True:
            line = self.proc.stdout.readline()
            if not line:
                raise RuntimeError("engine exited unexpectedly")
            if line.startswith(prefix):
                return line.rstrip("\n")

    def close(self) -> None:
        try:
            self.send("quit")
            self.proc.wait(timeout=5)
        except Exception:
            self.proc.kill()


@pytest.fixture(scope="module")
def raw_engine():
    eng = RawEngine(engine_path())
    yield eng
    eng.close()


@pytest.fixture(scope="session")
def teko_path() -> str:
    return engine_path()
