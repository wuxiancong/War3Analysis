# Batch 2 重构设计说明（DESIGN）：War3Bot 跨线程根治（RF-01 → RF-02 → RF-03）

- **任务来源**：`D:\Qt\workspace\War3Analysis\tasks\gemini-refactor-batch2.md`
- **基线提交**：`War3Bot main@957c878`、`workspace main@c1b9f2e`
- **架构原则**：
  - 不新增 `Qt::BlockingQueuedConnection`，不新增锁 `Bot`/`Client` 成员的 `QMutex`；
  - **主线程只读 `BotMirror` 快照，所有跨线程写与 IO 全部经 Qt 队列投递（参数全值拷贝 + `QPointer` 守卫）**；
  - 全部 323 处主线程访问点逐行清单见 [ACCESS-MAP.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch2/ACCESS-MAP.md)。

---

## 一、C1（RF-01 写 / IO 部分）设计与时序分析

### 1. 修改点汇总
| 位置（`957c878`） | 原调用 | 新实现 | 时序变化与影响 |
|---|---|---|---|
| `src/netmanager.cpp:1927, 1943` | `targetBot->client->relayPlayerMessage(...)` / `bot->client->relayPlayerMessage(...)` | `QMetaObject::invokeMethod(client, [safeClient, pidVal, translatedMessage, extraScopeVal]{ ... }, Qt::QueuedConnection)` | 翻译转发为单向发送（fire-and-forget），调用方无后续依赖其同步完成；延迟增加 < 1 ms。 |
| `src/war3bot.cpp:1466` | `bot->client->onClientUpdateGameList(nullptr)` | `emit BotManager::instance()->updateGameList(bot->client)` | 复用既有 queued 信号，结果本就经 `gameListUpdated` 信号异步回传。 |
| `src/war3bot.cpp:335, 533, 1090` | `bot->client->getListenAddr(false)` | `QMetaObject::invokeMethod(bot->client, [safeClient]{ if (safeClient) safeClient->getListenAddr(false); }, Qt::QueuedConnection)` | 3 处均为配置切换/公网解析完成后的尾部广播通知，后续无同步依赖。 |
| `src/main.cpp:1054, 1063-1064` | 主线程直接写 `bot->passWord = pass` 并直调 `setCredentials` / `connectToHost` | `QMetaObject::invokeMethod(bot, [safeBot, pass, targetServer, targetPort]{ const QString effectivePass = pass.isEmpty() ? safeBot->passWord : pass; ... setCredentials(..., effectivePass, ...); }, Qt::QueuedConnection)`（F4：不改写 `bot->passWord`，保持其构造期不可变） | CLI `connect` 命令本为异步触发连接，无同步依赖，且消除对 `passWord` 的反向跨线程写。 |
| `src/main.cpp:1143, 1153` | `bot->client->cancelGame()` | `QMetaObject::invokeMethod(bot->client, [safeClient]{ if (safeClient) safeClient->cancelGame(); }, Qt::QueuedConnection)` | CLI `stop` 命令为异步停止广播，无同步依赖。 |

### 2. `Client::getListenAddr(bool needLog)` 剖析与 C1→C3 过渡期说明
- **修改的成员**：`client.cpp:7180-7260` 会读取 `war3bot.ini` 并修改 `m_isLocal`、`m_controlAddr`、`m_listenAddr`；在公网模式下还会创建 `new QNetworkAccessManager(this)`（原跨线程直调会直接触发 Qt `Cannot create children for a parent that is in a different thread` 警告并导致槽回调线程错位）。
- **`false` 参数含义**：`needLog = false` 表示静默刷新（不打印例行日志），仍执行完整的地址重算、成员写入与 `emit addressChanged(...)`。
- **C1 之后、C3 之前的残留读竞争**：仅应用 C1 时，`War3Bot::rebuildGameList()` 等仍直接读 `bot->client->listenAddr()` / `isConnected()` / `getListenPort(false)`；该类只读竞争在 C3 全部切到 `BotMirror` 后彻底消除。

---

## 二、C2（RF-02）：消除主线程写 `Bot` 与 `BotMirror` 骨架

### 1. 调度时间戳迁移表（原写入点 → 新打点位置 → 时间差影响）

`authenticatedStartTime`、`lastBnetKeepAliveTime`、`finishingStartTime` 已从 `Bot` 彻底删除，由主线程独占 `BotMirror` 维护：

