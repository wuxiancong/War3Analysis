# Batch 3 D3（RF-12 前 3 项）：War3Launcher 状态读写点全量清单（STATE-MAP）

- **基线**：`War3Launcher main@e12d892`
- **覆盖范围**：D3a（双份 `m_isLaunchProtecting` 收口）、D3b（`m_isCreateProcessing` + `m_hostCreateValidationPending/Passed` 折叠为 `CreateSubState` 并收口 QML 写权限）、D3c（`m_launchState` + `m_isLaunchFailed` 折叠为 `LaunchSubState` + `lastTransitionError` 并消除 `"Revert To InRoom"` 字符串判断）。

---

## 一、D3a：双份 `m_isLaunchProtecting` 收口为 `RoomManager` 单一事实来源

> **新设计**：删除 `NetworkManager::m_isLaunchProtecting` 与 `IpcManager::m_isLaunchProtecting`。唯一事实来源归属 `RoomManager::m_launchProtecting`（`std::atomic<bool>`，通过 `RoomManager::isLaunchProtecting()` / `setLaunchProtecting(bool, source)` 跨线程无锁原子读写，同时在 `setLaunchProtecting` 中单向同步到 `IpcManager::syncLaunchProtectionToSharedMemory(bool)` 写入共享内存 `m_pSharedData->isProtecting` 并在关闭时清空 `m_lockedPlayerList`）。`IpcManager::updateGlobalConfigToSharedMemory()` 直接读 `RoomManager::instance().isLaunchProtecting()`。

| # | 文件:行（`e12d892`） | 符号 | 读/写 | 所在流程 | 改后形式 |
|---:|---|---|---|---|---|
| 1 | `managers/NetworkManager.h:187` | `isLaunchProtecting()` | 读（getter） | 退出 / 启动保护查询 | 委托返回 `RoomManager::instance().isLaunchProtecting()` |
| 2 | `managers/NetworkManager.h:513` | `m_isLaunchProtecting` | 声明 | 状态成员 | **删除** |
| 3 | `managers/NetworkManager.cpp:1426, 1430` | `m_isLaunchProtecting = false` + `IpcManager::setProtectionStatus(false)` | 写（`false`） | 退出 / 断线 / 离房重置 | 合并为 `RoomManager::instance().setLaunchProtecting(false, "NetworkManager::resetLaunchingState")`（内部单向同步 IpcManager 共享内存） |
| 4 | `managers/NetworkManager.cpp:4503, 4507` | `m_isLaunchProtecting = true` + `IpcManager::lockLaunchPlayerList(playerList)` | 写（`true`） | 启动成功 | `IpcManager::instance().lockLaunchPlayerList(playerList)` 后紧跟 `RoomManager::instance().setLaunchProtecting(true, "StartWar3Success")`（或 `lockLaunchPlayerList` 同步设置） |
| 5 | `managers/NetworkManager.cpp:5968-5969` | `IpcManager::setProtectionStatus(false)` + `m_isLaunchProtecting = false` | 写（`false`） | `MSG_STOP_PROTECTION` 过期 | 合并为 `RoomManager::instance().setLaunchProtecting(false, "MSG_STOP_PROTECTION")` |
| 6 | `managers/RoomManager.cpp:262` | `NetworkManager::instance().isLaunchProtecting()` | 跨线程读 | `handleWar3ProcessExited` | 直接读 `isLaunchProtecting()`（原子读，彻底消除跨线程数据竞争） |
| 7 | `managers/RoomManager.cpp:317` | `NetworkManager::instance().resetLaunchProtection()` | 间接写 | 非启动期进程退出 | 保留调用（内部走 `resetLaunchingState` → `RoomManager::setLaunchProtecting(false)`） |
| 8 | `managers/IpcManager.h:54` | `setProtectionStatus(bool)` | 声明 | 共享内存同步 | 仅作单向同步接口（由 `RoomManager::setLaunchProtecting` 调用，不自持副本） |
| 9 | `managers/IpcManager.h:69` | `m_isLaunchProtecting` | 声明 | IPC 副本 | **删除** |
| 10 | `managers/IpcManager.cpp:342-343` | `m_pSharedData->isProtecting = m_isLaunchProtecting; if (m_isLaunchProtecting)` | 读 + SHM 写 | `updateGlobalConfigToSharedMemory` | `const bool protecting = RoomManager::instance().isLaunchProtecting(); m_pSharedData->isProtecting = protecting; if (protecting) ...` |
| 11 | `managers/IpcManager.cpp:426, 434` | `m_isLaunchProtecting = true; m_pSharedData->isProtecting = true;` | 写（`true`） | `lockLaunchPlayerList` | 删除 `m_isLaunchProtecting = true`；保留写 `m_pSharedData->isProtecting = true` 并调用 `RoomManager::instance().setLaunchProtecting(true, "IpcManager::lockLaunchPlayerList")`（仅当当前非 true 时不重复回写 SHM） |
| 12 | `managers/IpcManager.cpp:530-538` | `setProtectionStatus(bool)` | 写 | 退出 / 过期 | 删除 `m_isLaunchProtecting = protect`；只维护 `m_lockedPlayerList`（`!protect` 时清空）与 `m_pSharedData->isProtecting = protect` |

