# Refactor Batch 4b Verification & Apply Guide (`README.md`)

- **Deliverable directory**: `D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\`
- **Baselines**:
  - `War3Bot`: `main@06b133e`
  - `War3Launcher`: `main@f54fa5d`

---

## 1. Patch Apply Order

### War3Bot (from `06b133e`)
```powershell
git -C D:\Qt\workspace\War3Bot apply D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g1-bot-targeted-dispatch.diff
git -C D:\Qt\workspace\War3Bot apply D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g2-bot-private-ip.diff
```

### War3Launcher (from `f54fa5d`)
```powershell
# Step 1: Apply G4a first if capturing baseline settingsdump before G3/G4b
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g4a-launcher-settingsdump.diff
# Step 2: Apply G3 + G4b
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g3-launcher-setters.diff
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g4b-launcher-setting-lookup.diff
```

---

## 2. Build Commands

All builds use MSVC x86 (`vcvars32.bat`) + Ninja + Qt 5.15.2 (`D:/Qt/5.15.2/msvc2019`).

### War3Bot
```powershell
cmd /c "`"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat`" >nul && cmake -S <War3BotDir> -B <BuildBotDir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 && cmake --build <BuildBotDir> --target War3Bot"
```

### War3Launcher (`ENABLE_TEST_HOOKS=ON` for testing)
```powershell
cmd /c "`"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat`" >nul && cmake -S <War3LauncherDir> -B <BuildLauncherDir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=ON && cmake --build <BuildLauncherDir> --target War3Launcher"
```

### War3Launcher (`ENABLE_TEST_HOOKS=OFF` for release verification)
```powershell
# Remove ON build dir first if disk space on C: is tight
cmd /c "`"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat`" >nul && cmake -S <War3LauncherDir> -B <BuildLauncherDir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=OFF && cmake --build <BuildLauncherDir> --target War3Launcher"
```
**OFF symbol check**: Confirm `settingsdump` has 0 ASCII and 0 UTF-16LE matches in `War3Launcher.exe` (verified: `ASCII=0 UTF-16LE=0`).

---

## 3. G1 Verification (War3Bot Targeted Dispatch)

### Static Checks
- `this != targetClient` across `War3Bot/src/`: **0 hits**.
- Removed 22 signals from `BotManager` (20) & `NetManager` (2): **0 remaining references**.

### Coverage Matrix Against Existing Tests

| G1 Command Category | Covered By Existing Script | Notes / Manual Trigger if Uncovered |
|---|---|---|
| `startGame`, `kickPlayer`, `swapSlots`, `swapSelfSlot`, `checkCooldown`, `setReadyState`, `roomSlotCommand`, `rejectCommandWithNotice`, `rejectUnhostWithNotice` | `Test-StateRefactor.ps1`, `Test-Batch2Concurrency.ps1` (S1–S8), `Test-RoomFlow.ps1` | Full room lifecycle, `/roomset`, swap, kick, start, unhost cooldown/rejection |
| `disconnectPlayer`, `checkPlayerInRoom`, `alreadyInGame`, `preJoinDataReceived` | `Test-StateRefactor.ps1`, `Test-Batch2Concurrency.ps1`, `Test-Batch3b.ps1` | Ghost session cleanup, room join / pre-join, duplicate-host checks |
| `replaceSlot`, `designatedAction`, `updateProgressResponse` | `Test-Batch3b.ps1` / `Test-RoomFlow.ps1` (partial) | Manual: send Launcher `LSC_REPLACE_SLOT` / `LSC_DESIGNATED_ACTION` / progress packet during loading with `War3Analysis/tools/fake_player.py` |
| `queryGameTickInterval`, `setGameTickInterval` | `Test-Batch2Concurrency.ps1` (`/roomset` / latency cmd) | Manual: chat `!dr` / `!dr <ms>` in room |
| `getGameCreateInfo`, `updateGameList`, `sendBnetKeepAlive` | Periodic timer + UI refresh | Manual: click War3Bot UI refresh / wait 30s periodic tick (`onBotPeriodicCheck`) |
| `updateRoomSettings` | *(dead signal — 0 emit sites)* | Signal removed; no caller exists |

