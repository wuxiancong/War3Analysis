r"""全量 CSV 小鸡拉野数据集（Opgh 斧王打野录像）。

任务：tasks/grok-axe-courier-w5-death-routes.md
红线：只读 records/jungle/Opgh/*.csv，写出 War3Analysis 产物。

每行一次拉野：
  文件, 分钟, 野点, 鞋档位, 野怪类型组合, 掉头时距出生点, 最近贴近距离,
  掉头后静止时长(s), 是否拉到仇恨, 结果(成功/死亡/空拉)

    python -I axe_courier_pull_dataset.py
"""
from __future__ import annotations

import csv
import math
import re
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
RECORDS = Path(r"C:\War3Run\War3Launcher\records\jungle\Opgh")
OUT_CSV = HERE / "axe_courier_pull_dataset.csv"
OUT_SUMMARY = HERE / "axe_courier_pull_dataset_summary.json"

CAMP_SPAWN = {
    0: ("F5", (-416.0, -3584.0)),
    1: ("I5", (1584.0, -3984.0)),
    2: ("W5", (-1056.0, -4592.0)),
}
NAME_TO_IDX = {"F5": 0, "I5": 1, "W5": 2}

# 常见野怪四字码 → 中文族名（用于汇总死亡率）
CREEP_FAMILY = {
    "nowe": "枭兽", "nowb": "枭兽", "nown": "枭兽",
    "ndtr": "巨魔", "ndtw": "巨魔", "ndtt": "巨魔",
    "nsth": "萨特", "nstl": "萨特", "nsat": "萨特", "nsty": "萨特",
    "nfpc": "熊怪", "nfpu": "熊怪", "nfpk": "熊怪",
    "nwlg": "狼", "n00S": "狼", "nwlw": "狼",
    "ncen": "半人马", "ncnk": "半人马",
    "nogm": "食人魔", "nomg": "食人魔", "nogn": "食人魔",
    "n0HW": "鹰身", "n0HX": "鹰身",
    "ngns": "豺狼", "ngna": "豺狼", "ngno": "豺狼", "ngnb": "豺狼",
    "nftb": "树人", "nfsh": "树人", "nfsp": "树人", "nftr": "树人",
    "nfor": "石头人", "nfra": "石头人", "nfrl": "石头人",
    "ngh1": "幽灵", "nits": "巨魔", "nitt": "巨魔",
}

RANGED = {
    "n0HW", "n0HX", "ndtr", "ndtw", "ngns", "nftb", "nfsh", "nfsp", "nftr",
    "nsth", "nstl", "nomg", "ncen",
}

CSTATE_RE = re.compile(
    r"stg(?P<stg>\d+):stk(?P<stk>\d+):camp(?P<camp>\d+):boots(?P<boots>\d+):carry(?P<carry>\d+)"
)


def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def parse_neutrals(s: str):
    """type:life:x:y;... → list of dicts"""
    out = []
    if not s:
        return out
    for part in s.split(";"):
        part = part.strip()
        if not part:
            continue
        bits = part.split(":")
        if len(bits) < 4:
            continue
        tid, life, x, y = bits[0], bits[1], bits[2], bits[3]
        try:
            out.append({"type": tid, "life": float(life), "x": float(x), "y": float(y)})
        except ValueError:
            continue
    return out


def creep_combo(neuts):
    cnt = Counter(n["type"] for n in neuts)
    if not cnt:
        return "-"
    return "+".join(f"{t}×{c}" for t, c in sorted(cnt.items()))


def families(neuts):
    return sorted({CREEP_FAMILY.get(n["type"], n["type"]) for n in neuts})


def has_ranged(neuts):
    return any(n["type"] in RANGED for n in neuts)


def parse_cstate(s: str):
    m = CSTATE_RE.search(s or "")
    if not m:
        return None
    return {k: int(v) for k, v in m.groupdict().items()}


