# War3Launcher + War3Bot 房间 / 游戏 / 玩家状态管理全量清点报告

- **分析模型**：Gemini 4 Neon (Medium)
- **分析目的**：配合初稿 [war3-room-game-player-state-review.md](./war3-room-game-player-state-review.md)，对 `War3Bot` 与 `War3Launcher` 的房间 / 游戏 / 玩家状态写点、迁移、谓词、映射表、竞态时序、协议字段及重构草案进行精确到行的只读全量清点，为阶段 0–3 重构提供权威基线。
- **分析时间**：2026-12-07
- **审查范围**：`D:\Qt\workspace\War3Bot`（`include/`、`src/`）、`D:\Qt\workspace\War3Launcher`（`Protocol.h`、`managers/`、`functions/`、`monitors/`、`components/`）；严格只读，未修改任何源码。

---

## 结论置顶

本次全量清点共定位：
- **War3Bot**：`BotState` 写点 **25 处**、谓词/状态组合 **43 处**、映射表写点 **44 处**（另加 `Client` 侧 7 张**零业务读取**的死副本表）、`PlayerState` 写点 **33 处**、路由指令 **14 个**。
- **War3Launcher**：`RoomManager` 布尔量及 `RoomLaunchState` 写点 **120+ 处**（含 QML **46 处**直接写点）、`NetworkManager::m_roomGameStates` 读写 **24 处**、重复存储的核心事实 **9 组**、已证实可到达的非法状态组合 **10 种**、乐观更新 **6 类**、按房名匹配 **13 处**。
- **协议（`Protocol.h` / `protocol.h`）**：携带 `roomName` 的结构体 **8 个**、`S_C_MESSAGE` `tag[64]` 编码 **6 类**，发现两处头文件漂移及 TCP/UDP `version` 校验不对称。
- **核心新增高危发现（初稿未覆盖）**：
  1. `War3Bot/src/bot.cpp:431-432`：`afterGameCancelled()` 先清空 `gameCreateInfo` 再 `emit gameCancelled("", "", "", clientIds)`，导致 `BotManager::onBotGameCancelled` 清理映射成为**空操作**。
  2. `War3Bot/src/botmanager.cpp:3816, 3872`：`/unhost` 在路由入口无条件把发送者 `PlayerState` 置回 `Lobby`，且 `Creating`/`Reserved` 早退分支**无 `isOwner` 校验**（任意玩家带房名即可解散他人建房中房间）。
  3. `War3Bot/src/botmanager.cpp:4278-4291`：`onBotClientExpired` 若命中非房主成员会**误删房主映射**，且删完映射后**不调 `resetGame`/`unhost`**，制造游离孤儿 Bot。
  4. `War3Bot/src/bot.cpp:1457, 793, 1053`：`onBotConnectToHost` 误将状态设为 `Unregistered` 而非 `Connecting`；`afterDisconnected` 对所有 `!isUnderway()` 状态直接 `return`，吞掉真实断线；`Connecting` 遇错后永不满足 `reconnectToHost` 的 `state == Disconnected` 条件而永久卡死。
  5. `War3Launcher/managers/NetworkManager.cpp:5823-5825`：`GAME_STATE_STARTED` 先 `confirmGameConnection()` 置 `m_gameConnection=true`，紧接着 `setIsLaunching(false, "...Launch Finished")` 走 `m_launchState.fail(false)` 调 `reset()` **立刻把 `m_gameConnection` 抹回 `false`**！
  6. `War3Launcher/managers/NetworkManager.cpp:5836-5844`：`GAME_STATE_FINISHED`/`IDLE` 调 `RoomManager::cleanup()`（默认 `force=false`），但 `RoomManager.cpp:385` 在 `m_isInGame`/`isLaunching` 时拒绝清理，导致 `NetworkManager` 已清空状态而 `RoomManager` 卡死在局内。

---

## A. War3Bot 全量清点（`D:\Qt\workspace\War3Bot`）

### A1. `BotState` 迁移表与实际状态图

- **枚举定义**：`include/protocol.h:164-178`（`Unregistered=0, Disconnected=1, Connecting=2, Connected=3, Authenticated=4, Idle=5, Creating=6, Reserved=7, Waiting=8, Starting=9, Loading=10[死状态], Started=11, Finishing=12`）。成员 `BotState state;` 声明于 `include/bot.h:64`（非原子、无锁）。
- **线程模型**：`BotManager` 在主线程；每个 `Bot` 在主线程构造后通过 `moveToThread`（`src/botmanager.cpp:635, 997`）迁至 `m_workerThreads[id % m_threadCount]`；`Client` 在 `Bot::onBotSetupClient`（`src/bot.cpp:330`）中创建，与所属 `Bot` **共处同一 worker 线程**。**例外**：`src/main.cpp:1080` 与 `src/main.cpp:1184` 在主线程直接操作 `Bot`（数据竞争）。

#### 全量 `setState(...)` / `state =` 写点表（25 处）

| # | `文件:行号` | 所在函数 | 运行线程 | 触发事件 | `from → to` |
|---|---|---|---|---|---|
| 1 | `src/bot.cpp:21` | `Bot::Bot` | Main | 构造 | `(init) → Disconnected` |
| 2 | `src/bot.cpp:150` | `Bot::resetGame` | Bot worker（或 **Main** `main.cpp:1080`） | `disconnectFlag==true` | `any(非锁/Finishing除非force) → Disconnected` |
| 3 | `src/bot.cpp:155` | `Bot::resetGame` | Bot worker（或 **Main** `main.cpp:1080`） | `disconnectFlag==false && client->isConnected()` | `any → Finishing` |
| 4 | `src/bot.cpp:159` | `Bot::resetGame` | Bot worker（或 **Main** `main.cpp:1080`） | `!client \|\| !isConnected()` | `any → Disconnected`（`!client` 时 `setState:1736` 空操作） |
| 5 | `src/bot.cpp:200` | `Bot::setupPendingTask` | Bot worker / Main(`botmanager.cpp:984` 迁线程前) | 排入建房任务 | `any → Creating`（`botmanager.cpp:984` 因 `!client` 为空操作） |
| 6 | `src/bot.cpp:674` | `Bot::reconnectToHost` | Bot worker | 重连定时器触发且 `state==Disconnected` | `Disconnected → Connecting` |
| 7 | `src/bot.cpp:785` | `Bot::afterConnected` | Bot worker | `Client::connected` | `any → Connected` |
| 8 | `src/bot.cpp:815` | `Bot::afterAuthenticated` | Bot worker | `Client::authenticated` | `Connected → Authenticated` |
| 9 | `src/bot.cpp:825` | `Bot::afterAuthenticationFailed` | Bot worker | 认证失败(`"账号不存在"`) | `Connected → Unregistered` |
| 10 | `src/bot.cpp:827` | `Bot::afterAuthenticationFailed` | Bot worker | 认证失败(其他原因) | `Connected → Disconnected` |
| 11 | `src/bot.cpp:849` | `Bot::afterEnteredChat` | Bot worker | `pendingTask && !client` | `any → Authenticated`（**死代码**：`!client` 时 `setState` 空操作） |
| 12 | `src/bot.cpp:876` | `Bot::afterEnteredChat` | Bot worker | `pendingTask && client` | `Authenticated → Creating` |
| 13 | `src/bot.cpp:885` | `Bot::afterMapLoadSuccess` | Bot worker | `Client::mapLoadSuccess` | `any → Creating` |
| 14 | `src/bot.cpp:929` | `Bot::afterGameCreateSuccess` | Bot worker | `Client::gameCreateSuccess` | `Creating → Waiting`(热刷新) 或 `Reserved`(首次建房) |
| 15 | `src/bot.cpp:967` | `Bot::afterGameStarting` | Bot worker | `Client::gameStarting` | `Waiting → Starting` |
| 16 | `src/bot.cpp:980` | `Bot::afterGameStarted` | Bot worker | `Client::gameStarted` | `Starting → Started` |
| 17 | `src/bot.cpp:1077` | `Bot::afterSocketError` | Bot worker | `socketError` 且 `state ∉ {Disconnected,Finishing,Connecting,Starting,Loading,Started}` | `{Unregistered,Connected,Authenticated,Idle,Creating,Reserved,Waiting} → Disconnected` |
| 18 | `src/bot.cpp:1126` | `Bot::afterHostJoinedGame` | Bot worker | `Client::hostJoinedGame` | `Reserved → Waiting` |
| 19 | `src/bot.cpp:1457` | `Bot::onBotConnectToHost` | Bot worker | `BotManager::connectToHost` | `any → Unregistered`（**BUG**：应为 `Connecting`） |
| 20 | `src/bot.cpp:1588` | `Bot::onBotLogin` | Bot worker | `War3Bot::login` | `any(!isOccupied \|\| Disconnected) → Connecting` |
| 21 | `src/bot.cpp:1665` | `Bot::onBotSetIdle` | Bot worker | `BotManager::setIdle` | `{Authenticated, Finishing} → Idle` |
| 22 | `src/bot.cpp:1704` | `Bot::onBotCreateGame` | Bot worker | `createGame` 且 `isConnected` | `{Authenticated, Idle} → Creating` |
| 23 | `src/bot.cpp:1719` | `Bot::onBotCreateGame` | Bot worker | `createGame` 且 `isConnected` 但非 `Authenticated/Idle` | `any → Creating`（强覆写非法状态） |
| 24 | `src/bot.cpp:1740` | `Bot::setState` | 调用线程 | 内部统一写点 | `old → new`（`!client` 时直接 return） |
| 25 | `src/main.cpp:1184` | 控制台 `start <Bot>` | **Main（跨线程）** | 控制台强启 | `any(除 Idle) → Starting`（绕过 `setState`、无信号） |

#### 实际 `BotState` 状态图（含非法可达迁移）

