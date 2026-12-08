# War3Launcher + War3Bot 综合代码重构审查报告

- **分析模型**：Gemini 4 Neon (Medium)
- **分析目的**：在状态管理重构（阶段 0–4 与验证缺口修补）完成后，对 `War3Launcher`（非 AI 部分）与 `War3Bot` 进行只读架构与代码质量审查，覆盖跨线程安全（R1）、协议去重与 0x02 遗留（R2）、巨型文件与函数拆分（R3）、重复代码合并（R4）、状态与生命周期（R5）、死代码与过时注释（R6）及其他工程债（R7），输出可分批独立提交与验证的重构清单。
- **命名方式**：按 `war3-analysis-save.md` 规则，正文 `war3-refactor-audit.md`，配套导图 `war3-refactor-audit-mindmap.md`。
- **分析时间**：2026-12-08
- **基线提交**：
  - `War3Bot`：`main@44373f6`（工作区干净）
  - `War3Launcher`：`master@45f6a9a`（工作区干净）
- **审查范围与去重**：
  - 排除 `War3Launcher/hooker/war3hook_ai*.cpp`、`War3Launcher/hooker/*.inl`、`War3Bot/updates/`、`War3Bot/lib/`。
  - 已核对 `analyses/war3launcher-code-review.md`（🔴-1~17、🟠-1~9、🟡-1~5）、`analyses/war3launcher-cross-thread-calls*.md` 与 `analyses/war3-state-refactor-summary.md` §6，不重复已报条目，仅在存在新发现或结构延伸处引用原编号。

---

## 结论置顶（Executive Summary）

本次审查共梳理出 **16 项**重构条目：**P0（真实缺陷/高风险竞态或漂移）6 项**、**P1（高维护成本/近期建议做）9 项**、**P2（低风险清理）1 项**。

### 全部发现总表

| 编号 | 优先级 | 仓库 | 方向 | 标题 | 估计改动量 |
|---|:---:|---|:---:|---|---|
| **RF-01** | **P0** | War3Bot | R1 | 主线程直接跨线程调用工作线程 `Client` 方法与 Socket（含 `relayPlayerMessage` / `getListenAddr` 写状态） | ~180 行 / 4 文件 |
| **RF-02** | **P0** | War3Bot | R1 | 主线程直接跨线程写入 `Bot` 可变字段（`gameCreateInfo` 与 3 个调度时间戳） | ~120 行 / 3 文件 |
| **RF-03** | **P0** | War3Bot | R1 | 主线程无锁读 `Bot` 状态引发的数据竞争与 7 类逻辑竞态 → 统一 `BotMirror` 快照架构 | ~600 行 / 6 文件 |
| **RF-04** | **P0** | 双仓 | R2 | 双份 `protocol.h` 已发生枚举漂移（`LSC_CHECK_DISK_SPACE` 等 2 项缺失），缺单一事实来源或一致性门禁 | ~120 行 / 3 文件 + 1 脚本 |
| **RF-07** | **P0** | 双仓 | R4 | 平台封包/CRC16/SHA-256 签名逻辑 4 处重复，且 `War3Bot/src/client.cpp:3293` 内联重复签名密钥 | ~200 行 / 5 文件 |
| **RF-10** | **P0** | War3Bot | R5 | 池集合（`m_idleBots`/`m_busyBots`/`m_initializingBotIds`/`m_droppedBotIds`）清理不完整，重启后存在 ID 碰撞与指针泄漏 | ~150 行 / 2 文件 |
| **RF-11** | **P0** | War3Bot | R5 | 掉线后永久失败的 Bot 无限滞留 `m_droppedBotIds`，永久占用在途容量不再补池（§13.2 深化） | ~180 行 / 3 文件 |
| **RF-05** | **P1** | 双仓 | R2 | 协议升级 `0x02` 后残留的旧端兼容分支（`kCSPreJoinRoomPacketBaseSize`、`roomId == 0` 绕过、`union` 别名） | ~80 行 / 5 文件 |
| **RF-06** | **P1** | 双仓 | R3 | 5 个巨型文件（`NetworkManager.cpp`、`client.cpp`、`RoomComponent.qml`、`SettingsComponent.qml`、`main.qml`）拆分路线与 34 个 ≥300 行函数清单 | 分阶段推进（首批 ~400 行搬迁） |
| **RF-08** | **P1** | 双仓 | R4 | 高频协议与业务辅助样板重复（错误包下发 35+ 处、`isPrivateOrLocalIp`、`commandNeedInRoom`、W3GS 构包器、树形日志） | ~500 行净减 / 8 文件 |
| **RF-09** | **P1** | 双仓 | R4 | `Client` 23 个 `onClient*` 广播槽 O(N) 无效唤醒、`SettingsManager` 81 个 setter 与 QML 重复弹窗/按钮模板 | ~450 行净减 / 6 文件 |
| **RF-12** | **P1** | War3Launcher | R5 | `RoomPhase` 之外散落 11 组重叠生命周期 Bool 标志（含双份 `m_isLaunchProtecting`、`m_isCreateProcessing`、`AiControlManager` 7 守卫） | ~450 行 / 8 文件 |
| **RF-14** | **P1** | War3Launcher | R7 | 6 条测试专用 RC 命令及生产类钩子无条件编入 Release（补充 `war3launcher-code-review.md` 🔴-1） | ~160 行 / 6 文件 |
| **RF-15** | **P1** | 双仓 | R7 | 配置源分散（`War3Bot` 4 套 `war3bot.ini` 探测/25+ 临时 `QSettings`）、跨仓魔数（端口/超时/进度）与错误处理不统一 | ~350 行 / 12 文件 |
| **RF-16** | **P1** | War3Launcher | R7 | 非 AI Hooker 基础层结构债（1,796 `extern`、139 个 `std::map` 版本偏移、`Code:305` 无超时开环启动、68 处样板 Inline Hook） | 分阶段推进（首批 ~300 行） |
| **RF-13** | **P2** | 双仓 | R6 | 死代码、5 处不可达 `break`、3 段大块注释代码、15 个无调用者 `Q_INVOKABLE`/信号与 12 处过时“阶段 N”注释 | ~150 行删除 / 12 文件 |

> 注：RF-01/02/03 均属 War3Bot R1 跨线程问题，拆为 3 条以区分“直接跨线程调对象/Socket”“跨线程写”“跨线程读+逻辑竞态”的紧急程度，但共享同一套 `BotMirror` 目标架构，建议按批连续落地。

### 建议执行顺序（分批，每批可独立提交与验证）

| 批次 | 包含条目 | 目标与独立性说明 | 建议验证方式 |
|---|---|---|---|
| **Batch 1（止血与防漂移）** | RF-04、RF-07、RF-10、RF-11 | 最低改动风险修复真实隐患：统一 `protocol.h` 门禁、消除内联密钥与封包重复、修补 Bot 池集合泄漏与永久掉线 Bot 占容。 | 编译双仓 + 协议一致性脚本 + `Test-StateRefactor.ps1` 全套 + 新增“坏密码 Bot 掉线补池”与“BotManager 重启”测试。 |
| **Batch 2（War3Bot 跨线程根治）** | RF-01 → RF-02 → RF-03 | 先消掉主线程直调 `Client` Socket/写状态（RF-01/02），再引入主线程 `BotMirror` 承接全部只读视图与调度判断（RF-03）。 | ThreadSanitizer / 并发压测（多 Bot 建房+高频 `/roomset`+掉线重连+管理端刷新）+ `Test-StateRefactor.ps1`。 |
| **Batch 3（协议清理与 Launcher 状态收口）** | RF-05、RF-12、RF-14 | 清除 0x02 前旧端分支；将双份 `m_isLaunchProtecting`、`m_isCreateProcessing` 等收敛进子状态机；用 `ENABLE_TEST_HOOKS` 隔离测试 RC 命令。 | `Test-StateRefactor.ps1`（S1–S10）+ Release 构建筑检确认测试钩子编出。 |
| **Batch 4（巨型文件首批拆分与去重）** | RF-06（Step 1）、RF-08、RF-09 | 按“最小风险先拆”顺序：`SettingsComponent.qml` 拆页 → `NetworkManager.cpp` 拆 TURN/IPC → `client.cpp` 拆 W3GS 构包/收口 23 个广播槽；合并错误包/IP 判断等重复辅助。 | 编译 + 零功能变更回归（`Start-AiGame.ps1` + 建房/进房/切服/设置保存）。 |
| **Batch 5（工程债与死代码清理）** | RF-15、RF-16（先做 `Code:305` 看门狗与静态版本表）、RF-13 | 统一 `BotConfig` 与跨仓常量头；给 Hooker 自动登录流水线加单阶段超时与 `ret4` 恢复；清理死代码与过时阶段注释。 | 编译 + 弱网/阻断 bnetd 实机验证 `Code:305` 不再无限卡死 + 静态编译零未引用告警。 |

---

