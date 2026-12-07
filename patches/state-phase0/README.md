# 状态管理重构 · 阶段 0 热修补丁集说明

- **生成模型**：Gemini 4 Neon (Medium)
- **生成时间**：2026-12-07
- **依据**：`analyses/war3-state-inventory.md` + `analyses/war3-room-game-player-state-review.md` 第 6 节
- **范围**：仅阶段 0 最小热修（不引入 `roomId`、`PlayerSession`、`RoomPhase`，不拆 `BotState` 枚举，不改 `Bot::isUnderway()` 定义）。
- **工作区基准**：基于 2026-12-07 当前工作区副本（含 `War3Launcher` 第三批 `m_stateLock` 与其他 agent 的未提交改动，未改动任何仓库源码）。

---

## 1. `git apply --check -p2` 校验输出

### War3Bot（`D:\Qt\workspace\War3Bot`）
```text
Standalone [0a1-predicates.diff]: exit=0
Standalone [0a2-gamecancelled.diff]: exit=0
Standalone [0a3-unhost.diff]: exit=0
Standalone [0a4-client-expired.diff]: exit=0
Standalone [0a5-compare-remove.diff]: exit=0
Standalone [0a6-conn-state.diff]: exit=0
STACKED [0a1..0a6]: exit=0
```

### War3Launcher（`D:\Qt\workspace\War3Launcher`）
```text
Standalone [0b1-game-connection.diff]: exit=0
Standalone [0b2-host-dedupe.diff]: exit=0
Standalone [0b3-roomset-ack.diff]: exit=0
STACKED [0b1..0b3]: exit=0
```

全部 9 个补丁互相独立、无 hunk 冲突，既可单独 `apply` 也可按序叠打。

---

## 2. 0a · War3Bot 补丁详解

### `bot/0a1-predicates.diff`（E-1、E-15：`/roomset` 与 `/leave` 显式状态集合）
- **改动**：`src/botmanager.cpp:2286`（`/leave`）、`src/botmanager.cpp:2499`（`/roomset`）；未改 `Bot::isUnderway()` 定义。
- **行为对比**：
  - `/roomset`：原 `bot->isUnderway() || Starting || Started || Loading` 把 `Waiting`/`Reserved` 判成已开局导致 100% 报 `ERR_GAME_STARTED`；改为显式拒绝 `{Starting, Loading, Started, Finishing}`。
    - **`Finishing` 纳入拒绝理由**：`Finishing` 表示房间已执行 `resetGame()` 正在解散冷却，不允许对关闭中的房间做热更新。
  - `/leave`：原 `!bot->isUnderway() || Waiting || Reserved` 漏掉 `Creating`（建房中房主 `/leave` 误落入「游戏已在战斗中」分支）；改为 `isGameLaunched = {Starting, Loading, Started}`，非已开局一律走房主解散路径。
    - **`Finishing` 不算已开局理由**：`Finishing` 已非战斗态，归入 `!isGameLaunched` 可避免误报「游戏已在战斗中」。

### `bot/0a2-gamecancelled.diff`（E-11：信号中继先缓存 `gameCreateInfo` 再 `after*`）
- **改动**：`src/bot.cpp:364-532`（`Bot::setupClient` 中的信号中继）。
- **逐条核查结果**：除 `gameCancelled` 外，共查出 **5 处**存在「`after*()` 先调用 `resetGame()` 或覆写 `gameCreateInfo`，随后 `emit` 发出空值/新值」的同类问题，已一并修复：
  1. `disconnected`（`:364-370`）：`afterDisconnected` 调 `resetGame(true)` 清空 `gameCreateInfo` → 改为先缓存 `cachedClientId/HostName/RoomName`。
  2. `gameCancelled`（`:428-433`）：`afterGameCancelled` 调 `resetGame(false)` 清空 `gameCreateInfo` → 先缓存再 `emit`。
  3. `visualHostLeft`（`:459-469`）：`afterVisualHostLeft` 用 `newClientId/newHostName`（无继承人时为空）覆写 `gameCreateInfo` → 先缓存原房主信息再 `emit`。
  4. `socketError`（`:472-479`）：`afterSocketError` 调 `resetGame` 清空 `gameCreateInfo`/`pendingTask` 并改写 `state` → 先缓存 `cachedClientId/HostName/RoomName/cachedState/taskOwnerClientId`。
  5. `gameCreateFail`（`:526-532`）：`afterGameCreateFail` 调 `resetGame(false)` 清空 `gameCreateInfo` → 先缓存再 `emit`。
  - *(核查其余中继：`gameCreateSuccess` `:418-420` 原本已缓存；`gameStarting`/`gameStarted`/`hostJoinedGame`/`roomHostChanged`/`gamePingsUpdated`/`gameStateChanged` 的 `after*` 均不清空 `gameCreateInfo`，无需改动。)*

