# Refactor Batch 4b Design Document (`DESIGN.md`)

- **Base Commits**: `War3Bot main@06b133e`, `War3Launcher main@f54fa5d` (`workspace` untouched)
- **Scope**:
  - **G1**: War3Bot `Client` broadcast signals → targeted dispatch (`g1-bot-targeted-dispatch.diff`)
  - **G2**: War3Bot `isPrivateOrLocalIp` unification (`g2-bot-private-ip.diff`, `PRIVATE-IP.md`, `tools/test_private_ip.cpp`)
  - **G3**: War3Launcher `SettingsManager` setter consolidation (`g3-launcher-setters.diff`)
  - **G4**: War3Launcher `getSettingValueByName` table-driven lookup + `settingsdump` test command (`g4a-launcher-settingsdump.diff`, `g4b-launcher-setting-lookup.diff`)

---

## G1. War3Bot Targeted Dispatch (`g1-bot-targeted-dispatch.diff`)

### Design Summary
Previously, `BotManager` (20 signals) and `NetManager` (2 signals) broadcast commands to **every** `Client` instance via `Qt::QueuedConnection`, and each `Client` slot immediately checked `if (targetClient && this != targetClient) return;` (plus 1 non-slot direct method `Client::changeGameCreateInfo`). With $N$ bots online, every single-bot command queued $N$ events across all `Client` threads.

**Replacement**:
- Added `BotManager::dispatchToClient(Client *target, Fn &&fn)` (`include/botmanager.h`): wraps `target` in `QPointer<Client>` and posts via `QMetaObject::invokeMethod(target, ..., Qt::QueuedConnection)`. If `target` is null or destroyed before execution, it is a safe no-op.
- Added `BotManager::dispatchToClientOrAll(Client *target, Fn &&fn)` (`include/botmanager.h`): if `target != nullptr`, dispatches only to `target`; if `target == nullptr`, iterates `m_bots` and dispatches to every bot with non-null `b->client` — preserving exact legacy broadcast-on-null semantics.
- Removed all 22 replaced signals from `BotManager` (20) and `NetManager` (2), removed the 22 `connect(...)` calls in `Client::Client`, removed the `targetClient` parameter and `this != targetClient` guard from all 23 `Client` methods (`src/client.cpp` remaining `this != targetClient` count = **0**), and updated 2 internal recursive calls inside `Client::onClientRoomSlotCommand` (`onClientKickPlayer`, `onClientDisconnectPlayer`) plus the direct call in `src/bot.cpp:367` (`changeGameCreateInfo`).

### Complete G1 Audit Table (All 23 `this != targetClient` Sites, 25 Active `emit` Sites)

