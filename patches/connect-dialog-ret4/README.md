# Verification & Apply Guide (`README.md`)

- **Deliverable directory**: `D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\`
- **Analysis docs**:
  - `D:\Qt\workspace\War3Analysis\analyses\connect-dialog-ret4-crash.md`
  - `D:\Qt\workspace\War3Analysis\analyses\connect-dialog-ret4-crash-mindmap.md`
- **Baseline**: `War3Launcher main@faad099` (`War3Bot` and `workspace` unchanged)

---

## 1. Patch Apply Order (`War3Launcher@faad099`)

```powershell
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\g1-launcher-connect-dialog.diff
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\g2-launcher-launch-failed-spinner.diff
git -C D:\Qt\workspace\War3Launcher apply D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\g3-launcher-match-server-error.diff
```

---

## 2. Build Commands (MSVC x86 + Ninja + Qt 5.15.2)

### `ENABLE_TEST_HOOKS=ON` (testing)
```powershell
cmd /c "`"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat`" >nul && cmake -S <War3LauncherDir> -B <BuildDir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=ON && cmake --build <BuildDir> --target War3Hook War3Launcher"
```

### `ENABLE_TEST_HOOKS=OFF` (release verification)
```powershell
cmd /c "`"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat`" >nul && cmake -S <War3LauncherDir> -B <BuildDir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=OFF && cmake --build <BuildDir> --target War3Hook War3Launcher"
```
Verify both `<BuildDir>\hook.dll` and `<BuildDir>\War3Launcher.exe` are produced.

---

## 3. G1 Verification (Connect-Failure Crash Fix)

### Repro (Stop `bnetd` on `war3.exe` startup)
1. Start local stack (`bnetd :6112`, `War3Bot :6116`, `War3Launcher :6120`), log in, wait for War3Bot idle, host room.
2. Start a 100 ms PowerShell poller (`Get-Process war3`) to stop `bnetd` immediately when `war3.exe` appears, then send RemoteControl `start` on `:6120`.
3. **Expected results**:
   - `war3.exe` **does NOT crash** (no `0xC0000005` / no `crash_*.dmp`).
   - War3 displays the real Battle.net connection-error dialog (`DialogWar3`).
   - **Hooker log** (`war3hook*.log`):
     - `🔓 [Mode Restore] 虚表已还原为原始渲染`
     - `🚨 [ConnectDialog] 战网错误弹窗触发 (ret=0x...), 已还原连接弹窗虚表并上报连接失败`
     - `🚨 [LaunchSync] 发现启动异常上报！` with `错误码: 439`, `停留进度: 120%`
     - **0** `LaunchWatchdog` timeout lines (disarmed immediately by `isError=true`).
   - **Launcher `launch_progress_local.log`**:
     - Entry with `isError=YES`, stateCode `439` (`LSC_ERR_BATTLENET_CONNECT_FAILED`, `"连接战网服务器失败"`).
   - **Launcher UI**: launch button switches to red `"重新启动"` and (with G2) stops spinning.

### Normal Flow Check
Run `Scripts\Start-AiGame.ps1 -Hero cm -NoLock -Tester Claude` with `bnetd` running:
- Expected: enters game normally; `launch_progress_local.log` progress sequence `100 → 105 → 120 → ... → 250` is unchanged; 0 `LSC_ERR_BATTLENET_CONNECT_FAILED` / `LaunchWatchdog` entries.

### Version Coverage Note
Local tests exercise the installed game version (`1.26.0.6401` in the crash dumps, or `1.27.0.52240`); all 11 versions (`1.0.17.5988` .. `1.27.0.52240`) were statically verified in [connect-dialog-ret4-crash.md](file:///D:/Qt/workspace/War3Analysis/analyses/connect-dialog-ret4-crash.md) (`1.22`–`1.26` use 6-byte hook `56 57 8B FA 85 FF`; `1.0.17`–`1.21` & `1.27` use 5-byte hook `55 8B EC 56 57`).

---

## 4. G2 Verification (Launch-Failed Spinner Stops & Resets)

1. Trigger a launch failure (repeat G1 repro above, or trigger an existing launch error).
2. **Expected**: Room action button displays red `"重新启动"`, `enabled == true`, and the progress/spinner animation (`animationType`) stops (`0`).
3. Restart `bnetd`, close War3, and click `"重新启动"` (or start a new normal launch):
4. **Expected**: `isLaunchFailed` resets to `false` (`MainUIFunction::launchGame` / `RoomManager::transition(Launching)`), and the spinner animation (`animationType === 5`) reappears normally.

---

## 5. G3 Verification (Matchmaking Stops on `S_C_ERROR`)

### Triggering a Matchmaking `S_C_ERROR`
- **Method A (already in room → `ERR_ALREADY_IN_ROOM = 4`)**: While Launcher UI is in matching state, or via a scripted/race enqueue where the account is already in a room or on match cooldown (`ERR_MATCH_COOLDOWN = 35`) or banned (`ERR_BANNED_USER = 23`).
- **Method B (invalid session → `ERR_INVALID_SESSION = 30`)**: Start matchmaking in Launcher, then restart `War3Bot` (or clear session) so the next match packet returns `S_C_ERROR(30)`.
- **Expected**:
  - `NetworkManager::handleErrorResponse` emits `errorReceived(code, errorMsg)` → `RoomManager::serverErrorReceived` → `MatchComponent.qml::onServerErrorReceived`.
  - For codes `3, 4, 9, 23, 30, 32, 34, 35`: `stopMatchingLocal()` runs, `matching` becomes `false`, button resets to `"开始匹配"`, timer resets to `0`, and pulse/wave/glow/rotation animations stop.
  - For non-listed codes (e.g., `31 ERR_ALREADY_IN_QUEUE`): matchmaking UI remains active; existing error logs and popups are unchanged.

---

## 6. Regression Suites (Why All 6 Should Pass)

1. `War3Bot\test\scripts\Test-StateRefactor.ps1 -Tester Claude` (83)
2. `War3Bot\test\scripts\Test-Batch3b.ps1` (31)
3. `War3Bot\test\scripts\Test-Batch2Concurrency.ps1` (32)
4. `War3Bot\test\scripts\Test-RoomFlow.ps1` (6)
5. `War3Bot\test\scripts\Test-Batch1Refactor.ps1` (17)
6. `War3Bot\test\scripts\Check-ProtocolSync.ps1` (2)

- `War3Bot` and `Protocol.h` are completely untouched (`Check-ProtocolSync.ps1` stays 2/2).
- G1 only changes `hookGameBnetBadPassDialog__` byte-length (5→6 on `1.22`–`1.26`) and ConnectDialog error recovery during Battle.net error dialogs; normal login/room/game flows never hit `DialogShow`.
- G2 only gates `RoomComponent.qml` `animationType` on `isLaunchFailed`; no state-machine transitions changed.
- G3 only connects the previously unwired `NetworkManager::errorReceived` signal; `MatchComponent.qml` ignores it whenever `matching == false`.

---

## 7. Rollback

```powershell
git -C D:\Qt\workspace\War3Launcher apply -R D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\g3-launcher-match-server-error.diff
git -C D:\Qt\workspace\War3Launcher apply -R D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\g2-launcher-launch-failed-spinner.diff
git -C D:\Qt\workspace\War3Launcher apply -R D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\g1-launcher-connect-dialog.diff
```