```mermaid
stateDiagram-v2
    [*] --> Disconnected : Bot构造(bot.cpp:21)
    Disconnected --> Unregistered : onBotConnectToHost(bot.cpp:1457) [BUG:应为Connecting]
    Disconnected --> Connecting : onBotLogin(:1588) / reconnectToHost(:674)
    Unregistered --> Connected : afterConnected(:785)
    Connecting --> Connected : afterConnected(:785)
    Connected --> Authenticated : afterAuthenticated(:815)
    Connected --> Unregistered : authFailed账号不存在(:825)
    Connected --> Disconnected : authFailed其他(:827)
    Authenticated --> Idle : onBotSetIdle(:1665)
    Authenticated --> Creating : afterEnteredChat(:876) / onBotCreateGame(:1704)
    Idle --> Creating : onBotCreateGame(:1704)
    Creating --> Reserved : gameCreateSuccess首次(:929)
    Creating --> Waiting : gameCreateSuccess热刷新(:929)
    Reserved --> Waiting : afterHostJoinedGame(:1126)
    Waiting --> Starting : afterGameStarting(:967)
    Starting --> Started : afterGameStarted(:980)
    Creating --> Finishing : resetGame(connected,:155)
    Reserved --> Finishing : resetGame(connected,:155)
    Waiting --> Finishing : resetGame(connected,:155)
    Starting --> Finishing : resetGame(connected,:155)
    Started --> Finishing : resetGame(connected,:155)
    Finishing --> Idle : onBotSetIdle(:1665)
    Creating --> Disconnected : afterSocketError(:1077) [BUG:跳过resetGame漏清映射]
    Reserved --> Disconnected : afterSocketError(:1077) [BUG:跳过resetGame漏清映射]
    Waiting --> Disconnected : afterSocketError(:1077) [BUG:跳过resetGame漏清映射]
    Started --> Creating : onBotCreateGame(:1719) [BUG:任意已连状态强转Creating]
    Finishing --> Creating : onBotCreateGame(:1719) [BUG:强转Creating永不收enteredChat]
```

**代码可达但语义非法的迁移清单**：
1. `Disconnected → Unregistered`（`src/bot.cpp:1457`）：正常连接误标未注册，导致 `afterSocketError:1053` 跳过自动重连。
2. `Connecting` 遇错永久卡死（`src/bot.cpp:1053-1060` + `:793` + `:671`）：`afterSocketError` 不切 `Disconnected`，`afterDisconnected` 因 `!isUnderway()` 拒绝切 `Disconnected`，`reconnectToHost` 检查 `state == Disconnected` 恒假。
3. `{Creating, Reserved, Waiting} → Disconnected` 绕过 `resetGame`（`src/bot.cpp:1074-1079`）：`needRemove=false` 导致 `BotManager` 映射表与 `gameCreateInfo` 泄漏。
4. `{Reserved, Waiting, Starting, Started, Finishing} → Creating`（`src/bot.cpp:1719`）：`onBotCreateGame` 强行覆写状态并挂 `pendingTask`，已进聊天室不会再触发 `afterEnteredChat`，必超时。
5. `any(!Idle) → Starting`（`src/main.cpp:1184`）：主线程无锁裸写 `bot->state`，绕过 `setState` 与池维护。
6. `BotState::Loading`（`include/protocol.h:175`）：全仓库无任何写点，为死状态且 `botStateToString`（`src/bot.cpp:1759`）缺失该分支。

---

### A2. 谓词核对表（`isUnderway()`、`isOccupied()` 及手写组合）

- `Bot::isOccupied()`（`src/bot.cpp:220-239`）：`pendingTask.hasTask || state ∈ {Creating, Reserved, Waiting, Starting, Loading, Started, Finishing}`。
- `Bot::isUnderway()`（`src/bot.cpp:241-249`）：`state ∈ {Creating, Reserved, Waiting, Starting, Loading, Started}`。

| # | `文件:行号` | 函数 | 实际表达式 | 调用点真实语义 | 是否相符 |
|---|---|---|---|---|---|
| 1 | `src/botmanager.cpp:2499` | `onBotCooldownCheckCompleted` (`/roomset`) | `bot->isUnderway() \|\| Starting \|\| Started \|\| Loading` | 房间已开局，拒绝改设置 | ❌ **严重不符**：`isUnderway()` 含 `Waiting`/`Reserved`，导致 `/roomset` **100% 失败** |
| 2 | `src/botmanager.cpp:2286` | `onBotCooldownCheckCompleted` (`/leave`) | `!bot->isUnderway() \|\| Waiting \|\| Reserved` | 游戏未开局，房主退房应解散 | ❌ **不符**：`isUnderway()` 含 `Creating`，建房中 `/leave` 误入「已开局」分支 |
| 3 | `src/bot.cpp:793` | `Bot::afterDisconnected` | `if (!isUnderway()) return;` | 忽略过期的旧断线信号 | ❌ **严重不符**：吞掉 `Connecting`/`Connected`/`Authenticated`/`Idle`/`Finishing` 的真实断线 |
| 4 | `src/bot.cpp:1053` | `Bot::afterSocketError` | `if (state == Connecting)` | 连接阶段自动重连 | ❌ **不符**：`onBotConnectToHost:1457` 写的是 `Unregistered`，且未置 `Disconnected` 致 `:671` 放弃重连 |
| 5 | `src/bot.cpp:1074` | `Bot::afterSocketError` | `state != Starting && != Loading && != Started` | 非对局断线按大厅断线处理 | ❌ **不符**：将 `Creating`/`Reserved`/`Waiting` 归为大厅，跳过 `resetGame` 漏清映射 |
| 6 | `src/botmanager.cpp:1720,1759,1793,1823,1848,1874` | 6 个 `findBotBy*` (`onlyOccupied=true`) | `bot->isOccupied()` | 只找活跃占用中的房间 Bot | ⚠️ **偏差**：`isOccupied()` 含 `Finishing`，会将清理冷却中的 Bot 当作占用返回 |
| 7 | `src/botmanager.cpp:1482` | `isGhostRoom` | `!bot->isUnderway()` | Bot 已不在房间生命周期 | ✅ 相符 |
| 8 | `src/botmanager.cpp:1631-1634` | `cleanupUserGhostSession` | `Started \|\| Starting \|\| Waiting \|\| Reserved` | 玩家在合法活跃房间内，不清理 | ⚠️ 漏 `Creating` |
| 9 | `src/botmanager.cpp:1973-1976` | `handleHostCommand` | `Waiting \|\| Reserved \|\| Starting \|\| Started` | 已有活跃房间需核查槽位 | ⚠️ 漏 `Creating` |
| 10 | `src/botmanager.cpp:2357` | `onBotCooldownCheckCompleted` (`/unhost`) | `Started \|\| Starting \|\| Loading` | 游戏已开局禁止 `/unhost` | ✅ 相符（`Loading` 为死状态） |
| 11 | `src/botmanager.cpp:2760-2765` | `onBotStateChanged` | `Creating \|\| Reserved \|\| Waiting \|\| Starting \|\| Started \|\| Finishing` | 归入 `m_busyBots` | ⚠️ 漏 `Loading` |
| 12 | `src/botmanager.cpp:3183,3201,3210,3219` | `onBotSocketError` | 分别处理 `Creating\|Reserved`、`Waiting`、`Starting\|Loading` | 按阶段通知受影响玩家 | ⚠️ 缺 `Started` 分支（漏解锁 `PlayerState`） |
| 13 | `src/botmanager.cpp:3872` | `onBotCommandReceived` | `cmd=="/unhost" && (Creating \|\| Reserved)` | 建房早期直接取消 | ❌ **安全缺陷**：缺 `isOwner` 校验 |
| 14 | `src/botmanager.cpp:4286` | `onBotClientExpired` | `bot->state != BotState::Started` | 非对局中玩家过期注销映射 | ⚠️ `Starting` 阶段会误清映射；且未检查是否房主、未 `resetGame` |
| 15 | `src/main.cpp:1176` | 控制台 `start` | `if (bot->state == Idle)` | 仅允许对有房间的 Bot 强启 | ❌ **不符**：放行 `Connecting`/`Authenticated`/`Finishing`/`Started` |
| 16 | `src/war3bot.cpp:902` | `War3Bot::connectBot` | `isOccupied() && state != Disconnected` | 阻止忙碌 Bot 手动登录 | ⚠️ 漏拦截 `Connecting`/`Connected`/`Authenticated`/`Idle` |
| 17 | `src/war3bot.cpp:957-987, 1342-1378` | `updateData` / `getGameList` | 将 `Finishing` 计入 `gaming` / `isHosting` | 统计面板与房间列表展示 | ⚠️ 清理中的 Bot 仍显示为「进行中(LIVE)」 |

*(其余 `bot.cpp:82,105,988,1043,1114,1144,1663,1700` 与 `botmanager.cpp:1433-1464,1487,1511,1535,1688,2380,2680-2699,2793,3261,3854,3994,4031-4100` 均基本与意图相符。)*

---

### A3. 映射表清单（`BotManager` 8 张表 + `Client` 7 张副本）

- **`BotManager` 声明**：`m_roomNameToBot`（`include/botmanager.h:254`）；`m_botMapLock` 组（`:260-264`：`m_ownerClientIdToBot`、`m_ownerHostNameToBot`、`m_memberClientIdToBot`、`m_memberUserNameToBot`）；`m_ownerClientMapLock` 组（`:266-269`：`m_ownerClientIdToClient`、`m_ownerHostNameToClient`、`m_ownerRoomNameToClient`）。

