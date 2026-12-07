# 状态管理重构 · 阶段 1 设计文档（War3Bot 玩家会话表 & 房间代数）

- **作者模型**: Gemini (Antigravity)
- **基线版本**: `War3Bot` `0ef17bf`（分支 `state-phase0`），协议线格式保持与 `War3Launcher` 100% 兼容
- **日期**: 2026-12-07
- **配套补丁**: `1a` → `1b` → `1c` → `1d` → `1e`（外加可选 `c-protocol-drift.diff`）

---

## 1. 设计目标与核心不变量

阶段 1 在 **不改动任何客户端/服务端协议线格式** 的前提下，解决 War3Bot 内部 3 类结构性缺陷：

1. **消除多份权威镜像分裂（1a + 1c）**：删掉 `Client` 侧 7 张零业务读取的副本表，把 `BotManager` 侧 7 张分散映射表（`m_ownerClientIdToBot`、`m_ownerHostNameToBot`、`m_memberClientIdToBot`、`m_memberUserNameToBot`、`m_ownerClientIdToClient`、`m_ownerHostNameToClient`、`m_ownerRoomNameToClient`）收敛为唯一权威表 `m_sessions` + 辅助索引 `m_sessionByUser` + 房间名索引 `m_roomNameToBot`。
2. **消除跨线程迟到信号污染新房间（1b）**：为每个 Bot 引入单调递增的 `roomGeneration`（`quint16`，跳过 0），随 13 个房间生命周期信号携带；`BotManager` 在入口统一拦截 `generation != bot->currentRoomGeneration()` 的过时事件。
3. **收敛状态判定与遗留缺口（1d + 1e）**：用 5 个语义化状态谓词替代手写枚举组合并删除 `isUnderway()`；补齐 `E-14`、`E-16`、`E-17`、`E-20`。

---

## 2. 数据结构

### 2.1 `Bot` 与 `GameCreateInfo` / `PendingTask`（1b）

```cpp
// include/client.h
struct GameCreateInfo {
    quint32 botId      = 0;
    quint16 generation = 0; // 当前房间代数（由 BotManager 分配，热刷新不变）
    ...
};

// include/bot.h
struct PendingTask {
    QPointer<Bot> targetBot = nullptr;
    bool    hasTask         = false;
    quint16 generation      = 0; // 预约建房时已分配的房间代数，避免 afterEnteredChat 二次递增
    ...
};

class Bot : public QObject {
    ...
    std::atomic<quint16> roomGeneration{0};

    quint16 currentRoomGeneration() const {
        return roomGeneration.load(std::memory_order_acquire);
    }
    quint16 advanceRoomGeneration() {
        quint16 next = static_cast<quint16>(roomGeneration.load(std::memory_order_relaxed) + 1);
        if (next == 0) {
            next = 1; // 跳过 0，兼容阶段 2 roomId = (botId << 16) | generation
        }
        roomGeneration.store(next, std::memory_order_release);
        return next;
    }
};
```

**为什么在 `BotManager` 派发建房时递增（而非在 `Bot::onBotCreateGame` 异步槽中递增）？**

- `BotManager`（主线程）与 `Bot`（工作线程）之间通过 `Qt::QueuedConnection` 异步通信。
- 若仅在 `Bot` 线程的 `onBotCreateGame` 中递增：当 `Bot-1` 结束房间 1（`gen=1`）并迅速被 `BotManager` 分配给房间 2 时，`BotManager` 事件队列中可能还排着房间 1 迟到的 `gameCancelled(gen=1)` 或 `playerLeft(gen=1)`。如果 `Bot::onBotCreateGame` 尚未在工作线程执行，`bot->roomGeneration` 仍为 1，迟到事件就会逃过拦截并误删房间 2 状态。
- 改为在 `BotManager` 的 3 个唯一新房派发入口（`selectBotAndCreateGame`、`dispatchPendingGameRequests`、`addBotAndCreateGame`）同步调用 `bot->advanceRoomGeneration()` 并将 `generation` 作为参数传入 `createGame` / `setupPendingTask`：
  1. `BotManager` 线程立即看到 `currentRoomGeneration() == 2`，队列中任何 `gen=1` 的旧事件都会被立刻拦截；
  2. `Bot` 工作线程在 `onBotCreateGame` 运行前若发出旧房事件，仍携带 `gameCreateInfo.generation == 1`，到达 `BotManager` 后同样因 `1 != 2` 被丢弃；
  3. `/roomset` 热刷新仅走 `Client::updateRoomSettings`，不经过派发入口，`generation` 保持不变；
  4. `PendingTask` 触发 `Bot::afterEnteredChat()` 时沿用 `pendingTask.generation`，不二次递增；
  5. `Bot::resetGame()` 只清空 `gameCreateInfo = GameCreateInfo{}`（其中 `generation = 0`），**不把 `Bot::roomGeneration` 清零**；且 `Bot::setupClient()` 中继 lambda 在调用 `afterXxx()` **之前** 先缓存 `const quint16 cachedGen = gameCreateInfo.generation;`，因此正常解散/断线信号仍携带本代 `generation`（能通过校验完成清理），而在 `resetGame` 之后才迟到的脏信号会携带 `cachedGen == 0` 并被 `generation == 0 || generation != currentGen` 自动丢弃。
  6. 与阶段 2 的 `roomId = (botId << 16) | generation` 完全兼容（`generation` 永不为 0，保证 `roomId` 低 16 位非零）。