| # | Original Signal / Method | `Client` Target Method | `emit` / Call Site (`file:line` @ `06b133e`) | Target Source | Nullable? (Proof) | Caller Thread | Handling |
|---|---|---|---|---|---|---|---|
| 1 | `BotManager::updateRoomSettings` | `onClientUpdateRoomSettings` | *(none — 0 emit sites)* | N/A | N/A | N/A | Signal removed; `connect` removed; method kept without `targetClient` param |
| 2 | `BotManager::startGame` | `onClientStartGame` | `src/botmanager.cpp:2301` (`handleStartWar3`) | `bot->client` | **YES** (`bot` checked non-null at `:2293`, `bot->client` NOT checked) | Main (`BotManager`) | **`dispatchToClientOrAll`** (preserves legacy broadcast-on-null) |
| 2b | `BotManager::startGame` | `onClientStartGame` | `src/botmanager.cpp:2841` (`onBotCooldownCheckCompleted`) | `bot->client` | No (`bot` & `client` checked non-null at `:2663` / `:2668`) | Main (`BotManager`) | `dispatchToClient` |
| 2c | `BotManager::startGame` | `onClientStartGame` | `src/main.cpp:1246` (IPC test cmd `start`) | `bot->client` | No (`if (!bot \|\| !bot->client)` checked at `:1238`) | Main (`QMetaObject::invokeMethod` on `BotManager::instance()`, queued) | `BotManager::instance()->dispatchToClient` |
| 3 | `BotManager::kickPlayer` | `onClientKickPlayer` | `src/botmanager.cpp:2845` | `bot->client` | No (checked non-null at `:2663` / `:2668`) | Main | `dispatchToClient` (also internal call `src/client.cpp:7585` drops `targetClient`) |
| 4 | `BotManager::swapSlots` | `onClientSwapSlots` | `src/botmanager.cpp:2734` | `client` (`bot->client`) | No (checked at `:2668`) | Main | `dispatchToClient` |
| 5 | `BotManager::replaceSlot` | `onClientReplaceSlot` | `src/botmanager.cpp:2316` (`handleReplaceSlot`) | `bot->client` | No (`if (!bot \|\| !bot->client)` at `:2311`) | Main | `dispatchToClient` |
| 6 | `BotManager::swapSelfSlot` | `onClientSwapSelfSlot` | `src/botmanager.cpp:2719` | `client` (`bot->client`) | No (checked at `:2668`) | Main | `dispatchToClient` |
| 7 | `BotManager::checkCooldown` | `onClientCheckCooldown` | `src/botmanager.cpp:4743` (`onBotCommandReceived`) | `targetClient` | No (`if (!targetClient)` at `:4735`) | Main | `dispatchToClient` |
| 8 | `BotManager::setReadyState` | `onClientSetReadyState` | `src/botmanager.cpp:2678` | `client` (`bot->client`) | No (checked at `:2668`) | Main | `dispatchToClient` |
| 9 | `BotManager::alreadyInGame` | `onClientAlreadyInGame` | `src/botmanager.cpp:2648` | `bot->client` | No (`if (!bot \|\| !bot->client)` at `:2643`) | Main | `dispatchToClient` |
| 10 | `BotManager::disconnectPlayer` | `onClientDisconnectPlayer` | `src/botmanager.cpp:2031` (`cleanupUserGhostSession`) | `existingBot->client` | No (`if (existingBot->client)` at `:2030`) | Main | `dispatchToClient` |
| 10b | `BotManager::disconnectPlayer` | `onClientDisconnectPlayer` | `src/botmanager.cpp:2715` | `client` (`bot->client`) | No (checked at `:2668`) | Main | `dispatchToClient` (also internal call `src/client.cpp:7677` drops `targetClient`) |
| 11 | `BotManager::designatedAction` | `onClientDesignatedAction` | `src/botmanager.cpp:2332` (`handleDesignatedAction`) | `bot->client` | No (`if (!bot \|\| !bot->client)` at `:2327`) | Main | `dispatchToClient` |
| 12 | `BotManager::checkPlayerInRoom` | `onClientCheckPlayerInRoom` | `src/botmanager.cpp:2373` (`handleHostCommand`) | `existingBot->client` | No (`if (existingBot && existingBot->client)` at `:2367`) | Main | `dispatchToClient` |
| 13 | `BotManager::getGameCreateInfo` | `onClientGetGameCreateInfo` | `src/war3bot.cpp:1191` (`War3Bot::getGameCreateInfo`) | `targetBot->client` | No (`if (targetBot && targetBot->client)` at `:1189`) | Main (`War3Bot` UI) | `bm->dispatchToClient` |
| 14 | `BotManager::updateGameList` | `onClientUpdateGameList` | `src/botmanager.cpp:4808` (`onBotPeriodicCheck`) | `selected.second->client` | No (filtered `bot->client != nullptr` at `:4773`) | Main | `dispatchToClient` |
| 14b | `BotManager::updateGameList` | `onClientUpdateGameList` | `src/war3bot.cpp:1522` (`War3Bot::refreshGameList`) | `bot->client` | No (`if (bot && bot->client)` at `:1520`) | Main (`War3Bot` UI) | `BotManager::instance()->dispatchToClient` |
| 15 | `BotManager::sendBnetKeepAlive` | `onClientSendBnetKeepAlive` | `src/botmanager.cpp:4870` (`onBotPeriodicCheck`) | `bot->client` | No (`if (!bot \|\| !bot->client)` at `:4859`) | Main | `dispatchToClient` |
| 16 | `BotManager::roomSlotCommand` | `onClientRoomSlotCommand` | `src/botmanager.cpp:2861` | `bot->client` | No (checked at `:2668`) | Main | `dispatchToClient` |
| 17 | `BotManager::queryGameTickInterval` | `onClientQueryGameTickInterval` | `src/botmanager.cpp:2873` | `bot->client` | No (checked at `:2668`) | Main | `dispatchToClient` |
| 18 | `BotManager::setGameTickInterval` | `onClientSetGameTickInterval` | `src/botmanager.cpp:2887` | `bot->client` | No (checked at `:2668`) | Main | `dispatchToClient` |
| 19 | `BotManager::rejectCommandWithNotice` | `onClientRejectCommandWithNotice` | `src/botmanager.cpp:2833`, `:2850`, `:2868` | `client` (`bot->client`) | No (checked at `:2668`) | Main | `dispatchToClient` |
| 20 | `BotManager::rejectUnhostWithNotice` | `onClientRejectUnhostWithNotice` | `src/botmanager.cpp:2779` | `bot->client` | No (checked at `:2668`) | Main | `dispatchToClient` |
| 21 | `NetManager::preJoinDataReceived` | `onClientPreJoinDataReceived` | `src/netmanager.cpp:1740` (`handlePreJoinRoom`) | `targetClient` | No (`if (targetClient)` at `:1739`) | Main (`NetManager`) | `BotManager::instance()->dispatchToClient` |
| 22 | `NetManager::updateProgressResponse` | `onClientUpdateProgressResponse` | `src/netmanager.cpp:1869` (`handleUpdateProgressResponse`) | `targetClient` | No (`if (!targetClient)` at `:1867`) | Main (`NetManager`) | `BotManager::instance()->dispatchToClient` |
| 23 | *(direct call, not a signal)* | `Client::changeGameCreateInfo` | `src/bot.cpp:367` (`Bot::setupClient`) | `client` (`targetBot->client`) | No (`targetBot->client` just created / checked) | `Client` thread (via queued lambda) | Dropped redundant `targetClient` parameter & `this != targetClient` check |

### Threading, Event Ordering & `qRegisterMetaType` Preservation
- **Thread model**: All 25 active dispatch sites execute on the **main thread** (`BotManager`, `NetManager`, `War3Bot` all live on the main thread; `src/main.cpp:1246` already queues onto `BotManager::instance()`). Each `Client` lives on its own `QThread` (`Bot::thread`). Using `QMetaObject::invokeMethod(target, ..., Qt::QueuedConnection)` posts a `QMetaCallEvent` directly to `target->thread()`'s event queue — identical to the previous `Qt::QueuedConnection` signal-slot delivery, without waking any other `Client` thread.
- **FIFO ordering**: Events posted from the main thread to a given `Client` thread's `QEventLoop` via `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` are dequeued in strict FIFO order, preserving the exact relative ordering of back-to-back commands (e.g., `checkCooldown` → `disconnectPlayer` / `startGame`).
- **Lifetime safety**: `QPointer<Client> safeTarget(target)` is captured by value inside the queued functor; if `Client` is destroyed while the event is in flight, `if (!safeTarget) return;` prevents use-after-free.
- **Preserved signals & meta-types**:
  - `BotManager::controlPortChanged` (UI/NetManager broadcast) — **kept untouched**.
  - 5 `War3Bot` log-toggle signals (`sendReceiveLogChanged`, `gameStateLogChanged`, `chatLogChanged`, `netLogChanged`, `bnetLogChanged`) — legitimate all-bot broadcasts, **kept untouched**.
  - All `qRegisterMetaType<...>()` calls in `src/main.cpp` and `src/client.cpp` (e.g., `CSUpdateProgressResponse`, `PreJoinData`, `QHash<QString, QTcpSocket*>`) — **kept untouched** so no other signal/slot or queued invocation breaks.

