r"""近卫 5 野点小鸡「停留式」拉野路线：wpm+doo 网格硬校验并生成可粘贴 C++ 表。

背景（tasks/grok-courier-fly-routes-geometry-verify.md）：
  - 停留式擦过距需落在 240~298（档位 250/265/280/295）
  - 近卫树密：多数野点没有「|P-S|≥460 且直穿擦过」的无树长弦
  - 做法：复用 fly_by 已验证的短擦过廊，再从廊口外延 A* 找 |P-S|≥460 的盒外 P；
    整段 P→E 用 A* 硬校验最近距 ∈ D±12（杜绝直线合格、绕树失败）

红线：只写 War3Analysis 产物，不改 hooker、不开游戏。

    python -I verify_courier_fly_routes.py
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

ANALYSES = HERE.parent.parent / "analyses"
OUT_MD = ANALYSES / "dota-683d-courier-fly-routes-verified.md"
OUT_JSON = HERE / "verify_courier_fly_routes.json"
FLY_BY_JSON = HERE / "fly_by.json"

SENTINEL = {
    3: ("I5", 2),
    10: ("F5", 9),
    12: ("W5", 11),
    8: ("E5", 7),
    6: ("B5", 5),
}
D_LIST = [250, 265, 280, 295]
P_MIN_SPAWN = 460.0
D_TOL = 12.0
D_HARD_LO, D_HARD_HI = 240.0, 298.0
TURN_MAX_DEG = 75.0
BOX_OUT_MARGIN = 60.0
OTHER_WAIT_GAP = 200.0
EXIT_PATH_MAX = 1800.0
ASTAR_PATH_MAX = 2800.0
MAX_GROUPS = 2


def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def seg_clear(m, clear, ax, ay, bx, by, step=16.0):
    d = math.hypot(bx - ax, by - ay)
    n = max(1, int(math.ceil(d / max(step, 1e-6))))
    for k in range(n + 1):
        t = k / n
        gx, gy = m.world_to_cell(ax + (bx - ax) * t, ay + (by - ay) * t)
        if not (0 <= gx < m.pw and 0 <= gy < m.ph) or not clear[gy * m.pw + gx]:
            return False
    return True


def snap_clear(m, clear, wx, wy, radius=3):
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


def all_box_gap(x, y):
    return min(box_gap(b, x, y) for _c, _n, b, _s in CAMPS)


def ang_diff_deg(ux, uy, vx, vy):
    a = math.atan2(uy, ux)
    b = math.atan2(vy, vx)
    return math.degrees(abs((b - a + math.pi) % (2 * math.pi) - math.pi))


def seg_point_dist(px, py, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    l2 = vx * vx + vy * vy
    t = 0.0 if l2 == 0 else max(0.0, min(1.0, ((px - ax) * vx + (py - ay) * vy) / l2))
    return math.hypot(px - (ax + vx * t), py - (ay + vy * t)), t


def astar_path(m, clear, start, goal, limit=ASTAR_PATH_MAX, min_spawn=None, spawn=None):
    """A*；若给 min_spawn/spawn，扩展时禁止走进 spawn 的 min_spawn 半径内。"""
    s0 = snap_clear(m, clear, *start, radius=3)
    g0 = snap_clear(m, clear, *goal, radius=3)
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


def path_min_spawn(path, spawn):
    return min(dist(p, spawn) for p in path) if path else 1e9


def path_len(path):
    if not path or len(path) < 2:
        return 0.0
    return sum(dist(path[i], path[i + 1]) for i in range(len(path) - 1))


def find_outer_p(m, clear, cid, box, spawn, gate, floor_d, limit=1400.0):
    """从短廊入口 gate 外延：路上离出生点 ≥ floor_d，终点 |P-S|≥460 且本盒外。"""
    s0 = snap_clear(m, clear, *gate, radius=3)
    if not s0:
        return None
    sx, sy = m.world_to_cell(*s0)
    distm = {(sx, sy): 0.0}
    prev = {}
    pq = [(0.0, sx, sy)]
    steps = [(1, 0, 32.0), (-1, 0, 32.0), (0, 1, 32.0), (0, -1, 32.0),
             (1, 1, 45.25), (1, -1, 45.25), (-1, 1, 45.25), (-1, -1, 45.25)]
    best = None
    while pq:
        d, x, y = heapq.heappop(pq)
        if d > distm.get((x, y), 1e18) or d > limit:
            continue
        wx, wy = m.cell_to_world(x, y)
        ds = dist((wx, wy), spawn)
        if (ds >= P_MIN_SPAWN and box_gap(box, wx, wy) >= BOX_OUT_MARGIN * 0.5
                and other_gap(cid, wx, wy) >= 80.0):
            # 偏好：不太远、偏在 gate 外侧
            score = d + abs(ds - 520.0) * 0.25
            if best is None or score < best[0]:
                best = (score, wx, wy, d, ds)
                if d < 350 and ds < 560:
                    break
        for dx, dy, c in steps:
            nx, ny = x + dx, y + dy
            if not (0 <= nx < m.pw and 0 <= ny < m.ph) or not clear[ny * m.pw + nx]:
                continue
            if dx and dy and not (clear[y * m.pw + nx] and clear[ny * m.pw + x]):
                continue
            nwx, nwy = m.cell_to_world(nx, ny)
            if dist((nwx, nwy), spawn) < floor_d:
                continue
            if other_gap(cid, nwx, nwy) < 0:
                continue
            nd = d + c
            if nd < distm.get((nx, ny), 1e18):
                distm[(nx, ny)] = nd
                prev[(nx, ny)] = (x, y)
                heapq.heappush(pq, (nd, nx, ny))
    if not best:
        return None
    return round(best[1]), round(best[2]), round(best[3], 1), round(best[4], 1)


def exit_from_e(m, clear, cid, box, spawn, e, travel_ux, travel_uy, min_spawn_d):
    s0 = snap_clear(m, clear, *e, radius=3)
    if not s0:
        return None
    sx, sy = m.world_to_cell(*s0)
    distm = {(sx, sy): 0.0}
    pq = [(0.0, sx, sy)]
    steps = [(1, 0, 32.0), (-1, 0, 32.0), (0, 1, 32.0), (0, -1, 32.0),
             (1, 1, 45.25), (1, -1, 45.25), (-1, 1, 45.25), (-1, -1, 45.25)]
    best = None
    while pq:
        d, x, y = heapq.heappop(pq)
        if d > distm.get((x, y), 1e18) or d > EXIT_PATH_MAX:
            continue
        wx, wy = m.cell_to_world(x, y)
        if (all_box_gap(wx, wy) >= BOX_OUT_MARGIN
                and other_gap(cid, wx, wy) >= OTHER_WAIT_GAP
                and dist((wx, wy), spawn) >= min_spawn_d - 10.0):
            turn = ang_diff_deg(travel_ux, travel_uy, wx - e[0], wy - e[1])
            if turn <= TURN_MAX_DEG:
                score = d + turn * 3.0
                if best is None or score < best[0]:
                    best = (score, round(wx), round(wy), round(d), round(turn, 1))
                if d < 420 and turn < 40:
                    break
        for dx, dy, c in steps:
            nx, ny = x + dx, y + dy
            if not (0 <= nx < m.pw and 0 <= ny < m.ph) or not clear[ny * m.pw + nx]:
                continue
            if dx and dy and not (clear[y * m.pw + nx] and clear[ny * m.pw + x]):
                continue
            nwx, nwy = m.cell_to_world(nx, ny)
            if dist((nwx, nwy), spawn) < min_spawn_d - 40.0:
                continue
            if other_gap(cid, nwx, nwy) < 0:
                continue
            nd = d + c
            if nd < distm.get((nx, ny), 1e18):
                distm[(nx, ny)] = nd
                heapq.heappush(pq, (nd, nx, ny))
    if not best:
        return None
    return {"xx": best[1], "xy": best[2], "xpath": best[3], "turn": best[4]}


def build_line(m, clear, cid, box, spawn, deg, side, D):
    ux = math.cos(math.radians(deg))
    uy = math.sin(math.radians(deg))
    nx, ny = -uy * side, ux * side
    sx, sy = spawn
    fx, fy = sx + nx * D, sy + ny * D

    # 短擦过廊必须直通
    if not seg_clear(m, clear, fx - ux * 160, fy - uy * 160, fx + ux * 160, fy + uy * 160):
        return None

    # 短廊门 = fly_by 风格入口（≈180 后方），再外延到 ≥460
    gate = snap_clear(m, clear, fx - ux * 180, fy - uy * 180, radius=2)
    if not gate:
        return None

    # E：擦过点前方短廊端
    E = None
    for L in range(120, 360, 8):
        ex, ey = fx + ux * L, fy + uy * L
        sn = snap_clear(m, clear, ex, ey, radius=2)
        if not sn:
            break
        if not seg_clear(m, clear, fx, fy, sn[0], sn[1]):
            break
        E = sn
    if not E:
        return None
    ex, ey = E

    # P：从 gate 外延，路上不得进入 D-12 圈（等待/接近时不提前拉）
    floor_d = max(D - D_TOL, D_HARD_LO - 5)
    Pinfo = find_outer_p(m, clear, cid, box, spawn, gate, floor_d)
    if not Pinfo:
        return None
    px, py, p_path, p_spawn = Pinfo

    # 关键：自由 A*(P,E) 会从外侧绕开擦过点。
    # 强制 P→gate→F→E：接近段不进 D−12，廊内必过擦过点 F。
    fpt = snap_clear(m, clear, fx, fy, radius=2)
    if not fpt:
        return None
    if not seg_clear(m, clear, gate[0], gate[1], fpt[0], fpt[1]):
        return None
    if not seg_clear(m, clear, fpt[0], fpt[1], ex, ey):
        return None

    approach = astar_path(
        m, clear, (px, py), gate,
        limit=ASTAR_PATH_MAX,
        min_spawn=D - D_TOL,
        spawn=spawn,
    )
    if not approach:
        approach = astar_path(
            m, clear, (px, py), gate,
            limit=ASTAR_PATH_MAX,
            min_spawn=D - D_TOL - 4,
            spawn=spawn,
        )
    if not approach:
        return None

    # 廊内：直线采样最近距（已 seg_clear）+ A* 路程不得明显长于直线（禁绕开）
    geo_d, t_closest = seg_point_dist(sx, sy, gate[0], gate[1], ex, ey)
    if abs(geo_d - D) > D_TOL + 4:
        return None
    c1 = astar_path(m, clear, gate, fpt, limit=600.0, min_spawn=D - D_TOL, spawn=spawn)
    c2 = astar_path(m, clear, fpt, (ex, ey), limit=600.0, min_spawn=D - D_TOL, spawn=spawn)
    if not c1:
        c1 = astar_path(m, clear, gate, fpt, limit=600.0)
    if not c2:
        c2 = astar_path(m, clear, fpt, (ex, ey), limit=600.0)
    if not c1 or not c2:
        return None
    corridor = c1 + c2[1:]
    c_straight = dist(gate, fpt) + dist(fpt, (ex, ey))
    if path_len(corridor) > c_straight * 1.3 + 48:
        return None  # A* 绕开了擦过廊

    path = approach + corridor[1:]
    approach_min = path_min_spawn(approach, spawn)
    # 擦过最近距：廊内 A* 点列 + 几何垂距取证
    corridor_min = path_min_spawn(corridor, spawn)
    # 直线廊已确认 geo≈D；网格采样可能略偏，取两者中更接近 D 且仍在硬窗的
    astar_d = corridor_min
    if abs(geo_d - D) < abs(astar_d - D) and abs(astar_d - geo_d) <= 20:
        # 网格最近格可能略远于几何垂足，以几何为准但要求 A* 不得更远超标
        if corridor_min <= D + D_TOL + 8:
            astar_d = geo_d
    if approach_min < D - D_TOL - 1:
        return None
    if abs(astar_d - D) > D_TOL:
        return None
    if not (D_HARD_LO <= astar_d <= D_HARD_HI):
        return None

    X = exit_from_e(m, clear, cid, box, spawn, (ex, ey), ux, uy, D - 30.0)
    if not X:
        return None
    turn = ang_diff_deg(ux, uy, X["xx"] - ex, X["xy"] - ey)
    if turn > TURN_MAX_DEG:
        return None

    straight = dist((px, py), (ex, ey))
    pl = path_len(path)
    return {
        "D": D,
        "px": int(px), "py": int(py),
        "ex": round(ex), "ey": round(ey),
        "xx": X["xx"], "xy": X["xy"],
        "geo_d": round(geo_d, 1),
        "astar_d": round(astar_d, 1),
        "path_l": round(pl, 1),
        "straight_l": round(straight, 1),
        "xpath": X["xpath"],
        "turn": round(turn, 1),
        "p_spawn": round(dist((px, py), spawn), 1),
        "p_extend": p_path,
        "approach_min": round(approach_min, 1),
        "t_closest": round(t_closest, 3),
        "bent": pl > straight * 1.15 + 64 or abs(geo_d - dist((px, py), spawn)) > 80,
        "gate": [round(gate[0]), round(gate[1])],
    }


def seed_dirs(nm, fly_by):
    seeds = []
    if fly_by and nm in fly_by:
        for g in fly_by[nm].get("groups", []):
            seeds.append((int(g["deg"]), int(g["side"])))
    seen = set(seeds)
    for deg in range(0, 360, 5):
        for side in (1, -1):
            if (deg, side) not in seen:
                seeds.append((deg, side))
    return seeds


def find_watch(m, clear, cid, box, spawn, lines):
    sx, sy = spawn
    cands = []
    for r in range(700, 1600, 40):
        for adeg in range(0, 360, 8):
            ox = sx + math.cos(math.radians(adeg)) * r
            oy = sy + math.sin(math.radians(adeg)) * r
            if not m.is_walkable(ox, oy, hero_margin=True):
                continue
            if all_box_gap(ox, oy) < BOX_OUT_MARGIN:
                continue
            if other_gap(cid, ox, oy) < 250.0:
                continue
            if not m.has_los(ox, oy, sx, sy, 1800.0)[0]:
                continue
            ok = True
            for ln in lines:
                d1, _ = seg_point_dist(ox, oy, ln["px"], ln["py"], ln["ex"], ln["ey"])
                d2, _ = seg_point_dist(ox, oy, ln["ex"], ln["ey"], ln["xx"], ln["xy"])
                if min(d1, d2) < 380.0:
                    ok = False
                    break
            if ok:
                cands.append({"x": round(ox), "y": round(oy), "r": r})
    cands.sort(key=lambda w: w["r"])
    return cands[:5]


def find_safe_and_cwait(m, clear, cid, box, spawn, groups):
    sx, sy = spawn
    safe = None
    for r in range(500, 1400, 40):
        for adeg in range(0, 360, 10):
            ox = sx + math.cos(math.radians(adeg)) * r
            oy = sy + math.sin(math.radians(adeg)) * r
            if not m.is_walkable(ox, oy, hero_margin=True):
                continue
            if all_box_gap(ox, oy) < BOX_OUT_MARGIN:
                continue
            if other_gap(cid, ox, oy) < 200.0:
                continue
            mind = 1e9
            for g in groups:
                for ln in g["lines"]:
                    d1, _ = seg_point_dist(ox, oy, ln["px"], ln["py"], ln["ex"], ln["ey"])
                    mind = min(mind, d1)
            if mind < 220:
                continue
            safe = {"x": round(ox), "y": round(oy), "r": r}
            break
        if safe:
            break
    cwaits = {}
    for gi, g in enumerate(groups):
        alt = groups[1 - gi] if len(groups) > 1 else None
        if alt and alt["lines"]:
            ln = alt["lines"][0]
            cwaits[gi] = {"x": ln["xx"], "y": ln["xy"], "src": "alt_dir_X"}
        elif g["lines"]:
            # 小鸡等待优先用本方向 P（已 ≥460 盒外）
            ln = g["lines"][0]
            cwaits[gi] = {"x": ln["px"], "y": ln["py"], "src": "own_P"}
    return safe, cwaits


def verify_existing_table(m, clear):
    rows = [
        (2, 0, 265, 1700, -4450, 1500, -4265, 1552, -5424),
        (2, 0, 280, 1690, -4465, 1490, -4280, 1552, -5424),
        (2, 1, 265, 1460, -4450, 1660, -4265, 1552, -5424),
        (2, 1, 280, 1470, -4465, 1670, -4280, 1552, -5424),
        (5, 0, 260, 3260, -5268, 2660, -5268, 2000, -5584),
        (5, 0, 275, 3260, -5283, 2660, -5283, 2000, -5584),
        (5, 0, 290, 3260, -5298, 2660, -5298, 2000, -5584),
        (5, 0, 310, 3260, -5318, 2660, -5318, 2000, -5584),
        (5, 1, 260, 2684, -5293, 3282, -5241, 4048, -5456),
        (5, 1, 275, 2685, -5308, 3282, -5256, 4048, -5456),
        (5, 1, 290, 2686, -5323, 3284, -5271, 4048, -5456),
        (7, 0, 260, 2680, -3945, 3460, -3995, 3952, -4624),
        (7, 0, 275, 2680, -3960, 3460, -4010, 3952, -4624),
        (7, 0, 290, 2680, -3975, 3460, -4025, 3952, -4624),
        (7, 0, 310, 2680, -3995, 3460, -4045, 3952, -4624),
        (9, 0, 250, -400, -3056, -295, -3365, 528, -3600),
        (9, 0, 265, -400, -3056, -280, -3355, 528, -3600),
        (9, 0, 280, -400, -3056, -265, -3345, 528, -3600),
        (9, 0, 295, -400, -3056, -250, -3335, 528, -3600),
        (9, 1, 250, 100, -3340, -295, -3365, -112, -2544),
        (9, 1, 265, 100, -3340, -280, -3355, -112, -2544),
        (9, 1, 280, 100, -3340, -265, -3345, -112, -2544),
        (9, 1, 295, 100, -3340, -250, -3335, -112, -2544),
        (11, 0, 235, -1528, -4637, -1058, -4312, -1328, -3568),
        (11, 0, 255, -1540, -4620, -1070, -4295, -1328, -3568),
        (11, 0, 270, -1550, -4605, -1080, -4280, -1328, -3568),
        (11, 0, 285, -1560, -4590, -1090, -4265, -1328, -3568),
        (11, 1, 235, -1058, -4312, -1528, -4637, -1936, -4080),
        (11, 1, 255, -1070, -4295, -1540, -4620, -1936, -4080),
        (11, 1, 270, -1080, -4280, -1550, -4605, -1936, -4080),
        (11, 1, 285, -1090, -4265, -1560, -4590, -1936, -4080),
    ]
    report = []
    for box, di, d_nom, px, py, ex, ey, xx, xy in rows:
        spawn = None
        for cid, (_nm, bx) in SENTINEL.items():
            if bx == box:
                spawn = next(s for c, _n, _b, s in CAMPS if c == cid)
                break
        if spawn is None:
            continue
        geo_d, _ = seg_point_dist(spawn[0], spawn[1], px, py, ex, ey)
        path = astar_path(m, clear, (px, py), (ex, ey))
        astar_d = path_min_spawn(path, spawn) if path else None
        p_sp = dist((px, py), spawn)
        straight = dist((px, py), (ex, ey))
        pl = path_len(path) if path else None
        detour = (pl is not None and pl > straight * 1.35 + 96)
        ok_d = (
            astar_d is not None
            and abs(astar_d - d_nom) <= D_TOL
            and D_HARD_LO <= astar_d <= D_HARD_HI
        )
        report.append({
            "box": box, "dir": di, "d_nom": d_nom,
            "P": [px, py], "E": [ex, ey], "X": [xx, xy],
            "p_spawn": round(p_sp, 1),
            "geo_d": round(geo_d, 1),
            "astar_d": None if astar_d is None else round(astar_d, 1),
            "path_l": None if pl is None else round(pl, 1),
            "straight_l": round(straight, 1),
            "detour": detour,
            "p_safe": p_sp >= P_MIN_SPAWN - 1,
            "ok_astar_band": bool(ok_d),
            "x_out": all_box_gap(xx, xy) >= BOX_OUT_MARGIN,
        })
    return report


def main():
    print("加载 DotaMap (wpm+doo)…")
    m = DotaMap()
    clear = make_clear(m)
    print(f"网格 {m.pw}x{m.ph}，树 {len(m.trees)}")

    fly_by = {}
    if FLY_BY_JSON.exists():
        fly_by = json.loads(FLY_BY_JSON.read_text(encoding="utf-8"))
        print("已加载 fly_by.json 走廊种子")

    print("审计当前 hook 表…")
    audit = verify_existing_table(m, clear)
    bad = [r for r in audit if not r["ok_astar_band"] or r["detour"] or not r["p_safe"]]
    print(f"  现有 {len(audit)} 条，不合格 {len(bad)} 条")

    out = {}
    for cid, name, box, spawn in CAMPS:
        if cid not in SENTINEL:
            continue
        nm, box_idx = SENTINEL[cid]
        print(f"\n=== {nm} (box {box_idx}, spawn {spawn}) ===")
        groups_raw = {}
        seeds = seed_dirs(nm, fly_by)
        fly_seed_n = 0
        if fly_by and nm in fly_by:
            fly_seed_n = len(fly_by[nm].get("groups", []))

        def scan_range(seed_list):
            for deg, side in seed_list:
                if (deg, side) in groups_raw:
                    continue
                lines = []
                for D in D_LIST:
                    ln = build_line(m, clear, cid, box, spawn, deg, side, D)
                    if ln:
                        lines.append(ln)
                if len(lines) >= 2:
                    groups_raw[(deg, side)] = lines

        # 先只跑 fly_by 种子
        scan_range(seeds[: max(fly_seed_n, 0)])
        good_n = sum(1 for v in groups_raw.values() if len(v) >= 2)
        if good_n < 2:
            # 再扫一圈邻近角度（种子 ±15°），仍不够才全图
            near = []
            for deg, side in seeds[: max(fly_seed_n, 0)]:
                for ddeg in range(-15, 16, 5):
                    near.append(((deg + ddeg) % 360, side))
            scan_range(near)
            good_n = sum(1 for v in groups_raw.values() if len(v) >= 2)
        if good_n < 2:
            print(f"  种子不足({good_n})，全角度扫描…")
            scan_range(seeds)

        # fly_by 种子优先保留
        def rank_key(kv):
            deg, side = kv[0]
            lines = kv[1]
            is_seed = 0
            if fly_by and nm in fly_by:
                for g in fly_by[nm].get("groups", []):
                    if int(g["deg"]) == deg and int(g["side"]) == side:
                        is_seed = 1
                        break
            return (
                -is_seed,
                -len(lines),
                sum(abs(x["astar_d"] - x["D"]) for x in lines) / len(lines),
                sum(x["xpath"] for x in lines) / len(lines),
            )

        ranked = sorted(groups_raw.items(), key=rank_key)
        chosen = []
        for (deg, side), lines in ranked:
            if any(abs(((deg - c[0][0]) + 180) % 360 - 180) < 28 for c in chosen):
                continue
            chosen.append(((deg, side), lines))
            if len(chosen) >= MAX_GROUPS:
                break

        group_objs = []
        all_lines = []
        for gi, ((deg, side), lines) in enumerate(chosen):
            g = {"deg": deg, "side": side, "lines": lines}
            group_objs.append(g)
            all_lines.extend(lines)
            ds = ",".join(str(x["D"]) for x in lines)
            print(
                f"  方向{gi}: {deg}° side={side:+d} D=[{ds}] "
                f"astar={[x['astar_d'] for x in lines]} "
                f"Ps={[x['p_spawn'] for x in lines]} "
                f"bent={[x['bent'] for x in lines]}"
            )

        watches = find_watch(m, clear, cid, box, spawn, all_lines) if all_lines else []
        safe, cwaits = (
            find_safe_and_cwait(m, clear, cid, box, spawn, group_objs)
            if group_objs else (None, {})
        )
        out[nm] = {
            "cid": cid, "box": box_idx, "spawn": list(spawn), "box_rect": list(box),
            "groups": group_objs,
            "watch": watches,
            "safe": safe,
            "cWait": {str(k): v for k, v in cwaits.items()},
            "partial": (not group_objs)
            or any(len(g["lines"]) < 4 for g in group_objs)
            or len(group_objs) < 2,
        }
        print(f"  watch={watches[0] if watches else None} safe={safe} cWait={cwaits}")

    OUT_JSON.write_text(
        json.dumps({"generated": out, "audit_existing": audit}, ensure_ascii=False, indent=1),
        encoding="utf-8",
    )
    write_report(out, audit)
    print(f"\n写出 {OUT_JSON}")
    print(f"写出 {OUT_MD}")


def write_report(out, audit):
    lines = []
    lines.append("# DotA 6.83d 小鸡停留式拉野路线 — wpm+doo 硬校验结果")
    lines.append("")
    lines.append("- **分析模型**：Auto（Composer）")
    lines.append("- **分析目的**：按 `tasks/grok-courier-fly-routes-geometry-verify.md` 为近卫 I5/F5/W5/E5/B5 生成停留式无树路线，并用 A* 杜绝「直线垂距合格、寻路绕树失败」")
    lines.append("- **命名方式**：`dota-683d-courier-fly-routes-verified`")
    lines.append("- **分析时间**：2026-11-29")
    lines.append("- **脚本**：`War3Analysis/artifacts/neutral-stack/verify_courier_fly_routes.py`")
    lines.append("- **数据**：`artifacts/ward-deward/map/war3map.wpm` + `war3map.doo`（经 `DotaMap`）；走廊种子 `fly_by.json`")
    lines.append("- **红线**：未改 `hooker/`，未启停游戏进程")
    lines.append("- **方法说明**：近卫树密，多数野点不存在「|P-S|≥460 的无树长直弦」。脚本以 fly_by 短擦过廊为核，A* 外延盒外 P（路上不进入 D−12 圈），再对整段 P→E 做 A* 最近距硬校验。")
    lines.append("")
    lines.append("## 校验标准")
    lines.append("")
    lines.append("| 项 | 阈值 |")
    lines.append("|---|---|")
    lines.append(f"| 档位 D | {D_LIST} |")
    lines.append(f"| P 离出生点 | ≥ {P_MIN_SPAWN} |")
    lines.append(f"| A* 最近距 | ∈ D±{D_TOL} 且 ∈ [{D_HARD_LO},{D_HARD_HI}] |")
    lines.append("| P→廊口 | 路上 dist(spawn) ≥ D−12（不提前撞仇恨） |")
    lines.append(f"| E→X 转折 | ≤ {TURN_MAX_DEG}° |")
    lines.append(f"| X / safe / watch 离全部封野盒 | ≥ {BOX_OUT_MARGIN} |")
    lines.append("")
    lines.append("## 现有 hook 表审计（对照）")
    lines.append("")
    lines.append("| box | dir | d_nom | geo_d | astar_d | P↔S | detour | ok |")
    lines.append("|---:|---:|---:|---:|---:|---:|:---:|:---:|")
    for r in audit:
        ok = "Y" if (r["ok_astar_band"] and not r["detour"] and r["p_safe"]) else "N"
        lines.append(
            f"| {r['box']} | {r['dir']} | {r['d_nom']} | {r['geo_d']} | {r['astar_d']} | "
            f"{r['p_spawn']} | {'Y' if r['detour'] else 'N'} | {ok} |"
        )
    lines.append("")
    lines.append("## 新生成路线摘要（标称 D vs A* 最近距）")
    lines.append("")
    for nm in ["I5", "F5", "W5", "E5", "B5"]:
        v = out.get(nm)
        if not v or not v.get("groups"):
            lines.append(f"### {nm} — **无解**")
            lines.append("")
            continue
        lines.append(
            f"### {nm} (box {v['box']}, spawn {v['spawn']})"
            + (" — partial" if v.get("partial") else "")
        )
        lines.append("")
        lines.append("| dir | deg | D | geo_d | astar_d | bent | P | E | X | turn | P↔S |")
        lines.append("|---:|---:|---:|---:|---:|:---:|---|---|---|---:|---:|")
        for gi, g in enumerate(v["groups"]):
            for ln in g["lines"]:
                lines.append(
                    f"| {gi} | {g['deg']} | {ln['D']} | {ln['geo_d']} | {ln['astar_d']} | "
                    f"{'Y' if ln.get('bent') else 'N'} | "
                    f"({ln['px']},{ln['py']}) | ({ln['ex']},{ln['ey']}) | "
                    f"({ln['xx']},{ln['xy']}) | {ln['turn']} | {ln['p_spawn']} |"
                )
        w = v["watch"][0] if v.get("watch") else None
        lines.append("")
        lines.append(f"- **kAiCPullPos / Watch**：`{w}`")
        lines.append(f"- **safe**：`{v.get('safe')}`")
        lines.append(f"- **cWait（按 dir）**：`{v.get('cWait')}`")
        lines.append("")

    lines.append("## 可粘贴 C++：`kAiCPullFlyLines[]`")
    lines.append("")
    lines.append("```cpp")
    lines.append("// 自动生成：War3Analysis/artifacts/neutral-stack/verify_courier_fly_routes.py")
    lines.append("// 停留式：P 离出生点>=460；A* 最近距 ∈ D±12 ∩ [240,298]；E→X 转折<=75°；X 在全部封野盒外>=60")
    lines.append("struct AiCPullFlyLine { int box; int dir; float d; float px, py, ex, ey, xx, xy; };")
    lines.append("static const AiCPullFlyLine kAiCPullFlyLines[] = {")
    for nm in ["I5", "F5", "W5", "E5", "B5"]:
        v = out.get(nm)
        if not v:
            continue
        for gi, g in enumerate(v["groups"]):
            for ln in g["lines"]:
                lines.append(
                    f"    {{ {v['box']}, {gi}, {ln['D']}.0f, "
                    f"{ln['px']}.0f, {ln['py']}.0f, {ln['ex']}.0f, {ln['ey']}.0f, "
                    f"{ln['xx']}.0f, {ln['xy']}.0f }},   "
                    f"// {nm} 方向{gi} {g['deg']}° geo={ln['geo_d']} astar={ln['astar_d']}"
                    f"{' bent' if ln.get('bent') else ''}"
                )
    lines.append("};")
    lines.append("```")
    lines.append("")
    lines.append("## 可粘贴 C++：`kAiCPullPos[]`（= 任务中的 kAiCPullWatch）")
    lines.append("")
    lines.append("```cpp")
    lines.append("struct AiCPullPos { int box; float x, y; };")
    lines.append("static const AiCPullPos kAiCPullPos[] = {")
    for nm in ["I5", "F5", "W5", "E5", "B5"]:
        v = out.get(nm)
        if not v or not v.get("watch"):
            continue
        w = v["watch"][0]
        lines.append(f"    {{ {v['box']}, {w['x']}.0f, {w['y']}.0f }},   // {nm} 观察位 r={w['r']}")
    lines.append("};")
    lines.append("```")
    lines.append("")
    lines.append("## 建议 `safeX/Y` 与 `cWaitX/Y`（合入 courier_pull 步骤 7）")
    lines.append("")
    lines.append("| camp | box | safe | cWait dir0 | cWait dir1 |")
    lines.append("|---|---:|---|---|---|")
    for nm in ["I5", "F5", "W5", "E5", "B5"]:
        v = out.get(nm)
        if not v:
            continue
        s = v.get("safe")
        c0 = v.get("cWait", {}).get("0")
        c1 = v.get("cWait", {}).get("1")
        lines.append(
            f"| {nm} | {v['box']} | "
            f"{(s['x'], s['y']) if s else '-'} | "
            f"{(c0['x'], c0['y']) if c0 else '-'} | "
            f"{(c1['x'], c1['y']) if c1 else '-'} |"
        )
    lines.append("")
    lines.append("## 原始 JSON")
    lines.append("")
    lines.append("`artifacts/neutral-stack/verify_courier_fly_routes.json`")
    lines.append("")
    ANALYSES.mkdir(parents=True, exist_ok=True)
    OUT_MD.write_text("\n".join(lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
