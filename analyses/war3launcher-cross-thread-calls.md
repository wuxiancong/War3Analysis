# War3Launcher 跨线程直接调用全量分析与修改方案

- **分析模型**：Gemini 4 Neon (Medium)
- **分析目的**：全面核查 `War3Launcher` 非主线程对象（`NetworkManager`、`IpcManager`、`NetworkDetector`、`DataMonitor`、`GameMonitor`、`QtConcurrent` 线程池）对主线程单例/Manager 的直接调用，核实既有报告行号、按风险分档、评估异步化后的调用顺序与死锁风险，并给出可直接落地的只读修改方案与实机验证清单。
- **命名方式**：按 `war3-analysis-save.md` 规则，正文 `war3launcher-cross-thread-calls.md`，导图 `war3launcher-cross-thread-calls-mindmap.md`。
- **分析时间**：2026-12-07
- **代码基准**：`D:\Qt\workspace\War3Launcher`（含提交 `fd4e7a0` 之后的最新行号；严格只读，未修改任何源码）。

---

## 结论置顶（Executive Summary）

本次全量扫描共核查非主线程对象的跨线程访问 **25 类**（涵盖 **90+ 处**实际调用点），分档结果如下：

- **🔴 必改：11 类**（直接跨线程操作 `QTimer`、创建跨线程子 `QObject`、无锁读写主线程并发修改的 `QString`/`QSet`/`QMap`、`BlockingQueuedConnection` AB-BA 死锁、以及 `ReplayManager` `QtConcurrent` 悬空 `this`）。
- **🟠 建议改：5 类**（跨线程写无锁标量并直接 `emit` NOTIFY 信号、36 处直接 `emit RoomManager::instance().*`、`RoomManager`/`ClientManager` 构造期 `moveToThread` 顺序颠倒、无锁跨线程读 `GameManager`/`SettingsManager`/`GlobalConfig` 等）。
- **🟢 无需改：9 类**（经源码核实：**`RoomManager::cleanup`、`beginWar3Exit`、`setIsInRoom`、`setIsInGame`** 已自带 `Qt::QueuedConnection` 守卫；`GlobalConfig::bnetHostOverride`、`DotaHeroHelper`、`PingHelper`、`IpcManager::setProtectionStatus/lockLaunchPlayerList` 已有锁保护；`GameManager::getHeroName` 只读常量表）。

### Claude 优先修复顺序建议（按风险 × 改动性价比排序）

| 优先级 | 编号 | 目标位置 | 核心问题 | 改动量 |
|---|---|---|---|---|
| **P0** | 🔴-1 | `GameManager::cleanup()`（`NetworkManager.cpp:8284` 调用） | 跨线程 `m_waitingHeroTimer->stop()` + 清 4 个无锁 `QSet` + 发 12 个 NOTIFY 信号 | 极小（入口加 6 行守卫） |
| **P0** | 🔴-2 | `SettingsManager::notifyKeyChanged()`（`NetworkManager.cpp:9349` 调用） | 跨线程 `m_saveTimer->start(500)` + 改 `m_keySchemeCache`/`m_dirtyKeySchemes` + 写 INI | 极小（入口加 6 行守卫） |
| **P0** | 🔴-3 | `IpcManager::initIpcManager()`（`NetworkManager.cpp:9617` 调用） | `networkThread` 上为归属 `ipcThread` 的 `this` 创建 `new QWinEventNotifier(m_hIpcEvent, this)` | 极小（删掉跨线程补调或改排队） |
| **P0** | 🔴-4 | `SettingsManager::notifyEnabledChanged()`（`NetworkManager.cpp:7155` 调用） | 跨线程改配置 + 写三端 `QSettings` + 发信号（同文件 `L9285` 已做排队，此处漏包） | 极小（入口加 6 行守卫） |
| **P0** | 🔴-5 | `ReplayManager::parseEntriesAsync()` + `~ReplayManager()` | `m_parseGeneration` 非原子竞争 + `QtConcurrent::run` 捕获裸 `this` 析构 UAF | 小（改 `std::atomic<int>` + `QPointer`/析构等待） |
| **P1** | 🔴-6 | `RoomManager` 8 个写 `QString`/容器的无守卫 setter（11 处调用） | 无锁写 `m_roomName`/`m_hostName`/`m_runtimeMode`/`m_selectedMode` 等与 QML/主线程并发 | 中（8 函数入口统一加守卫，合并批量设置） |
| **P1** | 🔴-7 | `ReplayManager::rememberSessionLocalHero()`（3 处调用） | 跨线程无锁写 `QString m_sessionLocalHeroName`，主线程自动保存定时器同时读 | 极小（入口加 6 行守卫） |
| **P1** | 🔴-8 | `GlobalConfig::resetClientId()`（`NetworkManager.cpp:5938` 调用） | 跨线程重写 `m_clientId`/`m_hardwareId`（强顺序依赖后续 `registerToServer()`） | 小（仿 `m_bnetHostLock` 加 `QReadWriteLock`） |
| **P1** | 🔴-9 | `RoomManager::handleWar3ProcessExited()` + `NetworkManager::resetLaunchProtection()` | `BlockingQueuedConnection` AB-BA 死锁隐患 + 主线程反向无锁清 `NetworkManager` 的 `QMap` | 中（去 `BlockingQueuedConnection` + 补守卫） |
| **P2** | 🔴-10 | `IpcManager.cpp:204-222` & `NetworkManager.cpp` 跨线程直读 `RoomManager` 容器/`QString` | `ipcThread`/`networkThread` 无锁读 `playerNames()`(`const&`)/`getGameSlots()`/`roomName()`/`selectedMode()` | 中（传值快照 / 加读锁） |
| **P2** | 🔴-11 | `SettingsManager::getGamePath()`（`GameMonitor.cpp:148` 调用） | `GameMonitorBackendThread` 跨线程触发 `loadGamePath()` 改写 `m_gamePath`/`m_lastPreloadedPath` | 小（传参或主线程缓存） |

---

## 1. 线程归属总表与核心入口执行线程

### 1.1 `main.cpp` 及全局常驻/临时线程归属

