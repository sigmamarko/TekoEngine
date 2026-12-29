#!/usr/bin/env python3
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Engine-vs-engine match runner used to test TekoEngine.

Two modes:

  pairs   every opening is played twice with colours reversed (game pairs),
          which removes most of the opening bias; results are reported with
          pentanomial statistics (the model used by Fishtest).
  defend  the first engine always plays one side of the opening (by default
          the side NOT to move, i.e. Black in the UHO books where White is
          better) and we measure how often it survives (wins + draws).

Examples:

  tools/match.py --engine name=teko,cmd=build/teko \\
                 --engine name=sf1800,cmd=/usr/games/stockfish,option.UCI_LimitStrength=true,option.UCI_Elo=1800 \\
                 --openings assets/books/UHO_4060_v4.epd --games 200 --tc 10+0.1 --concurrency 4

  tools/match.py compare runs/a.json runs/b.json   # paired comparison of two runs

Adjudication is deliberately conservative so that defensive resources are
not cut short: 3-4 piece Syzygy tables (if --syzygy is given), and a resign
rule that needs BOTH engines to agree on a decisive score for several moves.
"""
from __future__ import annotations

import argparse
import asyncio
import dataclasses
import json
import math
import os
import random
import sys
import time
from typing import Optional

import chess
import chess.engine
import chess.pgn

try:
    import chess.syzygy
except ImportError:  # pragma: no cover
    chess.syzygy = None

MATE_CP = 100000


# --------------------------------------------------------------------------
# Configuration
# --------------------------------------------------------------------------
@dataclasses.dataclass
class EngineSpec:
    name: str
    cmd: list[str]
    options: dict


def convert_value(v: str):
    if v.lower() in ("true", "false"):
        return v.lower() == "true"
    try:
        return int(v)
    except ValueError:
        return v


def parse_engine(text: str) -> EngineSpec:
    kv = {}
    for part in text.split(","):
        key, _, value = part.partition("=")
        kv[key.strip()] = value.strip()
    name = kv.pop("name")
    cmd = kv.pop("cmd").split()
    options = {k[len("option."):]: convert_value(v) for k, v in kv.items() if k.startswith("option.")}
    return EngineSpec(name, cmd, options)


@dataclasses.dataclass
class TimeControl:
    base: float
    inc: float

    @staticmethod
    def parse(text: str) -> "TimeControl":
        base, _, inc = text.partition("+")
        return TimeControl(float(base), float(inc or 0))


def load_openings(path: str) -> list:
    openings = []
    if path.endswith(".pgn"):
        with open(path, encoding="utf-8", errors="replace") as f:
            while True:
                game = chess.pgn.read_game(f)
                if game is None:
                    break
                openings.append(("moves", [m.uci() for m in game.mainline_moves()]))
    else:
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                fields = line.strip().split()
                if len(fields) < 4 or fields[0].startswith("#"):
                    continue
                if len(fields) >= 6 and fields[4].isdigit() and fields[5].isdigit():
                    fen = " ".join(fields[:6])
                else:
                    fen = " ".join(fields[:4]) + " 0 1"
                openings.append(("fen", fen))
    return openings


def opening_board(opening) -> chess.Board:
    kind, data = opening
    if kind == "fen":
        return chess.Board(data)
    board = chess.Board()
    for uci in data:
        board.push_uci(uci)
    return board


# --------------------------------------------------------------------------
# Statistics
# --------------------------------------------------------------------------
def elo_from_score(s: float) -> float:
    s = min(max(s, 1e-6), 1 - 1e-6)
    return -400.0 * math.log10(1.0 / s - 1.0)


def wilson(k: int, n: int, z: float = 1.96) -> tuple[float, float]:
    if n == 0:
        return (0.0, 1.0)
    p = k / n
    den = 1 + z * z / n
    centre = (p + z * z / (2 * n)) / den
    half = z * math.sqrt(p * (1 - p) / n + z * z / (4 * n * n)) / den
    return (max(0.0, centre - half), min(1.0, centre + half))


def summarize(records: list[dict], first: str, mode: str) -> dict:
    """Statistics from the first engine's point of view."""
    w = d = l = 0
    for r in records:
        s = r["score_first"]
        if s == 1:
            w += 1
        elif s == 0.5:
            d += 1
        else:
            l += 1
    n = w + d + l
    out = {"engine": first, "games": n, "wins": w, "draws": d, "losses": l}
    if n == 0:
        return out
    score = (w + 0.5 * d) / n
    out["score"] = score
    out["loss_rate"] = l / n
    out["loss_rate_ci95"] = wilson(l, n)
    out["survival_rate"] = (w + d) / n
    out["survival_rate_ci95"] = wilson(w + d, n)
    out["draw_rate"] = d / n

    # Standard error: pentanomial over game pairs when possible
    pairs = {}
    for r in records:
        pairs.setdefault(r["pair"], []).append(r["score_first"])
    pair_scores = [sum(v) / len(v) for v in pairs.values() if len(v) == 2]
    if mode == "pairs" and len(pair_scores) >= 2:
        mu = sum(pair_scores) / len(pair_scores)
        var = sum((x - mu) ** 2 for x in pair_scores) / len(pair_scores)
        se = math.sqrt(var / len(pair_scores))
        penta = [0] * 5
        for v in pairs.values():
            if len(v) == 2:
                penta[int(round(sum(v) * 2))] += 1
        out["pentanomial"] = penta
    else:
        var = (w * (1 - score) ** 2 + d * (0.5 - score) ** 2 + l * score ** 2) / n
        se = math.sqrt(var / n)
    out["elo"] = elo_from_score(score)
    out["elo_ci95"] = (elo_from_score(score - 1.96 * se), elo_from_score(score + 1.96 * se))
    if w + l > 0:
        out["los"] = 0.5 * (1 + math.erf((w - l) / math.sqrt(2 * (w + l))))
    terminations = {}
    for r in records:
        terminations[r["termination"]] = terminations.get(r["termination"], 0) + 1
    out["terminations"] = terminations
    bad = ("time forfeit", "illegal move", "engine error")
    out["errors"] = sum(1 for r in records if r["termination"] in bad and r["score_first"] == 0)
    out["opponent_errors"] = sum(1 for r in records if r["termination"] in bad and r["score_first"] == 1)
    return out