| 映射表 | `文件:行号` | 函数 | 操作 | 持锁情况 | remove 前是否校验值指向本 bot |
|---|---|---|---|---|---|
| 全部 5 张 `*ToBot` | `src/botmanager.cpp:528-546` | `cleanup` | `clear()` | `m_botMapLock` (W) | N/A |
| 全部 3 张 `*ToClient` | `src/botmanager.cpp:568-570` | `cleanup` | `clear()` | `m_ownerClientMapLock` (W) | N/A |
| 5 张 `*ToBot` | `src/botmanager.cpp:1024,1025,1039,1040,1053` | `registerHostBotMapping(bot)` | `insert` | `m_botMapLock` (W) | N/A（静默覆盖旧值） |
| 5 张 `*ToBot` | `src/botmanager.cpp:1093,1104,1114,1122,1132` | `unregisterHostBotMapping(bot)` | `erase` | `m_botMapLock` (W) | ✅ **YES**（`it.value() == bot`） |
| 3 张 `*ToClient` | `src/botmanager.cpp:1159,1164,1169` | `unregisterHostBotMapping(bot)` | `erase` | `m_ownerClientMapLock` (W) | ✅ **YES**（`it.value() == bot->client`） |
| 5 张 `*ToBot` | `src/botmanager.cpp:1201,1208,1223,1230,1245` | `unregisterHostBotMapping(cid,host,room)` | `remove` | `m_botMapLock` (W) | ❌ **NO（盲删）** |
| 3 张 `*ToClient` | `src/botmanager.cpp:1288,1296,1304` | `registerHostClientMapping` | `insert` | `m_ownerClientMapLock` (W) | N/A（静默覆盖） |
| 3 张 `*ToClient` | `src/botmanager.cpp:1319,1327,1335` | `unregisterHostClientMapping` | `remove` | `m_ownerClientMapLock` (W) | ❌ **NO（盲删）** |
| `m_roomNameToBot` | `src/botmanager.cpp:1412` | `isRoomExist` | `remove` | ❌ **无锁** | ❌ **NO（盲删）** |
| `m_roomNameToBot` | `src/botmanager.cpp:1596` | `cleanupGhostRooms` | `erase(it)` | ❌ **无锁** | ✅ 迭代器删，但 `:1601` 在循环内调 `unregisterHostBotMapping(bot)` 导致迭代器失效风险 |
| `m_roomNameToBot` | `src/botmanager.cpp:2529,2532` | `/roomset` | `remove` / `insert` | `m_botMapLock` (W) | ❌ **NO（盲删旧房名）** |
| `m_ownerRoomNameToClient` | `src/botmanager.cpp:2539,2542` | `/roomset` | `remove` / `insert` | `m_ownerClientMapLock` (W) | ❌ **NO（盲删旧房名）** |
| `m_roomNameToBot` | `src/botmanager.cpp:2660,2670` | `onBotGameListResponse` | `remove` | `m_botMapLock` (W) | ✅ **YES**（`:2659, 2669` 校验值） |
| `m_memberClientIdToBot` / `UserNameToBot` | `src/botmanager.cpp:3322,3326` | `onBotPlayerJoined` | `insert` | `m_botMapLock` (W) | N/A（静默覆盖） |
| `m_memberClientIdToBot` / `UserNameToBot` | `src/botmanager.cpp:3371,3376` | `onBotPlayerLeft` | `remove` | `m_botMapLock` (W) | ❌ **NO（盲删）** |

- **无锁读点**：`m_roomNameToBot` 在 `isRoomExist`（`:1400,1404`）、`cleanupGhostRooms`（`:1583`）、`onBotPeriodicCheck`（`:3961,4127,4168,4172,4203,4208`）均**无锁读取**。
- **`Client` 侧副本（`include/client.h:1072-1080`）**：
  - 4 张 `*ToBot` 副本经 `Qt::QueuedConnection` 信号（`src/client.cpp:182-185`）在 `src/client.cpp:9294,9310,9326,9342`（持 `Client::m_botMapLock`）整表覆写；3 张 `*ToClient` 副本**0 处写入**。
  - **关键发现**：`Client` 侧全部 7 张映射副本**从未被任何游戏/网络业务逻辑读取**，唯一读点是 `Client::estimateMemoryUsage()`（`src/client.cpp:8111-8129`）！每次 `BotManager` 增删映射都在广播整张 `QHash` 给所有 `Client` 做无用拷贝。

---

### A4. `PlayerState`（`NetManager`）全量写点与不一致场景

- **枚举定义**：`include/protocol.h:193-203`（`Offline=0, Lobby=1, CreatingRoom=2, InRoom=3, Starting=4, Started=5, Loading=6, Loaded=7, InGame=8`）。
- **核心写函数**：`setPlayerState`（`src/netmanager.cpp:3611-3652`）、`lockPlayerCreating`（`:3654-3710`）、`unlockPlayerCreating`（`:3712-3744`，**无条件覆写 `info.state = nextState`，不检查原状态是否为 `CreatingRoom`**）。

| `文件:行号` | 所在函数 | 写操作 | `from → to` | 触发事件 |
|---|---|---|---|---|
| `src/netmanager.cpp:1279,1285` | `handleRegister` | `insert` | `any/none → Lobby` | `C_S_REGISTER`（含同 `clientId` 重注册） |
| `src/netmanager.cpp:1385,3839,3967,4037` | `handleUnregister` / `cleanupResources` / `removeClientInternal` / `kickUserIfOnline` | `remove` / `clear` | `any → Offline` | 注销 / 关服 / 60s 心跳超时 / 封禁踢出 |
| `src/netmanager.cpp:1885` | `handleUpdateProgressResponse` | `setPlayerState` | `!=Loading → Loading` | `C_S_UPDATEPROGRESS` (`stateCode==500`) |
| `src/botmanager.cpp:1545,1607` | `cleanupGhostBots` / `cleanupGhostRooms` | `unlockPlayerCreating` | `any → Lobby` | 幽灵 Bot/房间定时清理 |
| `src/botmanager.cpp:2082,2103,2112` | `proceedWithHostCreation` | `unlock` / `lock` / `abort unlock` | `!=Lobby→Lobby→CreatingRoom(→Lobby)` | `/host` 自愈、加锁与失败回滚 |
| `src/botmanager.cpp:2296,2389,2416` | `onBotCooldownCheckCompleted` | `unlockPlayerCreating` | `any → Lobby` | 房主未开局 `/leave`、`/unhost` |
| `src/botmanager.cpp:2973` | `onBotGameCreateSuccess` | `setPlayerState` | `CreatingRoom → InRoom` | 首次建房成功 |
| `src/botmanager.cpp:3087,3109,3122,3134` | `onBotDisconnected` / `GameCancelled` / `GameStarting` / `GameStarted` | `unlock` / `setPlayerState` | `any→Lobby` / `InRoom→Starting→Started` | Bot 断线、取消、开局 |
| `src/botmanager.cpp:3206,3215,3226` | `onBotSocketError` | `unlockPlayerCreating` | `any → Lobby` | `Creating/Reserved/Waiting/Starting/Loading` 报错（**缺 `Started`**） |
| `src/botmanager.cpp:3340,3396,3401` | `onBotPlayerJoined` / `onBotPlayerLeft` | `setPlayerState` / `unlock` | `any→InRoom` / `any→Lobby` | W3GS 进房 / 离房 |
| `src/botmanager.cpp:3462` | `onBotGameCreateFail` | `unlockPlayerCreating` | `CreatingRoom → Lobby` | 建房失败 |
| `src/botmanager.cpp:3570,3655` | `onBotGameStateChanged` / `onBotGameLoadedSelf` | `setPlayerState` | `→InRoom/Starting/Loading/InGame/Lobby/Loaded` | 游戏状态同步 / 加载完成 |
| `src/botmanager.cpp:3816` | `onBotCommandReceived` | `unlockPlayerCreating` | `any → Lobby` | **收到任意 `/unhost` 立即执行（校验前！）** |
| `src/botmanager.cpp:4088,4110` | `onBotPeriodicCheck` | `unlockPlayerCreating` | `CreatingRoom/InRoom → Lobby` | 12s 建房超时 / 10s 房主进房超时 |
| `src/matchmanager.cpp:787,809,877` | `MatchManager` | `setPlayerState` / `unlock` | `Lobby→CreatingRoom→Lobby` | 匹配建房 / 失败 / 重排 |

**与 `BotManager` 映射表不一致的 7 类实锤场景**：
1. **局内或非房主发 `/unhost`**（`botmanager.cpp:3816`）：校验失败被拒，但 `PlayerState` 已被改为 `Lobby`，而 `m_owner*`/`m_member*` 仍在房内。
2. **同 `clientId` 重发 `C_S_REGISTER`**（`netmanager.cpp:1279,1285`）：强制覆写为 `Lobby`，与活跃 `m_memberClientIdToBot` 脱节。
3. **`Bot::gameCancelled` 传空串**（`bot.cpp:431-432` → `botmanager.cpp:3105-3111`）：`PlayerState` 全员变 `Lobby`，但 `unregisterHostBotMapping("","","")` 为空操作，全部 `BotManager` 映射残留。
4. **`onBotSocketError` 处于 `Started`**（`botmanager.cpp:3201-3249`）：`:3247` 清掉全部 `BotManager` 映射，但缺少 `Started` 分支，玩家 `PlayerState` 永久卡在 `InGame`。
5. **`onBotClientExpired` 成员超时**（`botmanager.cpp:4278-4291`）：成员 60s 心跳超时变 `Offline`，若房间未开局，`:4288` 竟拿 `bot->gameCreateInfo` **清空房主的全部映射**；若已开局（`Started`），则 `PlayerState=Offline` 而映射不删。
6. **旧房迟到 `onBotPlayerLeft`**（`botmanager.cpp:3371,3376,3396`）：盲删新房成员映射并把新房 `PlayerState` 打回 `Lobby`。
7. **`onBotVisualHostLeft` 无继承人**（`botmanager.cpp:3165`）：清 `BotManager` 映射但不重置 `PlayerState`。

---

### A5. 竞态时序分析（4 个场景）

#### (a) 房主在局中 `killgame` 或 `/leave`，20 秒内重新 `/host` 同名房间 `"R1"`
1. **T+0ms**：`Bot-1(Started)`，`m_roomNameToBot["r1"]=Bot-1`，`m_owner/member*[cidH]=Bot-1`，`PlayerState[cidH]=InGame`。`/leave` 因 `botmanager.cpp:2286` 走 `disconnectPlayer`；`killgame` 触发 W3GS 断开 → `Client::handlePlayerLeave`（`client.cpp:2695`）。
2. **T+5ms**：`client.cpp:2724` 发 `playerLeft(cidH, userH)`；若房主是最后一人，`client.cpp:2849` 调 `cancelGame` → `emit gameCancelled`（`client.cpp:4357`）。
3. **T+10ms**：`onBotPlayerLeft`（`botmanager.cpp:3371,3376,3396`）删 `m_member*`，置 `PlayerState[cidH]=Lobby`；**`m_owner*`、`m_roomNameToBot`、`m_owner*ToClient` 仍指向 `Bot-1`**。
4. **T+12ms–15ms**：`Bot::afterGameCancelled`（`bot.cpp:431,957,132`）先清空 `gameCreateInfo`、置 `Bot-1->state=Finishing`，再 `emit gameCancelled("","","")`（`:432`）→ `onBotGameCancelled`（`botmanager.cpp:3105`）空操作！全部房主/房名映射依然残留。
5. **T+2s–19s 房主重发 `/host <mode> R1`**：
   - **分支 1（房主是最后一人，仅剩自己）**：`isRoomExist("R1")`（`:1400-1416`）无锁判定 `Bot-1` 为幽灵房并清理，选 `Bot-2` 建 `"R1"`；但如果此时 `Bot-1` 任一迟到事件触发**盲删重载** `unregisterHostBotMapping(cidH, userH, "R1")`，会**直接抹掉 `Bot-2` 刚注册的新映射**！
   - **分支 2（局内还有其他真人，`humanCount > 0`）**：`Bot-1` 保持 `Started` 且 `client.cpp:2762` 因 `m_gameStarted` 跳过清空 `m_gameCreateInfo`。重发 `/host R1` 时 `onBotPlayerInRoomCheckCompleted`（`:2250`）传空房名 `unregisterHostBotMapping(cidH, userH, "")` 漏清 `m_roomNameToBot["r1"]` → `isRoomExist("R1")` 见 `Bot-1` 仍在 `Started` 且 `gameCreateInfo` 非空 → 返回 `ERR_GAME_NAME_EXISTS`（`:2146`）拒绝建房！

