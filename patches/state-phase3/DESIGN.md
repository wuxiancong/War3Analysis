# 状态管理重构 · 阶段 3 设计文档（Launcher `RoomPhase` 状态机 + 阶段 1/2 遗留）

- **作者模型**: Gemini (Antigravity)
- **基线版本**:
  - `War3Launcher`: `8bc82ae`（分支 `axe-jungle-double-pull-hold`；不触碰工作区中不属于本任务的未提交改动）
  - `War3Bot`: `2d3bc40`（分支 `state-phase2`）
- **日期**: 2026-12-07

---

## 1. 全量清点：`RoomManager` 布尔状态与写入点

### 1.1 19 个布尔状态清点表（18 个房间/UI `Q_PROPERTY(bool)` + `statsLoading`）

| 属性名 | 类别 | C++ 写入点（文件:行） | QML 写入点（`components/RoomComponent.qml`:行） |
|---|---|---|---|
| `isCreating` | **房间阶段** | `RoomManager.cpp:438,2556`; `AiControlManager.cpp:3778` | `:1377, 2066, 4455, 7635`（4 处） |
| `isJoining` | **房间阶段** | `RoomManager.cpp:439,658,2569` | `:1354, 1382`（2 处） |
| `isInRoom` | **房间阶段** | `RoomManager.cpp:440,656,2593`; `NetworkManager.cpp:5863`; `AiControlManager.cpp:2733` | `:1380`（1 处） |
| `isLaunching` | **房间阶段** | `RoomManager.cpp:117,281,3218,3223`; `NetworkManager.cpp:5871,5878,5889`; `MainUIFunction.cpp:226,420,442`; `AiControlManager.cpp:1446` | `:1280, 1320, 1383, 2138, 2146, 2153, 2161, 2571, 2655, 2666, 5154, 5161`（12 处） |
| `isInGame` | **房间阶段** | `RoomManager.cpp:282,441,2636`; `NetworkManager.cpp:5869,5880,5891,5908` | `:1132, 1229, 1300, 1381, 2512, 2616` + 自动纠偏 `:2226, 2267, 2278`（9 处） |
| `isCreateProcessing` | **正交属性**（建房 RPC 飞行态，离开 `Creating` 自动清零） | `RoomManager.cpp:432,3064` | `:1353, 1387, 1507, 1964, 1970, 1997, 2003, 2057, 2179, 2210, 2374, 2548, 8354`（13 处） |
| `isOnHost` | **正交属性**（当前用户是否为视觉房主） | `RoomManager.cpp:442,657,2666`; `NetworkManager.cpp:5620` | 无直接写 |
| `isGameRunning` | **正交属性**（`war3.exe` 进程是否存活） | `RoomManager.cpp:118,140,148,262,436`; `MainUIFunction.cpp:441` | `:763, 1140, 1230, 2145, 2152, 2572, 2613, 2615, 2620, 2656, 2667`（11 处） |
| `isWar3Exiting` | **正交属性**（`war3.exe` 退出保护窗，只读属性） | `RoomManager.cpp:beginWar3Exit/endWar3Exit` | 无直接写 |
| `isLaunchFailed` | **正交属性**（上次拉起是否失败） | `RoomManager.cpp:283,435`; `MainUIFunction.cpp:135,227`; `NetworkManager.cpp:2639` | `:1319`（1 处） |
| `isReplacingSlot` | **正交属性**（W3GS 槽位替换中，只读属性，位于 `RoomLaunchState`） | `RoomManager.cpp:m_launchState` | 无直接写 |
| `isMapMissing` | **正交属性**（本地地图校验缺失） | `RoomManager.cpp:437,564,568,3332,3345,3356` | `:1384, 2541, 2555`（3 处） |
| `hasMap` | **正交属性**（选中地图本地是否存在） | `RoomManager.cpp:443,457` | 无直接写 |
| `isVersionSwitching` | **正交属性**（`VersionManager` 切版本中） | `RoomManager.cpp:89,95,433`; `MainUIFunction.cpp:95,101` | `:1386, 1990, 1996, 2358, 2363`（5 处） |
| `isNetworkConnected` | **正交属性**（控制连接在线状态，只读） | `RoomManager.cpp` | 无直接写 |
| `isEditingSettings` | **纯 UI 状态**（房间设置弹窗开关） | `RoomManager.cpp:434,2656`; `NetworkManager.cpp:5882,5893,5910` | `:214, 1385, 1709, 2041, 4698, 8430`（6 处） |
| `isChatPopupVisible` | **纯 UI 状态**（聊天弹窗开关） | `RoomManager.cpp:431`; `NetworkManager.cpp:5912` | `:1388`（1 处） |
| `isScorePopupVisible` | **纯 UI 状态**（战绩弹窗开关） | `RoomManager.cpp:430`; `NetworkManager.cpp:5914` | `:1389`（1 处） |
| `statsLoading` | **纯 UI 状态**（战绩 HTTP 加载中，只读） | `RoomManager.cpp` | 无直接写 |