---

## G2. War3Bot `isPrivateOrLocalIp` Unification (`g2-bot-private-ip.diff`)

### Unified Implementation
Created `include/netaddress.h` + `src/netaddress.cpp` (`bool isPrivateOrLocalIp(const QString &ipString)`), registered in `CMakeLists.txt`, replacing both `Client::isPrivateOrLocalIp` (`src/client.cpp:6248`) and `isPrivateOrLocalIpAddress` (`src/main.cpp:14`).

Semantics (all 34 test cases verified in `PRIVATE-IP.md` via `tools/test_private_ip.cpp`):
- Empty / whitespace / hostname / invalid IP → `false`
- IPv4-mapped IPv6 (`::ffff:a.b.c.d`) → unwrapped via `QHostAddress::toIPv4Address()` and judged as IPv4
- Loopback (`127.0.0.0/8`, `::1`) → `true`
- RFC1918 (`10.0.0.0/8`, `172.16.0.0/12`, `192.168.0.0/16`) → `true`
- Link-local (`169.254.0.0/16`, `fe80::/10`) → `true`
- IPv6 ULA (`fc00::/7`) → `true`
- CGNAT (`100.64.0.0/10`), `0.0.0.0`, public IPv4 / IPv6 → `false`

### Per-Call-Site Behavior Impact
1. **`src/main.cpp` (`resolveAndSyncControlAddr`) — Local mode (`is_local = true`, `:198`)**:
   - **Hostname / invalid `control_addr` in `war3bot.ini`**: Old `main.cpp` returned `true` (kept the hostname as-is). New unified returns `false` → falls through to detected physical NIC IPv4 and writes it back to `war3bot.ini` (logged under `[网络地址预决议]`).
   - **IPv6 ULA / link-local (`fc00::/7`, `fe80::/10`)**: Old `main.cpp` returned `false` (treated as non-private and overwrote with IPv4 NIC). New unified returns `true` → keeps the configured local IPv6 address.
2. **`src/main.cpp` (`resolveAndSyncControlAddr`) — Public mode (`is_local = false`, `:224`)**:
   - **Hostname `control_addr` (e.g. DDNS domain `bot.example.com`)**: Old `main.cpp` returned `true` → triggered external IP probe and overwrote the domain with a numeric IP. New unified returns `false` → keeps the hostname directly and skips external IP probe.
   - **IPv6 ULA / link-local**: Old `main.cpp` returned `false` (skipped probe). New unified returns `true` → triggers external IP probe.
3. **`src/client.cpp` (`Client::getListenAddr`, `:6342`)**:
   - Identical to old `Client::isPrivateOrLocalIp` for all pure IPv4, pure IPv6, empty, and hostname inputs.
   - **Only change**: IPv4-mapped IPv6 containing a private IPv4 (e.g. `::ffff:192.168.1.1`, `::ffff:10.0.0.1`) previously returned `false` (treated as public); now returns `true` (triggers external probe).

### Difference vs `War3Launcher::NetworkManager::isPrivateOrLocalIp` (Reference Only — Untouched)
Per task rules, `War3Launcher/managers/NetworkManager.cpp` is **not modified**. Compared to the new War3Bot unified implementation (see `PRIVATE-IP.md` column 6):
- **Empty / hostname / invalid IP**: War3Launcher returns `true`; War3Bot unified returns `false`.
- **IPv4-mapped IPv6 private (`::ffff:192.168.1.1`, `::ffff:10.0.0.1`)**: War3Launcher returns `false`; War3Bot unified returns `true`.
- All other IPv4/IPv6 ranges (loopback, RFC1918, `169.254/16`, `100.64/10`, `0.0.0.0`, `fe80::/10`, `fc00::/7`, public IPv4/IPv6) already match.

---

## G3. War3Launcher `SettingsManager` Setter Consolidation (`g3-launcher-setters.diff`)

### Approach Choice: Private Template Helper `applySetting(...)`
Chose a private member template in `managers/SettingsManager.h`:
```cpp
template <typename T>
bool applySetting(T &field, const T &value,
                  void (SettingsManager::*notifySignal)() = nullptr,
                  const char *saveKey = nullptr,
                  bool isWar3Setting = false)
```
**Rationale**:
- Preserves **100% of existing public API**: zero changes to `Q_PROPERTY`, `Q_INVOKABLE`, signals, or setter signatures.
- Zero runtime overhead, full compile-time type safety across `int`, `bool`, `QString`, `QVariantList`, etc.
- Returns `bool` (`true` iff changed), allowing 13 setters with post-save side effects (`updateSharedMemoryEnabled`, `SystemHotkeyBlocker`, `update*ToSharedMemory`) to reuse `if (applySetting(...))` cleanly without altering execution order.
- A full metadata table would require type-erased member pointers + special-case hooks for the 14 different notify signals and 26 non-standard setters, adding complexity without benefit over `applySetting` + G4b's dedicated read table.

### Complete G3 Classification Table (All 81 `SettingsManager::set*` Setters)

Legend:
- **纯样板 (39)** → collapsed directly to `applySetting(...)`
- **有额外动作 — 已复用 `applySetting` (16)** → 3 clamp/validate-before-apply + 13 post-save side-effect setters using `if (applySetting(...))`
- **有额外动作 — 未合并 (26)** → kept verbatim (see "未合并项" below)