#### (b) 房主 `/roomset` 改名（`"OldRoom"` → `"NewRoom"`），同时成员 `PreJoin` `"OldRoom"`
1. **T+0ms（主线程）**：`botmanager.cpp:2521-2544` 立即改 `bot->gameCreateInfo.roomName="NewRoom"`，盲删 `m_roomNameToBot["oldroom"]` / `m_ownerRoomNameToClient["oldroom"]` 并插入 `"newroom"`，再排队发 `updateRoomSettings`（`:2553`）给 `Bot-1->client` worker 线程。
2. **T+2ms（主线程，worker 尚未执行 `updateRoomSettings`）**：成员发 `C_S_PREJOINROOM("OldRoom", hostName)` → `netmanager.cpp:1725` 调 `getClientByRoomOrHost`（`botmanager.cpp:1350-1358`）：按 `"oldroom"` 查不到，回退按 `hostName` 仍找到 `Bot-1->client`（若 `hostName` 为空则直接报 `ERR_GAME_NOT_FOUND`）；`:1739` **无锁跨线程**读 `targetClient->getRoomPassword()`，读到**旧密码**放行（即使房主刚改了新密码）！
3. **T+5ms（worker 线程）**：`Client::updateRoomSettings`（`client.cpp:4168-4187`）写 `m_gameConfig` 并发 `SID_STARTADVEX3("NewRoom")`；若 bnetd 拒改名，`BotManager` 映射**无回滚**；且 `SCPreJoinRoomPacket` 不含新房名，成员 War3 仍去 bnetd 搜 `"OldRoom"` 失败，留下孤儿 `m_preJoinData`。

#### (c) 同一账号 `userA` 两个客户端（`cid1`、`cid2`）
1. **T+0ms**：`cid1` 已在 `Bot-1`（`InRoom`）。`cid2` 以同 `userA` 发 `C_S_REGISTER` → `netmanager.cpp:1147` 不含 `cid2` 跳过冲突检查；`:1202` HWID 检查只拒 `peer.userName != userName`，**同账号双端直接放行**！`:1286` `m_userNameToClientId["usera"] = cid2` **静默覆盖 `cid1`**，且不断开 `sock1`。
2. **T+10ms**：`m_playerInfos[cid1]=InRoom` 与 `m_playerInfos[cid2]=Lobby` 并存。`cid2` 建房 `Bot-2` 会覆盖 `m_ownerHostNameToBot["usera"]` 与 `m_memberUserNameToBot["usera"]`；`cid1` 注销或超时（`netmanager.cpp:1387,3968`）盲删 `m_userNameToClientId["usera"]` 抹掉 `cid2`；`cid1` 离房（`botmanager.cpp:3376,3401`）盲删 `m_memberUserNameToBot["usera"]` 甚至把 `cid2` 的 `PlayerState` 置回 `Lobby`。

#### (d) 房主 TCP（`:6116`）断开，没有发 `/leave`
1. **T+0ms**：`NetManager::onTcpDisconnected`（`netmanager.cpp:2826-2841`）仅删 `m_tcpClients[cidH]` 与匹配票据，**保留 `m_registerInfos`、`m_playerInfos(InRoom)`，不通知 `BotManager`**。若 `Bot-1` 在 `Reserved`，10s 后由 `onBotPeriodicCheck:4100` 清理；若在 `Waiting`，则挂起 60–80s。
2. **T+60s–80s**：`cleanupExpiredClients`（`netmanager.cpp:3889,3913,3967`）删 `m_playerInfos[cidH]`（变 `Offline`）并发 `clientExpired(cidH)` → `BotManager::onBotClientExpired`（`botmanager.cpp:4278-4291`）。
3. **孤儿状态**：若 `Bot-1->state != Started`，`:4288` 盲删 `(cidH, userH, "R1")` 映射，但**从未调用 `emit unhost` 或 `emit resetGame`**！`Bot-1` 仍在 `m_busyBots` 维持 `Waiting` 并在 bnetd 广播 `"R1"`，其他成员 `m_member*ToBot` 未清，`isRoomExist("R1")` 变 `false`（允许他人撞名建房），且 `cleanupGhostRooms` 因 `m_roomNameToBot` 已被删而永远看不到 `Bot-1`。

---

### A6. `onBotCommandReceived` 指令路由核对表

`BotManager::onBotCommandReceived`（`src/botmanager.cpp:3789-3921`）当前统一查找优先级：**P1 `roomName`（`:3828`）→ P2 `MemberClientId`（`:3837`）→ P3 `MemberUserName`（`:3845`）→ P4 `m_busyBots`（`:3852`）**。

| 指令 | 处理位置 | 当前查找方式 | Handler 内有无 `isOwner` 校验 | 应该按什么查 | 现有问题 |
|---|---|---|---|---|---|
| `/host` | `botmanager.cpp:3809` → `:1949` | 全局拦截，选空闲 Bot | N/A | **空闲 Bot**（先按 Member/Owner 防重） | 正常 |
| `/unhost` | `botmanager.cpp:3814, 3872, 2333` | P1 房名 → P2/P3 成员 → P4 busy | `:3872` **无**；`:2335,2345` 有 | **房主（Owner）** | `:3816` 校验前清 `PlayerState`；`:3872` 无 `isOwner` 可借房名跨房强解 |
| `/roomset` | `botmanager.cpp:2485-2573` | P1 房名 → P2/P3 成员 | 有（`:2426`） | **房主（Owner）** | `:2499` `isUnderway()` 致 100% 失败；P1 房名优先在改名竞态下错路由 |
| `/start`、`/rkick`、`/rban`、`/open`、`/close`、`/hold`、`/comp` | `botmanager.cpp:2434-2458` | P1 房名 → P2/P3 成员 | 有（`:2426`） | **房主（Owner）** | P1 房名优先导致客户端带旧房名时命不中自己房间 |
| `/latency`、`/lat`、`/l` | `botmanager.cpp:2459-2484` | P1 房名 → P2/P3 成员 | 有（`:2426` + `:2460` 重复） | **房主（Owner）** | 重复校验 + P1 房名优先 |
| `/swap` | `botmanager.cpp:2318-2332` | P1 房名 → P2/P3 成员 | `BotManager` 内**无**（位于 `:2426` 门禁前） | **房主（Owner）**（视业务规则） | P1 房名可跨房投递到他人 Bot |
| `/leave` | `botmanager.cpp:2274-2313` | P1 房名 → P2/P3 成员 | 按 `isOwner` 分支（`:2276`） | **成员（Member）** | `:2286` 漏 `Creating`；P1 房名优先 |
| `/ready`、`/unready`、`/swapself` | `botmanager.cpp:2267-2273, 2314` | P1 房名 → P2/P3 成员 | 无（成员指令） | **成员（Member）** | P1 房名优先 |
| `/join`、`/kick`、`/ban`、`/ping` | 未在 `onBotCommandReceived` 处理 | 落入 `:2574` 忽略 | N/A | N/A | Bot 侧只认 `/rkick`、`/rban` |

---

## B. War3Launcher 全量清点（`D:\Qt\workspace\War3Launcher`）

### B1. `RoomManager` 布尔状态与 `RoomLaunchState` 写点汇总

> 线程守卫现状：`beginWar3Exit`、`endWar3Exit`、`cleanup`、`setIsEditingSettings`、`setIsLaunchFailed`、`setIsLaunching`、`confirmGameConnection`、`expireLaunchProtection`、`setIsInRoom`、`setIsInGame`、`setIsOnHost` 已切至 MainThread；**`setIsCreateProcessing`（`:2266`）、`setIsGameRunning`（`:2349`）、`beginReplaceSlot`（`:2419`，死代码 0 调用）、`setIsCreating`（`:2473`）、`setIsJoining`（`:2488`）无线程守卫**。

#### 1. `RoomManager.cpp` 内部直接写点与 `RoomLaunchState`（4 字段）

| 字段 | 直接写点 (`managers/RoomManager.cpp`) | 写入值与触发 |
|---|---|---|
| `m_launchState` (`m_launching`, `m_gameConnection`, `m_pendingDisconnect`, `m_replacingSlot`) | `:401` (`cleanup` `reset`)、`:1586` (`onDisconnected` `virtualDisconnected`)、`:1609` (`onError` `virtualDisconnected`)、`:1668` (`onNetworkDisconnected` `reset`)、`:2392` (`setIsLaunching(true)` `begin`)、`:2395` (`setIsLaunching(false)` `fail(keepReplaceProtection)`)、`:2423` (`beginReplaceSlot` 死代码)、`:2454` (`confirmGameConnection` `confirmHandover`)、`:2541` (`setIsInRoom(false)` `reset`) | 全部 MainThread；**注意**：`m_replacingSlot` 永远为 `false`；`setIsLaunching(false)` 除 `setFrom` 含 `"Revert To InRoom"` 外均调 `reset()` 抹掉 `m_gameConnection` |
| `m_isInRoom` | `:440` (`cleanup=false`)、`:656` (`requestPreJoin=false`)、`:2446` (`confirmGameConnection=true`)、`:2530` (`setIsInRoom`) | MainThread |
| `m_isInGame` | `:441` (`cleanup=false`)、`:2573` (`setIsInGame`，`true` 时顺带 `:2575 setIsEditingSettings(false)`) | MainThread |
| `m_isOnHost` | `:442` (`cleanup=false`)、`:657` (`requestPreJoin=false`)、`:2174` (`updateOnHostStatus`)、`:2602` (`setIsOnHost`) | MainThread |
| `m_isCreating` / `m_isJoining` | `:438-439` (`cleanup`)、`:2476` (`setIsCreating`)、`:2491` (`setIsJoining`) | MainThread（`cleanup` 在 `isWar3Exiting && isCreating` 时保留 `m_isCreating=true`） |
| `m_isCreateProcessing` / `m_isEditingSettings` / `m_isLaunchFailed` / `m_isGameRunning` | `:432,434,435,436` (`cleanup=false`)、`:2269`、`:2320`、`:2342`、`:2352` | MainThread |
| `m_isWar3Exiting` | `:330` (`beginWar3Exit=true`)、`:364` (`endWar3Exit=false`) | MainThread |

