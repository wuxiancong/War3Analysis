# Refactor Batch 5b Design Document (RF-15 & RF-06 Follow-up)

- **Baselines**:
  - `War3Bot`: `main@0d9ea61`
  - `War3Launcher`: `main@f05dd3b`
  - `workspace`: untouched
- **Principle**: **Zero visible behavior change** across all 5 goals (G1–G5). All conflicting defaults, per-call re-read semantics, `sync()` timing, and 3-tier storage orders are preserved verbatim and documented under **未合并项**.

---

## 1. G1 — War3Bot Typed `BotConfig` (`g1-bot-typed-config.diff`)

### 1.1 Architecture
Extended existing `namespace BotConfig` (`include/botconfig.h`, `src/botconfig.cpp`) so that **100% of `war3bot.ini` `QSettings` reads and writes** live inside `src/botconfig.cpp`. Zero `QSettings` references remain anywhere else in `War3Bot/src/*.cpp` or `War3Bot/include/*.h`.
- `NetManager::m_settings` (`QSettings *`) is replaced with `QString m_configPath`, preserving null/empty guard semantics (`m_configPath.isEmpty()`) and exact key-missing warning logs via `bool *outFound`.
- Every accessor accepts `const QString &configPath = QString()` (defaulting to frozen `BotConfig::iniPath()`), preserving exact per-call disk re-read semantics (e.g., `client.cpp` reading `anticheat/*`, `ladder/*`, `server/is_local` at match start/settlement) and immediate `sync()` semantics on writes.

### 1.2 Complete `war3bot.ini` Key Inventory

