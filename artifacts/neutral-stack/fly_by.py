r"""DotA 6.83d 小鸡「路过式」拉野路线（离线，2026-11-29 Claude，给 -cpull 用）。

背景：地面小鸡（75 血、移速 350、转身 0.5）迎面走进野点再掉头，转身 0.3s + 下令延迟会被近战追上打死
（2026-11-29 实测 I5 熊怪 75→32→死）。改成「路过」：擦过野怪 ~290（索敌 300）不掉头继续走。
追击仿真（小鸡 350 vs 野怪 320~350、纯追击）：擦过 290 时野怪最近只到 112~191（近战射程 ~100）。

近卫野区树密，整条直线穿过去的路几乎没有（只有 B5 开阔）。所以只要求擦过点前后各 ≥ 300 是直的（这段不能转弯），
之后用寻路走到出口 X（路上离出生点不再变近 —— 不往回绕）。

每个近卫野点输出若干「方向组」（方向 φ / 擦过侧），每组含一串平行线（擦过出生点的垂距 D 每 10 码），
运行时 hook 按英雄看得见的野怪位置挑一条：离最近那只野怪 ~290。
另给每个野点一个英雄「看野点」站位：盒外、离出生点 700~1500、视线能看到出生点、离路过路线 ≥ 450。

    python -I fly_by.py      # 输出 fly_by.json 与 C++ 表 fly_by_table.inc
"""
import heapq
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'stealth-rune-route'))
sys.path.insert(0, str(HERE))
from analyze_stealth_routes import DotaMap  # noqa: E402
from camp_openings import CAMPS  # noqa: E402
from camp_routes import make_clear, box_gap, other_gap  # noqa: E402

SENTINEL = {3: 'I5', 6: 'B5', 8: 'E5', 10: 'F5', 12: 'W5'}
NAMES = ['Q4', 'U4', 'I5', 'O5', 'A5', 'B5', 'C5', 'E5', 'D5', 'F5', 'Z5', 'W5']
STRAIGHT = 300.0      # 擦过点前后各要直的长度
D_LIST = list(range(260, 420, 10))
EXIT_PATH_MAX = 1400.0


def seg_clear(m, clear, ax, ay, bx, by, step=16.0):
    d = math.hypot(bx - ax, by - ay)
    n = max(1, int(math.ceil(d / step)))
    for k in range(n + 1):
        t = k / n
        gx, gy = m.world_to_cell(ax + (bx - ax) * t, ay + (by - ay) * t)
        if not (0 <= gx < m.pw and 0 <= gy < m.ph) or not clear[gy * m.pw + gx]:
            return False
    return True