def print_summary(s: dict, opponent: str) -> None:
    if not s.get("games"):
        print("no games")
        return
    lo, hi = s["elo_ci95"]
    print(f"{s['engine']} vs {opponent}: {s['games']} games  +{s['wins']} ={s['draws']} -{s['losses']}  "
          f"score {100 * s['score']:.1f}%  Elo {s['elo']:+.0f} [{lo:+.0f}, {hi:+.0f}]")
    llo, lhi = s["loss_rate_ci95"]
    slo, shi = s["survival_rate_ci95"]
    print(f"  loss rate {100 * s['loss_rate']:.1f}% [{100 * llo:.1f}, {100 * lhi:.1f}]   "
          f"survival {100 * s['survival_rate']:.1f}% [{100 * slo:.1f}, {100 * shi:.1f}]   "
          f"draws {100 * s['draw_rate']:.1f}%")
    if "pentanomial" in s:
        print(f"  pentanomial (LL, LD, DD/WL, WD, WW): {s['pentanomial']}")
    print(f"  terminations: {s['terminations']}  errors: {s['errors']} (opponent: {s.get('opponent_errors', 0)})")


# --------------------------------------------------------------------------
# Games
# --------------------------------------------------------------------------
class Adjudicator:
    def __init__(self, syzygy_path: Optional[str], resign_cp: int, resign_moves: int):
        self.tb = None
        if syzygy_path and chess.syzygy is not None and os.path.isdir(syzygy_path):
            self.tb = chess.syzygy.open_tablebase(syzygy_path)
        self.resign_cp = resign_cp
        self.resign_moves = resign_moves

    def check(self, board: chess.Board, scores: dict) -> Optional[tuple[str, str]]:
        if self.tb is not None and chess.popcount(board.occupied) <= 4 and not board.castling_rights:
            try:
                wdl = self.tb.probe_wdl(board)
            except (KeyError, IndexError, chess.syzygy.MissingTableError):
                wdl = None
            if wdl is not None:
                if wdl == 2:
                    return ("1-0" if board.turn == chess.WHITE else "0-1", "tablebase")
                if wdl == -2:
                    return ("0-1" if board.turn == chess.WHITE else "1-0", "tablebase")
                return ("1/2-1/2", "tablebase")
        if self.resign_cp > 0:
            k = self.resign_moves
            sw, sb = scores[chess.WHITE][-k:], scores[chess.BLACK][-k:]
            if len(sw) == k and len(sb) == k:
                if all(x >= self.resign_cp for x in sw) and all(x <= -self.resign_cp for x in sb):
                    return ("1-0", "adjudication")
                if all(x <= -self.resign_cp for x in sw) and all(x >= self.resign_cp for x in sb):
                    return ("0-1", "adjudication")
        return None