| Section/Key | Type | Default(s) | Read/Write | Call Sites |
|---|---|---|---|---|
| `server/is_local` | `bool` | `false` | R/W | `main.cpp`, `war3bot.cpp`, `client.cpp`, `netmanager.cpp`, `aicontrolmanager.cpp` |
| `server/control_addr` | `QString` | `""` / `"127.0.0.1"`* | R/W | `main.cpp`, `war3bot.cpp`, `client.cpp`, `aicontrolmanager.cpp` |
| `server/control_port` | `quint16` | `6116` / `0` / `port`* | R/W | `main.cpp`, `war3bot.cpp`, `client.cpp`, `aicontrolmanager.cpp` |
| `server/port` (legacy) | `quint16` | `6116` | R | `war3bot.cpp` (fallback when `control_port == 0`) |
| `server/broadcast_port` | `quint16` | `6112` | R/W | `main.cpp`, `war3bot.cpp` |
| `server/enable_broadcast` | `bool` | `false` | R/W | `war3bot.cpp`, `netmanager.cpp` |
| `server/broadcast_interval` | `int` | `10000` | R | `netmanager.cpp` |
| `server/peer_timeout` | `quint64` | `60000` | R | `netmanager.cpp` |
| `server/cleanup_interval` | `int` | `20000` | R | `netmanager.cpp` |
| `server/allow_duplicate_hwid` | `bool` | `false` | R | `netmanager.cpp` |
| `server/server_name` | `QString` | `"Custom"` / `""`* | R/W | `main.cpp`, `war3bot.cpp`, `netmanager.h`, `aicontrolmanager.cpp` |
| `bnet/server` | `QString` | `"127.0.0.1"` / `""` / `"139.155.155.166"`* | R/W | `main.cpp`, `war3bot.cpp`, `botmanager.cpp`, `client.cpp` |
| `bnet/port` | `quint16` / `QString` | `6112` / `0`* | R/W | `main.cpp`, `war3bot.cpp`, `botmanager.cpp`, `client.cpp` |
| `bnet/bind_addr` | `QString` | `""` | R | `client.cpp` |
| `bots/list_number` | `int` / `quint16` | `0` / `1`* | R/W | `main.cpp`, `war3bot.cpp`, `botmanager.cpp`, `aicontrolmanager.cpp` |
| `bots/init_count` | `quint16` | `10` | R/W | `war3bot.cpp` |
| `bots/display_name` | `QString` | `"CC.Dota.XXX"` / `""`* | R/W | `main.cpp`, `war3bot.cpp`, `botmanager.cpp`, `netmanager.h/.cpp`, `aicontrolmanager.cpp` |
| `bots/auto_generate` | `bool` | `false` | R/W | `war3bot.cpp`, `botmanager.cpp` |
| `bots/debug_mode` | `bool` | `false` | R | `botmanager.cpp` |
| `bots/port_start` | `quint16` | `6113` | R/W | `war3bot.cpp`, `client.cpp` |
| `bots/port_end` | `quint16` | `7113` | R/W | `war3bot.cpp`, `client.cpp` |
| `bots/channels` | `QString` | `""` | R | `client.cpp` |
| `room/disband_time` | `quint8` | `120` | R | `client.cpp` |
| `room/protection_time` | `quint8` | `120` | R | `client.cpp` |
| `log/level` | `QString` | `"info"` | R/W | `main.cpp`, `war3bot.cpp` |
| `log/enable_console` | `bool` | `true` | R/W | `main.cpp`, `war3bot.cpp` |
| `log/log_file` | `QString` | `"/var/log/war3bot/war3bot.log"` / `"war3bot.log"`* | R/W | `main.cpp`, `war3bot.cpp` |
| `log/max_size` | `qint64` | `5000000` | R/W | `main.cpp`, `war3bot.cpp` |
| `log/backup_count` | `int` | `5` | R/W | `main.cpp`, `war3bot.cpp` |
| `log/enable_game_tick` | `bool` | `false` / `true`* | R/W | `main.cpp`, `war3bot.cpp` |
| `log/game_tick_frequency` | `int` | `60` / `1`* | R/W | `main.cpp`, `war3bot.cpp` |
| `log/game_tick_specific_action` | `bool` | `false` | R/W | `main.cpp`, `war3bot.cpp` |
| `log/enable_empty_action` | `bool` | `false` | R/W | `main.cpp`, `war3bot.cpp` |
| `log/enable_keep_alive` | `bool` | `false` | R/W | `main.cpp`, `war3bot.cpp` |
| `mysql/host` | `QString` | `"127.0.0.1"` | R/W | `war3bot.cpp`, `netmanager.cpp` |
| `mysql/port` | `quint16` | `3306` | R/W | `war3bot.cpp`, `netmanager.cpp` |
| `mysql/user` | `QString` | `"pvpgn"` / `"root"`* | R/W | `war3bot.cpp`, `netmanager.cpp` |
| `mysql/pass` | `QString` | `""` / `<secret>`* | R/W | `war3bot.cpp`, `netmanager.cpp` (redacted in `ui configcheck`) |
| `AiControl/*` (9 keys) | mixed | `Enabled`, `AutoStart=false`, `ListNumber=0`, `DisplayName="CC.Dota.Test"`, `ServerName="Test"`, `ControlAddr=""`, `IsLocal=true`, `ControlPort=6116`, `StartupDelayMs=0` | R | `aicontrolmanager.cpp` |
| `anticheat/*` (5 keys) | mixed | `enabled=true`, `enforce_winner_vote=true`, `winner_vote_timeout_ms=8000`, `winner_min_votes=2`, `order_apm_limit=600` | R | `client.cpp` |
| `ladder/api_base` | `QString` | `""` | R | `client.cpp` |
| `ladder/bot_secret_key` | `QString` | `""` | R | `client.cpp` (redacted in `ui configcheck`) |
| `dbadmin/server_db` | `QString` | `""` | R | `dbadminprovider.cpp` |
| `tests/results_dir` | `QString` | `""` | R/W | `testresultsprovider.cpp` |

### 1.3 `ui configcheck` IPC Command
Added `ui configcheck` next to `ui inipath` in `src/main.cpp`, returning `OK path=<abs> exists=<bool> section/key=val ...` via `BotConfig::dumpEffectiveConfig()`. Sensitive keys (`mysql/pass`, `ladder/bot_secret_key`) are strictly redacted to `<set>` or `<empty>`.

### 1.4 未合并项 (G1)
To guarantee zero behavior change, the following pre-existing discrepancies were **not** unified:
1. **Conflicting defaults across call sites** (preserved via caller-supplied default parameter):
   - `server/control_addr`: `""` (`main.cpp`, `client.cpp`, `war3bot.cpp:855`) vs `"127.0.0.1"` (`war3bot.cpp:223`).
   - `server/control_port`: `6116` vs `0` (`war3bot.cpp:802`, falls back to `server/port`) vs CLI `port` (`main.cpp:891`).
   - `bnet/server`: `"127.0.0.1"` (`botmanager.cpp`, `war3bot.cpp`) vs `""` (`main.cpp:939`, `client.cpp:197,406`) vs `"139.155.155.166"` (`client.cpp:9575`).
   - `bnet/port`: `6112` vs `0` (`client.cpp:407`).
   - `bots/list_number`: `0` (`botmanager.cpp:231`) vs `1` (`main.cpp:631`, `war3bot.cpp:247`).
   - `log/log_file`: `"/var/log/war3bot/war3bot.log"` (`main.cpp:680`) vs `"war3bot.log"` (`war3bot.cpp:237`).
   - `log/enable_game_tick`: `false` (`main.cpp:683`) vs `true` (`war3bot.cpp:240`).
   - `log/game_tick_frequency`: `60` (`main.cpp:684`) vs `1` (`war3bot.cpp:241`).
   - `mysql/user`: `"pvpgn"` (`netmanager.cpp:547`) vs `"root"` (`war3bot.cpp:257`).
   - `mysql/pass`: `netmanager.cpp:548` retains its baseline fallback parameter in-place (not copied into `botconfig.cpp`), while `war3bot.cpp:258` defaults to `""`.