## R1：War3Bot 跨线程安全（头号重点）

### 线程模型现状
- `War3Bot`、`BotManager`、`NetManager` 均运行在**主线程**（`NetManager` 未 `moveToThread`）。
- 每个 `Bot` 在 `War3Bot/src/botmanager.cpp:653`（`addBot`）与 `1017`（`addBotAndCreateGame`）被 `moveToThread(m_workerThreads[bot->id % m_threadCount])` 移至工作线程，其 `Client` 在工作线程的 `Bot::onBotSetupClient` 中创建。
- 现有同步原语极少：`Bot` 仅 `std::atomic<quint16> roomGeneration`（`bot.h:95-107`），`Client` 仅 `QReadWriteLock m_preJoinLock`（保护 `m_preJoinData`）。**其余所有 `Bot`/`Client` 成员均无锁。**

### 跨线程访问完整分类表

| 分类 | 位置（`War3Bot/`） | 访问内容 | 说明 |
|---|---|---|---|
| **数据竞争（直调工作线程对象/Socket）** | `src/netmanager.cpp:1988, 2004` | `bot->client->relayPlayerMessage(...)` | 主线程遍历 `Client::m_players` 并直接向工作线程玩家 `QTcpSocket` 写数据。 |
| **数据竞争（直调工作线程对象/Socket）** | `src/war3bot.cpp:1466` | `bot->client->onClientUpdateGameList(nullptr)` | 主线程直调工作线程槽函数，直接向工作线程 `m_tcpSocket` 发 BNCS `0x09`。 |
| **数据竞争（直调写状态）** | `src/war3bot.cpp:335, 533, 1090` | `bot->client->getListenAddr(false)` | 该函数在 `client.cpp:7221-7226` **修改** `m_isLocal`/`m_controlAddr`/`m_listenAddr`。 |
| **数据竞争（跨线程读 Socket/容器）** | `src/war3bot.cpp:69, 76, 570-571, 615, 638, 645, 647, 952, 961, 1359, 1402, 1405, 1407, 1465`；`src/netmanager.cpp:1739-1742, 2003`；`src/botmanager.cpp:2445, 2585, 3121` | `isConnected()`、`getListenPort(false)`、`getRamUsageString()`、`getClientIdsInRoom()`、`getHumanCount()`、`getPlayers()`、`getRoomPassword()`、`isOwner()`、`getHostName()`、`currentRoomName()` 等 | 无锁读工作线程 `QTcpSocket`/`QUdpSocket` 状态、遍历 `QHash`/`QVector`、`QString`。 |
| **数据竞争（主线程直接写 `Bot`）** | `src/botmanager.cpp:2562-2565` | `bot->gameCreateInfo.{roomName, passWord, gameMode, isSolo} = ...` | 工作线程在 `resetGame`/`setupGameInfo`（`bot.cpp:128, 167-177`）同步改写 `gameCreateInfo`（含非原子 `QString`）。 |
| **数据竞争（主线程直接写 `Bot`）** | `src/botmanager.cpp:4131, 4141, 4165, 4180` | 写 `bot->lastBnetKeepAliveTime` / `authenticatedStartTime` / `finishingStartTime` | 工作线程在 `bot.cpp:123, 145, 150, 154, 905, 971` 并发写入同一字段。 |
| **数据竞争（无锁读 `Bot` 可变字段）** | `src/botmanager.cpp` 60+ 处、`src/war3bot.cpp` 15+ 处、`src/netmanager.cpp:1995` | 读 `bot->state`、`bot->gameState`、`bot->gameCreateInfo.*`、`bot->pendingTask.*`、`bot->port`、`bot->client` | 工作线程在 `Bot::setState()`/`resetGame()`/`after*` 中无锁改写（含非原子 `QString` 整体赋值）。 |
| **逻辑竞态（7 类）** | `src/botmanager.cpp:489, 502, 1425-1584, 1664-1667, 2016-2019, 2330, 2398, 2421, 2540, 2690-2743, 2828-2835, 3988, 4161-4188, 4196-4247, 4429, 4445` | 基于工作线程“陈旧/在途” `bot->state` 与 `gameCreateInfo` 做主线程派单、幽灵清理、`/unhost`/`/roomset` 放行、冷却清零与重连判定 | 信号队列存在时间差，主线程读到的快照与已入队未执行的命令顺序不一致。 |
| **无害（不可变/原子/正确派发）** | `bot->id`、`userName`、`passWord`、`assignedThreadName`（`moveToThread` 前写入）；`bot->currentRoomGeneration()`/`currentRoomId()`/`advanceRoomGeneration()`（`std::atomic`）；`botmanager.cpp:974-978`（`BlockingQueuedConnection`）；仅作指针比较的不透明 `Client*` 令牌；主线程独占的 `m_tempRegistrationClient` | 构造期不可变、原子访问或正确跨线程封送 | 无需改动。 |

---

### [P0] RF-01. War3Bot 主线程直接跨线程调用工作线程 `Client` 方法与 Socket
- **位置**：
  - `War3Bot/src/netmanager.cpp:1988, 2003-2004, 1739-1742`
  - `War3Bot/src/war3bot.cpp:69, 76, 335, 533, 570-571, 615, 638, 645, 647, 952, 961, 1090, 1337-1407, 1465-1466`
  - `War3Bot/src/botmanager.cpp:2445, 2585, 3121`
- **现状**：主线程的 `NetManager`、`War3Bot`、`BotManager` 直接通过 `bot->client->...` 调用工作线程 `Client` 的成员函数，既包含写 Socket 与改写成员（如 `relayPlayerMessage`、`onClientUpdateGameList`、`getListenAddr(false)`），也包含无锁遍历 `m_players`/`m_gameSlots` 容器与读取 `QTcpSocket`/`QUdpSocket` 状态：
  ```cpp
  // War3Bot/src/netmanager.cpp:1988
  targetBot->client->relayPlayerMessage(senderName, translatedText, chatFlag, team);
  // War3Bot/src/war3bot.cpp:1466
  if (bot && bot->client && bot->client->isConnected()) {
      bot->client->onClientUpdateGameList(nullptr);
  }
  ```
- **为什么要改**：Qt 的 `QTcpSocket`/`QUdpSocket` 严禁跨线程调用（会触发 `QSocketNotifier` 告警、缓冲区破坏甚至段错误）；`getListenAddr(false)` 会并发改写 `m_listenAddr`（`QString`）；主线程遍历 `m_players`（`QHash`）同时工作线程增删玩家会直接触发迭代器失效崩溃。
- **建议**：
  1. 将所有写/IO 类调用改为 `Qt::QueuedConnection` 信号或 `QMetaObject::invokeMethod(bot->client, ..., Qt::QueuedConnection)`：`relayPlayerMessage` 改为 `relayTranslatedMessage` 信号；`war3bot.cpp:1466` 改为 `emit BotManager::instance()->updateGameList(bot->client)`；`getListenAddr(false)` 改为工作线程刷新信号。
  2. 将所有读状态/容器类调用（`isConnected`、`getListenPort`、`getRamUsageString`、`getClientIdsInRoom`、`getRoomPassword`、`isOwner`、`getHostName`、`getHumanCount`、`getPlayers`）迁至 RF-03 的主线程 `BotMirror` 快照。
- **代价与风险**：约 180 行 / 4 文件（`netmanager.cpp`、`war3bot.cpp`、`botmanager.cpp`、`client.cpp`）；需注意异步化后 `NetManager::handlePreJoinRoom`（`1739-1742`）依赖的密码/房主字段必须在建房/改设置同步更新 `BotMirror`，避免瞬间读到旧值。
- **验证**：多 Bot 同时在线状态下触发翻译转发、周期游戏列表刷新、管理端 UI 刷新与大量玩家进出房，确认日志无 `QObject::killTimer` / `QSocketNotifier` 跨线程警告且无崩溃；跑 `Scripts/Test-StateRefactor.ps1` 全场景。

### [P0] RF-02. War3Bot 主线程直接跨线程写入 `Bot` 可变字段
- **位置**：
  - `War3Bot/src/botmanager.cpp:2562-2565`（写 `bot->gameCreateInfo.{roomName, passWord, gameMode, isSolo}`）
  - `War3Bot/src/botmanager.cpp:4131, 4141`（写 `bot->lastBnetKeepAliveTime`）
  - `War3Bot/src/botmanager.cpp:4165`（写 `bot->authenticatedStartTime`）
  - `War3Bot/src/botmanager.cpp:4180`（写 `bot->finishingStartTime`）