| 线程名 / 类型 | 创建位置 | 归属该线程的对象 / 单例 | 说明 |
|---|---|---|---|
| **MainThread (GUI)** | `QApplication` | `RoomManager`、`ClientManager`、`GameManager`、`SettingsManager`、`ReplayManager`、`ChatManager`、`TranslateManager`、`GlobalConfig`、`AiControlManager`、`MainUIFunction`、`HookManager`、`VersionManager`、`MapManager`、`UpdatesManager`、`CaptchaManager`、`ImageManager`、`LanguageManager`、`RegisterManager`、`AnimationManager`、`ThreadManager`、`NetworkDetectorQmlBridge`、`ChinaIPDetector`、`VisualPCDetector`、`SystemHotkeyBlocker`、`CrashMonitor`、`DotaHeroHelper`、`PingHelper`、`FileHelper`、`PathHelper`、`ProcessHelper`、`HardwareHelper`、`KeyboardHelper`、`DebugHelper`（外壳） | `RoomManager` / `ClientManager` / `AnimationManager` 在构造中显式 `moveToThread(mainThread)`；全部 QML 单例属性绑定与 UI 槽运行于此线程 |
| **`NetworkBackendThread`** | `main.cpp:646-670` | `NetworkManager`（`L652`）、`NetworkDetector`（`L653`） | `started` → `initNetworkManager()`；`aboutToQuit` → `BlockingQueuedConnection` 调 `gracefulExit()` |
| **`IpcBackendThread`** | `main.cpp:679-701` | `IpcManager`（`L684`） | `started` → `initIpcManager()`；`aboutToQuit` → `BlockingQueuedConnection` 调 `cleanup()` |
| **`DataMonitorBackendThread`** | `main.cpp:711-743` | `DataMonitor`（`L718`） | `started` → `initDataMonitor()`；`aboutToQuit` → `BlockingQueuedConnection` 调 `cleanup()` |
| **`GameMonitorBackendThread`** | `main.cpp:753-784` | `GameMonitor`（`L760`） | `started` → `initGameMonitor()`；`aboutToQuit` → `BlockingQueuedConnection` 调 `cleanup()` |
| **内部专用 `QThread`** | `DebugHelper.cpp:34`、`GameMonitor.cpp:184`、`CrashMonitor.cpp:45`、`NetworkDetector.cpp:184`、`MapManager.cpp:147`、`UpdatesManager.cpp:97` | `DebugWorker`、`WmiWorker`、`CrashWorker`、`VisualPCWorker`、地图/更新 Worker | 各自归属对应 worker 线程 |
| **`QThreadPool`（`QtConcurrent::run`）** | `ReplayManager.cpp:1620`、`NetworkManager.cpp:9734`、`NetworkDetector.cpp:112,275,405,465`、`SettingsManager.cpp:1317,3242,3500,3940` 等 | 匿名 lambda | 临时线程池线程，无事件循环 |

### 1.2 `QWinEventNotifier`、`onIpcMessageReceived` 与 `dispatchIpcBufferMessage` 实际执行线程

1. **`QWinEventNotifier` 所在线程**：在 `IpcManager::initIpcManager()`（`IpcManager.cpp:161-165`）内创建，正常由 `ipcThread::started` 触发，因此 **`m_eventNotifier` 归属 `IpcBackendThread`**，其 `activated` 信号在 **`IpcBackendThread`** 上触发 `IpcManager::onIpcMessageReceived()`（`IpcManager.cpp:612`）。
   - *异常路径*：`NetworkManager.cpp:9617` 若遇到 `m_pSharedData == nullptr`，会在 `NetworkBackendThread` 上直接调用 `IpcManager::instance().initIpcManager()`，导致 `new QWinEventNotifier(m_hIpcEvent, this)` 跨线程设父对象失败（见 🔴-3）。
2. **`IpcManager::ipcMessageReceived` → `NetworkManager::onIpcMessageReceived()`**：
   - 连接在 `NetworkManager.cpp:507`：`connect(&IpcManager::instance(), &IpcManager::ipcMessageReceived, this, &NetworkManager::onIpcMessageReceived)`，默认 `Qt::AutoConnection`。
   - 发送者 `IpcManager` 在 `IpcBackendThread`，接收者 `NetworkManager` 在 `NetworkBackendThread` → **自动转为 `Qt::QueuedConnection`**。
   - 因此 **`NetworkManager::onIpcMessageReceived()`、`handleIpcDirectMessage()`、`dispatchIpcBufferMessage()` 全部运行在 `NetworkBackendThread`**。
3. **`NetworkManager` 其他入口**：
   - 所有 TCP/UDP socket 槽（`onTcpReadyRead`、`handleIncomingDatagram` → `handle*Response`）与心跳定时器槽均运行在 **`NetworkBackendThread`**。
   - 约 32 个 `Q_INVOKABLE` 方法（如 `handleChatCommand`、`sendLaunchProgress`、`sendPreJoinRoom`、`cleanupAfterGameExitOnce`）均在入口自转发至 **`NetworkBackendThread`**。
   - `resolveInGameChatRecipient()`（`NetworkManager.cpp:2952`）无守卫，QML 调用在 MainThread、`sendInGameChat` 调用在 `NetworkBackendThread`。

---

## 2. 逐条危险程度判定（🔴 必改 / 🟠 建议改 / 🟢 无需改）

### 🔴 必改清单（11 类）

#### 🔴-1. `GameManager::cleanup()` — 跨线程停 `QTimer`、清无锁 `QSet`、发 12 个 NOTIFY 信号
- **调用点**：`managers/NetworkManager.cpp:8284`（`dispatchIpcBufferMessage` → `case MSG_TYPE_CMD_LEAVE`，`NetworkBackendThread`）
- **被调函数**：`GameManager::cleanup()`（`managers/GameManager.cpp:71-158`，归属 MainThread，**无线程守卫**）
- **内部操作**：
  - `L76-78`：`m_waitingHeroTimer->stop()`（**直接跨线程操作主线程 `QTimer`**）
  - `L80-85`：`setPreviewHeroIndex(-1)`、清空无锁 `QSet<int> m_confirmedPickedHeroIndices`、写 `m_isHeroPickCompleted`/`m_cmDraft*`
  - `L89-135`：清零共享内存及清空 `m_randomHeroSet`/`m_nmSentinelHeroSet`/`m_nmScourgeHeroSet`（主线程读这三个 `QSet` 时**不加** `m_refreshDataMutex`）
  - `L146-157`：发射 12 个 QML `NOTIFY` 信号
