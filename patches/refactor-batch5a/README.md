# Refactor Batch 5a Verification & Apply Guide (`README.md`)

- **Deliverable directory**: `D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\`
- **Baselines**:
  - `War3Bot`: `main@6f7f1f4`
  - `War3Launcher`: `main@c345b11`

---

## 1. Patch Apply Order

### War3Bot (from `6f7f1f4`)
```powershell
git -C D:\Qt\workspace\War3Bot apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g1-bot-deadcode.diff
git -C D:\Qt\workspace\War3Bot apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g2-bot-inipath.diff
git -C D:\Qt\workspace\War3Bot apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g4-bot-ports.diff
```

### War3Launcher (from `c345b11`)
```powershell
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g1-launcher-deadcode.diff
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g3-launcher-hook-watchdog.diff
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g4-launcher-ports.diff
```

---

## 2. Build Commands

All builds use MSVC x86 (`vcvars32.bat`) + Ninja + Qt 5.15.2 (`D:/Qt/5.15.2/msvc2019`).

### War3Bot
*(Re-configure after applying G2 because `CMakeLists.txt` uses `GLOB_RECURSE` and G2 adds `src/botconfig.cpp`.)*
```powershell
cmd /c "`"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat`" >nul && cmake -S <War3BotDir> -B <BuildBotDir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 && cmake --build <BuildBotDir> --target War3Bot"
```

### War3Launcher (`ENABLE_TEST_HOOKS=ON` and `OFF`)
```powershell
# ON (testing)
cmd /c "`"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat`" >nul && cmake -S <War3LauncherDir> -B <BuildLauncherDir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=ON && cmake --build <BuildLauncherDir> --target War3Hook War3Launcher"

# OFF (release verification — remove ON build dir first if C: space is tight)
cmd /c "`"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat`" >nul && cmake -S <War3LauncherDir> -B <BuildLauncherDir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=OFF && cmake --build <BuildLauncherDir> --target War3Hook War3Launcher"
```
**Expected artifacts**:
- `<BuildLauncherDir>\hook.dll` (built by `War3Hook`)
- `<BuildLauncherDir>\War3Launcher.exe` (built by `War3Launcher`)

---

## 3. G1 Verification (Dead Code Cleanup)

### Zero-Reference `rg` Checks
```powershell
# War3Bot — expect 0 hits
rg -w 'broadcastGamePings|requestAudit|onBotRequestAudit|getAudit|SignalAudit|resetPendingTask|onBotResetPendingTask|isConnecting|disconnectPlayerByPid' D:\Qt\workspace\War3Bot\include D:\Qt\workspace\War3Bot\src D:\Qt\workspace\War3Bot\main.qml

# War3Launcher — expect 0 hits
rg -w 'lockRoomListUntilLoginRefresh|isPlayerInRoom|selectedMapName|getTcpLatency|getUdpLatency|errorReceived|serverErrorReceived|unregistrationStatus|turnAllocationFailed|turnAllocationCreated|dataReceived|globalConstStringReceived|incomingMessageIntercepted' D:\Qt\workspace\War3Launcher --glob '!build/**' --glob '!versions/**'
```

### Runtime QML / Signal Warning Check
After starting `War3Launcher` and `War3Bot`, inspect logs (`C:\War3Run\War3Launcher\logs\*.log` and `D:\var\log\War3Bot\*.log`):
```powershell
rg -i 'is not a function|Cannot assign to non-existent property|No such signal|No such slot|ReferenceError' C:\War3Run\War3Launcher\logs D:\var\log\War3Bot
```
Expected: **0 new matches**.

---

## 4. G2 Verification (War3Bot `war3bot.ini` Path Unification)

1. Start `War3Bot` from `C:\War3Run\War3Bot` (scenario a: `cwd == exeDir`).
2. Run Bot IPC command:
   ```powershell
   C:\War3Run\War3Bot\War3Bot.exe --exec "ui inipath"
   ```
   Check `D:\var\log\War3Bot\war3bot.log`:
   ```powershell
   rg 'ui inipath' D:\var\log\War3Bot\war3bot.log
   ```
   Expected: `🧪 [UI] ui inipath -> OK C:/War3Run/War3Bot/config/war3bot.ini` (path only, no ini content).
3. Startup config log check:
   ```powershell
   rg '正在读取配置文件|匹配到有效配置|配置信息已载入内存' D:\var\log\War3Bot\war3bot.log
   ```
   Expected: loads `C:/War3Run/War3Bot/config/war3bot.ini` with identical log structure as baseline.

---

## 5. G3a Verification (Hooker Single-Stage Watchdog — Intentional Behavior Change)

