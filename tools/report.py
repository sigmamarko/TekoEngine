#!/usr/bin/env python3
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Summarises the JSON results of tools/run_battery.sh as Markdown tables.

  tools/report.py runs/final > runs/final/summary.md
"""
import glob
import json
import math
import os
import sys


def load(path):
    with open(path) as f:
        return json.load(f)


def pct(x):
    return f"{100 * x:.1f}%"


def ci(pair):
    return f"[{100 * pair[0]:.1f}, {100 * pair[1]:.1f}]"


def elo(s):
    lo, hi = s["elo_ci95"]
    return f"{s['elo']:+.0f} [{lo:+.0f}, {hi:+.0f}]"


def paired(a, b, key):
    """Mean paired difference A-B of a per-game quantity with a 95% CI."""
    ga = {(g["opening"], g["first_white"], g["game"]): g for g in a["games"]}
    gb = {(g["opening"], g["first_white"], g["game"]): g for g in b["games"]}
    keys = sorted(set(ga) & set(gb))
    d = [key(ga[k]) - key(gb[k]) for k in keys]
    if len(d) < 2:
        return None
    m = sum(d) / len(d)
    sd = math.sqrt(sum((x - m) ** 2 for x in d) / (len(d) - 1))
    se = sd / math.sqrt(len(d))
    return m, m - 1.96 * se, m + 1.96 * se, len(d)


def row(name, s, games=None):
    # Errors of the tested engine are recomputed from the games: older runs
    # counted the opponent's time forfeits too.
    errs = s["errors"]
    if games is not None:
        bad = ("time forfeit", "illegal move", "engine error")
        errs = sum(1 for g in games if g["termination"] in bad and g["score_first"] == 0)
    return (f"| {name} | {s['games']} | +{s['wins']} ={s['draws']} -{s['losses']} | {pct(s['score'])} | "
            f"{pct(s['loss_rate'])} {ci(s['loss_rate_ci95'])} | {pct(s['survival_rate'])} | {elo(s)} | {errs} |")


HEADER = ("| Run | Games | W/D/L | Score | Loss rate [95% CI] | Survival | Elo diff [95% CI] | Teko errors |\n"
          "|---|---|---|---|---|---|---|---|")


def main(d):
    out = []
    ladders = sorted(glob.glob(os.path.join(d, "ladder_sf*.json")), key=lambda p: int(p.split("sf")[-1][:-5]))
    if ladders:
        out += ["### Strength against Stockfish 16 (limited strength)", "", HEADER]
        for p in ladders:
            r = load(p)
            s = r["summary"]
            out.append(row(f"vs {s['opponent']}", s, r["games"]))
        out.append("")
    for stage, title in [("h2h", "Defensive vs neutral twin, head to head (balanced openings)")]:
        p = os.path.join(d, f"{stage}.json")
        if os.path.exists(p):
            r = load(p)
            s = r["summary"]
            out += [f"### {title}", "", HEADER, row(f"{s['engine']} vs {s['opponent']}", s, r["games"]), ""]
    for stage, title in [("balanced", "Balanced openings against a stronger opponent"),
                         ("uho", "Survival from the worse side of UHO openings"),
                         ("endgame", "Survival in worse endgames"),
                         ("ablation", "Ablations (UHO survival, one feature off at a time)")]:
        files = sorted(glob.glob(os.path.join(d, f"{stage}_*.json")))
        if not files:
            continue
        out += [f"### {title}", "", HEADER]
        runs = {}
        for p in files:
            r = load(p)
            runs[os.path.basename(p)[len(stage) + 1:-5]] = r
            s = r["summary"]
            out.append(row(f"{s['engine']} vs {s['opponent']}", s, r["games"]))
        out.append("")
        base = runs.get("DEF") or runs.get("full")
        for name, r in runs.items():
            if r is base or base is None:
                continue
            dl = paired(base, r, lambda g: g["score_first"] == 0)
            ds = paired(base, r, lambda g: g["score_first"])
            if dl:
                out.append(f"* defensive minus {name}: loss rate {100 * dl[0]:+.1f} pp "
                           f"[{100 * dl[1]:+.1f}, {100 * dl[2]:+.1f}], score {100 * ds[0]:+.1f} pp "
                           f"[{100 * ds[1]:+.1f}, {100 * ds[2]:+.1f}] over {dl[3]} paired games")
        out.append("")
    suites = sorted(glob.glob(os.path.join(d, "suite_*.txt")))
    if suites:
        out += ["### Only-move defence suite", ""]
        for p in suites:
            out.append("* " + open(p).read().strip().splitlines()[-1])
        out.append("")
    print("\n".join(out))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "runs/final")