def load_csv(path: Path):
    """Yield typed rows from a jungle CSV."""
    text = path.read_text(encoding="utf-8", errors="replace").splitlines()
    for line in text:
        if not line or line.startswith("#"):
            continue
        parts = line.split(",", 7)
        kind = parts[0]
        if kind == "courier" and len(parts) >= 8:
            # courier,t,clock,cx,cy,chp,items,neutrals,cState
            # neutrals may contain commas? format says type:life:x:y; — no commas
            # but split by 7 keeps neutrals+cState in last field if items has no comma
            rest = line.split(",", 5)  # courier,t,clock,cx,cy,chp, REST
            if len(rest) < 6:
                continue
            try:
                t = float(rest[1])
                clock = float(rest[2])
                cx = float(rest[3])
                cy = float(rest[4])
                chp = float(rest[5])
            except ValueError:
                continue
            # REST = items,neutrals,cState  — items uses | separators
            tail = rest[6] if len(rest) > 6 else ""
            # Actually rest only has 6 parts with split(,5). Fix:
            continue
        yield None  # placeholder — use dedicated parser below


def parse_courier_line(line: str):
    # courier,t,clock,cx,cy,chp,items,neutrals(...),cState
    if not line.startswith("courier,"):
        return None
    # Find cState at end
    m = CSTATE_RE.search(line)
    if not m:
        return None
    cstate = {k: int(v) for k, v in m.groupdict().items()}
    head = line[: m.start()].rstrip(",")
    # head = courier,t,clock,cx,cy,chp,items,neutrals
    # items field uses -|-|-|... and neutrals uses ; — split carefully
    bits = head.split(",", 6)
    if len(bits) < 7:
        return None
    try:
        t = float(bits[1])
        clock = float(bits[2])
        cx = float(bits[3])
        cy = float(bits[4])
        chp = float(bits[5])
    except ValueError:
        return None
    # bits[6] = items,neutrals  OR just items if neutrals empty
    rem = bits[6]
    # items never contain comma; neutrals never contain comma
    if "," in rem:
        items, neut_s = rem.split(",", 1)
    else:
        items, neut_s = rem, ""
    neuts = parse_neutrals(neut_s)
    return {
        "t": t, "clock": clock, "x": cx, "y": cy, "hp": chp,
        "items": items, "neutrals": neuts, "cstate": cstate,
    }


def parse_event_line(line: str):
    if not line.startswith("event,"):
        return None
    # event,t,clock,log,message...
    bits = line.split(",", 3)
    if len(bits) < 4:
        return None
    try:
        t = float(bits[1])
        clock = float(bits[2])
    except ValueError:
        return None
    msg = bits[3]
    if msg.startswith("log,"):
        msg = msg[4:]
    return {"t": t, "clock": clock, "msg": msg}