- **主线程并发访问**：QML 属性绑定、选人界面及 `onRefreshTimeout` 定时器持续读写上述 `QSet` 与 `m_waitingHeroTimer`。

#### 🔴-2. `SettingsManager::notifyKeyChanged()` — 跨线程启 `QTimer`、改 `QSet`/`QMap`、写 INI
- **调用点**：`managers/NetworkManager.cpp:9349`（`dispatchIpcBufferMessage` → `case MSG_TYPE_SYNC_KEY_TO_LAUNCHER`，`NetworkBackendThread`）
- **被调函数**：`SettingsManager::notifyKeyChanged()`（`managers/SettingsManager.cpp:4232-4268`，归属 MainThread，**无线程守卫**）
- **内部操作**：
  - `L4246-4258`：无锁读写多个 `m_*_Key_*`（`QString`）并同步写 `QSettings`
  - `L4264`：调用 `persistActiveKeysToScheme(m_keySchemeIndex)` → 修改 `m_keySchemeCache`、`m_dirtyKeySchemes`（`QSet<int>`），并调用 `scheduleKeySchemeDiskFlush()` → **`m_saveTimer->start(500)`（直接跨线程启动主线程 `QTimer`！）**
  - `L4266-4267`：发射 `keySettingsChanged()`、`remoteKeyChanged(...)`
- **主线程并发访问**：设置页 QML 读写改键方案与 `m_saveTimer`。

#### 🔴-3. `IpcManager::initIpcManager()` — `networkThread` 为 `ipcThread` 对象创建子 `QWinEventNotifier`
- **调用点**：`managers/NetworkManager.cpp:9617`（`onIpcMessageReceived()`，`NetworkBackendThread`）
- **被调函数**：`IpcManager::initIpcManager()`（`managers/IpcManager.cpp:98-172`，归属 `IpcBackendThread`，**无线程守卫**）
- **内部操作**：无锁写入 `m_hSharedMemory`/`m_hIpcEvent`/`m_pSharedData`，并在 `L161` 执行 **`m_eventNotifier = new QWinEventNotifier(m_hIpcEvent, this)`**（父对象 `this` 在 `IpcBackendThread`，当前在 `NetworkBackendThread`，直接触发 Qt 跨线程父子对象错误）。
- **并发访问**：`IpcBackendThread` 启动初始化与退出 `cleanup()` 同操作这些成员。

#### 🔴-4. `SettingsManager::notifyEnabledChanged()` — 跨线程改设置、写三端 `QSettings`、发信号
- **调用点**：`managers/NetworkManager.cpp:7155`（`handleChatCommand` → `/lock` 命令，`NetworkBackendThread`）
- **被调函数**：`SettingsManager::notifyEnabledChanged()`（`managers/SettingsManager.cpp:4270-4333`，归属 MainThread，**无线程守卫**）
- **内部操作**：修改 `m_lockHeroCamera` / `m_*_Enabled`、同步写本地 INI + AppData INI + 注册表、发射 `displaySettingsChanged()` / `keySettingsChanged()` / `remoteEnabledChanged()`。（注：同文件 `L9285` 处理 `MSG_TYPE_SYNC_SWITCH_TO_LAUNCHER` 时已用 `Qt::QueuedConnection` 包装，仅 `L7155` 遗漏。）
- **主线程并发访问**：设置页 QML 读写 `lockHeroCamera` 等 `Q_PROPERTY` 并同步落盘。

#### 🔴-5. `ReplayManager::parseEntriesAsync()` — `m_parseGeneration` 非原子竞争 + `QtConcurrent::run` 捕获裸 `this`
- **位置**：`managers/ReplayManager.h:257`（`int m_parseGeneration = 0;`）、`managers/ReplayManager.cpp:1615-1639`、`~ReplayManager()`（`L456-459`）
- **核实结果**：**100% 属实**。
  - `L1616` 主线程递增普通 `int m_parseGeneration`，`L1622` `QtConcurrent::run` 线程池线程无锁读 `m_parseGeneration`（数据竞争 UB）。
  - `L1620` 捕获裸 `this` 且未保存/等待 `QFuture`，`~ReplayManager()`（`L456-459`）仅停 `stopIntervalSaveTimer()`，不递增代数也不等待后台解析任务结束；退出时若解析在跑，池线程在 `L1622` / `L1633` 解引用已析构 `this`（UAF 崩溃）。

#### 🔴-6. `RoomManager` 8 个无守卫写 `QString`/容器的 setter（共 11 处调用点）
- **调用点**（均在 `NetworkBackendThread`）：
  - `NetworkManager.cpp:5472`（`handleMessageResponse` → `MSG_HOST_LEAVE_GAME`）：`updateHostByPid(newHostPid)`
  - `NetworkManager.cpp:5608, 5611, 5618, 5622, 5625`（`MSG_ROOM_SETTINGS_CHANGED`）：`setSelectedMode`、`setSelectedMap`、`setSendName`、`setSendPassword`、`setRoomName`
  - `NetworkManager.cpp:8341, 8343`（`MSG_TYPE_PRE_JOIN_ROOM`）：`setUserName`、`setRoomName`
  - `NetworkManager.cpp:8378`（`MSG_TYPE_ROOM_NAME_CHANGED`）：`setRoomName`
  - `NetworkManager.cpp:8399`（`MSG_TYPE_GAME_MODE_CHANGED`）：`setGameMode`
