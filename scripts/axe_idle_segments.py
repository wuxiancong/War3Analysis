#!/usr/bin/env python3
"""Detect Axe jungle idle segments before 10:00 from Opgh CSV v2 recordings.

Idle = displacement < 50 over a window lasting >= 3s, AND no visible neutral
within 650 of the hero (not fighting). Default clock window: [0, 600).

Usage:
  python axe_idle_segments.py [csv ...]
  python axe_idle_segments.py --dir C:/War3Run/War3Launcher/records/jungle/Opgh --from 20261205-083517
"""
from __future__ import annotations

import argparse
import csv
import math
import os
import re
import sys
from collections import Counter, defaultdict
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable


MOVE_THRESH = 50.0
NEAR_CREEP = 650.0
MIN_IDLE_SEC = 3.0
CLOCK_LIMIT = 600.0  # before 10:00


@dataclass
class Trace:
    t: float
    clock: float
    x: float
    y: float
    life: float
    mana: float
    level: int
    gold: int
    neutrals: str
    ai: str
    near_creeps: int = 0


@dataclass
class Event:
    t: float
    clock: float
    tag: str
    detail: str


@dataclass
class IdleSeg:
    file: str
    t0: float
    t1: float
    clock0: float
    clock1: float
    x: float
    y: float
    life: float
    level: int
    gold: float
    ai: str
    near_at_start: int
    cause: str = "unknown"
    before_evt: str = ""
    after_evt: str = ""
    camps_hint: str = ""


def parse_clock_str(c: float) -> str:
    m = int(c) // 60
    s = int(c) % 60
    return f"{m}:{s:02d}"


def count_near_creeps(neutrals: str, x: float, y: float, rad: float = NEAR_CREEP) -> int:
    if not neutrals:
        return 0
    n = 0
    for it in neutrals.split(";"):
        if not it.strip():
            continue
        p = it.split(":")
        if len(p) < 6:
            continue
        try:
            hp = float(p[2])
            ux, uy = float(p[4]), float(p[5])
        except ValueError:
            continue
        if hp > 0 and math.hypot(ux - x, uy - y) < rad:
            n += 1
    return n


def parse_ai_field(ai: str) -> dict:
    out = {}
    for part in (ai or "").split(":"):
        m = re.match(r"([a-zA-Z]+)(-?\d+(?:\.\d+)?)", part)
        if m:
            out[m.group(1)] = m.group(2)
    return out


def load_csv(path: Path) -> tuple[list[Trace], list[Event], float]:
    traces: list[Trace] = []
    events: list[Event] = []
    end_clock = -1.0
    with path.open(encoding="utf-8", errors="ignore", newline="") as f:
        for row in csv.reader(f):
            if not row:
                continue
            kind = row[0]
            try:
                if kind == "trace" and len(row) >= 10:
                    clock = float(row[2])
                    x, y = float(row[3]), float(row[4])
                    life = float(row[5])
                    mana = float(row[6]) if row[6] else 0.0
                    level = int(float(row[7]))
                    gold = int(float(row[8]))
                    neut = row[9] if len(row) > 9 else ""
                    ai = row[10] if len(row) > 10 else ""
                    tr = Trace(
                        t=float(row[1]),
                        clock=clock,
                        x=x,
                        y=y,
                        life=life,
                        mana=mana,
                        level=level,
                        gold=gold,
                        neutrals=neut,
                        ai=ai,
                        near_creeps=count_near_creeps(neut, x, y),
                    )
                    traces.append(tr)
                    end_clock = max(end_clock, clock)
                elif kind == "event" and len(row) >= 5:
                    events.append(
                        Event(
                            t=float(row[1]),
                            clock=float(row[2]),
                            tag=row[3],
                            detail=row[4] if len(row) > 4 else ",".join(row[4:]),
                        )
                    )
                    end_clock = max(end_clock, float(row[2]))
            except (ValueError, IndexError):
                continue
    return traces, events, end_clock