| # | Setter | Field / Type | Compare | Signal(s) & Order | `saveRequest(key, war3)` | Extra Action | Classification / Status |
|---|---|---|---|---|---|---|---|
| 1 | `setAvailableResolutions` | `m_availableResolutions` / `QVariantList` | `!=` | `availableResolutionsChanged` | *(none)* | None | 纯样板 → **已合并** |
| 2 | `setAvailableRefreshRates` | `m_availableRefreshRates` / `QVariantList` | `!=` | `availableRefreshRatesChanged` | *(none)* | None | 纯样板 → **已合并** |
| 3 | `setSelectedServer` | `m_selectedServer` / `QString` | `!=` | *(none)* | `Bot/name`, `false` | None | 纯样板 → **已合并** |
| 4 | `setRenderMode` | `m_renderMode` / `int` | `!=` | `displaySettingsChanged` | `Display/renderMode`, `true` | None | 纯样板 → **已合并** |
| 5 | `setRenderInfo` | `m_renderInfo` / `QVariantMap` | unconditional | `renderInfoChanged` | *(none)* | Merges `requestedMode` & `matchesRequest` | 有额外动作 → **未合并** |
| 6 | `setDisplayMode` | `m_displayMode` / `int` | `!=` | `displaySettingsChanged` | `Display/displayMode`, `true` | None | 纯样板 → **已合并** |
| 7 | `setResolutionWidth` | `m_resolutionWidth` / `int` | `!=` | `displaySettingsChanged` | `Display/resolutionWidth`, `true` | None | 纯样板 → **已合并** |
| 8 | `setResolutionHeight` | `m_resolutionHeight` / `int` | `!=` | `displaySettingsChanged` | `Display/resolutionHeight`, `true` | None | 纯样板 → **已合并** |
| 9 | `setRefreshRate` | `m_refreshRate` / `int` | `!=` | `displaySettingsChanged` | `Display/refreshRate`, `true` | None | 纯样板 → **已合并** |
| 10 | `setFpsLimit` | `m_fpsLimit` / `int` | `!=` | `displaySettingsChanged` | `Display/fpsLimit`, `true` | None | 纯样板 → **已合并** |
| 11 | `setGamma` | `m_gamma` / `int` | `!=` | `displaySettingsChanged` | `Display/gamma`, `true` | None | 纯样板 → **已合并** |
| 12 | `setCameraDistance` | `m_cameraDistance` / `float` | `qAbs < 1.0f` + `!=` | `displaySettingsChanged` | `Display/cameraDistance`, `true` | Writes `SharedData` + sends `MSG_TYPE_SYNC_CAMERA_DISTANCE` IPC before emit | 有额外动作 → **未合并** |
| 13 | `setWindowModeLockMouse` | `m_windowModeLockMouse` / `bool` | `!=` | `displaySettingsChanged` | `Display/windowModeLockMouse`, `true` | Writes `SharedData->windowModeLockMouse` before emit | 有额外动作 → **未合并** |
| 14 | `setWindowStyle` | `m_windowStyle` / `int` | `!=` (clamped) | `displaySettingsChanged` | `Display/windowStyle`, `false` | `qBound(0, v, 2)` before compare | 有额外动作 → **已复用 `applySetting`** |
| 15 | `setAlwaysShowHealthBar` | `m_alwaysShowHealthBar` / `bool` | `!=` | `displaySettingsChanged` | `Display/alwaysShowHealthBar`, `true` | Writes `SharedData->alwaysShowHealthBar` before emit | 有额外动作 → **未合并** |
| 16 | `setAlwaysShowSettingsButton` | `m_alwaysShowSettingsButton` / `bool` | `!=` | `displaySettingsChanged` | `Display/alwaysShowSettingsButton`, `false` | Writes `SharedData->alwaysShowSettingsButton` before emit | 有额外动作 → **未合并** |
| 17 | `setAlwaysShowLaunchProgress` | `m_alwaysShowLaunchProgress` / `bool` | `!=` | `displaySettingsChanged` | `Display/alwaysShowLaunchProgress`, `true` | Writes `SharedData->alwaysShowLaunchProgress` before emit | 有额外动作 → **未合并** |
| 18 | `setAlwaysShowLoadingProgress` | `m_alwaysShowLoadingProgress` / `bool` | `!=` | `displaySettingsChanged` | `Display/alwaysShowLoadingProgress`, `true` | Writes `SharedData->alwaysShowLoadingProgress` before emit | 有额外动作 → **未合并** |
| 19 | `setEnableShowTooltipMessage` | `m_enableShowTooltipMessage` / `bool` | `!=` | `displaySettingsChanged` | `Display/enableShowTooltipMessage`, `false` | Writes `SharedData->enableShowTooltipMessage` before emit | 有额外动作 → **未合并** |
| 20 | `setLockHeroCamera` | `m_lockHeroCamera` / `bool` | `!=` | `displaySettingsChanged` | `Display/lockHeroCamera`, `false` | Writes `SharedData->lockHeroCamera` before emit | 有额外动作 → **未合并** |
| 21 | `setTooltips` | `m_tooltips` / `int` | `!=` | `displaySettingsChanged` | `Display/tooltips`, `true` | None | 纯样板 → **已合并** |
| 22 | `setGraphicsQuality` | `m_graphicsQuality` / `int` | `!=` | `displaySettingsChanged` | `Display/graphicsQuality`, `true` | None | 纯样板 → **已合并** |
| 23 | `setModeldetail` | `m_modelDetail` / `int` | `!=` | `displaySettingsChanged` | `Display/modelDetail`, `true` | None | 纯样板 → **已合并** |
| 24 | `setAnimquality` | `m_animQuality` / `int` | `!=` | `displaySettingsChanged` | `Display/animQuality`, `true` | None | 纯样板 → **已合并** |
| 25 | `setTexquality` | `m_texQuality` / `int` | `!=` | `displaySettingsChanged` | `Display/texQuality`, `true` | None | 纯样板 → **已合并** |
| 26 | `setParticles` | `m_particles` / `int` | `!=` | `displaySettingsChanged` | `Display/particles`, `true` | None | 纯样板 → **已合并** |
| 27 | `setLights` | `m_lights` / `int` | `!=` | `displaySettingsChanged` | `Display/lights`, `true` | None | 纯样板 → **已合并** |
| 28 | `setUnitshadows` | `m_unitShadows` / `int` | `!=` | `displaySettingsChanged` | `Display/unitShadows`, `true` | None | 纯样板 → **已合并** |
| 29 | `setOcclusion` | `m_occlusion` / `int` | `!=` | `displaySettingsChanged` | `Display/occlusion`, `true` | None | 纯样板 → **已合并** |
| 30 | `setSpellFilter` | `m_spellFilter` / `int` | `!=` | `displaySettingsChanged` | `Display/spellFilter`, `true` | None | 纯样板 → **已合并** |
| 31 | `setEnablePingLimit` | `m_enablePingLimit` / `bool` | `!=` | `displaySettingsChanged` | `Display/enablePingLimit`, `false` | Writes `SharedData->enablePingLimit` before emit | 有额外动作 → **未合并** |
| 32 | `setMaxPingFrequency` | `m_maxPingFrequency` / `float` | `qAbs > 0.01f` | `displaySettingsChanged` | `Display/maxPingFrequency`, `false` | Float epsilon compare + `SharedData->maxPingFrequency` before emit | 有额外动作 → **未合并** |
| 33 | `setMinPingInterval` | `m_minPingInterval` / `int` | `!=` | `displaySettingsChanged` | `Display/minPingInterval`, `false` | Writes `SharedData->minPingInterval` before emit | 有额外动作 → **未合并** |
| 34 | `setLimitSelfPing` | `m_limitSelfPing` / `bool` | `!=` | `displaySettingsChanged` | `Display/limitSelfPing`, `false` | Writes `SharedData->limitSelfPing` before emit | 有额外动作 → **未合并** |
| 35 | `setTerrainFilter` | `m_terrainFilter` / `int` | `!=` | `displaySettingsChanged` | `Display/terrainFilter`, `true` | Writes `SharedData->terrainFilter` before emit | 有额外动作 → **未合并** |
| 36 | `setAllyFilter` | `m_allyFilter` / `int` | `!=` | `displaySettingsChanged` | `Display/allyFilter`, `true` | None | 纯样板 → **已合并** |
| 37 | `setCreepFilter` | `m_creepFilter` / `int` | `!=` | `displaySettingsChanged` | `Display/creepFilter`, `true` | Writes `SharedData->creepFilter` before emit | 有额外动作 → **未合并** |
| 38 | `setFormations` | `m_formations` / `int` | `!=` | `displaySettingsChanged` | `Display/formations`, `true` | None | 纯样板 → **已合并** |
| 39 | `setCurrentMainTabIndex` | `m_currentMainTabIndex` / `int` | `!=` | `currentMainTabIndexChanged` | `Index/currentMainTabIndex`, `false` | None | 纯样板 → **已合并** |
| 40 | `setCurrentSettingsTabIndex` | `m_currentSettingsTabIndex` / `int` | `!=` | `currentSettingsTabIndexChanged` | `Index/currentSettingsTabIndex`, `false` | None | 纯样板 → **已合并** |
| 41 | `setResolutionIndex` | `m_resolutionIndex` / `int` | `!=` | `indexSettingsChanged` | `Index/resolutionIndex`, `false` | None | 纯样板 → **已合并** |
| 42 | `setRefreshRateIndex` | `m_refreshRateIndex` / `int` | `!=` | `indexSettingsChanged` | `Index/refreshRateIndex`, `false` | None | 纯样板 → **已合并** |
| 43 | `setModifyKeyVersionIndex` | `m_modifyKeyVersionIndex` / `int` | `!=` | `keySettingsChanged` | `KeyModify/modifyKeyVersionIndex`, `false` | None | 纯样板 → **已合并** |
| 44 | `setKeySchemeIndex` | `m_keySchemeIndex` / `int` | internal | via `switchKeySchemeInternal` | internal | Delegates to `switchKeySchemeInternal(v, false)` | 有额外动作 → **未合并** |
| 45 | `setKey` | 30 `m_*_Key_*` / `QString` | `==` | *(none)* | *(none)* | Category+index dispatch | 有额外动作 → **未合并** |
| 46 | `setSmartKey_Enabled` | `m_smartKey_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/smartKey_Enabled`, `false` | None | 纯样板 → **已合并** |
| 47 | `setSmartCast_Enabled` | `m_smartCast_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/smartCast_Enabled`, `false` | None | 纯样板 → **已合并** |
| 48 | `setInventory_Enabled` | `m_inventory_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/inventory_Enabled`, `false` | Post-save `updateSharedMemoryEnabled("Inventory", "Enabled", v)` | 有额外动作 → **已复用 `applySetting`** |
| 49 | `setSkill_Enabled` | `m_skill_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/skill_Enabled`, `false` | Post-save `updateSharedMemoryEnabled("Skill", "Enabled", v)` | 有额外动作 → **已复用 `applySetting`** |
| 50 | `setUnit_Enabled` | `m_unit_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/unit_Enabled`, `false` | Post-save `updateSharedMemoryEnabled("Unit", "Enabled", v)` | 有额外动作 → **已复用 `applySetting`** |
| 51 | `setSkillPanel_Enabled` | `m_skillPanel_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/skillPanel_Enabled`, `false` | Post-save `updateSharedMemoryEnabled("SkillPanel", "Enabled", v)` | 有额外动作 → **已复用 `applySetting`** |
| 52 | `setAltF4_Enabled` | `m_altF4_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/altF4_Enabled`, `false` | Post-save `updateSharedMemoryEnabled` + `SystemHotkeyBlocker::setBlockAltF4` | 有额外动作 → **已复用 `applySetting`** |
| 53 | `setWindows_Enabled` | `m_windows_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/windows_Enabled`, `false` | Post-save `updateSharedMemoryEnabled` + `SystemHotkeyBlocker::setBlockWinKey` | 有额外动作 → **已复用 `applySetting`** |
| 54 | `setAltTab_Enabled` | `m_altTab_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/altTab_Enabled`, `false` | Post-save `updateSharedMemoryEnabled` + `SystemHotkeyBlocker::setBlockAltTab` | 有额外动作 → **已复用 `applySetting`** |
| 55 | `setAltQ_Enabled` | `m_altQ_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/altQ_Enabled`, `false` | Post-save `updateSharedMemoryEnabled` + `SystemHotkeyBlocker::setBlockAltQ` | 有额外动作 → **已复用 `applySetting`** |
| 56 | `setCtrlEsc_Enabled` | `m_ctrlEsc_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/ctrlEsc_Enabled`, `false` | Post-save `updateSharedMemoryEnabled` + `SystemHotkeyBlocker::setBlockCtrlEsc` | 有额外动作 → **已复用 `applySetting`** |
| 57 | `setAltEsc_Enabled` | `m_altEsc_Enabled` / `bool` | `!=` | `keySettingsChanged` | `KeyModify/altEsc_Enabled`, `false` | Post-save `updateSharedMemoryEnabled` + `SystemHotkeyBlocker::setBlockAltEsc` | 有额外动作 → **已复用 `applySetting`** |
| 58 | `setMouseSpeed` | `m_mouseSpeed` / `int` | `!=` | `mouseSpeedChanged` | `Control/mouseSpeed`, `true` | None | 纯样板 → **已合并** |
| 59 | `setMouseScroll` | `m_mouseScroll` / `int` | `!=` | `mouseScrollChanged` | `Control/mouseScroll`, `true` | None | 纯样板 → **已合并** |
| 60 | `setCustomCursor` | `m_customCursor` / `bool` | `!=` | `controlSettingsChanged` | `Control/customCursor`, `true` | None | 纯样板 → **已合并** |
| 61 | `setSmoothCamera` | `m_smoothCamera` / `bool` | `!=` | `controlSettingsChanged` | `Control/smoothCamera`, `true` | None | 纯样板 → **已合并** |
| 62 | `setAutoUpdateEnable` | `m_autoUpdateEnable` / `bool` | `!=` | `updateSettingsChanged` | `Updates/autoUpdateEnable`, `false` | None | 纯样板 → **已合并** |
| 63 | `setLastCheckDate` | `m_lastCheckDate` / `QString` | `!=` | `updateSettingsChanged` | `Updates/lastCheckDate`, `false` | None | 纯样板 → **已合并** |
| 64 | `setGameVersion` | `m_gameVersion` / `QString` | `!=` | `advancedSettingsChanged` | `Advanced/gameVersion`, `false` | None | 纯样板 → **已合并** |
| 65 | `setGameLanguage` | `m_gameLanguage` / `QString` | `!=` | `advancedSettingsChanged` | `Advanced/gameLanguage`, `false` | None | 纯样板 → **已合并** |
| 66 | `setTranslateLanguage` | `m_translateLanguage` / `QString` | `!=` | `translateLanguageChanged` | `Chat/translateLanguage`, `false` | Post-save `updateTranslateLanguageToSharedMemory()` | 有额外动作 → **已复用 `applySetting`** |
| 67 | `setTranslateLanguages` | `m_translateLanguages` / `QStringList` | order-insensitive set check | `translateLanguagesChanged` | `Chat/translateLanguages`, `false` | Custom set-membership diff + `DebugHelper::recordTreeLog` | 有额外动作 → **未合并** |
| 68 | `setTranslateSendInterval` | `m_translateSendInterval` / `quint32` | `==` before clamp | `translateSendIntervalChanged` | `Chat/translateSendInterval`, `false` | Early return before `MIN_SEND_INTERVAL` clamp + `SharedData->translate_send_interval` | 有额外动作 → **未合并** |
| 69 | `setCurrentShoutSchemeIndex` | `m_currentShoutSchemeIndex` / `int` | `!=` | `shoutSchemeChanged` | `Chat/currentShoutSchemeIndex`, `false` | Post-save `updateCurrentShoutIndexToSharedMemory()` | 有额外动作 → **已复用 `applySetting`** |
| 70 | `setShoutSchemeList` | `m_shoutSchemes` / `QStringList` | element-wise after normalization | `shoutSchemeChanged` | `Chat/schemeNames`, `false` | Trims + normalizes localized `"Dota常用喊话"` | 有额外动作 → **未合并** |
| 71 | `setAdvancedShoutEffectsEnabled` | `m_advancedShoutEffectsEnabled` / `bool` | `!=` | `advancedShoutEffectsEnabledChanged` | `Chat/advancedShoutEffectsEnabled`, `false` | Post-save `updateAdvancedShoutEffectsToSharedMemory()` | 有额外动作 → **已复用 `applySetting`** |
| 72 | `setLanguageCode` | `m_languageCode` / `QString` | `!=` | `languageCodeChanged` | direct `QSettings` | Loads `QTranslator`, `retranslate()` on QML engine, writes ini | 有额外动作 → **未合并** |
| 73 | `setQmlEngine` | `m_engine` / `QQmlEngine*` | unconditional | *(none)* | *(none)* | Stores engine pointer + `retranslate()` | 有额外动作 → **未合并** |
| 74 | `setGamePath` | `m_gamePath` / `QString` | `!=` | `gamePathChanged(path)` | via `saveGamePath` | Emits signal with argument (not 0-arg), delegates to `saveGamePath` | 有额外动作 → **未合并** |
| 75 | `setReplayPath` | `m_replayPath` / `QString` | `==` after trim/strip | `replayPathChanged(m_replayPath)`, `replaySettingsChanged()` | `Path/ReplayPath`, `false` | Trims quotes, emits **2** signals (one with argument) | 有额外动作 → **未合并** |
| 76 | `setAutoSaveReplay` | `m_autoSaveReplay` / `bool` | `==` | `replaySettingsChanged` | `Replay/autoSaveReplay`, `false` | None | 纯样板 → **已合并** |
| 77 | `setReplaySaveIntervalMinutes` | `m_replaySaveIntervalMinutes` / `int` | `==` after allowlist | `replaySettingsChanged` | `Replay/saveIntervalMinutes`, `false` | Allowlist `{0,60,50,40,30,20,10}` → fallback `0` | 有额外动作 → **已复用 `applySetting`** |
| 78 | `setOpenReplayFolderAfterGame` | `m_openReplayFolderAfterGame` / `bool` | `==` | `replaySettingsChanged` | `Replay/openFolderAfterGame`, `false` | None | 纯样板 → **已合并** |
| 79 | `setReplayNameMode` | `m_replayNameMode` / `int` | `==` after range check | `replaySettingsChanged` | `Replay/nameMode`, `false` | `<0 \|\| >3` → `0` | 有额外动作 → **已复用 `applySetting`** |
| 80 | `setUnlockReplaySpeed` | `m_unlockReplaySpeed` / `bool` | `==` | `replaySettingsChanged` | `Replay/unlockMaxSpeed`, `false` | `updateReplaySettingsToSharedMemory` **between** `emit` and `saveRequest` | 有额外动作 → **未合并** |
| 81 | `setMaxReplaySpeed` | `m_maxReplaySpeed` / `int` | `==` after `{64,128}` check | `replaySettingsChanged` | `Replay/maxSpeed`, `false` | `updateReplaySettingsToSharedMemory` **between** `emit` and `saveRequest` | 有额外动作 → **未合并** |

