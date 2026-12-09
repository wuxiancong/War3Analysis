# Batch 3b（RF-12 余下 5 项）：全量读写点、组合表与正交性分析（STATE-MAP）

- **基线**：`War3Launcher main@2b35853`
- **原则**：每组先列全量读写点（含 QML 与线程）→ 推导出实际运行时组合表 → 判定互斥 / 正交 → 给出逐写入点“新值 ← 旧值”映射。**只合并互斥标志，正交标志独立存放。**

---

## 一、E1：`MainUIFunction::m_deferLaunchErrors` → RAII Scope Guard

### 1.1 全部读写点（全部在 MainThread）
| 文件:行（`2b35853`） | 符号 | 读/写 | 函数 | 说明 |
|---|---|---|---|---|
| `functions/MainUIFunction.h:139, 143-144` | `m_deferLaunchErrors`, `m_deferredErrorMsg`, `m_deferredErrorCode` | 声明 | `MainUIFunction` | 暂存精确注入失败期间的启动错误 |
| `functions/MainUIFunction.cpp:213-217` | `m_deferLaunchErrors`, `m_deferredErrorMsg`, `m_deferredErrorCode` | 读/写 | `reportLaunchError` | 若 `m_deferLaunchErrors` 为真，仅暂存首条错误并 `return` |
| `functions/MainUIFunction.cpp:481-483` | `m_deferLaunchErrors=true`, clear msg/code | 写 | `continueLaunchGame2` | 进入精确注入前打开暂存 |
| `functions/MainUIFunction.cpp:484` | `launchGameWithPreciseInjection(gamePath)` | 间接读 | `continueLaunchGame2` | 481–485 之间**无提前 `return`**（但内部 `:886` 调 `processEvents()`，存在重入风险） |
| `functions/MainUIFunction.cpp:485-489` | `m_deferLaunchErrors=false`, 取出并清空 msg/code | 读写 | `continueLaunchGame2` | 退出精确注入后关闭暂存并取出首条错误 |

### 1.2 组合表与结论
| `m_deferLaunchErrors` | `!m_deferredErrorMsg.isEmpty()` | 可达 | 含义 |
|---|---|---|---|
| `false` | `false` | 是 | 空闲 |
| `true` | `false` | 是 | 精确注入中，尚未报错 |
| `true` | `true` | 是 | 精确注入中，已暂存首条错误 |
| `false` | `true` | 否 | `:485-489` 同线程同步清空 |

- **结论**：使用局部 RAII 类 `LaunchErrorDeferScope` 接管 `:481-489`（构造保存原值并置 `true` + 清空暂存，析构无条件恢复原值并清空暂存，提供 `take(msg, code)` 显式取出）。原 481–485 无提前 `return`，完全保持旧行为并补齐异常安全与嵌套重入安全。

---

## 二、E2：`ClientManager::m_isRegistering` 与 `AuthState`