- **被调函数**：`RoomManager.cpp:2133, 2552, 2567, 2587, 2620, 2683, 2725, 2743`（均**无线程守卫、无锁**）
- **内部操作**：直接读写 `QString` 成员（`m_hostName`、`m_selectedMode`、`m_selectedMap`、`m_sendName`、`m_sendPassword`、`m_roomName`、`m_userName`、`m_runtimeMode`）、读 `m_playerNames`（`QMap`），发 `NOTIFY` 信号，其中 `setSelectedMode`/`setRoomName`/`setGameMode` 还调用 `IpcManager::updateGlobalConfigToSharedMemory()`。
- **主线程并发访问**：全部为 QML `Q_PROPERTY` 且被 `RoomManager` 主线程槽（`cleanup`、W3GS 收包、`onMapCheckTimeout`）读写；`QString` 跨线程无锁同时读写可能破坏引用计数导致崩溃。

#### 🔴-7. `ReplayManager::rememberSessionLocalHero()` — 跨线程无锁写 `QString`
- **调用点**：`managers/NetworkManager.cpp:8918`（`MSG_TYPE_HERO_PICKED`）、`8986, 9006`（`MSG_TYPE_HERO_PICK_COMPLETED`），均在 `NetworkBackendThread`
- **被调函数**：`ReplayManager::rememberSessionLocalHero()`（`managers/ReplayManager.cpp:2040-2049`，归属 MainThread，**无线程守卫、无锁**）
- **内部操作**：直接写 `QString m_sessionLocalHeroName`。
- **主线程并发访问**：`ReplayManager.cpp:1293, 2084-2085, 2768` 在主线程（自动保存定时器、录像命名）同步读写该 `QString`。

#### 🔴-8. `GlobalConfig::resetClientId()` — 跨线程重写 `QString` 与三端 `QSettings`
- **调用点**：`managers/NetworkManager.cpp:5938`（`handleErrorResponse` → `ERR_DUPLICATE_CLIENTID`，`NetworkBackendThread`）
- **被调函数**：`GlobalConfig::resetClientId()`（`GlobalConfig.cpp:1006-1038`，归属 MainThread，**无线程守卫、无锁**）
- **内部操作**：清空并重写 `m_clientId`、`m_hardwareId`（`QString`），并发读写注册表 + 本地 INI + AppData INI。
- **主线程并发访问**：`clientId`/`hardwareId` 为 QML `Q_PROPERTY` 且主线程 UI/API/IPC 会读取。

#### 🔴-9. `RoomManager::handleWar3ProcessExited()` AB-BA 死锁 + 反向跨线程 `NetworkManager::resetLaunchProtection()`
- **调用点**：
  - 正向：`managers/NetworkManager.cpp:1470`（`cleanupAfterGameExitOnce`，`NetworkBackendThread`）调用 `RoomManager::instance().handleWar3ProcessExited(source)` → 内部 `RoomManager.cpp:248-253` 用 **`Qt::BlockingQueuedConnection`** 阻塞等待主线程。
  - 反向：`managers/RoomManager.cpp:316`（`handleWar3ProcessExited` 执行在 **MainThread**）直接调用 `NetworkManager::instance().resetLaunchProtection()` → `NetworkManager.cpp:1427-1440` 无锁清空 `m_maxProgressMap`（`QMap`）、`m_lastStateCodeMap`（`QMap`）、`m_lockedPlayerList`（`QStringList`）。
- **死锁触发条件**：主线程在 `main.cpp:661`（`aboutToQuit -> gracefulExit`）或 `NetworkManager.cpp:1969, 1988, 6510, 9839`（`pingServerByUdp/Tcp`、`handleCustomServer`、`createTurnAllocation`）用 `BlockingQueuedConnection` 等待 `NetworkBackendThread` 时，若 `NetworkBackendThread` 同时进入 `cleanupAfterGameExitOnce()` 等待主线程执行 `handleWar3ProcessExited`，双线程永久互锁。

#### 🔴-10. `IpcManager` 与 `NetworkManager` 跨线程直读 `RoomManager` 无锁容器与 `QString`
- **调用点**：
  - `managers/IpcManager.cpp:204-205, 219-222`（`updateGlobalConfigToSharedMemory`，在 `IpcBackendThread` 执行）：直读 `selectedMode()`、`roomName()`、`runtimeMode()`、`effectiveMode()`（4 个无锁 `QString`）。
  - `managers/NetworkManager.cpp:11365`（`buildBotStatusContextLines`，`NetworkBackendThread`）：直读 `RoomManager::instance().playerNames()`（返回**无锁 `const QMap<quint8, QString>&` 引用**！）。
  - `managers/NetworkManager.cpp:2978, 2984, 2987, 5522, 7549`：直读无锁 `QVector<GameSlot> m_gameSlots` / `QMap m_playerNames`（`getGameSlots()`、`getPlayerName()`、`getPlayerSlot()`）。
  - `managers/NetworkManager.cpp:2344, 2375, 2388, 2647, 2652, 2740, 2746, 3018, 3040, 5278...` 等 30+ 处：直读 `roomName()`、`lastRoomName()`、`hostName()`、`sendPassword()`、`effectiveMode()`、`selectedServer()`（均无锁 `QString`）。
- **主线程并发访问**：`RoomManager::cleanup()` 和 W3GS 收包槽在主线程高频 `clear()` / 插入 `m_playerNames` / `m_gameSlots` 及改写 `QString`，跨线程遍历或拷贝极易崩溃。

#### 🔴-11. `SettingsManager::getGamePath()` — `GameMonitorBackendThread` 跨线程读写设置并触发 `loadGamePath()`
- **调用点**：`monitors/GameMonitor.cpp:148`（`GameMonitorBackendThread`）
- **被调函数**：`SettingsManager::getGamePath()`（`managers/SettingsManager.cpp:3097-3109`，归属 MainThread，**无锁**）
- **内部操作**：不仅读无锁 `m_gamePath`，为空时还会调用 `loadGamePath()` 改写 `m_currentStorageType`、`m_lastPreloadedPath`（`QString`）并启动 `QtConcurrent::run`。

---

### 🟠 建议改清单（5 类）

