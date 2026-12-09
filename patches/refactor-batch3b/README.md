# Batch 3b Patch Stack — Apply, Build & Verification Guide

- **Target Baselines**:
  - `War3Launcher`: `main@2b35853` (`e1`–`e5`, stacked `-p1` diffs)
  - `workspace`: `main@6d750d5` (`e6`, `-p1` diff)
  - `War3Bot`: untouched

---

## 1. Deliverables in This Directory

| File | Target Repo | Summary |
|---|---|---|
| `e1-launcher-deferguard.diff` | `War3Launcher` | `MainUIFunction::m_deferLaunchErrors` → RAII `LaunchErrorDeferScope` |
| `e2-launcher-authflow.diff` | `War3Launcher` | `ClientManager::m_isRegistering` → orthogonal `AuthFlow { Login, Register }` |
| `e3-launcher-serverswitch.diff` | `War3Launcher` | `NetworkManager` server-switch 3 flags + 6 fields → `BotSwitchState` + `RoomServerSwitchState` |
| `e4-launcher-war3process.diff` | `War3Launcher` | `RoomManager::m_isGameRunning` + `m_isWar3Exiting` → `War3ProcessState { Stopped, Running, Exiting }`, QML read-only |
| `e5-launcher-aicontrol.diff` | `War3Launcher` | `AiControlManager` derived `isRunning()`, removed `m_waitingPathScan`, `StepGuards`, `RunPolicy`, + `#ifdef ENABLE_TEST_HOOKS` test commands |
| `e6-workspace-tests.diff` | `workspace` | Adds `Scripts/Test-Batch3b.ps1` (`serverswitch`, `register`, `war3exit`, UTF-8 BOM, PS 5.1) |
| `STATE-MAP.md` | docs | Exhaustive read/write/thread/combination audit for E1–E5 |
| `DESIGN.md` | docs | Architecture, transition tables, probe/command spec, 83-assertion compatibility analysis |
| `README.md` | docs | This guide |

---

## 2. Applying Patches

### War3Launcher (`e1` → `e5` in order)
```powershell
$p = 'D:\Qt\workspace\War3Analysis\patches\refactor-batch3b'
git -C D:\Qt\workspace\War3Launcher apply "$p\e1-launcher-deferguard.diff"
git -C D:\Qt\workspace\War3Launcher apply "$p\e2-launcher-authflow.diff"
git -C D:\Qt\workspace\War3Launcher apply "$p\e3-launcher-serverswitch.diff"
git -C D:\Qt\workspace\War3Launcher apply "$p\e4-launcher-war3process.diff"
git -C D:\Qt\workspace\War3Launcher apply "$p\e5-launcher-aicontrol.diff"
```

### Workspace (`e6`)
```powershell
git -C D:\Qt\workspace apply "D:\Qt\workspace\War3Analysis\patches\refactor-batch3b\e6-workspace-tests.diff"
```

---

## 3. Build & Verification Results (Completed in Isolated C: Worktree)

Both `ENABLE_TEST_HOOKS=ON` and `ENABLE_TEST_HOOKS=OFF` builds were compiled with MSVC x86 Release + Ninja on `C:\War3Build\b3b\`:

| Build Mode | Result | Warnings | Binary String Scan (`War3Launcher.exe`, ASCII + UTF-16LE) |
|---|---|---|---|
| `ENABLE_TEST_HOOKS=ON` (E1→E5 incrementally + full stack) | **PASS** (0 errors) | 0 new warnings | Contains test commands as expected |
| `ENABLE_TEST_HOOKS=OFF` (full stack E1–E5) | **PASS** (0 errors) | 0 new warnings | **0 hits** across all 11 old+new test strings (`testfault`, `uileave`, `testlaunch`, `testdetect`, `testinject`, `testregister`, `testregstatus`, `testswitch`, `testcreateview`, `testwar3exit`, `OK probe phase=`) |

### Local Build & Sync Commands for Live Testing
```powershell
# 1. Build War3Launcher with ENABLE_TEST_HOOKS=ON and sync to C:\War3Run
# (Ensure -DENABLE_TEST_HOOKS=ON in CMake cache when running Test-StateRefactor.ps1 / Test-Batch3b.ps1)
.\Scripts\Sync-War3Run.ps1 -Build
```

---

## 4. Live Test Checklist (Run by Reviewer from `C:\War3Run`)

Ensure `bnetd` (`:6112`) → `War3Bot` (`:6116`, wait ≥10s for idle bot) → `War3Launcher` (Admin, RC `:6120`, built with `ENABLE_TEST_HOOKS=ON`) are running via `Scripts\Start-LocalServers.ps1`.

1. **Batch 3b new automated tests (`serverswitch`, `register`, `war3exit`)**:
   ```powershell
   .\Scripts\Test-Batch3b.ps1
   ```
   Expected: `FAIL=0`, all checks `PASS` (`PRE`, `E3-1..E3-8`, `E2-1..E2-7`, `E4-1..E4-10`).

2. **Existing Batch 3 regression suite (83 assertions)**:
   ```powershell
   .\Scripts\Test-StateRefactor.ps1
   ```
   Expected: all 83 assertions `PASS` (0 regressions).

3. **AI Game Smoke — Default (`Start-AiGame.ps1 -Hero cm -Tester Claude`)**:
   ```powershell
   .\Scripts\Start-AiGame.ps1 -Hero cm -Tester Claude
   ```
   Expected Launcher log progression (`C:\War3Run\War3Launcher\logs\ai_control.log` / `room_phase.log` / `game_process.log`):
   - `🔄 [AiControl] 状态 -> WaitingReady` → `LoggingIn` → `WaitingNetwork` → `CheckingBots` → `PreparingUi` → `CreatingRoom` → `WaitingInRoom` → `StartingGame` → `Completed`
   - `🎮 [RoomManager] 游戏进程运行状态变更: 运行中`
   - No `玩家接管`, hero `cm` picked and positioned normally.

4. **AI Game Smoke — Swap (`Start-AiGame.ps1 -Hero cm -Tester Claude -Swap "1 7"`)**:
   ```powershell
   .\Scripts\Start-AiGame.ps1 -Hero cm -Tester Claude -Swap "1 7"
   ```
   Expected Launcher logs:
   - `start hold` sets `RunPolicy.holdInRoomOnce = true` → stops in room with `start hold: waiting in room (swap / startgame)`
   - `swap 1 7` sends `/swap 1 7` while `phase=InRoom`
   - `startgame` clears `holdInRoomOnce` and transitions `StartingGame` → `war3proc=Running` → `Completed`, hero `cm` positioned on Scourge side.

---

## 5. Rollback Commands

```powershell
$p = 'D:\Qt\workspace\War3Analysis\patches\refactor-batch3b'
git -C D:\Qt\workspace\War3Launcher apply -R "$p\e5-launcher-aicontrol.diff" "$p\e4-launcher-war3process.diff" "$p\e3-launcher-serverswitch.diff" "$p\e2-launcher-authflow.diff" "$p\e1-launcher-deferguard.diff"
git -C D:\Qt\workspace apply -R "$p\e6-workspace-tests.diff"
```