2. **Section mismatch**: `main.cpp:610-612` default ini template writes `[time] protection_time/disband_time`, whereas `client.cpp:200-201` reads `room/disband_time` and `room/protection_time`. Left unchanged.
3. **Pre-existing shadowed variable**: `client.cpp:6212` declares `QString configuredAddr = "";` and `client.cpp:6221` shadows it inside `if (QFile::exists(iniPath))`. Preserved verbatim.

---

## 2. G2 — War3Bot `client_slots.cpp` Split (`g2-bot-client-slots.diff`)

- Pure verbatim move of all **28 `Client::onClient*` slots** + exclusive `const quint64 DEFAULT_COOLDOWN` from `src/client.cpp` (`9,595 → 8,564` lines) into new `src/client_slots.cpp` (`1,044` lines).
- `publishGameTickInterval` and `announceCurrentGameTickInterval` (located between slot #15 and slot #16) remain in `src/client.cpp`.
- `CMakeLists.txt` uses `file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp")`, so `src/client_slots.cpp` is auto-discovered without editing `CMakeLists.txt`.

### Verification Output (`tools/verify_split.py`)
```text
Class: Client
Before functions: 232
After  functions: 232
Stayed identical: 0
Moved  -> client.cpp: 204 (100% byte-identical)
Moved  -> client_slots.cpp: 28 (100% byte-identical)
Combined function-set SHA256: 3f3a62f506fe7b48eb9ccc1ed1e10105a1384a32139263ef11b8313ad25abd51
RESULT: PASS (100% byte-identical function bodies & exact function set)
```

---

## 3. G3 — War3Launcher `SettingsManager` Unification (`g3-launcher-settings.diff`)

### 3.1 `QSettings` Classification Across `War3Launcher`
- **Category (A) — Launcher `GameConfig.ini` (Unified in G3)**:
  All **16** direct `QSettings` sites outside `SettingsManager.cpp` and `GlobalConfig.cpp` (`main.cpp` ×3, `LanguageManager.cpp` ×1, `MainUIFunction.cpp` ×1, `AiControlManager.cpp` ×1, `NetworkManager.cpp` ×10) now route through thread-safe static helpers on `SettingsManager`:
  - `readBootLanguageCode`, `syncLanguageCodeAcrossStorages`, `readGameLanguageAcrossStorages`
  - `readDisplaySetting`
  - `readBotServerConfigAcrossStorages`, `readBotNameAcrossStorages`, `readCustomBotEndpointAcrossStorages`, `readLocalBotName`, `readLocalCustomBotIp`, `saveLocalCustomBotServer`, `savePresetBotServerAcrossStorages`, `saveCustomBotServerAcrossStorages`
  - Using static methods ensures worker-thread safety (`NetworkManager` runs on its own `QThread`) and pre-singleton startup safety (`main.cpp` before `SettingsManager::instance()`).
- **Category (B) — Windows Registry (Untouched)**:
  `RegisterManager.cpp`, `PathHelper.cpp`, `TranslateManager.cpp` (War3 / OS registry keys).
- **Category (C) — Other INI / Game Config Files (Untouched)**:
  `DebugConfig.ini` (`LogHandler.cpp`, `DebugHelper.cpp`, `AiControlManager.cpp:2124,3345,3383`, `NetworkManager.cpp:9370`), `dota_hero_units.ini` (`DotaHeroHelper.cpp`), `War3Preferences.txt` / map/monitor configs (`MapManager.cpp`, `DataMonitor.cpp`, `GameMonitor.cpp`).

### 3.2 `GlobalConfig` vs `SettingsManager` Boundary
- **`GlobalConfig`** owns immutable/bootstrap storage paths (`getConfigFilePath()`, `getRegistryPath()`, `getAppDataConfigPath()`), device identity (`Client/uuid`), server address lookup tables, and `Login/*` account credentials. Kept separate and untouched in G3.
- **`SettingsManager`** owns all Launcher user/runtime preferences in `GameConfig.ini` (`Base/*`, `Display/*`, `Advanced/*`, `Bot/*`, `Control/*`, `KeyModify/*`, `Replay/*`, `Chat/*`, `Updates/*`, `Index/*`, `Path/*`) and its 3-tier persistence (Local INI / Registry / AppData).

### 3.3 未合并项 (G3)
- `MainUIFunction::getResolutionWidth()` / `getResolutionHeight()` default to `1024` / `768` when absent in local `GameConfig.ini`, whereas `SettingsManager` defaults to `1920` / `1080`. Preserved via `SettingsManager::readDisplaySetting(key, defaultValue)`.

---

## 4. G4 — Timeout / Heartbeat / Polling Constants (`g4-bot-timeouts.diff`, `g4-launcher-timeouts.diff`)

### 4.1 Cross-Repo Shared Constants (`Protocol.h`)
`War3Bot/include/protocol.h` and `War3Launcher/Protocol.h` remain **100% byte-for-byte identical**:
- **SHA256**: `F50791FB0D042A01AF7B5D331DB8032F7948E5238226248D37E6248749373F68`
- **10 shared constants added**:
  - `DEFAULT_PEER_TIMEOUT_MS = 60000`
  - `DEFAULT_CLEANUP_INTERVAL_MS = 20000`
  - `DEFAULT_BROADCAST_INTERVAL_MS = 10000`
  - `UDP_HEARTBEAT_INTERVAL_MS = 5000`
  - `TCP_HEARTBEAT_INTERVAL_MS = 15000`
  - `TASK_CREATE_TIMEOUT_MS = 12000`
  - `HOST_JOIN_TIMEOUT_MS = 10000`
  - `HOST_CREATE_COOLDOWN_MS = 2000`
  - `MATCH_JOIN_TIMEOUT_MS = 60000`
  - `MATCH_DECLINE_COOLDOWN_MS = 30000`

### 4.2 Per-Repo Constant Headers
- **`War3Bot/include/timeouts.h`** (`namespace BotTimeouts`): 33 Bot-only `constexpr` constants covering periodic checks, game ping, Bot creating/finishing stale timeouts, cooling down, bnet keepalive, dropped quarantine, mass-disconnect alert cooldown, rejoin/command/AFK/download/lobby/latency-debounce/DotA-dedup/anticheat windows, public IP probe timeouts, port kill wait, and test results debounce.
- **`War3Launcher/shared/Timeouts.h`** (`namespace LauncherTimeouts`): Pure C++17 (`<cstdint>`, zero Qt dependency) shared by Launcher (`NetworkManager`, `RoomManager`, `GameManager`) and non-AI Hooker (`war3hook.cpp`, `war3hook_game.cpp`, `war3hook_gfx.cpp`, `war3hook_globals.cpp`, `war3hook_ipc.cpp`, `war3hook_watchdog.cpp`, `war3hook_internal.h`) — 21 constants.

### 4.3 Launch Progress Dual-Scale Analysis (Documentation Only)
- **Wire / Hooker scale (`0–255`, `uint8_t`)**: `Protocol.h` (`CSUpdateProgressPacket::progress`) and `war3hook_internal.h` (`kLaunchWatchdogArmProgress = 120`, `Connected = 130`, `Done = 250`, Launcher final = `255`).
- **UI scale (`0–100%`)**: Launcher QML progress bars convert wire progress or map stages to percentage. Both scales are intentionally preserved untouched in Batch 5b.

### 4.4 未合并项 (G4)
- **All 11 `hooker/war3hook_ai*` files** are strictly untouched (parallel AI development workspace; zero lines touched in any diff).
- In-game DotA/JASS gameplay timings (`war3hook_jass.cpp`, `war3hook_threads.cpp` buyback/gold intervals) and UI overlay fade/blink durations (`war3hook_ui.cpp`, `client.cpp` `sendCustomUIMessage` durations) are domain parameters rather than network/watchdog timeouts and were kept in place.

### 4.5 Verification Output (`tools/verify_timeouts.py`)
```text
Defined constants: War3Bot=43, War3Launcher=31
Protocol.h added lines: War3Bot=12, War3Launcher=12
Protocol.h diff sync: PASS (byte-identical)
Verified constant replacements: 85 (0 mismatches)
RESULT: PASS (all timeout/interval values preserved 100%)
```

---

## 5. G5 — War3Launcher `NetworkManager.cpp` Split (`g5-launcher-networkmanager-split.diff`)

- Pure verbatim move reducing `managers/NetworkManager.cpp` from **10,120 → 5,411 lines** (-46.5%):
  - **`managers/NetworkManager_Ipc.cpp`** (`1,613 → 2,534` lines): appended 8 IPC functions (`sendIpcBufferMessage` ×2, `sendIpcDirectMessage` ×2, `handleIpcDirectMessage`, `onIpcMessageReceived`, `ipcMessageTypeToString`, `launchErroToString`).
  - **`managers/NetworkManager_Chat.cpp`** (new, `1,440` lines): 3 functions (`handleServerCommand`, `handleCustomServer`, `handleChatCommand`).
  - **`managers/NetworkManager_Responses.cpp`** (new, `2,450` lines): 16 `handle*Response` / `handle*Received` functions + exclusive anonymous-namespace helper `relayShopEvent`.
  - **`managers/NetworkManager.h`**: promoted file-static `normalizedProbeAddress` (shared by `sendRoomPing` and `handleRoomPingResponse`) to `private: static QHostAddress normalizedProbeAddress(const QHostAddress &address);`.
  - **`CMakeLists.txt`**: registered `managers/NetworkManager_Chat.cpp` and `managers/NetworkManager_Responses.cpp`.

### Verification Output (`tools/verify_split.py`)
```text
Class: NetworkManager
Before functions: 160
After  functions: 161
Stayed identical: 0
Moved  -> NetworkManager.cpp: 132 (100% byte-identical)
Moved  -> NetworkManager_Chat.cpp: 3 (100% byte-identical)
Moved  -> NetworkManager_Ipc.cpp: 9 (100% byte-identical)
Moved  -> NetworkManager_Responses.cpp: 16 (100% byte-identical)
Promoted: normalizedProbeAddress (promoted to NetworkManager::normalizedProbeAddress, body byte-identical)
Combined function-set SHA256: b1047032b31197cb8d0c7853276e35476f5a0f97aa2f19e428ede41e9ece4c36
RESULT: PASS (100% byte-identical function bodies & exact function set)
```

---

## 6. Affected Files & Residual Risks

### Affected Files
- **War3Bot (3 stacked patches)**: `include/botconfig.h`, `include/botmanager.h`, `include/netmanager.h`, `include/war3bot.h`, `include/anticheatmonitor.h`, `include/protocol.h`, `include/timeouts.h` (new), `src/botconfig.cpp`, `src/aicontrolmanager.cpp`, `src/botmanager.cpp`, `src/client.cpp`, `src/client_slots.cpp` (new), `src/dbadminprovider.cpp`, `src/main.cpp`, `src/matchmanager.cpp`, `src/netmanager.cpp`, `src/testresultsprovider.cpp`, `src/war3bot.cpp`.
- **War3Launcher (3 stacked patches)**: `Protocol.h`, `shared/Timeouts.h` (new), `CMakeLists.txt`, `main.cpp`, `functions/MainUIFunction.cpp`, `managers/SettingsManager.h`, `managers/SettingsManager.cpp`, `managers/AiControlManager.cpp`, `managers/LanguageManager.cpp`, `managers/RoomManager.cpp`, `managers/GameManager.cpp`, `managers/NetworkManager.h`, `managers/NetworkManager.cpp`, `managers/NetworkManager_Ipc.cpp`, `managers/NetworkManager_Chat.cpp` (new), `managers/NetworkManager_Responses.cpp` (new), `hooker/war3hook_internal.h`, `hooker/war3hook.cpp`, `hooker/war3hook_game.cpp`, `hooker/war3hook_gfx.cpp`, `hooker/war3hook_globals.cpp`, `hooker/war3hook_ipc.cpp`, `hooker/war3hook_watchdog.cpp`.

### Residual Risks
- **Low**: `BotConfig` opens a short-lived `QSettings` per getter/setter call, matching baseline `client.cpp`/`war3bot.cpp` behavior; `NetManager::loadConfiguration()` previously reused one `QSettings` instance for 5 startup keys and now performs 5 short-lived reads at server start only (negligible one-time I/O).
- **Low**: `War3Launcher` `lupdate` updates `translations_new/*.ts` during builds; patches intentionally exclude `translations_new` so translators/maintainers regenerate `.ts` only when desired.
- **None**: Pure-move splits (G2, G5) and constant extraction (G4) are mechanically verified 100% byte-identical / value-identical.