---

## G4. `getSettingValueByName` Table-Driven Lookup & `settingsdump` (`g4a`, `g4b`)

### Table-Driven Design (`g4b-launcher-setting-lookup.diff`)
- Added `using SettingGetter = QVariant (*)(const SettingsManager *);` and `static const QHash<QString, SettingGetter> &settingValueTable()` (private static member in `SettingsManager`).
- Uses non-capturing lambdas converted to plain function pointers (zero `std::function` heap overhead) for all **106** `"Group/prop"` keys (104 canonical + 2 aliases: `Replay/unlockReplaySpeed`, `Replay/maxReplaySpeed`).
- Preserves exact `QVariant` types (`int`, `bool`, `float`, `QString`, `QStringList`; `Bot/name` returns `QStringLiteral("Custom")` when `m_selectedServer == tr("自定义")`), and returns `QVariant()` for unknown keys.
- **Minor edge-case note**: In the old `KeyModify` branch, `prop.startsWith("inventory_Key_")` called `prop.section('_', 2).toInt()`, which would map a malformed key like `"inventory_Key_foo"` to `0` (`m_inventory_Key_0`). With explicit table entries (`inventory_Key_0`..`5`, `skill_Key_0`..`7`, `unit_Key_0`..`7`, `skillPanel_Key_0`..`7`), malformed keys cleanly return invalid `QVariant()`.
- Under `#ifdef ENABLE_TEST_HOOKS`, `testKnownSettingKeys()` in G4b reads directly from `settingValueTable().keys()` (sorted) — single source of truth.

