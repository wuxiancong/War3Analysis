# Refactor Batch 5a Design Document (`DESIGN.md`)

- **Base Commits**: `War3Bot main@6f7f1f4`, `War3Launcher main@c345b11` (`workspace` untouched)
- **Scope**:
  - **G1**: Dead code cleanup across both repos (`g1-bot-deadcode.diff`, `g1-launcher-deadcode.diff`)
  - **G2**: War3Bot `war3bot.ini` path unification + `ui inipath` IPC command (`g2-bot-inipath.diff`)
  - **G3**: Hooker single-stage launch watchdog (`G3a`) + `getModuleSize` readability check (`G3b`) (`g3-launcher-hook-watchdog.diff`)
  - **G4**: Cross-repo default port constants in `Protocol.h` / `protocol.h` (`g4-bot-ports.diff`, `g4-launcher-ports.diff`)
- **Behavioral Policy**: G1, G2 (scenario a), and G4 have **zero visible behavior change**. Only **G3** (and G2 bug fixes in scenarios b/c/d) intentionally change behavior. No AI files (`war3hook_ai*`, `war3hook_threads.cpp`) were modified.

---

## G1. Dead Code Cleanup (RF-13)

### 1.1 Unreachable `break;` & Commented-Out Blocks Removed

| Item | Repo | Location | Action |
|---|---|---|---|
| 5 unreachable `break;` after `return L"..."` | War3Launcher | `hooker/war3hook_overlay.cpp:1148,1151,1154,1157,1160` | Deleted |
| 25 commented-out `// #define ...` | War3Launcher | `hooker/war3hook.h:6-36` | Deleted |
| Commented-out `NetManager::broadcastGamePings` | War3Bot | `include/netmanager.h:132`, `src/netmanager.cpp:3991-4017` | Deleted |
| Commented-out `ClientManager::lockRoomListUntilLoginRefresh` | War3Launcher | `managers/ClientManager.cpp:219-245` | Deleted |

### 1.2 Complete Dead API Verification Table (All 15 RF-13 APIs + Cascading Dead Items)

Every symbol was verified across the entire repository (`.h`, `.cpp`, `.inl`, `.qml`, `.js`, `QMetaObject::invokeMethod` string calls, `SIGNAL(` / `SLOT(` macros) via `Select-String -Pattern "\b<symbol>\b"`.