- **现状**：主线程在处理 `/roomset`（`onBotCooldownCheckCompleted`）和周期巡检（`onBotPeriodicCheck`）时直接修改归属工作线程的 `Bot` 成员变量，而工作线程同时在 `Bot::resetGame`（`bot.cpp:123, 128, 145, 150, 154`）、`setupGameInfo`（`bot.cpp:167-177`）与 `afterAuthenticated`/`afterEnteredChat`（`bot.cpp:905, 971`）写入这些字段：
  ```cpp
  // War3Bot/src/botmanager.cpp:2562-2565
  bot->gameCreateInfo.roomName = effectiveRoomName;
  bot->gameCreateInfo.passWord = effectivePassword;
  bot->gameCreateInfo.gameMode = effectiveMode;
  bot->gameCreateInfo.isSolo = effectiveIsSolo;
  ```
- **为什么要改**：`QString` 赋值在两线程并发写同一对象时存在引用计数与内存释放竞争（UB / 偶发崩溃）；3 个调度时间戳由两线程互写，会导致主线程误清零工作线程刚写入的新冷却时间戳（见 RF-03 逻辑竞态）。
- **建议**：
  1. 将 `lastBnetKeepAliveTime`、`authenticatedStartTime`、`finishingStartTime` 彻底移出 `Bot`，改为仅由主线程 `BotMirror` 持有与维护（工作线程只发 `stateChanged` 通知，主线程在收到 `Authenticated`/`Finishing` 时打点）。
  2. `botmanager.cpp:2562-2565` 不再直接写 `bot->gameCreateInfo`，改为只更新主线程 `BotMirror`，由已有的 `updateRoomSettings` 信号在工作线程更新 `Bot`/`Client`。
- **代价与风险**：约 120 行 / 3 文件（`bot.h`、`bot.cpp`、`botmanager.cpp`）；风险低，逻辑边界更清晰。
- **验证**：高频连续执行 `/roomset` 与退房冷却，配合 `Scripts/Test-StateRefactor.ps1` 验证房名/密码更新生效且 10s 冷却时间准确。

### [P0] RF-03. War3Bot 主线程无锁读 `Bot` 状态与 7 类逻辑竞态（统一 `BotMirror` 架构）
- **位置**：
  - 无锁读 `bot->state` / `gameCreateInfo` / `pendingTask`：`War3Bot/src/botmanager.cpp` 60+ 处（`489..4445`）、`War3Bot/src/war3bot.cpp` 15+ 处（`72..1386`）、`War3Bot/src/netmanager.cpp:1995`
  - 7 类逻辑竞态：`War3Bot/src/botmanager.cpp:2828-2835`（派单）、`1425-1584 & 4196-4247`（幽灵房清理）、`2690-2743`（`onBotGameListResponse` 对账）、`2330, 2398, 2421, 2540, 3988, 4429, 4445`（`/leave` `/unhost` `/roomset` 放行）、`1664-1667, 2016-2019`（幽灵会话清理）、`489, 502`（掉线重连）、`4161-4188`（冷却清零）
- **现状**：主线程大量业务决策直接读取工作线程的裸成员，且因为“工作线程改态”与“主线程已入队命令/未送达 `stateChanged`”存在时间差，主线程看到的 `bot->state` 与自己维护的池/会话表经常不同步。例如派单时：
  ```cpp
  // War3Bot/src/botmanager.cpp:2828-2835
  QPointer<Bot> candidate = m_idleBots.takeFirst();
  if (!candidate || !candidate->client || candidate->state != BotState::Idle || candidate->pendingTask.hasTask) {
      continue; // 若工作线程刚切态而 queued stateChanged 未到，或前序 createGame 仍在队列中，均出现误判
  }
  ```
- **为什么要改**：一方面存在 C++ 数据竞争（尤其 `QString` 类型的 `roomName`/`hostName`/`clientId` 在 `resetGame()` 整体重置期间被主线程并发读取）；另一方面引发真实逻辑竞态：例如 `emit startGame` 已发但工作线程尚未切 `Starting` 时，主线程仍见 `Waiting` 并放行 `/unhost` 或 `/roomset`；`onBotGameListResponse` 对账时误拆刚复用的新房间；周期巡检误判过渡态 Bot 为幽灵房并重复发 `unbindRoom + resetGame + setIdle`。
- **建议**：在 `BotManager` 引入**主线程独占的 `BotMirror` 快照表**作为统一修法架构：
  ```cpp
  struct BotMirror {
      quint32  botId = 0;
      QString  userName, threadName, threadCode;
      quint32  osThreadId = 0;
      BotState state = BotState::Disconnected;
      GameState gameState = GAME_STATE_IDLE;
      quint16  roomGeneration = 0;
      // 房间快照（由工作线程通过 queued 信号推送）
      QString  roomName, hostName, ownerClientId, roomPassword, gameMode;
      bool     isSolo = false, hostJoined = false, isLiveMatchActive = false;
      quint8   humanCount = 0, maxPlayers = 10;
      QStringList memberClientIds;
      qint64   createTime = 0, matchStartTime = 0;
      // 待处理任务与网络端点快照
      bool     hasPendingTask = false;
      QString  pendingTaskClientId;
      qint64   pendingTaskRequestTime = 0;
      QString  listenAddr;
      quint16  listenPort = 0;
      bool     bnetConnected = false;
      QString  ramUsageStr;
      // 主线程独占调度时间戳（从 Bot 迁出）
      quint64  authenticatedStartTime = 0;
      quint64  finishingStartTime = 0;
      quint64  lastBnetKeepAliveTime = 0;
  };
  QHash<quint32, BotMirror> m_botMirrors;
  ```
  - 工作线程 `Bot` 在每次 `setState`、`setupGameInfo`、`resetGame`、玩家进出、端口变更、游戏状态变更时发射轻量级 `BotSnapshot`（值拷贝，带 `roomGeneration`）给主线程。
  - `BotManager`、`War3Bot`、`NetManager` 的所有只读查询与调度判断**全部改读 `m_botMirrors[botId]`**，并结合 `roomGeneration` 丢弃旧代快照，彻底禁止主线程解引用 `bot->state`/`bot->gameCreateInfo`/`bot->pendingTask`/`bot->client->*`。
- **代价与风险**：约 600 行 / 6 文件（`bot.h/cpp`、`botmanager.h/cpp`、`war3bot.cpp`、`netmanager.cpp`）；需仔细对齐“主线程刚发 `createGame`/`startGame` 到收到工作线程确认快照”之间的局部过渡态（可在 `BotMirror` 上加 `pendingCommand` 标记，避免重复派单或误判幽灵）。
- **验证**：构造高并发建房/退房/快速 `/start`+`/unhost` 竞态压测脚本 + `Scripts/Test-StateRefactor.ps1` 全场景，确认零幽灵误拆、零崩溃、UI 与房间列表数据完全一致。

---

## R2：协议定义重复与 `0x02` 遗留

### [P0] RF-04. `War3Bot/include/protocol.h` 与 `War3Launcher/Protocol.h` 双份维护已发生枚举漂移
- **位置**：
  - `War3Bot/include/protocol.h:217-250`（564 行；第 230 行 `LSC_CHECK_DISK_SPACE = 14`、第 240 行 `LSC_ERR_DISK_SPACE_LOW = 108`）
  - `War3Launcher/Protocol.h:215-248`（562 行；缺失上述 2 个枚举值）
  - 两文件 `512-558`（`MatchPlayerResultWire`、`SCMatchResultPacket` 均缺少 `static_assert(sizeof(...))`）
- **现状**：两份协议头除上述 2 行枚举外完全逐字节一致，但因手工双份同步，已在 `LaunchStateCode1` 产生漂移：
  ```cpp
  // War3Bot/include/protocol.h:230, 240 (War3Launcher/Protocol.h 缺失)
  LSC_CHECK_DISK_SPACE = 14,
  ...
  LSC_ERR_DISK_SPACE_LOW = 108,
  ```
- **为什么要改**：协议头漂移是隐蔽炸弹——今日仅是状态码枚举漏同步，下次若结构体字段或 `pack` 布局漏同步一方，将导致线上二进制错包与静默解析损坏；`SCMatchResultPacket` 缺 `static_assert` 也会放大跨编译器对齐风险。
- **建议**：
  1. **短期（立即可做）**：同步缺失的 2 个枚举值，补齐 `MatchPlayerResultWire` / `SCMatchResultPacket` 的 `static_assert(sizeof(...))`，并在工作区 `Scripts/` 增加协议一致性校验脚本（集成到 CMake `PRE_BUILD` 或 `Sync-War3Run.ps1`），两份文件 SHA-256 不一致即阻断构建。
  2. **长期**：抽为共享子目录/子模块（如 `D:\Qt\workspace\War3Protocol\Protocol.h`），双仓通过 CMake `target_include_directories` 引用同一份头。
- **代价与风险**：约 120 行 / 3 文件 + 1 校验脚本；风险极低。
- **验证**：运行一致性校验脚本确认双仓协议头 100% 一致，双仓全量编译通过。