### Test Command (`g4a-launcher-settingsdump.diff`)
- RemoteControl `settingsdump [path]` added strictly inside `#ifdef ENABLE_TEST_HOOKS` (`managers/AiTestCommands.cpp` + `AiControlManager.cpp` help string).
- Dumps all 106 keys sorted by `group/key`, one per line: `<group/key>\t<QVariant::typeName>\t<value>`.
- Any key whose `prop` (or full key) contains `password`, `token`, `secret`, or `key` (case-insensitive) has its value replaced with `<redacted>`.
- Default path when omitted: `<temp>/war3launcher_settingsdump.txt`. Replies `OK <path> <count>`.
- **OFF build verification**: Full `ENABLE_TEST_HOOKS=OFF` build (`War3Launcher.exe`) scanned for `settingsdump` in both ASCII and UTF-16LE → **0 hits**.

### Key Inventory Cross-Check: `saveRequest(...)` vs `getSettingValueByName(...)` (Report Only — Not Fixed)
Comparing all unique keys passed to `saveRequest(...)` (74 keys across `SettingsManager.cpp`) against the 106 keys handled by `getSettingValueByName(...)`:

1. **In `saveRequest` but MISSING from `getSettingValueByName` (1 key — existing bug, NOT fixed per spec)**:
   - **`Chat/translateSendInterval`** (`SettingsManager.cpp:2272`, in `setTranslateSendInterval`): `saveRequest("Chat/translateSendInterval", false)` schedules a dirty save, which calls `saveSetting` → `getSettingValueByName("Chat", "translateSendInterval")` → returns invalid `QVariant()`.