---

## 二、D3b：`m_isCreateProcessing` 与 `m_hostCreateValidationPending/Passed` 拆分为两个正交小状态

> **新设计（R1 返工：严格保持两个正交维度、各自唯一写者）**：
> - **`RoomManager::CreateSubState { Idle = 0, Editing = 1, Submitting = 2 }`**（`Q_ENUM`）：仅替代 `m_isCreateProcessing`（+ `Editing`），由主线程 `RoomManager` 独占写入；`isCreateProcessing() == (createSubState() == CreateSubState::Submitting)`，具名谓词 `isCreateActive() == (isCreating() || isCreateProcessing())`。移除 `isCreateProcessing` 的 `WRITE` 权限与 `setIsCreateProcessing`，QML 改调 `beginCreateEdit` / `beginCreateSubmitting` / `completeCreateFlow` / `abortCreateFlow`（仅操作 `CreateSubState`，绝不触碰校验态）。
> - **`NetworkManager::HostCreateValidation { None = 0, Pending = 1, Passed = 2 }`**（`NetworkManager` 私有枚举）：仅替代 `m_hostCreateValidationPending`（`== Pending`）与 `m_hostCreateValidationPassed`（`== Passed`），消除两者同为 `true` 的非法组合；仅由 `NetworkManager`（`networkThread`）独占写入，绝不触碰 `RoomManager::CreateSubState`。

### 2.1 `RoomManager` C++ 读写点

| # | 文件:行（`e12d892`） | 原符号 | 读/写 | 所在流程 | 改后形式 |
|---:|---|---|---|---|---|
| 1 | `managers/RoomManager.h:194` | `Q_PROPERTY(bool isCreateProcessing ... WRITE setIsCreateProcessing ...)` | 声明 | UI 属性 | 移除 `WRITE`；新增 `createSubState`、`isCreateActive` 只读属性 |
| 2 | `managers/RoomManager.h:310` | `isCreateProcessing()` | 读 | 状态查询 | 返回 `createSubState() == CreateSubState::Submitting` |
| 3 | `managers/RoomManager.h:400` | `Q_INVOKABLE void setIsCreateProcessing(...)` | 声明 | QML 写入口 | **删除 QML 写入口**，改为 `beginCreateEdit` / `beginCreateSubmitting` / `completeCreateFlow` / `abortCreateFlow` |
| 4 | `managers/RoomManager.h:554` | `bool m_isCreateProcessing` | 声明 | 状态成员 | 替换为 `CreateSubState m_createSubState = CreateSubState::Idle;`（由 `m_stateLock` 保护跨线程读） |
| 5 | `managers/RoomManager.cpp:436, 505` | `m_isCreateProcessing = false` + emit | 写 | `cleanup` | 重置 `m_createSubState = preserveCreateDialog ? Editing : Idle` 并 emit 变更信号 |
| 6 | `managers/RoomManager.cpp:670` | `isCreating() \|\| m_isCreateProcessing` | 读 | `requestPreJoin` | `isCreateActive()` |
| 7 | `managers/RoomManager.cpp:2349-2362` | `setIsCreateProcessing` 实现 | 读写 | 状态变更 | 替换为 `setCreateSubStateLocked` + 受校验动作方法 |
| 8 | `managers/RoomManager.cpp:2583-2585` | `transition(Creating -> Lobby)` 清 `m_isCreateProcessing` | 读写 | 取消建房 | `Creating -> Lobby` 调 `completeCreateFlow`；`!= Creating -> Creating` 调 `beginCreateEdit` |
| 9 | `managers/RoomManager.cpp:3259` | `sendCreateRoomCommand()` 置 `true` | 写 | 建房发送 | 调用 `beginCreateSubmitting("Send Create Room Command")` |