### `bot/0a3-unhost.diff`（E-5、E-12：`/unhost` 权限校验与解锁时机）
- **改动**：`src/botmanager.cpp:3814-3823, 3872-3881`。
- **行为对比**：
  - 原先收到任何 `/unhost` 都在 `:3816` 无条件 `unlockPlayerCreating(clientId, Lobby)`（哪怕是非房主或已开局被拒，也把状态改成了 `Lobby`）；改为仅在 `cancelPendingGameRequest(clientId)` 真正取消了排队请求时解锁，以及在 `Creating`/`Reserved` 早退分支通过 `isOwner` 校验后解锁（正常 `Waiting` 分支在 `:2389, 2416` 已有校验后解锁）。
  - `Creating`/`Reserved` 早退分支（`:3872`）补上 `if (!bot->isOwner(clientId, userName))`，非房主返回 `ERR_NOT_ROOM_HOST` 并拦截。

### `bot/0a4-client-expired.diff`（E-6：`onBotClientExpired` 区分房主与成员并复位 Bot）
- **改动**：`src/botmanager.cpp:4278-4291`。
- **行为对比**：
  - **已开局（`Starting`/`Loading`/`Started`）**：保持现状，不因 Launcher 控制连接 60s 超时打断正在进行的 W3GS 对局，交由对局结束流程回收。
  - **房主未开局过期**：先 `unregisterHostBotMapping(bot, "onBotClientExpired-Host")`，再复用解散路径（`Creating`/`Reserved` 走 `resetGame` + `setIdle`，`Waiting` 等走 `emit unhost(bot, clientId, hostName)`），消除孤儿 Bot。
  - **普通成员未开局过期**：仅对 `m_memberClientIdToBot` 做 compare-and-remove（`it.value() == bot`），绝不碰房主映射和房间本身。

### `bot/0a5-compare-remove.diff`（E-13：全部盲删改为 compare-and-remove）
- **改动**：`include/botmanager.h:199,202`、`src/botmanager.cpp:1175-1340, 1646, 2250, 2293, 2384, 2410, 2529-2542, 3097, 3105, 3165, 3247, 3369-3405, 3428, 3470`。
- **重载处理说明**：
  - `unregisterHostBotMapping(cid, host, room, where)` 的调用方中，`onBotDisconnected` / `onBotGameCancelled` / `onBotSocketError` / `onBotGameCreateFail` 到达时 `bot->gameCreateInfo` 已被 worker 线程 `resetGame()` 清空，无法只靠 `unregisterHostBotMapping(bot)` 获取旧键；因此给该重载和 `unregisterHostClientMapping` 增加默认参数 `QPointer<Bot> expectedBot = nullptr` / `Client *expectedClient = nullptr`，在所有 11 处调用方显式传入 `bot`（或 `existingBot`），实现既保留旧键参数、又严格校验 `it.value() == expectedBot`（及 `expectedBot->client`）才删除。
  - `/roomset`（`:2529, 2539`）移除旧房名改为 `it.value() == bot` / `it.value() == bot->client` 才删。
  - `onBotPlayerLeft`（`:3371, 3376, 3396, 3401`）：成员表改为 compare-and-remove，且仅当 `belongsToThisBot`（确实移除了指向本 `bot` 的映射）时才调用 `unlockPlayerCreating(Lobby)`，避免旧房迟到离房事件误清玩家在新房的状态。

### `bot/0a6-conn-state.diff`（E-2、E-3、E-4：连接状态机修复）
- **改动**：`include/bot.h:81-82`、`src/bot.cpp:663-685, 783-810, 1053-1061, 1451-1464`。
- **关键机制**：
  1. `onBotConnectToHost`（`:1457`）改设 `BotState::Connecting` 并归零 `m_reconnectAttempts`。
  2. `afterSocketError`（`:1053`）在 `Connecting` 遇错时先 `setState(BotState::Disconnected)` 再调 `reconnectToHost()`；`reconnectToHost()` 增加 `MAX_RECONNECT_ATTEMPTS = 5` 上限与线性退避 `(500 + id * 100) * m_reconnectAttempts` ms，`afterConnected()` 成功后清零计数，杜绝无限快速重连。
  3. `afterDisconnected`（`:793`）过期信号判定依据：`if ((client && client->isConnected()) || state == BotState::Disconnected)`（同 worker 线程直连下，若底层 `client` 已重新连上或本就是 `Disconnected` 才算过期）；非 `isUnderway()` 阶段的真实断线将状态切回 `Disconnected`（`needRemove = false`），不再吞掉大厅态断线。