### [P1] RF-05. 协议升至 `0x02` 后残留的旧端兼容分支与过时注释
- **位置**：
  - `War3Bot/include/protocol.h:337-342`、`War3Launcher/Protocol.h:335-340`（`kCSPreJoinRoomPacketBaseSize`）
  - `War3Bot/src/client.cpp:3384-3400`、`War3Bot/src/netmanager.cpp:1663-1665, 2599-2604`（旧客户端可选 `passWord` 分支）
  - `War3Bot/src/botmanager.cpp:3947-3948`（`roomId == 0` 跳过上行房间代次校验）
  - `War3Bot/include/protocol.h:354-366`、`War3Launcher/Protocol.h:352-364`（`CSRoomPingPacket`/`SCRoomPongPacket` `union { probeId; clientSendTime; }`）
  - `War3Launcher/hooker/war3hook_ipc.cpp:1892`（`header->version = PROTOCOL_VERSION; // 0x01`）
  - `War3Launcher/managers/NetworkManager.cpp:5836`、`War3Launcher/managers/RoomManager.h:293`（“旧端”注释）
- **现状**：双端均已在解包入口硬性拒绝 `version != 0x02`（`War3Bot/src/netmanager.cpp:994`、`War3Launcher/managers/NetworkManager.cpp:3400, 3923`），`0x01` 客户端已不可能连入，但仍保留多处旧端兼容分支：
  ```cpp
  // War3Bot/src/botmanager.cpp:3947-3948
  // 阶段 2 上行 roomId 校验（roomId == 0 兼容旧端，维持阶段 1 行为）
  if (roomId != 0) {
  ```
- **为什么要改**：`botmanager.cpp:3947` 的 `roomId == 0` 豁免会使未携带 `roomId` 的异常/陈旧上行命令绕过阶段 2 代次保护；`kCSPreJoinRoomPacketBaseSize` 让 `CSPreJoinRoomPacket` 的包长校验变成两套规则，增加协议维护心智负担。
- **建议**：
  1. `CSPreJoinRoomPacket` 统一要求 `payloadLen == sizeof(CSPreJoinRoomPacket)`，删除 `kCSPreJoinRoomPacketBaseSize` 及其条件读分支。
  2. 对要求在房内执行的命令（`commandNeedInRoom`），在 `botmanager.cpp:3947` 严格拒绝 `roomId == 0`（而非放行回退）；仅保留真正无房态命令（如 `/host`、`/list`）允许 `roomId == 0`。
  3. 移除 `CSRoomPingPacket`/`SCRoomPongPacket` 的旧字段名 `clientSendTime` 别名（先全局替换调用点为 `probeId`），修正 `war3hook_ipc.cpp:1892` 等处过时注释。
- **代价与风险**：约 80 行 / 5 文件；注意 `NetworkManager.cpp:5836` 在“建房确认前”仍有 `roomId == 0` 的合法过渡期，仅清理注释中的“旧端”字样，不删建房确认前的房名回退。
- **验证**：`Scripts/Test-StateRefactor.ps1`（重点验证密码房预加入、房间代次过滤与跨房旧命令拒绝）。

---

## R3：巨型文件与巨型函数

### 全部 ≥ 300 行函数清单（双仓共 34 个）

#### War3Bot（10 个，排除 `updates/`、`lib/`）

| 排名 | 文件:起止行 | 行数 | 函数名 |
|---:|---|---:|---|
| 1 | `War3Bot/src/matchstatsprovider.cpp:654-3404` | 2,751 | `MatchStatsProvider::loadMatch` |
| 2 | `War3Bot/src/client.cpp:1380-2463` | 1,084 | `Client::handleW3GSPacket` |
| 3 | `War3Bot/src/main.cpp:400-1415` | 1,016 | `main` |
| 4 | `War3Bot/src/client.cpp:732-1259` | 528 | `Client::handleBNETTcpPacket` |
| 5 | `War3Bot/src/netmanager.cpp:81-546` | 466 | `NetManager::setupDatabase` |
| 6 | `War3Bot/src/bot.cpp:325-717` | 393 | `Bot::setupClient` |
| 7 | `War3Bot/src/war3map.cpp:272-658` | 387 | `War3Map::load` |
| 8 | `War3Bot/src/botmanager.cpp:2300-2604` | 305 | `BotManager::onBotCooldownCheckCompleted` |
| 9 | `War3Bot/src/client.cpp:10432-10734` | 303 | `Client::settleMatchResult` |
| 10 | `War3Bot/src/botmanager.cpp:4050-4352` | 303 | `BotManager::onBotPeriodicCheck` |

#### War3Launcher（24 个，排除 `hooker/war3hook_ai*.cpp`、`hooker/*.inl`）

| 排名 | 文件:起止行 | 行数 | 函数名 |
|---:|---|---:|---|
| 1 | `War3Launcher/hooker/war3hook_proto.cpp:316-5513` | 5,198 | `logBNCSPacketDetails` |
| 2 | `War3Launcher/hooker/war3hook_game.cpp:484-2409` | 1,926 | `registerGlobalVariables` |
| 3 | `War3Launcher/hooker/war3hook_threads.cpp:82-1669` | 1,588 | `gameJassVariableDataThread_1` |
| 4 | `War3Launcher/managers/NetworkManager.cpp:8331-9902` | 1,572 | `NetworkManager::dispatchIpcBufferMessage` |
| 5 | `War3Launcher/hooker/war3hook_proto.cpp:5515-6864` | 1,350 | `logW3GSPacketDetails` |
| 6 | `War3Launcher/managers/NetworkManager.cpp:6901-8029` | 1,129 | `NetworkManager::handleChatCommand` |
| 7 | `War3Launcher/managers/AiControlManager.cpp:417-1541` | 1,125 | `AiControlManager::handleRemoteCommand` |
| 8 | `War3Launcher/hooker/war3hook_engine.cpp:2115-2924` | 810 | `findVersionOffset` |
| 9 | `War3Launcher/managers/NetworkManager.cpp:5193-5973` | 781 | `NetworkManager::handleMessageResponse` |
| 10 | `War3Launcher/hooker/war3hook_ipc.cpp:477-1244` | 768 | `dispatchIpcBufferMessage` |
| 11 | `War3Launcher/hooker/war3hook.cpp:1045-1743` | 699 | `newWndProc` |
| 12 | `War3Launcher/hooker/war3hook_game.cpp:2446-3041` | 596 | `debugGlobalVariableOverlap` |
| 13 | `War3Launcher/managers/ReplayManager.cpp:2332-2840` | 509 | `ReplayManager::parseW3gHeader` |
| 14 | `War3Launcher/managers/SettingsManager.cpp:454-920` | 467 | `SettingsManager::loadAllSettingsFromIni` |
| 15 | `War3Launcher/managers/NetworkManager.cpp:6020-6479` | 460 | `NetworkManager::handleErrorResponse` |
| 16 | `War3Launcher/managers/ClientManager.cpp:1018-1428` | 411 | `ClientManager::handleGameList` |
| 17 | `War3Launcher/hooker/war3hook_memhud.cpp:1790-2164` | 375 | `drawAiHud` |
| 18 | `War3Launcher/hooker/war3hook_lobby.cpp:6091-6453` | 363 | `doSomeThingsBeforeCallGameCustomGameEnableHost` |
| 19 | `War3Launcher/hooker/war3hook.cpp:3074-3434` | 361 | `initializeSigns` |
| 20 | `War3Launcher/managers/NetworkManager.cpp:3373-3725` | 353 | `NetworkManager::onTcpReadyRead` |
| 21 | `War3Launcher/hooker/war3hook.cpp:2279-2621` | 343 | `cleanupInitializationData` |
| 22 | `War3Launcher/managers/AiControlManager.cpp:2605-2923` | 319 | `AiControlManager::executeCurrentState` |
| 23 | `War3Launcher/hooker/war3hook_jass.cpp:768-1078` | 311 | `doSomeThingsBeforeCallGameNativeFuncEntryPoint` |
| 24 | `War3Launcher/hooker/war3hook_engine.cpp:3932-4240` | 309 | `sendTargetClickAction` |

---

### [P1] RF-06. 5 个核心巨型文件的渐进拆分方案与第一步切口
- **位置**：
  - `War3Launcher/managers/NetworkManager.cpp`（~12,410 行）
  - `War3Bot/src/client.cpp`（~10,735 行）
  - `War3Launcher/components/RoomComponent.qml`（~8,400 行）
  - `War3Launcher/components/SettingsComponent.qml`（~4,500 行）
  - `War3Bot/main.qml`（~9,300 行）
