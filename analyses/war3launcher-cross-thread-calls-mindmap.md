# War3Launcher 跨线程直接调用分析导图

- **元信息**
  - 模型：Gemini 4 Neon (Medium)
  - 日期：2026-12-07
  - 范围：`NetworkManager` / `IpcManager` / `NetworkDetector` / `DataMonitor` / `GameMonitor` / `QtConcurrent`
  - 总计：🔴 11 类必改 · 🟠 5 类建议改 · 🟢 9 类无需改

## 1. 线程归属拓扑
- **MainThread (GUI)**：`RoomManager` / `ClientManager` / `GameManager` / `SettingsManager` / `ReplayManager` / `GlobalConfig` / `ChatManager` / `TranslateManager` / 其余 Managers & Helpers
- **`NetworkBackendThread`**（`main.cpp:646`）：`NetworkManager` + `NetworkDetector`
  - `onIpcMessageReceived` / `dispatchIpcBufferMessage`：经 `AutoConnection → QueuedConnection` 运行于此线程
- **`IpcBackendThread`**（`main.cpp:679`）：`IpcManager` + `QWinEventNotifier`
- **`DataMonitorBackendThread`**（`main.cpp:711`）：`DataMonitor`
- **`GameMonitorBackendThread`**（`main.cpp:753`）：`GameMonitor`（内含 `m_wmiThread`）
- **`QThreadPool`（`QtConcurrent::run`）**：`ReplayManager::parseEntriesAsync` 等

## 2. 🔴 必改（11 类，按优先级）
- **P0 — 跨线程 `QTimer` / 子 `QObject` / 析构 UAF**
  - 🔴-1 `NetworkManager.cpp:8284` → `GameManager::cleanup()`（停 `m_waitingHeroTimer` + 清 4 个无锁 `QSet` + 发 12 信号）→ 入口加 `QueuedConnection`（`resetLaunchingState` 无依赖）
  - 🔴-2 `NetworkManager.cpp:9349` → `SettingsManager::notifyKeyChanged()`（启 `m_saveTimer` + 改 `QSet`/`QMap` + 写 INI）→ 入口加 `QueuedConnection`
  - 🔴-3 `NetworkManager.cpp:9617` → `IpcManager::initIpcManager()`（`networkThread` 为 `ipcThread` 对象创建 `QWinEventNotifier`）→ 改 `QueuedConnection` 投递回 `IpcBackendThread`
  - 🔴-4 `NetworkManager.cpp:7155` → `SettingsManager::notifyEnabledChanged()`（改设置 + 写三端 `QSettings` + 发信号）→ 入口加 `QueuedConnection`
  - 🔴-5 `ReplayManager.h:257` & `.cpp:1616-1639` → `m_parseGeneration` 非原子 + `QtConcurrent::run` 捕获裸 `this` → 改 `std::atomic<int>` + `QPointer` + 析构 `waitForFinished()`
- **P1 — 无锁 `QString` 写竞争 & AB-BA 死锁**
  - 🔴-6 `RoomManager` 8 个写 `QString`/容器 setter（11 处调用）→ 统一加 `QueuedConnection`；批量设置与对应信号合并排队防乱序
  - 🔴-7 `ReplayManager::rememberSessionLocalHero()`（3 处调用）→ 入口加 `QueuedConnection`
  - 🔴-8 `GlobalConfig::resetClientId()`（`L5938`，强顺序依赖 `L5940 registerToServer`）→ 仿 `m_bnetHostLock` 加 `QReadWriteLock`
  - 🔴-9 `RoomManager::handleWar3ProcessExited()`（`BlockingQueuedConnection` AB-BA 死锁）+ 反向 `RoomManager.cpp:316` → `NetworkManager::resetLaunchProtection()` → 改双向异步通知 + 补守卫
- **P2 — 跨线程无锁读容器/`QString`**
  - 🔴-10 `IpcManager.cpp:204-222` & `NetworkManager.cpp` 直读 `RoomManager::playerNames()`(`const&`)/`getGameSlots()`/`roomName()` → 值快照传递 + `QReadWriteLock`
  - 🔴-11 `GameMonitor.cpp:148` → `SettingsManager::getGamePath()`（可触发 `loadGamePath()` 改成员）→ 信号同步缓存到 `GameMonitor`

## 3. 🟠 建议改（5 类）
- 🟠-1 `RoomManager` 9 个标量/状态 setter（15 处调用）→ 补齐 `QueuedConnection` 守卫
- 🟠-2 `NetworkManager.cpp` 36 处直接 `emit RoomManager::instance().*` → 改经 `QueuedConnection` 发射
- 🟠-3 跨线程直读 `GameManager`（含 `static int`）/ `SettingsManager` / `GlobalConfig` / `RoomManager` 非原子成员
- 🟠-4 `RoomManager.cpp:49-79` & `ClientManager.cpp:54-67` 构造期先 `moveToThread` 后 `new QTimer/QTcpSocket` → 调换顺序
- 🟠-5 `IpcManager::syncLoadingPanelTitle` / `syncLaunchingPanelTitle`（`L4537, 4541`）无锁写共享内存标题

## 4. 🟢 无需改（已核实安全）
- `RoomManager::cleanup`（5 处）、`beginWar3Exit`、`setIsInRoom`、`setIsInGame`（已有 `QueuedConnection` 守卫）
- `GlobalConfig::bnetHostOverride`、`DotaHeroHelper`、`PingHelper`、`IpcManager::setProtectionStatus/lockLaunchPlayerList`（已有锁）
- `GameManager::getHeroName`（只读常量表）及所有已显式 `QueuedConnection` 调用

## 5. 日志核查与验证
- **现状**：`C:\War3Run\War3Launcher\logs` 无 `timer_error_stack.log`，因 `DebugConfig.ini` 默认未开启 `EnableCustomDebug=true`
- **验证**：开启 `EnableCustomDebug=true` + `EnableFileLogging=true` → 跑通 7 大实机场景（进房/改设置切模式/选人改键/离房/强杀退局/录像刷新退出/并发测速退出）→ 确认 `timer_error_stack.log` 不生成且 `War3launcher.log` 零跨线程警告
