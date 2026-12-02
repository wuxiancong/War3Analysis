# -*- coding: utf-8 -*-
from pathlib import Path

path = Path(r"D:\Qt\workspace\War3Analysis\artifacts\neutral-stack\Units_UnitWeapons.slk")
lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
ids = ["ndtw", "ndtr", "ngns", "nsat", "nftb", "nftt", "nmrr", "nnwg"]
for uid in ids:
    key = f'K"{uid}"'
    for i, ln in enumerate(lines):
        if key in ln:
            print("=" * 40, uid, "line", i + 1)
            for j in range(i, min(i + 35, len(lines))):
                print(lines[j])
            break

# armor formula
for armor in (0, 4):
    red = (0.06 * armor) / (1 + 0.06 * armor) if armor > 0 else 0
    print(f"armor {armor}: reduction {red*100:.2f}% taken={100-red*100:.2f}%")

# courier depart times for F5/I5
import math
camps = {
    "F5": dict(wait=(240, -3152), edge=(-656, -3360), camp=(-416, -3584)),
    "I5": dict(wait=(1008, -4432), edge=(1808, -4176), camp=(1584, -3984)),
}
for name, c in camps.items():
    d = math.hypot(c["wait"][0] - c["edge"][0], c["wait"][1] - c["edge"][1])
    for spd, label in ((350, "bare"), (400, "boots"), (440, "tranq")):
        t = d / spd
        depart = max(47.5, 53.2 - t)
        print(f"{name} {label}: wait->edge {d:.0f}, travel {t:.2f}s, departSec={depart:.2f}")
