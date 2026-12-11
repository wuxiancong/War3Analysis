# Batch 4a Design Document (RF-06 Step 1 + RF-08, Zero Behavioral Change)

- **Baselines**: `War3Launcher@79e9cd5`, `War3Bot@af392f6`, `workspace@09fff31`
- **Date**: 2026-12-10
- **Core Invariant**: **Zero behavioral change** — identical packet bytes, identical log lines, identical UI appearance/interactions, identical RemoteControl/IPC commands & replies, zero modifications to existing class/signal interfaces.

---

## 1. Per-Step Design & Trade-offs

### F1: `SettingsComponent.qml` Tab Extraction (`f1-launcher-settings-tabs.diff`)
- `SettingsComponent.qml` (`79e9cd5`) has 7 tabs (`基本`, `显示`, `控制`, `高级`, `聊天`, `录像`, `更新`), with no literal "关于"/"路径" tab names. `basicSettingsComponent` (`L450–964`, Game Path + Language) and `updatesSettingsComponent` (`L10542–11314`, Current Version `GlobalConfig.buildNumber` + Auto-Update) were extracted into `components/settings/SettingsPathTab.qml` and `components/settings/SettingsAboutTab.qml`.
- Kept `Component { id: basicSettingsComponent; SettingsPathTab { ... } }` and `Component { id: updatesSettingsComponent; SettingsAboutTab { ... } }` so `contentLoader.sourceComponent`, `asynchronous: true`, `switchTabAnimation`, and `forceRefreshTab()` behave identically.
- 0 implicit parent references; `qmllint` exit 0.

### F2: `RoomComponent.qml` Extractions (`f2-launcher-room-qml.diff`)
- **`FloatingPulseButton.qml`**: Merged all 6 pulsing overlay buttons (`L5284–5328`, `L5995–6039`, `L6529–6572`, `L6575–6618`, `L7627–7672`, `L7674–7719`) into `components/room/FloatingPulseButton.qml`.
- **`CreateRoomDialog.qml`**: Extracted `createRoomView` (`L7724–8499`) into `components/room/CreateRoomDialog.qml`, including `79e9cd5`'s 8 limit properties (`currentMinScore`, `minGameTime`, `minKda`, `minGpm`, `minWinRate`, `maxEscapeRate`, `minParticipation`, `minSocialScore`) and `readLimit`/`syncLimitInput`/`writeLimit` helpers via explicit properties/signals. All `RoomManager` bindings (`isCreating`, `isCreateProcessing`, etc.) preserved verbatim; reverse dependencies (`confirmCreateBtn`, `createRoomPasswordInput`, `createRoomNameInput`, `safetyTimeoutTimer`) exposed via `property alias`. 0 implicit parent references; `qmllint` exit 0.

### F3: `NetworkManager.cpp` Split (`f3-launcher-network-split.diff`)
- Moved `dispatchIpcBufferMessage` (`L8591–10165`) to `managers/NetworkManager_Ipc.cpp` and 16 TURN/STUN functions (`L10304–11138`, `L12545–12583`) to `managers/NetworkManager_Turn.cpp`, adding both to `CMakeLists.txt`.
- `NetworkManager.cpp` shrank from 12,677 → 10,228 lines. Zero shared file-local statics, zero header changes, 17/17 moved functions verified by SHA-256 in `MOVE-CHECK.md`.

### F4: `War3Bot/main.qml` `DarkModalDialog.qml` (`f4-bot-darkmodal.diff`)
- Unified all 5 dark modal dialogs (`L8632–9446` on `af392f6`) into `components/DarkModalDialog.qml` with explicit properties (`cardColor`, `borderColor`, `accentColor`, `accentHeight`, `cardRadius`, `animatedEnter`, `hostWindow`, `hideWhenHostHidden`). `main.qml` shrank by 182 lines; `qmllint` exit 0.

### F5: `War3Bot/src/client.cpp` Split (`f5-bot-client-split.diff`)
- Moved `Client::handleBNETTcpPacket` (`L734–1261`) to `src/client_bncs.cpp` and 16 W3GS packet builders/chat helpers (`L4926–5376`) to `src/client_w3gs_codec.cpp`.
- `client.cpp` shrank from 10,812 → 9,833 lines. Zero shared file-local statics, zero header changes, 17/17 moved functions verified by SHA-256 in `MOVE-CHECK.md`.
- **Sensitive signing blocks untouched**: `createPlatformPacket` (`L3287–3298`), `handleSRPLoginResponse` (`L3743–3804`), and `settleMatchResult` signing block (`L10701–10812`) remain in `client.cpp`.

### F6: `W3GSWriter` (`f6-bot-w3gswriter.diff`)
- Added header-only `include/w3gswriter.h` (MSVC & MinGW compatible) and replaced all 9 variable-length backfill builders in `src/client_w3gs_codec.cpp`.
- Verified **17 / 17** test vectors byte-for-byte identical via `tools/test_w3gs_bytes.cpp` → `W3GS-BYTES.md`.