def score_cp(info) -> Optional[int]:
    sc = info.get("score")
    if sc is None:
        return None
    pov = sc.relative
    if pov.is_mate():
        return MATE_CP if pov.mate() > 0 else -MATE_CP
    return pov.score()


async def open_engine(spec: EngineSpec):
    _, eng = await chess.engine.popen_uci(spec.cmd)
    if spec.options:
        await eng.configure(spec.options)
    return eng


async def play_game(engines: dict, names: dict, start: chess.Board, args, adjudicator: Adjudicator) -> dict:
    board = start.copy()
    game_key = object()
    tc = TimeControl.parse(args.tc) if args.tc else None
    clocks = {chess.WHITE: tc.base, chess.BLACK: tc.base} if tc else None
    scores = {chess.WHITE: [], chess.BLACK: []}
    result, termination = "*", "unterminated"
    while True:
        outcome = board.outcome(claim_draw=True)
        if outcome is not None:
            result, termination = outcome.result(), outcome.termination.name.lower()
            break
        if board.ply() - start.ply() >= args.max_plies:
            result, termination = "1/2-1/2", "max plies"
            break
        adj = adjudicator.check(board, scores)
        if adj:
            result, termination = adj
            break

        side = board.turn
        if tc:
            limit = chess.engine.Limit(white_clock=clocks[chess.WHITE], black_clock=clocks[chess.BLACK],
                                       white_inc=tc.inc, black_inc=tc.inc)
        else:
            limit = chess.engine.Limit(nodes=args.nodes or None, depth=args.depth or None,
                                       time=args.movetime or None)
        t0 = time.monotonic()
        try:
            res = await engines[side].play(board, limit, info=chess.engine.INFO_SCORE, game=game_key)
        except (chess.engine.EngineError, chess.engine.EngineTerminatedError, asyncio.TimeoutError) as e:
            result = "0-1" if side == chess.WHITE else "1-0"
            termination = "engine error"
            print(f"  engine error ({names[side]}): {e}", file=sys.stderr)
            break
        used = time.monotonic() - t0
        if tc:
            clocks[side] -= used
            if clocks[side] < 0:
                result = "0-1" if side == chess.WHITE else "1-0"
                termination = "time forfeit"
                break
            clocks[side] += tc.inc
        if res.move is None or res.move not in board.legal_moves:
            result = "0-1" if side == chess.WHITE else "1-0"
            termination = "illegal move"
            break
        cp = score_cp(res.info)
        if cp is not None:
            scores[side].append(cp)
        board.push(res.move)

    game = chess.pgn.Game.from_board(board)
    game.headers["White"] = names[chess.WHITE]
    game.headers["Black"] = names[chess.BLACK]
    game.headers["Result"] = result
    game.headers["Termination"] = termination
    if tc:
        game.headers["TimeControl"] = f"{tc.base:g}+{tc.inc:g}"
    return {"result": result, "termination": termination, "plies": board.ply() - start.ply(),
            "pgn": str(game)}