### 2.2 `AiControlManager.cpp` 读点

| # | 文件:行（`e12d892`） | 原表达式 | 读/写 | 所在流程 | 改后形式 |
|---:|---|---|---|---|---|
| 10 | `managers/AiControlManager.cpp:1451` | `rm.isCreating() \|\| rm.isCreateProcessing()` | 读 | `room` 命令 `creating=` | `rm.isCreateActive()`（输出语义 100% 不变） |
| 11 | `managers/AiControlManager.cpp:1544` | `rm.isCreating() \|\| rm.isCreateProcessing()` | 读 | `leave`/`unhost` 命令 | `rm.isCreateActive()` |

### 2.3 `NetworkManager` 主机建房校验读写点（`HostCreateValidation`，仅 `networkThread` 写）

| # | 文件:行（`e12d892`） | 原符号 | 读/写 | 所在流程 | 改后形式 |
|---:|---|---|---|---|---|
| 12 | `managers/NetworkManager.h:498-499` | `m_hostCreateValidationPending`, `m_hostCreateValidationPassed` | 声明 | 建房校验 | 替换为私有 `HostCreateValidation m_hostCreateValidation = HostCreateValidation::None;` |
| 13 | `managers/NetworkManager.cpp:2153-2155` | `Pending = true; Passed = false;` | 写 | 发送 `/host` | `m_hostCreateValidation = HostCreateValidation::Pending;` |
| 14 | `managers/NetworkManager.cpp:5155-5157` | `Pending = false; Passed = false;` | 写 | `rollbackMismatchedRoomCreation` | `m_hostCreateValidation = HostCreateValidation::None;` |
| 15 | `managers/NetworkManager.cpp:5164, 5172` | 读 `Passed` / 写 `Passed = false` | 读写 | `dispatchValidatedHostEnterRoom` | 判 `!= Passed`，消费后置 `HostCreateValidation::None`（不触碰 `isCreateProcessing`） |
| 16 | `managers/NetworkManager.cpp:5215` | `m_hostCreateValidationPending \|\| isCreating()` | 读 | `MSG_HOST_CREATED_GAME` | `m_hostCreateValidation == HostCreateValidation::Pending \|\| isCreating()` |
| 17 | `managers/NetworkManager.cpp:5343, 5358` | 读 `m_hostCreateValidationPending` | 读 | `MSG_HOST_CREATED_GAME` 校验 | `m_hostCreateValidation == HostCreateValidation::Pending` |
| 18 | `managers/NetworkManager.cpp:5377, 5380-5381` | `Pending = false; Passed = !empty;` | 写 | `MSG_HOST_CREATED_GAME` 通过 | `m_hostCreateValidation = m_validatedHostRoomName.isEmpty() ? None : Passed;` |
| 19 | `managers/NetworkManager.cpp:5398-5402` | 10s 超时读/清 `Passed` | 读写 | 校验超时 | `if (token 匹配 && m_hostCreateValidation == Passed) m_hostCreateValidation = None;` |
| 20 | `managers/NetworkManager.cpp:5545-5547` | `Pending = false; Passed = false;` | 写 | `MSG_HOST_UNHOST_GAME` | `m_hostCreateValidation = HostCreateValidation::None;` |
| 21 | `managers/NetworkManager.cpp:6082, 6086-6088` | 读/清 `Pending` / `Passed` | 读写 | `handleErrorResponse` (`cmd=/host`) | `if (m_hostCreateValidation == Pending && ...) m_hostCreateValidation = None;` |
| 22 | `managers/NetworkManager.cpp:6521-6522` | 读 `Passed` / `Pending` | 读 | `ENTER_ROOM` 门禁 | 判 `!= Passed` / `!= Pending` |