2. **In `getSettingValueByName` but NOT called via `saveRequest` (33 keys — expected)**:
   - `Path/GamePath` (saved via dedicated `saveGamePath` / registry / AppData flow)
   - 30 `KeyModify/*_Key_*` keys (`inventory_Key_0..5`, `skill_Key_0..7`, `unit_Key_0..7`, `skillPanel_Key_0..7`, saved via `persistActiveKeysToScheme` / `syncKeySetting`)
   - 2 backward-compatibility aliases: `Replay/unlockReplaySpeed` (canonical `Replay/unlockMaxSpeed`), `Replay/maxReplaySpeed` (canonical `Replay/maxSpeed`)
3. **In BOTH `saveRequest` and `getSettingValueByName`**: 73 keys — exact 1-to-1 match.

---

## 未合并项 (Unmerged Items)

1. **War3Bot G1 — Preserved Broadcast Signals**:
   - `BotManager::controlPortChanged`: genuine broadcast to UI & `NetManager`.
   - `War3Bot` 5 log-toggle signals (`sendReceiveLogChanged`, `gameStateLogChanged`, `chatLogChanged`, `netLogChanged`, `bnetLogChanged`): genuine broadcast to all `Client` instances (no `targetClient` guard).
2. **War3Bot G2 — `War3Launcher::NetworkManager::isPrivateOrLocalIp`**:
   - Explicitly out of scope per task spec; kept untouched and compared in `PRIVATE-IP.md`.
