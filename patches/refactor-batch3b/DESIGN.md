# Batch 3b Design Document (RF-12 Remaining 5 Lifecycle State Groups)

- **Baseline**: `War3Launcher main@2b35853`, `workspace main@6d750d5` (`War3Bot` untouched)
- **Date**: 2026-12-08
- **Scope**: E1–E5 (`War3Launcher` 5 lifecycle flag groups + test hooks) and E6 (`Scripts/Test-Batch3b.ps1`)
- **Full Audit Matrix**: see `STATE-MAP.md` in this directory

---

## 1. Design Summary per Deliverable

### E1: `MainUIFunction::m_deferLaunchErrors` → RAII Scope Guard (`e1-launcher-deferguard.diff`)
- **Problem**: Manual `m_deferLaunchErrors = true; ... m_deferLaunchErrors = false;` around `launchGameWithPreciseInjection()` risks leaving error popups permanently suppressed if an early return, exception, or re-entrant call occurs (notably `launchGameWithPreciseInjection()` invokes `QCoreApplication::processEvents()` at `MainUIFunction.cpp:886`).
- **Design**:
  - Added nested RAII guard `MainUIFunction::LaunchErrorDeferScope` (`Q_DISABLE_COPY_MOVE`) backed by an integer nesting counter `int m_deferLaunchErrorDepth = 0`.
  - Constructor increments `m_deferLaunchErrorDepth`; destructor decrements it (clamped at 0).
  - `isDeferringLaunchErrors()` returns `m_deferLaunchErrorDepth > 0`.
- **Behavioral Equivalence**: 0 early returns existed between lines 481 and 485; the scope guard preserves exact suppression semantics while adding exception-safety and re-entrancy safety.

### E2: `ClientManager::m_isRegistering` → Orthogonal `AuthFlow` (`e2-launcher-authflow.diff`)
- **Problem**: `m_isRegistering` was a loose boolean paired with `AuthState` across 4 shared handshake states (`Disconnected`, `AwaitInfo`, `AwaitCheck`, `AwaitAccount`).
- **Why NOT merged into `AuthState`**: As proven in `STATE-MAP.md §2`, the Battle.net SRP3 handshake states (`AwaitInfo`, `AwaitCheck`, `AwaitAccount`) are shared between login and registration. Merging would duplicate 4 states and complicate disconnect/reconnect paths.
- **Design**:
  - Introduced `enum class AuthFlow : quint8 { Login = 0, Register = 1 }` (`Q_ENUM`) with `authFlow()` and `static QString authFlowToString(AuthFlow)`.
  - Replaced `m_isRegistering` with `m_authFlow = AuthFlow::Login`.
  - `registerAccount()` sets `m_authFlow = AuthFlow::Register`; `login()` and `resetAuthFlow()` reset it to `AuthFlow::Login` on completion, error, or disconnect so `registerResult` is emitted at most once per registration attempt and never leaks into subsequent logins.

### E3: `NetworkManager` Server-Switch Flags → Two Orthogonal State Machines (`e3-launcher-serverswitch.diff`)
- **Problem**: 3 loose booleans (`m_isBotSwitching`, `m_pendingBotSwitchAfterRoom`, `m_roomServerSwitchPending`) plus 6 companion fields (`m_targetBotServer`, `m_pendingBotSwitchName`, `m_pendingBotSwitchIp`, `m_pendingBotSwitchPort`, `m_roomServerSwitchTarget`, `m_roomServerSwitchFallbackIp`) had no unified reset guarantee on `Idle`, and `NetworkManager.cpp:4134` explicitly relies on lobby `/bots` switch and in-room `switchServerForRoom` being able to overlap.
- **Design**:
  - **Bot switch axis**: `enum class BotSwitchState : quint8 { Idle = 0, PendingAfterRoom = 1, Switching = 2 }` + `struct PendingBotSwitch { QString targetServer; QString pendingName; QString pendingIp; quint16 pendingPort = 0; void clear(); }`.
  - **Room server switch axis**: `enum class RoomServerSwitchState : quint8 { Idle = 0, Pending = 1 }` + `struct RoomServerSwitchTarget { QString targetServer; QString fallbackIp; void clear(); }`.
  - Centralized transitions (`setBotSwitchIdle()`, `setRoomServerSwitchIdle()`, etc.) guarantee companion fields are always cleared upon returning to `Idle`.
  - Lock-free atomic shadow (`std::atomic<quint8>` packed state) powers `serverSwitchProbeSummary()` for safe cross-thread reads from `probe` without adding any mutex or `Qt::BlockingQueuedConnection`.
  - Probe summary values: `Idle`, `BotPending`, `BotSwitching`, `RoomPending`, `BotPending+RoomPending`, `BotSwitching+RoomPending`.

