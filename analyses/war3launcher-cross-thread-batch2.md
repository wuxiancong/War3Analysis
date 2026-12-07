# War3Launcher 跨线程修复第二批 — 补丁说明与顺序/死锁审查

- **分析模型**：Gemini 4 Neon (Medium)
- **分析目的**：基于 `war3launcher-cross-thread-calls.md`，为第二批跨线程问题（🔴-6、🔴-8、🔴-9、🔴-10、🔴-11、🟠-1、🟠-2、🟠-4、🟠-5）生成可按序叠加应用到当前工作区的独立补丁集，并逐条论证异步化顺序、锁死锁风险与实机验证点。
- **命名方式**：按 `war3-analysis-save.md` 规则，正文 `war3launcher-cross-thread-batch2.md`，导图 `war3launcher-cross-thread-batch2-mindmap.md`；补丁位于 `D:\Qt\workspace\War3Analysis\patches\launcher-cross-thread-batch2\`。
- **分析时间**：2026-12-07
- **红线遵守**：全程未修改 `D:\Qt\workspace\War3Launcher` 下任何文件，未触碰第一批（`11e1777`）已提交函数；所有补丁均基于当前工作区副本生成并通过 `git apply --check -p2`（单打 + 顺序叠打全部通过）。

---

## 结论置顶（补丁总表与验收状态）

| 序号 | 补丁文件 | 覆盖项 | 涉及文件 | 新增 `BlockingQueuedConnection` | `git apply --check -p2` |
|---|---|---|---|---|---|
| 1 | `patches/launcher-cross-thread-batch2/2a-roomstate.diff` | 🔴-6、🟠-1、🟠-2、🟠-4 | `managers/RoomManager.cpp`、`managers/ClientManager.cpp`、`managers/NetworkManager.cpp` | **无** | ✅ exit 0 |
| 2 | `patches/launcher-cross-thread-batch2/2b-globalconfig-lock.diff` | 🔴-8、🟠-3（GlobalConfig） | `GlobalConfig.h`、`GlobalConfig.cpp` | **无** | ✅ exit 0 |
| 3 | `patches/launcher-cross-thread-batch2/2c-exit-deadlock.diff` | 🔴-9 | `managers/NetworkManager.h`、`managers/NetworkManager.cpp` | **无（消除原有阻塞边）** | ✅ exit 0 |
| 4 | `patches/launcher-cross-thread-batch2/2d-ipc-snapshot.diff` | 🔴-10、🟠-5 | `managers/IpcManager.h`、`managers/IpcManager.cpp`、`managers/RoomManager.h`、`managers/RoomManager.cpp`、`managers/NetworkManager.cpp` | **无** | ✅ exit 0 |
| 5 | `patches/launcher-cross-thread-batch2/2e-gamepath.diff` | 🔴-11 | `monitors/GameMonitor.h`、`monitors/GameMonitor.cpp` | **无** | ✅ exit 0 |
| — | **全部 5 个顺序叠打** | `2a + 2b + 2c + 2d + 2e` | 上述 11 个文件 | **无** | ✅ **exit 0** |

---

## 2a. `2a-roomstate.diff` — RoomManager 17 个 Setter 守卫 + 发信号顺序 + 构造 `moveToThread`

### 修改的函数
- `managers/RoomManager.cpp`：
  - `RoomManager::RoomManager`（构造期 `moveToThread(mainThread)` 移到创建 `m_mapCheckTimer`、`m_swapSelfTimer`、`m_vSocket`、`m_networkMgr` 之后）
  - 17 个 setter / 状态函数入口加与 `setIsInRoom` 完全一致的 `QThread::currentThread() != this->thread()` → `Qt::QueuedConnection` 按值捕获守卫：
    `updateHostByPid`、`setIsScorePopupVisible`、`setIsChatPopupVisible`、`setIsEditingSettings`、`setIsLaunchFailed`、`setIsLaunching`、`confirmGameConnection`、`expireLaunchProtection`、`setIsOnHost`、`setSendName`、`setSendPassword`、`setRoomName`、`setUserName`、`setJoinSource`、`setGameMode`、`setSelectedMode`、`setSelectedMap`
- `managers/ClientManager.cpp`：
  - `ClientManager::ClientManager`（构造期 `moveToThread(mainThread)` 移到创建 `m_socket`、`m_gameListUpdateTimer`、`m_roomPingRefreshTimer` 之后）
- `managers/NetworkManager.cpp`：
  - `handlePreJoinRoomResponse`（`L4385`）：`emit RoomManager::instance().showMessage(...)` 改为 `QueuedConnection`
  - `handleMessageResponse` → `MSG_ROOM_HOST_CHANGE`（`L5538, 5547`）：`emit slotUpdated()` 与 `emit roomHostChanged(...)` 改为 `QueuedConnection`
  - `handleMessageResponse` → `MSG_ROOM_SETTINGS_CHANGED`（`L5627`）：`emit roomSettingsUpdated(...)` 改为 `QueuedConnection`
  - `handleErrorResponse` → `ERR_NOT_IN_ROOM`（`L6005`）：`emit showMessage(...)` 改为 `QueuedConnection`
  - `dispatchIpcBufferMessage` → `MSG_TYPE_GAME_MODE_CHANGED`（`L8402-8409`）：日志不再跨线程读刚设置的 `runtimeMode()`/`effectiveMode()`/`selectedMode()`，改为打印局部变量 `modeString` 与 `normalizedMode`

### 调用点异步化顺序论证（逐条）
1. **`handlePreJoinRoomResponse`（`L4380-4388`）**：原为 `setServerMapCrc`（Queued）→ `emit showMessage`（直发）→ `cleanup()`（Queued）。改用 `QMetaObject::invokeMethod(..., QueuedConnection)` 发 `showMessage` 后，三者均投递至主线程事件队列，严格按 FIFO 顺序执行，且无需新增 `RoomManager` 专用聚合函数。
2. **`MSG_ROOM_HOST_CHANGE`（`L5517-5547`）**：`setIsOnHost(amIHeir, ...)` 排队后，若 `emit slotUpdated()` / `emit roomHostChanged(amIHeir, newHostName)` 仍直发会抢先。选用 `QMetaObject::invokeMethod(&RoomManager::instance(), ... , Qt::QueuedConnection)`，因为仅 2 条信号且参数均为值拷贝，直接排队即严格保证在 `setIsOnHost` 之后触发，改动最小。
3. **`MSG_ROOM_SETTINGS_CHANGED`（`L5608-5628`）**：`setSelectedMode` / `setSelectedMap` / `setSendName` / `setSendPassword` / `setRoomName` 依次投递至主线程，再将 `emit roomSettingsUpdated(serverRoomName, hasPassword)` 通过 `QueuedConnection` 投递在最后。因 Qt 同一目标线程事件队列严格 FIFO，5 个 setter 必先于 `roomSettingsUpdated` 生效；选用排队 `emit` 而非新增 `applyServerRoomSettings`，避免在 `RoomManager` 重复一份解析/过滤逻辑。
4. **`ERR_NOT_IN_ROOM`（`L5996-6006`）**：`RoomManager::instance().cleanup()` 本身是 `QueuedConnection`，紧接着 `emit showMessage(errorMsg, 2)` 改为 `QueuedConnection` 后，保证提示在 `cleanup()` 之后弹出而不被清理吞掉。
5. **`MSG_TYPE_GAME_MODE_CHANGED`（`L8399-8409`）**：原代码在 `setGameMode(modeShortString)` 后立刻读 `runtimeMode()`/`effectiveMode()`/`selectedMode()` 打日志。`setGameMode` 异步后这些 getter 会读到旧值且构成跨线程读，改为直接打印局部变量 `modeString` 与 `normalizedMode`（即 `modeShortString.trimmed().toUpper()`）；其后的 `GameManager::clearNmTeamHeroPool` / `notifySdHeroPickStarted` / `notifyArHeroDisplayStarted` 本身已是 `QueuedConnection`，无顺序依赖。
6. **其余未读刚设值、无紧随信号的 setter 调用点**：
   - `sendLaunchProgress`（`L2615` `setIsLaunchFailed(true)`）：后续 `L2621` 检查 `isLaunching()`，与 `isLaunchFailed` 无依赖。
   - `MSG_HOST_LEAVE_GAME`（`L5472` `updateHostByPid`）：后续 `L5475-5477` 清 `NetworkManager` 自己的 `clearGameState(curRoom)`，不依赖 `m_hostName`。
   - `MSG_PLAYER_REPLACE_OK`（`L5638` `confirmGameConnection`）：分支末尾。
   - `MSG_GAME_STATE_CHANGE`（`L5744-5795`）：原先 `setIsInRoom`/`setIsInGame` 排队而 `confirmGameConnection`/`setIsLaunching`/`setIsEditingSettings`/`setIsChatPopupVisible`/`setIsScorePopupVisible` 同步，存在乱序；全部排队后反而严格按源码顺序在主线程生效。
   - `MSG_STOP_PROTECTION`（`L5837` `expireLaunchProtection`）：分支末尾。
   - `MSG_TYPE_PRE_JOIN_ROOM`（`L8341-8358` `setUserName`/`setRoomName`/`setJoinSource`）：后续 `sendPreJoinRoom(...)` 显式传入了局部变量 `joinUserName`/`joinRoomName`/`RoomManager::War3Client`，不依赖 setter 同步生效。
   - `MSG_TYPE_ROOM_NAME_CHANGED`（`L8378` `setRoomName`）：后续仅打印局部变量 `newName` 并 `break`。
7. **未改动的纯提示 `emit RoomManager::instance().*` 清单**（前方均无紧跟的 `RoomManager` setter）：
   - `showMessage`：`L3222`、`L3349`、`L4073`、`L5117`（位于 `cleanup()` **之前**，原意图即先弹提示再清理）、`L6017, 6028, 6045, 6105, 6114, 6122, 6141, 6186, 6208, 6216, 6224, 6235`、`L7242, 7262, 7357, 7465, 7601, 7639`、`L7840`
   - `roomCreatedSuccessfully`（`L5418`）、`rejoinRejected`（`L5829`）、`roomCreatedFailed`（`L6042, 6142, 6156`）、`roomJoinedFailed`（`L6171, 6193`）、`systemMessageReceived`（`L11569, 11579`）

- **新增 `BlockingQueuedConnection`**：无。
- **`git apply --check -p2`**：✅ `exit=0`。
- **实机测试场景**：房主改房名/密码/模式、房主退出继承新房主、DLL 校准模式（AP/SD/NM）、`ERR_NOT_IN_ROOM` 自愈提示、建房进房状态流转。

---

## 2b. `2b-globalconfig-lock.diff` — GlobalConfig 读写锁

### 修改的函数
- `GlobalConfig.h`：新增 `mutable QReadWriteLock m_configLock;`
- `GlobalConfig.cpp`：
  - 读锁（`QReadLocker`）：`clientId()`、`hardwareId()`、`userName()`、`savedPassword()`
  - 写锁（`QWriteLocker`）：`initializeclientId()`、`setUserName()`、`loadLoginConfig()`、`setSavedPassword()`、`resetClientId()`
  - `saveLoginConfig()`：第 840 行改为经 `savedPassword().isEmpty()` 读锁访问

### 死锁检查（逐函数审查持写锁期间的调用）
| 函数 | 持写锁期间做了什么 | 释放锁后才做的事 | 重入 / 死锁风险 |
|---|---|---|---|
| `initializeclientId()` | **仅** `m_clientId = loadedClientId; m_hardwareId = generatedHardwareId;` | 先在锁外完成 INI/注册表读写与 `HardwareHelper::generateHardwareID()`，锁外打日志 | **无**（零外部调用） |
| `resetClientId()` | 仅 `m_clientId.clear();` 后**立即释放** | 锁外清三端 `QSettings` → 锁外调 `initializeclientId()` → 锁外通过 `clientId()` 打日志 | **无**（避免 `resetClientId -> initializeclientId` 嵌套写锁）；且保持**完全同步**，紧随其后的 `registerToServer()`（`NetworkManager.cpp:5940`）必读到新 `clientId` |
| `setUserName()` | 仅比较并赋值 `m_userName = name` | 锁外 `emit userNameChanged()` 与 `DebugHelper::recordTreeLog` | **无**（直连槽回调 `userName()` 不会重入死锁） |
| `setSavedPassword()` | 仅比较并赋值 `m_savedPassword = pass` | 锁外 `emit savedPasswordChanged()` 与 `DebugHelper::recordTreeLog` | **无**（直连槽回调 `savedPassword()` 不会重入死锁） |
| `loadLoginConfig()` | 仅 `m_savedPassword = loadedPassword` | 锁外执行 `decryptPassword()`、`setUserName()`、`saveLoginConfig()` | **无** |

- **新增 `BlockingQueuedConnection`**：无。
- **`git apply --check -p2`**：✅ `exit=0`。
- **实机测试场景**：正常登录/记住密码/退出重登、触发 `ERR_DUPLICATE_CLIENTID` 自动重置并重新注册、跨线程高并发读 `userName`/`clientId`。

---

## 2c. `2c-exit-deadlock.diff` — 消除 `cleanupAfterGameExitOnce` AB-BA 死锁

### 修改的函数
- `managers/NetworkManager.h`：声明 `void finishGameExitCleanup(const QString &source, bool stayedForRelaunch);`
- `managers/NetworkManager.cpp`：
  - `NetworkManager::resetLaunchProtection()`：入口加 `thread() != QThread::currentThread()` → `Qt::QueuedConnection` 守卫（防止主线程 `RoomManager.cpp:316` 直接清 `NetworkManager` 容器）
  - `NetworkManager::cleanupAfterGameExitOnce()`：不再在 `networkThread` 同步调用 `RoomManager::instance().handleWar3ProcessExited(source)`，改为 `QMetaObject::invokeMethod(&RoomManager::instance(), ..., Qt::QueuedConnection)` 在主线程执行 `handleWar3ProcessExited` 并计算 `stayedForRelaunch`，再 `Qt::QueuedConnection` 投递回 `networkThread` 调用 `finishGameExitCleanup(source, stayedForRelaunch)`

### 所有调用点顺序与防重入标志分析
1. **`AiControlManager.cpp:687`（`RemoteControl killgame`，主线程）**：原本调用 `cleanupAfterGameExitOnce` 就会在 `L1447` 经 `QueuedConnection` 切到 `networkThread`，调用方已按异步语义使用（紧接着仅停自动化并返回 `"OK killgame"`），**不依赖**同步完成。
2. **`NetworkManager.cpp:9594`（`dispatchIpcBufferMessage` → `MSG_TYPE_GAME_CLOSED` / `MSG_TYPE_MAIN_SOCKET_CLOSED`，`networkThread`）**：调用后直接 `break;`，**无任何后续代码依赖**。
3. **`m_gameExitCleanupDone` 防重入正确性**：
   - `m_gameExitCleanupDone.testAndSetOrdered(0, 1)` 仍在 `networkThread` 入口同步抢占（投递主线程之前）；
   - 在主线程 `handleWar3ProcessExited` 尚未返回期间，若同时到达另一路退局事件（如 `CloseSocket` + `GameClosed` + `killgame`），`testAndSetOrdered(0, 1)` 会返回 `false` 立即跳过，去重语义与同步版完全一致；
   - 若主线程判定为启动阶段留房重开（`stayedForRelaunch == true`），回投 `finishGameExitCleanup` 后执行 `m_gameExitCleanupDone.storeRelease(0)` 放行下一轮重开退出；否则在 `networkThread` 上执行 `resetLaunchingState()`。
   - **死锁消除**：`networkThread → MainThread` 的 `BlockingQueuedConnection` 边已彻底移除，即使主线程同时处于 `aboutToQuit -> gracefulExit` 或 `pingServerByTcp/Udp`、`handleCustomServer`、`createTurnAllocation` 等待 `networkThread`，也不会再发生 AB-BA 互锁。

- **新增 `BlockingQueuedConnection`**：无（消除了原有阻塞调用）。
- **`git apply --check -p2`**：✅ `exit=0`。
- **实机测试场景**：(1) 启动阶段杀 `war3.exe` 确认留房可点「重新启动」；(2) 进局后正常/强杀退出确认退房清理；(3) 测速或关闭 Launcher 同时触发退局确认无死锁卡死。

---

## 2d. `2d-ipc-snapshot.diff` — IpcManager 快照化 + `playerNames()` 按值返回 + 面板标题加锁

### 修改的函数
- `managers/IpcManager.h` / `managers/IpcManager.cpp`：
  - 新增 `m_roomSnapshotMutex` + 缓存字段 `m_cachedSelectedMode`/`m_cachedRoomName`/`m_cachedRuntimeMode`/`m_cachedEffectiveMode`
  - `updateGlobalConfigToSharedMemory()`：主线程调用时读取 `RoomManager` 并更新缓存快照；非主线程（`IpcBackendThread`）调用时直接读缓存快照，彻底不再跨线程调 `RoomManager`
  - 新增 `m_panelTitleMutex` 保护 `syncLoadingPanelTitle()` 与 `syncLaunchingPanelTitle()`（先查知 `updateGlobalConfigToSharedMemory` 此前仅用 `m_playerListWriteMutex` 保护白名单段 `L265-280`，并未锁 `L282-283` 面板标题；使用独立 `m_panelTitleMutex` 避免与 `m_playerListWriteMutex` 嵌套）
- `managers/RoomManager.h` / `managers/RoomManager.cpp`：
  - 新增 `mutable QMutex m_playerNamesMutex;`
  - `playerNames()` 改为按值返回 `QMap<quint8, QString>` 并持 `m_playerNamesMutex` 拷贝；`getPlayerName()` 及 `m_playerNames` 全部 5 处写点（`L479, 641, 1056, 1146-1147, 1170`）加 `m_playerNamesMutex`
- `managers/NetworkManager.cpp`：
  - `buildBotStatusContextLines()`（`L11367`）：`const auto &names` 改为 `const QMap<quint8, QString> names`

### `updateGlobalConfigToSharedMemory` 全部调用方及其线程
| 调用方 | 所在线程 | 改后行为 |
|---|---|---|
| `MainUIFunction.cpp:485` | MainThread | 读 `RoomManager` 并刷新快照 → 写共享内存 |
| `ClientManager.cpp:840` | MainThread | 同上 |
| `RoomManager.cpp:2600, 2680, 2703, 2739, 2924` | MainThread（2a 后全部在主线程） | 同上 |
| `IpcManager.cpp:21, 24, 27, 30`（`GlobalConfig` 信号 lambda） | `IpcBackendThread` | 读缓存快照，**不再跨线程访问 `RoomManager`** |
| `IpcManager.cpp:168`（`initIpcManager`） | `IpcBackendThread` | 同上 |

### `playerNames()` 选择按值返回 + 互斥锁的理由
- `buildBotStatusContextLines()` 是 `NetworkManager` 的同步拼接函数（供 `/bot`、`/bots` 即时回复），无法无痛改成异步排队；
- `m_playerNames` 全文件仅 5 处写入且均为微秒级 `insert`/`remove`/`clear`，用独立 `m_playerNamesMutex` + 按值返回（Qt 隐式共享 `QMap` 拷贝仅原子加引用计数，若主线程后续修改则触发 COW 分离），同时顺带保护了 `getPlayerName()` 的跨线程调用，零死锁风险。

- **新增 `BlockingQueuedConnection`**：无。
- **`git apply --check -p2`**：✅ `exit=0`。
- **实机测试场景**：建房/改房名/切模式后检查共享内存与游戏内房名模式一致；开局加载进度面板标题切换正常；房间内执行 `/bot`、`/bots` 统计真人人数准确无崩溃。

---

## 2e. `2e-gamepath.diff` — GameMonitor 主线程预缓存游戏路径

### 修改的函数
- `monitors/GameMonitor.h`：新增 `onGamePathChanged(const QString &newPath)` 槽与 `bool m_enableMonitor = false;`
- `monitors/GameMonitor.cpp`：
  - `GameMonitor::GameMonitor()`（MainThread 构造期）：直接 `m_gamePath = SettingsManager::instance().getGamePath();` 并以 `Qt::QueuedConnection` 连接 `SettingsManager::gamePathChanged` → `GameMonitor::onGamePathChanged`
  - `GameMonitor::initGameMonitor()`（`GameMonitorBackendThread`）：记录 `m_enableMonitor = enableMonitor`，改用本地缓存 `m_gamePath`，不再调用 `SettingsManager::instance().getGamePath()`
  - `GameMonitor::onGamePathChanged()`：在 `GameMonitorBackendThread` 上按值更新 `m_gamePath`，若已启用监视则同步更新监视目标

### 顺序论证
- `GameMonitor::instance()` 在 `main.cpp` 启动阶段主线程构造（`moveToThread(monitorThread)` 之前），此时读 `SettingsManager::getGamePath()` 完全在主线程完成；随后 `monitorThread->started` 触发 `initGameMonitor()` 时 `m_gamePath` 已就绪；运行期用户在设置页修改游戏路径会发 `gamePathChanged` 信号排队更新到 `GameMonitorBackendThread`。

- **新增 `BlockingQueuedConnection`**：无。
- **`git apply --check -p2`**：✅ `exit=0`。
- **实机测试场景**：首次启动确认 `GameMonitor` 拿到正确路径；设置页切换魔兽目录后确认 `GameMonitor` 自动跟踪新路径。

---

## 另发现（未顺手改动，供后续参考）

1. **`RoomManager::handleWar3ProcessExited()`（`RoomManager.cpp:246-255`）**：在 `2c` 移除唯一跨线程调用点后，其内部的 `Qt::BlockingQueuedConnection` 已成死分支，后续若确认无外部 QML/子线程依赖可改为断言或直接移除。
2. **`RoomManager::roomName()` / `hostName()` / `selectedServer()`（`NetworkManager.cpp:11363-11393` 等）**：本次 `2d` 已解决最危险的 `playerNames()` 悬空 `const&` 与 `IpcManager` 跨线程读 `RoomManager`，但 `NetworkManager` 仍有若干只读 `QString` getter 读 `RoomManager`，后续可按需加 `QReadWriteLock` 收尾。