- **现状**：5 个文件合计超过 45,000 行，单文件承载 5–8 个正交职责（网络传输、协议分发、IPC、聊天指令、TURN、房间 UI、弹窗、设置页、Bot 监控页），导致编译慢、diff 冲突高发、修改一处易牵连全局状态。
- **为什么要改**：高维护成本与高回归风险（此前 `war3launcher-code-review.md` 🟡-1~5 已点出巨型文件问题，本条给出按行段映射的具体拆分蓝图与零行为变化的第一步切口）。
- **建议**（按从易到难排序，先保持类接口不变、仅拆 `.cpp` 编译单元或子 QML 文件）：
  1. **`SettingsComponent.qml`（最容易，第一步首选）**：
     - 现状已按 7 个 `Component` 块自然分界，零共享内部状态重构即可抽出：`SettingsDisplayTab.qml`、`SettingsHotkeyTab.qml`、`SettingsGameTab.qml`、`SettingsAudioTab.qml`、`SettingsNetworkTab.qml`、`SettingsPathTab.qml`、`SettingsAboutTab.qml`。
     - **第一步**：抽出独立无依赖的 `SettingsAboutTab.qml` 与 `SettingsPathTab.qml` 到 `components/settings/`，主文件改用 `Loader`。
  2. **`NetworkManager.cpp`（按编译单元拆分，不改头文件公开接口）**：
     - 职责簇：TCP/UDP 传输与重连（`1-3725`）、下行响应与消息/错误分发（`5193-6899`）、聊天指令解析（`6901-8029`）、IPC 共享内存消息分发（`8331-9902`）、TURN/STUN 中继（`10100-10850`）、封包与工具函数（`10851-12410`）。
     - **第一步**：先把自包含度最高的 TURN 中继迁到 `NetworkManager_Turn.cpp`，再把 `dispatchIpcBufferMessage` 迁到 `NetworkManager_Ipc.cpp`（仍属 `class NetworkManager`，纯代码搬迁零语义变更）。
  3. **`War3Bot/src/client.cpp`（按协议层拆分为同类的多个 `.cpp`）**：
     - 职责簇：BNCS 登录/大厅（`732-1259`）、W3GS 收包处理（`1380-2463`）、平台包与预加入（`3200-3500`）、W3GS 变长构包器（`4949-5343`）、房间指令与设置（`6800-7550`）、23 个 `onClient*` 槽（`8372-9515`）、对局结算与战绩（`9800-10735`）。
     - **第一步**：把纯构包函数（`4949-5343`）与 BNCS 协议处理（`732-1259`）分别拆入 `client_w3gs_codec.cpp`、`client_bncs.cpp`。
  4. **`RoomComponent.qml`**：
     - 职责簇：建房弹窗、房间内槽位列表、底部聊天与指令栏、浮层快捷按钮（6 个脉冲按钮）、积分/历史弹窗、状态与退出连接器。
     - **第一步**：先抽公共原子组件 `FloatingPulseButton.qml`（替代 L5164/5875/6409/6455/7507/7554 6 处重复，见 RF-09），再拆 `CreateRoomDialog.qml`。
  5. **`War3Bot/main.qml`**：
     - 职责簇：导航与顶栏、Bot 列表与池监控页、房间实时面板、数据库/日志/配置页、5 个暗色模态弹窗（`8479/8654/8775/8924/9161`）。
     - **第一步**：抽公共 `DarkModalDialog.qml` 替代 5 处重复弹窗，再将“Bot 池监控”和“对局房间”拆出为独立 QML 页。
- **代价与风险**：每步拆迁均为纯文件重组（单步约 300–600 行搬迁），不改变类成员与信号槽签名，风险可控；QML 拆分需同步更新 `qrc`/CMake 资源列表。
- **验证**：每步拆完执行增量编译 + 启动界面逐页点检（`SettingsComponent` 各页保存/读取；`RoomComponent` 建房/进房/退房；`War3Bot` 管理端刷新）+ `Scripts/Test-StateRefactor.ps1`。

---

## R4：重复代码与可合并的逻辑

### [P0] RF-07. 平台二进制封包/CRC16/SHA-256 签名逻辑 4 处重复，且 `client.cpp` 内联重复签名密钥
- **位置**：
  - `War3Bot/src/netmanager.cpp:759-792, 860-902`（`createPlatformPacket` / 验签）
  - `War3Bot/src/client.cpp:3264-3299`（重复实现 `createPlatformPacket`，且 **第 3293 行内联硬编码签名密钥**，未调用 `NetManager::getAppSecret()` `netmanager.cpp:4101`）
  - `War3Launcher/managers/NetworkManager.cpp:1566-1663, 10879` 与 `War3Launcher/utils/calculate.cpp:5`
- **现状**：封包头填充（`MAGIC`、`VERSION`、`seq`、`CRC16`、`SHA-256` 签名）在双仓共写 4 遍，更严重的是 `War3Bot/src/client.cpp:3293` 绕过 `NetManager::getAppSecret()` 直接内联了一份密钥副本（此处严禁打印密钥内容，仅引用位置）：
  ```cpp
  // War3Bot/src/client.cpp:3291-3295（示意，已脱敏）
  QCryptographicHash hash(QCryptographicHash::Sha256);
  hash.addData(...);
  hash.addData(<inline secret at client.cpp:3293>); // 未调用 NetManager::getAppSecret()
  ```
- **为什么要改**：一旦轮换或外部化签名密钥，极易漏改 `client.cpp:3293` 导致预加入/房间包静默验签失败；4 份 CRC16/签名拼装逻辑增加了协议演进时的出错面。
- **建议**：
  1. 在 `War3Bot` 内抽出单一 `PlatformCodec::buildPacket(type, seq, payload, secret)` 与 `PlatformCodec::verifyPacket(...)`，`client.cpp:3264-3299` 统一复用 `NetManager::getAppSecret()`，立即删除第 3293 行内联密钥。
  2. 在 `War3Launcher` 将 `NetworkManager.cpp:1566-1663` 的封包/CRC16/签名抽为同一接口风格的 `PlatformCodec`（后续可与 RF-04 一起放入共享协议目录）。
- **代价与风险**：约 200 行 / 5 文件；纯封装重构，行为完全等价。
- **验证**：增加单元测试比对重构前后 `buildPacket` 输出字节流完全一致；实机跑登录、建房、预加入、心跳包验签零报错。

### [P1] RF-08. 高频协议与业务辅助样板多处重复
- **位置**：
  - **`S_C_ERROR` / `SCMessagePacket` 下发**：`War3Bot/src/netmanager.cpp:1158-1167, 2555-2560, 3312-3349`、`War3Bot/src/botmanager.cpp` 28 处、`War3Bot/src/client.cpp` 5 处
  - **`isPrivateOrLocalIp` 3 份**：`War3Launcher/managers/NetworkManager.cpp:11018-11058`、`War3Bot/src/client.cpp:7450-7504`、`War3Bot/src/main.cpp:86-98`
  - **`commandNeedInRoom` 2 份**：`War3Launcher/managers/NetworkManager.cpp:11059-11097`、`War3Bot/src/client.cpp:6896-6936`
  - **W3GS 变长构包器 9 份**：`War3Bot/src/client.cpp:4949-5343`（重复写 `0xF7`、包 ID、回填 2 字节小端长度）
  - **手拼树形日志（`┌─`/`├─`/`└─`）**：`War3Launcher` 1,197 行 + `War3Bot` 1,255 行
- **现状**：相同语义散落多处且已开始出现细节分叉（例如 3 份 `isPrivateOrLocalIp` 对 `100.64.0.0/10` CGNAT 与 IPv6-mapped IPv4 覆盖不一致；2 份 `commandNeedInRoom` 未来加指令极易漏改一端；35+ 处手填 `SCMessagePacket` 结构体并手写 `strncpy`/`roomId`）。
- **为什么要改**：双端指令白名单与私网判定分叉会导致“客户端放行但服务端拒绝”或 NAT 穿透误判；2,452 行手拼树形框线日志极度膨胀函数体积（也是多个 ≥300 行函数的直接诱因）。
- **建议**：
  1. `War3Bot` 增加 `NetManager::sendError(clientId, code, msg, roomId)` 与 `sendNotice(...)` 统一填充 `SCMessagePacket`。
  2. `isPrivateOrLocalIp` 与 `commandNeedInRoom` 各自收拢为单处实现（后者可放入共享协议辅助头）。
  3. 为 `client.cpp:4949-5343` 引入轻量 `W3GSWriter`（构造写 `0xF7 + id + 0x0000`，`finish()` 自动回填长度）。
  4. 引入 `LogTreeBuilder`（`title` + `field(k, v)` + `emit()`）逐步替换热路径外的手拼框线。
- **代价与风险**：净减少 ~500 行 / 8 文件；每项均可拆成独立小 PR，几乎无行为风险。
- **验证**：单元测试覆盖 `W3GSWriter` 输出与 `isPrivateOrLocalIp` 边界地址（`127.x`、`10.x`、`172.16-31.x`、`192.168.x`、`::ffff:192.168.1.1`）；`Test-StateRefactor.ps1` 验证错误提示与指令路由。

