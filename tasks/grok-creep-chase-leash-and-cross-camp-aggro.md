# Task: reverse-engineer the map script to explain (1) why neutral creeps chase the hero and never return to their camp, and (2) why jungling at E5 draws aggro from the I5 creeps

- **Assigned to:** Grok
- **Created by:** Claude (Opus), 2026-12-05 (user request)
- **Priority:** high (both directly affect the Axe jungle AI: stacks failing / the hero being chased down to low HP and running all over the map / jungling E5 and I5 at the same time and taking damage from both)
- **Red lines (must follow):**
  - **Do not** modify code under `D:\Qt\workspace\War3Launcher\` (Claude is changing and testing). Write fixes as **patch proposals** in the report.
  - **Do not** start, restart or kill `war3.exe` / `War3Launcher.exe` / `War3Bot.exe` / bnetd (Claude is running Axe test games).
  - Write scripts and the report to `D:\Qt\workspace\War3Analysis\` (scripts in `War3Analysis\scripts\`). If you reverse-engineer `game.dll` (e.g. the engine's creep return / leash logic), follow `.agents/rules/war3-gamedll-all-versions.md`: cover every version under `War3Launcher/versions` and list each version's RVA.
  - The AI may only use information visible to the player; when the report gives rules for "how to tell a creep is chasing", base them on visible units.

## Question 1: creeps chase the hero and never go back to their camp

Symptoms (the user observed it; Axe recordings show it too):
- After a creep is hit / pulled, it chases the hero far away (sometimes 1600+ units, all the way toward base), without the usual "chase a while, then return to camp".
- When the hero retreats at low HP it often gets chased down (e.g. `20261205-174145.csv` 7:44~7:47: "血 12% 被野怪追着打 2.9s，往己方家里跑 (1300,-6300)").
- Pull-to-stack sometimes fails because creeps return to the box early; other times they don't return at all.

What to find:
1. **The engine's native rules:** WC3 neutral creep (Neutral Hostile) leash / return logic: the guard distance (`Guard Return Distance` / `Guard Return Time` / `Guard Distance`, gameplay constants in `war3mapMisc.txt` / `MiscData.slk` / the map's `war3map.w3u` / `war3mapMisc.txt` overrides), the actual values in DotA 6.83d, and the conditions for returning (distance from the camp point, time since last hit, whether being attacked resets the timer, whether **taking damage / the hero attacking back / spell damage / Battle Hunger (a DoT)** keeps refreshing the chase).
2. **Map-script interference:** `D:\Qt\workspace\War3Script\war3map.j` (single-line minified script, plus `war3map_1.j` ~ `war3map_7.j`; check the README for how they're split). Search for:
   - triggers that issue orders to neutral units (`Player(PLAYER_NEUTRAL_AGGRESSIVE)` / `Player(12)`, `IssuePointOrder` / `IssueTargetOrder` / `"attack"` / `"move"` on creeps),
   - `SetUnitCreepGuard` / `RemoveGuardPosition` / `RecycleGuardPosition` / `SetUnitAcquireRange` / `SetUnitUseFood`, etc. that change guard behaviour,
   - creep-related systems (stack detection, creep "return home" logic, neutral AI timers).
   List the function names, line / offset positions and the effect.
3. **How Axe's own skills affect it:**
   - **Battle Hunger** (W, DoT + slow): does the damage-over-time keep the creep in combat / keep it from leashing?
   - **Berserker's Call** (Q, taunt): what happens after the forced attack ends?
   - **Counter Helix** (AOE): does it pull in creeps that weren't involved?
   Verify each with the scripts / ability data.
4. **The conditions under which they "never go back":** summarize when a creep is guaranteed to give up chasing and return (distance? time? the hero standing still out of range?), and which actions by the hero keep it chasing (moving / attacking back / DoT).

## Question 2: why does jungling at E5 draw aggro from the I5 creeps?

- Camp coordinates (Sentinel bottom right): E5 spawn ≈ (3072,-3712), B5 ≈ (2960,-5008), I5 ≈ (1584,-3984). The E5 to I5 distance is about 1500.
- Find:
  1. **Neutral creep "call for help":** WC3 creeps have an engine-level "an ally being attacked calls nearby allies" rule (`Call For Help` radius, `CallForHelp` / `Creep Call For Help` gameplay constant). The 6.83d value, and whether it is shared **across camps** (all Neutral Hostile are the same player, so attacking E5 can wake I5 creeps).
  2. **Acquisition range:** each camp's creep `acquire` range (unit data `acquire`) plus day/night vision; whether some I5 creeps (e.g. ranged / Satyr / Centaur) have a large acquisition range.
  3. **Counter Helix / Berserker's Call radius** (Call is 300 in the code; Helix 300) and whether it hits I5 creeps when fighting near the E5-side edge.
  4. **Map triggers:** does any trigger make nearby neutrals attack the attacker when a neutral is attacked?
  5. **Live evidence:** in recordings `C:\War3Run\War3Launcher\records\jungle\Opgh\20261205-*.csv` (trace row neutrals field `camp:type:life:maxLife:x:y`, camp index `2` is I5's), find the moments when the hero is fighting at E5 (a0) and I5 creeps (camp 2) leave their spawn (displacement > 150) and move toward the hero; record the clock, hero position, distance to the I5 spawn, and what happened just before (Helix / Call / Battle Hunger / which creep the hero was attacking).
- Give the safe radius for "jungling at E5 without waking I5" (where the hero should stand, which side to fight from), and patch proposals (e.g. fixed fighting positions / meeting point in `war3hook_ai_jungle_axe.inl`, coordinates for the double-pull meeting point (3020,-4??)).

## Deliverables

1. Report: `D:\Qt\workspace\War3Analysis\analyses\creep-chase-leash-and-cross-camp-aggro.md` (note model / purpose / time at the top; evidence includes `war3map.j` offsets / function names, gameplay constant values, recording file + clock).
2. Scripts (if you do the recording statistics): `D:\Qt\workspace\War3Analysis\scripts\creep_chase_stats.py`.
3. When done, append "Status: done" plus a 3-line summary of conclusions to the end of this file.