- **修复后连接状态迁移图**：
```mermaid
stateDiagram-v2
    [*] --> Disconnected
    Disconnected --> Connecting : onBotConnectToHost / onBotLogin / reconnectToHost(attempts<=5)
    Connecting --> Connected : afterConnected(attempts=0)
    Connecting --> Disconnected : afterSocketError(先置Disconnected再延时重连) / afterDisconnected
    Connected --> Authenticated : afterAuthenticated
    Connected --> Unregistered : authFailed(账号不存在)
    Connected --> Disconnected : authFailed(其他) / afterDisconnected
    Authenticated --> Idle : onBotSetIdle
    Authenticated --> Disconnected : afterDisconnected(非isUnderway)
    Idle --> Disconnected : afterDisconnected(非isUnderway)
    Finishing --> Disconnected : afterDisconnected(非isUnderway)
```

---

## 3. 0b · War3Launcher 补丁详解

### `launcher/0b1-game-connection.diff`（E-7：`GAME_STATE_STARTED` 保留 `m_gameConnection`）
- **改动**：`managers/RoomManager.h:127-132, 338`、`managers/RoomManager.cpp:2457-2476`、`managers/NetworkManager.cpp:5824-5825`。
- **方案**：在 `RoomLaunchState` 与 `RoomManager` 新增语义明确的 `finishLaunch()`（仅清 `m_launching` 与 `m_pendingDisconnect`，不触碰 `m_gameConnection`），`GAME_STATE_STARTED` 改调 `finishLaunch()`。
- **其他 `setIsLaunching(false, ...)` 调用点核对（全部不受影响，行为完全不变）**：
  - `RoomManager.cpp:117`（启动进度 `< 0` 失败）、`:281`（启动期 War3 退出失败）、`:2469`（`expireLaunchProtection` 启动保护超时未接管）、`:3120`（服务端拒绝 `startWar3`）→ 均为真实启动失败，仍走 `fail(false) → reset()`。
  - `MainUIFunction.cpp:226`（`reportLaunchError`）→ 真实失败；`:442`（复用运行中 war3）→ 无待接管切换，行为不变。
  - `NetworkManager.cpp:5789`（`GAME_STATE_INROOM` `"Revert To InRoom"`）→ 仍走 `keepReplaceProtection = true`，行为不变。
  - `RoomComponent.qml:1283, 1386, 2129, 2136, 2144, 2554, 2638, 2649, 5144` → 退房/取消/报错/复用路径，行为不变。

### `launcher/0b2-host-dedupe.diff`（E-10：`/host` 查重改用完整房名 `[MODE] name`）
- **改动**：`managers/NetworkManager.cpp:7498-7523`。
- **行为对比**：原 `gameState(roomName)` 用无前缀短名查带 `[MODE]` 前缀的表导致恒返回 `IDLE`；现改用 `QString("[%1] %2").arg(mode.toUpper(), roomName)`。
- **「killgame 后立即重建同名房间」防误拦论证**：
  - `killgame` 后虽然 `RoomManager::cleanup(true)` 会发 `clearGameState` 信号（QueuedConnection），但在极短时间内仍可能存在 `RoomManager` 已回到大厅（`!isInRoom() && !isInGame()`）而 `m_roomGameStates` 尚未处理完清理的窗口；
  - 补丁在命中 `gameState(targetFullRoomName) != GAME_STATE_IDLE` 时额外检查 `!isInRoom() && !isInGame()`：若本地已不在任何房间/对局，判定为旧局残留并主动 `clearGameState(targetFullRoomName)` 放行重建，确保 AI 测试每局 `killgame → 立刻 /host AI_DEBUG` 绝不被误拦；若当前确实在房/局内则正常拦截。