| 原写入位置（`957c878`） | 原语义 | 新打点位置（主线程） | 时间差与影响评估 |
|---|---|---|---|
| `src/bot.cpp:915` (`afterAuthenticated`) | 认证通过进入 `Authenticated`，开启 10s 入池缓冲 | `BotManager::onBotStateChanged`（`newState == Authenticated`） | 晚 1 个 queued 事件循环（< 2 ms），相对 10,000 ms 冷却占比 < 0.02%，无感知。 |
| `src/bot.cpp:981` (`afterEnteredChat`, `!pendingTask.hasTask`) | 进入大厅无待处理任务时重置 10s 缓冲起点 | `BotManager::onBotEnteredChat`（`!hasPendingTask`） | 晚 < 2 ms，与原逻辑完全等价。 |
| `src/bot.cpp:107, 151` (`resetGame` → `Finishing`) | 进入 10s 解散冷却期并清零保活计时 | `BotManager::onBotStateChanged`（`newState == Finishing`） | 晚 < 2 ms；同时清零 `lastBnetKeepAliveTime` 与 `authenticatedStartTime`。 |
| `src/bot.cpp:124` (`resetGame`) | 重置房间时清零 `lastBnetKeepAliveTime = 0` | `onBotStateChanged` 进入 `Finishing` / `Disconnected` 时清零 | 进入下次在线后重新按 `bot->id * 2000` 错峰保活，语义等价。 |
| `src/bot.cpp:146, 155` (`resetGame` → `Disconnected`) | 断开时清零 `finishingStartTime = 0` | `onBotStateChanged`（`newState == Disconnected/Unregistered`） | 晚 < 2 ms；清零全部 3 个时间戳。 |
| `src/botmanager.cpp:4351, 4361` | 周期巡检更新 `lastBnetKeepAliveTime` | 直接读写 `mirror.lastBnetKeepAliveTime` | 顺带补上 `now >= mirror.lastBnetKeepAliveTime` 防首拍无符号减法下溢。 |
| `src/botmanager.cpp:4385, 4400` | 冷却满 10s 清零时间戳并 `emit setIdle` | 直接清零 `mirror.authenticatedStartTime` / `finishingStartTime` | 彻底消除主线程与工作线程互写时间戳的竞争。 |

### 2. `/roomset` 唯一写者架构
- **原问题**：`botmanager.cpp:2581-2584` 在主线程直接写 `bot->gameCreateInfo.{roomName, passWord, gameMode, isSolo}`，而 `BotManager::updateRoomSettings` 信号仅发给 `Client::onClientUpdateRoomSettings`（工作线程上的 `Bot::gameCreateInfo` 无人更新）。
- **新架构**：主线程 `/roomset` 仅更新 `BotMirror`，并发射 `BotManager::updateBotRoomSettings(bot, finalGameName, passWord, displayMode, isSolo)`（`Qt::QueuedConnection`）；工作线程 `Bot::onBotUpdateRoomSettings` 成为 `Bot::gameCreateInfo` 的**唯一写者**，先更新 `Bot::gameCreateInfo` 并发射 `gameCreateInfoChanged`，再在同一事件循环内同步调用 `client->updateRoomSettings(...)` 并推送快照。

### 3. `BotMirror` 生命周期与防 Bot ID 复用
- **创建**：在 `BotManager::addBot()` 与 `addBotAndCreateGame()` 中调用 `ensureMirror(bot)`（C3 在建房路径调用 `recordCreateGameIntent()`），记录 `mirror.botId = bot->id` 与 `mirror.botPtr = bot`。
- **防 ID 复用**：`cleanup()` 清空 `m_botMirrors`；在 `pruneDestroyedBotFromPools(botId)` 与 `purgeBotFromAllPools(targetBot)` 中，**仅在确认 `m_bots` 中已无任何同 `botId` 的存活 `Bot` 实例之后**才 `m_botMirrors.remove(botId)`；同时 `onBotSnapshot()` 校验 `mirror.botPtr == bot`，防止迟到快照写进同号新 Bot 的 Mirror。

---

## 三、C3（RF-03 + RF-01 读部分）：`BotSnapshot` 与完整 `BotMirror`