| # | Repo | Symbol | Location (`file:line` @ baseline) | Verification Result | Action & Rationale |
|---:|---|---|---|---|---|
| 1 | War3Launcher | `RoomManager::isPlayerInRoom` | `managers/RoomManager.h:357`, `.cpp:960` | 0 callers in C++/QML/JS | **Deleted** |
| 2 | War3Launcher | `RoomManager::selectedMapName` | `managers/RoomManager.h:377`, `.cpp:3732` | 0 callers in C++/QML/JS | **Deleted** |
| 3 | War3Launcher | `NetworkManager::getTcpLatency` | `managers/NetworkManager.h:154`, `.cpp:2094` | 0 callers in C++/QML/JS | **Deleted** |
| 4 | War3Launcher | `NetworkManager::getUdpLatency` | `managers/NetworkManager.h:155`, `.cpp:2100` | 0 callers in C++/QML/JS | **Deleted** |
| 5 | War3Launcher | `NetworkManager::errorReceived` | `managers/NetworkManager.h:249`, connected at `RoomManager.cpp:227-230` | 0 `emit` sites; only listener forwards to `RoomManager::serverErrorReceived` | **Deleted** (signal + `connect`) |
| 5b | War3Launcher | `RoomManager::serverErrorReceived` *(cascading)* | `managers/RoomManager.h:489`, emitted ONLY at `RoomManager.cpp:229` | 0 listeners in C++/QML/JS; existed only to forward dead `errorReceived` | **Deleted** |
| 6 | War3Launcher | `NetworkManager::unregistrationStatus` | `managers/NetworkManager.h:246`, emitted `.cpp:2032` | 0 listeners in C++/QML/JS | **Deleted** (signal + `emit`) |
| 7 | War3Launcher | `NetworkManager::turnAllocationFailed` | `managers/NetworkManager.h:247`, emitted `NetworkManager_Turn.cpp:518,628` | 0 listeners in C++/QML/JS | **Deleted** (signal + 2 `emit`s) |
| 8 | War3Launcher | `NetworkManager::turnAllocationCreated` | `managers/NetworkManager.h:259`, emitted `NetworkManager_Turn.cpp:302,589` | 0 listeners in C++/QML/JS | **Deleted** (signal + 2 `emit`s) |
| 9 | War3Launcher | `NetworkManager::dataReceived` | `managers/NetworkManager.h:260`, emitted `NetworkManager_Turn.cpp:773` | 0 listeners in C++/QML/JS | **Deleted** (signal + `emit`) |
| 10 | War3Launcher | `NetworkManager::globalConstStringReceived` | `managers/NetworkManager.h:261`, emitted `NetworkManager_Ipc.cpp:1093` | 0 listeners in C++/QML/JS | **Deleted** (signal + `emit`) |
| 11 | War3Launcher | `NetworkManager::incomingMessageIntercepted` | `managers/NetworkManager.h:262`, `invokeMethod` at `NetworkManager_Ipc.cpp:1169-1172` | 0 listeners in C++/QML/JS | **Deleted** (signal + `invokeMethod`) |
| 12 | War3Bot | `BotManager::requestAudit` | `include/botmanager.h:309`, emitted `src/botmanager.cpp:1206-1209` | 0 listeners; dead slot `Bot::onBotRequestAudit` (`bot.h:278`, `bot.cpp:1632-1714`) + `Bot::getAudit` (`bot.h:218`, `bot.cpp:779-792`) + `SignalAudit` (`bot.h:43`) had 0 other callers | **Deleted** (signal, emit loop, dead slot, `getAudit`, `SignalAudit`) |
| 13 | War3Bot | `BotManager::resetPendingTask` | `include/botmanager.h:312`, connected `src/bot.cpp:49` | 0 `emit` sites; dead slot `Bot::onBotResetPendingTask` (`bot.h:275`, `bot.cpp:1603-1610`) had 0 other callers | **Deleted** (signal, `connect`, dead slot) |
| 14 | War3Bot | `Client::isConnecting` | `include/client.h:589`, `src/client.cpp:487-491` | 0 callers in C++/QML/JS | **Deleted** |
| 15 | War3Bot | `Client::disconnectPlayerByPid` | `include/client.h:601`, `src/client.cpp:2033-2051` | 0 callers in C++/QML/JS | **Deleted** |

### 1.3 Outdated "阶段 N" Refactor Comments Rewritten (Comments Only — 0 Code Changes)
- **War3Bot (2)**: `include/bot.h:147`, `include/client.h:643` (`src/botmanager.cpp:3947` was already cleaned in Batch 3).
- **War3Launcher (7)**: `managers/RoomManager.h:179, 231`, `managers/RoomManager.cpp:573`, `managers/NetworkManager.cpp:5430, 6273, 6340, 7176`.
- Legitimate algorithm/protocol-stage comments (e.g., SRP handshake stages, animation pipeline stages 1–5, packet decode stages) were left untouched.

### 1.4 `war3hook_process.cpp:4600-4605` `// 临时使用 6.83` (`extractMapNameFromHostCommand`) — Code Untouched
- **Location**: `hooker/war3hook_process.cpp:4600-4605` — ignores `reformattedCommand` and hardcodes `strcpy_s(g_gameDllCurrentMapPath, "Maps\\Download\\DotA v6.83d.w3x");`.
- **Caller**: ONLY `hooker/war3hook_process.cpp:2582` (chat `/host` hook handler).
- **Global written**: `g_gameDllCurrentMapPath[MAX_PATH]` (`war3hook_offsets.cpp:187`).
- **Readers**:
  - Debug reflection tables only (`war3hook_game.cpp:1837, 2941`).
  - **Only functional read**: `hooker/war3hook_lobby.cpp:6399` (MSVC asm) / `6437` (GCC asm) inside `doSomeThingsBeforeCallGameCustomGameEnableHost`, which is guarded by **`#ifdef SET_NET_ROUTER_TO_CLIENT`** (`war3hook_lobby.cpp:6376-6442`).