### F7: `NetManager::sendError` / `sendNotice` (`f7-bot-senderror.diff`)
- Added `NetManager::sendError(...)` and `NetManager::sendNotice(...)` delegating directly to `sendMessageToClient(..., S_C_ERROR/S_C_MESSAGE, ...)`.
- **Complete Site Table (`af392f6`)**:

| File | Sites | Type | Action | Notes |
|---|---:|---|---|---|
| `netmanager.cpp` | 7 | 4 `S_C_ERROR` + 3 `S_C_MESSAGE` via `sendMessageToClient(...)` | **Replaced** with `sendError` / `sendNotice` | Identical bytes & logs, 0 compiler warnings |
| `botmanager.cpp` | 49 | 28 `S_C_ERROR` (incl. 3 D1 `ERR_ROOM_EXPIRED` + `isRoomNameReserved`) + 21 `S_C_MESSAGE` | **Replaced** with `sendError` / `sendNotice` | All log lines (`⏭ [过时指令]`, `⏳ 房名 [...]`) untouched |
| `netmanager.cpp:1118` | 1 | Manual `SCMessagePacket` (`ERR_DUPLICATE_CLIENTID`) | **Unmerged** | Sends directly on raw `socket`/UDP `(senderAddr, senderPort)` with `header->sessionId` |
| `netmanager.cpp:2543` | 1 | Manual `SCMessagePacket` (`ERR_INVALID_SESSION`) | **Unmerged** | Sends directly on raw `socket` with `sessionId=0` (no `clientId`) |
| `client.cpp` | 8 | 5 `S_C_ERROR` + 3 `S_C_MESSAGE` via `emit sendMessageToClient(...)` | **Unmerged** | Cross-thread Qt signal; changing signal signature violates Constraint 6 |

### F8: `isPrivateOrLocalIp` Comparison Matrix (`f8-bot-privateip.diff` — **Empty / Unmerged**)

| Input | `War3Bot/src/client.cpp` (`L7494–7547`) | `War3Bot/src/main.cpp` (`L87–98`) | `War3Launcher/managers/NetworkManager.cpp` (`L11281–11320`) |
|---|---|---|---|
| `127.0.0.0/8` | `true` | `true` | `true` |
| `10.0.0.0/8` | `true` | `true` | `true` |
| `172.16.0.0/12` | `true` | `true` | `true` |
| `192.168.0.0/16` | `true` | `true` | `true` |
| `169.254.0.0/16` | `true` | `true` | `true` |
| `100.64.0.0/10` (CGNAT) | `false` | `false` | `false` |
| IPv6 loopback (`::1`) | `true` | `true` | `true` |
| IPv6 link-local (`fe80::/10`) | **`true`** | **`false`** | **`true`** |
| IPv6 ULA (`fc00::/7`) | **`true`** | **`false`** | **`true`** |
| IPv4-mapped IPv6 (`::ffff:x.x.x.x`) | `false` | `false` | `false` |
| Empty / invalid string (`isNull()`) | **`false`** | **`true`** | **`true`** |

- **Decision**: Because War3Bot's two implementations still **disagree on `isNull()`, IPv6 link-local, and IPv6 ULA** on `af392f6`, **`f8-bot-privateip.diff` is intentionally empty**.

### F9: `Check-ProtocolSync.ps1` Extension (`f9-workspace-protocolsync.diff`)
- Extended `Scripts/Check-ProtocolSync.ps1` (`09fff31`) to parse and compare `commandNeedInRoom` from `War3Bot/src/client.cpp` (`L6940–6979`) and `War3Launcher/managers/NetworkManager.cpp` (`L11322–11360`).
- **Verification on New Baselines (`af392f6` / `79e9cd5`)**:
  - `commandNeedInRoom`: **100% identical (22 commands)** → `COMMAND_NEED_IN_ROOM SYNC OK (22 commands)`.
  - `protocol.h`: Pre-existing 2-enum diff (`LSC_CHECK_DISK_SPACE = 14`, `LSC_ERR_DISK_SPACE_LOW = 108` in `War3Bot/include/protocol.h` only) → `PROTOCOL SYNC MISMATCH`, exits `1`.

---

## 2. Unmerged Items Summary ("未合并项")

1. **F7 — `netmanager.cpp:1118` & `2543`**: Raw socket / raw UDP error sends before session/clientId registration.
2. **F7 — `client.cpp` 8 `emit sendMessageToClient(...)` sites**: Cross-thread Qt signal (cannot alter signal signature in Batch 4a).
3. **F8 — War3Bot `Client::isPrivateOrLocalIp` vs `main.cpp::isPrivateOrLocalIpAddress`**: Semantic differences on `isNull()` & IPv6 link-local/ULA (`f8-bot-privateip.diff` empty).
4. **F6 — 5 fixed/computed-length W3GS builders**: No length backfill boilerplate; kept as-is.

---

## 3. Residual Risks
- Live before/after UI screenshots and local integration test runs (`Test-StateRefactor.ps1`, `Test-Batch3b.ps1`, `Test-Batch2Concurrency.ps1`, `Start-AiGame.ps1`) were not executed per Constraint 3 and are left for Claude's review pass.