### 2.4 QML 全部 25 处引用（`components/RoomComponent.qml`）

| # | 行号（`e12d892`） | 原表达式 | 读/写 | 所在流程 | 改后形式 |
|---:|---|---|---|---|---|
| 1 | `1196` | `RoomManager.isCreateProcessing` | 读（日志） | `exitRoomAction` | `RoomManager.isCreateProcessing`（只读） |
| 2 | `1209` | `RoomManager.isCreateProcessing \|\| RoomManager.isCreating` | 读 | `exitRoomAction` | `RoomManager.isCreateActive` |
| 3 | `1349` | `RoomManager.isCreateProcessing` | 读 | `finishEnteringRoom` | `RoomManager.isCreateProcessing`（只读） |
| 4 | `1353` | `RoomManager.isCreateProcessing = false` | **写** | `finishEnteringRoom` | `RoomManager.completeCreateFlow("QML::finishEnteringRoom")` |
| 5 | `1494` | `RoomManager.isCreateProcessing = true` | **写** | 聊天 `/host` | `RoomManager.beginCreateSubmitting("QML::lobbyHostCmd")` |
| 6 | `1852` | `RoomManager.isCreateProcessing \|\| RoomManager.isCreating \|\| RoomManager.isJoining` | 读 | `onSlotUpdated` | `RoomManager.isCreateActive \|\| RoomManager.isJoining` |
| 7 | `1864` | `RoomManager.isCreating \|\| RoomManager.isCreateProcessing` | 读 | `onPlayerStatsUpdated` | `RoomManager.isCreateActive` |
| 8 | `1951` | `RoomManager.isCreateProcessing = false` | **写** | 断网（War3 退出保留窗） | `RoomManager.abortCreateFlow("QML::networkDisconnectKeepModal")` |
| 9 | `1955` | `if (RoomManager.isCreateProcessing)` | 读 | 断网 | `if (RoomManager.isCreateProcessing)`（只读） |
| 10 | `1957` | `RoomManager.isCreateProcessing = false` | **写** | 断网 | `RoomManager.abortCreateFlow("QML::networkDisconnect")` |
| 11 | `1984` | `RoomManager.isCreateProcessing = true` | **写** | `onCreateRoomCommandSent` | `RoomManager.beginCreateSubmitting("QML::onCreateRoomCommandSent")` |
| 12 | `1990` | `RoomManager.isCreateProcessing = false` | **写** | `onRoomCreatedSuccessfully` | `RoomManager.completeCreateFlow("QML::onRoomCreatedSuccessfully")` |
| 13 | `2044` | `RoomManager.isCreateProcessing = false` | **写** | `onRoomCreatedFailed` | `RoomManager.abortCreateFlow("QML::onRoomCreatedFailed")` |
| 14 | `2166` | `RoomManager.isCreateProcessing = true` | **写** | `onHostCommandReceived` | `RoomManager.beginCreateSubmitting("QML::onHostCommandReceived")` |
| 15 | `2193` | `if (RoomManager.isCreateProcessing \|\| ...)` | 读 | `onShowMessage` | `if (RoomManager.isCreateProcessing \|\| ...)`（只读） |
| 16 | `2197` | `RoomManager.isCreateProcessing = false` | **写** | `onShowMessage` | `RoomManager.abortCreateFlow("QML::onShowMessageError")` |
| 17 | `2361` | `RoomManager.isCreateProcessing = false` | **写** | 版本切换失败 | `RoomManager.abortCreateFlow("QML::versionSwitchFailed")` |
| 18 | `2535` | `RoomManager.isCreateProcessing = false` | **写** | 地图缺失取消 | `RoomManager.abortCreateFlow("QML::mapMissingCancel")` |
| 19 | `7622` | `if (RoomManager.isCreateProcessing)` | 读 | `createRoomView.close` | `if (RoomManager.isCreateProcessing)`（只读） |
| 20 | `7675` | `enabled: !RoomManager.isCreateProcessing` | 读（绑定） | 弹窗遮罩 | 不变（只读） |
| 21 | `8329` | `RoomManager.isCreateProcessing ? ...` | 读（绑定） | 确认按钮文案 | 不变（只读） |
| 22 | `8334` | `enabled: !RoomManager.isCreateProcessing && ...` | 读（绑定） | 确认按钮启用 | 不变（只读） |
| 23 | `8343` | `if (RoomManager.isCreateProcessing)` | 读 | 10s 安全超时 | 不变（只读） |
| 24 | `8345` | `RoomManager.isCreateProcessing = false` | **写** | 10s 安全超时 | `RoomManager.abortCreateFlow("QML::safetyTimeout")` |
| 25 | `8361-8362` | `onIsCreateProcessingChanged` / 读 `isCreateProcessing` | 信号+读 | 启停 `safetyTimeoutTimer` | 不变（只读信号） |