### 2.1 全部读写点（全部在 MainThread；QML 与外部 C++ 均 0 引用）
| 文件:行（`2b35853`） | 符号 | 读/写 | 函数 | 说明 |
|---|---|---|---|---|
| `managers/ClientManager.h:101, 166, 181-182` | `registerResult`, `m_isRegistering`, `AuthState`, `m_authState` | 声明 | `ClientManager` | `AuthState { Disconnected, AwaitInfo, AwaitCheck, AwaitAccount, AwaitProof, Authenticated }` |
| `managers/ClientManager.cpp:71, 386, 430` | `m_authState` | 读 | 定时器/`setAutoRefresh`/`requestGameList` | 判断 `Authenticated` |
| `managers/ClientManager.cpp:97` | `m_isRegistering` | 读 | `advancedSettingsChanged` lambda | `if (m_isRegistering \|\| ...) return;` |
| `managers/ClientManager.cpp:190, 202` | `m_authState=Disconnected`, `m_isRegistering=false` | 写 | `login` | 登录入口 |
| `managers/ClientManager.cpp:279` | `m_isRegistering=true` | 写 | `registerAccount` | 注册入口 |
| `managers/ClientManager.cpp:526, 537` | `m_authState=AwaitInfo`, 读 `m_isRegistering` | 读写 | `onConnected` | 版本非法时 `if (m_isRegistering) emit registerResult(false, ...)` |
| `managers/ClientManager.cpp:577` | `m_authState=Disconnected` | 写 | `onDisconnected` | **不清 `m_isRegistering`** |
| `managers/ClientManager.cpp:1548, 1586` | `m_authState` (`AwaitInfo -> AwaitCheck`) | 读写 | `handleAuthInfo` | 登录/注册共用 |
| `managers/ClientManager.cpp:1592, 1604, 1609` | `m_authState` (`AwaitCheck -> AwaitAccount`), 读 `m_isRegistering` | 读写 | `handleAuthCheck` | `!m_isRegistering` 才预拉 BNFTP |
| `managers/ClientManager.cpp:1615, 1626, 1630` | 读 `m_authState==AwaitAccount && m_isRegistering`, emit `registerResult` | 读/发射 | `handleAccountCreate` | `0x52` 注册回包（不改状态、不断开） |
| `managers/ClientManager.cpp:1636, 1683` | 读 `m_authState==AwaitAccount && !m_isRegistering`, `m_authState=AwaitProof` | 读写 | `handleAccountLogon` | `0x53` 登录回包 |
| `managers/ClientManager.cpp:1689, 1700, 1710` | `m_authState` (`AwaitProof -> Authenticated`) | 读写 | `handleLogonProof` | `0x54` 证明回包 |
| `managers/ClientManager.cpp:1756, 1762` | `m_authState=Disconnected`, 读 `m_isRegistering` | 读写 | `failAuthentication` | `if (m_isRegistering) emit registerResult(false, msg)`，**不清 `m_isRegistering`** |
| `managers/ClientManager.cpp:1769` | 读 `m_isRegistering` | 读 | `beginAccountAuthentication` | 真发 `0x52`，假发 `0x53` |

### 2.2 组合表 `(m_authState, m_isRegistering)` 与正交结论
| `m_authState` | `m_isRegistering = false` | `m_isRegistering = true` |
|---|---|---|
| `Disconnected` | **可达**（初始/登录断开） | **可达**（`registerAccount` 发起前、注册断开/失败后） |
| `AwaitInfo` | **可达**（登录等 `0x50`） | **可达**（注册等 `0x50`） |
| `AwaitCheck` | **可达**（登录等 `0x51`） | **可达**（注册等 `0x51`） |
| `AwaitAccount` | **可达**（登录等 `0x53`） | **可达**（注册等 `0x52` 及回包后） |
| `AwaitProof` | **可达**（登录等 `0x54`） | 不可达 |
| `Authenticated` | **可达**（已登录） | 不可达 |

- **结论**：**部分正交（4 个共享握手态同时可达）**，不能硬塞进 `AuthState::AwaitRegister`。改用独立枚举 `enum class AuthFlow { Login = 0, Register = 1 };`（`AuthFlow m_authFlow = AuthFlow::Login;`）与 `AuthState` 正交并存。
- **逐写入点映射**：
  - `login()` (`:202`)：`m_isRegistering = false` → `m_authFlow = AuthFlow::Login;`
  - `registerAccount()` (`:279`)：`m_isRegistering = true` → `m_authFlow = AuthFlow::Register;`
  - 其余所有读点 `m_isRegistering` → `m_authFlow == AuthFlow::Register`；`registerResult` 发射点（`:537, :1626, :1630, :1762`）时机与次数 100% 不变。

---

## 三、E3：`NetworkManager` 切服 3 标志 + 伴随数据 → `ServerSwitchState`

