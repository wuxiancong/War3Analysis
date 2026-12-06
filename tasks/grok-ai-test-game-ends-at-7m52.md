# Task: AI test games end on their own at game clock ≈7:52 (12.5 minutes real time)

- **Assigned to:** Grok
- **Created by:** Claude (Opus), 2026-12-05
- **Priority:** high (the test game ends before Blink, so the "Blink before 10:00" goal can't be verified)
- **Red lines (must follow):**
  - **Do not** modify source code under `D:\Qt\workspace\War3Launcher\` or `D:\Qt\workspace\War3Bot\` (Claude is changing and testing). Write fixes as patch proposals in the report.
  - **Do not** start, restart or kill `war3.exe` / `War3Launcher.exe` / `War3Bot.exe` / bnetd (Claude is running Axe jungle tests; bnetd and the Bot run in the user's terminal).
  - Write scripts and the report to `D:\Qt\workspace\War3Analysis\`.

## Symptom

Two consecutive Axe test games (`War3Launcher/scripts/axe_test_game.ps1 -Hero axe -Task -CloseRunning`, Bot started with `--ai-autostart --ai-local`) ended **at almost the same game time**:

| Recording | Game started (match file) | war3 exited | Game clock at exit |
|---|---|---|---|
| `records/jungle/Opgh/20261205-000521.csv` | `War3Bot/data/player_actions/TestUser01/match_20261205_000452_...dat` | 00:16:52 | 472.4 s |
| `records/jungle/Opgh/20261205-002139.csv` | `match_20261205_002103_...dat` | 00:33:35 | 472.1 s |

Evidence (Claude has already checked):
- `C:\War3Run\War3Launcher\logs\War3Hook.log`: the last AI log line was 00:33:31; at 00:33:35.127 "✅ 日志系统已关闭" (the DLL unloaded normally, **not a crash**).
- `C:\War3Run\War3Launcher\logs\War3launcher.log`:
  - 00:33:34.319: `[RoomComponent.qml:onIsInRoomChanged] 后端通知房间状态: 已离开`, then `游戏状态: 已离开`;
  - 00:33:35.4: game not running (`RoomManager.handleWar3ProcessExited`);
  - 00:33:36.8: `检测到网络断开`.
- **The Bot log `D:\var\log\War3Bot\war3bot.log` has not been written since 2026-12-04 23:59**. Is that a midnight rotation / date-switch bug? The Bot's console window is not visible to Claude.
- `D:\War3Server\var\bnetd.log` at 00:33:36 only shows the TestUser01 relogin and nothing about the game ending.
- The waiting script (`waitgame.sh`, only waits for clock >= 665 or war3 exiting) and `axe_test_game.ps1` have no 8-minute / 12-minute limit.

## What to find

1. **Who ended the game**: the Bot (host) quitting / dissolving the game? A timeout in the Launcher's RoomManager? Something triggered by war3/the hook? Use the Bot source (`D:\Qt\workspace\War3Bot\src\*.cpp`: `botmanager.cpp`, `netmanager.cpp`, `aicontrolmanager`, the `--ai-local` path), the Launcher (`War3Launcher/managers/*RoomManager*`, `handleWar3ProcessExited`) and the logs above to give the **trigger code location**.
2. Why it happens at exactly **≈472 s game time / ≈12.5 minutes real time** (some timer constant? AFK / no-actions check? `player_actions` recording size limit? ping / keepalive timeout?).
3. Why the Bot log stopped after 23:59 (if related to the above, say so).
4. Fix proposal (patch snippet plus reason) so AI test games run at least past 12:00.

## Deliverables

1. Report: `D:\Qt\workspace\War3Analysis\analyses\ai-test-game-ends-at-7m52.md` (note model / purpose / time at the top; evidence includes `file:line` and log excerpts).
2. When done, append "Status: done" plus a 3-line summary of conclusions to the end of this file.