def seg_point_dist(px, py, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    l2 = vx * vx + vy * vy
    t = 0.0 if l2 == 0 else max(0.0, min(1.0, ((px - ax) * vx + (py - ay) * vy) / l2))
    return math.hypot(px - (ax + vx * t), py - (ay + vy * t))


def exit_path(m, clear, cid, box, spawn, start, min_spawn_d):
    """从 start 出发 BFS，找最近的出口格（离自己盒 ≥ 250、别的盒 ≥ 300），路上每格离出生点 ≥ min_spawn_d（不往回绕）。返回出口点"""
    sx, sy = m.world_to_cell(*start)
    if not clear[sy * m.pw + sx]:
        return None
    dist = {(sx, sy): 0.0}
    pq = [(0.0, sx, sy)]
    steps = [(1, 0, 32.0), (-1, 0, 32.0), (0, 1, 32.0), (0, -1, 32.0),
             (1, 1, 45.25), (1, -1, 45.25), (-1, 1, 45.25), (-1, -1, 45.25)]
    while pq:
        d, x, y = heapq.heappop(pq)
        if d > dist.get((x, y), 1e18) or d > EXIT_PATH_MAX:
            continue
        wx, wy = m.cell_to_world(x, y)
        if box_gap(box, wx, wy) >= 250.0 and other_gap(cid, wx, wy) >= 300.0:
            return (round(wx), round(wy), round(d))
        for dx, dy, c in steps:
            nx, ny = x + dx, y + dy
            if not (0 <= nx < m.pw and 0 <= ny < m.ph) or not clear[ny * m.pw + nx]:
                continue
            if dx and dy and not (clear[y * m.pw + nx] and clear[ny * m.pw + x]):
                continue
            nwx, nwy = m.cell_to_world(nx, ny)
            if math.hypot(nwx - spawn[0], nwy - spawn[1]) < min_spawn_d:
                continue
            if other_gap(cid, nwx, nwy) < 150.0:
                continue
            nd = d + c
            if nd < dist.get((nx, ny), 1e18):
                dist[(nx, ny)] = nd
                heapq.heappush(pq, (nd, nx, ny))
    return None


def main():
    m = DotaMap()
    clear = make_clear(m)
    out = {}
    for cid, name, box, spawn in CAMPS:
        if cid not in SENTINEL:
            continue
        sx, sy = spawn
        groups = {}
        for deg in range(0, 360, 5):
            ux, uy = math.cos(math.radians(deg)), math.sin(math.radians(deg))
            for side in (1, -1):
                nx, ny = -uy * side, ux * side
                for D in D_LIST:
                    fx, fy = sx + nx * D, sy + ny * D
                    px, py = fx - ux * STRAIGHT, fy - uy * STRAIGHT
                    ex, ey = fx + ux * STRAIGHT, fy + uy * STRAIGHT
                    if not seg_clear(m, clear, px, py, ex, ey):
                        continue
                    if other_gap(cid, px, py) < 300.0:
                        continue
                    X = exit_path(m, clear, cid, box, spawn, (ex, ey), D - 20.0)
                    if not X:
                        continue
                    groups.setdefault((deg, side), []).append({'D': D, 'px': round(px), 'py': round(py),
                                                               'ex': round(ex), 'ey': round(ey),
                                                               'xx': X[0], 'xy': X[1], 'xpath': X[2]})
        # 一组要覆盖 >= 4 个 D（能按野怪位置挑），按覆盖数、出口路程排序；方向差 < 30° 的只要一个
        ranked = sorted(((k, v) for k, v in groups.items() if len(v) >= 4),
                        key=lambda kv: (-len(kv[1]), sum(x['xpath'] for x in kv[1]) / len(kv[1])))
        chosen = []
        for (deg, side), g in ranked:
            if any(abs(((deg - c[0][0]) + 180) % 360 - 180) < 30 for c in chosen):
                continue
            chosen.append(((deg, side), sorted(g, key=lambda x: x['D'])))
            if len(chosen) >= 2:
                break
        # 英雄看野点站位：离路过路线（P→E 直线 + E→X 直线近似）≥ 450
        watch = []
        for r in range(700, 1550, 50):
            for adeg in range(0, 360, 10):
                ox, oy = sx + math.cos(math.radians(adeg)) * r, sy + math.sin(math.radians(adeg)) * r
                if not m.is_walkable(ox, oy, hero_margin=True):
                    continue
                if box_gap(box, ox, oy) < 60.0 or other_gap(cid, ox, oy) < 300.0:
                    continue
                if not m.has_los(ox, oy, sx, sy, 1800.0)[0]:
                    continue
                if all(min(seg_point_dist(ox, oy, ln['px'], ln['py'], ln['ex'], ln['ey']),
                           seg_point_dist(ox, oy, ln['ex'], ln['ey'], ln['xx'], ln['xy'])) >= 450.0
                       for _k, g in chosen for ln in g):
                    watch.append({'x': round(ox), 'y': round(oy), 'r': r})
        watch.sort(key=lambda w: w['r'])
        out[SENTINEL[cid]] = {'cid': cid, 'spawn': spawn, 'box': box,
                              'groups': [{'deg': k[0], 'side': k[1], 'lines': g} for k, g in chosen],
                              'watch': watch[:5]}
        print(f"{SENTINEL[cid]}: 方向组 {len(chosen)}："
              + "; ".join(f"{k[0]}°/{'+' if k[1] > 0 else '-'} D {g[0]['D']}~{g[-1]['D']}（{len(g)} 条，出口路程 ~{g[0]['xpath']}）" for k, g in chosen)
              + f" | 看野点站位 {len(watch)} 个，最近 {watch[0] if watch else '-'}")
    (HERE / 'fly_by.json').write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding='utf-8')
    rows, wrows = [], []
    for nm in NAMES:
        v = out.get(nm)
        if not v:
            continue
        for gi, g in enumerate(v['groups']):
            for ln in g['lines']:
                rows.append(f"    {{ {NAMES.index(nm)}, {gi}, {ln['D']}.0f, {ln['px']}.0f, {ln['py']}.0f, {ln['ex']}.0f, {ln['ey']}.0f, {ln['xx']}.0f, {ln['xy']}.0f }},   // {nm} 方向{gi} {g['deg']}°")
        if v['watch']:
            w = v['watch'][0]
            wrows.append(f"    {{ {NAMES.index(nm)}, {w['x']}.0f, {w['y']}.0f }},   // {nm} 观察位置 离出生点 {w['r']}")
    inc = ("// 自动生成：War3Analysis/artifacts/neutral-stack/fly_by.py（小鸡路过式拉野路线 + 英雄看野点站位），不要手改\n"
           "// P = 直线段起点（擦过点前 300），E = 直线段终点（擦过点后 300），X = 寻路出口（离自己盒 >= 250、别的盒 >= 300，路上不往回绕）\n"
           "struct AiCPullFlyLine { int box; int dir; float d; float px, py, ex, ey, xx, xy; };\n"
           "static const AiCPullFlyLine kAiCPullFlyLines[] = {\n" + "\n".join(rows) + "\n};\n"
           "struct AiCPullPos { int box; float x, y; };\n"
           "static const AiCPullPos kAiCPullPos[] = {\n" + "\n".join(wrows) + "\n};\n")
    (HERE / 'fly_by_table.inc').write_text(inc, encoding='utf-8')
    print(f"写出 fly_by.json / fly_by_table.inc：路线 {len(rows)} 条，看野点站位 {len(wrows)} 个")


if __name__ == '__main__':
    main()