### 2.2 `BotManager` 玩家会话权威表（1c）

```cpp
// include/botmanager.h
enum class PlayerRole : quint8 {
    None   = 0,
    Member = 1,
    Owner  = 2
};

struct PlayerSession {
    QString clientId;          // Launcher 客户端 ID（直连 W3GS 无 CID 时为空）
    QString userName;          // 原始大小写用户名
    QPointer<Bot> bot;         // 归属 Bot
    quint16 roomGeneration = 0;// 归属房间代数
    PlayerRole role = PlayerRole::None;
};

// 全部由 mutable QReadWriteLock m_botMapLock 保护
QHash<QString, PlayerSession> m_sessions;       // sessionKey -> PlayerSession
QHash<QString, QString>       m_sessionByUser;  // userName.toLower() -> sessionKey
QHash<QString, QPointer<Bot>> m_roomNameToBot;  // roomName.toLower() -> Bot
```

- **`sessionKey` 规则**：`makeSessionKey(clientId, lowerUser)` = `!clientId.isEmpty() ? clientId : "@user:" + lowerUser`。这样即使有非 Launcher 直连 W3GS 玩家（`clientId` 为空），依然能作为正式 `PlayerSession` 落表，并被 `m_sessionByUser` 索引及 `unbindPlayer` / `unbindRoom` 统一回收。
- **`Client*` 推导**：彻底删除 `m_ownerClientMapLock` 与 `m_owner*ToClient` 3 张表，`getClientByRoomOrHost` 直接在 `m_botMapLock` 下从 `m_roomNameToBot` 或 `m_sessions` 查出 `Bot`，返回 `bot->client`。

### 2.3 统一状态谓词（1d）

```cpp
static bool isConnectedToBnet(BotState s); // != Unregistered && != Disconnected && != Connecting
static bool isInLobbyPhase(BotState s);    // Creating / Reserved / Waiting
static bool hasRoom(BotState s);           // isInLobbyPhase(s) || isGameLaunched(s)
static bool isGameLaunched(BotState s);    // Starting / Started
static bool isClosingRoom(BotState s);     // Finishing
```

- `Bot::isOccupied()` 收敛为 `pendingTask.hasTask || hasRoom() || isClosingRoom()`。
- 删除易误读的 `Bot::isUnderway()`（历史上把 `Creating` 与 `Started` 混为一谈）。
- `Protocol::BotState::Loading` 在 `include/protocol.h` 中**保留枚举值**（保证 `S_C_REPORT_BOT_INFO.botState` 线上整数值不变），`Bot::botStateToString` 补齐 `Loading -> "加载中"`，但所有内部业务谓词不再引用 `BotState::Loading`。

---

## 3. 统一写入接口清单与线程模型