### 1. `BotSnapshot` 结构与发射点清单
- 定义在 `include/bot.h` 并以 `Q_DECLARE_METATYPE(BotSnapshot)` + `qRegisterMetaType<BotSnapshot>("BotSnapshot")`（在 `Bot::Bot` 与 `BotManager::BotManager` 双处注册）确保跨线程 queued 信号按值安全拷贝。
- **单次拷贝量级与合并策略**：
  - `BotSnapshot` 包含 ~10 个标量、`QString`（隐式共享 COW，构造开销极低）、`memberClientIds` / `humanPlayerNames`（房间最多 10 人，合计约 300–500 字节）。
  - 高频事件（玩家进/出、人数变更、端口变更）走 `scheduleSnapshot(false)`：同一工作线程事件循环内通过 `m_snapshotScheduled` + `QTimer::singleShot(0, this, &Bot::emitSnapshotNow)` 自动合并为 1 次发射；
  - 关键状态迁移（`setState`、`resetGame`、`setupGameInfo`、`onBotUpdateRoomSettings`、`afterGameStateChanged`、`onBotSetupClient`）走 `emitSnapshotNow()` 立即发射，且在 `Bot::setState()` 中先于 `emit stateChanged(...)` 发射，保证主线程进入 `onBotStateChanged()` 时 Mirror 已是最新状态；
  - `ramUsageStr` 在工作线程内部每 5 秒节流重算一次（`m_lastRamCalcMs`），避免高频快照重复遍历 `Client` 内存容器。

### 2. 代次（`appliedCreateGen` / `roomGeneration`）、序号（`snapshotSeq`）、过渡态超时（F2）与主线程意图冲突裁决（F3/F6）
- **同代排序**：每个 `Bot` 维护工作线程单调递增的 `m_snapshotSeq`；主线程 `onBotSnapshot()` 严格丢弃 `snap.snapshotSeq <= m.lastSnapshotSeq` 的乱序/重复快照。
- **工作线程已应用建房代次 `appliedCreateGen`（F3 + F6 返工关键点）**：
  - `Bot` 在工作线程维护两个语义分离的代次字段：
    1. `gameCreateInfo.generation`（上报为 `snap.roomGeneration`）：当前活跃房间代次，在 `setupGameInfo()` 中写入、`resetGame()` 中归零；
    2. `m_appliedCreateGen`（上报为 `snap.appliedCreateGen`）：工作线程**最近一次实际执行 `setupGameInfo()` 所应用的建房代次**，`resetGame()` **不归零**（只在下一次 `setupGameInfo()` 推进）。
  - **为什么需要区分（F6 `afterGameCreateFail → resetGame` 时序分析）**：
    - 建房被 `bnetd` 拒绝（如重名 `ERR_GAME_NAME_EXISTS`）时，`Bot::afterGameCreateFail()` 调用 `resetGame(false, "CreateFail")`；`resetGame` 会**先**将 `gameCreateInfo = GameCreateInfo()`（使 `roomGeneration = 0`），**再** `setState(Finishing/Disconnected)` 发射快照。
    - 若仅用 `snap.roomGeneration == m.intentRoomGen` 判定 `createInFlight`，则该失败快照的 `roomGeneration = 0 != intentRoomGen`，会导致 `createInFlight` 持续成立长达 15 秒、Mirror 保留失败房名/密码，甚至在 15 秒超时清掉 `pendingCommand` 后以 `Idle + 脏 roomName` 触发 `cleanupGhostBots-IdleDirtyData`。
    - 改用 `snap.appliedCreateGen` 后：
      - 派单后、工作线程执行 `setupGameInfo()` 之前发出的任何旧快照，`snap.appliedCreateGen` 仍为上一代（`< m.intentRoomGen`），`createInFlight` 成立，既不会把主线程写入的房名/密码覆盖为空，也不会在 `addBotAndCreateGame` 的 `Disconnected`/`Connecting` 快照上过早清掉 `PendingCommand::CreateGame`；
      - 一旦工作线程执行过 `setupGameInfo()`，`snap.appliedCreateGen == m.intentRoomGen`：
        - 建房成功路径：`Bot::hasRoom(snap.state)` 成立 → `createInFlight` 结束并清除 `PendingCommand::CreateGame`；
        - 建房失败路径（`afterGameCreateFail → resetGame`）：`snap.appliedCreateGen == m.intentRoomGen` 仍成立，且 `snap.state` 为 `Finishing`/`Idle`/`Disconnected` 且 `!snap.hasPendingTask` → `onBotSnapshot()` **当场**结束 `createInFlight`、清除 `PendingCommand::CreateGame` 并用空快照覆写清空 `roomName`/`passWord` 等意图字段，Bot 冷却结束即恢复可派单 `Idle`，零 `IdleDirtyData` 误报。