async def worker(wid: int, jobs: asyncio.Queue, specs: list, openings: list, args, records: list,
                 adjudicator: Adjudicator, pgn_file, progress) -> None:
    engs = {}
    try:
        for spec in specs:
            engs[spec.name] = await open_engine(spec)
        while True:
            try:
                job = jobs.get_nowait()
            except asyncio.QueueEmpty:
                return
            gid, oid, first_is_white, pair = job
            a, b = specs[0], specs[1]
            white, black = (a, b) if first_is_white else (b, a)
            start = opening_board(openings[oid])
            for attempt in range(2):
                try:
                    g = await play_game({chess.WHITE: engs[white.name], chess.BLACK: engs[black.name]},
                                        {chess.WHITE: white.name, chess.BLACK: black.name}, start, args, adjudicator)
                    break
                except chess.engine.EngineTerminatedError:
                    for spec in specs:  # restart crashed engines
                        try:
                            await engs[spec.name].quit()
                        except Exception:
                            pass
                        engs[spec.name] = await open_engine(spec)
            res = g["result"]
            if res == "1/2-1/2":
                sf = 0.5
            elif (res == "1-0") == first_is_white:
                sf = 1.0
            else:
                sf = 0.0
            rec = {"game": gid, "opening": oid, "pair": pair, "first_white": first_is_white,
                   "result": res, "score_first": sf, "termination": g["termination"], "plies": g["plies"]}
            records.append(rec)
            if pgn_file:
                pgn_file.write(g["pgn"] + "\n\n")
                pgn_file.flush()
            progress()
    finally:
        for eng in engs.values():
            try:
                await eng.quit()
            except Exception:
                pass


async def run_match(args) -> dict:
    specs = [parse_engine(e) for e in args.engine]
    if len(specs) != 2:
        raise SystemExit("exactly two --engine specs are required")
    openings = load_openings(args.openings) if args.openings else [("fen", chess.STARTING_FEN)]
    rng = random.Random(args.seed)
    order = list(range(len(openings)))
    rng.shuffle(order)

    jobs: asyncio.Queue = asyncio.Queue()
    if args.mode == "pairs":
        n_pairs = (args.games + 1) // 2
        for p in range(n_pairs):
            oid = order[p % len(order)]
            jobs.put_nowait((2 * p, oid, True, p))
            jobs.put_nowait((2 * p + 1, oid, False, p))
    else:  # defend: the first engine plays a fixed side
        for g in range(args.games):
            oid = order[g % len(order)]
            board = opening_board(openings[oid])
            if args.defender_side == "white":
                first_white = True
            elif args.defender_side == "black":
                first_white = False
            elif args.defender_side == "stm":
                first_white = board.turn == chess.WHITE
            else:  # "not-stm": the side that just moved / is to defend
                first_white = board.turn == chess.BLACK
            jobs.put_nowait((g, oid, first_white, g))

    total = jobs.qsize()
    records: list[dict] = []
    adjudicator = Adjudicator(args.syzygy, args.resign_cp, args.resign_moves)
    pgn_file = open(args.pgn, "w") if args.pgn else None
    started = time.time()
    done = [0]

    def progress():
        done[0] += 1
        if done[0] % args.report_every == 0 or done[0] == total:
            s = summarize(records, specs[0].name, args.mode)
            elapsed = time.time() - started
            print(f"[{done[0]}/{total}] +{s['wins']} ={s['draws']} -{s['losses']} "
                  f"score {100 * s['score']:.1f}% loss {100 * s['loss_rate']:.1f}%  ({elapsed:.0f}s)", flush=True)

    await asyncio.gather(*(worker(i, jobs, specs, openings, args, records, adjudicator, pgn_file, progress)
                           for i in range(args.concurrency)))
    if pgn_file:
        pgn_file.close()
    records.sort(key=lambda r: r["game"])
    summary = summarize(records, specs[0].name, args.mode)
    summary["opponent"] = specs[1].name
    summary["mode"] = args.mode
    summary["tc"] = args.tc
    summary["nodes"] = args.nodes
    summary["openings"] = args.openings
    summary["seed"] = args.seed
    summary["engines"] = [dataclasses.asdict(s) for s in specs]
    summary["duration_s"] = round(time.time() - started, 1)
    if args.json:
        os.makedirs(os.path.dirname(os.path.abspath(args.json)), exist_ok=True)
        with open(args.json, "w") as f:
            json.dump({"summary": summary, "games": records}, f, indent=1)
    print_summary(summary, specs[1].name)
    return summary