### 3.1 全部读写点（全部在 `networkThread`；外部经 `QueuedConnection` 投递）
| 文件:行（`2b35853`） | 符号 | 读/写 | 函数 | 说明 |
|---|---|---|---|---|
| `managers/NetworkManager.h:534-542` | `m_isBotSwitching`, `m_hasPendingBotSwitch`, `m_isPendingCustom`, `m_pendingCustomIp/Port`, `m_pendingServerName/DisplayName`, `m_roomServerSwitchPending`, `m_roomServerSwitchTarget` | 声明 | `NetworkManager` | 2 条切服流程的 3 标志 + 6 伴随字段 |
| `managers/NetworkManager.cpp:337,344,357,365,369,439,443,461-462,471,473` | `m_roomServerSwitchPending`, `m_roomServerSwitchTarget` | 读写 | `switchServerForRoom` | 进房自动切服流程（防重入、快速路径、置位、异常防御复位） |
| `managers/NetworkManager.cpp:1517,1529,1532-1533,1536,1539-1540,1545` | `m_hasPendingBotSwitch=false`, `m_isBotSwitching=true`, 读 `m_pending*` | 读写 | `executePendingServerSwitch` | 离房后触发挂起的大厅切服 |
| `managers/NetworkManager.cpp:3270` | `m_roomServerSwitchPending` | 读 | `onTcpConnected` | 进房切服期间抑制“网络已恢复”弹窗 |
| `managers/NetworkManager.cpp:4125-4129,4134` | `m_isBotSwitching=false`, 读 `m_pendingServerDisplayName`, `m_roomServerSwitchPending` | 读写 | `handleRegisterResponse(status==2)` | 大厅切服成功清标志（仅 `!m_roomServerSwitchPending` 时弹切服成功提示） |
| `managers/NetworkManager.cpp:4165-4167,4186-4188` | `m_roomServerSwitchPending=false`, 读 `m_roomServerSwitchTarget` | 读写 | `handleRegisterResponse` | 进房切服成功/失败回调 `roomServerSwitchCompleted` |
| `managers/NetworkManager.cpp:7922-7926,7938-7939,7959-7962,7975-7978` | `m_hasPendingBotSwitch` / `m_isBotSwitching` + `m_pending*` | 写 | `handleChatCommand` (`/bot`, `/bots`) | 房内挂起切服 vs 大厅立即切服 |
| `managers/NetworkManager.cpp:8340-8342` | `m_roomServerSwitchPending=false`, 读 `m_roomServerSwitchTarget` | 读写 | `onRegistrationTimeout` | 15s 注册超时结束进房切服 |
| `managers/NetworkManager.cpp:8358` | `m_hasPendingBotSwitch` | 读 | `onRoomStateChangedForPendingSwitch` | 离房后触发 `executePendingServerSwitch()` |

### 3.2 组合表与正交结论
两条流程（大厅 `/bots` 切服 vs 进房 `switchServerForRoom`）**可以同时重叠**（`:4134` 明确在 `m_isBotSwitching == true` 时再判 `!m_roomServerSwitchPending`；且 `m_hasPendingBotSwitch` 在离房前可与 `m_roomServerSwitchPending` 并存）：

| `m_isBotSwitching` | `m_hasPendingBotSwitch` | `m_roomServerSwitchPending` | 可达 | 场景 |
|---|---|---|---|---|
| `F` | `F` | `F` | 是 | 空闲 |
| `T` | `F` | `F` | 是 | 大厅 `/bots` 切服进行中 |
| `F` | `T` | `F` | 是 | 房内 `/bots` 挂起待离房执行 |
| `F` | `F` | `T` | 是 | 进房 `switchServerForRoom` 进行中 |
| `T` | `F` | `T` | 是 | 大厅切服未完（或卡住）时点击跨服房间（`:4134` 已显式处理） |
| `F` | `T` | `T` | 是 | 挂起 `/bots` + 进房切服同时存在 |
| `T` | `T` | `F` / `T` | 仅异常卡住时 | 旧代码 `m_isBotSwitching` 仅在 `status==2` 清，遇快速路径/失败/超时未清 |

