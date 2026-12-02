# -*- coding: utf-8 -*-
"""Parse last N axe jungle games from AiUnit.log for blink bottleneck audit."""
from __future__ import annotations

import re
from pathlib import Path

LOG = Path(r"C:\War3Run\War3Launcher\logs\AiUnit.log")
text = LOG.read_text(encoding="utf-8", errors="replace").splitlines()

start_re = re.compile(r"\[打野策略\].*斧王打野开始")
clock_re = re.compile(r"(\d+):(\d{2})")
gold_re = re.compile(r"金币\s*(\d+)")
clear_re = re.compile(r"清完野点")
i5fail_re = re.compile(r"看符前拉 I5 没拉到|I5 没拉到仇恨")
i5ok_re = re.compile(r"看符前拉 I5 成功")
i5start_re = re.compile(r"去看符前先拉一波 I5")
blink_re = re.compile(r"跳刀|科勒")
ten_re = re.compile(r"10:00.*还没出跳刀|10:00.*跳刀|出跳刀")
boot_re = re.compile(r"速度之鞋|静谧之鞋|借给小鸡|还给斧王")
buy_re = re.compile(r"远程买|出门装|买 ")

# Find game starts
starts = [i for i, ln in enumerate(text) if start_re.search(ln)]
print(f"total axe starts in log: {len(starts)}")
# last 3 complete-ish games
games = starts[-4:] if len(starts) >= 4 else starts
for gi, s in enumerate(games):
    e = starts[starts.index(s) + 1] if starts.index(s) + 1 < len(starts) else len(text)
    chunk = text[s:e]
    print("\n" + "=" * 72)
    print(f"GAME@{s} wall={chunk[0][:20] if chunk else '?'}")
    # extract in-game events with clock if present in message
    clears = []
    golds = []
    i5 = []
    boots = []
    ten = []
    blink = []
    for ln in chunk:
        if clear_re.search(ln) and gold_re.search(ln):
            g = int(gold_re.search(ln).group(1))
            # try find game clock in nearby style "N:MM" in line after emoji parts
            m = re.search(r"第\s*(\d+)\s*个", ln)
            n = int(m.group(1)) if m else -1
            clears.append((ln[1:12], n, g, ln[-80:]))
            golds.append(g)
        if i5fail_re.search(ln) or i5ok_re.search(ln) or i5start_re.search(ln):
            i5.append(ln.strip()[:160])
        if boot_re.search(ln) and ("远程买" in ln or "借" in ln or "还" in ln or "合成" in ln or "拿到" in ln or "任务" in ln or "小鸡" in ln):
            if any(k in ln for k in ("远程买", "借给", "还给", "静谧", "速度之鞋")):
                boots.append(ln.strip()[:160])
        if "10:00" in ln and ("跳刀" in ln or "金币" in ln):
            ten.append(ln.strip()[:180])
        if "跳刀" in ln and ("买" in ln or "出" in ln or "✅" in ln or "到手" in ln):
            blink.append(ln.strip()[:160])
    print(f"clears={len(clears)} last_gold_in_clear={golds[-1] if golds else None}")
    print("--- 10:00 / blink ---")
    for x in ten[-5:] + blink[-5:]:
        print(x)
    print("--- I5 pre-rune ---")
    for x in i5:
        print(x)
    print("--- boots timeline (sample) ---")
    for x in boots[:25]:
        print(x)
    print("--- clears gold path ---")
    for c in clears:
        print(f"  wall {c[0]} camp#{c[1]} gold={c[2]}")