#### 2. 跨模块 C++ 调用点

| `文件:行号` | 函数 | 调用线程 | 触发事件 | 写入 |
|---|---|---|---|---|
| `managers/RoomManager.cpp:117-118,140,148,171` | 构造槽连接 | Main | `launchProgress<0` / `gameLaunched` / `gameStateChanged` / `bnetConnected` | `isLaunching=false`, `isGameRunning`, `endWar3Exit` |
| `managers/RoomManager.cpp:262,281-283,299` | `handleWar3ProcessExited` | Main | War3 退出（启动期留房 vs 退房） | `isGameRunning=false`, `isLaunching=false`, `isInGame=false`, `isLaunchFailed=true`, `beginWar3Exit` |
| `managers/RoomManager.cpp:658,933-934,964,1055-1057,1333-1334,1628,1871,2983,3120,3125` | W3GS / 建房 / 启动 | Main | `PreJoin` / `REJECTJOIN` / `SLOTINFOJOIN` / `INCOMING_ACTION` / `onError` / `/host` / `startWar3` | `isJoining`, `isInRoom`, `isCreating=false`, `confirmGameConnection`, `isInGame=true`, `isOnHost=true`, `isCreateProcessing=true`, `isLaunching`（`:1614` 为不可达死代码） |
| `managers/NetworkManager.cpp:2636,5541,5675,5781-5828,5874` | `sendLaunchProgress` / `handleCustomMessageResponse` | NetworkThread（排队到 Main） | 进度报错、`HOST_CHANGE`、`REPLACE_OK`、`GAME_STATE_CHANGE`、`STOP_PROTECTION` | `isLaunchFailed=true`, `isOnHost`, `confirmGameConnection`, `isInRoom`, `isInGame`, `isLaunching`, `isEditingSettings=false`, `expireLaunchProtection` |
| `functions/MainUIFunction.cpp:135,226-227,420,441-442` | `launchGame` / `reportLaunchError` / `continueLaunchGame1` | Main | 启动、报错、复用运行中 war3 | `isLaunchFailed`, `isLaunching`, `isGameRunning` |
| `managers/AiControlManager.cpp:2674,3719` | `executeCurrentStep` / `sendChatCommandFallback` | Main | `holdInRoomOnce` 清理 / 回退 `/host` | `isInRoom=false`, `isCreating=true` |
| `managers/ClientManager.cpp:595` | `onDisconnected` | Main | 建房中断网 | `beginWar3Exit` |
| `monitors/GameMonitor.cpp:268` | `maintainHeartbeat` | MonitorThread（排队到 Main） | 自动重登 | `beginWar3Exit` |

#### 3. QML 直接写点（`components/RoomComponent.qml`，共 46 处，MainThread）
- **驱动业务核心态（最危险）**：`L2210` (`onIsHeroPickingChanged`)、`L2251` (`onIsHeroWaitingChanged`)、`L2262` (`onHeroWaitTimerStart`) → **`RoomManager.setIsInGame(true)`**；`L1135, 1232, 1303, 2495, 2599` → `isInGame=false`；`L1383` → `isInRoom=false`。
- **驱动启动/运行态**：`L1322-1323` (`handleReadyAction` 重试设 `isLaunchFailed=false, isLaunching=true`)、`L1283, 2121, 2128-2129, 2135-2136, 2144, 2554-2555, 2638-2639, 2649-2650, 5137, 5144` → 写 `isLaunching` / `isGameRunning`；`L763, 1143, 1233, 2596-2603` → 写 `isGameRunning`。
- **驱动弹窗/过渡态**：`L214, 1712, 4681, 8386` → `isEditingSettings`；`L1380, 2049, 4438, 7618` → `isCreating`；`L1356-1357, 1385, 1390, 1510, 1967, 1973, 2000, 2006, 2040, 2162, 2193, 2357, 2531, 8333` → `isCreateProcessing` / `isJoining`。

---

### B2. `NetworkManager` 按房名 `GameState` 表（`m_roomGameStates`）

- **声明**：`managers/NetworkManager.h:452`（`QHash<QString, GameState>`，锁 `m_stateMutex`）；`getGameStates`（`:10894`）0 调用，`gameStateChanged`（`:5747`）0 监听。
- **全部写点**：`resetConnectionState`（`:1415` `clear`）、`MSG_HOST_CREATED_GAME`（`:5365` 置 `INROOM`，**未 `.trimmed()`**）、`MSG_HOST_UNHOST_GAME`（`:5483` `clearGameState`）、`MSG_HOST_LEAVE_GAME`（`:5501` `clearGameState` — **即使本地玩家仍留在房内继承房主也清掉了！**）、`MSG_PLAYER_LEAVE_GAME`（`:5537`）、`MSG_ROOM_SETTINGS_CHANGED`（`:5615,5617`）、`MSG_GAME_STATE_CHANGE`（`:5706` 写新态未 `.trimmed()`，`:5844` `FINISHED/IDLE` 清理）、`handleChatCommand` 自愈（`:7432,7439`）、`RoomManager::cleanup`（`RoomManager.cpp:511` 信号转发）、`createGameRoom`（`RoomManager.cpp:2996-3001`）、`updateGameRoomSettings`（`RoomManager.cpp:3068-3070`）。
- **读点与缺陷**：
  - `NetworkManager.cpp:6705`：当 `roomName` 为空时，`gameState("")`（`:10886-10887`）返回**任意第一个条目 `constBegin().value()`**！
  - `NetworkManager.cpp:7384`：无锁读 `m_roomGameStates.size()`。
  - `NetworkManager.cpp:7499`：`/host` 查重传的是**不带 `[MODE]` 前缀的短房名**，而表键带 `[MODE]` 前缀，查重恒失效！
  - `clearGameState("")`（`:10910`）：传入空串会**清空整张表**。

---

### B3. 重复状态清单

| 概念 | 存储副本 | 关键分歧点 |
|---|---|---|
| **启动保护 & 锁名单** | (1) `NetworkManager::m_isLaunchProtecting`（`NetworkManager.h:511`，**`RoomManager.cpp:260` 无锁跨线程读**）+ 死副本 `m_lockedPlayerList`（`:512`，只写不读）<br>(2) `IpcManager::m_isLaunchProtecting` + `m_lockedPlayerList`（`IpcManager.h:63-64`）<br>(3) `SharedData::isProtecting` + `player_list`（`SharedMemory.h:876,902`） | `NetworkManager.cpp:4475` 排队 `RoomManager::startWar3` 并在 `:4485-4489` 置三份为 `true`；若 `MSG_STOP_PROTECTION`（`:5871`）在主线程跑 `startWar3` 前置三份为 `false`，`RoomManager.cpp:3127` 又把副本 2/3 改回 `true`，副本 1 仍为 `false` |
| **`isLaunching`** | (1) `RoomManager::m_launchState.m_launching`<br>(2) `SharedData::isLaunching`（`SharedMemory.h:875`） | `MainUIFunction.cpp:942` 启动成功即置副本 2=`false` 而副本 1=`true`；`reportLaunchError:226` 与复用路径 `:418/:442` 清副本 1 但**从不清副本 2**；`GAME_STATE_LOADING`（`:5807`）置副本 1=`true` 而进度回调（`:4563`）置副本 2=`false` |
| **`isHeroPickCompleted`** | (1) `GameManager::m_isHeroPickCompleted`（`GameManager.h:215`）<br>(2) `SharedData::isHeroPickCompleted`（`SharedMemory.h:879`） | `GameManager.cpp:526` 只写副本 1=`true`；DLL 重置副本 2=`false` 时，`:889` 用 `\|\|` 合并导致旧副本 1 掩盖新值 |
| **本地 PID** | (1) `RoomManager::m_myPid`（`cleanup:446` 清 0）<br>(2) `SharedData::my_pid`（`SharedMemory.h:857`，`cleanup` **不清 0**） | 退房后 `RoomManager.cpp:1804, 2054` 回退读到上一局残留的 `SharedData::my_pid` |
| **房间/游戏阶段** | `RoomManager` 12+ 布尔量 vs `NetworkManager::m_roomGameStates` vs `SharedData::sceneState` | `GAME_STATE_FINISHED` 清 `m_roomGameStates`（`:5844`）而 `RoomManager::cleanup(false)` 被 `m_isInGame` 拦截（`:385`） |
| **War3 进程存活** | `RoomManager::m_isGameRunning` vs `GameMonitor::m_lastGameRunning` | QML 强杀清 `isInGame` 未清 `isGameRunning`（`RoomComponent.qml:1135,1303,2495`） |

---

### B4. 已证实可到达的非法状态组合（10 种）