---

## 三、D3c：`m_launchState` 折叠为 `LaunchSubState` + 正交 `m_lastTransitionError` 替代 `m_isLaunchFailed`

> **新设计（R2 返工：失败与启动子状态正交）**：
> - `enum class LaunchSubState { Idle = 0, Launching, ReplacingSlot, HandedOver, PendingDisconnect };` 仅折叠原 `RoomLaunchState`（4 bool），**不含 `Failed`**，由 `m_stateLock` 保护（修复 `NetworkManager` 跨线程无锁读竞争）。
> - `m_isLaunchFailed` 替换为正交字段 `QString m_lastTransitionError;`（`m_stateLock` 保护）：`isLaunchFailed()` 等价于 `!m_lastTransitionError.isEmpty()`（`setIsLaunchFailed(true, src)` 若 `src` 为空则填 `"Launch Failed"`）。置失败**绝不覆盖** `m_launchSubState`（保留 `Launching` / `PendingDisconnect` / `HandedOver` / `ReplacingSlot`）。
> - `RoomManager::transition(...)` 与 `setIsLaunching(false, ...)` 新增显式枚举 `LaunchRevertPolicy { ResetAll, KeepReplaceProtection }`，消除 `source.contains("Revert To InRoom")` 字符串判断；`NetworkManager.cpp:5910` 显式传 `KeepReplaceProtection`（日志文本保持 `"NetworkManager Revert To InRoom (GAME_STATE_INROOM)"`）。

### 3.1 `m_launchState` 与 `"Revert To InRoom"` 读写点