### 1.2 现有代码中的非法 / 矛盾组合

1. **`isInRoom && isCreating`**：`AiControlManager.cpp:3778` 或 QML `:4455` 置 `isCreating = true` 时未校验是否已退房；若 `cleanup(false)` 因 `preserveCreateDialog` 保留 `isCreating = true` 而 `NetworkManager` 随后发来迟到 `GAME_STATE_INROOM`，两者可同时为 `true`。
2. **`isInGame && !isInRoom`**：`RoomComponent.qml:2226/2267/2278` 在选人回调里直接写 `isInGame = true`，而 `RoomManager::cleanup` 若此前已置 `isInRoom = false`，会出现“不在房间但在对局中”。
3. **`isLaunching && isInGame`**：`NetworkManager.cpp:5878-5908` 与 QML `:2138-2153` 分步写 `isLaunching` 和 `isInGame`，任一分支漏清另一位即同时为 `true`。
4. **`isJoining && isInRoom`**：`requestPreJoin` 置 `isJoining = true`，进房后由 QML `finishEnteringRoom()`（`:1354`）异步清 `isJoining = false`，在此窗口内 `isJoining && isInRoom` 同时为 `true`。
5. **双复位路径**：QML `cleanupRoomUIState()`（`:1372-1391`）在调完 `RoomManager.cleanup(force)` 后又手写 10 个 `RoomManager.is* = false`，不仅重复触发 NOTIFY，还会绕过 C++ 侧保护条件。

---

## 2. `RoomPhase` 状态机设计

### 2.1 相位枚举与派生属性映射

```cpp
enum class RoomPhase {
    Lobby     = 0, // 大厅空闲（未建房/未进房）
    Creating  = 1, // 建房中（打开建房弹窗或 /host 进行中）
    Joining   = 2, // 进房中（PreJoin / 虚拟 W3GS 握手中）
    InRoom    = 3, // 已在房间大厅等待
    Launching = 4, // 启动/读图中（拉起 war3.exe / 槽位替换 / 加载地图）
    InGame    = 5  // 正式对局中
};
Q_ENUM(RoomPhase)
```

> **为什么不新增 `Loading` / `Exiting`？**
> `GAME_STATE_STARTING` 与 `GAME_STATE_LOADING` 在 Launcher UI 与保护策略上行为完全一致（均为“启动/加载阶段，禁止常规 UI 清理与 `/roomset`”），统一归入 `Launching`；而 `isWar3Exiting` 是跨 `Lobby`/`Creating` 的进程退出保护窗（正交属性），不宜拆成独立房间相位。

**只读派生属性（保持原有 QML 属性名与 `NOTIFY` 信号不变）：**

| 只读 Q_PROPERTY | 派生公式 |
|---|---|
| `phase` | `m_phase`（`QReadLocker(&m_stateLock)`） |
| `isCreating` | `phase == RoomPhase::Creating` |
| `isJoining` | `phase == RoomPhase::Joining` |
| `isInRoom` | `phase == RoomPhase::InRoom \|\| phase == RoomPhase::Launching \|\| phase == RoomPhase::InGame` |
| `isLaunching` | `phase == RoomPhase::Launching`（与 `m_launchState.isLaunching()` 同步） |
| `isInGame` | `phase == RoomPhase::InGame` |

### 2.2 唯一迁移入口 `transition(RoomPhase to, const QString &source)`

- `m_phase` 由 `m_stateLock` 保护。
- 若 `from == to`：视为无操作，直接返回 `true`（不算非法，不发信号）。
- 按白名单校验 `isAllowedTransition(from, to)`：
  - 非法时：写树状日志至 `room_phase`（`🚫 [非法迁移拦截] from -> to | 来源: source`），不修改 `m_phase`，返回 `false`。
  - 合法时：
    1. 在 `QWriteLocker(&m_stateLock)` 内更新 `m_phase = to`；
    2. 离开 `Creating` 时自动清零 `m_isCreateProcessing = false`；离开 `Launching`/`InGame` 时同步 `m_launchState`；进入 `Launching`/`InGame` 时自动关 `isEditingSettings`；
    3. **释放 `m_stateLock` 后**按变化项发出 `phaseChanged(from, to)` 以及所有值发生变化的派生属性 NOTIFY（`isCreatingChanged`、`isJoiningChanged`、`isInRoomChanged`、`isLaunchingChanged`、`isInGameChanged`）。
