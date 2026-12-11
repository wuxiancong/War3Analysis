# Batch 4a Patch Stack — Apply, Build, Screenshot & Regression Guide

- **Target Baselines**:
  - `War3Launcher`: `main@79e9cd5` (`f1`–`f3`)
  - `War3Bot`: `main@af392f6` (`f4`–`f8`)
  - `workspace`: `main@09fff31` (`f9`)

---

## 1. Deliverables

| File | Target Repo | Description |
|---|---|---|
| `f1-launcher-settings-tabs.diff` | `War3Launcher` (`79e9cd5`) | Extract `SettingsPathTab.qml` & `SettingsAboutTab.qml` from `SettingsComponent.qml` |
| `f2-launcher-room-qml.diff` | `War3Launcher` (on F1) | Extract `FloatingPulseButton.qml` (6 sites) & `CreateRoomDialog.qml` from `RoomComponent.qml` |
| `f3-launcher-network-split.diff` | `War3Launcher` (on F2) | Split `NetworkManager.cpp` → `NetworkManager_Turn.cpp` (16 fns) + `NetworkManager_Ipc.cpp` (1 fn) |
| `f4-bot-darkmodal.diff` | `War3Bot` (`af392f6`) | Extract `components/DarkModalDialog.qml` across 5 dialogs in `main.qml` |
| `f5-bot-client-split.diff` | `War3Bot` (on F4) | Split `client.cpp` → `client_bncs.cpp` (1 fn) + `client_w3gs_codec.cpp` (16 fns); sensitive signing blocks untouched |
| `f6-bot-w3gswriter.diff` | `War3Bot` (on F5) | Add `include/w3gswriter.h`, replace 9 backfill builders in `client_w3gs_codec.cpp` |
| `f7-bot-senderror.diff` | `War3Bot` (on F6) | Add `NetManager::sendError`/`sendNotice`, unify 56 equivalent call sites (`netmanager.cpp` 7 + `botmanager.cpp` 49) |
| `f8-bot-privateip.diff` | `War3Bot` (on F7) | **Empty diff** — War3Bot's 2 `isPrivateOrLocalIp` functions differ on `isNull()` & IPv6 ULA/link-local (see `DESIGN.md`) |
| `f9-workspace-protocolsync.diff` | `workspace` (`09fff31`) | Extend `Scripts/Check-ProtocolSync.ps1` with `commandNeedInRoom` sync check |
| `MOVE-CHECK.md` | docs | SHA-256 hash table for all 34 moved C++ functions + QML external-reference lists |
| `W3GS-BYTES.md` | docs | 17/17 byte-for-byte comparison results for F6 |
| `tools/test_w3gs_bytes.cpp` | tool | Standalone Qt5 byte-comparison harness source |
| `DESIGN.md` | docs | Design decisions, F7 site table, F8 matrix, F9 findings, unmerged items |
| `README.md` | docs | This guide |

---

## 2. Applying Patches (in order)

```powershell
$p = 'D:\Qt\workspace\War3Analysis\patches\refactor-batch4a'

# 1. War3Launcher (f1 -> f2 -> f3 on 79e9cd5)
git -C D:\Qt\workspace\War3Launcher apply "$p\f1-launcher-settings-tabs.diff"
git -C D:\Qt\workspace\War3Launcher apply "$p\f2-launcher-room-qml.diff"
git -C D:\Qt\workspace\War3Launcher apply "$p\f3-launcher-network-split.diff"

# 2. War3Bot (f4 -> f5 -> f6 -> f7 on af392f6; f8 is intentionally empty)
git -C D:\Qt\workspace\War3Bot apply "$p\f4-bot-darkmodal.diff"
git -C D:\Qt\workspace\War3Bot apply "$p\f5-bot-client-split.diff"
git -C D:\Qt\workspace\War3Bot apply "$p\f6-bot-w3gswriter.diff"
git -C D:\Qt\workspace\War3Bot apply "$p\f7-bot-senderror.diff"

# 3. workspace (f9 on 09fff31)
git -C D:\Qt\workspace apply "$p\f9-workspace-protocolsync.diff"
```

---

## 3. Compile Commands & Verified Results (Sparse Worktrees on C:)

### War3Launcher (ON & OFF)
```powershell
cmake -S <launcher-src> -B <build-dir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=ON
cmake --build <build-dir> --target War3Launcher -j 8
# Delete ON build dir, then OFF build:
cmake -S <launcher-src> -B <build-dir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=OFF
cmake --build <build-dir> --target War3Launcher -j 8
```
- Verified in sparse worktree (`79e9cd5`, excluding `versions/`): F1 (ON), F2 (ON), F3 (ON), and full F1–F3 (OFF) all **PASS (0 errors, 0 new warnings)**; `qmllint` exit **0**; sequential `git apply` exit **0** with 0 whitespace warnings.