| 接口 | 锁与线程模型 | 职责 |
|---|---|---|
| `bindOwner(bot, clientId, userName, roomName, where)` | `BotManager` 线程，`QWriteLocker(&m_botMapLock)` | 写入/更新 Owner 会话、`m_sessionByUser`、`m_roomNameToBot`；触发 E-18 同账号多端冲突告警 |
| `bindMember(bot, clientId, userName, where)` | `BotManager` 线程，`QWriteLocker(&m_botMapLock)` | 写入/更新 Member 会话与 `m_sessionByUser`；同一 `(bot, gen)` 下保留既有 `Owner` 角色（防止房主进房被降级）；触发 E-18 告警 |
| `unbindPlayer(clientId, userName, expectedBot, expectedGen, where)` | `BotManager` 线程，`QWriteLocker(&m_botMapLock)` | 带 `(expectedBot, expectedGen)` compare-and-remove 的单玩家会话解绑，返回是否实际移除（用于 `onBotPlayerLeft` 的归属判定） |
| `unbindRoom(bot, expectedGen, roomName, where)` | `BotManager` 线程，`QWriteLocker(&m_botMapLock)` | 批量清理归属于 `(bot, expectedGen)` 的全部玩家会话、对应 `m_sessionByUser` 条目及 `m_roomNameToBot` 房名映射 |
| `renameRoom(bot, oldRoomName, newRoomName)` | `BotManager` 线程，`QWriteLocker(&m_botMapLock)` | `/roomset` 热改房名：compare-and-remove 旧房名并写入新房名（不改 `roomGeneration`） |
| `clearAllSessions()` | `BotManager` 线程，`QWriteLocker(&m_botMapLock)` | 停服 `cleanup()` 全量清空 |
| `syncPlayerStateForRoom(clientId, expectedBot, expectedGen, newState, roomName, hostName, unlockCreating)` | `BotManager` 线程，`QReadLocker(&m_botMapLock)` 校验后调用 `NetManager` | 在写 `NetManager` `PlayerState` 前核对玩家当前会话归属；若已迁移到新 `(bot, gen)` 则跳过覆写，阻断 E-5/E-6 |

---

## 4. 改前 / 改后对比表

| 维度 | 改前（`0ef17bf`） | 改后（阶段 1 完整栈 `1a..1e`） |
|---|---|---|
| 映射表数量 | 15 张（`BotManager` 8 张 + `Client` 7 张副本） | 3 张（`BotManager`：`m_sessions`、`m_sessionByUser`、`m_roomNameToBot`） |
| 跨线程副本同步 | 每次变更通过 4 个 `*MapChanged` 信号全量拷贝 `QHash` 广播到所有 `Client` | 0 次广播、0 份副本（`1a` 净删 ~270 行） |
| 旧房迟到信号防护 | 仅靠部分位置的 `expectedBot` 指针比对，同一 Bot 快速复用建新房时无法区分代际 | 13 个生命周期信号全携带 `quint16 generation`，`BotManager::isStaleRoomEvent` 统一拦截 |
| 命令路由（`onBotCommandReceived`） | 优先按客户端包内 `roomName` 查找，存在跨房伪造/路由漂移风险 | 房主命令严格走 Owner 会话，成员命令走 Member/Owner 会话；`roomName` 仅作不一致告警 |
| `m_roomNameToBot` 线程安全（E-14） | `isRoomExist`、`onBotPeriodicCheck`、`cleanupGhostRooms` 未加锁或边遍历边 `erase` | 全部读写均在 `m_botMapLock` 保护下；`cleanupGhostRooms` 先快照收集再统一解绑 |
| 大厅房间态断线（E-16） | `Creating/Reserved/Waiting` 发生 `socketError` 时 `needRemove=false`，不调用 `resetGame` | 走 `needRemove=true` + `resetGame` 回收资源 + 自动重连 |
| 已开局断线解锁（E-17） | `onBotSocketError` 遗漏 `BotState::Started`，玩家状态卡死 | 使用 `Bot::isGameLaunched(botState)` 同时覆盖 `Starting` 和 `Started` |
| 控制台跨线程直接操作（E-20） | `main.cpp` `cancel`/`start` 直接跨线程调用 `bot->resetGame` / 改 `bot->state` / 调 `client->startGame` | 通过 `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` 投递至所属线程 |

---

## 5. 所有玩家/房间归属写入点穷举（证明无散落写入绕过统一接口）

下表穷举了 `1a..1e` 全部应用后 `War3Bot` 中**每一处**写入 `m_sessions`、`m_sessionByUser`、`m_roomNameToBot` 的位置：