#### 🟠-1. `RoomManager` 9 个无守卫标量/状态 setter（15 处调用点）
- **调用点**（均在 `NetworkBackendThread`）：
  - `setIsLaunchFailed`（`L2615`）、`setIsOnHost`（`L5517`）、`confirmGameConnection`（`L5638, 5786`）、`setIsLaunching`（`L5752, 5759, 5770, 5787`）、`setIsEditingSettings`（`L5763, 5774, 5791`）、`setIsChatPopupVisible`（`L5793`）、`setIsScorePopupVisible`（`L5795`）、`expireLaunchProtection`（`L5837`）、`setJoinSource`（`L8345`）。
- **内部操作**：修改 `bool` / `JoinSource` / `RoomLaunchState` 并直接 `emit` NOTIFY 信号（无锁；`confirmGameConnection` 还改 `QDateTime m_roomActiveSince`）。建议统一加 `QueuedConnection` 守卫。

#### 🟠-2. `NetworkManager.cpp` 直接 `emit RoomManager::instance().<signal>(...)`（36 处）
- **调用点**：`showMessage`（25 处：`L3222, 3349, 4073, 4385, 5117, 6005...7840`）、`roomCreatedSuccessfully`（`L5418`）、`slotUpdated`（`L5538`）、`roomHostChanged`（`L5547`）、`roomSettingsUpdated`（`L5627`）、`rejoinRejected`（`L5829`）、`roomCreatedFailed`（`L6042, 6142, 6156`）、`roomJoinedFailed`（`L6171, 6193`）、`systemMessageReceived`（`L11569, 11579`）。
- **风险**：跨线程直接发射属于主线程对象的信号，虽然连接了主线程 receiver 的槽会走 `AutoConnection` 排队，但若连接了无 receiver lambda 或 `DirectConnection` 槽会在 `NetworkBackendThread` 执行，且顺序可能超车先前已排队的 setter。

#### 🟠-3. 跨线程直读 `GameManager` / `SettingsManager` / `GlobalConfig` 非原子成员
- **调用点**：
  - `NetworkManager.cpp:2821-2844, 2883-2915`（`sendHeroPickPreview`/`sendHeroPickExecuted`）：调 `GameManager::isHeroAllowedForLocalPlayer()`（读无锁 `m_nmSentinelHeroSet`/`m_nmScourgeHeroSet` 且 `getLocalPlayerTeam()` 内写非原子 `static int s_lastLoggedSlot/Team`）。
  - `NetworkManager.cpp:7153, 9167, 9187`：直读 `SettingsManager::lockHeroCamera()`、`translateLanguage()`、`translateLanguages()`（无锁 `QString`/`QStringList`）。
  - `NetworkManager.cpp`（25+ 处）、`IpcManager.cpp:199`、`GameMonitor.cpp:228-255`：直读 `GlobalConfig::userName()`、`clientId()`、`savedPassword()`、`isCredentialScreen()`、`isLauncherLoggedIn()`（无锁 `QString`/`bool`）。
  - `NetworkDetector.cpp:107-108, 151`、`NetworkManager.cpp`（20+ 处）：直读 `RoomManager::isInRoom()`/`isInGame()`/`isLaunching()`（非原子 `bool`）。

#### 🟠-4. `RoomManager` / `ClientManager` 构造函数 `moveToThread` 顺序颠倒
- **位置**：`managers/RoomManager.cpp:49-79`、`managers/ClientManager.cpp:54-67`
- **核实结果**：两处均先调用 `this->moveToThread(mainThread)` 再 `new QTimer(this)` / `new QTcpSocket(this)` / `new QNetworkAccessManager(this)`。当前因 `main.cpp:259, 263` 在主线程预加载而被掩盖，但一旦由工作线程触发首次构造即会触发 `QObject: Cannot create children for a parent that is in a different thread`。

#### 🟠-5. `IpcManager::syncLoadingPanelTitle()` / `syncLaunchingPanelTitle()` 无锁写共享内存
- **调用点**：`managers/NetworkManager.cpp:4537, 4541`（`NetworkBackendThread`）
- **内部操作**：无锁读写 `m_pSharedData->loadingPanelTitle` / `launchingPanelTitle`（主线程 `updateGlobalConfigToSharedMemory` 也在写）。

---

### 🟢 无需改清单（已核实安全，共 9 类）

| 被调函数 | 调用点 | 无需改原因 |
|---|---|---|
| `RoomManager::cleanup()` | `NetworkManager.cpp:4387, 5118, 5806, 6002, 8283` | `RoomManager.cpp:377-382` **已有 `Qt::QueuedConnection` 守卫** |
| `RoomManager::beginWar3Exit()` | `GameMonitor.cpp:250` | `RoomManager.cpp:322-327` **已有 `Qt::QueuedConnection` 守卫** |
| `RoomManager::setIsInRoom()` / `setIsInGame()` | `NetworkManager.cpp:5744, 5750, 5761, 5772, 5789` | `RoomManager.cpp:2405-2410, 2444-2449` **已有 `Qt::QueuedConnection` 守卫** |
| `GlobalConfig::bnetHostOverride()` | `IpcManager.cpp:88` | `GlobalConfig.cpp:391-395` **已有 `QReadLocker(&m_bnetHostLock)`** |
| `DotaHeroHelper::syncFromSharedData()` / `rememberUnitId()` | `NetworkManager.cpp:8779, 8914, 8915, 8987, 8989` | `DotaHeroHelper.cpp:158-205` **已有 `QMutexLocker(&m_mutex)`** |
| `PingHelper::recordProbeResult()` / `makeRoomKey()` | `NetworkManager.cpp:2199, 4204, 4266` | `PingHelper.cpp:213-262` **已有 `QWriteLocker(&m_lock)`** / 纯无状态函数 |
| `GameManager::getHeroName()` | `NetworkManager.cpp:9004` | 只读静态常量表 `ZH_HERO_NAMES` + 线程安全 `QObject::tr` |
| `IpcManager::setProtectionStatus()` / `lockLaunchPlayerList()` | `NetworkManager.cpp:1432, 4465, 5834` | `IpcManager.cpp:334, 443` **已有 `QMutexLocker(&m_playerListWriteMutex)`** |
| 所有已显式 `Qt::QueuedConnection` 的调用 | `GameManager`（22 处）、`SettingsManager`（5 处）、`ReplayManager`（2 处）、`ChatManager`（3 处）、`ClientManager`（1 处）、`TranslateManager`（2 处）、`RoomManager`（7 处） | 已正确投递到主线程；`NetworkDetector` 与 `NetworkManager` 同在 `NetworkBackendThread` |