- **Impact assessment**: Because `SET_NET_ROUTER_TO_CLIENT` is disabled (commented out), `g_gameDllCurrentMapPath` is **never read at runtime** in current builds. Parsing the command instead of hardcoding 6.83 has zero runtime effect today unless `SET_NET_ROUTER_TO_CLIENT` is re-enabled, in which case `g_gameDllCurrentMapPath` would be passed in `ebp` to `g_originalGameSetNetRouterToClient`. Kept untouched for Claude to decide.

---

## G2. War3Bot `war3bot.ini` Path Unification (`g2-bot-inipath.diff`)

### Design
- Added single authoritative path resolver **`BotConfig::initIniPath(cliConfigPath, outFound)`** and **`BotConfig::iniPath()`** (`include/botconfig.h`, `src/botconfig.cpp`).
- Called **once** at startup in `src/main.cpp` **before** `War3Bot::instance()` so even `War3Bot`'s constructor reads the frozen absolute path (`QDir::cleanPath(fi.absoluteFilePath())`).
- Search order matches legacy `main.cpp`:
  1. Absolute `cliConfigPath` if it exists
  2. `<CWD>/<requested>`, `<CWD>/config/<requested>`
  3. `<exeDir>/config/<requested>`, `<exeDir>/<requested>`
  4. (Linux) `/etc/War3Bot/config/war3bot.ini`, `/etc/War3Bot/war3bot.ini`
  5. Fallback creation target: absolute `cliConfigPath` if absolute, else `<CWD>/config/war3bot.ini`.
- Replaced all 6 other path-resolution / hardcoded sites (`war3bot.cpp`, `aicontrolmanager.cpp`, `Client::getIniPath()`, `client.cpp:3353/6150`, `dbadminprovider.cpp:225`, `testresultsprovider.cpp:165`) and `NetManager::startServer` default parameter with `BotConfig::iniPath()`.
- Added Bot IPC command **`ui inipath`** (`src/main.cpp`): replies `OK <absolute-path>` (path only, zero ini content).

### 4-Scenario Resolution Matrix & Behavior Impact