- 原有 5 个阶段 setter（`setIsCreating`/`setIsJoining`/`setIsInRoom`/`setIsLaunching`/`setIsInGame`）在 `Q_PROPERTY` 上**移除 `WRITE`**（对 QML 变为严格只读），C++ 侧保留带 `Q_DECL_DEPRECATED` 注释的过渡适配，内部全部转发至 `transition(...)`，确保不出现绕过状态机的写入。
- **`cleanup(bool force)` 与 `transition` 关系**：`cleanup` 负责断开虚拟 socket、清槽位/房名/退役 `roomId`、发射 `clearGameState(oldRoomName)`（N-4），最后唯一调用 `transition(preserveCreateDialog ? RoomPhase::Creating : RoomPhase::Lobby, "cleanup")` 完成相位复位；无第二条复位路径。

---

## 3. 阶段 1/2 遗留项设计说明

### 3.1 War3Bot：`Client::resetGame` 跳过房主继承调用链（补丁 `3a`）

**现有问题调用链**：
1. `Bot::resetGame()` 先清空 `gameCreateInfo`（`generation = 0`），再调用 `client->resetGame(reason)`。
2. `Client::resetGame()`（`src/client.cpp:4276-4280`）遍历 `m_playerSockets` 并逐个调用 `socket->disconnectFromHost()`。
3. 因为每个玩家 `QTcpSocket` 与 `Client` 在同一工作线程，`disconnectFromHost()` 会**同步**触发 `QTcpSocket::disconnected` → `Client::onPlayerDisconnected` → `Client::handlePlayerLeave()` → 若被断开的是视觉房主，立即走**寻找继承人 / 房主交接**，同步发出 `playerLeft` / `visualHostLeft` / `roomHostChanged` / `gameCancelled`（全带 `gen=0`），直到第 4290 行才执行 `m_players.clear()`。

**修法**：在 `Client::resetGame()` 断开每个玩家 socket 前先执行 `socket->disconnect(this);`（解除该 socket 到 `Client` 的全部信号槽绑定），再 `socket->disconnectFromHost(); socket->deleteLater();`；重置路径直接清表，完全不触发 `onPlayerDisconnected` / `handlePlayerLeave` / 房主继承。

### 3.2 War3Bot：N-5 补齐两处 `ERR_NOT_ROOM_HOST` 的 `roomId`（补丁 `3a`）

- `src/botmanager.cpp:3812`（非房主成员发房主命令）：传入 `memberBot->currentRoomId()`。
- `src/botmanager.cpp:3894`（非房主取消 `Creating`/`Reserved` 阶段房间）：传入 `bot->currentRoomId()`。

### 3.3 War3Launcher：R-4 与 N-4（补丁 `3b`）

- **R-4**：`RoomManager::setCurrentRoomId(quint32 roomId, const QString &reason, bool retireOld = true)` 新增 `retireOld` 参数；`requestPreJoin` 若判定为房主自进刚刚创建的房间（`currentRoomId() != 0 && hostName == userName && (isCreating() || isCreateProcessing())`）则跳过清零；否则调用 `setCurrentRoomId(0, "RequestPreJoin", /*retireOld=*/false)`，只清 0 不退役（离房时 `cleanup` 已退役过），彻底消除 70ms 误丢窗。
- **N-4**：`RoomManager::cleanup()` 在清空 `m_roomName` 前缓存 `oldRoomName`，锁外发射既有的 `emit clearGameState(oldRoomName);`（已直连 `NetworkManager::clearGameState`），不再依赖可能被退役过滤的离房回执。

---

## 4. 迁移白名单表

| `from` | 允许迁移的 `to` | 典型触发源 |
|---|---|---|
| `Lobby` | `Creating`, `Joining`, `InRoom` | 打开建房弹窗/`/host`；点击房间 PreJoin；战网/魔兽直连状态自动修正 (`GAME_STATE_INROOM`) |
| `Creating` | `Lobby`, `Joining`, `InRoom` | 取消建房/建房失败/`cleanup`；`ENTER_ROOM` → `requestPreJoin`；直接进房成功 |
| `Joining` | `Lobby`, `InRoom` | PreJoin 失败/超时/取消/`cleanup`；W3GS `SLOTINFOJOIN` 成功进房 |
| `InRoom` | `Lobby`, `Launching`, `InGame` | `/leave`/`/unhost`/掉线/`cleanup`；房主 `/start` 或 `GAME_STATE_STARTING`/`LOADING`；迟到/重连直接收到 `GAME_STATE_STARTED` 或选人纠偏 |
| `Launching` | `Lobby`, `InRoom`, `InGame` | 强退/解散/掉线/`cleanup(true)`；启动失败或启动保护内退出回房等待；`GAME_STATE_STARTED` 正式开局 |
| `InGame` | `Lobby`, `InRoom` | 对局结束/`GAME_STATE_FINISHED`/`IDLE`/强退/`cleanup`；对局返回房间 (`GAME_STATE_INROOM`) |