def nearest_events(events: list[Event], clock: float, before: bool, limit: int = 3) -> list[Event]:
    if before:
        cands = [e for e in events if e.clock <= clock + 0.05]
        cands = cands[-limit:]
    else:
        cands = [e for e in events if e.clock >= clock - 0.05][:limit]
    return cands


def classify_seg(seg: IdleSeg, events: list[Event], traces: list[Trace]) -> str:
    """Heuristic cause label from surrounding events + aiState + position."""
    win = [e for e in events if seg.clock0 - 8.0 <= e.clock <= seg.clock1 + 8.0]
    texts = " | ".join(e.detail for e in win)
    ai = parse_ai_field(seg.ai)
    area = ai.get("a", "?")
    rest = ai.get("rest", "0")
    pull = ai.get("pull", "0")
    tGnd = ai.get("tGnd", "0")
    dur = seg.t1 - seg.t0
    sec_in_min = seg.clock0 - 60.0 * math.floor(seg.clock0 / 60.0)

    # Event-driven
    if "血线：" in texts or "不进" in texts and "血" in texts:
        return "hpfloor_rest"
    if "回血：血" in texts or "[暂停打野] rest" in texts or "去回血" in texts:
        return "rest_heal"
    if rest == "1" and seg.life < 0.85:
        return "rest_heal"
    if "没有野怪，在站位" in texts or "等 :00 刷新" in texts or "等刷新" in texts:
        return "wait_respawn"
    if "区空不发呆" in texts:
        # idle that ends with area switch — still count as wait/switch lag
        if dur >= 5:
            return "area_switch_lag"
    if "换区：" in texts and dur >= 4:
        # standing before/during delayed area switch
        if "→ P25" in texts or "→ 近卫三角" in texts or "P25" in texts:
            return "delayed_switch_p25"
        return "area_switch_lag"
    if tGnd == "1" or "静谧" in texts or "Tranq" in texts or "捡鞋" in texts or "绿鞋" in texts and "地上" in texts:
        return "tranq_pickup"
    if "拉野" in texts or pull not in ("0", "?", ""):
        if pull not in ("0", "?", "") and pull != "0":
            return "pull_hold"
    if "封野" in texts or "出盒" in texts:
        return "block_box_exit"
    if "野点" in texts and "看不见" in texts:
        return "walk_to_unseen_camp"
    if "走过去" in texts and "野点" in texts:
        return "walk_to_unseen_camp"
    if "salve" in texts.lower() or "治疗药膏" in texts or "等药" in texts:
        return "wait_salve"

    # Position / minute-phase heuristics (E5+B5 stand ~2993,-4835 / 2950,-4864)
    d_e5b5 = math.hypot(seg.x - 2993.0, seg.y - (-4835.0))
    d_e5 = math.hypot(seg.x - 3072.0, seg.y - (-3712.0))
    d_b5 = math.hypot(seg.x - 2960.0, seg.y - (-5008.0))
    d_i5 = math.hypot(seg.x - 1584.0, seg.y - (-3984.0))
    d_f5 = math.hypot(seg.x - (-507.0), seg.y - (-3925.0))

    if area == "0" and (d_e5b5 < 400 or d_b5 < 350) and sec_in_min >= 40.0:
        return "wait_respawn"
    if area == "0" and d_e5b5 < 500 and seg.near_at_start == 0 and dur >= 5:
        # cleared triangle, standing
        if seg.life >= 0.55 and seg.level >= 5:
            return "delayed_switch_p25"
        return "wait_respawn"
    if area == "1" and d_f5 < 600 and seg.near_at_start == 0:
        return "p25_empty_stand"
    if area == "2" and d_i5 < 500 and seg.near_at_start == 0:
        return "i5_empty_or_gated"

    if sec_in_min >= 44.0 and seg.near_at_start == 0:
        return "wait_respawn"

    if seg.life < 0.45 and dur >= 4:
        return "rest_heal"

    return "unknown_stand"