| Location | (a) Win `cwd == exeDir` (`C:\War3Run\War3Bot`) | (b) Win `cwd != exeDir` (ini only in `exeDir/config/` OR also in `cwd/config/`) | (c) `-c <custom>` (exists) | (d) Linux (`/etc/War3Bot/war3bot.ini`) |
|---|---|---|---|---|
| `main.cpp` (before → after) | `config/war3bot.ini` → `C:/War3Run/War3Bot/config/war3bot.ini` (**same file**) | `<cwd>/config/war3bot.ini` if present else `<exeDir>/config/war3bot.ini` (**same file**, now absolute) | `<custom>` (**same file**, now absolute) | `/etc/War3Bot/war3bot.ini` (**same file**) |
| `war3bot.cpp` ctor & `saveConfig` | `config/war3bot.ini` → `C:/War3Run/War3Bot/config/war3bot.ini` (**same file**) | **Fixed**: ctor previously missed ini when `cwd != exeDir`; now reads frozen `BotConfig::iniPath()` | **Fixed**: ctor previously ignored `-c` until `loadSettingsFromFile`; now reads `<custom>` immediately | **Fixed**: ctor previously missed `/etc/War3Bot/war3bot.ini`; now reads it immediately |
| `aicontrolmanager.cpp` | `<exeDir>/config/war3bot.ini` → **same file** | **Unified**: if `cwd/config/war3bot.ini` exists, previously preferred `exeDir`; now follows `BotConfig::iniPath()` | `<custom>` (**same file** after `reloadConfig`; now also before it) | `/etc/War3Bot/war3bot.ini` (**same file**) |
| `Client::getIniPath()` | `<exeDir>/config/war3bot.ini` → **same file** | **Unified**: previously preferred `exeDir` over `cwd`; now follows `BotConfig::iniPath()` | **Bug Fixed**: previously ignored `-c` and read `<exeDir>/config/war3bot.ini`; now reads `<custom>` | **Bug Fixed**: previously missed `/etc/War3Bot/war3bot.ini` (only checked `/etc/War3Bot/config/war3bot.ini`); now reads `/etc/War3Bot/war3bot.ini` |
| `client.cpp:3379, 6176` (`joinRandomChannel`, `bindToRandomPort`) | `<exeDir>/config/war3bot.ini` → **same file** | **Unified**: previously hardcoded `exeDir`; now follows `BotConfig::iniPath()` | **Bug Fixed**: previously ignored `-c`; now reads `<custom>` | **Bug Fixed**: previously ignored `/etc/War3Bot/...`; now reads `/etc/War3Bot/war3bot.ini` |
| `dbadminprovider.cpp:225` | `<exeDir>/config/war3bot.ini` → **same file** | **Unified**: previously hardcoded `exeDir`; now follows `BotConfig::iniPath()` | **Bug Fixed**: previously ignored `-c`; now reads `<custom>` | **Bug Fixed**: previously ignored `/etc/War3Bot/...`; now reads `/etc/War3Bot/war3bot.ini` |
| `testresultsprovider.cpp:165` | `<exeDir>/config/war3bot.ini` → **same file** | **Unified**: previously hardcoded `exeDir`; now follows `BotConfig::iniPath()` | **Bug Fixed**: previously ignored `-c`; now reads `<custom>` | **Bug Fixed**: previously ignored `/etc/War3Bot/...`; now reads `/etc/War3Bot/war3bot.ini` |

**Zero-change invariant for scenario (a)**: Every single location resolves to `C:/War3Run/War3Bot/config/war3bot.ini` both before and after G2.

---

## G3. Hooker Launch Watchdog & `getModuleSize` Readability Check (`g3-launcher-hook-watchdog.diff`)

### G3a. Single-Stage Launch Watchdog (`hooker/war3hook_watchdog.cpp`)

#### Constants (`hooker/war3hook_internal.h`)
- `kLaunchWatchdogStageTimeoutMs = 15000ULL` (15 s; local telemetry shows post-120 step median ≤ 0.2 s, max 0.3 s)
- `kLaunchWatchdogPollMs = 500U`
- `kLaunchWatchdogArmProgress = 120U` (`Code:305`, `LSC_MODIFY_CONNECT_DIALOG_RENDER_ADDRESS_TO_RET4`)
- `kLaunchWatchdogDoneProgress = 255U`
- `kLaunchWatchdogTimeoutCode = 124U` (matches `Protocol::LSC_ERR_TIMEOUT`)

#### State Machine
1. **Disarmed** initially (`g_watchdogArmed = false`).
2. `sendLaunchProgress(progress, stateCode, isError)` (`hooker/war3hook_ipc.cpp:1627`) calls `launchWatchdogOnProgress(progress, stateCode, isError)`:
   - `isError == true` or `progress >= 255` or `progress < 120` → **Disarm** (`g_watchdogArmed.store(false, release)`).
   - `120 <= progress < 255` and `!isError`:
     - If disarmed, OR `progress != prevProgress` (strictly advancing, or new launch cycle restarting at a smaller `progress >= 120`): update `g_watchdogProgress`, `g_watchdogStateCode`, `g_watchdogLastAdvanceMs = GetTickCount64()`, and arm (`g_watchdogArmed = true`).
     - Repeated reports at the exact same `progress` do **not** reset the timer.
