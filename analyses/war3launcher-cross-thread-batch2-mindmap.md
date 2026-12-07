# War3Launcher 跨线程修复第二批补丁导图

- **元信息**
  - 模型：Gemini 4 Neon (Medium)
  - 日期：2026-12-07
  - 补丁目录：`D:\Qt\workspace\War3Analysis\patches\launcher-cross-thread-batch2\`
  - 校验结果：5 个补丁单打 + 顺序叠打 `git apply --check -p2` 全部 `exit=0`；零新增 `BlockingQueuedConnection`

## 2a. `2a-roomstate.diff`（🔴-6、🟠-1、🟠-2、🟠-4）
- `RoomManager.cpp`：17 个 setter/状态函数加 `QueuedConnection` 入口守卫；构造 `moveToThread` 移到创建子对象之后
- `ClientManager.cpp`：构造 `moveToThread` 移到创建子对象之后
- `NetworkManager.cpp`：
  - `L4385`、`L5538/5547`、`L5627`、`L6005` 紧跟 setter/cleanup 的 `emit` 改为 `QueuedConnection` 保 FIFO 顺序
  - `L8402-8409` `MSG_TYPE_GAME_MODE_CHANGED` 日志改用局部变量替代跨线程读 getter

## 2b. `2b-globalconfig-lock.diff`（🔴-8、🟠-3）
- `GlobalConfig.h/.cpp`：新增 `mutable QReadWriteLock m_configLock`
- 读锁：`clientId()` / `hardwareId()` / `userName()` / `savedPassword()`
- 写锁：`initializeclientId()` / `resetClientId()` / `setUserName()` / `setSavedPassword()` / `loadLoginConfig()`
- 死锁规避：`QSettings` I/O 与 `emit` 均在释放写锁后执行；`resetClientId()` 保持同步

## 2c. `2c-exit-deadlock.diff`（🔴-9）
- `NetworkManager.h/.cpp`：
  - `resetLaunchProtection()` 加 `QueuedConnection` 守卫（防主线程 `RoomManager.cpp:316` 反向清容器）
  - `cleanupAfterGameExitOnce()` 改为异步排队到主线程执行 `handleWar3ProcessExited`，再回投 `finishGameExitCleanup()`
  - `m_gameExitCleanupDone.testAndSetOrdered(0, 1)` 仍在入口同步抢占，去重语义不变，彻底消除 AB-BA 死锁

## 2d. `2d-ipc-snapshot.diff`（🔴-10、🟠-5）
- `IpcManager.h/.cpp`：
  - `updateGlobalConfigToSharedMemory()` 主线程刷新快照、非主线程读 `m_roomSnapshotMutex` 缓存，零跨线程调 `RoomManager`
  - `syncLoadingPanelTitle()` / `syncLaunchingPanelTitle()` 加独立 `m_panelTitleMutex`
- `RoomManager.h/.cpp` + `NetworkManager.cpp`：`playerNames()` 改为按值返回 + `m_playerNamesMutex`（含 `getPlayerName()` 与 5 处写点）

## 2e. `2e-gamepath.diff`（🔴-11）
- `GameMonitor.h/.cpp`：主线程构造期预缓存 `m_gamePath` + `QueuedConnection` 监听 `SettingsManager::gamePathChanged`；`initGameMonitor()` 不再在后台线程调 `getGamePath()`