| # | 文件:行（`e12d892`） | 原调用 / 符号 | 读/写 | 所在流程 | 改后形式 |
|---:|---|---|---|---|---|
| 1 | `managers/RoomManager.h:106-171, 563` | `struct RoomLaunchState`（4 bool）+ `m_launchState` | 声明 | 启动子状态 | 替换为 `LaunchSubState m_launchSubState` + `m_lastTransitionError` + 显式 `LaunchRevertPolicy` |
| 2 | `managers/RoomManager.h:307, 314-323` | `hasGameConnection()` / `isLaunching()` / `isReplacingSlot()` / `isLaunchFailed()` | 读（谓词） | 全局查询 | 全部在 `m_stateLock` 下由 `m_launchSubState` 与 `m_phase` 推出（真值表见 `DESIGN.md`） |
| 3 | `managers/RoomManager.cpp:386, 402-404` | `m_launchState.hasGameConnection()` / `reset()` | 读写 | `cleanup` | 读 `hasGameConnection()`，清理时 `m_launchSubState = Idle` |
| 4 | `managers/RoomManager.cpp:1606, 1608` | `m_launchState.virtualDisconnected()` | 读写 | vSocket 断开 | `handleLaunchVirtualDisconnected()`：`HandedOver`/`ReplacingSlot` 吸收；`Launching` → `PendingDisconnect` 并吸收；其余返回 `true` |
| 5 | `managers/RoomManager.cpp:1626, 1629` | `hasGameConnection()` / `virtualDisconnected()` | 读写 | vSocket 错误 | 同上（顺带移除 `:1633` 不可达分支） |
| 6 | `managers/RoomManager.cpp:1690` | `m_launchState.reset()` | 写 | `onNetworkDisconnected` | `m_launchSubState = Idle` |
| 7 | `managers/RoomManager.cpp:2552, 2560, 2567-2570, 2576` | `begin()` / `finishLaunch()` / `fail(source.contains("Revert To InRoom"))` / `reset()` | 写 | `transition` | 按 `LaunchRevertPolicy` 参数显式分支，**0 处字符串匹配** |
| 8 | `managers/RoomManager.cpp:2685-2686, 2707-2708` | `begin()` / `fail(src.contains("Revert To InRoom"))` | 写 | `setIsLaunching` | 按 `LaunchRevertPolicy` 参数显式分支，**0 处字符串匹配** |
| 9 | `managers/RoomManager.cpp:2733, 2751-2755, 2769, 2788` | `beginReplace()` / `confirmHandover()` / `finishLaunch()` / `hasGameConnection()` | 读写 | 替换/接管/过期 | 统一状态迁移：`ReplacingSlot` / `HandedOver` / `Idle` |
| 10 | `managers/NetworkManager.cpp:5886-5888` | `transition(InRoom, "NetworkManager Revert To InRoom (GAME_STATE_INROOM)")` | 写 | `GAME_STATE_INROOM` 回退 | 显式传 `RoomManager::LaunchRevertPolicy::KeepReplaceProtection` |

### 3.2 `m_isLaunchFailed` 全部读写点（C++ 与 QML）

| # | 文件:行（`e12d892`） | 原符号 | 读/写 | 所在流程 | 改后形式 |
|---:|---|---|---|---|---|
| 11 | `managers/RoomManager.h:191, 323, 404, 447, 559` | `m_isLaunchFailed` / `isLaunchFailed` / `setIsLaunchFailed` | 声明 | UI 属性 | 移除 `m_isLaunchFailed` 独立 bool；`isLaunchFailed()` 返回 `m_launchSubState == LaunchSubState::Failed`（`setIsLaunchFailed` 保留内部/QML 兼容转发到子状态，记录 `m_lastTransitionError`） |
| 12 | `managers/RoomManager.cpp:284, 439, 521, 2415-2430, 2553, 2647, 2687` | `setIsLaunchFailed(...)` / 清零 | 读写 | 进程退出 / 清理 / 新启动 / 失败通知 | 统一通过 `m_launchSubState` 迁移并按差值 emit `isLaunchFailedChanged` |
| 13 | `functions/MainUIFunction.cpp:134, 238` | `setIsLaunchFailed(false/true, ...)` | 写 | 启动开始 / 启动失败 | 调用 `setIsLaunchFailed`（写入 `LaunchSubState::Failed` + `m_lastTransitionError`） |
| 14 | `managers/NetworkManager.cpp:1480, 2636` | `isLaunchFailed()` / `setIsLaunchFailed(true, ...)` | 读写 | 进程退出留房重开 / IPC 错误 | 语义不变，由 `LaunchSubState::Failed` 统一驱动 |
| 15 | `components/RoomComponent.qml:1317, 1319, 2599, 4940, 4971, 4996, 5028, 5047, 5067` | `RoomManager.isLaunchFailed` | 读（8 处）+ 写（1 处 `:1319`） | 重试启动 / 按钮文案与红框样式 | `:1319` 改为 `RoomManager.clearLaunchFailed("QML::handleReadyAction::retry")`（或 `requestStartLaunch` 自动清），其余 8 处只读绑定不变 |
