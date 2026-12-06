# Task: find and classify the Axe jungle AI's idle time before 10:00 (closing the Blink gold gap)

- **Assigned to:** Grok
- **Created by:** Claude (Opus), 2026-12-05
- **Priority:** high (the goal is Blink before 10:00; Blink costs **2250** in this map. The best recent games have 2100 / 2157 gold at 10:00, 100~150 short. That's 3~6 s of jungling, so cutting idle time is the most direct route)
- **Red lines (must follow):**
  - **Do not** modify code under `D:\Qt\workspace\War3Launcher\` (Claude is changing and testing). Write fixes as **patch proposals** in the report (code snippet + file + line + reason).
  - **Do not** start, restart or kill `war3.exe` / `War3Launcher.exe` / `War3Bot.exe` / bnetd (Claude is running Axe test games).
  - Write scripts and the report to `D:\Qt\workspace\War3Analysis\` (scripts in `War3Analysis\scripts\`).
  - The AI may only use information visible to the player (`.agents/rules` and the user's rules: judging enemies by invisible units counts as cheating).

## Data

- Recordings: `C:\War3Run\War3Launcher\records\jungle\Opgh\20261205-*.csv` (CSV v2).
  - Recommended: the 20 games from `20261205-083517.csv` onwards (Gemini's current strategy version, games end around 10:20).
  - Exclude games with abnormal recordings (`20261205-121424`, `122111`, and those shorter than 400 s).
- CSV format:
  - `trace,t,clock,x,y,lifeRatio,mana,level,gold,neutrals(camp:type:life:maxLife:x:y;...),aiState` (about every 0.3 s; neutrals are visible units only)
  - `event,t,clock,tag,detail` (tag = log / STATE / HERO_DIE / COURIER_DIE / TRANQ_BROKEN ...; detail is the AI log text)
  - `courier,...` courier rows
  - aiState looks like `a0:ph2:pull0:dual0:hold0:rest0:cut0:tGnd0` (a = area 0=E5+B5 / 1=P25(F5+W5) / 2=I5, ph = phase, pull = pull step, dual = double pull, hold, rest = resting, cut = tree cutting, tGnd = Tranquil Boots on the ground)
- Logic source (read-only): `D:\Qt\workspace\War3Launcher\hooker\war3hook_ai_jungle_axe.inl`, mainly:
  - `aiAxePickArea` (around line 611, area switching)
  - the area-switch block (search for `换区：%ls`)
  - `区空不发呆` (around line 5465)
  - the resting / HP floor (search for `血线` and `回血：血`)
  - `saveHomeB5` (keeping B5 alive for the :50 pull)
  - `aiAxeAreaAllowed`
- Existing helper scripts (can be reused): `C:\Users\ADMINI~2\AppData\Local\Temp\claude\s\740673440837\scratchpad\eff.py` (level / camps cleared / gold at 6:00 and 9:00) and `pause.py` (pause time by reason; known inaccurate: some pauses have no matching "恢复打野" line).

## What to find

1. **Idle-segment statistics:** for each game, list the segments before 10:00 where the hero **moves < 50 in ≥ 3 s and no visible creep is within 650** (not fighting).
   - Each segment: start and end clock, position, HP, level, aiState, the event/log lines just before and after, and the area's camp alive status at that moment.
2. **Classify them by cause, with total seconds per class (averaged per game), sorted.** Known examples:
   - `154257` 4:40~5:00: waits for the E5+B5 respawn at (2993,-4835) ("右下双野没有野怪，在站位等 :00 刷新");
   - `154257` 5:13~5:25: E5+B5 cleared (HP 64%, level 5, has Tranquil Boots) but stands 12 s before "换区 → P25" (which condition in `aiAxePickArea` blocked it: `p25MaxSec`, `p25Stacks < 2`, `healthy`, `aiAxeAreaAllowed(1)`?);
   - `154257` 6:28~6:37: stands at (2949,-4982) again for about 8 s;
   - HP floor / resting / waiting for the salve effect / waiting for the courier's salve / walking to pick up Tranquil Boots, etc.
   For every class, find **the code branch that produces it** (`file:line`, reasoned against the conditions in the source; if you can't be sure, say so).
3. **Fix proposal:** for the top 3 idle classes give a minimal patch, plus an estimate of the seconds saved and gold gained per game (use the actual gold per second in the recordings).
   - Constraints:
     - don't break "**every :51 must pull**";
     - don't break "**pull at :51 and lead the creeps far (about :56.5)**";
     - don't break "**no going into a stacked big camp below 40% HP, no engaging below 20% HP (with hysteresis)**";
     - **no idling: when an area is cleared and a camp is alive, go and fight it** (the user's rule).
4. **(Optional)** Gold-curve comparison: average gold at 6:00 / 8:00 / 10:00 for the 5 best and 5 worst games, and the decisions where they diverge.

## Deliverables

1. Report: `D:\Qt\workspace\War3Analysis\analyses\axe-idle-time-before-10min.md` (note model / purpose / time at the top; evidence includes recording file + clock + `file:line`).
2. Script: `D:\Qt\workspace\War3Analysis\scripts\axe_idle_segments.py` (input CSV paths, output an idle-segment table).
3. When done, append "Status: done" plus a 3-line summary of conclusions to the end of this file.

---

## Status: done

1. 20 局（083517 起）10:00 前局均发呆 **83s**；Top3=`wait_respawn` 39s / `rest_heal` 22s / `hpfloor_rest` 15s（明细 `artifacts/axe_idle_segments_table.csv`）。
2. 主因是区空后 `aiAxePickArea`/`aiAxeAreaAllowed` 门禁失败落入 `:5475` 站桩等刷新；回血与血线门槛站桩次之（`inl:5462-5477` / `4920-4954` / `4884-4917`）。
3. 提案 A/B/C 合计约可挖 **22–38s (~77–133 金)**，量级能补最好局差的 100~150 金；报告 `analyses/axe-idle-time-before-10min.md`，脚本 `scripts/axe_idle_segments.py`。