# --------------------------------------------------------------------------
# Paired comparison of two runs (same openings and seed)
# --------------------------------------------------------------------------
def compare(paths: list[str]) -> None:
    runs = [json.load(open(p)) for p in paths]
    a, b = runs
    by_key = lambda run: {(g["opening"], g["first_white"], g["game"]): g["score_first"] for g in run["games"]}
    ga, gb = by_key(a), by_key(b)
    keys = sorted(set(ga) & set(gb))
    if not keys:
        raise SystemExit("runs share no games (different openings/seeds?)")
    diffs_loss = [(ga[k] == 0) - (gb[k] == 0) for k in keys]
    diffs_score = [ga[k] - gb[k] for k in keys]
    n = len(keys)

    def mean_ci(xs):
        m = sum(xs) / len(xs)
        var = sum((x - m) ** 2 for x in xs) / max(1, len(xs) - 1)
        se = math.sqrt(var / len(xs))
        return m, (m - 1.96 * se, m + 1.96 * se)

    ml, cil = mean_ci(diffs_loss)
    ms, cis = mean_ci(diffs_score)
    sa, sb = a["summary"], b["summary"]
    print(f"A = {paths[0]} ({sa['engine']}), B = {paths[1]} ({sb['engine']}), {n} paired games")
    print(f"  loss rate   A {100 * sa['loss_rate']:.1f}%  B {100 * sb['loss_rate']:.1f}%  "
          f"A-B {100 * ml:+.1f} pp [{100 * cil[0]:+.1f}, {100 * cil[1]:+.1f}]")
    print(f"  survival    A {100 * sa['survival_rate']:.1f}%  B {100 * sb['survival_rate']:.1f}%")
    print(f"  score       A {100 * sa['score']:.1f}%  B {100 * sb['score']:.1f}%  "
          f"A-B {100 * ms:+.1f} pp [{100 * cis[0]:+.1f}, {100 * cis[1]:+.1f}]")


def main() -> None:
    if len(sys.argv) > 1 and sys.argv[1] == "compare":
        compare(sys.argv[2:4])
        return
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engine", action="append", required=True,
                    help="name=N,cmd=PATH[,option.X=V...] (give exactly two; the first is the tested engine)")
    ap.add_argument("--openings", help="EPD or PGN file of start positions (default: start position)")
    ap.add_argument("--games", type=int, default=100)
    ap.add_argument("--mode", choices=["pairs", "defend"], default="pairs")
    ap.add_argument("--defender-side", choices=["white", "black", "stm", "not-stm"], default="not-stm")
    ap.add_argument("--tc", help="time control base+inc in seconds, e.g. 10+0.1")
    ap.add_argument("--nodes", type=int, default=0, help="fixed nodes per move (instead of --tc)")
    ap.add_argument("--depth", type=int, default=0, help="fixed depth per move")
    ap.add_argument("--movetime", type=float, default=0, help="fixed seconds per move")
    ap.add_argument("--concurrency", type=int, default=max(1, (os.cpu_count() or 2) - 0))
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--max-plies", type=int, default=500)
    ap.add_argument("--syzygy", default=None, help="directory with Syzygy tables for adjudication")
    ap.add_argument("--resign-cp", type=int, default=1500, help="0 disables resign adjudication")
    ap.add_argument("--resign-moves", type=int, default=6)
    ap.add_argument("--pgn")
    ap.add_argument("--json")
    ap.add_argument("--report-every", type=int, default=20)
    args = ap.parse_args()
    if not (args.tc or args.nodes or args.depth or args.movetime):
        args.tc = "10+0.1"
    asyncio.run(run_match(args))


if __name__ == "__main__":
    main()