def detect_idle(traces: list[Trace], events: list[Event], file: str) -> list[IdleSeg]:
    """Sliding: accumulate while displacement from segment start < MOVE_THRESH and near==0."""
    segs: list[IdleSeg] = []
    i = 0
    n = len(traces)
    while i < n:
        tr = traces[i]
        if tr.clock >= CLOCK_LIMIT or tr.clock < 0:
            i += 1
            continue
        if tr.near_creeps > 0:
            i += 1
            continue
        # start candidate
        j = i
        x0, y0 = tr.x, tr.y
        while j + 1 < n:
            nxt = traces[j + 1]
            if nxt.clock >= CLOCK_LIMIT:
                break
            if nxt.near_creeps > 0:
                break
            if math.hypot(nxt.x - x0, nxt.y - y0) >= MOVE_THRESH:
                break
            j += 1
        t0, t1 = traces[i].t, traces[j].t
        c0, c1 = traces[i].clock, traces[j].clock
        dur = c1 - c0
        if dur >= MIN_IDLE_SEC:
            mid = traces[(i + j) // 2]
            before = nearest_events(events, c0, True, 2)
            after = nearest_events(events, c1, False, 2)
            # camp alive hint from neutrals field emptiness + ai area
            camp_bits = []
            for t in traces[i : j + 1 : max(1, (j - i) // 3 or 1)]:
                camp_bits.append(f"near{t.near_creeps}")
            seg = IdleSeg(
                file=file,
                t0=t0,
                t1=t1,
                clock0=c0,
                clock1=c1,
                x=mid.x,
                y=mid.y,
                life=mid.life,
                level=mid.level,
                gold=float(mid.gold),
                ai=mid.ai,
                near_at_start=traces[i].near_creeps,
                before_evt=" || ".join(f"[{e.tag}]{e.detail[:80]}" for e in before),
                after_evt=" || ".join(f"[{e.tag}]{e.detail[:80]}" for e in after),
                camps_hint=",".join(camp_bits[:4]),
            )
            seg.cause = classify_seg(seg, events, traces)
            segs.append(seg)
            i = j + 1
        else:
            i += 1
    return segs


def gold_at(traces: list[Trace], clock: float) -> int | None:
    g = None
    for tr in traces:
        if tr.clock <= clock:
            g = tr.gold
        else:
            break
    return g


def select_files(dir_path: Path, from_name: str | None, exclude: set[str], min_end: float) -> list[Path]:
    files = sorted(dir_path.glob("20261205-*.csv"))
    out = []
    for p in files:
        if from_name and p.stem < from_name:
            continue
        if any(ex in p.stem for ex in exclude):
            continue
        out.append(p)
    return out


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("csvs", nargs="*", help="CSV paths")
    ap.add_argument("--dir", default=r"C:\War3Run\War3Launcher\records\jungle\Opgh")
    ap.add_argument("--from", dest="from_name", default="20261205-083517")
    ap.add_argument("--exclude", default="121424,122111")
    ap.add_argument("--min-end", type=float, default=400.0)
    ap.add_argument("--out-table", default="")
    args = ap.parse_args(argv)

    exclude = {x.strip() for x in args.exclude.split(",") if x.strip()}
    if args.csvs:
        paths = [Path(p) for p in args.csvs]
    else:
        paths = select_files(Path(args.dir), args.from_name, exclude, args.min_end)

    all_segs: list[IdleSeg] = []
    per_game: dict[str, dict] = {}
    cause_game_secs: dict[str, list[float]] = defaultdict(list)

    print(f"scanning {len(paths)} files (from={args.from_name}, min_end={args.min_end})")
    for path in paths:
        traces, events, end_clock = load_csv(path)
        if end_clock < args.min_end:
            print(f"  skip {path.name}: end={end_clock:.0f}s")
            continue
        segs = detect_idle(traces, events, path.stem)
        all_segs.extend(segs)
        by_cause = Counter()
        secs_by = defaultdict(float)
        for s in segs:
            d = s.clock1 - s.clock0
            by_cause[s.cause] += 1
            secs_by[s.cause] += d
        total_idle = sum(secs_by.values())
        g6 = gold_at(traces, 360)
        g8 = gold_at(traces, 480)
        g10 = gold_at(traces, 600)
        # gold/sec approx from 3:00~10:00 if possible
        g3 = gold_at(traces, 180) or 0
        gps = ((g10 or 0) - g3) / 420.0 if g10 is not None else 0.0
        per_game[path.stem] = {
            "end": end_clock,
            "idle_total": total_idle,
            "n_segs": len(segs),
            "g6": g6,
            "g8": g8,
            "g10": g10,
            "gps": gps,
            "secs_by": dict(secs_by),
        }
        for c, sec in secs_by.items():
            cause_game_secs[c].append(sec)
        # fill zero causes for averaging later
        print(
            f"  {path.stem}: end={end_clock:.0f} idle={total_idle:.1f}s segs={len(segs)} "
            f"g6={g6} g8={g8} g10={g10} top={by_cause.most_common(3)}"
        )

    n_games = len(per_game) or 1
    print("\n=== cause avg seconds / game (sorted) ===")
    rows = []
    for cause, lst in cause_game_secs.items():
        # average over all games (missing = 0)
        total = sum(lst)
        # pad: games without this cause
        avg = total / n_games
        rows.append((avg, total, cause, len(lst)))
    rows.sort(reverse=True)
    for avg, total, cause, hit in rows:
        print(f"  {avg:6.1f}s/game  total={total:7.1f}s  hit_games={hit}/{n_games}  {cause}")

    # best/worst by g10
    ranked = sorted(
        ((k, v) for k, v in per_game.items() if v.get("g10") is not None),
        key=lambda kv: kv[1]["g10"],
        reverse=True,
    )
    if ranked:
        print("\n=== gold@10:00 best5 / worst5 ===")
        for label, chunk in (("BEST", ranked[:5]), ("WORST", ranked[-5:])):
            print(label)
            for k, v in chunk:
                print(
                    f"  {k}: g6={v['g6']} g8={v['g8']} g10={v['g10']} idle={v['idle_total']:.1f}s gps~{v['gps']:.2f}"
                )

    # emit per-segment table
    out_path = Path(args.out_table) if args.out_table else Path(__file__).resolve().parent.parent / "artifacts" / "axe_idle_segments_table.csv"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(
            [
                "file",
                "clock0",
                "clock1",
                "dur",
                "clock0_str",
                "clock1_str",
                "x",
                "y",
                "life",
                "level",
                "gold",
                "aiState",
                "cause",
                "before",
                "after",
            ]
        )
        for s in all_segs:
            w.writerow(
                [
                    s.file,
                    f"{s.clock0:.2f}",
                    f"{s.clock1:.2f}",
                    f"{s.clock1 - s.clock0:.2f}",
                    parse_clock_str(s.clock0),
                    parse_clock_str(s.clock1),
                    f"{s.x:.0f}",
                    f"{s.y:.0f}",
                    f"{s.life:.3f}",
                    s.level,
                    int(s.gold),
                    s.ai,
                    s.cause,
                    s.before_evt.replace("\n", " "),
                    s.after_evt.replace("\n", " "),
                ]
            )
    print(f"\nwrote {out_path} ({len(all_segs)} segments)")

    # also dump summary json-ish for the report
    summary_path = out_path.with_name("axe_idle_segments_summary.txt")
    with summary_path.open("w", encoding="utf-8") as f:
        f.write(f"games={n_games}\n")
        for avg, total, cause, hit in rows:
            f.write(f"{cause}\tavg={avg:.2f}\ttotal={total:.2f}\thit={hit}/{n_games}\n")
        f.write("---per_game---\n")
        for k, v in sorted(per_game.items()):
            f.write(f"{k}\tend={v['end']:.0f}\tidle={v['idle_total']:.1f}\tg10={v['g10']}\t{v['secs_by']}\n")
    print(f"wrote {summary_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
