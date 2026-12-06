r"""斧王小鸡 W5/I5/F5 囤野路线几何校验（离线）。

任务：tasks/grok-axe-courier-w5-death-routes.md
红线：只写 War3Analysis 产物，不改 hooker、不开游戏。

校验当前 kCC 三条路线（待命 → 擦边 → 出口）：
  - A* 路上最近离出生点
  - 擦边点转折角（是否接近 180° 掉头）
  - (-2450,-3780) 一带通行宽度（是否 1 格树缝/悬崖口）
并搜索 W5 无掉头切线备选（转折 ≤75°、擦过 270~300、出口全盒外 ≥60）。

    python -I verify_axe_courier_w5_route.py
"""
from __future__ import annotations

import heapq
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "stealth-rune-route"))
sys.path.insert(0, str(HERE))
from analyze_stealth_routes import DotaMap  # noqa: E402
from camp_openings import CAMPS  # noqa: E402
from camp_routes import make_clear, box_gap, other_gap  # noqa: E402

OUT_JSON = HERE / "verify_axe_courier_w5_route.json"

# 当前 hooker kCC（只读，不改代码）
CURRENT = {
    "F5": {
        "cid": 10,
        "spawn": (-416.0, -3584.0),
        "wait": (-200.0, -3040.0),
        "edge": (-180.0, -3442.0),
        "exit": (1850.0, -2650.0),
    },
    "I5": {
        "cid": 3,
        "spawn": (1584.0, -3984.0),
        "wait": (1920.0, -4420.0),
        "edge": (1584.0, -4220.0),
        "exit": (784.0, -4432.0),
    },
    "W5": {
        "cid": 12,
        "spawn": (-1056.0, -4592.0),
        "wait": (-1814.0, -4432.0),
        "edge": (-1235.0, -4445.0),
        "exit": (-3200.0, -3200.0),
    },
}

# 死亡回放里反复卡住的点
W5_STUCK_POINTS = [(-2450.0, -3780.0), (-2450.0, -3850.0), (-2743.0, -3511.0)]

TURN_MAX = 75.0
D_LO, D_HI = 270.0, 300.0
BOX_OUT = 60.0
ASTAR_LIMIT = 3200.0


def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def ang_diff_deg(ux, uy, vx, vy):
    a = math.atan2(uy, ux)
    b = math.atan2(vy, vx)
    return math.degrees(abs((b - a + math.pi) % (2 * math.pi) - math.pi))


def snap_clear(m, clear, wx, wy, radius=4):
    gx, gy = m.world_to_cell(wx, wy)
    best = None
    for r in range(0, radius + 1):
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if r and abs(dx) != r and abs(dy) != r:
                    continue
                nx, ny = gx + dx, gy + dy
                if 0 <= nx < m.pw and 0 <= ny < m.ph and clear[ny * m.pw + nx]:
                    px, py = m.cell_to_world(nx, ny)
                    d = dist((px, py), (wx, wy))
                    if best is None or d < best[0]:
                        best = (d, px, py)
        if best is not None:
            return best[1], best[2]
    return None


def seg_clear(m, clear, ax, ay, bx, by, step=16.0):
    d = math.hypot(bx - ax, by - ay)
    n = max(1, int(math.ceil(d / max(step, 1e-6))))
    for k in range(n + 1):
        t = k / n
        gx, gy = m.world_to_cell(ax + (bx - ax) * t, ay + (by - ay) * t)
        if not (0 <= gx < m.pw and 0 <= gy < m.ph) or not clear[gy * m.pw + gx]:
            return False
    return True


def astar_path(m, clear, start, goal, limit=ASTAR_LIMIT, min_spawn=None, spawn=None):
    s0 = snap_clear(m, clear, *start)
    g0 = snap_clear(m, clear, *goal)
    if not s0 or not g0:
        return None
    sx, sy = m.world_to_cell(*s0)
    gx, gy = m.world_to_cell(*g0)
    if (sx, sy) == (gx, gy):
        return [m.cell_to_world(sx, sy)]

    def h(x, y):
        return math.hypot(x - gx, y - gy) * 32.0

    steps = [(1, 0, 32.0), (-1, 0, 32.0), (0, 1, 32.0), (0, -1, 32.0),
             (1, 1, 45.25), (1, -1, 45.25), (-1, 1, 45.25), (-1, -1, 45.25)]
    gscore = {(sx, sy): 0.0}
    prev = {}
    pq = [(h(sx, sy), 0.0, sx, sy)]
    while pq:
        _f, g, x, y = heapq.heappop(pq)
        if g > gscore.get((x, y), 1e18):
            continue
        if (x, y) == (gx, gy):
            path = [(x, y)]
            while path[-1] in prev:
                path.append(prev[path[-1]])
            path.reverse()
            return [m.cell_to_world(cx, cy) for cx, cy in path]
        if g > limit:
            continue
        for dx, dy, c in steps:
            nx, ny = x + dx, y + dy
            if not (0 <= nx < m.pw and 0 <= ny < m.ph) or not clear[ny * m.pw + nx]:
                continue
            if dx and dy and not (clear[y * m.pw + nx] and clear[ny * m.pw + x]):
                continue
            if min_spawn is not None and spawn is not None:
                wx, wy = m.cell_to_world(nx, ny)
                if dist((wx, wy), spawn) < min_spawn:
                    continue
            ng = g + c
            if ng < gscore.get((nx, ny), 1e18):
                gscore[(nx, ny)] = ng
                prev[(nx, ny)] = (x, y)
                heapq.heappush(pq, (ng + h(nx, ny), ng, nx, ny))
    return None