### Direct Evidence of Targeted Dispatch (Other Bots Not Woken)
With ≥2 bots online (e.g., during `Test-Batch2Concurrency.ps1` S1 multi-room test):
1. **Observable via existing Bot logs**: Enable `War3Bot` game-state/command log (or run with existing debug logging). Issue a command to Bot #1 (e.g., `/swap`, `/kick`, or `main.cpp` IPC `start <room1>`). Verify only Bot #1's `[Client <id1>]` thread logs the handler entry; Bot #2's `Client` does not wake or log any rejected `targetClient` mismatch.
2. **Optional temporary counter hook (if stronger proof desired)**: In `BotManager::dispatchToClient` (`include/botmanager.h`), log under `m_isRunningDebugMode` (or `WAR3BOT_TEST_DISPATCH_LOG=1`):
   `[Dispatch] target=<botId> activeBots=<count>`
   and compare against `Client::onClientCheckCooldown` / `Client::onClientStartGame` entry count — with $N$ bots online, 1 command produces exactly 1 dispatch and 1 slot execution (instead of $N$).

---

## 4. G2 Verification (Unified `isPrivateOrLocalIp`)

### Standalone Test Harness (`tools/test_private_ip.cpp`)
Compile and run against `War3Bot/include/netaddress.h` + `src/netaddress.cpp`:
```powershell
cmd /c "`"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat`" >nul && cl /nologo /EHsc /std:c++17 /I D:\Qt\5.15.2\msvc2019\include /I D:\Qt\5.15.2\msvc2019\include\QtCore /I D:\Qt\5.15.2\msvc2019\include\QtNetwork /I <War3BotDir>\include D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\tools\test_private_ip.cpp <War3BotDir>\src\netaddress.cpp /Fe:test_private_ip.exe /link /LIBPATH:D:\Qt\5.15.2\msvc2019\lib Qt5Core.lib Qt5Network.lib"
$env:PATH = "D:\Qt\5.15.2\msvc2019\bin;$env:PATH"
.\test_private_ip.exe
```
Expected: **34 / 34 assertions passed**, matching `PRIVATE-IP.md`.

### Live Local-Mode Check (`is_local=true`)
1. Start `War3Bot` with `is_local=true` in `war3bot.ini` (and e.g. `control_addr=192.168.x.x` or a LAN IP).
2. Inspect `D:\var\log\War3Bot` for `[网络地址预决议]`:
   - Valid local IPv4/IPv6 → retained as-is.
   - Hostname / invalid string in `control_addr` → detected as non-private (`false`), falls back to physical NIC IPv4, and updates `control_addr` in `war3bot.ini`.

---

## 5. G3 / G4 Verification (`settingsdump` & Representative Setters)

### `settingsdump` Before / After Equivalence Check
1. **Baseline (G4a only, `ENABLE_TEST_HOOKS=ON`)**:
   - Launch `War3Launcher` with a fixed config directory / `GameConfig.ini`.
   - Send RemoteControl command on `:6120`:
     `settingsdump C:\Temp\dump_before.txt`
   - Expect reply: `OK C:\Temp\dump_before.txt 106`.
2. **After (G4a + G3 + G4b, `ENABLE_TEST_HOOKS=ON`)**:
   - Launch `War3Launcher` against the **same** `GameConfig.ini`.
   - Send RemoteControl command on `:6120`:
     `settingsdump C:\Temp\dump_after.txt`
   - Expect reply: `OK C:\Temp\dump_after.txt 106`.
3. **Byte-for-byte diff**:
   ```powershell
   Compare-Object (Get-Content C:\Temp\dump_before.txt) (Get-Content C:\Temp\dump_after.txt)
   ```
   Expected: **empty diff** (0 differences across all 106 keys, types, and values; any key containing `password`/`token`/`secret`/`key` shows `<redacted>`).

### Representative Setter Spot-Checks (Pure + Extra)
Modify each setting via Launcher Settings UI (wait >1s for debounced `saveDirtySettings`), inspect `GameConfig.ini`, then revert to the original value and confirm the ini returns to the original state:

| # | Setter | Kind | UI / Trigger | Expected `GameConfig.ini` Key & Behavior |
|---|---|---|---|---|
| 1 | `setFpsLimit` | Pure (`applySetting`) | Display → FPS Limit | `[Display] fpsLimit=<newVal>` written; setting same value again triggers no write |
| 2 | `setGamma` | Pure (`applySetting`) | Display → Gamma slider | `[Display] gamma=<newVal>` written |
| 3 | `setWindowStyle` | Extra (clamp + `applySetting`) | Display → Window Style (0/1/2) | `[Display] windowStyle=<0..2>` written; out-of-range clamped to `[0,2]` |
| 4 | `setMouseSpeed` | Pure (`applySetting`) | Control → Mouse Speed | `[Control] mouseSpeed=<newVal>` written |
| 5 | `setAltF4_Enabled` | Extra (post-save `applySetting`) | Hotkeys → Disable Alt+F4 | `[KeyModify] altF4_Enabled=true/false` written + `SystemHotkeyBlocker` toggled |
| 6 | `setAlwaysShowHealthBar` | Extra (unmerged `SharedData`) | Display → Always Show Health Bar | `[Display] alwaysShowHealthBar=true/false` written + `SharedData` updated |
| 7 | `setCameraDistance` | Extra (unmerged IPC) | Display → Camera Distance | `[Display] cameraDistance=<val>` written (ignored if delta < 1.0f) |
| 8 | `setAutoSaveReplay` | Pure (`applySetting`) | Replay → Auto Save Replay | `[Replay] autoSaveReplay=true/false` written |

---

## 6. Regression Suites (Why All 6 Should Remain Green)

1. **`War3Bot\test\scripts\Test-StateRefactor.ps1 -Tester Claude` (83 tests)**: Exercises room creation, join, swap, kick, ready, start, unhost, ghost-session cleanup. G1 preserves exact `Qt::QueuedConnection` FIFO delivery and null-target broadcast for `handleStartWar3`; G2 preserves all RFC1918/loopback checks used in local tests.
2. **`War3Bot\test\scripts\Test-Batch3b.ps1` (31 tests)**: Covers protocol/state-machine transitions and reconnect flows. Zero protocol bytes, log strings, or IPC commands changed in G1; G2 local-IP detection is identical for `127.0.0.1` and LAN IPv4.
3. **`War3Bot\test\scripts\Test-Batch2Concurrency.ps1` (32 tests)**: Exercises multi-bot concurrent rooms, `/roomset`, and start/unhost races. G1 eliminates cross-bot signal noise while keeping per-bot queued FIFO ordering intact.
4. **`War3Bot\test\scripts\Test-RoomFlow.ps1` (6 tests)**: End-to-end room flow; all targeted `Client` slots retain identical behavior.
5. **`War3Bot\test\scripts\Check-ProtocolSync.ps1` (2 tests)**: No protocol headers (`Protocol.h`, `netprotocol.h`) were modified in Batch 4b.
6. **`Scripts\Start-AiGame.ps1 -Hero cm -NoLock`**: Launches Launcher + War3 + AI game. G3/G4 preserve 100% of `SettingsManager` QML properties, signals, `SharedData` writes, and ini serialization; `settingsdump` does not alter existing RemoteControl commands.

---

## 7. Rollback

If any patch needs to be reverted cleanly (reverse apply order):
```powershell
# War3Bot
git -C D:\Qt\workspace\War3Bot apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g2-bot-private-ip.diff
git -C D:\Qt\workspace\War3Bot apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g1-bot-targeted-dispatch.diff

# War3Launcher
git -C D:\Qt\workspace\War3Launcher apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g4b-launcher-setting-lookup.diff
git -C D:\Qt\workspace\War3Launcher apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g3-launcher-setters.diff
git -C D:\Qt\workspace\War3Launcher apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\g4a-launcher-settingsdump.diff
```
