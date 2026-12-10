# Task: how much damage does 1 point of armor block? Should Axe buy Ring of Protection → Ring of Regen → Boots?

- **Assigned to:** Grok
- **Created by:** Claude (Opus), 2026-12-05 (user request)
- **Priority:** high (the Axe jungle AI must buy Blink before 10:00. The bottleneck is HP: in many minutes 30~78% of the time goes to resting or waiting for HP. The item order directly decides how much damage the hero takes and how long it rests)
- **Red lines (must follow):**
  - **Do not** modify code under `D:\Qt\workspace\War3Launcher\` (Claude is changing and testing). Write the item-order change as a **patch proposal** in the report.
  - **Do not** start, restart or kill `war3.exe` / `War3Launcher.exe` / `War3Bot.exe` / bnetd (Claude is running Axe test games).
  - Write scripts and the report to `D:\Qt\workspace\War3Analysis\` (scripts in `War3Analysis\scripts\`). If you reverse-engineer `game.dll` (the armor reduction formula / attack type × armor type table), follow `.agents/rules/war3-gamedll-all-versions.md`: cover every version under `War3Launcher/versions` and list each version's RVA.

## Background (current state)

- Starting items: Stout Shield 250 → Quelling Blade 225 → Courier 120 (`kAiAxeOpening`, `hooker/war3hook_ai_jungle_axe.inl:142`).
- The original item order (`kAiAxeLater`, `:149`): Boots 450 → Ring of Protection 200 → Ring of Regen 350 (completes Tranquil Boots) → Blink 2250.
- Claude is currently testing "**Ring of Regen first**": Ring of Regen → Boots → Ring of Protection (`kAiAxeRegenFirst`). In the first game, Tranquil Boots came together at 5:38 (previous order about 6:15).
- The user's proposal: **Ring of Protection (200) first → Ring of Regen (350) → Boots (450)**. Ring of Protection is cheapest and can be bought earliest (about 0:50~1:10).

## Questions to answer

1. **The armor mechanism (map + engine):**
   - The gameplay constant `DefenseArmor` (damage reduction per armor point) in 6.83d: read `war3mapMisc.txt` from the map MPQ (`D:\Mpqeditor\Win32`) and the default `Units\MiscData.txt`. The reduction formula (default `reduction = 0.06×armor / (1 + 0.06×armor)`) and whether the map changed it.
   - Attack type × armor type table (`DamageBonus*`): attack types of the jungle creeps (normal / piercing / magic / siege / chaos) vs **Axe's armor type** (hero armor `Hero`?) — the actual multipliers, and whether the map changed them.
   - Axe's base armor at each level (agility growth), base HP and HP growth (`war3map.w3u` / unit data for `Opgh`).
   - Actual values of Ring of Protection (`I04U`?), Stout Shield (block %/amount, melee only?), Ring of Regen, Tranquil Boots (HP regen, does it stop on taking damage) in 6.83d (ability fields in `war3map.w3a`, item data in `war3map.w31`/`w3t`); verify the item IDs against `kAiAxeLater` / the code.
2. **What +1 armor (and Ring of Protection's +N) is worth:**
   - At Axe level 1~8 (each level's base armor), the **marginal damage reduction %** of +1 armor and the **effective HP** gain (EHP = HP / (1 − reduction)).
   - Damage taken per second by Axe from each common creep camp (E5/B5/I5/F5/W5 creep types: attack, cooldown, attack type, count). Use the per-attack damage after Stout Shield block, and the **damage per second blocked** by Ring of Protection.
   - Compare with **Ring of Regen's HP/s** and **Tranquil Boots' HP/s (only when not in combat?)**: "armor saves X HP/s while fighting" vs "regen gives Y HP/s all the time / while resting"; at which levels / creep counts armor is worth more.
   - Note interactions with Counter Helix (more creeps → more armor value) and Berserker's Call (+armor during the taunt).
3. **Validate against the recordings (recommended):**
   - Recordings `C:\War3Run\War3Launcher\records\jungle\Opgh\20261205-*.csv` (trace rows `trace,t,clock,x,y,lifeRatio,mana,level,gold,neutrals(camp:type:life:maxLife:x:y;...),aiState`).
   - Split by "when the hero has / doesn't have Ring of Protection" (the purchase time comes from events such as "远程购买", "守护指环" log lines). Compute Axe's HP loss per second while fighting (creep within 350) and compare against the theoretical value.
   - Measure each game's total seconds of `rest` / `stand_rest` (aiState `rest1`) before 6:00, against the item purchase times.
4. **Item-order recommendation:**
   - Compare 3 orders: original (Boots → RoP → RoR), Claude's current test (RoR → Boots → RoP), the user's proposal (**RoP → RoR → Boots**).
   - For each, estimate cumulative "damage blocked + HP regenerated" from 1:00~6:00, **resting time saved**, and the cost of moving slower without Boots (walking is 21~31% of the time; boots +speed?), plus the effect on the courier stacking (the code lends boots to the courier for stacking: `bootsLentToCourier`, `kAiAxeCourierStack`).
   - Give the recommended order and the expected gold difference at 10:00.
5. **Patch proposal:** if the recommendation is "RoP → RoR → Boots", write out the required code changes. Note: `laterIdx` is used as a status in many places (`laterIdx==1` = boots bought and delivered/lent to the courier, `laterIdx>=3` = Tranquil complete, `:3674` rebuys RoP). Claude's `kAiAxeRegenFirst` / `earlyRegen` / `regenInStash` show how to "buy an item ahead without breaking laterIdx" (search `kAiAxeRegenFirst`). List file:line.

## Material

- Map script: `D:\Qt\workspace\War3Script\war3map.j` (and `war3map_1.j` ~ `war3map_7.j`, see the README for how they're split).
- MPQ: `D:\Mpqeditor\Win32`; tools and paths: `.agents/rules/war3-reverse-toolkit.md`.
- Related analyses: `War3Analysis/analyses/axe-counter-helix-trigger-mechanism.md`, `axe-idle-time-before-10min.md`.

## Deliverables

1. Report: `D:\Qt\workspace\War3Analysis\analyses\axe-armor-value-and-item-order.md` (note model / purpose / time at the top; evidence includes the constant source file, `war3map.j` line numbers / ability fields, recording file + clock, game.dll RVA if reverse-engineered).
2. Script (if you do the recording statistics): `D:\Qt\workspace\War3Analysis\scripts\axe_armor_damage_stats.py`.
3. When done, append "Status: done" plus a 3-line summary of conclusions to the end of this file.

---

## Status: done

1. **1 armor** uses engine `DefenseArmor=0.06` (map does not override): at Axe Lv1 (~1.8 armor) +1 armor ≈ **+4.64 pp** reduction / **+37.5 EHP**; RoP **+3** ≈ **+112 EHP**, saves **~3–6 HP/s** in camp fights (more than RoR’s +2 while fighting).
2. **Do not** reorder `kAiAxeLater` to RoP→RoR→Boots — boots must stay first for courier 2:51/3:51 stacks; among the three strict orders A ≳ B ≫ C.
3. **Patch proposal:** keep Boots as `laterIdx[0]`, add `earlyProt` (mirror `earlyRegen`) so RoP can be bought at 200g without breaking laterIdx; report `analyses/axe-armor-value-and-item-order.md`, script `scripts/axe_armor_damage_stats.py`.