> 任何未列出的迁移（例如 `Lobby -> InGame`、`Lobby -> Launching`、`InRoom -> Creating`、`InGame -> Creating`、`InGame -> Joining`）均被 `transition()` 拒绝并记入 `room_phase` 日志。

---

## 5. QML 意图方法表（替换 QML 直接写房间阶段属性）

| 原 QML 直接赋值 | 新 `RoomManager` `Q_INVOKABLE` 意图方法 | 内部行为 |
|---|---|---|
| `RoomManager.isCreating = true`（开建房弹窗） | `beginCreateRoom()` | `transition(RoomPhase::Creating, "QML::beginCreateRoom")` |
| `RoomManager.isCreating = false`（关建房弹窗） | `cancelCreateRoom()` | 若处于 `Creating` 且 `!isInRoom()`，清 `isCreateProcessing` 并 `transition(RoomPhase::Lobby, "QML::cancelCreateRoom")` |
| `RoomManager.isLaunching = true` / `isLaunchFailed = false`（点击重新启动/启动） | `requestStartLaunch(const QString &source = "QML")` | 清 `isLaunchFailed`，`transition(RoomPhase::Launching, source)` |
| `RoomManager.isLaunching = false`（启动中止/取消/完成） | `notifyLaunchStopped(bool failed = false, const QString &source = "QML")` | 若 `failed` 置 `isLaunchFailed = true`；若当前在 `Launching`，`transition(RoomPhase::InRoom, source)` |
| `RoomManager.isInGame = true`（选人/等待自动纠偏） | `notifyEnteredGame(const QString &source = "QML")` | 仅在 `isInRoom()` 时 `transition(RoomPhase::InGame, source)`（防止离房后迟到回调制造 `InGame && !InRoom`） |
| `RoomManager.isInGame = false`（进程退出/强退） | `notifyExitedGame(const QString &source = "QML")` | 若当前在 `InGame`，`transition(RoomPhase::InRoom, source)` |
| `RoomManager.isJoining = false` / `isCreateProcessing = false`（`finishEnteringRoom`） | `confirmEnteredRoom()` | 若 `isInRoom()`，清 `isCreateProcessing = false` |
| `cleanupRoomUIState()` 内 10 行 `RoomManager.is* = false` | `RoomManager.cleanup(force)` | C++ 统一清资源并 `transition(preserveCreateDialog ? Creating : Lobby, "cleanup")`；QML 仅保留纯 UI 弹窗/局部变量清理 |

---

## 6. 最易回归的 5 个真机场景（供 Claude 验收）

1. **建房取消**：打开建房弹窗（`Lobby -> Creating`）→ 点取消或 `/host` 创建中点取消 → 应平滑回 `Lobby`，`isCreating == false`、`isCreateProcessing == false`、`currentRoomId == 0`，再次建房不被拦截。
2. **进房失败**：点击已满/密码错/已解散房间（`Lobby -> Joining`）→ PreJoin 被拒 → 退回 `Lobby`，`isJoining == false`，`m_roomGameStates` 无残留，大厅列表可正常再点其它房间。
3. **开局中退出**：点击开始游戏进入 `Launching` 后在启动保护期内关闭 `war3.exe` → `onWar3ProcessExited` 留房退回 `InRoom`（可点“重新启动”再次 `InRoom -> Launching`），不被踢回 `Lobby`。
4. **war3 进程意外退出（对局中强杀 `killgame`）**：`InGame` 时杀掉 `war3.exe` → `cleanup(true)` 走 `InGame -> Lobby`、清 `m_roomGameStates`（N-4）、退役旧 `roomId`，立刻 `start hold` 重建同名房成功且无 `R-4` 70ms 误丢。
5. **战网掉线（重登保建房弹窗）**：打开建房弹窗时重启 `bnetd` → `ClientManager::onDisconnected` 触发 `beginWar3Exit` + `requestLeave()` → `preserveCreateDialog` 保持 `Creating` 阶段不关弹窗；大厅列表清空并在重连后自动恢复。