def path_len(path):
    if not path or len(path) < 2:
        return 0.0
    return sum(dist(path[i], path[i + 1]) for i in range(len(path) - 1))


def path_min_spawn(path, spawn):
    return min(dist(p, spawn) for p in path) if path else 1e9


def corridor_width(m, clear, wx, wy, radius_cells=6):
    """以点为中心，沿 4 轴向找连续可走格宽度（格），再换算成大约码数。"""
    gx, gy = m.world_to_cell(wx, wy)
    widths = []
    for dx, dy in ((1, 0), (0, 1), (1, 1), (1, -1)):
        run = 0
        for s in range(-radius_cells, radius_cells + 1):
            nx, ny = gx + dx * s, gy + dy * s
            if 0 <= nx < m.pw and 0 <= ny < m.ph and clear[ny * m.pw + nx]:
                run += 1
            elif run:
                widths.append(run)
                run = 0
        if run:
            widths.append(run)
    if not widths:
        return {"min_cells": 0, "min_approx_yards": 0.0, "note": "不可通行"}
    mc = min(widths)
    return {
        "min_cells": mc,
        "min_approx_yards": round(mc * 32.0, 1),
        "note": "1格树缝/悬崖口" if mc <= 2 else ("窄口(2~3格)" if mc <= 3 else "可通行"),
    }


def all_box_gap(x, y):
    return min(box_gap(b, x, y) for _c, _n, b, _s in CAMPS)


def camp_meta(cid):
    for c, n, b, s in CAMPS:
        if c == cid:
            return n, b, s
    raise KeyError(cid)


def analyze_route(m, clear, name, info):
    spawn = info["spawn"]
    wait, edge, exitp = info["wait"], info["edge"], info["exit"]
    cid = info["cid"]
    _n, box, _s = camp_meta(cid)

    edge_spawn_d = dist(edge, spawn)
    wait_spawn_d = dist(wait, spawn)
    turn = ang_diff_deg(edge[0] - wait[0], edge[1] - wait[1],
                        exitp[0] - edge[0], exitp[1] - edge[1])

    # 两段 A*：wait→edge（允许靠近擦过距）、edge→exit（禁止再靠近）
    p1 = astar_path(m, clear, wait, edge, limit=ASTAR_LIMIT)
    min_approach = D_LO - 30.0
    p2 = astar_path(m, clear, edge, exitp, limit=ASTAR_LIMIT,
                    min_spawn=min_approach, spawn=spawn)
    if not p2:
        p2 = astar_path(m, clear, edge, exitp, limit=ASTAR_LIMIT)

    full = None
    if p1 and p2:
        full = p1 + p2[1:]
    elif p1:
        full = p1
    elif p2:
        full = p2

    astar_min = path_min_spawn(full, spawn) if full else None
    # 几何垂距：wait→edge 与 edge→exit 两段对出生点
    geo1, _ = _seg_point_dist(spawn[0], spawn[1], wait[0], wait[1], edge[0], edge[1])
    geo2, t2 = _seg_point_dist(spawn[0], spawn[1], edge[0], edge[1], exitp[0], exitp[1])

    stuck = []
    for pt in (W5_STUCK_POINTS if name == "W5" else []):
        stuck.append({
            "point": list(pt),
            "on_path_nearest": _nearest_on_path(full, pt) if full else None,
            "width": corridor_width(m, clear, *pt),
            "clear_snap": list(snap_clear(m, clear, *pt) or (None, None)),
            "spawn_dist": round(dist(pt, spawn), 1),
            "all_box_gap": round(all_box_gap(*pt), 1),
        })

    return {
        "name": name,
        "spawn": list(spawn),
        "wait": list(wait),
        "edge": list(edge),
        "exit": list(exitp),
        "wait_spawn_d": round(wait_spawn_d, 1),
        "edge_spawn_d": round(edge_spawn_d, 1),
        "turn_deg_at_edge": round(turn, 1),
        "is_near_180_uturn": turn >= 135.0,
        "seg_clear_wait_edge": seg_clear(m, clear, *wait, *edge),
        "seg_clear_edge_exit": seg_clear(m, clear, *edge, *exitp),
        "astar_wait_edge_len": round(path_len(p1), 1) if p1 else None,
        "astar_edge_exit_len": round(path_len(p2), 1) if p2 else None,
        "astar_full_len": round(path_len(full), 1) if full else None,
        "astar_min_spawn_d": round(astar_min, 1) if astar_min is not None else None,
        "geo_min_wait_edge": round(geo1, 1),
        "geo_min_edge_exit": round(geo2, 1),
        "geo_closest_t_on_exit_seg": round(t2, 3),
        "exit_all_box_gap": round(all_box_gap(*exitp), 1),
        "exit_own_box_gap": round(box_gap(box, *exitp), 1),
        "edge_width": corridor_width(m, clear, *edge),
        "stuck_points": stuck,
        "verdict": _verdict(turn, edge_spawn_d, astar_min, geo1),
    }