| # | 非法组合 | 可达事件序列（带 `文件:行号`） |
|---|---|---|
| 1 | **`isInGame && !isInRoom`** | (A) `cleanup(true)`（`RoomManager.cpp:440-441`）清零后，迟到 IPC 选人信号触发 `RoomComponent.qml:2210/2251/2262` → `setIsInGame(true)`（不校验 `isInRoom`）；(B) `AiControlManager.cpp:2674` 调 `setIsInRoom(false)` 未清 `m_isInGame`；(C) `requestPreJoin:656` 置 `m_isInRoom=false` 未清 `m_isInGame` |
| 2 | **`isLaunching && isEditingSettings`** | (A) 启动失败（`isLaunchFailed=true`）→ 房主点开设置弹窗（`RoomComponent.qml:4681`）→ 点「重新启动」`handleReadyAction`（`:1323`）置 `isLaunching=true` 未关设置弹窗；(B) 打开设置弹窗期间收到 `SCStartWar3Response` → `RoomManager.cpp:3125` 置 `isLaunching=true` |
| 3 | **`isOnHost && !isInRoom`** | (A) `/host` 乐观置 `isOnHost=true`（`RoomManager.cpp:1871`）而 `isInRoom=false`；(B) `setIsInRoom(false)`（`:2512`）不清 `m_isOnHost`；(C) `MSG_ROOM_HOST_CHANGE` 排队的 `setIsOnHost(true)`（`NetworkManager.cpp:5541`）晚于 `cleanup(true)` 执行 |
| 4 | **`isCreating && isInRoom`** | 建房弹窗打开（`RoomComponent.qml:4438`）或 `AiControlManager.cpp:3719` → 通过 `GAME_STATE_INROOM`（`NetworkManager.cpp:5781`）或转发 `SLOTINFOJOIN`（`RoomManager.cpp:964`）进房，两处均不清 `m_isCreating` |
| 5 | **`isJoining && isInRoom`** | `requestPreJoin:658` 置 `isJoining=true` → `GAME_STATE_INROOM`（`NetworkManager.cpp:5781`）置 `isInRoom=true` 未清 `isJoining` |
| 6 | **`isInGame && isLaunching`** | 启动中收到首个 `W3GS_INCOMING_ACTION`（`RoomManager.cpp:1333-1334`）或选人信号（`RoomComponent.qml:2210/2251/2262`）置 `isInGame=true`，未清 `m_launchState.m_launching` |
| 7 | **`isInGame && !hasGameConnection`** | `GAME_STATE_STARTED`（`NetworkManager.cpp:5823-5825`）先 `confirmGameConnection()` 置 `m_gameConnection=true`，紧接着 `setIsLaunching(false, "...Launch Finished")` 走 `fail(false) → reset()`（`RoomManager.h:138`）**立刻清掉 `m_gameConnection`**，导致后续 `m_vSocket` 断开误判掉线 |
| 8 | **`isInGame && isInRoom` 卡死而 `m_roomGameStates` 已清** | `GAME_STATE_FINISHED`/`IDLE`（`NetworkManager.cpp:5843-5844`）调 `RoomManager::cleanup()`（默认 `force=false`）被 `RoomManager.cpp:385` 拦截，随后 `clearGameState` 清空了 `NetworkManager` |
| 9 | **`isLaunching && !isInRoom`** | `MainUIFunction::continueLaunchGame1`（`MainUIFunction.cpp:420`）无条件 `setIsLaunching(true)`，即便从登录/录像页启动 |
| 10 | **`isLaunchFailed && isLaunching`** | `NetworkManager::sendLaunchProgress`（`NetworkManager.cpp:2636`）收到错误置 `isLaunchFailed=true` 而 `isLaunching` 仍为 `true` |

---

### B5. 乐观更新与回滚缺失清单

| 指令 | 乐观修改位置与字段 | 服务端拒绝时是否回滚 | 未回滚后果 |
|---|---|---|---|
| **`/roomset`** | `RoomManager.cpp:3058-3071`（`m_sendName`, `m_sendPassword`, `m_selectedMode`, `m_roomName`, `m_lastRoomName`, `m_roomGameStates`, `m_expectedHostRoomName`）；`NetworkManager.cpp:7544-7546` | ❌ **完全无回滚**（`ERR_GAME_STARTED`, `ERR_GAME_NAME_EXISTS`, `ERR_PARAM_ERROR`, `ERR_NOT_ROOM_HOST` 均不恢复） | 本地房名与服务端永久分裂；后续 `C_S_START_WAR3` 报 `ERR_NOT_IN_ROOM`、`MSG_GAME_STATE_CHANGE` 被 `isTargetingMyRoom` 丢弃 |
| **`/host`** | `RoomManager.cpp:2983, 2992-3034` + `:1833-1871`（`m_isOnHost=true`, `m_isCreateProcessing=true`, `m_roomName`, `m_hostName`, `m_lastRoomName`） | ⚠️ **部分缺失**：`ERR_COOLDOWN`（`:6081`）用 `tag=="host"` 不匹配 `cmd=/host`；`ERR_ALREADY_IN_ROOM`/`ERR_PARAM_ERROR`/断网早退均不回滚 | 残留僵尸 `isOnHost=true`、`isCreateProcessing=true` 和旧房名 |
| **`/join`** (`PreJoin`) | `RoomManager.cpp:631-678`（清槽位、改 `m_roomName/m_hostName`、`isJoining=true`、**立即发 `MSG_TYPE_CMD_ENTER_ROOM` 给 DLL**）；`NetworkManager.cpp:2386, 8381` | ⚠️ `status!=1` 调 `cleanup()`，但**无法撤回已发给 DLL 的进房 IPC**、未清 1s 去重锁 `m_lastPreJoinTime`；未注册/去重早退时 `isJoining=true` 永久卡死 | 密码错后 1s 内无法重试；War3 仍尝试进房 |
| **`/leave`** | `RoomManager.cpp:748-764`（立即 `cleanup()` 断开 `m_vSocket`） | ❌ 若服务端回 `ERR_GAME_STARTED`（`:6216`）无法恢复 | 客户端已回大厅，服务端仍在对局中 |
| **`/unhost`**（校验回滚） | `NetworkManager.cpp:5124-5142`（发 `/unhost` 立即 `cleanup()`） | ❌ `/unhost` 失败无恢复 | 服务端留下孤儿房间 |
| **`/lock`** | `NetworkManager.cpp:7191-7197`（立即改 `SettingsManager::lockHeroCamera`） | ❌ IPC 失败/War3 未运行不回滚 | 设置状态与游戏内不一致 |
| `/swap`, `/ready`, `/start`, `/comp` 等 | 无 C++ 乐观状态写入 | N/A | 正常 |

---

### B6. 按房名匹配点清单（Launcher 10 处 + Bot 3 处）

| 侧 | `文件:行号` | 函数 / 变量 | 改名（`/roomset`）或同名重建后果 |
|---|---|---|---|
| Launcher | `NetworkManager.cpp:5079-5085, 5227, 5276` | `compareCreatedRoomInfo` / `m_expectedHostRoomName` | 同名重建时旧 `MSG_HOST_CREATED_GAME` / `ENTER_ROOM` 误匹配新局；`/roomset` 污染 `m_expectedHostRoomName` |
| Launcher | `NetworkManager.cpp:5750-5770` | `isTargetingMyRoom` (`MSG_GAME_STATE_CHANGE`) | `/roomset` 改名竞态丢弃状态推送；同名重建时旧房迟到 `FINISHED`/`IDLE` 触发 `cleanup()` 把玩家踢出新房 |
| Launcher | `NetworkManager.cpp:5365, 5706, 6699, 7499, 10859-10921` | `m_roomGameStates` / `m_roomHostMap` | 同名重建键冲突；`L7499` 用无前缀短名查询带前缀键恒错 |
| Launcher | `RoomManager.cpp:403, 2997, 3064`; `NetworkManager.cpp:5357, 5698, 5752` | `m_lastRoomName` 回退 | 离房后 `m_lastRoomName` 仍残留，他人建同名房时 `isTargetingMyRoom` 误命中 |
| Launcher | `RoomManager.cpp:757, 848-854` | `isRoomInCooldown` (`m_lastLeftRoomName`) | 大小写敏感可绕过；同名新房误触发冷却 |
| Launcher | `ClientManager.cpp:676-679, 1260-1276` | `onBotInfosUpdated` / `handleGameList` 匹配 Bot | `/roomset` 后 3s 内 bnetd 列表未刷新导致 `bot.roomName != room.name`，丢失节点标签与 LAN IP 重定向 |
| Launcher | `ClientManager.cpp:757-768` | `onRoomPongReceived` | 改名后在途 UDP ping 回包匹配失败被丢弃 |
| Launcher | `ClientManager.cpp:412, 989, 1218` | `m_roomPasswords`、`room.id = qHash(roomName)`、`removeRoomFromList` | 改名导致 QML `room.id` 跳变、旧密码键残留 |
| Bot | `botmanager.cpp:3828-3833` | `onBotCommandReceived` P1 `findBotByRoomName` | 改名瞬间旧房名错路由或误命中复用旧名的新房 |
| Bot | `netmanager.cpp:1725, 1872` | `getClientByRoomOrHost` | 改名瞬间旧房名查不到，依赖 `hostName` 兜底 |
| Bot | `client.cpp:8439-8444` | `handleStartWar3` 房名比对 | 乐观 `/roomset` 失败或改名竞态导致合法开局被拒 `ERR_NOT_IN_ROOM` |

---

## C. 协议清点与 `roomId` 迁移方案

### C1. 两端头文件漂移 & 携带 `roomName` 的包/消息清单

- **头文件漂移（`War3Launcher/Protocol.h` vs `War3Bot/include/protocol.h`）**：
  1. `War3Launcher/Protocol.h:15` 有非 Qt `using qint16 = int16_t;`，`War3Bot/include/protocol.h:11-15` 缺失（尽管 `:507` 用了 `qint16`）。
  2. `War3Launcher/Protocol.h:228, 238` 新增了 `LSC_CHECK_DISK_SPACE = 14` 与 `LSC_ERR_DISK_SPACE_LOW = 108`，`War3Bot/include/protocol.h` 缺失。
- **`PacketHeader`（36 字节，无 `flags` 字段，`Protocol.h:256-265`）与 `version` 校验不对称**：
  - **UDP**：两端均**严格拒绝** `header->version != PROTOCOL_VERSION (0x01)`（`NetworkManager.cpp:3910`、`netmanager.cpp:994`）。
  - **TCP**：两端均**不校验 `header.version`**（仅校验 `magic == 0xF801`，`NetworkManager.cpp:3388`、`netmanager.cpp:2468`），且各包分发均使用 `payloadLen >= sizeof(Struct)`。