| 业务场景 | 调用点（`src/botmanager.cpp`） | 调用的统一接口 | 是否经由 `m_botMapLock` |
|---|---|---|---|
| 停服全量清理 | `BotManager::cleanup()` | `clearAllSessions()` | 是 |
| 建房成功（非热刷新） | `BotManager::onBotGameCreateSuccess()` | `bindOwner()` | 是 |
| 房主权限交接（旧房主退出 + 新房主接管） | `BotManager::onBotRoomHostChanged()` | `unbindPlayer()` + `bindOwner()` | 是 |
| 玩家进入房间（W3GS） | `BotManager::onBotPlayerJoined()` | `bindMember()` | 是 |
| 玩家离开房间（W3GS） | `BotManager::onBotPlayerLeft()` | `unbindPlayer()` | 是 |
| `/roomset` 热更新房名 | `BotManager::onBotCooldownCheckCompleted()` | `renameRoom()` | 是 |
| 房主 `/leave` 未开局解散 | `BotManager::onBotCooldownCheckCompleted()` | `unbindRoom()` | 是 |
| 房主 `/unhost` 建房中提前取消（冷却后） | `BotManager::onBotCooldownCheckCompleted()` | `unbindRoom()` | 是 |
| 房主 `/unhost` 等待阶段解散 | `BotManager::onBotCooldownCheckCompleted()` | `unbindRoom()` | 是 |
| 房主 `/unhost` Creating/Reserved 提前取消（收包即拦截） | `BotManager::onBotCommandReceived()` | `unbindRoom()` | 是 |
| Bot 断开连接（当前代数活跃房间） | `BotManager::onBotDisconnected()` | `unbindRoom()` | 是 |
| 游戏取消 | `BotManager::onBotGameCancelled()` | `unbindRoom()` | 是 |
| 视觉房主离开且无继承人 | `BotManager::onBotVisualHostLeft()` | `unbindRoom()` | 是 |
| Bot Socket 异常（当前代数活跃房间） | `BotManager::onBotSocketError()` | `unbindRoom()` | 是 |
| 建房失败 | `BotManager::onBotGameCreateFail()` | `unbindRoom()` | 是 |
| 幽灵房间延迟清理（`isRoomExist`） | `BotManager::isRoomExist()` | `unbindRoom()`（`bot==nullptr` 孤立空指针条目就地加写锁移除） | 是 |
| 幽灵 Bot 清理（Disconnected / BusyTimeout / IdleDirty） | `BotManager::cleanupGhostBots()` | `unbindRoom()` | 是 |
| 幽灵房间定时清理 | `BotManager::cleanupGhostRooms()` | `unbindRoom()`（`bot==nullptr` 孤立空指针条目就地加写锁移除） | 是 |
| 孤儿会话清理 | `BotManager::cleanupUserGhostSession()` | `unbindPlayer()` | 是 |
| 建房前槽位复核发现脏映射 | `BotManager::onBotPlayerInRoomCheckCompleted()` | `unbindPlayer()` | 是 |
| PvPGN 房间列表对账（Finishing / 残留空房） | `BotManager::onBotGameListResponse()` | `unbindRoom()`（`!roomBot` 或房名失配的孤立旧房名键加写锁移除） | 是 |
| 定时巡检建房超时 / 房主进场超时 | `BotManager::onBotPeriodicCheck()` | `unbindRoom()` | 是 |
| 客户端 60s 心跳过期（房主 / 成员） | `BotManager::onBotClientExpired()` | 房主：`unbindRoom()`；成员：`unbindPlayer()` | 是 |

**结论**：除 3 处针对已析构 `QPointer<Bot>`（`bot == nullptr`）或房名失配孤立旧键的加锁清理外，**100% 的玩家与房间归属写入均通过 6 个统一会话写入接口完成**；全仓零散落写入。

---

## 6. 风险与缓解

1. **同账号多客户端并发登录（E-18）**：
   - `m_sessionByUser` 是 `lowerUserName -> sessionKey` 的 1:1 映射。若同一账号在两台客户端（不同 `clientId`）同时处于两个房间，后绑定者会覆盖 `m_sessionByUser[lowerUser]`。
   - **本阶段缓解**：`bindOwner` / `bindMember` 在覆盖前检测 `prevKey != key` 且旧会话仍在活跃房间时，立即打印 `⚠ [多端冲突/E-18]` 告警日志，且按 `clientId` 主键（`m_sessions[cid]`）仍能精确路由各自命令。长期策略见 `README.md` 第 6 节的两个可选方案。
2. **`isStaleRoomEvent` 对连接级事件的影响**：
   - `onBotDisconnected` 与 `onBotSocketError` 兼有"连接级"和"房间级"职责。补丁 `1b` 将连接级日志与 `massDisconnectDetected` 滑动窗口告警保留在 `isStaleRoomEvent` 之前，仅对房间级通知与 `unbindRoom` 施加 `generation != 0 && !isStaleRoomEvent(...)` 守卫，避免空闲 Bot 断线被误报过时或漏掉断线告警。
3. **`Client` 析构时指针悬空风险**：
   - 删掉 `m_owner*ToClient` 裸指针缓存后，`getClientByRoomOrHost` 每次从 `QPointer<Bot>` 推导 `bot->client`，配合 `QPointer` 判空反而比原有裸指针缓存更安全。
