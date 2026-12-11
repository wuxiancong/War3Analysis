# Design Document: `Code:305` Connect-Failure Crash Fix, Launch-Failed Spinner, & Match Server Error (`DESIGN.md`)

- **Base Commit**: `War3Launcher main@faad099` (`War3Bot` and `workspace` untouched)
- **Full Reverse-Engineering Report**: [connect-dialog-ret4-crash.md](file:///D:/Qt/workspace/War3Analysis/analyses/connect-dialog-ret4-crash.md) & [connect-dialog-ret4-crash-mindmap.md](file:///D:/Qt/workspace/War3Analysis/analyses/connect-dialog-ret4-crash-mindmap.md)

---

## G1. Battle.net Connect-Failure Crash Fix (`g1-launcher-connect-dialog.diff`)

### Root Cause & Why Scheme B + Trampoline Fix Was Chosen (Over Scheme A)
Full-version static disassembly across all 11 `game.dll` versions (`1.0.17.5988` .. `1.27.0.52240`) plus minidump analysis of `crash_20261211_055226_665.dmp` & `crash_20261211_055433_309.dmp` established:

1. **Both crash dumps were `1.26.0.6401`** (`SizeOfImage = 0xBB5000`, `ESI = game.dll+0x5B01EF`, matching `1.26.0.6401` byte-for-byte; `1.27.0.52240` is `0xCD8000`).
2. **Scheme A (`ret4` replacement) is NOT needed**: `ConnectDialog` vtable `+0x24` (`CLayoutFrame::UpdatePosition / Render`) — as well as all 4 other `ret4`-patched UIs (`BattleNetMain`, `BattleNetChat1/2`, `BattleNetJoin`, `BattleNetRoom`) — is `void __thiscall (void *)`, **`ret 4`**, with **`EAX` unused by every caller** across all 11 versions. `ret4` is 100% ABI-safe and did not cause the crash.
3. **Actual crash root cause (`hooker/war3hook_lobby.cpp:1045-1050`)**:
   - `hookGameBnetBadPassDialog__()` hooks `DialogShow` (`0x55CEB0` on `1.26.0.6401`) with a hardcoded **5-byte** inline hook (`rva + 5`, `reviseByteSize = 5`).
   - On `1.0.17`–`1.21` and `1.27`, `DialogShow` starts with `55 8B EC 56 57` (**5 bytes**, exact instruction boundary).
   - On **all six `1.22`–`1.26` versions**, `DialogShow` omits the frame pointer and starts with `56 57 8B FA 85 FF` (`push esi; push edi; mov edi, edx; test edi, edi` — **6 bytes**). Copying 5 bytes splits `85 FF` in half so the trampoline executes `56 57 8B FA 85 E9 <rel32>`, where `0x85` swallows the `0xE9` (`jmp`) opcode and corrupts control flow (`EIP = 0x1`, `ESP = 0x0019EFB8`) on **every** non-`ERROR_ID_BADPASSWORD` Battle.net error dialog (including `ERROR_UNABLE_TO_CONNECT` when `bnetd` is stopped).

### Implemented Fix (Root-Cause 5/6-Byte Hook Fix + Scheme B Synergy)
1. **Dynamic 5/6-byte hook sizing in `hookGameBnetBadPassDialog__()`**:
   - Expanded `g_currentBytesForCallGameBnetBadPassDialog__` / `g_originalBytesForCallGameBnetBadPassDialog__` from `[5]` to `[6]` and added `size_t g_reviseSizeForGameBnetBadPassDialog__ = 5`.
   - Checks first byte at `DialogShow`: `0x56` (`1.22`–`1.26`) → `reviseSize = 6` (`rva + 6`); `0x55` (`1.0.17`–`1.21`, `1.27`) → `reviseSize = 5` (`rva + 5`). `unhookGameBnetBadPassDialog__()` uses the stored `reviseSize`.
2. **Immediate ConnectDialog restore & error report (Scheme B)**:
   - Added `LSC_ERR_BATTLENET_CONNECT_FAILED = 439` at the end of `enum LaunchStateCode2` (`shared/SharedMemory.h:495`, no conflicts with existing `400..438`) and mapped it in `NetworkManager::launchErroToString` (`managers/NetworkManager.cpp:9841`) to `tr("连接战网服务器失败")`.
   - In `doSomeThingsBeforeCallGameBnetBadPassDialog__` (`hooker/war3hook_lobby.cpp:1154`), when `!isGameBnetBadPassDialog__Caller(returnAddress)` and `g_gameConnectDialogVtablePatched` is `true`:
     - Calls `modifyGameConnectDialogVtableRenderAddress(false)` (safe: runs synchronously on the War3 main UI thread inside `DialogShow`, same thread that reads/writes the vtable).
     - Logs `🚨 [ConnectDialog] 战网错误弹窗触发 (ret=0x%p)，已还原连接弹窗虚表并上报连接失败`.
     - Calls `sendLaunchProgress(120, LSC_ERR_BATTLENET_CONNECT_FAILED, true)`.
     - Returns `0` so original `DialogShow` executes cleanly via the fixed 6-byte (or 5-byte) trampoline and displays the real Battle.net connection error dialog to the user.
3. **Watchdog & Normal-Flow Preservation**:
   - `sendLaunchProgress(..., isError = true)` automatically disarms `war3hook_watchdog.cpp` (so the 15 s timeout will not fire redundantly; the watchdog remains active as a fallback for silent hangs that never invoke `DialogShow`).
   - Normal (successful) login never invokes `DialogShow`, so the progress sequence `100 → 105 → 120 → ... → 250` is 100% unchanged.

---

## G2. Stop Launch Button Spinner on Launch Failure (`g2-launcher-launch-failed-spinner.diff`)

### Fix
In `components/RoomComponent.qml:5201` (`roomActionButton.animationType`), added:
```qml
if (RoomManager.isLaunchFailed)
    return 0;
```
before `showRunningBreath` (6) and `isLaunching || isReplacingSlot || isVersionSwitching` (5). Launch protection (`m_isLaunchProtecting`) and `RoomPhase` are untouched.

### `isLaunchFailed` Lifecycle & Reset Verification
`RoomManager::isLaunchFailed()` returns `!m_lastTransitionError.isEmpty()`.
- **Set to `true` (4 places)**: `MainUIFunction::reportLaunchError` (`:238`), `NetworkManager::sendLaunchProgress` on `isError=true` (`:2792`), `RoomManager::handleWar3ProcessExited` (`:286`), `RoomManager::notifyLaunchStopped(true)` (`:3080`).
- **Reset to `false` (7 places)**:
  1. `RoomComponent.qml:1340` (`handleReadyAction` retry click → `clearLaunchFailed`)
  2. `MainUIFunction.cpp:134` (`launchGame` → `setIsLaunchFailed(false)`)
  3. `RoomManager.cpp:2984` (`transition` to `RoomPhase::Launching` → covers `requestStartLaunch`, `setIsLaunching(true)`, `beginReplaceSlot`, `onStartWar3Received`, `launchGameTimer`)
  4. `RoomManager.cpp:3123` (`setIsLaunching(true)` in Lobby)
  5. `RoomManager.cpp:2961-2966` (leaving room transition)
  6. `RoomManager.cpp:461, 597-599` (`cleanup`)
  7. `RoomManager.cpp:1770, 1778-1781` (`onNetworkDisconnected`)
- **Conclusion**: Every subsequent normal launch or retry clears `isLaunchFailed` before entering `Launching`, so `animationType === 5` (spinner) reappears normally on the next launch.

---

## G3. Emit `NetworkManager::errorReceived` to Stop Matchmaking on Server Error (`g3-launcher-match-server-error.diff`)

### Fix & Placement
Added `emit errorReceived(static_cast<int>(code), errorMsg);` in `NetworkManager::handleErrorResponse` (`managers/NetworkManager.cpp:6367`) right **before** `// 1. 致命异常捕获与会话重置` (lines `6367–6400`), after `ERR_OK`, stale room-scoped filtering, and `ERR_ROOM_EXPIRED`.
- **Why this exact position**: `ERR_INVALID_SESSION (30)` has an early `return;` at line `6399`. Placing `emit errorReceived` before line `6367` ensures `code === 30` reaches `RoomManager::serverErrorReceived` (`Qt::QueuedConnection`, `RoomManager.cpp:227-230`) → `MatchComponent.qml::onServerErrorReceived`.
- **Zero side effects**: Does not modify any existing log line, popup, or non-match error path.

### Error Code Cross-Check (`MatchComponent.qml:1752` vs `War3Bot`)

| Code | Enum (`Protocol.h`) | Sent by `War3Bot` during matchmaking? | Should stop matching? | Notes |
|---:|---|---|---|---|
| **3** | `ERR_ALREADY_IN_GAME` | Yes (`matchmanager.cpp:294`) | **Yes** | Enqueue rejected (player in game) |
| **4** | `ERR_ALREADY_IN_ROOM` | Yes (`matchmanager.cpp:302`) | **Yes** | Enqueue rejected (player in room) |
| **9** | `ERR_MAP_NOT_SUPPORTED` | Yes (`matchmanager.cpp:251`) | **Yes** | Unsupported match mode |
| **23** | `ERR_BANNED_USER` | Yes (`matchmanager.cpp:286`) | **Yes** | User/HWID banned |
| **30** | `ERR_INVALID_SESSION` | Yes (`matchmanager.cpp:247,278`; `netmanager.cpp:2555,2674,2704`) | **Yes** | Session invalid/expired |
| **32** | `ERR_NOT_IN_QUEUE` | Yes (`matchmanager.cpp:365,421`) | **Yes** | Server confirms not in queue; resyncs local UI |
| **34** | `ERR_PARTY_NOT_SUPPORTED` | No (legacy enum only, never sent) | Harmless | Kept in QML per spec |
| **35** | `ERR_MATCH_COOLDOWN` | Yes (`matchmanager.cpp:310`) | **Yes** | Player in match cooldown |

**Codes NOT in QML stop list (verified)**:
- `31` (`ERR_ALREADY_IN_QUEUE`) and `33` (`ERR_MATCH_PROPOSAL_INVALID`): correctly excluded (player is still in server queue).
- `29` (`ERR_DUPLICATE_CLIENTID`): resets ClientId & re-registers; not currently in `MatchComponent.qml`'s list (left untouched per spec; Claude may decide whether to add `29` later).

---

## 未合并项 (Unmerged Items)
1. **Other 4 `ret4`-patched UIs (`BattleNetMain` 150, `BattleNetChat1/2` 175, `BattleNetJoin` 210, `BattleNetRoom` 245)**: Verified ABI-safe (`ret 4`, `void`) across all 11 versions; visibility restoration on timeout and `war3hook_ui.cpp:4555` missing `g_gameBattleNetChatVtable2Patched = true` left untouched per spec.
2. **`MatchComponent.qml` error code list (`34` unused, `29` absent)**: Left untouched per spec ("不要改 QML 里的列表").
3. **AI files (`hooker/war3hook_ai*`)**: Untouched.

---

## Affected Files (`War3Launcher@faad099`)
- `hooker/war3hook_internal.h` (G1)
- `hooker/war3hook_offsets.cpp` (G1)
- `hooker/war3hook_lobby.cpp` (G1)
- `shared/SharedMemory.h` (G1)
- `managers/NetworkManager.cpp` (G1, G3)
- `components/RoomComponent.qml` (G2)

---

## Residual Risks
- **G1**: If a non-BadPassword Battle.net error dialog appears during silent connect on `1.22`–`1.26`, `DialogShow` now runs cleanly via the 6-byte trampoline and immediately reports `LSC_ERR_BATTLENET_CONNECT_FAILED (439)`. If a stall occurs *without* `DialogShow` ever being called (e.g. hung socket), the 15 s watchdog (`war3hook_watchdog.cpp`) remains active as fallback.
- **G2**: If an IPC error sets `isLaunchFailed = true` while `Launching`, and War3 somehow still enters `InGame` without another `Launching` transition, `m_lastTransitionError` is not cleared by the `Launching → InGame` transition (benign: in `InGame` the button already hides launch progress).