### E4: `RoomManager::m_isGameRunning` + `m_isWar3Exiting` → `War3ProcessState` (`e4-launcher-war3process.diff`)
- **Problem**: Two booleans (`m_isGameRunning`, `m_isWar3Exiting`) could theoretically be simultaneously `true`, were unprotected against cross-thread reads (`NetworkManager.cpp:6438, 11922`), and `RoomManager.isGameRunning` was directly writable from QML in 11 sites across `RoomComponent.qml`.
- **Why NO `Launching` value in `War3ProcessState`**: Launch lifecycle is already owned by `RoomPhase::Launching` and `LaunchSubState` (orthogonal to whether `war3.exe` is currently running or exiting).
- **Design**:
  - `enum class War3ProcessState { Stopped = 0, Running = 1, Exiting = 2 }` (`Q_ENUM`), guarded by `m_stateLock` (`QReadWriteLock`).
  - `isGameRunning()` derived as `war3ProcessState() == War3ProcessState::Running`; `isWar3Exiting()` derived as `war3ProcessState() == War3ProcessState::Exiting`.
  - `Q_PROPERTY(bool isGameRunning READ isGameRunning NOTIFY isGameRunningChanged)` is now **read-only** in QML; all 11 direct QML writes in `RoomComponent.qml` were replaced with `Q_INVOKABLE` `markWar3Running(source)` / `markWar3Stopped(source)`.
  - **Critical Invariant 1 (No Exiting Clobber)**: `setIsGameRunning(false)` / `markWar3Stopped()` ONLY transitions `Running -> Stopped` and is a no-op in `Exiting`, because `RoomComponent.qml:2602` runs immediately after C++ `handleWar3ProcessExited → beginWar3Exit` in the same `gameStateChanged(false)` dispatch.
  - **Critical Invariant 2 (`cleanup()` Preserves `Exiting`)**: `cleanup()` only transitions `Running -> Stopped`, preserving `Exiting` so `preserveCreateDialog` (`isWar3Exiting() && isCreating()`) remains intact during disconnect/re-login, and emits `war3ProcessStateChanged(Stopped)` + `isGameRunningChanged(false)` when transitioning from `Running`.
  - **Critical Invariant 3 (`singleShot(0)` Deferred Exit End)**: `beginWar3Exit()` retains `QTimer::singleShot(0)` when `ClientManager::isConnected()` so queued disconnect/UI slots still observe `Exiting`.

### E5: `AiControlManager` Automation Guards + Test Hooks (`e5-launcher-aicontrol.diff`)
- **Problem**: `m_running` duplicated active `State` values (requiring 12+ manual `setRunning(...)` sites and a 9-state inequality check in `enableSessionAutoStart()`); `m_waitingPathScan` duplicated `m_state == EnsuringGamePath`; 4 step-completion guards and 2 run-policy flags were scattered across the header.
- **Design**:
  - `isRunning()` is now purely derived via `isActiveState(m_state)` (`WaitingReady..SwitchingServer`). `setState()` detects active-state flips and emits `runningChanged(bool)` before `stateChanged(m_state)`. `startAutomation()` transitions to `WaitingReady` before `emit automationStarted()` and `applyCustomOrPresetServer()`.
  - Deleted `m_running`, `setRunning()`, and `m_waitingPathScan`.
  - Grouped step guards into `struct StepGuards { startHandled, roomReadyHandled, uiPreparedHandled, lobbyCommandHandled }` with `resetAll()` and `resetRoomCycle()`.
  - Grouped run policy into `struct RunPolicy { autoStartGame, holdInRoomOnce; bool shouldAutoStartGame() const; }`.
  - **Test Hooks (`managers/AiTestCommands.cpp`, strictly inside `#ifdef ENABLE_TEST_HOOKS`)**:
    - Extended `probe` by **appending** `war3proc=<Stopped|Running|Exiting> switch=<summary> authflow=<Login|Register>` (all existing keys and ordering preserved).
    - Added 5 RemoteControl test commands: `testregister`, `testregstatus`, `testswitch`, `testcreateview`, `testwar3exit`.
    - Verified `ENABLE_TEST_HOOKS=OFF` binary contains **0** occurrences (ASCII and UTF-16LE) of all old and new test command strings.

---

## 2. State Combination / Transition Tables