3. Dedicated poll thread (`launchWatchdogThreadProc`) waits on `WaitForSingleObject(g_watchdogStopEvent, 500)` — zero busy-waiting; started in `DllMain(DLL_PROCESS_ATTACH)` (`startLaunchWatchdog()`), cleanly stopped in `DllMain(DLL_PROCESS_DETACH)` (`stopLaunchWatchdog(lpReserved == NULL)`).
4. When `armed && (GetTickCount64() - lastAdvanceMs) >= 15000`:
   - Atomically disarms via `g_watchdogArmed.exchange(false, acq_rel)` (guarantees **at most once** firing).
   - If `isSilentMode() && g_gameConnectDialogVtablePatched && isReadable(g_gameConnectDialogVtable_RenderAddress, sizeof(DWORD))`: calls `modifyGameConnectDialogVtableRenderAddress(false)` to restore the original ConnectDialog render vtable entry.
   - Writes Hooker log:
     `⏱ [LaunchWatchdog] 启动阶段超时: progress=<p> stateCode=<code> elapsedMs=<ms> silent=<0|1> restoredConnectDialog=<0|1>`
   - Calls `sendLaunchProgress(stalledProgress, 124, true)` once.

#### Thread Safety Analysis
- **Shared state**: `g_watchdogArmed`, `g_watchdogProgress`, `g_watchdogStateCode`, `g_watchdogLastAdvanceMs` are all `std::atomic` with `acquire`/`release` ordering; `exchange(false, acq_rel)` prevents duplicate firing even if `sendLaunchProgress` races with the poll tick.
- **Vtable restoration from watchdog thread**: `g_gameConnectDialogOriginalRenderAddress` is immutable once captured during `hookGameConnectDialogVtable_`. On x86, writing an aligned 32-bit `DWORD` vtable slot is hardware-atomic (`VirtualProtect` → aligned `DWORD` write → `VirtualProtect`). While stalled after Code 305, the game thread only *reads* that vtable slot per frame, so restoring it is race-free and immediately makes the ConnectDialog visible on the next frame.
- **DLL unload**: `stopLaunchWatchdog(lpReserved == NULL)` sets `g_watchdogStopEvent`; on `FreeLibrary` (`lpReserved == NULL`) it waits up to 2000 ms for the thread to exit cleanly; on process termination (`lpReserved != NULL`) it signals without blocking inside `DllMain`.

#### Launcher Reaction to `LSC_ERR_TIMEOUT (124, isError=true)` & Missing Link
Trace in `War3Launcher`:
1. `NetworkManager.cpp:6918-6958` (`case MSG_TYPE_SYNC_LAUNCH_PROGRESS:`) → calls `NetworkManager::sendLaunchProgress(progress, 124, true, userName, roomName)`.
2. `NetworkManager.cpp:2801-2808`: because `isError == true`, calls `RoomManager::instance().setIsLaunchFailed(true, "IPC Progress Error Reported")`.
3. `NetworkManager.cpp:2811, 2881`: since `RoomManager::isLaunching()` is still `true`, sends `C_S_UPDATE_PROGRESS` to War3Bot.
4. War3Bot broadcasts `S_C_UPDATE_PROGRESS` back → `NetworkManager.cpp:4706-4829` writes status to `sharedData->player_progress_status1[i]`, mapping `124` to `"游戏响应超时 (可能卡在黑屏)"` (`NetworkManager.cpp:9766-9767`).
5. **What is MISSING on the Launcher side (untouched in Batch 5a per spec)**:
   - `RoomManager::setIsLaunchFailed(true)` only sets `m_lastTransitionError` and emits `isLaunchFailedChanged(true)`. It does **not** transition `RoomPhase` out of `RoomPhase::Launching` and does **not** exit `m_isLaunchProtecting` (which stays active until War3 exits or 120s `MSG_STOP_PROTECTION`).
   - In `components/RoomComponent.qml:5062, 5118, 5150, 5169, 5189`, `RoomManager.isLaunchFailed` switches the launch button text to red `"重新启动"`, **but** `animationType` (`RoomComponent.qml:5201-5207`) does **not** check `RoomManager.isLaunchFailed` — because `isLaunching` / `isGameRunning` stay `true`, the spinner/breath animation keeps running.
   - **Recommended 5b fix** (for Claude to decide): in `RoomComponent.qml:5201`, return `0` when `RoomManager.isLaunchFailed` is `true` (stopping the spinner immediately while keeping launch protection alive so the user can close War3 and click "重新启动"); optionally also expose a clear error banner with `"游戏响应超时"`.