| 类型 / 结构体 | 方向 | `Protocol.h` 行号 | 携带 `roomName` 的字段 / 编码 |
|---|---|---|---|
| `C_S_COMMAND` (`CSCommandPacket`) | C→S | `:294-301` | `char roomName[32]` |
| `S_C_COMMAND` (`SCCommandPacket`) | S→C | `:303-308` | `ENTER_ROOM` 时 `char text[200]` 存房名 |
| `C_S_PREJOINROOM` (`CSPreJoinRoomPacket`) | C→S | `:326-333` | `char roomName[32]`（已有 `kCSPreJoinRoomPacketBaseSize` 尾部扩展先例） |
| `C_S_START_WAR3` (`CSStartWar3Packet`) | C→S | `:370-374` | `char roomName[32]` |
| `C_S_UPDATE_PROGRESS` / `S_C_UPDATE_PROGRESS` | 双向 | `:397-409` | `char roomName[32]` |
| `S_C_REPORT_BOT_INFO` (`SCReportBotInfoPacket`) | S→C | `:437-446` | `char roomName[32]`（已有尾部扩展 `serverName[64]` 先例） |
| `S_C_MATCH_ASSIGN` (`SCMatchAssignPacket`) | S→C | `:489-498` | `char roomName[32]` |
| `S_C_MESSAGE` (`MSG_HOST_CREATED_GAME=1`, `MSG_ROOM_SETTINGS_CHANGED=13`) | S→C | `:267-272` | `tag[64]` 存 `ROOM:<base64url(roomName)>` |
| `S_C_MESSAGE` (`MSG_GAME_STATE_CHANGE=8`) | S→C | `:267-272` | `tag[64]` 存 `<roomName>` 或 `<roomName>\|<hostName>` |
| `S_C_MESSAGE` (`MSG_HOST_UNHOST_GAME=5`, `MSG_HOST_LEAVE_GAME=3`, `MSG_PLAYER_LEAVE_GAME=4`) | S→C | `:267-272` | 接收端误把 `tag` 当房名，但发送端发空串或 `"leave"`/`"unhost"`（`client.cpp:8726`） |

*(注：`MSG_HOST_JOINED_GAME`, `MSG_CHECK_MAP_CRC`, `MSG_ROOM_HOST_CHANGE`, `MSG_REJECT_REJOIN`, `MSG_STOP_PROTECTION`, `MSG_PLAYER_REPLACE_OK`, `MSG_SYNC_PROTECTION_TIME` 目前完全不带任何房间标识。)*

### C2. 引入 `uint32_t roomId = (botId << 16) | (++generation & 0xFFFF)`（跳过 0）迁移与兼容方案

- **需扩展的包（统一在结构体末尾追加 `quint32 roomId;` 并定义 `k*BaseSize`）**：
  1. `SCMessagePacket`（74→78B，一次覆盖全部 `S_C_MESSAGE` 与 `S_C_ERROR`）：Bot 写点 `netmanager.cpp:3308`；Launcher 读点 `NetworkManager.cpp:3558,3581,5175,5923`。
  2. `CSCommandPacket`（321→325B）：Launcher 写 `NetworkManager.cpp:2126`；Bot 读 `netmanager.cpp:2657,2028`、`botmanager.cpp:3824`。
  3. `SCCommandPacket`（288→292B）：Bot 写 `netmanager.cpp:2925,3005,3042,3240`；Launcher 读 `NetworkManager.cpp:3591,6292`。
  4. `CSPreJoinRoomPacket`（177→181B）& `SCPreJoinRoomPacket`（70→74B）：Launcher `NetworkManager.cpp:2392,3484,4345`；Bot `netmanager.cpp:2597,1655`、`client.cpp:3387,9366`。
  5. `CSStartWar3Packet`（128→132B）：Launcher `NetworkManager.cpp:3136`；Bot `netmanager.cpp:2607,1768`、`client.cpp:8439`。
     - ⚠️ **严禁给 `SCStartWar3Packet` 尾部直接追加 `roomId`**：其后紧跟变长 JSON `playerList`（`netmanager.cpp:3267`、`NetworkManager.cpp:4426`），直接追加会破坏旧 Launcher 的 JSON 解析！
  6. `CSUpdateProgressPacket` / `SCUpdateProgressPacket`（165→169B）：Launcher `NetworkManager.cpp:2670,2763,3505,4515`；Bot `netmanager.cpp:2617,1819,2957`、`client.cpp:9407`。
  7. `CSReplaceSlotPacket`（96→100B）：Launcher `NetworkManager.cpp:2529`；Bot `netmanager.cpp:2627,1896`。
  8. `SCReportBotInfoPacket`（228→232B）：Bot `netmanager.cpp:3161,3224`；Launcher `NetworkManager.cpp:3541,4741`（供 `ClientManager` 匹配房间）。
  9. `SCMatchAssignPacket`（905→909B，同步改 `static_assert` `Protocol.h:539`）：Bot `matchmanager.cpp:194`；Launcher `NetworkManager.cpp:3642`。
- **零停机兼容策略（不直接升 `PROTOCOL_VERSION`）**：
  - 因 UDP 两端硬校验 `version == 0x01`，直接升版本号会立刻打断未升级客户端的 UDP 注册与测速；
  - 而 TCP 两端**全部采用 `payloadLen >= sizeof(OldStruct)`**（且已有 `kCSPreJoinRoomPacketBaseSize`、`SCReportBotInfoPacket::serverName` 两个尾部扩展成功先例）：
    - **旧 Launcher → 新 Bot**：`payloadLen == BaseSize` → Bot 读出 `roomId = 0`，回退按 `roomName`/`clientId` 路由；
    - **新 Bot → 旧 Launcher**：`payloadLen == BaseSize + 4 >= sizeof(OldStruct)` → 旧 Launcher 照常解析前段并安全忽略末尾 4 字节（过渡期保持继续填充 `roomName` 与 `ROOM:` tag）；
    - **灰度顺序**：先同步 `Protocol.h` 漂移 → 部署新版 `War3Bot`（发 `roomId` + 兼容 `roomId==0`）→ 灰度发布新版 `War3Launcher`（存储并优先匹配 `roomId`）→ 全部旧版退役后再收紧校验或升 `PROTOCOL_VERSION = 0x02`。

---

## D. 对重构草案（初稿第 4 节阶段 0–3）的评审意见

### 阶段 0｜热修
- **初稿遗漏（强烈建议纳入阶段 0）**：
  1. `War3Bot/src/bot.cpp:431-432`：`afterGameCancelled()` 先缓存 `(cid, host, room)` 再调 `resetGame()`，修复 `onBotGameCancelled` 清理空操作。
  2. `War3Bot/src/botmanager.cpp:3816, 3872`：删掉入口无条件 `unlockPlayerCreating`；给 `Creating`/`Reserved` 早退 `/unhost` 补 `bot->isOwner(clientId, userName)` 校验。
  3. `War3Bot/src/botmanager.cpp:4278-4291`：`onBotClientExpired` 必须先确认 `bot->isOwner(clientId, "")` 才清房主映射，且必须 `emit resetGame(bot)` 防止孤儿 Bot。
  4. `War3Launcher/managers/NetworkManager.cpp:5824`：`GAME_STATE_STARTED` 不应通过 `setIsLaunching(false)` 触发 `m_launchState.fail(false) → reset()` 抹掉刚确认的 `m_gameConnection`；且 `:5843` `FINISHED`/`IDLE` 应按需用 `cleanup(true)` 或先切状态再清理。
  5. `War3Bot/src/botmanager.cpp:2286`：`/leave` 判断未开局改为 `state != Starting && != Loading && != Started`（补上 `Creating`）。
- **影响估算**：约 **5–6 个文件、12–15 个函数**。
- **最高风险点**：Launcher `/roomset` 取消乐观更新后，需确保 UI 弹窗等待 `roomSettingsUpdated` 信号才关闭或提示失败，避免点保存后弹窗无反馈。

### 阶段 1｜Bot 玩家会话表 + 拆 `BotState`
- **补充与修正建议**：
  1. **直接删除 `Client` 侧 7 张死副本映射表**（`include/client.h:1072-1080` 及 4 个 `*MapChanged` 信号），零业务影响却能彻底消灭整表跨线程拷贝与旧副本问题。
  2. **同步修复 `Bot` 底层连接状态机缺陷**：`onBotConnectToHost`（`bot.cpp:1457`）改设 `Connecting`；`afterDisconnected`（`bot.cpp:793`）去掉错误的 `if (!isUnderway()) return;`；`afterSocketError`（`bot.cpp:1053,1074`）在 `Connecting` 失败时切 `Disconnected` 再重连，并对 `Creating/Reserved/Waiting` 走 `resetGame()`。
  3. 拆开 `BotConnState { Disconnected, Connecting, Connected, Authenticated, Unregistered }` 与 `RoomPhase { Idle, Creating, Reserved, Waiting, Starting, Started, Finishing }`，删除死状态 `Loading` 与歧义函数 `isUnderway()`。
  4. 消除 `main.cpp:1080, 1184` 主线程直写 `Bot` 成员。
- **影响估算**：约 **8–10 个文件、45–60 个函数**（主要集中在 `bot.h/.cpp`、`botmanager.h/.cpp`、`netmanager.h/.cpp`、`client.h/.cpp`、`war3bot.cpp`、`main.cpp`）。
- **最高风险点**：`BotManager`（主线程）与 `Bot`/`Client`（worker 线程）之间异步事件交错（如 `resetGame` 后旧队列里的 `playerJoined`/`gameCancelled` 到达）；必须为每个房间引入递增的 `roomGeneration`（正好衔接阶段 2 的 `roomId`），所有 worker 回传信号带 `generation`，过期事件直接丢弃！

### 阶段 2｜协议加 `roomId`
- **顺序与兼容方案修正**：
  - **纠正初稿假设**：不需要升 `PROTOCOL_VERSION` 强制双端同步发布！采用 C2 的「TCP 固定结构体尾部追加 `quint32 roomId` + `k*BaseSize`」即可实现 **Bot 先上线、Launcher 灰度升级的零停机平滑迁移**（切记不动 `SCStartWar3Packet` 尾部的变长 JSON）。
  - **顺序建议**：**将阶段 2 紧接阶段 1（甚至在阶段 1 内部就先把 `Bot::roomGeneration` 和 `roomId` 建好），务必放在阶段 3（Launcher 状态机）之前**，这样阶段 3 的 `RoomManager` 状态机可以直接用 `roomId` 过滤所有迟到/跨局消息，不再依赖脆弱的 `isTargetingMyRoom` 房名比对。
- **影响估算**：约 **7–9 个文件、30–40 个函数**（`Protocol.h`、`protocol.h`、`NetworkManager.cpp`、`RoomManager.cpp`、`ClientManager.cpp`、`netmanager.cpp`、`botmanager.cpp`、`client.cpp`、`matchmanager.cpp`）。
- **最高风险点**：`SCStartWar3Packet` 变长 JSON 偏移错位、`SCMatchAssignPacket` `static_assert`、以及旧版 `War3Bot` 与新版 `War3Launcher` 混跑时 `roomId == 0` 回退路径漏测。