### [P1] RF-09. `Client` 23 个广播槽无效唤醒、`SettingsManager` 样板与 QML 重复控件
- **位置**：
  - `War3Bot/src/client.cpp:4784, 8372-9515`（23 个 `onClient*` 槽均以 `if (targetClient && this != targetClient) return;` 开头）
  - `War3Launcher/managers/SettingsManager.cpp`（81 个 setter、89 处 `saveRequest`、118 处 `emit`、66 处 `QSettings`）
  - `War3Launcher/components/RoomComponent.qml:5164, 5875, 6409, 6455, 7507, 7554`（6 处近乎相同的脉冲浮层按钮）
  - `War3Bot/main.qml:8479, 8654, 8775, 8924, 9161`（5 处暗色模态弹窗模板）
- **现状**：`BotManager` 对单个 Bot 发指令时通过广播信号通知全部已连接的 `Client` 实例，每个工作线程事件循环都被唤醒并执行指针比对后 `return`：
  ```cpp
  // War3Bot/src/client.cpp:8372+（重复 23 次）
  void Client::onClientSendChat(Client *targetClient, ...) {
      if (targetClient && this != targetClient) return;
  ```
- **为什么要改**：当在线 Bot 数量增长到 N（如 50–200）时，单条房间指令产生 O(N) 次跨线程 `QMetaCallEvent` 堆分配与工作线程唤醒，徒增延迟与 CPU 开销；`SettingsManager` 与 QML 重复模板则显著增加修改样式或新增配置项的出错率。
- **建议**：
  1. `BotManager` 对点对点 Bot 指令改用 `QMetaObject::invokeMethod(targetClient, [targetClient, ...]{ ... }, Qt::QueuedConnection)`，移除广播连接与 23 处 `targetClient != this` 样板（仅真正需要全员广播的指令保留信号）。
  2. `SettingsManager` 用表驱动元数据表（`SettingSpec { key, defaultVal, iniGroup, iniKey }`）或模板 helper 收拢 81 个 setter 的校验/写 INI/发射信号样板。
  3. 抽离 `FloatingPulseButton.qml` 与 `DarkModalDialog.qml` 消除 QML 重复块。
- **代价与风险**：净减少 ~450 行 / 6 文件；改 `invokeMethod` 时需保留 `QPointer<Client>` 防对象析构悬空。
- **验证**：多 Bot 并发下验证聊天、踢人、改设置、开始游戏等 23 类指令全部命中目标 Bot；UI 目视检查浮层按钮与弹窗交互不变。

---

## R5：状态与生命周期

### [P0] RF-10. War3Bot 池集合清理不完整与 `BotState` 迁移漏洞
- **位置**：
  - `War3Bot/src/botmanager.cpp:556-592`（`cleanup()` 漏清 `m_droppedBotIds`、`m_droppedBotPeak`、`m_manualOfflineBotIds`、`m_recentDisconnectTimestamps`、`m_lastMassDisconnectAlertTime`）
  - `War3Bot/src/botmanager.cpp:213`（`initializeBots()` 调用 `cleanup()` 后将 `m_globalBotIdCounter` 重置为 `1`，与残留旧 ID 碰撞）
  - `War3Bot/src/botmanager.cpp:2746-2754`（`onBotDestroyed()` 只清理 `m_bots`，漏清 `m_idleBots`/`m_busyBots`/`m_initializingBotIds`/`m_droppedBotIds`/`m_manualOfflineBotIds`）
  - `War3Bot/src/botmanager.cpp:2759, 2797-2815`（`onBotStateChanged()` 早退跳过池清理；忙态分支漏掉 `BotState::Loading`）
  - `War3Bot/src/botmanager.cpp:998-1009`（`addBotAndCreateGame()` 提前塞入 `m_busyBots` 但未进 `m_bots`，且 `bot.cpp:1846` `if (!client) return;` 导致 `setupPendingTask` 中 `setState(Creating)` 静默失效）
  - `War3Bot/src/botmanager.cpp:1564-1565, 2428-2429, 4002-4003, 4446-4447`（连发 `resetGame + setIdle` 绕过 10s 冷却）
- **现状**：4 个核心集合（`m_idleBots`、`m_busyBots`、`m_initializingBotIds`、`m_droppedBotIds`）加上 `m_manualOfflineBotIds` 在多处各自增删，缺乏单一不变式维护函数：
  ```cpp
  // War3Bot/src/botmanager.cpp:556-592（cleanup 节选）
  m_initializingBotIds.clear();
  m_bots.clear();
  m_idleBots.clear();
  m_busyBots.clear();
  // 遗漏：m_droppedBotIds / m_droppedBotPeak / m_manualOfflineBotIds / m_recentDisconnectTimestamps
  ```
- **为什么要改**：服务重启或重新初始化 Bot 池时，新分配的 `botId = 1, 2...` 会直接命中上次残留的 `m_droppedBotIds` 或 `m_manualOfflineBotIds`，导致新 Bot 被误判为掉线或手动下线；`onBotDestroyed` 遗留空 `QPointer` 与脏 ID 会持续污染容量计算。
- **建议**：
  1. 新增统一 `purgeBotFromAllPools(quint32 botId, QPointer<Bot> bot)`，集中清理全部池/集合与 `m_botMirrors`；在 `QObject::destroyed` 连接时用 lambda 按值捕获 `botId` 调用它。
  2. `cleanup()` 清空所有状态集合并归零 `m_droppedBotPeak` 与断线风暴计时器。
  3. `onBotStateChanged()` 在 `checkBotClient` 早退前先处理断线/销毁清理，并将 `BotState::Loading` 加入忙态分支（或从枚举移除未使用的 `Loading`）。
  4. `Bot::setState()` 去掉 `if (!client) return;` 对无 client 阶段的状态更新静默吞掉（改为仅在发射依赖 client 的日志时判空）。
- **代价与风险**：约 150 行 / 2 文件（`botmanager.cpp`、`bot.cpp`）；风险低，显著收紧状态不变式。
- **验证**：新增测试用例：制造 Bot 掉线与手动下线 → 触发 `cleanup()` + `initializeBots()` → 断言所有集合为空且新 Bot `id=1` 正常入池；再销毁单个 Bot 断言各集合零残留。

### [P0] RF-11. War3Bot 掉线后永久失败的 Bot 无限滞留 `m_droppedBotIds`，永久占用在途容量（§13.2 深化）
- **位置**：
  - `War3Bot/src/botmanager.cpp:2764-2767, 3325-3329`（`noteBotDropped` 入集）
  - `War3Bot/src/botmanager.cpp:2956-2975`（`onBotAuthenticationFailed` 仅移除 `m_initializingBotIds`，**从未移除 `m_droppedBotIds`**）
  - `War3Bot/src/bot.cpp:719-764`（`reconnectToHost` 每 30s 无限重试，无上限）
  - `War3Bot/src/botmanager.cpp:2870-2912`（`reconnectingDroppedBotCount` 与 `ensureIdleBotCapacity` 容量计算）
- **现状**：在线过的 Bot 掉线后进入 `m_droppedBotIds`，此后存在两条死胡同使其**永久滞留**：
  1. **永久认证失败（改密/封禁/删号）**：`afterAuthenticationFailed`（`bot.cpp:909-920`）设为 `Unregistered`/`Disconnected` 且停止重连，但 `onBotAuthenticationFailed` 只清 `m_initializingBotIds`、不清 `m_droppedBotIds`。
  2. **无限重连死循环**：单号被服务端持续踢出但 `reconnectToHost` 无重试上限，永远在 `m_droppedBotIds` 中打转。
  ```cpp
  // War3Bot/src/botmanager.cpp:2897-2898
  const quint32 pending = idleCount + initializingCount + reconnectingCount;
  quint32 missingCount = targetCapacity > pending ? targetCapacity - pending : 0;
  ```
- **为什么要改**：每个永久失效的掉线 Bot 都会让 `reconnectingCount` 永久 `+1`，永久吃掉 `targetCapacity` 的 1 个名额，导致 `ensureIdleBotCapacity()` 永远不再从账号池补新号，同时 `massDisconnectRecovered` 告警永远停在 `remaining > 0`。
- **建议**：
  1. **认证失败立即隔离**：在 `onBotAuthenticationFailed()` 中同时从 `m_initializingBotIds` 与 `m_droppedBotIds` 移除 `bot->id`，移入新集合 `m_quarantinedBotIds`（记录原因），通知 `Bot` 停止重连，更新 `massDisconnectRecovered`（集合清空时归零 `m_droppedBotPeak`），并立即调用 `ensureIdleBotCapacity()` 补池。
  2. **带风暴保护的重试上限**：为每个 `m_droppedBotIds` 记录连续失败次数或首次掉线时间戳（上限如 10 次或 5 分钟）；**关键保护**：仅当至少仍有 1 个其他 Bot 在线（`m_droppedBotIds.size() < activeBotCount`，即确认不是 `bnetd` 全局宕机）时，超限才移入 `m_quarantinedBotIds` 并补池，防止 `bnetd` 整体断网时误把整个 JSON 账号池耗尽。