#### Other `ret4`-Patched UIs (Untouched in 5a)
- BattleNetMain (progress `150`, `g_gameBattleNetMainVtablePatched`)
- BattleNetChatVtable1 (progress `175`, `g_gameBattleNetChatVtable1Patched`) and BattleNetChatVtable2 (`g_gameBattleNetChatVtable2Patched` — note pre-existing bug: `war3hook_ui.cpp:4555` omits setting `g_gameBattleNetChatVtable2Patched = true`)
- BattleNetJoin (progress `210`, `g_gameBattleNetJoinVtable_Patched`)
- BattleNetRoom (progress `245`, `g_gameBattleNetRoomVtable_Patched`)
- **Behavior on timeout today**: If the pipeline stalls at 150 / 175 / 210 / 245, the watchdog still fires after 15 s, logs the timeout, and sends `LSC_ERR_TIMEOUT (124, isError=true)`, but those 4 UIs remain hidden (`ret4`) until War3 is closed (or until 5b extends restoration to their vtables).

### G3b. `getModuleSize` Readability Check & `hooker/` `catch (...)` / `GetTickCount() + delay` Audits

#### `getModuleSize` (`hooker/war3hook_process.cpp:681-715`)
Replaced C++ `try / catch (...)` (which cannot catch Win32 SEH access violations under MSVC `/EHsc` or MinGW) with Hooker's existing `isReadable(ptr, size)` checks on `IMAGE_DOS_HEADER`, `e_lfanew` bounds (`(0, 0x100000]`), and `IMAGE_NT_HEADERS`, logging `⚠ [getModuleSize] ...` and returning `0` on failure.

#### Complete `hooker/` `catch (...)` Inventory (Non-AI, Remaining 3 — Untouched)
1. `hooker/war3hook.cpp:272` (`ENABLE_PERFORMANCE_MONITOR`): wraps `hookPerformanceWriteReportFile` / `hookPerformanceBuildReport` (`std::string`/`std::vector`/file stream) — **can catch** intended C++ exceptions.
2. `hooker/war3hook.cpp:551` (`ENABLE_PERFORMANCE_MONITOR`): wraps `hookPerformanceFinishFrame` / `RecordSample` / `AttributeSample` (STL containers) — **can catch** intended C++ exceptions.
3. `hooker/war3hook.cpp:641` (`ENABLE_PERFORMANCE_MONITOR`): wraps `new HookPerformanceParameter[...]` in `~HookPerformanceScope()` — **can catch** `std::bad_alloc` as intended.

#### Complete `hooker/` `GetTickCount() + delay` Inventory (Non-AI — Untouched)
1. `hooker/war3hook_threads.cpp:511`: `g_buybackReadyTick[index] = GetTickCount() + (360 * 1000);` — 32-bit deadline, **no runtime bug today** because `g_buybackReadyTick` is never read anywhere (only registered in debug tables `war3hook_game.cpp:787, 2945`).
2. `hooker/war3hook_threads.cpp:2046`: `req.nextTick = GetTickCount() + delay;` — **wrap-safe** because it is compared at `war3hook_threads.cpp:2014` via signed difference `static_cast<LONG>(now - r.nextTick) >= 0`.
*(Note: `war3hook_process.cpp:218` `(GetTickCount() - startTime) < timeoutMs` uses unsigned subtraction and is already wrap-safe.)*

---

## G4. Cross-Repo Default Port Constants (`g4-bot-ports.diff`, `g4-launcher-ports.diff`)

