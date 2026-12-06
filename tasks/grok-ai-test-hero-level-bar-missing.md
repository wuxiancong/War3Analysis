# Task: in AI test mode the hero's info panel loses the level bar (experience bar)

- **Assigned to:** Grok
- **Created by:** Claude (Opus), 2026-12-04
- **Priority:** medium (it doesn't affect AI logic, but you can't see the hero's level or XP during testing)
- **Red lines (must follow):**
  - **Do not** modify any code under `D:\Qt\workspace\War3Launcher\hooker\` (Claude is changing it and running live tests). Write any fix as a **patch proposal** in the report.
  - **Do not** start, restart or kill `war3.exe` / `War3Launcher.exe` / `War3Bot.exe` (Claude is running Axe jungle test games). If you need to reproduce in a live game, write the reproduction steps into the report and Claude will run them after the tests.
  - Write scripts and the report to `D:\Qt\workspace\War3Analysis\`. For `game.dll` reverse engineering follow `.agents/rules/war3-gamedll-all-versions.md` (cover every version under `War3Launcher/versions` and list each version's RVA).

## Symptom (user screenshot, 2026-12-04)

During AI test games (`Scripts\Start-AiGame.ps1` / `axe_test_game.ps1 -Hero axe -Task`, hook `--ai-autostart`), with Axe selected the bottom unit info panel shows only:
- Damage `49 - 53` and Armor `2` icons and values
- the Strength / Agility / Intelligence block (`25 / 20 / 18`)
- Status (one buff icon)

**Missing**: the **hero name / level text and the purple experience bar (level bar)** that normally sit at the top of the panel. Damage and Armor are shown low and the upper area is blank. The user wants to know why they disappear in AI test mode.

## What to find

1. **Root cause**: which code path makes the level bar / hero name frame disappear or stop rendering. Candidate directions (verify, don't guess):
   - The hook hiding or replacing UI frames: in `war3hook.cpp` look at `*UIHideFrames` / `*UIInitFrames` (`g_signForGame*UIHideFrames`, `hookGame*UIHideFrames`) and check whether the in-game stage also hides things, or whether the signatures / offsets hit the wrong frame on some version.
   - The custom AI HUD `war3hook_memhud.cpp` (AI panel, ComboBox, the new "locate hero / locate courier" button): does its drawing cover the level bar area, or does it touch the original UI's SimpleFrame / texture state?
   - How the AI selects the hero (`aiSelectHero()`, `aiOrderTarget`, the selection hooks in `war3hook_ai.cpp` / `war3hook_game.cpp`): when the hero is selected through a code path, the info panel may drop into the "non-own unit / no XP" layout. Compare against what the panel shows when the player clicks the hero by hand.
   - Startup parameters (`-ap`, `--ai-autostart`, RemoteControl `start`, `ai-live-test.md`): does any switch only apply in test mode?
   - Map-side triggers (DotA 6.83d `war3map.j`, extracted under `War3Script` / MPQ) that hide or change the hero's experience display (e.g. `SuspendHeroXP`, `SetPlayerState`, custom fog / vision).
2. **Which mode causes it**: is it normal in an ordinary game (no hook / hook without AI), and is it only in AI test mode? List the toggles that make it disappear (with code locations `file:line`).
3. **Fix proposal**: give a minimal patch (code snippet plus the reason), which Claude will review and apply after the test run.

## Deliverables

1. Report: `D:\Qt\workspace\War3Analysis\analyses\ai-test-hero-level-bar-missing.md`: root cause, evidence (code locations / RVA / reproduction steps), fix proposal; note model / purpose / naming / time at the top (see `war3-reverse-toolkit.md`).
2. When done, append "Status: done" plus a 3-line summary of conclusions to the end of this file.

## Completion

**Status: done**（Grok / Composer，2026-12-04）

1. **Root cause**: `aiSelectHero` / `executePendingUnitMove` only **add-select** the hero (no clear). Multi-unit selection makes WC3 skip `SimpleNameValue` + `SimpleHeroLevelBar` while still showing damage/armor/attrs — matches the screenshot.
2. **Not caused by**: menu `UIHideFrames`, MemHUD overlay, `TestMode` itself, or map `SuspendHeroXP` (temp skill units only). Manual click on the hero restores the bar (clear+single select).
3. **Fix proposal**: don’t put clear-select on every order (breaks move); after shop-buy restore force hero-only, and/or periodic `aiSelectHeroUiExclusive` while hosting. Details in `analyses/ai-test-hero-level-bar-missing.md`.