- **代价与风险**：约 180 行 / 3 文件（`botmanager.h/cpp`、`bot.cpp`）；加入风暴保护后可安全防止全服断网误隔离。
- **验证**：本地 SQLite 修改某在线 Bot 密码后踢掉该 Bot，验证其自动退出 `m_droppedBotIds` 进入隔离并触发补池；再模拟 `bnetd` 全断 6 分钟，验证不触发误隔离且 `bnetd` 恢复后全员重连。

### [P1] RF-12. War3Launcher `RoomPhase` 之外散落 11 组重叠生命周期 Bool 标志
- **位置**：
  - `RoomManager`：`managers/RoomManager.h:106-171, 180, 190-194, 314-321, 554, 559-563`（`m_isCreateProcessing`、`m_launchState` 4 bool、`m_isLaunchFailed`、`m_isGameRunning`、`m_isWar3Exiting`）
  - 双份 `m_isLaunchProtecting`：`managers/NetworkManager.h:513` + `NetworkManager.cpp:1426, 4503, 5969` 与 `managers/IpcManager.h:69` + `IpcManager.cpp:342-343, 426, 533`
  - `NetworkManager`：`managers/NetworkManager.h:498-499, 522-523, 529`（`m_hostCreateValidationPending/Passed`、`m_isBotSwitching` / `m_hasPendingBotSwitch` / `m_roomServerSwitchPending`）
  - `MainUIFunction`：`functions/MainUIFunction.h:137-140`（`m_deferLaunchErrors`）
  - `AiControlManager`：`managers/AiControlManager.h:276-287, 313-314`（`m_running`、5 个 `*Handled` / `m_waitingPathScan`、`m_holdInRoomOnce`）
  - `ClientManager`：`managers/ClientManager.h:164, 166`（`m_isRegistering`）
- **现状**：阶段 3 建立了 `RoomPhase`，但多处仍用外挂 bool 与 `RoomPhase` 并行表达同一生命周期，甚至出现字符串匹配分支与双份存储：
  ```cpp
  // War3Launcher/managers/RoomManager.h:314-317
  bool isLaunching() const {
      const RoomPhase p = roomPhase();
      return p == RoomPhase::Launching || (isLobbyPhase(p) && m_launchState.isLaunching());
  }
  ```
- **为什么要改**：
  - `m_isLaunchProtecting` 在 `NetworkManager` 与 `IpcManager` 各存一份，极易失步；
  - `m_isCreateProcessing` 允许 QML 在 12+ 处直接写属性，导致多处被迫写 `isCreating() || isCreateProcessing()`；
  - `m_launchState::fail()` 依赖 `source.contains("Revert To InRoom")` 字符串判断保活（`RoomManager.cpp:2567, 2707`）；
  - `m_isWar3Exiting` 用 `QTimer::singleShot(0)` 撤旗（`RoomManager.cpp:344-348`），时序脆弱。
- **建议**：明确划分**应折叠进状态机**与**保持正交**的边界：
  - **应折叠**：
    1. `m_isLaunchProtecting` 收口到单一事实来源（`RoomManager` 托管，单向同步给 `IpcManager`）；
    2. `m_isCreateProcessing` + `m_hostCreateValidationPending/Passed` 折叠为 `CreateSubState { Idle, Editing, Validating, Submitting }` 并收口 QML 写权限；
    3. `m_launchState` + `m_isLaunchFailed` 折叠为 `LaunchSubState { Idle, Launching, ReplacingSlot, HandedOver, PendingDisconnect }` + `lastTransitionError`，消除字符串条件；
    4. `m_isGameRunning` + `m_isWar3Exiting` 合并为独立 `War3ProcessState { Stopped, Launching, Running, Exiting }`；
    5. 切服 3 bool 合并为 `ServerSwitchState`；`m_deferLaunchErrors` 改为 RAII scope guard；`ClientManager::m_isRegistering` 并入 `AuthState::AwaitRegister`；`AiControlManager` 7 个守卫 bool 合并为每态上下文与 `RunPolicy`。
  - **保持正交（不要塞进 `RoomPhase`）**：纯 UI 弹窗态（`m_isScorePopupVisible`、`m_isChatPopupVisible`、`m_isEditingSettings`、`m_statsLoading`、`m_preserveRoomListDuringLogin`）、环境资源态（`m_hasMap`/`m_isMapMissing`/`m_isVerifyingMap`/`m_isVersionSwitching`/`m_isNetworkConnected`/`m_isOnHost`）、传输缓存（`IpcManager::m_redirectEnabled`）与会话配置开关。
- **代价与风险**：约 450 行 / 8 文件；建议按上述 5 小点拆成独立 commit，先收口双份 `m_isLaunchProtecting` 和 `m_isCreateProcessing`。
- **验证**：`Scripts/Test-StateRefactor.ps1` 全套（S1–S10），重点覆盖建房取消/失败、启动失败回退房内、War3 退出重登保弹窗与切服流程。

---

## R6：死代码、不可达分支、注释代码与过时注释

> 专项核查结果：按 `45f6a9a` 的 `[房间匹配]` 模式全局扫描双仓 `switch` 首 `case` 前不可达语句，**确认剩余 0 处**；`#if 0` / `if (false)` / `TODO` / `FIXME` 亦为 **0 处**。

### [P2] RF-13. 死代码、5 处不可达 `break`、大段注释代码、15 个无调用者 API 与过时阶段注释
- **位置**：
  - **不可达语句**：`War3Launcher/hooker/war3hook_overlay.cpp:1148, 1151, 1154, 1157, 1160`（`getRenderTypeDescription` 中 5 处 `return` 紧跟 `break;`）
  - **大段注释掉的代码**：
    - `War3Launcher/hooker/war3hook.h:6-36`（31 行，25 个注释掉的 `#define`）
    - `War3Bot/src/netmanager.cpp:3987-4013`（27 行，注释掉的 `NetManager::broadcastGamePings`）
    - `War3Launcher/managers/ClientManager.cpp:216-242`（27 行，注释掉的 `ClientManager::lockRoomListUntilLoginRefresh`）
  - **15 个无调用者 `Q_INVOKABLE` / 信号**：
    - `RoomManager`：`isPlayerInRoom`（`RoomManager.h:370`）、`selectedMapName`（`RoomManager.h:390`）— 0 调用者
    - `NetworkManager`：`getTcpLatency`（`NetworkManager.h:132`）、`getUdpLatency`（`NetworkManager.h:133`）— 0 调用者；`errorReceived`（`NetworkManager.h:219`，有连接但从未 emit）；`unregistrationStatus` / `turnAllocationFailed` / `turnAllocationCreated` / `dataReceived` / `globalConstStringReceived` / `incomingMessageIntercepted`（`NetworkManager.h:216-217, 229-232`，有 emit 但 0 监听者）
    - `BotManager`：`requestAudit`（`botmanager.h:178`，0 监听者）；`resetPendingTask`（`botmanager.h:185`，连接到 `bot.cpp:44` 但从未 emit）
    - `Client`：`isConnecting`（`client.h:588`）、`disconnectPlayerByPid`（`client.h:601`）— 0 调用者
  - **过时阶段/临时注释（13 处）**：
    - `War3Bot/include/bot.h:103`、`War3Bot/include/client.h:643`、`War3Bot/src/botmanager.cpp:3947`
    - `War3Launcher/managers/NetworkManager.cpp:5203, 5836, 6036, 6104, 6931`
    - `War3Launcher/managers/RoomManager.h:240, 256, 293`、`War3Launcher/managers/RoomManager.cpp:499`
    - `War3Launcher/hooker/war3hook_process.cpp:4603`（`// 临时使用 6.83`）
- **现状**：例如 `war3hook_overlay.cpp:1146-1160`：
  ```cpp
  case RenderType::D3D8:
      return L"D3D8";
      break; // 不可达，连续 5 个分支相同
  ```
- **为什么要改**：死信号与无调用者 `Q_INVOKABLE` 会误导后续重构者（以为仍有 QML 或外部依赖）；大段注释函数和“阶段 N”历史标签降低代码可读性。
- **建议**：直接删除不可达 `break`、3 段注释死代码与无外部依赖的死信号/方法（删前用 `rg` 复核 QML 动态调用）；将“阶段 2/3/4”历史标签改写为描述当前不变式的常态注释；核实 `war3hook_process.cpp:4603` 是否仍需硬编码 6.83。
- **代价与风险**：删除约 150 行 / 12 文件；风险极低。
- **验证**：双仓编译通过且运行时 QML 控制台无 `TypeError: ... is not a function` 或信号连接失败警告。

---

## R7：其他值得做的重构