### E4 `War3ProcessState` Transition Table
| From | Trigger | To | Emitted Signals | Notes |
|---|---|---|---|---|
| `Stopped` | `markWar3Running` / `setIsGameRunning(true)` | `Running` | `war3ProcessStateChanged(Running)`, `isGameRunningChanged(true)` | Normal launch/reuse |
| `Running` | `markWar3Stopped` / `setIsGameRunning(false)` | `Stopped` | `war3ProcessStateChanged(Stopped)`, `isGameRunningChanged(false)` | Process stopped |
| `Exiting` | `markWar3Stopped` / `setIsGameRunning(false)` | **`Exiting` (no-op)** | none | Prevents QML clobber |
| `Stopped` / `Running` | `beginWar3Exit()` | `Exiting` | `[isGameRunningChanged(false)]`, `war3ProcessStateChanged(Exiting)`, `isWar3ExitingChanged(true)` | Schedules `singleShot(0)` end if connected |
| `Exiting` | `endWar3Exit()` | `Stopped` | `war3ProcessStateChanged(Stopped)`, `isWar3ExitingChanged(false)` | On reconnect or `singleShot(0)` |
| `Exiting` | `markWar3Running` / `setIsGameRunning(true)` | `Running` | `war3ProcessStateChanged(Running)`, `isWar3ExitingChanged(false)`, `isGameRunningChanged(true)` | Rapid relaunch |
| `Running` | `cleanup()` | `Stopped` | `war3ProcessStateChanged(Stopped)`, `isGameRunningChanged(false)` | Only resets `Running` |
| `Exiting` | `cleanup()` | **`Exiting` (preserved)** | none | Preserves `preserveCreateDialog` |

### E5 New `probe` Fields & RemoteControl Test Commands (`ENABLE_TEST_HOOKS=ON` only)
| Command | Arguments | Purpose |
|---|---|---|
| `probe` | *(none)* | Appends `war3proc=... switch=... authflow=...` to existing output |
| `testregister` | `<user> <pass> [email]` | Resets register tracker and invokes `ClientManager::registerAccount` (password never logged) |
| `testregstatus` | *(none)* | Returns `OK testregstatus count=<N> ok=<0\|1> authflow=<Login\|Register> msg=<...>` |
| `testswitch` | `bot <target>` \| `room <target> [ip]` | Exercises lobby `/bots` switch or in-room `switchServerForRoom` |
| `testcreateview` | `open` \| `close` | Enters/aborts `RoomPhase::Creating` via `beginCreateEdit`/`abortCreateFlow` |
| `testwar3exit` | `begin` \| `end` | Triggers `beginWar3Exit`/`endWar3Exit` for `War3ProcessState` verification |

---

## 3. Compatibility with Existing 83 Assertions in `Scripts/Test-StateRefactor.ps1`

All 83 assertions in `Scripts/Test-StateRefactor.ps1` remain 100% compatible without modification:
1. **`probe` / `room` / `status` backward compatibility**: All existing keys (`phase=`, `launching=`, `gameConn=`, `replacing=`, `roomId=`, `last=`, `fault=`, redirect fields, `inRoom=`, `inGame=`, `creating=`, `host=`, `name=`, `enabled=`, `running=`, `state=`) keep identical names, formats, and positions. New `probe` keys are strictly appended at the end; `ConvertTo-Kv` regex `(\w+)=(\S+)` parses them cleanly without affecting existing lookups.
2. **Log keyword preservation**: Every existing `DebugHelper::recordTreeLog` prefix (`🚩 [War3Exit]`, `🏁 [War3Exit]`, `🛡 [War3Exit]`, `🔄 [AiControl] 状态 ->`, `🎮 [RoomManager] 游戏进程运行状态变更`) is preserved verbatim.
3. **Behavioral invariants preserved**:
   - `start hold` → `swap` → `startgame` and `host [name]` preserve `RunPolicy.holdInRoomOnce` timing.
   - `cleanup()` preserves `RoomPhase::Creating` when `isWar3Exiting()` is true and resets `Running -> Stopped` otherwise.
   - `RoomComponent.qml` `gameStateChanged(false)` can no longer clobber `Exiting -> Stopped`.

---

## 4. Known Residual Risks
- **Live local integration verification not yet run** (by task rules, no services were started/stopped during patch authoring): `Test-Batch3b.ps1`, `Test-StateRefactor.ps1`, and `Start-AiGame.ps1 -Hero cm -Tester Claude` (default & `-Swap "1 7"`) should be run by the reviewer after applying `e1`–`e6` and syncing to `C:\War3Run`.
- **`register` scenario DB residue**: `Test-Batch3b.ps1 -Only register` creates a random `zreg<6-digits>` account in local `D:\War3Server\var\users.db` via `bnetd`; the script intentionally does not touch `users.db` directly.
- **`testswitch` target availability**: In local single-bot setups where only `Test` (`127.0.0.1:6116`) is registered, `testswitch bot Test` / `testswitch room Test 127.0.0.1` exercises the same-server/local switch path; multi-server switch transitions can additionally be tested by passing `-BotSwitchTarget` / `-RoomSwitchTarget`.
