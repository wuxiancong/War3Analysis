# Gemini 任务：War3Launcher 跨线程修复第二批 —— 写补丁（不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-07
- 用户原话：「把第二批也派给 Gemini」

## 背景

依据你的报告 `War3Analysis/analyses/war3launcher-cross-thread-calls.md`。Claude 已核实并提交第一批（提交 `11e1777`，分支 `axe-jungle-double-pull-hold`）：
`GameManager::cleanup`、`SettingsManager::notifyKeyChanged/notifyEnabledChanged`、`ReplayManager::rememberSessionLocalHero` 入口加排队守卫；`ReplayManager` 解析代数原子化 + 析构等待；`onIpcMessageReceived` 不再跨线程 `initIpcManager`；注册 `RegistrationState` 元类型。**这些不要再改。**

第二批就是报告里剩下的：🔴-6、🔴-8、🔴-9、🔴-10、🔴-11、🟠-1、🟠-2、🟠-4、🟠-5。

## 为什么只交补丁

`NetworkManager.cpp`、`GlobalConfig.cpp`、`SettingsManager.cpp` 工作区里有**别的 agent 未提交的改动**（斧王打野那边）。两边同时改同一个文件会互相覆盖。所以：

- **不准修改 `D:\Qt\workspace\War3Launcher` 下任何文件**。
- 做法：把要改的文件从**当前工作区**（不是 git HEAD，工作区里含别人的未提交改动，补丁要能打在它上面）复制到
  `D:\Qt\workspace\War3Analysis\patches\launcher-cross-thread-batch2\orig\<相对路径>` 和 `...\new\<相对路径>`，只改 `new\` 下的副本，
  然后在 `patches\launcher-cross-thread-batch2\` 下生成补丁：
  `git diff --no-index orig new > 2a-roomstate.diff`（每个子项一个补丁，见下）。
- 生成后用 `git -C D:\Qt\workspace\War3Launcher apply --check -p2 <补丁>` 验证能打上（`--check` 不改文件，可以跑）。**不准去掉 `--check` 真正打补丁。**
- 文件编码 UTF-8、保留原文件换行符（CRLF/LF 跟原文件一致），否则补丁打不上。

## 子项（每项一个补丁，按顺序，后面的补丁要能叠在前面的补丁之上打上）

### 2a `2a-roomstate.diff` —— RoomManager setter 守卫 + 发信号顺序（🔴-6、🟠-1、🟠-2）
1. 给报告里列的 17 个 `RoomManager` setter / 状态函数（`updateHostByPid`、`setSelectedMode`、`setSelectedMap`、`setSendName`、`setSendPassword`、`setRoomName`、`setUserName`、`setJoinSource`、`setGameMode`、`setIsLaunchFailed`、`setIsOnHost`、`confirmGameConnection`、`expireLaunchProtection`、`setIsLaunching`、`setIsEditingSettings`、`setIsChatPopupVisible`、`setIsScorePopupVisible`）入口加守卫，写法与已有的 `RoomManager::setIsInRoom`（约 `RoomManager.cpp:2405`）**完全一致**（参数按值捕获）。
2. **顺序是这一项的关键**：`NetworkManager.cpp` 里凡是「先调 setter、紧接着 `emit RoomManager::instance().xxx(...)`」的地方（报告列的 `MSG_ROOM_SETTINGS_CHANGED`、`MSG_ROOM_HOST_CHANGE` 等），setter 排队后信号会抢先。改法：把这些 `emit` 也改成
   `QMetaObject::invokeMethod(&RoomManager::instance(), [=]{ emit RoomManager::instance().xxx(...); }, Qt::QueuedConnection);`
   或在 `RoomManager` 加一个一次性投递的函数（如 `applyServerRoomSettings(...)`），二选一，**每个调用点注明选了哪种、为什么**。
3. 36 处 `emit RoomManager::instance().showMessage/...`：只改「前面紧跟 RoomManager setter」的那些；与 setter 无关的纯提示消息可以不动，在说明里列出哪些没动。
4. 调用点后面若有代码**读刚设置的值**（如 `MSG_TYPE_GAME_MODE_CHANGED` 后读 `runtimeMode()` 打日志），改为用局部变量，逐条列出。
5. 🟠-4：`RoomManager` / `ClientManager` 构造函数把 `moveToThread(mainThread)` 移到创建子对象之后。

### 2b `2b-globalconfig-lock.diff` —— GlobalConfig 读写锁（🔴-8 + 🟠-3 的 GlobalConfig 部分）
- 仿 `m_bnetHostLock`（`GlobalConfig.cpp` 约 385-395），加 `mutable QReadWriteLock m_configLock;`，保护 `m_clientId`、`m_hardwareId`、`m_userName`、`m_savedPassword` 的 getter（读锁）和所有写入点（写锁）。
- **死锁检查**：逐个列出持写锁期间会调用的函数（`QSettings` 写入、发信号等）。发信号必须在**释放锁之后**（Qt 直连槽可能回调 getter → 同线程重入读锁会死锁，`QReadWriteLock` 默认不可重入）。
- `resetClientId()` 必须仍是同步的（后面紧跟 `registerToServer()` 读 `clientId()`）。

### 2c `2c-exit-deadlock.diff` —— 去掉 networkThread→主线程 的阻塞等待（🔴-9）
- `NetworkManager::cleanupAfterGameExitOnce()` 调 `RoomManager::handleWar3ProcessExited()`（内部 `Qt::BlockingQueuedConnection`，`RoomManager.cpp` 约 251）与主线程的 `pingServerByUdp/Tcp`、`handleCustomServer`、`createTurnAllocation`、`main.cpp` aboutToQuit（都 `BlockingQueuedConnection` 等 networkThread）构成 AB-BA 死锁。
- 改成异步：networkThread 排队到主线程执行 `handleWar3ProcessExited`，主线程算出结果后再排队回 networkThread 执行原来 `cleanupAfterGameExitOnce` 后半段（`stayedForRelaunch` 分支等）。
- `NetworkManager::resetLaunchProtection()` 加线程守卫（从主线程 `RoomManager.cpp` 约 316 调进来）。
- **必须写清**：原来同步路径下 `cleanupAfterGameExitOnce` 之后的调用者是否依赖它已完成（找出所有调用点，逐个说明）；`m_gameExitCleanupDone` 之类的防重入标志在异步后是否仍正确。

### 2d `2d-ipc-snapshot.diff` —— IpcManager 不再跨线程读 RoomManager（🔴-10、🟠-5）
- `IpcManager::updateGlobalConfigToSharedMemory()`（ipcThread）不要再直接调 `RoomManager::instance().roomName()/selectedMode()/runtimeMode()/effectiveMode()`：由调用方在主线程取值，按值传入（或主线程打包快照后排队调用）。列出所有调用方及其所在线程。
- `RoomManager::playerNames()` 返回 `const&` 被 networkThread 遍历（`NetworkManager.cpp` 约 11365）：改为按值返回，或给调用点改成排队到主线程取快照；说明选择理由。
- `syncLoadingPanelTitle()/syncLaunchingPanelTitle()` 写共享内存：加与 `updateGlobalConfigToSharedMemory` 相同的锁（先查它用哪把锁）。

### 2e `2e-gamepath.diff` —— GameMonitor 不跨线程触发 loadGamePath（🔴-11）
- `GameMonitor.cpp` 约 148 在 GameMonitorBackendThread 调 `SettingsManager::getGamePath()`，可能触发 `loadGamePath()` 改写成员。改为主线程把路径按值传给 GameMonitor（启动时 + `gamePathChanged` 信号排队更新）。

## 每个补丁附说明

`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-batch2.md`（+ `-mindmap.md`，开头注明模型 / 目的 / 命名 / 时间）里，每个补丁一节：
- 改了哪些函数（`文件:函数`）；
- 每个调用点改成异步后**顺序是否改变、为什么安全**（这是 Claude 审查的重点，没写的补丁不收）；
- 有没有新增 `BlockingQueuedConnection`（原则上不允许新增）；
- `git apply --check -p2` 的结果；
- 改完 Claude 实机要测的场景。

做完在本任务文件末尾追加「已完成 + 补丁文件列表」。

## 红线（不要做的）

- **不修改 `D:\Qt\workspace\War3Launcher` 下任何文件**，不 `git apply`（只能 `--check`），不 `checkout` / `stash` / `commit` / 切分支 / `worktree add`。
- 不编译，不启动 / 关闭 war3 或 Launcher，不连 RemoteControl 6120，不复制 hook.dll，不运行 `Sync-War3Run.ps1`。实机测试由 Claude 做。
- 不改第一批已提交的那几个函数；不顺手改报告范围外的东西（看到别的问题写进说明的「另发现」一节即可）。
- 不访问远程服务器。
- 补丁里不要出现密码、token 等配置值。

---

## 完成记录

- **已完成**（2026-12-07，Gemini 4 Neon (Medium)）：
  - 说明正文：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-batch2.md`
  - 说明导图：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-batch2-mindmap.md`
  - 补丁列表（`D:\Qt\workspace\War3Analysis\patches\launcher-cross-thread-batch2\`，单打与顺序叠打 `git apply --check -p2` 均 `exit=0`）：
    1. `2a-roomstate.diff`
    2. `2b-globalconfig-lock.diff`
    3. `2c-exit-deadlock.diff`
    4. `2d-ipc-snapshot.diff`
    5. `2e-gamepath.diff`