---

## 3. 修改方案（伪 Diff）与异步化顺序/死锁分析

### 3.1 入口统一守卫（🔴-1 / 🔴-2 / 🔴-4 / 🔴-6 / 🔴-7 / 🟠-1）

#### (A) `GameManager::cleanup()`（`managers/GameManager.cpp:71`）
```cpp
 void GameManager::cleanup()
 {
+    if (QThread::currentThread() != this->thread()) {
+        QMetaObject::invokeMethod(this, [this]() { cleanup(); }, Qt::QueuedConnection);
+        return;
+    }
     DebugHelper::recordTreeLog(...);
```
- **顺序影响分析（`NetworkManager.cpp:8281-8285`，`MSG_TYPE_CMD_LEAVE`）**：
  - `L8281` `handleChatCommand("/leave", ...)` 已在 `cleanup()` **之前**同步执行完成；
  - `L8283` `RoomManager::instance().cleanup()` 本身已是 `Qt::QueuedConnection`；
  - `L8285` `resetLaunchingState()` 仅清 `NetworkManager` 自身 `m_isLaunchProtecting`/`m_maxProgressMap`/`m_lastStateCodeMap`/`m_lockedPlayerList` 并调 `IpcManager::setProtectionStatus(false)`，**完全不依赖** `GameManager::cleanup()` 先执行完。
  - **结论**：`Qt::QueuedConnection` 完全安全，且与 `RoomManager::cleanup()` 按 FIFO 顺序依次在主线程执行，无需 `BlockingQueuedConnection`。

#### (B) `SettingsManager::notifyKeyChanged()` & `notifyEnabledChanged()`（`managers/SettingsManager.cpp:4232, 4270`）
```cpp
 void SettingsManager::notifyKeyChanged(const QString &category, int index, uint32_t war3KeyCode)
 {
+    if (QThread::currentThread() != this->thread()) {
+        QMetaObject::invokeMethod(this, [this, category, index, war3KeyCode]() {
+            notifyKeyChanged(category, index, war3KeyCode);
+        }, Qt::QueuedConnection);
+        return;
+    }
```
```cpp
 void SettingsManager::notifyEnabledChanged(const QString &category, const QString &key, bool enabled)
 {
+    if (QThread::currentThread() != this->thread()) {
+        QMetaObject::invokeMethod(this, [this, category, key, enabled]() {
+            notifyEnabledChanged(category, key, enabled);
+        }, Qt::QueuedConnection);
+        return;
+    }
```
- **顺序影响分析**：
  - `NetworkManager.cpp:9349` 后直接 `break;` 无后续依赖。
  - `NetworkManager.cpp:7155`（`/lock`）之后 `L7158-7164` 用局部变量 `want` 向 DLL 发 `MSG_TYPE_AI_UNIT_COMMAND`，不依赖 `notifyEnabledChanged` 同步落盘 → `Qt::QueuedConnection` 安全。

#### (C) `ReplayManager::rememberSessionLocalHero()`（`managers/ReplayManager.cpp:2040`）
```cpp
 void ReplayManager::rememberSessionLocalHero(const QString &heroName)
 {
+    if (QThread::currentThread() != this->thread()) {
+        QMetaObject::invokeMethod(this, [this, heroName]() {
+            rememberSessionLocalHero(heroName);
+        }, Qt::QueuedConnection);
+        return;
+    }
```
- **顺序影响分析**：调用点 `L8918, 8986, 9006` 后续均不读 `ReplayManager::sessionLocalHeroName()`，且紧跟的 `GameManager::notifyHeroPicked`/`notifyHeroPickCompleted` 同样是 `Qt::QueuedConnection`，主线程按 FIFO 顺序先记住英雄再刷新 UI → 安全。

#### (D) `RoomManager` 全部无守卫 setter（🔴-6 + 🟠-1）与 `emit RoomManager::*`（🟠-2）
对 `updateHostByPid`、`setSelectedMode`、`setSelectedMap`、`setSendName`、`setSendPassword`、`setRoomName`、`setUserName`、`setJoinSource`、`setGameMode`、`setIsLaunchFailed`、`setIsOnHost`、`confirmGameConnection`、`expireLaunchProtection`、`setIsLaunching`、`setIsEditingSettings`、`setIsChatPopupVisible`、`setIsScorePopupVisible` 统一在入口加 `if (QThread::currentThread() != this->thread()) { QMetaObject::invokeMethod(this, [...]{ ... }, Qt::QueuedConnection); return; }`。

- **各调用点顺序影响逐一核查**：
  1. `MSG_ROOM_SETTINGS_CHANGED`（`L5608-5627`）：5 个 setter 后紧跟 `emit RoomManager::instance().roomSettingsUpdated(serverRoomName, hasPassword)`。若只给 setter 加排队而 `emit` 仍直接触发，信号会抢在 setter 之前。**修法**：将 `emit roomSettingsUpdated` 也通过 `QMetaObject::invokeMethod(&RoomManager::instance(), ... , Qt::QueuedConnection)` 排在后面（或封装为 `RoomManager::applyServerRoomSettings(...)` 一次投递）。
  2. `MSG_ROOM_HOST_CHANGE`（`L5517-5547`）：同理，`setIsOnHost(amIHeir)` 后紧跟 `emit slotUpdated()` 和 `emit roomHostChanged(...)`，应一并排队到主线程执行，避免信号先于 `m_isOnHost` 更新。
  3. `MSG_TYPE_PRE_JOIN_ROOM`（`L8341-8358`）：`setUserName`/`setRoomName`/`setJoinSource` 后调 `sendPreJoinRoom(joinUserName, joinRoomName, "", joinClientId, RoomManager::War3Client, ...)`，因参数已显式传递，不依赖 setter 同步生效 → `Qt::QueuedConnection` 安全。
  4. `MSG_TYPE_GAME_MODE_CHANGED`（`L8399-8408`）：`L8406-8408` 紧跟读 `runtimeMode()`/`effectiveMode()` 仅用于日志打印，改为直接打印局部变量 `modeShortString` 即可。
  5. `sendLaunchProgress`（`L2615-2621`）：`setIsLaunchFailed(true)` 后判断 `isLaunching()`，互不影响 → 安全。
  6. `MSG_GAME_STATE_CHANGE`（`L5744-5795`）：所有状态 setter 均排队后按原 FIFO 顺序在主线程生效（此前 `setIsInRoom`/`setIsInGame` 已是排队而 `setIsLaunching`/`confirmGameConnection` 是同步，反而存在乱序；全部统一排队后顺序更一致！）。
  7. `handlePreJoinRoomResponse`（`L4380-4387`）：此前 `setServerMapCrc` 排队而 `showMessage` 同步发射，建议 `emit RoomManager::showMessage` 等 36 处信号全部改为经 `QMetaObject::invokeMethod(&RoomManager::instance(), ..., Qt::QueuedConnection)` 发射。