### [P1] RF-14. 6 条测试专用 RC 命令及生产类钩子无条件编入 Release
- **位置**：
  - `War3Launcher/CMakeLists.txt:121, 724-725`（`ENABLED_AI_CONTROL` 仅控制 `AiControlManager.cpp:2103` 默认 bool）
  - `War3Launcher/managers/AiControlManager.cpp:1413-1495`（6 条命令：`probe`、`testfault`、`uileave`、`testlaunch`、`testdetect`、`testinject`）
  - 侵入生产类：`IpcManager::connectRedirectProbe()`（`IpcManager.h:64`）、`MainUIFunction::armTestFault()` / `m_testFault`（`MainUIFunction.h:77-78, 138`、`MainUIFunction.cpp:746-750`）、`AiControlManager::qmlExitRoomRequested()` + `RoomComponent.qml:2696-2700`、`NetworkManager::injectTestGameState()`（`NetworkManager.h:190`、`NetworkManager.cpp:12374-12410`）
- **现状**：除 `war3launcher-code-review.md` 🔴-1 已指出的 `127.0.0.1:6120` 鉴权与 `DebugConfig.ini` 激活风险外，上述 6 条纯自动化测试专用命令及其在生产核心类里埋设的故障注入/协议伪造钩子目前全部无条件编入正式版二进制：
  ```cpp
  // War3Launcher/functions/MainUIFunction.cpp:746-750
  if (m_testFault == QLatin1String("precise_inject_fail")) { ... return false; }
  ```
- **为什么要改**：故障注入（`armTestFault`）与协议包伪造（`injectTestGameState`）属于测试专用后门，留在 Release 生产热路径中既扩大攻击面又污染生产类的核心职责。
- **建议**：新增编译宏 `ENABLE_TEST_HOOKS`（Release 默认 `OFF`，本地自动化测试构建开启 `ON`），将 6 条命令拆入独立文件 `AiTestCommands.cpp`，并用 `#ifdef ENABLE_TEST_HOOKS` 包裹 `MainUIFunction`/`NetworkManager`/`IpcManager` 中的测试成员与 QML 连接。
- **代价与风险**：约 160 行 / 6 文件；对启用 `ENABLE_TEST_HOOKS=ON` 的测试构建行为 100% 不变。
- **验证**：分别以 `ENABLE_TEST_HOOKS=OFF`（验证 Release 编过且二进制不含 `testfault`/`testinject`）与 `ON`（跑 `Scripts/Test-StateRefactor.ps1` 全套）验证。

### [P1] RF-15. 配置源分散、跨仓魔数与错误处理不统一
- **位置**：
  - **War3Bot 配置分散**：`war3bot.ini` 存在 4 套独立路径查找逻辑，6 文件 25+ 处临时构造 `QSettings`（`aicontrolmanager.cpp:64, 123-138, 356`、`botmanager.cpp:222`、`client.cpp:206, 391-397, 439, 466, 3930, 7137, 7217, 7251, 7347, 9905, 10631, 10669`、`main.cpp:713, 932, 979`、`netmanager.cpp:559`、`war3bot.cpp:37..1109`）；其中 `client.cpp:3930, 7137` 绕过自身 `getIniPath()` 硬编码 `appDir + "/config/war3bot.ini"`。
  - **War3Launcher 配置绕过**：`MainUIFunction.cpp:1067-1102`、`DebugHelper.cpp:616-617`、`TranslateManager.cpp:552, 579`、`DotaHeroHelper.cpp:120, 141`、`PathHelper.cpp:442, 455` 绕过 `SettingsManager` 直接创建 `QSettings`。
  - **硬编码端口/超时/进度魔数**：端口 `6112`/`6113`/`6116`/`6120` 在双仓 20+ 处裸写；心跳/冷却/连接超时毫秒数散落于 `NetworkManager.cpp:185-196, 1888, 3271-3307, 5397, 6641, 10236, 10617`、`botmanager.cpp:1453, 4054-4056, 4700`、`client.cpp:55-56, 2983, 7301, 7541, 7780-7782, 7855`；Hooker 进度值 `0..255` 与 `MainUIFunction` `0..100` 双标尺且 `LSC_*` 中文文案表手写分散在 `NetworkManager.cpp:11891+`。
  - **错误处理不统一**：`War3Bot` 协议错误混走 `S_C_ERROR`、包内 `errorCode`、`UPLOAD_ERR_*`；`war3hook_process.cpp:695` 使用 `catch (...)` 静默吞异常。
- **现状**：例如 `client.cpp:3930` 直接拼接路径读 INI，与 `getIniPath()` 探测路径不一致，导致在不同工作目录下读到空配置或错配置。
- **为什么要改**：配置键名与路径漂移极易引发“改了 ini 却不生效”的疑难排错；超时魔数两仓不同步容易造成一端已超时踢人而另一端仍在等待。
- **建议**：
  1. `War3Bot` 引入单例 `BotConfig` 统一启动加载与类型化访问，淘汰 25+ 处零散 `QSettings`。
  2. `War3Launcher` 将 `MainUIFunction::getDisplayValue` 等直读 `GameConfig.ini` 的调用收口到 `SettingsManager`。
  3. 抽出共享常量头（默认端口、核心超时、进度阶段枚举与文案映射表），消除跨仓裸字面量；`war3hook_process.cpp:695` 至少记录结构化错误日志。
- **代价与风险**：约 350 行 / 12 文件；需注意 `BotConfig` 热加载需求（若有运行期修改 ini 的项保留 `reload()` 接口）。
- **验证**：以默认配置与自定义端口/路径配置分别启动本地三件套，确认所有配置项生效且日志无路径缺失警告。

### [P1] RF-16. 非 AI Hooker 基础层结构债（全局符号、偏移表与 `Code:305` 无超时开环启动）
- **位置**：
  - `War3Launcher/hooker/war3hook_internal.h`（4,206 行，声明 **1,796 个 `extern` 全局变量**）
  - `War3Launcher/hooker/war3hook_offsets.cpp`（**139 个 `std::map<std::string, ...>`**）、`war3hook_engine.cpp:1405, 1532, 1552, 1657, 1760, 2115`（6 个重叠 `findVersionOffset*`）、`war3hook_process.cpp:4786, 4836-4901` 与 `functions/MainUIFunction.h:17-52`（多套重复版本表）
  - `War3Launcher/hooker/war3hook_ui.cpp:3843-3876`（覆写连接弹窗虚表为 `ret4` 并上报 `LSC_MODIFY_CONNECT_DIALOG_RENDER_ADDRESS_TO_RET4` `Code:305`，但整个 `hooker/*.cpp` 中 **0 处触发 `LSC_ERR_TIMEOUT`**，无单阶段看门狗也无虚表还原）
  - `War3Launcher/hooker/war3hook_lobby.cpp`（68 处样板 `installInlineHook`/`uninstallInlineHook`）
  - `War3Launcher/hooker/war3hook_ipc.cpp:449-470`（`Sleep(1000)` 轮询）、`war3hook_process.cpp:218-242`（`GetTickCount()` 49.7 天回绕风险）
- **现状**：以用户实机常见痛点 `Code:305` 为例，`war3hook_ui.cpp:3843-3876` 静默隐藏了 Battle.net 连接弹窗，但整个 `100 → 120(305) → 135 → ... → 255` 自动进房流水线完全开环：一旦 305 后战网握手卡住或弹出被隐藏的错误框，Hooker 既不超时上报 `LSC_ERR_TIMEOUT`、也不还原被 `ret4` 吞掉的弹窗虚表，客户端只能干等到 120s 启动保护过期。
- **为什么要改**：
  - `Code:305` 开环流水线是真实卡死根因，优先补齐看门狗可立竿见影改善启动体验；
  - 139 个动态 `std::map<std::string>` 在 DLL 注入时产生上千次堆分配，且 6 套版本表极易在新增 War3 版本时漏改；
  - 1,796 个无命名空间 `extern` 使 Hooker 头文件成为全量重编瓶颈。
- **建议**（分步推进）：
  1. **首批（高收益）**：为自动登录/进房状态机增加单阶段看门狗定时器（如每阶段 15s），超时时还原 `g_gameConnectDialogVtablePatched` 原虚表并上报 `LSC_ERR_TIMEOUT`；将 `war3hook_process.cpp:218-242` 的 `GetTickCount()` 换为 `GetTickCount64()`。
  2. **第二批**：将 139 个 `std::map<std::string>` 整合为按 `enum War3Version` 索引的只读 `constexpr VersionProfile` 静态表，消除运行时红黑树构造与 5 个重叠 `findVersionOffset` 重载。
  3. **第三批**：为 `war3hook_lobby.cpp` 的 68 处 Inline Hook 抽声明式描述符表，并按子系统（`HookNetState`/`HookUiState`/`HookIpcState`）收拢 `war3hook_internal.h` 全局变量。
- **代价与风险**：首批看门狗约 150 行 / 2 文件（低风险）；版本表静态化约 400 行搬迁（需核对 `War3Launcher/versions` 全版本偏移映射零遗漏）。
- **验证**：首批通过阻断/延迟 `bnetd` 连接实机验证 `Code:305` 在设定超时内上报 `LSC_ERR_TIMEOUT` 并正确退出保护态，不再干等 120s；第二批以脚本对比新旧偏移查询对全版本返回完全一致。