### War3Bot
```powershell
cmake -S <bot-src> -B <build-dir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019
cmake --build <build-dir> -j 8
```
- Verified in sparse worktree (`af392f6`, excluding `updates/` & `deploy/`): F4, F5, F6, F7 all **PASS (0 errors, 0 new warnings)**; `qmllint` exit **0**; `tools/test_w3gs_bytes.cpp` **17/17 byte-for-byte match**; sequential `git apply` exit **0**.

---

## 4. Before / After Screenshot Checklist (For Claude)

### War3Launcher (`Scripts\Invoke-LauncherCommand.ps1`)
1. **Settings — Basic / Path Tab (F1)**: `ui tab 4` → `ui settingstab 0` → `ui screenshot <out>\settings_path.png`
2. **Settings — Updates / Version Tab (F1)**: `ui settingstab 6` → `ui screenshot <out>\settings_about.png`
3. **Create Room Modal Dialog (F2)**: `ui tab 1` → `testcreateview open` → `ui screenshot <out>\create_room_dialog.png` → `testcreateview close`
4. **In-Room Pulsing Floating Buttons (F2)**: Enter room (`start hold` or `host B4A_SHOT`), wait `inRoom=1` → `ui screenshot <out>\room_floating_btns.png` → `leave`

### War3Bot (IPC via `Send-BotIpc` in `Test-Batch2Concurrency.ps1`)
1. **Main Tabs Smoke (F4)**: `ui tab 0` → `ui screenshot <out>\bot_tab0.png`
2. **5 Dark Modal Dialogs (F4)**:
   - `startupIdentityDialog`: Shown automatically on fresh `War3Bot` startup.
   - `stopConfirmDialog` / `exitConfirmDialog`: Click toolbar Stop / window Close (or add Bot IPC `ui dialog stop|exit` in `main.cpp`).
   - `massDisconnectDialog` / `botDisconnectDialog`: Triggered by `onMassDisconnectDetected` / bot row disconnect (for automated screenshot without fault injection, add Bot IPC `ui dialog massdisconnect|botdisconnect` in `main.cpp`).

---

## 5. Regression Verification Reasoning (Why All 5 Suites Stay Green)

1. **`Scripts\Test-StateRefactor.ps1 -Tester Claude` (83 assertions)**: Zero changes to `RoomManager`, `IpcManager`, `MainUIFunction`, `ClientManager`, `AiControlManager`, `probe`/`room`/`status` formats, or log text. F3 moved `dispatchIpcBufferMessage` with identical SHA-256; F2 preserved all `RoomManager.isCreating`/`isCreateProcessing` bindings verbatim.
2. **`Scripts\Test-Batch3b.ps1` (31 assertions)**: Zero changes to `AuthFlow`, `BotSwitchState`/`RoomServerSwitchState`, `War3ProcessState`, or `AiTestCommands.cpp`. `testcreateview open/close` exercises `CreateRoomDialog.qml` with identical bindings.
3. **`Scripts\Test-Batch2Concurrency.ps1` (S1–S8)**: F5 moved `handleBNETTcpPacket` and W3GS builders with identical SHA-256; F6 verified 17/17 byte-for-byte W3GS parity; F7's `sendError`/`sendNotice` delegate directly to `sendMessageToClient` with identical bytes and log lines (`⏭ [过时指令]`, `⏳ 房名 [...]`, `ERR_ROOM_EXPIRED`).
4. **`Scripts\Start-AiGame.ps1 -Hero cm -NoLock`**: Zero changes to launch flow, injection, IPC dispatch logic, or game loop.
5. **`Scripts\Check-ProtocolSync.ps1` (F9)**: Parses both `protocol.h` and `commandNeedInRoom` (22/22 identical commands → `COMMAND_NEED_IN_ROOM SYNC OK (22 commands)`).

---

## 6. Rollback

```powershell
$p = 'D:\Qt\workspace\War3Analysis\patches\refactor-batch4a'
git -C D:\Qt\workspace\War3Launcher apply -R "$p\f3-launcher-network-split.diff" "$p\f2-launcher-room-qml.diff" "$p\f1-launcher-settings-tabs.diff"
git -C D:\Qt\workspace\War3Bot apply -R "$p\f7-bot-senderror.diff" "$p\f6-bot-w3gswriter.diff" "$p\f5-bot-client-split.diff" "$p\f4-bot-darkmodal.diff"
git -C D:\Qt\workspace apply -R "$p\f9-workspace-protocolsync.diff"
```