### 3.2 `IpcManager::initIpcManager()` 跨线程误调（🔴-3）
```cpp
// managers/NetworkManager.cpp:9615-9620
 auto *sharedData = IpcManager::instance().m_pSharedData;
 if (!sharedData) {
-    if (!IpcManager::instance().initIpcManager().isEmpty())
-        return;
-    sharedData = IpcManager::instance().m_pSharedData;
+    // IpcManager 归属 IpcBackendThread，禁止在 networkThread 上直接 initIpcManager()
+    QMetaObject::invokeMethod(&IpcManager::instance(), "initIpcManager", Qt::QueuedConnection);
+    return;
 }
```
并在 `IpcManager::initIpcManager()` 入口加断言/守卫，确保只在 `IpcBackendThread` 执行。

### 3.3 `GlobalConfig::resetClientId()` 强顺序依赖修复（🔴-8）
`NetworkManager.cpp:5938-5940` 中 `resetClientId()` 之后**立刻调用 `registerToServer()` 读取 `clientId()`**，不能改成异步 `QueuedConnection`；若用 `BlockingQueuedConnection` 又会引入与 `aboutToQuit` 相同的死锁风险。
- **推荐方案**：仿照 `GlobalConfig` 现有的 `m_bnetHostLock`（`GlobalConfig.cpp:385-395`），增加 `mutable QReadWriteLock m_configLock;` 保护 `m_clientId`、`m_hardwareId`、`m_userName`、`m_savedPassword` 的读写：
```cpp
// GlobalConfig.h
mutable QReadWriteLock m_configLock;

// GlobalConfig.cpp
QString GlobalConfig::clientId() const {
    QReadLocker locker(&m_configLock);
    return m_clientId;
}
void GlobalConfig::resetClientId() {
    QWriteLocker locker(&m_configLock);
    // 重置 m_clientId / m_hardwareId 与 QSettings
}
```
同时也能顺带消除 🟠-3 中 25+ 处跨线程读 `userName()`/`clientId()`/`savedPassword()` 的数据竞争。

### 3.4 消除 `BlockingQueuedConnection` AB-BA 死锁与反向跨线程（🔴-9）
1. **`NetworkManager::resetLaunchProtection()`**（`NetworkManager.cpp:1438`）加线程守卫：
```cpp
 void NetworkManager::resetLaunchProtection() {
+    if (thread() != QThread::currentThread()) {
+        QMetaObject::invokeMethod(this, [this]() { resetLaunchingState(); }, Qt::QueuedConnection);
+        return;
+    }
     resetLaunchingState();
 }
```
2. **`NetworkManager::cleanupAfterGameExitOnce()`**（`NetworkManager.cpp:1470`）消除 `BlockingQueuedConnection`：
   - 不再在 `networkThread` 上同步等待 `handleWar3ProcessExited` 的返回值；
   - 改为异步投递到主线程执行 `RoomManager::handleWar3ProcessExited(source)`，由主线程根据结果（`stayedForRelaunch = isInRoom() && isLaunchFailed()`）反向通过 `Qt::QueuedConnection` 通知 `NetworkManager` 调用 `resetGameExitCleanupGuard()` 或 `resetLaunchingState()`。
   - 彻底切断 `networkThread → MainThread` 的阻塞边，从根源消灭 AB-BA 死锁。

### 3.5 `RoomManager` 跨线程只读访问与 `IpcManager` 快照（🔴-10）
- **`IpcManager::updateGlobalConfigToSharedMemory()`**（`IpcManager.cpp:204-222`）：
  - 在 `RoomManager` 状态变化时（主线程），将 `roomName`/`selectedMode`/`runtimeMode`/`effectiveMode` 打包为值结构体 `RoomConfigSnapshot` 通过 `Qt::QueuedConnection` 传入 `IpcManager`，`IpcManager` 缓存快照后写共享内存，不再在 `IpcBackendThread` 反查 `RoomManager`。
- **`RoomManager` 跨线程 getter**：
  - `playerNames()`（`RoomManager.h:260`）改为**按值返回** `QMap<quint8, QString>` 并与 `m_playerNames`、`m_gameSlots`、`m_roomName`、`m_hostName`、`m_selectedMode`、`m_runtimeMode` 一起加轻量 `mutable QReadWriteLock m_stateLock;`（或在 `RoomManager` 仅对 `bool` 标志改用 `std::atomic<bool>`）。

### 3.6 `SettingsManager::getGamePath()`（🔴-11）与构造 `moveToThread` 顺序（🟠-4）
- **`GameMonitor.cpp:148`**：在主线程调用 `GameMonitor::initGameMonitor` 前或通过 `SettingsManager::gamePathChanged` 信号将 `gamePath` 按值同步缓存到 `GameMonitor`，避免 `GameMonitorBackendThread` 触发 `SettingsManager::loadGamePath()`。
- **`RoomManager.cpp:49-79` & `ClientManager.cpp:54-67`**：将 `if (QThread::currentThread() != mainThread) { this->moveToThread(mainThread); }` 移至 `new QTimer(this)` / `new QTcpSocket(this)` / `new QNetworkAccessManager(this)` **之后**，确保整个对象树一同迁移。