- **结论**：拆为**两个正交小状态**（均在 `networkThread` 独占写，附加原子镜像供 `probe` 无锁读）：
  1. `BotSwitchState { Idle = 0, PendingAfterRoom = 1, Switching = 2 }` + `PendingBotSwitch` 伴随结构（进入 `Idle` 时同步 `clear()`，消除空闲残留）；
  2. `RoomServerSwitchState { Idle = 0, Pending = 1 }` + `m_roomServerSwitchTarget`（返回 `Idle` 时同步 `clear()`，消除空闲残留）。
- **逐写入点映射**：
  - `handleChatCommand`（房内 `/bots`）→ `BotSwitchState::PendingAfterRoom` + 填 `m_pendingBotSwitch`（`RoomServerSwitchState` 不变）；
  - `handleChatCommand`（大厅 `/bots`）→ `BotSwitchState::Switching` + `displayName`（`RoomServerSwitchState` 不变）；
  - `executePendingServerSwitch` → 取出 `PendingBotSwitch` 副本，置 `BotSwitchState::Switching`（仅保留 `displayName`）；
  - `handleRegisterResponse(status==2)` → 若 `BotSwitchState::Switching`，取 `displayName` 后复位 `BotSwitchState::Idle` + `clear()`；若 `RoomServerSwitchState::Pending`，取 `target` 后复位 `RoomServerSwitchState::Idle` + `clear()`；
  - `handleRegisterResponse(status!=2)` / `onRegistrationTimeout` → 复位 `RoomServerSwitchState::Idle` + `clear()`（与旧代码一致；旧代码不在这两处清 `m_isBotSwitching` 的现象记入 `DESIGN.md`，同时在 `setupServer`/`handleCustomServer` 同服快速路径也保持语义透明）。

---

## 四、E4：`RoomManager::m_isGameRunning` + `m_isWar3Exiting` → `War3ProcessState`

### 4.1 全部读写点（C++ + QML 共 38 处）
- **C++ `m_isGameRunning`（11 处）**：`RoomManager.h:126,293,378,420,546`；`RoomManager.cpp:120`(W false)、`:142`(W true)、`:147`(R)、`:150`(W)、`:264`(W false)、`:461`(W false)、`:1021`(R)、`:2658-2671`(setter)；`MainUIFunction.cpp:411`(W true)；`AiControlManager.cpp:2859`(R)；`NetworkManager.cpp:6438,11922`(跨线程 `networkThread` R！)。
- **QML `isGameRunning`（23 处）**：
  - 读（12 处）：`main.qml:114`；`RoomComponent.qml:1213, 2491, 2564, 2614, 4949, 5007, 5023, 5037, 5064, 5101, 5125`；
  - 写（11 处，**全部收口为 `Q_INVOKABLE` `markWar3Running`/`markWar3Stopped`**）：`RoomComponent.qml:763, 1140, 1230, 2132, 2139, 2559, 2600, 2602, 2606, 2642, 2653`。
- **C++ & QML `m_isWar3Exiting`（12 处）**：`RoomManager.h:114,294,342-343,416,547`；`RoomManager.cpp:173`(`endWar3Exit`)、`:300`(`beginWar3Exit`)、`:336-388`(定义与 `singleShot(0)`)、`:441`(R `preserveCreateDialog`)；`ClientManager.cpp:602`(`beginWar3Exit`)；`GameMonitor.cpp:268`(`monitorThread` 排队 `beginWar3Exit`)；`RoomComponent.qml:1368, 1948`(R)。

### 4.2 组合表 `(m_isGameRunning, m_isWar3Exiting)` 与结论
| `m_isGameRunning` | `m_isWar3Exiting` | 可达性 | 含义 |
|---|---|---|---|
| `false` | `false` | **正常可达** | `Stopped` |
| `true` | `false` | **正常可达** | `Running`（与 `RoomPhase::Launching` / `LaunchSubState` 正交共存） |
| `false` | `true` | **正常可达** | `Exiting`（退出清理 / 战网重登保模态框窗口） |
| `true` | `true` | 仅 2 处意外竞态（bnet 先断于 `gameStateChanged` / 重登前重拉 War3） | 语义矛盾，不应存在 |