### 阶段 3｜Launcher 状态机
- **设计修正建议**：
  1. **分离正交维度，勿把 UI 弹窗和进程存活塞进单一 `RoomPhase`**：
     - 核心 `RoomPhase` 建议收敛为 `enum class RoomPhase { Lobby, Creating, Joining, InRoom, Launching, InGame }`；
     - 以下 4 个维度是**正交**的，必须保持独立字段而非 `RoomPhase` 枚举值：
       - `isHost`（房主身份，仅在 `InRoom/Launching/InGame` 有效，离房自动清 `false`）；
       - `isCreateDialogOpen` / `isSettingsDialogOpen`（UI 模态框状态；例如退局重登时 `preserveCreateDialog` 合法保留建房弹窗）；
       - `isWar3Running`（外部进程存活事实，只由 `GameMonitor`/`MainUIFunction` 驱动，不受 `cleanup()` 伪造清零）；
       - `isWar3Exiting`（bnet 重登过渡期）。
  2. **合并重复真相**：删除 `NetworkManager::m_isLaunchProtecting` 与死字段 `m_lockedPlayerList`，统一收口到单一来源（如 `IpcManager` 的原子/加锁状态）；`RoomManager::cleanup()` 顺带清零 `SharedData::my_pid` 与 `SharedData::isLaunching`。
  3. **消除 QML 写业务态**：`RoomComponent.qml:2210, 2251, 2262` 不再由 QML 监听 `GameManager` 反向调用 `RoomManager.setIsInGame(true)`，改由 C++ `GameManager` 信号在 `RoomManager` 内部经 `transition()` 统一裁决（带 `phase == Launching || phase == InRoom` 前置条件）。
- **影响估算**：约 **6–8 个文件、55–75 个函数/QML 处理器**（`RoomManager.h/.cpp`、`NetworkManager.cpp`、`MainUIFunction.cpp`、`AiControlManager.cpp`、`GameManager.cpp`、`IpcManager.cpp`、`RoomComponent.qml`）。
- **最高风险点**：`RoomComponent.qml`（12,500+ 行）中有 **46 处**直接读写 `RoomManager` 布尔属性，若只改 C++ 迁移校验而不清理 QML 的直接赋值与依赖时序，容易触发弹窗卡死或按钮置灰（例如 `handleReadyAction` 重试、`exitRoomAction` 强退、`onRoomCreatedFailed` 保持建房弹窗）。

---

## E. 问题清单（按严重度排序）

### 🔴 会导致功能失效
1. `/roomset` 误用包含 `Waiting`/`Reserved` 的 `Bot::isUnderway()`，导致所有房间改设置必报 `ERR_GAME_STARTED`（`War3Bot/src/botmanager.cpp:2499`）。
2. `Bot::onBotConnectToHost` 误将状态设为 `Unregistered` 而非 `Connecting`，破坏连接期重连与错误分类（`War3Bot/src/bot.cpp:1457`）。
3. `Bot::afterDisconnected` 对所有 `!isUnderway()` 状态直接 `return`，吞掉 `Idle`/`Authenticated`/`Connecting` 等状态的真实断线（`War3Bot/src/bot.cpp:793`）。
4. `Bot::afterSocketError` 在 `Connecting` 失败时不切 `Disconnected`，导致 `reconnectToHost` 检查 `state == Disconnected` 恒假而永久卡死（`War3Bot/src/bot.cpp:1053-1060, 671`）。
5. `BotManager::onBotCommandReceived` 早退 `/unhost` 分支无 `isOwner` 校验，任意玩家传他人房名即可解散建房中房间（`War3Bot/src/botmanager.cpp:3872`）。
6. `BotManager::onBotClientExpired` 不调 `resetGame`/`unhost` 制造孤儿 Bot，且非房主成员超时会误删房主映射（`War3Bot/src/botmanager.cpp:4278-4291`）。
7. `GAME_STATE_STARTED` 先 `confirmGameConnection()` 再 `setIsLaunching(false)` 触发 `m_launchState.fail(false)→reset()`，立刻抹掉 `m_gameConnection` 致局中误判掉线（`War3Launcher/managers/NetworkManager.cpp:5823-5825`、`RoomManager.h:129-139`）。
8. `GAME_STATE_FINISHED`/`IDLE` 调 `RoomManager::cleanup(false)` 被 `m_isInGame` 拦截，导致 Launcher 永久卡在局内态（`War3Launcher/managers/NetworkManager.cpp:5843`、`RoomManager.cpp:385`）。
9. Launcher `/roomset` 乐观修改本地房名/模式/密码且拒绝时完全不回滚，导致后续 `C_S_START_WAR3` 报 `ERR_NOT_IN_ROOM`（`War3Launcher/managers/RoomManager.cpp:3058-3071`、`War3Bot/src/client.cpp:8439`）。
10. `/host` 查重在 `NetworkManager.cpp:7499` 用无 `[MODE]` 前缀的短房名去查带前缀的 `m_roomGameStates`，查重失效（`War3Launcher/managers/NetworkManager.cpp:7499`）。

### 🟠 会导致状态不一致
11. `Bot::afterGameCancelled` 先清空 `gameCreateInfo` 再 `emit gameCancelled("","","")`，导致 `onBotGameCancelled` 清理映射为空操作（`War3Bot/src/bot.cpp:431-432, 132`、`botmanager.cpp:3105`）。
12. `onBotCommandReceived` 收到任意 `/unhost` 即无条件 `unlockPlayerCreating(Lobby)`，校验失败后 `PlayerState` 与房间映射分裂（`War3Bot/src/botmanager.cpp:3816`）。
13. 4 处映射删除不校验值指向本 Bot（盲删），迟到事件会误删新房映射（`War3Bot/src/botmanager.cpp:1201-1245, 1319-1335, 2529-2539, 3371-3376`）。
14. `m_roomNameToBot` 在 `isRoomExist`/`cleanupGhostRooms`/`onBotPeriodicCheck` 中无锁读写，且 `cleanupGhostRooms` 在迭代中回调修改同一容器（`War3Bot/src/botmanager.cpp:1400-1412, 1583-1601, 3961-4208`）。
15. `/leave` 判未开局 `!isUnderway() || Waiting || Reserved` 漏掉 `Creating`，建房中房主 `/leave` 误入局内分支（`War3Bot/src/botmanager.cpp:2286`）。
16. `Bot::afterSocketError` 对 `Creating`/`Reserved`/`Waiting` 直接切 `Disconnected` 跳过 `resetGame`，泄漏房间映射（`War3Bot/src/bot.cpp:1074-1079`）。
17. `onBotSocketError` 缺失 `Started` 分支，Bot 局内掉线后玩家 `PlayerState` 永久卡在 `InGame`（`War3Bot/src/botmanager.cpp:3201-3249`）。
18. 同账号多端登录（不同 `clientId`）未被 `handleRegister` 拦截，静默覆盖 `m_userNameToClientId` 导致双端身份串扰（`War3Bot/src/netmanager.cpp:1202, 1286`）。
19. `NetManager::handlePreJoinRoom` 无锁跨线程读 `Client::getRoomPassword()`，与 `/roomset` 改密并发竞争（`War3Bot/src/netmanager.cpp:1739`、`client.cpp:4169`）。
20. `src/main.cpp:1080, 1184` 在主线程无锁直调 `bot->resetGame` / 裸写 `bot->state = Starting`（`War3Bot/src/main.cpp:1080, 1184`）。
21. `QML` 选人回调直接调 `RoomManager.setIsInGame(true)` 且不校验 `isInRoom`，迟到 IPC 可制造 `isInGame && !isInRoom`（`War3Launcher/components/RoomComponent.qml:2210, 2251, 2262`）。
22. `NetworkManager::m_isLaunchProtecting`（`RoomManager.cpp:260` 无锁跨线程读）与 `IpcManager::m_isLaunchProtecting` 双份存储且存在排队竞争分歧（`War3Launcher/managers/NetworkManager.cpp:4475-4489, 5871`、`RoomManager.cpp:3127`）。
23. `SharedData::isLaunching` 与 `SharedData::my_pid` 在报错/复用/退房路径未同步清理，残留旧局状态（`War3Launcher/functions/MainUIFunction.cpp:226, 418, 442`、`RoomManager.cpp:446, 2054`）。
24. `MSG_HOST_LEAVE_GAME` 无论本地玩家是否留房均清空 `m_roomGameStates`（`War3Launcher/managers/NetworkManager.cpp:5501`）。
25. `NetworkManager::gameState("")` 返回任意首元素、`clearGameState("")` 清空整张表（`War3Launcher/managers/NetworkManager.cpp:10886, 10910`）。
26. `RoomManager::m_lastRoomName` 离房后未清，同名新房导致 `isTargetingMyRoom` 误命中（`War3Launcher/managers/NetworkManager.cpp:5752-5755`）。
27. `ClientManager` 按 `roomName` 匹配 Bot 与 UDP ping，`/roomset` 后 3s 内丢失服务器标签与 LAN 重定向（`War3Launcher/managers/ClientManager.cpp:676-679, 757-768, 1260-1276`）。

### 🟡 代码坏味道
28. `Client` 侧 7 张映射副本表（`m_owner*`/`m_member*`）无任何业务读取，仅做无谓的跨线程整表复制（`War3Bot/include/client.h:1072-1080`、`src/client.cpp:8111-8129, 9294-9342`）。
29. `BotState::Loading` 全仓库无写点且 `botStateToString` 漏该分支（`War3Bot/include/protocol.h:175`、`src/bot.cpp:1759`）。
30. `RoomManager::beginReplaceSlot`（`RoomManager.cpp:2419`）与 `RoomManager.cpp:1614`、`NetworkManager::m_lockedPlayerList`（`NetworkManager.h:512`）、`getGameStates`（`NetworkManager.cpp:10894`）、`gameStateChanged`（`NetworkManager.cpp:5747`）均为死代码/只写不读。
31. `War3Launcher/Protocol.h` 与 `War3Bot/include/protocol.h` 存在 2 处枚举/typedef 漂移（`Protocol.h:15, 228, 238`），且 TCP 端未校验 `header.version`（`NetworkManager.cpp:3388`、`netmanager.cpp:2468`）。
32. `RoomManager` 仍有 4 个活跃布尔 setter（`setIsCreateProcessing`、`setIsGameRunning`、`setIsCreating`、`setIsJoining`）未加主线程守卫（`War3Launcher/managers/RoomManager.cpp:2266, 2349, 2473, 2488`）。