### 3.7 `ReplayManager::parseEntriesAsync` 修复（🔴-5）
```cpp
// managers/ReplayManager.h
-int m_parseGeneration = 0;
+std::atomic<int> m_parseGeneration{0};
+QFuture<void> m_parseFuture;

// managers/ReplayManager.cpp
 ReplayManager::~ReplayManager()
 {
+    m_parseGeneration.fetch_add(1, std::memory_order_relaxed);
+    if (m_parseFuture.isRunning()) {
+        m_parseFuture.waitForFinished();
+    }
     stopIntervalSaveTimer();
 }

 void ReplayManager::parseEntriesAsync(const QStringList &paths)
 {
-    const int generation = ++m_parseGeneration;
+    const int generation = m_parseGeneration.fetch_add(1, std::memory_order_acq_rel) + 1;
     if (paths.isEmpty()) return;
-    QtConcurrent::run([this, paths, generation]() {
+    QPointer<ReplayManager> self(this);
+    m_parseFuture = QtConcurrent::run([self, paths, generation]() {
         for (const QString &path : paths) {
-            if (generation != m_parseGeneration)
+            if (!self || generation != self->m_parseGeneration.load(std::memory_order_acquire))
                 return;
             ...
-            QMetaObject::invokeMethod(this, [this, path, parsed, generation]() {
+            if (!self) return;
+            QMetaObject::invokeMethod(self, [self, path, parsed, generation]() {
+                if (!self || generation != self->m_parseGeneration.load(std::memory_order_acquire))
+                    return;
                 ...
             }, Qt::QueuedConnection);
         }
     });
 }
```

---

## 4. 现有日志核查与改后实机验证方案

### 4.1 现有日志核查结果（`C:\War3Run\War3Launcher\logs`）
- 已全量检索 `C:\War3Run\War3Launcher\logs` 下全部日志文件，**未发现** `Timers cannot be stopped` / `Cannot create children for a parent` / `timer_error_stack.log` 记录。
- **原因定位**：查 `handlers/LogHandler.cpp:42, 133, 155-158` 可知，虽然代码里已内置了专门捕获跨线程 `startTimer`/`killTimer` 并输出调用栈到 `logs/timer_error_stack.log` 的机制（`LogHandler.cpp:436-480`），但 **`LogHandler::install()` 仅在 `DebugConfig.ini` 显式配置 `[Debug] EnableCustomDebug=true` 时才会调用 `qInstallMessageHandler(messageHandler)`**。当前 `C:\War3Run\War3Launcher\DebugConfig.ini` 未开启该选项，因此 Qt 运行期跨线程警告此前仅输出到未重定向的 `stderr` 而未落盘。

### 4.2 改后验证准备（必做）
在测试环境的 `C:\War3Run\War3Launcher\DebugConfig.ini` 中临时开启：
```ini
[Debug]
EnableCustomDebug=true
EnableFileLogging=true
LogFileName=logs/War3launcher.log
```

### 4.3 实机测试场景覆盖清单（7 个核心场景）

| # | 场景 | 重点验证的修复点 |
|---|---|---|
| 1 | **建房 / 进房（Launcher 进房 + War3 客户端进房）** | `MSG_TYPE_PRE_JOIN_ROOM` / `MSG_ROOM_NAME_CHANGED` 异步更新 `RoomManager` 后，`sendPreJoinRoom` 流程与房间名/模式显示正常 |
| 2 | **房主修改房间设置 & 切换游戏模式（AP/RD/CM/SD/NM）** | `MSG_ROOM_SETTINGS_CHANGED` / `MSG_TYPE_GAME_MODE_CHANGED` 异步更新后，UI 槽位与 `IpcManager` 共享内存同步无延迟错位 |
| 3 | **选人阶段（预览、确认选人、随机、CM/NM 池刷新）+ 局内改键 / `/lock`** | `SettingsManager::notifyKeyChanged`（不再触发 `m_saveTimer` 跨线程）、`notifyEnabledChanged`、`ReplayManager::rememberSessionLocalHero` 正常生效 |
| 4 | **主动离房（点击离开按钮 / 局内 `/leave`）** | `MSG_TYPE_CMD_LEAVE` 触发 `RoomManager::cleanup()` + `GameManager::cleanup()` 排队执行，不再触发 `m_waitingHeroTimer->stop()` 跨线程警告，UI 完整重置 |
| 5 | **游戏启动中强杀 `war3.exe` + 局内正常/异常退出回大厅** | `cleanupAfterGameExitOnce` → `handleWar3ProcessExited` 异步链路无死锁，`resetLaunchProtection()` 不在主线程误改 `NetworkManager` 容器，启动失败可正常「重新启动」 |
| 6 | **录像页高频刷新切换目录 + 解析进行中直接关闭 Launcher** | `ReplayManager::parseEntriesAsync` 原子代数取消与析构等待无崩溃 |
| 7 | **并发触发测速（pingServer）/ 切服的同时退出游戏或关闭 Launcher** | 验证已消除 `BlockingQueuedConnection` AB-BA 死锁，退出流程（`aboutToQuit`）在 1 秒内干净结束不卡死 |

### 4.4 日志验收标准
跑完上述 7 个场景后，检查 `C:\War3Run\War3Launcher\logs\`：
1. **`logs/timer_error_stack.log` 不应生成**（零 `startTimer`/`killTimer` 跨线程告警）；
2. **`logs/War3launcher.log` 中搜索以下关键字结果必须为 0 条**：
   - `Timers cannot be stopped from another thread`
   - `Timers can only be used with threads started with QThread`
   - `Cannot create children for a parent that is in a different thread`
   - `Cannot send events to objects owned by a different thread`
   - `QSocketNotifier: Socket notifiers cannot be enabled or disabled from another thread`
3. 核对 `logs/room_command.log`、`logs/game_stats.log`、`logs/keys_sync.log`、`logs/game_process.log`，确认离房清理、改键落盘、退局恢复顺序与预期一致。