- **结论**：**互斥，合并为 `enum class War3ProcessState { Stopped = 0, Running = 1, Exiting = 2 };`**（由 `m_stateLock` 保护，顺带修复 `NetworkManager.cpp:6438,11922` 跨线程无锁读）；**不加入 `Launching`**（避免与 `RoomPhase::Launching` / `LaunchSubState` 重复）。
- **关键防回归不变式**：
  1. `markWar3Stopped` / `setIsGameRunning(false)` **仅做 `Running → Stopped`**，绝不把 `Exiting` 覆盖成 `Stopped`（防止 `RoomComponent.qml:2602` 在同一次 `gameStateChanged(false)` 发射中抹掉刚置位的 `Exiting`）；
  2. `cleanup()` **仅做 `Running → Stopped`**（保留 `Exiting`，并在确实 `Running → Stopped` 时补发 `isGameRunningChanged(false)`）；
  3. `beginWar3Exit()` 保留 `ClientManager::isConnected()` 时的 `QTimer::singleShot(0)`（保证同事件循环里已排队的 `onNetworkDisconnected` / `setIsNetworkConnected(false)` 仍能读到 `Exiting`）。

---

## 五、E5：`AiControlManager` 自动化流程守卫

### 5.1 `(m_state, m_running)` 组合表与结论
| `m_state` | `m_running == false` | `m_running == true` | 结论 |
|---|---|---|---|
| `Idle` | 稳态 | 仅 `startAutomation` `:2481-2492` 瞬态 | `startAutomation` 先切 `WaitingReady` 再发信号，消除瞬态 |
| `WaitingReady`..`SwitchingServer`（9 态） | 不可达 | 稳态 | 等价 `isActiveState(m_state)` |
| `Completed`, `Failed`, `Stopped`（3 终态） | 稳态 | 仅 `fail`/`finishSuccess` 1 行瞬态 | 终态恒为 `false` |

- **结论**：`isRunning()` 可无损推导为 `isActiveState(m_state)`（删除独立 `bool m_running`，`setState()` 在活跃态翻转时自动发射 `runningChanged(bool)`）。

### 5.2 6 个守卫布尔值对照表与结论
| 原成员 | 置 true 点 | 复位 false 点 | 结论与新位置 |
|---|---|---|---|
| `m_waitingPathScan` | `:2976`（紧邻 `setState(EnsuringGamePath)`） | `:2473, :2970, :3018, :3036`（全为离开 `EnsuringGamePath`） | **与 `m_state == EnsuringGamePath` 完全冗余，直接删除** |
| `m_holdInRoomOnce` + `m_autoStartGame` | `:1367` (`start hold`), `:1441` (`host`) / `:2112` (`loadConfig`) | `:1375` (`start`), `:1429` (`startgame`) | **合并为 `RunPolicy { autoStartGame, holdInRoomOnce }`**，消费点与清除时机 100% 不变 |
| `m_startHandled` | `:3967, :3984` | `:2470` (`startAutomation`), `:2542` (`stepStartGame`) | 迁入 `StepGuards::startHandled`（`resetAll()` / `stepStartGame` 复位） |
| `m_roomReadyHandled` | `:3716` | `:2467, :2529, :3689, :3735` | 迁入 `StepGuards::roomReadyHandled`（`resetAll()` / `resetRoomCycle()` 复位） |
| `m_uiPreparedHandled` | `:3758` | `:2471, :2530, :2754, :3736` | 迁入 `StepGuards::uiPreparedHandled`（`resetAll()` / `resetRoomCycle()` / 进入 `PreparingUi` 复位） |
| `m_lobbyCommandHandled` | `:3775, :3845` | `:2472, :2531, :3737, :3809` | 迁入 `StepGuards::lobbyCommandHandled`（`resetAll()` / `resetRoomCycle()` / `requestLobbyChatCommand` 复位） |