### Shared Constants Added (Byte-for-Byte Identical in `War3Bot/include/protocol.h` & `War3Launcher/Protocol.h`)
```cpp
constexpr quint16 DEFAULT_BNET_PORT           = 6112; // PvPGN / bnetd & War3 默认通信端口
constexpr quint16 DEFAULT_BOT_HOST_PORT_START = 6113; // War3Bot 建房随机监听端口池起始端口
constexpr quint16 DEFAULT_BOT_CONTROL_PORT    = 6116; // War3Bot 控制服务默认 TCP/UDP 端口
constexpr quint16 DEFAULT_REMOTE_CONTROL_PORT = 6120; // War3Launcher RemoteControl 本地默认端口
```
- **Meaning of `6113`**: Default `bots/port_start` in `War3Bot` — starting port of the random TCP/UDP game-host listen port pool (`6113..7113`), starting immediately above War3's default `6112`. (`War3Launcher` has 0 code references to `6113`, only a comment at `hooker/war3hook_net.cpp:368`.)
- **Verified SHA256 (both files identical)**: `58574DC51DAA1CF3747FAF2EBABAFC79D12B6037F088C727A9B11F0632C4F039`.

### Port Literal Audit Table

#### War3Bot — Replaced (32 code occurrences across 10 files)
- `include/aicontrolmanager.h:124` (6116), `include/botmanager.h:400` (6112), `include/client.h:993,995` (6112, 6116), `include/netmanager.h:270,271` (6116, 6112), `include/war3bot.h:316,317,321,326` (6116, 6112, 6112, 6113)
- `src/aicontrolmanager.cpp:78,95` (6116), `src/botmanager.cpp:226` (6112), `src/client.cpp:198,199,413,6131,6141,6186,6453` (6112/6116/6113)
- `src/main.cpp:471` (CLI default arg `"6116"` → `QString::number(...)`), `837,838,940,1016` (6116, 6112)
- `src/war3bot.cpp:224,225,232,251,667,783,798,804,811,928,1050,1157,1410` (6116/6112/6113)

#### War3Bot — Kept (Logs / Comments / QML / INI / Templates / Docs)
- `src/main.cpp:471` (help string), `556,558,579,589,599` (INI template text), `843` (comment)
- `src/client.cpp:414,6438` (logs); `src/war3bot.cpp:780,785,812,826` (logs/comments)
- `main.qml:2092,2889` (QML fallback values); `config/war3bot.ini`, `config/war3bot.service`, `install.sh`, `README.md`, `docs/`, `war3files/`

#### War3Launcher — Replaced (36 code occurrences across 11 files)
- `GlobalConfig.cpp:391` (6116)
- `detectors/NetworkDetector.cpp:164,166,168,481` (6116 x3, 6112)
- `managers/AiControlManager.h:347,353,397` (6112, 6116, 6120)
- `managers/AiControlManager.cpp:2152,2202,2219,2221,2231,3076,3391,3397,3415,3583` (6112, 6116, 6120)
- `managers/ClientManager.h:90,195` (6112); `managers/ClientManager.cpp:259,269,762,2099` (6112, 6116)
- `managers/NetworkManager.h:461,571,577` (6116); `managers/NetworkManager.cpp:105,123,7017,7027,7053,8123` (6116)
- `managers/NetworkManager_Turn.cpp:755` (6112); `managers/RoomManager.cpp:1617` (6112); `monitors/GameMonitor.cpp:281` (6112)

#### War3Launcher — Kept (Logs / Comments / QML / INI / Hooker / Scripts / AI Map Coords)
- `hooker/war3hook_net.cpp:371` (`original_port == 6112` — Hooker intentionally does not include `Protocol.h`; see 未合并项)
- `components/LoginComponent.qml:1272` (QML); `debugConfig.ini:199,205,230` (INI); `scripts/ai_control.ps1`, `scripts/axe_test_game.ps1` (PS scripts)
- Logs/comments: `GlobalConfig.h:139`, `detectors/NetworkDetector.cpp:463`, `managers/AiControlManager.h:33`, `managers/ClientManager.cpp:265`, `managers/IpcManager.cpp:214`, `managers/NetworkManager.cpp:8119,9543`, `managers/NetworkManager_Turn.cpp:758`, `monitors/GameMonitor.cpp:261`, `shared/SharedMemory.h:922`, `hooker/war3hook_jass.cpp:3902`, `hooker/war3hook_net.cpp:367,368,376`
- Map coordinates (`-6112.0f` in `hooker/war3hook_ai_*.inl`)

