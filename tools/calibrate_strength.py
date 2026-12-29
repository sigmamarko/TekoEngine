#!/usr/bin/env python3
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measures the playing strength of TekoEngine's Skill settings (strength limit).

Each Skill value, strongest first, plays two matches from balanced openings
with both colours:
  1. a short pilot against an opponent near its expected strength;
  2. the main match against the opponent nearest the pilot's estimate.
The opponent is Stockfish limited to a UCI_Elo (1320-3190). A setting weaker
than Stockfish's lowest level plays the closest stronger Skill value that has
already been measured instead, and inherits that measurement's scale.

The result is the table of src/search.cpp (SkillElo), on Stockfish's
limited-strength scale. Writes <out>/summary.json.

  tools/calibrate_strength.py --skills 90 80 60 --games 80 --out runs/calib
  tools/calibrate_strength.py --known runs/calib/summary.json --skills 70 50 45 40 35 30 25 20 10 0 \
      --games 80 --out runs/calib2
"""
import argparse
import json
import math
import os
import subprocess
import sys

SF_MIN, SF_MAX = 1320, 3190


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engine", default="build/teko")
    ap.add_argument("--stockfish", default="/usr/games/stockfish")
    ap.add_argument("--skills", type=int, nargs="+", required=True)
    ap.add_argument("--full-elo", type=int, default=3100,
                    help="strength of Skill 100 (full strength), measured before (docs/RESULTS.md)")
    ap.add_argument("--pilot", type=int, default=16, help="games of the pilot match")
    ap.add_argument("--games", type=int, default=80, help="games of the main match")
    ap.add_argument("--tc", default="10+0.1")
    ap.add_argument("--openings", default="assets/books/8moves_v3.pgn")
    ap.add_argument("--concurrency", type=int, default=4)
    ap.add_argument("--known", help="summary.json of an earlier run whose measurements to keep and build on")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)

    def teko(skill: int) -> str:
        return f"name=teko-skill{skill},cmd={args.engine},option.Hash=16,option.OwnBook=false,option.Skill={skill}"

    def stockfish(elo: int) -> str:
        return (f"name=sf{elo},cmd={args.stockfish},option.Hash=16,"
                f"option.UCI_LimitStrength=true,option.UCI_Elo={elo}")

    known = {100: {"elo": float(args.full_elo), "lo": float(args.full_elo), "hi": float(args.full_elo),
                   "opponent": "measured before"}}
    if args.known:
        with open(args.known) as f:
            known.update({int(k): v for k, v in json.load(f).items() if int(k) not in args.skills})

    def opponent(guess: float, skill: int):
        if guess >= SF_MIN + 50:
            elo = int(round(min(max(guess, SF_MIN), SF_MAX) / 10) * 10)
            return stockfish(elo), f"sf{elo}", float(elo)
        # Below Stockfish's range: the weakest measured Skill that is still stronger
        stronger = [s for s in known if s > skill]
        ref = min(stronger, key=lambda s: known[s]["elo"] if known[s]["elo"] >= guess else 1e9)
        return teko(ref), f"teko-skill{ref}", known[ref]["elo"]

    def match(first: str, second: str, games: int, seed: int, path: str) -> dict:
        cmd = [sys.executable, "tools/match.py", "--engine", first, "--engine", second,
               "--openings", args.openings, "--games", str(games), "--tc", args.tc,
               "--concurrency", str(args.concurrency), "--seed", str(seed), "--json", path,
               "--report-every", str(games)]
        subprocess.run(cmd, check=True)
        with open(path) as f:
            return json.load(f)["summary"]

    for i, skill in enumerate(sorted(args.skills, reverse=True)):
        previous = min(s for s in known if s > skill)  # the closest stronger setting measured
        # Expected strength: about 23 Elo per Skill point below the last measured one
        guess = known[previous]["elo"] - 23.0 * (previous - skill)
        spec, name, opp_elo = opponent(guess, skill)
        print(f"=== Skill {skill}: pilot against {name} (guess {guess:.0f})", flush=True)
        s = match(teko(skill), spec, args.pilot, 100 + i, os.path.join(args.out, f"pilot_{skill}.json"))
        estimate = opp_elo + max(-400.0, min(400.0, s["elo"]))

        spec, name, opp_elo = opponent(estimate, skill)
        print(f"=== Skill {skill}: main match against {name} (pilot estimate {estimate:.0f})", flush=True)
        s = match(teko(skill), spec, args.games, 200 + i, os.path.join(args.out, f"main_{skill}.json"))
        lo, hi = s["elo_ci95"]
        known[skill] = {"elo": opp_elo + s["elo"], "lo": opp_elo + lo, "hi": opp_elo + hi, "opponent": name,
                        "result": f"+{s['wins']} ={s['draws']} -{s['losses']}", "score": s["score"]}
        print(f"=== Skill {skill}: {known[skill]['elo']:.0f} [{known[skill]['lo']:.0f}, {known[skill]['hi']:.0f}] "
              f"from {known[skill]['result']} against {name}", flush=True)
        with open(os.path.join(args.out, "summary.json"), "w") as f:
            json.dump(known, f, indent=1)

    print("\nSkill  Elo   95% CI        opponent      result")
    for skill in sorted(known):
        k = known[skill]
        print(f"{skill:5d}  {k['elo']:4.0f}  [{k['lo']:4.0f}, {k['hi']:4.0f}]  {k['opponent']:12s}  {k.get('result', '')}")
    table = ", ".join(f"{{{skill}, {int(round(known[skill]['elo']))}}}" for skill in sorted(known))
    print("\nSkillElo = {" + table + "}")


if __name__ == "__main__":
    main()