- **过渡态双重超时兜底与超时脏字段清理（F2 + F6 返工关键点）**：
  - 所有读取 `pendingCommand` 的入口（`isOccupied`、`isStartPendingOrLaunched`、`isCancelOrResetPending`、`selectBotAndCreateGame`、`dispatchPendingGameRequests`、`isGhostBot`、`classifyGhostRoom`、`onBotGameListResponse`、`reconnectDroppedBots`、`onBotPeriodicCheck`）统一改走带 15 秒超时判断的 `BotMirror::livePendingCommand(nowMs)` / `hasLivePendingCommand(nowMs)`；
  - 同时 `BotManager::onBotPeriodicCheck()` 每秒主动扫描 `m_bots`，将超过 `PENDING_COMMAND_TIMEOUT_MS`（15 秒）未确认的 `mirror.pendingCommand` 直接复位为 `None` 并记告警日志；若过期命令为 `PendingCommand::CreateGame` 且当前 `!Bot::hasRoom(mirror.state)`，同步清空残留的意图房间字段（`roomName`/`hostName`/`ownerClientId`/`passWord`/`gameMode`/`isSolo`/`createTime`），防止超时兜底后留下 `Idle + 脏 roomName` 触发 `cleanupGhostBots-IdleDirtyData`。
- **`handlePreJoinRoom` 建房 / 改设置瞬间零空密码保证**：
  - 主线程在发出 `createGame` 与 `updateBotRoomSettings` 的同一时刻立即将 `roomName`、`hostName`、`ownerClientId`、`passWord`、`gameMode`、`isSolo` 写入 `BotMirror`，并记录 `intentRoomGen = generation` 与 `pendingCommand = CreateGame / UpdateRoomSettings`。
  - 在 `createInFlight` 或 `roomSetInFlight` 窗口内，`onBotSnapshot()` 保留主线程意图字段不被旧快照回滚，同时正常更新正交字段（`bnetConnected`、`listenPort`、`ramUsageStr` 等）。因此 `NetManager::handlePreJoinRoom()` 通过 `findBotMirrorByClient(targetClient)` 读取 `passWord` 与 `isOwner()` 时，建房与高频 `/roomset` 瞬间只会读到最新合法值（绝不为空或乱码）。

### 3. 7 类逻辑竞态逐条消除对照表

| # | 竞态类别 | 原代码位置（`957c878`） | 原竞态时序 | 新代码判断（基于 `BotMirror` + `PendingCommand`） | 为什么不再出错 |
|---|---|---|---|---|---|
| **1** | **派单** | `botmanager.cpp:963-974, 2895-2901` | `takeFirst()` 读工作线程 `candidate->state` / `pendingTask`；工作线程刚断开而 `stateChanged` 未到或前序 `createGame` 仍在队列时误派/漏派 | 统一判 `m.state == Idle && !m.hasPendingTask && m.pendingCommand == None`；选中后立即 `recordCreateGameIntent()` 置 `PendingCommand::CreateGame` | 主线程在发出 `createGame` 瞬间即锁定 Mirror 过渡态，绝不会被重复选中。 |
| **2** | **幽灵房清理** | `botmanager.cpp:1450-1599, 4416-4465` | 周期巡检读活 `bot->state` / `gameCreateInfo` 时，主线程刚发 `createGame` / `unhost` / `resetGame` 尚未在工作线程执行，误判为脏数据或幽灵房并重复发 `resetGame + unbindRoom` | `isGhostBot` / `classifyGhostRoom` 全部改读 `BotMirror`，对 15s 内处于 `CreateGame` / `Unhost` / `ResetGame` 过渡态的 Bot 直接返回非幽灵 | 过渡态保护期内不再误拆在途房间或把刚写意图房名的 `Idle` Bot 当脏数据。 |
| **3** | **`onBotGameListResponse` 对账** | `botmanager.cpp:2709-2750` | 列表回包对账时工作线程刚复用 `roomBot` 建新房，主线程读到不一致状态误拆新房间 | 改读 `mirrorForBot(roomBot)`，若 `pendingCommand == CreateGame` 直接跳过本次对账；房名/状态/人数均取自一致的 Mirror 快照 | 正在建房中的复用 Bot 受到过渡态保护，不会被旧列表包误拆。 |
| **4** | **`/leave` `/unhost` `/roomset` 与 `/start` 竞态** | `botmanager.cpp:2349, 2417, 2559, 4208, 4652` | 主线程刚 `emit startGame`，工作线程尚未切 `Starting`，紧随而来的 `/unhost` 或 `/roomset` 仍见 `Waiting` 而放行 | 发射 `startGame` 瞬间调用 `markPendingCommand(bot, StartGame)`；`/unhost`、`/roomset`、`/leave` 统一检查 `mirror.isStartPendingOrLaunched()` | `/start` 发出后 0 ms 内主线程即拒绝后续 `/unhost` 与 `/roomset`。 |
| **5** | **幽灵会话清理** | `botmanager.cpp:1683-1686, 2035-2044` | 读工作线程 `existingBot->state` 判断是否仍在活跃房间，与排队中的 `stateChanged` / `disconnected` 竞争 | 全部改读主线程 `mirrorForBot(existingBot).state` | 与主线程 `m_sessions` / `m_roomNameToBot` 在同一事件序列上保持严格一致。 |
| **6** | **掉线重连判定** | `botmanager.cpp:499, 512` | 读工作线程 `bot->state == Disconnected` 决定是否 `emit connectToHost`，可能对已自动重连或刚发出重连的 Bot 重复发连接 | 改读 `mirror.state == Disconnected && mirror.pendingCommand != ConnectToHost`，发连接前标记 `PendingCommand::ConnectToHost` | 同一断开周期内不会重复投递 `connectToHost`。 |
| **7** | **冷却清零** | `botmanager.cpp:4381-4408` | 主线程清零 `bot->authenticatedStartTime` / `finishingStartTime` 与工作线程重入 `Finishing` / `Authenticated` 写同一字段竞争 | 时间戳仅主线程 `BotMirror` 持有（C2），发射 `setIdle` 时标记 `PendingCommand::SetIdle` 并跳过重复触发 | 单线程写 + 过渡态去重，绝不会误清新一轮冷却或重复发 `setIdle`。 |

