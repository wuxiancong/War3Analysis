# Task: what affects the trigger rate of Axe's third skill, Counter Helix? Is it "the more units attacking, the more often it triggers", and what is the mechanism?

- **Assigned to:** Grok
- **Created by:** Claude (Opus), 2026-12-05
- **Priority:** medium-high (the jungle AI's double pulls, stacking, the P25 narrow gap and "hold" all rely on Counter Helix for AOE clearing; once the mechanism is clear, the AI can choose better how many creeps to stack and how long to hold)
- **Red lines (must follow):**
  - **Do not** modify code under `D:\Qt\workspace\War3Launcher\` (Claude is changing and testing). Write suggestions as **patch proposals** in the report.
  - **Do not** start, restart or kill `war3.exe` / `War3Launcher.exe` / `War3Bot.exe` / bnetd (Claude is running Axe test games).
  - Write scripts and the report to `D:\Qt\workspace\War3Analysis\` (scripts in `War3Analysis\scripts\`). For `game.dll` reverse engineering follow `.agents/rules/war3-gamedll-all-versions.md` (cover every version under `War3Launcher/versions` and list each version's RVA).

## Questions to answer

1. **Trigger mechanism (map side):** how DotA 6.83d (the Chinese version) implements Counter Helix:
   - Is it the object-editor native passive (an evasion-like / `Bash`-like ability with a chance field), or a JASS trigger (`EVENT_PLAYER_UNIT_ATTACKED` / damage event + `GetRandomInt` / `GetRandomReal`)?
   - **What the trigger condition is:** being attacked (the attack-start event, `EVENT_UNIT_ATTACKED`) or taking damage (`EVENT_UNIT_DAMAGED`)? Do ranged attacks / spells / missiles count? Does it trigger when an attack misses or is dodged?
   - **The chance value** for each level (Lv1~Lv4), the damage, the radius, and whether there is a cooldown or internal lock (e.g. "can't trigger again within 0.x s", "only once per spin animation").
   - **Is it a pseudo-random distribution (PRD)?** If the map implements PRD itself, give the C constant and the counter variable; if it's a native chance field, explain how the War3 engine (`game.dll`) rolls (pure random or PRD).
2. **Relation to the number of attackers:** if each attack rolls independently, the expected triggers per second ≈ Σ(each attacker's attack rate) × p. Verify:
   - Is "more units attacking → more triggers" true? Is there an upper limit (the cooldown / animation lock above)?
   - Do these affect the trigger count per second: attacker attack speed (wolves vs centaurs vs ranged trolls), Axe's own attacks (does attacking someone else count?), and whether Axe is moving / holding?
   - Did 6.83d change anything (compare with the changelog / older map versions if any).
3. **Live-data validation (optional, recommended):**
   - Recordings: `C:\War3Run\War3Launcher\records\jungle\Opgh\20261205-*.csv` (trace rows: `trace,t,clock,x,y,lifeRatio,mana,level,gold,neutrals(camp:type:life:maxLife:x:y;...),aiState`).
   - With 1/2/3/4+ creeps next to Axe (e.g. within 200), count the frequency of "simultaneous drop in visible creep HP" (Counter Helix AOE damage hits several creeps at once), and compare against the theoretical value.
   - If the recordings aren't precise enough, write a reproduction plan (map test / commands) and Claude will run it after the tests.
4. **Advice for the jungle AI:**
   - Given the mechanism, how many creeps to stack / gather to be most efficient (a balance of clear speed vs damage taken).
   - Is it worth "letting more creeps hit Axe" in the hold logic? Does Berserker's Call (Q, which forces creeps to attack) raise Counter Helix triggers?
   - Point to the relevant branches in `war3hook_ai_jungle_axe.inl` (search `hold`, `反击螺旋`, `开吼`, `双野同打`), file:line, and give patch proposals.

## Material

- DotA 6.83d map script: `D:\Qt\workspace\War3Script\war3map.j` (also `war3map_1.j` ~ `war3map_7.j` in the same folder; check the README for how they're split).
  - Search for: Axe's unit ID `Opgh`, Counter Helix's ability ID (look it up from the hero's skill list), `Helix`, `反击螺旋`, `EVENT_UNIT_ATTACKED`, `EVENT_PLAYER_UNIT_ATTACKED`, `GetRandomInt`.
- MPQ unpacking: `D:\Mpqeditor\Win32` (to see the object-editor data `war3map.w3a` / `Units\AbilityData.slk` for the ability fields).
- Reverse-engineering tools and paths: `.agents/rules/war3-reverse-toolkit.md`.

## Deliverables

1. Report: `D:\Qt\workspace\War3Analysis\analyses\axe-counter-helix-trigger-mechanism.md` (note model / purpose / time at the top; evidence includes `war3map.j` line numbers / ability fields / game.dll RVA).
2. Scripts (if you do the data validation): `D:\Qt\workspace\War3Analysis\scripts\axe_helix_stats.py`.
3. When done, append "Status: done" plus a 3-line summary of conclusions to the end of this file.

---

## Status: done

1. 6.83d 螺旋是 JASS：`EVENT_PLAYER_UNIT_ATTACKED` + PRD（C=5.570→期望 **20%**）+ ICD **0.45~0.30s** + 半径代码 **300**（说明 275）+ 伤害 `35×lv+65`；斧王自己攻击不触发。
2. 「怪越多越易触发」成立且野怪密度下几乎线性（远未顶 ICD）；开吼通过强制攻击抬高 ATTACKED 次数；双野 hold 同时抬高触发率与 AOE 目标数。
3. 报告 `analyses/axe-counter-helix-trigger-mechanism.md`；脚本 `scripts/axe_helix_stats.py`；建议把 AI `:496` 的 17% 改成 20%（仅提案，未改 hooker）。