### `launcher/0b3-roomset-ack.diff`（E-9：`/roomset` 改为服务端确认后生效）
- **改动**：`managers/RoomManager.h:311-313, 461, 519`、`managers/RoomManager.cpp:3037-3099`、`managers/NetworkManager.cpp:5618, 5659, 5956-5966, 6196, 7474, 7544-7563`、`components/RoomComponent.qml:946-950, 2037-2055, 8375-8440, 8979-8982`。
- **5 项要求逐条核对**：
  1. **发 `/roomset` 带当前（旧）房名**：`updateGameRoomSettings` 不再改 `m_roomName`；`handleChatCommand` 开头保存 `currentRoomName`，在 `/roomset` 校验通过后恢复 `roomName = currentRoomName` 传入 `sendCommandMessage`。
  2. **收到 `MSG_ROOM_SETTINGS_CHANGED` 才更新本地**：保留原有 `clearGameState(old)`/`setGameState(new)`/`setSelectedMode`/`setSelectedMap`/`setSendName`/`setSendPassword("")`/`setRoomName`，并**补齐原先缺失的** `setExpectedHostRoomName(serverRoomName)` 与 `RoomManager::syncConfirmedRoomSettings(serverRoomName, hasPassword)`（更新 `m_lastRoomName` 及确认带密码时的 `m_pendingRoomSettingsPassword`）。
  3. **`S_C_ERROR`（`cmd=/roomset`）通知 UI 且不误发 `roomCreatedFailed`**：`handleErrorResponse` 检测到 `tag.contains("cmd=/roomset")` 后清掉 `m_pendingRoomSettingsPassword` 并排队发射 `RoomManager::roomSettingsUpdateFailed(errorMsg, code)`；`ERR_GAME_NAME_EXISTS` 分支跳过 `roomCreatedFailed`。
  4. **QML「保存中」状态与反馈**：`settingsView` 新增 `isSavingSettings`，保存期间按钮显示 `保存中...` 并禁用；收到 `onRoomSettingsUpdated` 后关闭弹窗并提示成功；收到 `onRoomSettingsUpdateFailed` 后恢复按钮、弹出错误并**保留弹窗与用户输入**。
  5. **5 秒超时处理**：`roomSettingsSaveTimer`（5000ms）超时后解除 `isSavingSettings`、提示「保存房间设置超时，请重试」并保留弹窗与输入；外部隐藏弹窗时（`onVisibleChanged` `!visible`）自动停止定时器并重置状态。

---

## 4. 实机验证清单

| 补丁 | 实机操作 / 命令 | 预期日志与结果 |
|---|---|---|
| `0a1` + `0b3` | 建房停留等待页（`start hold`）→ 点「编辑房间设置」改房名/模式/密码点「确认修改」 | 按钮短暂显示「保存中...」→ Bot 日志 `♻ [/roomset] 房主 ... 热更新房间` → Launcher `tcp_recv.log` 出现 `♻ [TCP] 收到房间设置热更新 (MSG_ROOM_SETTINGS_CHANGED)`，弹窗自动关闭、大厅标题刷新为新房名/模式 |
| `0b3` 失败路径 | 进局开打后再通过 RemoteControl 发 `chat /roomset AP83 FailTest`（或用已占房名测试） | Bot 回 `ERR_GAME_STARTED`（`tag=cmd=/roomset`）；Launcher 本地房名/模式保持原值未污染；UI 弹窗保留输入并弹错 |
| `0a2` + `0a5` | `start hold` 建房 → 强退或 `/unhost` → 2 秒内立即重开同名房间 `AI_DEBUG` | Bot 日志 `onBotGameCancelled` 打印真实房名/房主（不再是空串），新房 `m_roomNameToBot` 与 `PlayerState` 不被旧房迟到事件误清 |
| `0a3` | 开局后发 `/unhost`（确认被拒且 `PlayerState` 未被改成 `Lobby`） | Bot 拒绝 `/unhost`，`PlayerState` 保持 `InGame` |
| `0a6` | 停掉本地 `bnetd` 后启动 `War3Bot`，观察重连日志，再拉起 `bnetd` | Bot 状态走 `Disconnected → Connecting → Disconnected` 并按退避间隔最多重试 5 次，不再出现 `Unregistered` 或 `非断开状态，放弃重连` |
| `0b1` | 正常开局进入游戏（`Start-AiGame.ps1`） | Launcher `game_launch.log` 出现 `🚀 [RoomManager] 启动流程正常完成 (保留游戏连接接管标记)`，局内不断线 |
| `0b2` | `killgame` 后立刻重跑 `Start-AiGame.ps1` 建同名房 `AI_DEBUG` | 不被 `[Host拦截]` 误拦，顺利建房开局 |

### 本地单账号较难直接测的子项及原因
- **`0a3` 非房主 `/unhost` 跨房抢解（`Creating`/`Reserved` 阶段）**：需第二名真人玩家在房主建房的几百毫秒窗口内带房名发送 `/unhost`，单实例 Launcher（`SingleApplication`）无法直接双开，需轻量双客户端脚本或双机验证。
- **`0a4` 房主/成员 60s 心跳超时回收**：单账号可测「房主建房后强杀 Launcher 等 60–80s 看 Bot 是否自动 `unhost`/`resetGame`」；但「非房主成员超时不误清房主映射」需第二名真人客户端。

---

## 5. 留到后续阶段（不在本次补丁范围）

- 清点报告 **E-14**（`m_roomNameToBot` 无锁读写及 `cleanupGhostRooms` 迭代内修改）、**E-16 / E-17**（`afterSocketError` / `onBotSocketError` 分支补全）、**E-18**（同账号多端登录拦截）、**E-19 至 E-27**，以及全部 🟡 项，均按合并方案留至阶段 1–3 处理。
- *(备注：阶段 0 所有补丁均不依赖上述项，可安全独立合入与实机验证。)*