---

## 四、专项评估与顺带修正

### 1. 既有 `Qt::BlockingQueuedConnection` 死锁风险评估
- **唯一位置**：`BotManager::dissolveMatchRoom()`（`botmanager.cpp:1023`）：主线程调用 `QMetaObject::invokeMethod(bot->client, "clearMatchRoster", Qt::BlockingQueuedConnection)`。
- **死锁分析**：
  - 调用方向为 `主线程 → Bot 工作线程`。
  - 工作线程 `Client` / `Bot` 向主线程的所有通信均为 `Qt::QueuedConnection`（异步信号，不阻塞等待主线程），且 `Client::clearMatchRoster()` 仅清理本地 `m_matchRoster` 集合，不调用主线程也不申请与主线程共享的锁（`m_botMapLock` / `m_playerInfosLock`）。
  - 唯一理论风险是 `BotManager::~BotManager()` 已开始 `thread->quit()` 但仍有外部调用 `dissolveMatchRoom()`——实务中 `cleanup()` 先停网络服务再停线程，不会在析构期触发。因此当前无死锁条件，按规则 6 保持不动。

### 2. UI 在线 / 离线数量顺带修正
- **问题**：原 `War3Bot::updateData()`（`war3bot.cpp:969-971`）与 `main.cpp:1420-1422` 使用 `(state != Disconnected && state != Unregistered) || (bot->client && bot->client->isConnected())`，导致认证失败被隔离或已断开但底层 TCP 尚未收 FIN 的 Bot 仍被计入“在线”，界面“已离线”恒为 0。
- **修正**：改读 `BotMirror` 后，只需 2 行即可修正为 `(m.state != BotState::Disconnected && m.state != BotState::Unregistered) && !BotManager::instance()->isBotQuarantined(bot->id)`，既消除跨线程读 `isConnected()`，又使“在线 / 离线”计数与业务状态及隔离状态自洽。

### 3. 日志关键字与测试脚本兼容性
- 本批**未改动** `Test-StateRefactor.ps1` 与 `Test-Batch1Refactor.ps1` 所依赖的任何已有日志关键字（`[状态更新]`、`[池状态]`、`[掉线隔离]`、`[自动重连开关]`、`[解除隔离]`、`[/roomset]`、`拒绝执行解散命令`、`拒绝热更新` 等全部原样保留）。
- 仅新增只读 IPC 命令 `mirrordump`（无 `processEvents`），输出 `🪞 [镜像状态]` 与 `🪞 [镜像汇总] mismatch=<N>` 供 `Test-Batch2Concurrency.ps1` 断言池与 Mirror 一致性。

### 4. 已知残留风险
- `Bot::setupClient` 完成后 `bot->client` 指针在 `~Bot()` 前保持不变，但理论上在 `addBot()` 后到 `onBotSetupClient` 赋值 `client` 之间的极短窗口内，主线程若读 `bot->client` 判空存在一次性写-读无原子修饰（白名单内保留，实际各业务入口均等 `clientSetupCompleted` 或 `onBotStateChanged` 才操作）。后续可在下一批将 `Bot::client` 指针读取进一步收口为 `std::atomic<Client*>` 或由 `clientSetupCompleted(bot, client)` 参数传入主线程。