---

## 未合并项 (Unmerged Items)

1. **G1 — `war3hook_process.cpp:4600-4605` `extractMapNameFromHostCommand` (`// 临时使用 6.83`)**: Code untouched per spec; dead at runtime while `SET_NET_ROUTER_TO_CLIENT` is disabled.
2. **G3a — Launcher-side reaction to `LSC_ERR_TIMEOUT`**: Untouched per spec; `RoomComponent.qml:5201` spinner/breath animation does not check `RoomManager.isLaunchFailed` and `m_isLaunchProtecting` stays active until War3 exits or 120s.
3. **G3a — Other 4 `ret4`-patched UIs (150, 175, 210, 245)**: Not restored on timeout in 5a; deferred to 5b decision.
4. **G3b — 3 `ENABLE_PERFORMANCE_MONITOR` `catch (...)` & 2 `GetTickCount() + delay` sites**: Audited only; not modified per spec.
5. **G4 — `hooker/war3hook_net.cpp:371` (`original_port == 6112`)**: Hooker does not include `Protocol.h` (which depends on Qt's `quint16`/`Q_ENUM`-style types); kept as literal `6112`.
6. **G4 — QML (`main.qml`, `LoginComponent.qml`), INI templates (`main.cpp:556-599`, `debugConfig.ini`), PowerShell scripts**: Kept as literal values per spec.

---

## Affected Files

- **War3Bot (`6f7f1f4` + G1 + G2 + G4)**: `include/bot.h`, `include/botconfig.h` (new), `include/botmanager.h`, `include/client.h`, `include/netmanager.h`, `include/protocol.h`, `include/aicontrolmanager.h`, `include/war3bot.h`, `src/aicontrolmanager.cpp`, `src/bot.cpp`, `src/botconfig.cpp` (new), `src/botmanager.cpp`, `src/client.cpp`, `src/dbadminprovider.cpp`, `src/main.cpp`, `src/netmanager.cpp`, `src/testresultsprovider.cpp`, `src/war3bot.cpp`.
- **War3Launcher (`c345b11` + G1 + G3 + G4)**: `CMakeLists.txt`, `Protocol.h`, `GlobalConfig.cpp`, `detectors/NetworkDetector.cpp`, `hooker/war3hook.h`, `hooker/war3hook.cpp`, `hooker/war3hook_internal.h`, `hooker/war3hook_ipc.cpp`, `hooker/war3hook_overlay.cpp`, `hooker/war3hook_process.cpp`, `hooker/war3hook_watchdog.cpp` (new), `managers/AiControlManager.h`, `managers/AiControlManager.cpp`, `managers/ClientManager.h`, `managers/ClientManager.cpp`, `managers/NetworkManager.h`, `managers/NetworkManager.cpp`, `managers/NetworkManager_Ipc.cpp`, `managers/NetworkManager_Turn.cpp`, `managers/RoomManager.h`, `managers/RoomManager.cpp`, `monitors/GameMonitor.cpp`.

---

## Residual Risks
- **G3a**: If a user's machine takes >15 s on a single post-120 Battle.net step (e.g., extreme network stall or debugger pause), the watchdog will fire, restore ConnectDialog, and report `LSC_ERR_TIMEOUT (124)`. Based on 1227 local samples (post-120 max 0.3 s), 15 s provides a 50x safety margin.
- **G2**: If someone runs `War3Bot` from a different working directory containing an older `config/war3bot.ini`, previously `Client`/`DbAdmin`/`TestResults` silently read `<exeDir>/config/war3bot.ini` while `main.cpp` read `<cwd>/config/war3bot.ini`. Now all modules consistently read the single `BotConfig::iniPath()` chosen by `main.cpp`.