def _seg_point_dist(px, py, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    l2 = vx * vx + vy * vy
    t = 0.0 if l2 == 0 else max(0.0, min(1.0, ((px - ax) * vx + (py - ay) * vy) / l2))
    return math.hypot(px - (ax + vx * t), py - (ay + vy * t)), t


def _nearest_on_path(path, pt):
    if not path:
        return None
    best = min(path, key=lambda p: dist(p, pt))
    return {"point": [round(best[0]), round(best[1])], "dist": round(dist(best, pt), 1)}


def _verdict(turn, edge_d, astar_min, geo_min):
    problems = []
    if turn >= 135:
        problems.append(f"擦边转折角 {turn:.0f}° ≈ 掉头（应 ≤75°）")
    elif turn > TURN_MAX:
        problems.append(f"擦边转折角 {turn:.0f}° > 75°")
    if not (D_LO - 5 <= edge_d <= D_HI + 20):
        problems.append(f"擦边点距出生点 {edge_d:.0f}（目标 270~300）")
    if astar_min is not None and astar_min < D_LO - 40:
        problems.append(f"A* 路上最近距仅 {astar_min:.0f}（过近）")
    if not problems:
        return "OK"
    return "；".join(problems)


def _path_hits_narrow_choke(m, clear, path, spawn, d_ref):
    """出口路上是否经过 1~2 格树缝（排除擦过点附近）。"""
    if not path:
        return True, None
    for pt in path[::2]:
        if dist(pt, spawn) < d_ref + 100:
            continue
        w = corridor_width(m, clear, *pt, radius_cells=4)
        if w["min_cells"] <= 2:
            return True, {"point": [round(pt[0]), round(pt[1])], **w}
    # 已知致死窄口
    for choke in ((-2450.0, -3780.0), (-2450.0, -3850.0)):
        near = min(dist(pt, choke) for pt in path)
        if near < 64:
            return True, {"point": list(choke), "note": "已知致死窄口", "path_dist": round(near, 1)}
    return False, None


def _candidate_from_line(m, clear, spawn, cid, box, deg, side, D, px, py, ex, ey, xx, xy, source):
    """用 fly_by / verified 线段生成并硬校验一条 kCC 候选。

    fly_by 的 px→ex 是短擦过廊，xx 是廊口外 A* 出口。擦边点取廊中点（几何擦过），
    待命取 px，出口取 xx。只拒绝经过已知致死窄口 (-2450,-3780/-3850) 的路线。
    """
    wait = snap_clear(m, clear, px, py, radius=3)
    edge = snap_clear(m, clear, (px + ex) * 0.5, (py + ey) * 0.5, radius=2)
    exitp = snap_clear(m, clear, xx, xy, radius=4)
    if not wait or not edge or not exitp:
        return None
    edge_d = dist(edge, spawn)
    if not (D_LO - 20 <= edge_d <= D_HI + 20):
        return None
    if all_box_gap(*exitp) < BOX_OUT:
        return None

    turn = ang_diff_deg(edge[0] - wait[0], edge[1] - wait[1],
                        exitp[0] - edge[0], exitp[1] - edge[1])
    if turn > TURN_MAX:
        return None

    p1 = astar_path(m, clear, wait, edge, limit=1800, min_spawn=max(edge_d - 30, 230), spawn=spawn)
    if not p1:
        p1 = astar_path(m, clear, wait, edge, limit=1800)
    if not p1:
        return None
    p2 = astar_path(m, clear, edge, exitp, limit=2400, min_spawn=max(edge_d - 30, 230), spawn=spawn)
    if not p2:
        p2 = astar_path(m, clear, edge, exitp, limit=2400)
    if not p2:
        return None
    # 只拦已知致死窄口（通用 1 格宽判定在 W5 树丛误报太多）
    for choke in ((-2450.0, -3780.0), (-2450.0, -3850.0)):
        if min(dist(pt, choke) for pt in p2) < 80:
            return None

    score = path_len(p2) + abs(edge_d - 285) * 2.0 + turn * 2.0
    wpt = (round(wait[0]), round(wait[1]))
    ept = (round(edge[0]), round(edge[1]))
    xpt = (round(exitp[0]), round(exitp[1]))
    return {
        "score": round(score, 1),
        "source": source,
        "deg": deg,
        "side": side,
        "D": D,
        "wait": list(wpt),
        "edge": list(ept),
        "edge_spawn_d": round(edge_d, 1),
        "astar_wait_edge_len": round(path_len(p1), 1),
        "astar_wait_edge_min_spawn": round(path_min_spawn(p1, spawn), 1),
        "exit": list(xpt),
        "turn": round(turn, 1),
        "exit_path_len": round(path_len(p2), 1),
        "exit_all_box_gap": round(all_box_gap(*exitp), 1),
        "astar_min_spawn": round(path_min_spawn(p1 + p2[1:], spawn), 1),
        "avoids_choke_2450": True,
        "kCC_line": (
            f'{{ L"W5", 1, -1056.0f, -4592.0f, '
            f'{wpt[0]:.1f}f, {wpt[1]:.1f}f, '
            f'{ept[0]:.1f}f, {ept[1]:.1f}f, '
            f'{xpt[0]:.1f}f, {xpt[1]:.1f}f }}'
        ),
    }


def search_w5_alternatives(m, clear):
    """从 fly_by.json / verify_courier_fly_routes.json 的 W5 组里挑无掉头、避窄口的切线。"""
    info = CURRENT["W5"]
    spawn = info["spawn"]
    cid = info["cid"]
    _n, box, _s = camp_meta(cid)
    cands = []
    raw = 0

    sources = []
    for fname, label in (("fly_by.json", "fly_by"),
                         ("verify_courier_fly_routes.json", "verified")):
        p = HERE / fname
        if not p.exists():
            continue
        data = json.loads(p.read_text(encoding="utf-8"))
        w5 = None
        for root in (data, data.get("generated"), data.get("results"), data.get("camps")):
            if isinstance(root, dict) and isinstance(root.get("W5"), dict):
                w5 = root["W5"]
                break
        if not w5:
            continue
        for g in w5.get("groups", []):
            for line in g.get("lines", []):
                D = line.get("D")
                if D is None or not (D_LO - 5 <= D <= D_HI + 5):
                    continue
                raw += 1
                c = _candidate_from_line(
                    m, clear, spawn, cid, box,
                    g.get("deg", 0), g.get("side", 1), D,
                    line["px"], line["py"], line["ex"], line["ey"],
                    line["xx"], line["xy"], label,
                )
                if c:
                    cands.append(c)

    cands.sort(key=lambda c: c["score"])
    picked = []
    for c in cands:
        # 同 deg/side 下擦边距差 < 15 视为重复；允许同一出口的不同 D
        if any(
            abs(((c["deg"] - p["deg"]) + 180) % 360 - 180) < 25
            and c["side"] == p["side"]
            and abs(c["edge_spawn_d"] - p["edge_spawn_d"]) < 15
            for p in picked
        ):
            continue
        picked.append(c)
        if len(picked) >= 2:
            break
    return picked, raw, len(cands)


def main():
    print("加载 DotA 地图网格…")
    m = DotaMap()
    clear = make_clear(m)
    out = {"current_routes": {}, "w5_alternatives": [], "w5_alt_raw_count": 0}

    for name, info in CURRENT.items():
        print(f"校验 {name} …")
        out["current_routes"][name] = analyze_route(m, clear, name, info)
        r = out["current_routes"][name]
        print(f"  擦边距={r['edge_spawn_d']} 转折={r['turn_deg_at_edge']}° "
              f"A*最近={r['astar_min_spawn_d']} → {r['verdict']}")

    print("搜索 W5 无掉头备选…")
    alts, raw, kept = search_w5_alternatives(m, clear)
    out["w5_alternatives"] = alts
    out["w5_alt_raw_count"] = raw
    out["w5_alt_kept_count"] = kept
    print(f"  原始候选扫描 {raw}，通过硬校验 {kept}，选用 {len(alts)}")
    for i, a in enumerate(alts, 1):
        print(f"  备选{i}: D={a['D']} turn={a['turn']}° source={a.get('source')} "
              f"wait={a['wait']} edge={a['edge']} exit={a['exit']}")
        print(f"         {a['kCC_line']}")

    OUT_JSON.write_text(json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"写出 {OUT_JSON}")


if __name__ == "__main__":
    main()