### Confirming Claude's Stall Reproduction Method
Claude's proposed reproduction (**Launcher logged in & room hosted → stop `bnetd` (:6112) → launch War3 auto-login**) **is valid and directly exercises the `Code:305` stall**:
1. War3 starts in silent mode, enters Battle.net ConnectDialog, Hooker patches ConnectDialog render to `ret4`, and sends `progress=120, stateCode=305 (LSC_MODIFY_CONNECT_DIALOG_RENDER_ADDRESS_TO_RET4), isError=false` → **watchdog arms**.
2. Because `bnetd` (:6112) is stopped, War3 fails to connect and displays the connection-error dialog, which is hidden by `ret4`. The pipeline never advances to progress `150` (`BattleNetMain`).
3. **15 s ± 0.5 s** after `Code:305`:
   - **Hooker log** (`war3hook*.log`):
     - `🔓 [Mode Restore] 虚表已还原为原始渲染`
     - `⏱ [LaunchWatchdog] 启动阶段超时: progress=120 stateCode=305 elapsedMs=<~15000..15500> silent=1 restoredConnectDialog=1`
     - `🚨 [LaunchSync] 发现启动异常上报！` with `错误码: 124`, `停留进度: 120%`
   - **War3 window**: ConnectDialog / connection-failure dialog becomes visible again (verify via screenshot).
   - **Launcher `launch_progress_local.log`**: contains an entry with `isError=YES`, stateCode `124` (`LSC_ERR_TIMEOUT`, `"游戏响应超时 (可能卡在黑屏)"`).
   - **Launcher UI reaction** (current baseline Launcher behavior, see `DESIGN.md`): launch button text switches to red `"重新启动"` (`isLaunchFailed=true`), while `RoomPhase` remains `Launching` and the button animation continues spinning until War3 exits or 120s protection expires.

### Normal Launch Non-Trigger Check
Run `Scripts\Start-AiGame.ps1 -Hero cm -NoLock` with `bnetd` running normally:
- Verify `rg 'LaunchWatchdog' <war3hook log>` returns **0 hits** (progress reaches 255 in < 5 s and disarms the watchdog cleanly).

---

## 6. G3b Verification (`getModuleSize` Readability Check)

- `getModuleSize(g_gameDllBaseAddress)` is invoked during every normal startup at `hooker/war3hook.cpp:2871` (and `:4016` / `war3hook_lobby.cpp:962`).
- After a normal launch, verify in the Hooker log:
  - `g_gameDllSize` is non-zero and hooks install normally;
  - `rg '\[getModuleSize\]' <war3hook log>` returns **0 hits** (no DOS/NT header readability errors).

---

## 7. G4 Verification (Cross-Repo Port Constants)

1. Run `War3Bot\test\scripts\Check-ProtocolSync.ps1`:
   - Expected: **2 / 2 PASS** (`War3Bot/include/protocol.h` and `War3Launcher/Protocol.h` are byte-for-byte identical, SHA256 `58574DC51DAA1CF3747FAF2EBABAFC79D12B6037F088C727A9B11F0632C4F039`).
2. Start the local 3-service stack (`bnetd :6112`, `War3Bot :6116`, `War3Launcher :6120`) with default config and confirm all three listen and connect on the exact same ports as before.

---

## 8. Regression Suites (Why All 7 Should Pass)

1. **`War3Bot\test\scripts\Test-StateRefactor.ps1 -Tester Claude` (83 tests)**: G1 removes only unreferenced dead code; G2 resolves to the identical `C:/War3Run/War3Bot/config/war3bot.ini` in scenario (a); G4 substitutes identical numeric port values (`6112`/`6113`/`6116`).
2. **`War3Bot\test\scripts\Test-Batch3b.ps1` (31 tests)**: Zero protocol, state-machine, or IPC reply changes.
3. **`War3Bot\test\scripts\Test-Batch2Concurrency.ps1` (32 tests)**: Zero concurrency or room-flow behavior changes.
4. **`War3Bot\test\scripts\Test-RoomFlow.ps1` (6 tests)**: Unchanged room lifecycle.
5. **`War3Bot\test\scripts\Test-Batch1Refactor.ps1` (17 tests)**: Unchanged state-transition and cleanup invariants.
6. **`War3Bot\test\scripts\Check-ProtocolSync.ps1` (2 tests)**: `protocol.h` and `Protocol.h` remain byte-for-byte identical.
7. **`Scripts\Start-AiGame.ps1 -Hero cm -NoLock`**: Normal auto-login finishes well under 15 s (median post-120 step ≤ 0.2 s), so G3a watchdog disarms at progress 255 without firing; G3b `getModuleSize` returns the exact same `SizeOfImage`; no AI files were modified.

---

## 9. Rollback

Revert in reverse apply order:
```powershell
# War3Bot
git -C D:\Qt\workspace\War3Bot apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g4-bot-ports.diff
git -C D:\Qt\workspace\War3Bot apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g2-bot-inipath.diff
git -C D:\Qt\workspace\War3Bot apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g1-bot-deadcode.diff

# War3Launcher
git -C D:\Qt\workspace\War3Launcher apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g4-launcher-ports.diff
git -C D:\Qt\workspace\War3Launcher apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g3-launcher-hook-watchdog.diff
git -C D:\Qt\workspace\War3Launcher apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5a\g1-launcher-deadcode.diff
```
