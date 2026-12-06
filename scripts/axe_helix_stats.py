#!/usr/bin/env python3
"""Estimate Counter Helix proc frequency from jungle CSV traces.

Heuristic: when 2+ visible neutrals within R of Axe each lose HP in the same
trace step (≈0.3s), count as one AOE multi-hit candidate (likely Helix).

Also report theoretical rates from 6.83d JASS (PRD 20%, ICD by level).

Usage:
  python axe_helix_stats.py [--dir DIR] [--from STEM] [--radius 300]
"""
from __future__ import annotations

import argparse
import csv
import math
import statistics
from collections import defaultdict
from pathlib import Path


def parse_neutrals(s: str):
    out = []
    if not s:
        return out
    for it in s.split(";"):
        p = it.split(":")
        if len(p) < 6:
            continue
        try:
            out.append(
                {
                    "camp": p[0],
                    "typ": p[1],
                    "life": float(p[2]),
                    "max": float(p[3]),
                    "x": float(p[4]),
                    "y": float(p[5]),
                }
            )
        except ValueError:
            continue
    return out


def helix_level(hero_level: int) -> int:
    # main skill 3: levels 1,1,2,2,3,3,4,4 for hero 1..8
    return min(4, (hero_level + 1) // 2) if hero_level >= 1 else 1


def theoretical_icd(hlv: int) -> float:
    return 0.5 - 0.05 * hlv


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", default=r"C:\War3Run\War3Launcher\records\jungle\Opgh")
    ap.add_argument("--from", dest="from_name", default="20261205-083517")
    ap.add_argument("--exclude", default="121424,122111")
    ap.add_argument("--radius", type=float, default=300.0)
    ap.add_argument("--min-end", type=float, default=400.0)
    args = ap.parse_args()
    exclude = {x.strip() for x in args.exclude.split(",") if x.strip()}

    files = sorted(Path(args.dir).glob("20261205-*.csv"))
    by_n = defaultdict(list)  # n_near -> list of proc_hz samples per fight window
    print("file            multiAOE  fight_s  nearAvg  est_Hz")
    for path in files:
        if args.from_name and path.stem < args.from_name:
            continue
        if any(ex in path.stem for ex in exclude):
            continue
        traces = []
        end = -1.0
        with path.open(encoding="utf-8", errors="ignore", newline="") as f:
            for row in csv.reader(f):
                if not row or row[0] != "trace" or len(row) < 10:
                    continue
                try:
                    clock = float(row[2])
                    x, y = float(row[3]), float(row[4])
                    lv = int(float(row[7]))
                except ValueError:
                    continue
                end = max(end, clock)
                if clock > 600:
                    continue
                neus = parse_neutrals(row[9])
                near = [u for u in neus if u["life"] > 0 and math.hypot(u["x"] - x, u["y"] - y) <= args.radius]
                traces.append((clock, x, y, lv, near))
        if end < args.min_end or len(traces) < 10:
            continue

        multi = 0
        fight_time = 0.0
        near_acc = 0.0
        near_n = 0
        for i in range(1, len(traces)):
            c0, _, _, _, n0 = traces[i - 1]
            c1, _, _, lv, n1 = traces[i]
            dt = c1 - c0
            if dt <= 0 or dt > 1.5:
                continue
            # map units by (camp,typ,approx pos)
            prev = {(u["camp"], u["typ"], round(u["x"] / 32), round(u["y"] / 32)): u["life"] for u in n0}
            dropped = 0
            for u in n1:
                key = (u["camp"], u["typ"], round(u["x"] / 32), round(u["y"] / 32))
                if key in prev and u["life"] < prev[key] - 8.0:  # meaningfully damaged
                    dropped += 1
            n_near = len(n1)
            if n_near >= 1:
                fight_time += dt
                near_acc += n_near
                near_n += 1
            if dropped >= 2 and n_near >= 2:
                multi += 1
                by_n[min(n_near, 6)].append(1.0 / dt if dt > 0 else 0.0)

        hz = multi / fight_time if fight_time > 1 else 0.0
        avg_near = near_acc / near_n if near_n else 0.0
        print(f"{path.stem:15} {multi:7d} {fight_time:7.1f} {avg_near:7.2f} {hz:6.3f}")

    print("\n=== theoretical (PRD 20%, independent attacks, ICD cap) ===")
    print("atk_rate≈0.65/s per creep (jungle melee rough)")
    for n in range(1, 7):
        raw = n * 0.65 * 0.20  # expected before ICD
        for hlv in (1, 2, 3, 4):
            cap = 1.0 / theoretical_icd(hlv)
            print(f"  n={n} helixLv{hlv}: raw={raw:.2f}/s  ICD_cap={cap:.2f}/s  → eff≈{min(raw, cap):.2f}/s")

    print("\nNote: CSV multi-hit heuristic undercounts (missed ticks / overkill) and")
    print("overcounts (Axe own attack + DoT). Use as relative 1 vs N creep trend only.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