3. **War3Launcher G3 — 26 `EXTRA` Setters Kept Intact**:
   - **12 `SharedData` pre-emit mirror setters** (`setWindowModeLockMouse`, `setAlwaysShowHealthBar`, `setAlwaysShowSettingsButton`, `setAlwaysShowLaunchProgress`, `setAlwaysShowLoadingProgress`, `setEnableShowTooltipMessage`, `setLockHeroCamera`, `setEnablePingLimit`, `setMinPingInterval`, `setLimitSelfPing`, `setTerrainFilter`, `setCreepFilter`): write `IpcManager::instance().m_pSharedData->...` *before* `emit displaySettingsChanged()`. Collapsing into `applySetting` would change shared-memory write vs signal order.
   - **2 float-threshold + `SharedData` setters** (`setCameraDistance` with `qAbs < 1.0f` + IPC send; `setMaxPingFrequency` with `qAbs > 0.01f`): non-`!=` float comparison + pre-emit side effects.
   - **2 replay speed setters** (`setUnlockReplaySpeed`, `setMaxReplaySpeed`): call `updateReplaySettingsToSharedMemory` *between* `emit replaySettingsChanged()` and `saveRequest(...)`.
   - **10 custom-logic setters**: `setRenderInfo` (unconditional merge), `setKeySchemeIndex` (delegates to `switchKeySchemeInternal`), `setKey` (30-slot dispatcher), `setTranslateLanguages` (order-insensitive compare + tree log), `setTranslateSendInterval` (early-return-before-clamp + `SharedData`), `setShoutSchemeList` (i18n normalization + element compare), `setLanguageCode` (`QTranslator` + QML `retranslate()` + direct `QSettings`), `setQmlEngine` (engine store + `retranslate()`), `setGamePath` (1-arg signal + `saveGamePath`), `setReplayPath` (quote strip + 2 signals).
4. **War3Launcher G4 — `Chat/translateSendInterval` Missing from `getSettingValueByName`**:
   - Reported in G4 key inventory above; intentionally NOT fixed per task rule ("只报告，不修").

---

## Affected Files

### War3Bot (`06b133e` + G1 + G2)
- `CMakeLists.txt` (G2: add `include/netaddress.h`, `src/netaddress.cpp`)
- `include/botmanager.h` (G1: `dispatchToClient`, `dispatchToClientOrAll`, remove 20 signals)
- `include/client.h` (G1: remove `targetClient` param from 23 methods; G2: remove `isPrivateOrLocalIp`)
- `include/netaddress.h` (G2: new)
- `include/netmanager.h` (G1: remove 2 signals)
- `src/bot.cpp` (G1: update `changeGameCreateInfo` call)
- `src/botmanager.cpp` (G1: 21 targeted dispatch replacements)
- `src/client.cpp` (G1: remove 22 `connect`s & 23 `this != targetClient` guards; G2: call `::isPrivateOrLocalIp`)
- `src/main.cpp` (G1: 1 targeted dispatch; G2: call `::isPrivateOrLocalIp`, remove `isPrivateOrLocalIpAddress`; pure LF preserved)
- `src/netaddress.cpp` (G2: new)
- `src/netmanager.cpp` (G1: 2 targeted dispatch replacements)
- `src/war3bot.cpp` (G1: 2 targeted dispatch replacements)

### War3Launcher (`f54fa5d` + G4a + G3 + G4b)
- `managers/AiControlManager.cpp` (G4a: `settingsdump` in `#ifdef ENABLE_TEST_HOOKS` help text)
- `managers/AiTestCommands.cpp` (G4a: `settingsdump [path]` command under `#ifdef ENABLE_TEST_HOOKS`)
- `managers/SettingsManager.h` (G4a: test hook declarations; G3: `applySetting` template; G4b: `SettingGetter` + `settingValueTable`)
- `managers/SettingsManager.cpp` (G4a: `testKnownSettingKeys`/`testGetSettingValue`; G3: 55 setters consolidated; G4b: table-driven `getSettingValueByName` + `testKnownSettingKeys` backed by table)

---

## Residual Risks
- **G1**: `handleStartWar3` (`botmanager.cpp:2301`) retains `dispatchToClientOrAll` when `bot->client == nullptr` for strict backward compatibility. All other 24 sites have proven non-null `Client*` guards; if a future caller ever passes `nullptr` to `dispatchToClient`, it safely no-ops instead of broadcasting.
- **G2**: In local mode (`is_local=true`), a `war3bot.ini` that previously stored a hostname in `control_addr` will now be rewritten with the detected LAN IPv4 on startup. In public mode (`is_local=false`), a hostname in `control_addr` will now be preserved instead of triggering external IP discovery. Both are intentional per user decision.
- **G3 / G4**: `QHash` key lookup constructs `group + '/' + prop` per `getSettingValueByName` call (only invoked during debounced ini save / `settingsdump`, not on hot frame paths). Zero impact on UI or gameplay latency.