def extract_pulls(path: Path):
    """Extract one row per pull attempt from a CSV file."""
    text = path.read_text(encoding="utf-8", errors="replace").splitlines()
    couriers = []
    events = []
    for line in text:
        c = parse_courier_line(line)
        if c:
            couriers.append(c)
            continue
        e = parse_event_line(line)
        if e:
            events.append(e)

    pulls = []
    # Primary signal: event logs
    # [小鸡拉野] xx.xs 小鸡出发擦边拉 W5
    # [小鸡拉野] xx.xs 小鸡在 W5 距 NNN → 直奔出口逃离
    # [小鸡拉野] ✅ W5 拉野成功
    # [小鸡死亡] [W5] ...
    depart_re = re.compile(r"小鸡出发擦边拉\s+(F5|I5|W5)")
    turn_re = re.compile(r"小鸡在\s+(F5|I5|W5)\s+距\s+(\d+)")
    # 成功：`小鸡囤 F5 完成（第 1 次，到位=1`；空拉：`到位=0` / `没拉成` / `没拉到仇恨`
    done_re = re.compile(r"小鸡囤\s+(F5|I5|W5)\s+完成（第\s*(\d+)\s*次，到位=([01])")
    empty_re = re.compile(r"(没拉成|没拉到仇恨|拉不了)")
    death_re = re.compile(r"\[小鸡死亡\].*?\[(F5|I5|W5)\]")
    death_re2 = re.compile(r"小鸡死亡.*?(F5|I5|W5)|(F5|I5|W5).*?被.+打死")

    # Group by (minute, camp) windows using depart events
    for i, e in enumerate(events):
        md = depart_re.search(e["msg"])
        if not md:
            continue
        camp_name = md.group(1)
        camp_idx = NAME_TO_IDX[camp_name]
        spawn = CAMP_SPAWN[camp_idx][1]
        minute = int(e["clock"] // 60) if e["clock"] >= 0 else -1
        t0 = e["t"]
        # Find turn / flee / success / death within next 20s of wall time or until next depart
        t_end = t0 + 25.0
        for j in range(i + 1, len(events)):
            if depart_re.search(events[j]["msg"]):
                t_end = min(t_end, events[j]["t"])
                break

        turn_dist = None
        result = None
        aggro = False
        for j in range(i + 1, len(events)):
            if events[j]["t"] > t_end + 80:  # 完成日志常在下一分钟 :02
                break
            msg = events[j]["msg"]
            mt = turn_re.search(msg)
            if mt and mt.group(1) == camp_name and turn_dist is None:
                turn_dist = float(mt.group(2))
            md = done_re.search(msg)
            if md and md.group(1) == camp_name and result is None:
                waves = int(md.group(2))
                reached = int(md.group(3))
                if reached == 1 or waves >= 1:
                    result = "成功"
                    aggro = True
                else:
                    result = "空拉"
            if empty_re.search(msg) and camp_name in msg and result is None:
                result = "空拉"
            if "小鸡死亡" in msg:
                dm = death_re.search(msg) or death_re2.search(msg)
                if dm:
                    g = next(x for x in dm.groups() if x)
                    if g == camp_name:
                        result = "死亡"
                elif camp_name in msg:
                    result = "死亡"
        if result is None:
            result = "空拉"

        # Courier samples in [t0, t_end]
        samples = [c for c in couriers if t0 - 0.5 <= c["t"] <= t_end]
        boots = 0
        closest = None
        still_after_turn = 0.0
        neut_combo = "-"
        fams = []
        ranged = False

        # boots / neutrals near edge approach
        for c in samples:
            if c["cstate"]["camp"] == camp_idx:
                boots = c["cstate"]["boots"]
            if c["neutrals"]:
                # prefer neutrals when closest to spawn
                dmin = min(dist((c["x"], c["y"]), spawn), 1e9)
                if closest is None or dmin < closest:
                    # update combo from this sample's visible neutrals near camp
                    near = [n for n in c["neutrals"] if dist((n["x"], n["y"]), spawn) < 700]
                    if near:
                        neut_combo = creep_combo(near)
                        fams = families(near)
                        ranged = has_ranged(near)

        # closest approach distance of courier to spawn
        if samples:
            closest = min(dist((c["x"], c["y"]), spawn) for c in samples)
        else:
            closest = None

        # turn distance from samples if event missing: first time stk==3 or min dist then rising
        if turn_dist is None and samples:
            # find minimum distance point during pull
            turn_dist = closest

        # still duration after closest approach: consecutive samples with move < 20 within 0.4s while near
        if samples and closest is not None:
            # find index of closest
            ci = min(range(len(samples)), key=lambda k: dist((samples[k]["x"], samples[k]["y"]), spawn))
            still = 0.0
            px, py = samples[ci]["x"], samples[ci]["y"]
            pt = samples[ci]["t"]
            for c in samples[ci:]:
                if dist((c["x"], c["y"]), (px, py)) < 20.0:
                    still = c["t"] - samples[ci]["t"]
                else:
                    # moved
                    if c["t"] - pt > 0.35:
                        break
                    px, py = c["x"], c["y"]
                    pt = c["t"]
                    # reset? keep accumulating only while nearly still
                    if dist((c["x"], c["y"]), (samples[ci]["x"], samples[ci]["y"])) >= 20:
                        break
            still_after_turn = round(still, 2)

        if result == "成功":
            aggro = True
        elif result != "死亡" and samples and any(c["hp"] < 74.5 for c in samples):
            aggro = True

        pulls.append({
            "文件": path.stem,
            "分钟": minute,
            "野点": camp_name,
            "鞋档位": boots,
            "野怪类型组合": neut_combo,
            "族": "|".join(fams) if fams else "-",
            "有远程": int(ranged),
            "掉头时距出生点": round(turn_dist, 1) if turn_dist is not None else "",
            "最近贴近距离": round(closest, 1) if closest is not None else "",
            "掉头后静止时长(s)": still_after_turn,
            "是否拉到仇恨": int(aggro),
            "结果": result,
        })

    # 死亡事件：标签或坐标靠近野点出生点（含空闲/林子里等被路过野怪打死）
    pos_re = re.compile(r"位置\s*(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)")
    for e in events:
        if "小鸡死亡" not in e["msg"]:
            continue
        dm = death_re.search(e["msg"]) or death_re2.search(e["msg"])
        camp_name = None
        if dm:
            camp_name = next(x for x in dm.groups() if x)
        else:
            for n in ("W5", "I5", "F5"):
                if n in e["msg"] or f"[{n}]" in e["msg"]:
                    camp_name = n
                    break
        death_xy = None
        pm = pos_re.search(e["msg"])
        if pm:
            death_xy = (float(pm.group(1)), float(pm.group(2)))
        if not camp_name and death_xy:
            # 距哪个出生点最近且 < 1200
            best = None
            for n, (nm, sp) in (("F5", CAMP_SPAWN[0]), ("I5", CAMP_SPAWN[1]), ("W5", CAMP_SPAWN[2])):
                d = dist(death_xy, sp)
                if d < 1200 and (best is None or d < best[0]):
                    best = (d, nm)
            if best:
                camp_name = best[1]
        if not camp_name:
            continue
        minute = int(e["clock"] // 60) if e["clock"] >= 0 else -1
        if any(p["文件"] == path.stem and p["野点"] == camp_name and p["结果"] == "死亡"
               and p["分钟"] == minute for p in pulls):
            continue
        # 若同分钟已有拉野行，把结果改成死亡
        matched = False
        for p in pulls:
            if p["文件"] == path.stem and p["野点"] == camp_name and p["分钟"] == minute and p["结果"] != "死亡":
                p["结果"] = "死亡"
                matched = True
                break
        if matched:
            continue
        camp_idx = NAME_TO_IDX[camp_name]
        spawn = CAMP_SPAWN[camp_idx][1]
        samples = [c for c in couriers if abs(c["t"] - e["t"]) < 8]
        closest = min((dist((c["x"], c["y"]), spawn) for c in samples), default=None)
        if closest is None and death_xy:
            closest = dist(death_xy, spawn)
        boots = samples[-1]["cstate"]["boots"] if samples else 0
        neut_combo, fams, ranged = "-", [], False
        for c in samples:
            near = [n for n in c["neutrals"] if dist((n["x"], n["y"]), spawn) < 700]
            if near:
                neut_combo = creep_combo(near)
                fams = families(near)
                ranged = has_ranged(near)
                break
        pulls.append({
            "文件": path.stem,
            "分钟": minute,
            "野点": camp_name,
            "鞋档位": boots,
            "野怪类型组合": neut_combo,
            "族": "|".join(fams) if fams else "-",
            "有远程": int(ranged),
            "掉头时距出生点": "",
            "最近贴近距离": round(closest, 1) if closest is not None else "",
            "掉头后静止时长(s)": "",
            "是否拉到仇恨": 0,
            "结果": "死亡",
            "_idle": 1,
        })

    return pulls


def summarize(rows):
    import json
    by_camp = defaultdict(Counter)
    by_family = defaultdict(Counter)
    turn_bins = defaultdict(list)  # camp -> list of (turn_d, result)
    ranged_deaths = Counter()
    ranged_total = Counter()

    for r in rows:
        camp = r["野点"]
        by_camp[camp][r["结果"]] += 1
        for fam in (r.get("族") or "-").split("|"):
            if fam and fam != "-":
                by_family[fam][r["结果"]] += 1
        td = r["掉头时距出生点"]
        if td != "" and td is not None:
            turn_bins[camp].append((float(td), r["结果"]))
        if r.get("有远程"):
            ranged_total[camp] += 1
            if r["结果"] == "死亡":
                ranged_deaths[camp] += 1

    # turn distance windows for success vs death
    windows = {}
    for camp, pairs in turn_bins.items():
        succ = [d for d, res in pairs if res == "成功"]
        dead = [d for d, res in pairs if res == "死亡"]
        empty = [d for d, res in pairs if res == "空拉"]
        windows[camp] = {
            "成功_掉头距_min_max_med": _mmm(succ),
            "死亡_掉头距_min_max_med": _mmm(dead),
            "空拉_掉头距_min_max_med": _mmm(empty),
            "建议安全区间": _safe_window(succ, dead, empty),
        }

    fam_rate = {}
    for fam, ctr in by_family.items():
        total = sum(ctr.values())
        fam_rate[fam] = {
            "次数": total,
            "成功": ctr["成功"],
            "死亡": ctr["死亡"],
            "空拉": ctr["空拉"],
            "死亡率": round(ctr["死亡"] / total, 3) if total else 0,
        }

    return {
        "总拉野次数": len(rows),
        "按野点": {k: dict(v) for k, v in by_camp.items()},
        "按野怪族死亡率": dict(sorted(fam_rate.items(), key=lambda kv: -kv[1]["死亡率"])),
        "掉头距离窗口": windows,
        "远程野怪在场": {
            camp: {
                "次数": ranged_total[camp],
                "死亡": ranged_deaths[camp],
                "死亡率": round(ranged_deaths[camp] / ranged_total[camp], 3) if ranged_total[camp] else None,
            }
            for camp in sorted(set(list(ranged_total) + list(ranged_deaths)))
        },
    }


def _mmm(xs):
    if not xs:
        return None
    xs = sorted(xs)
    mid = xs[len(xs) // 2]
    return [round(xs[0], 1), round(xs[-1], 1), round(mid, 1)]


def _safe_window(succ, dead, empty):
    """Heuristic: distances where success exists and death is rare."""
    if not succ:
        return "样本不足"
    smin, smax = min(succ), max(succ)
    # shrink away from death cluster
    dead_in = [d for d in dead if smin - 20 <= d <= smax + 20]
    if not dead_in:
        return f"{round(smin,0):.0f}~{round(smax,0):.0f}（成功样本内无死亡）"
    # prefer band with most success and fewest deaths: scan 20-yard bins
    best = None
    for lo in range(int(smin), int(smax) + 1, 5):
        hi = lo + 40
        s_n = sum(1 for d in succ if lo <= d <= hi)
        d_n = sum(1 for d in dead if lo <= d <= hi)
        e_n = sum(1 for d in empty if lo <= d <= hi)
        if s_n < 1:
            continue
        score = s_n - 2.5 * d_n - 0.5 * e_n
        if best is None or score > best[0]:
            best = (score, lo, hi, s_n, d_n, e_n)
    if not best:
        return f"{round(smin,0):.0f}~{round(smax,0):.0f}"
    return f"{best[1]}~{best[2]}（成功{best[3]}/死亡{best[4]}/空拉{best[5]}）"


def main():
    import json
    if not RECORDS.is_dir():
        raise SystemExit(f"找不到录像目录 {RECORDS}")

    # 任务写明：2026-12-03 起的 88 局统计；这里扫全部 Opgh，汇总里再按日期过滤说明
    files = sorted(RECORDS.glob("*.csv"))
    print(f"扫描 {len(files)} 个 CSV …")
    rows = []
    for i, f in enumerate(files):
        try:
            rows.extend(extract_pulls(f))
        except Exception as ex:
            print(f"  跳过 {f.name}: {ex}")
        if (i + 1) % 50 == 0:
            print(f"  … {i+1}/{len(files)}")

    # write dataset
    fields = ["文件", "分钟", "野点", "鞋档位", "野怪类型组合", "族", "有远程",
              "掉头时距出生点", "最近贴近距离", "掉头后静止时长(s)", "是否拉到仇恨", "结果"]
    with OUT_CSV.open("w", encoding="utf-8-sig", newline="") as fp:
        w = csv.DictWriter(fp, fieldnames=fields, extrasaction="ignore")
        w.writeheader()
        for r in rows:
            w.writerow(r)
    print(f"写出 {OUT_CSV}（{len(rows)} 行）")

    # filter since 2026-12-03 for the task's headline stats
    since = [r for r in rows if r["文件"] >= "20261203"]
    summary = {
        "全部": summarize(rows),
        "自20261203": summarize(since),
    }
    OUT_SUMMARY.write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"写出 {OUT_SUMMARY}")
    s = summary["自20261203"]
    print("自 2026-12-03：", json.dumps(s["按野点"], ensure_ascii=False))
    print("远程在场：", json.dumps(s["远程野怪在场"], ensure_ascii=False))
    print("掉头窗口：", json.dumps(s["掉头距离窗口"], ensure_ascii=False))


if __name__ == "__main__":
    main()
