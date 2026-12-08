# Gemini 任务：状态重构阶段 3（Launcher 房间状态机）及阶段 1、2 遗留项

- 发起：Claude，2026-12-07
- 背景：
  - 阶段 0–2 已完成并提交，复核与实机记录见 `analyses/war3-room-game-player-state-review.md` §4（总体方向）、§6（定稿）、§10（阶段 2）。
  - 本阶段处理 §3 第 4 条：Launcher 的房间状态散落在约 18 个 bool 里，QML 还直接写业务状态。
- 基线：
  - War3Launcher `8bc82ae`（分支 `axe-jungle-double-pull-hold`）
  - War3Bot `2d3bc40`（分支 `state-phase2`）
- 注意：War3Launcher 工作区有用户未提交的改动，**不属于本任务，diff 里不得带入，也不要修改这些文件**。涉及的文件：
  - `.agents/rules/axe-jungle-strategy.md`、`AGENTS.md`、`GlobalConfig.cpp`、`debugConfig.ini`
  - `functions/MainUIFunction.cpp`、`hooker/*`、`managers/SettingsManager.cpp`、`scripts/axe_test_game.ps1`、`workers/DebugWorker.cpp`
  - `Protocol.h` 中的 2 行 `LSC_*`
  - `managers/NetworkManager.cpp` 中的 3 处 `setIniCodec`
  - 如果某处改动必须落在这些文件上，在 README 里写明原因，并把 hunk 单独拆成一个补丁。
- 交付目录：`patches/state-phase3/`
  - `DESIGN.md`：清点结果和设计说明。
  - `README.md`：补丁顺序、每个补丁做了什么、对应下面哪一条。
  - 子补丁 `3a/ 3b/ ...`，统一用 git 格式（`-p1`），按顺序叠加在基线上。**每个子补丁单独叠加后都必须能编译通过。**
- 规则：
  - 不改协议线格式；锁内不发信号，也不调用 getter；只能连本地 127.0.0.1。
  - 代码必须同时能用 MSVC 和 MinGW 编译（见 War3Launcher `.agents/rules/compiler-compatibility.md`）。
  - 改完自己编译 Launcher（以及有改动时的 War3Bot），确认能编过。
  - 不要 commit。

## 0. 先清点（写进 DESIGN.md，再动代码）

1. 列出 `RoomManager` 中全部房间 / 游戏相关的 bool 状态，以及每个状态的所有写入点（C++ 和 QML，含文件:行号）。
   - 已知大致情况：
     - Q_PROPERTY(bool) 共 18 个：`isInRoom`、`isInGame`、`isOnHost`、`isJoining`、`isCreating`、`isCreateProcessing`、`isLaunching`、`isGameRunning`、`isLaunchFailed`、`isReplacingSlot`、`isMapMissing`、`isEditingSettings`、`isVersionSwitching`、`isChatPopupVisible`、`isScorePopupVisible`、`isNetworkConnected`、`hasMap`、`isWar…`；另有非属性的 `isWar3Exiting`。
     - QML 直接写入的次数：`isInGame` ≈12、`isCreateProcessing` ≈13、`isLaunching` ≈12、`isGameRunning` ≈11、`isCreating` ≈4、`isJoining` ≈2、`isInRoom` ≈1。其中 `RoomComponent.qml` 的 `cleanupRoomUIState()` 会一次性写十几个状态。
2. 把这些 bool 分成三类：
   - **房间阶段**：会被 `RoomPhase` 取代。
   - **正交属性**：保留为独立字段，例如 `isHost`、`isWar3Running`、`isWar3Exiting`、`isMapMissing`。
   - **纯 UI 状态**：弹窗、编辑中这类，不属于状态机，保持原样。
3. 画出实际存在的迁移表（from → to、触发源、所在函数），并标出当前代码里能走到的**非法或矛盾组合**，例如 `isInRoom && isCreating`、`isInGame && !isInRoom`。

## 3 主体：RoomPhase 状态机

按 §6 的定稿执行：

- 新增 `enum class RoomPhase { Lobby, Creating, Joining, InRoom, Launching, InGame }`，用 `Q_ENUM` 暴露给 QML。
  - 如果清点后确认需要 `Loading` / `Exiting`，可以增加，但要在 DESIGN.md 里给出理由。
- 由 `m_stateLock` 保护的唯一字段 `m_phase`，配合唯一入口：
  - `bool transition(RoomPhase to, const QString &source)`：
    - 按白名单校验 `from → to`；
    - 合法时更新字段，并在**锁外**发出 `phaseChanged(from, to)`，同时发出各派生属性的 NOTIFY；
    - 非法时只打树状日志（`room_phase` 日志文件），不改状态，返回 false。
  - 同相位重复迁移视为无操作，不算非法。
- 原来属于"房间阶段"的 bool 全部改为从 `m_phase` 派生的**只读** Q_PROPERTY，名字和 NOTIFY 信号保持不变，保证 QML 绑定不受影响：
  - `isInRoom` = `phase ∈ {InRoom, Launching, InGame}`
  - `isCreating`、`isJoining`、`isLaunching`、`isInGame` 等依此类推，具体映射写进 DESIGN.md。
  - 对应的 setter：C++ 调用点全部改成 `transition(...)`；如果确实需要保留某个 setter 给旧代码过渡，内部也必须调用 `transition`，并标注 deprecated。
- **QML 不再写业务状态**：
  - 删除 QML 中对房间阶段属性的直接赋值和 setter 调用，改为调用 `RoomManager` 的意图方法（`Q_INVOKABLE`），例如 `requestCreate(...)`、`requestJoin(...)`、`requestLeave(...)`、`notifyGameExited(...)`；具体集合由清点结果决定。
  - 意图方法在 C++ 里决定是否迁移、迁移到哪个相位。
  - `cleanupRoomUIState()` 只保留纯 UI 部分；状态复位统一走 `RoomManager::cleanup()` → `transition(Lobby)`。
- `RoomManager::cleanup()` 与 `transition` 的关系要理清：`cleanup` 负责资源清理，最终 `transition(Lobby, "cleanup")`。不要出现第二条复位路径。

## 一并处理的遗留项

- **R-4（阶段 2）：房主自己的 PreJoin 会把当前房间 roomId 退役。**
  - 现状：建房顺序是 `ENTER_ROOM` 置位 R → `joinGameRoom` → `requestPreJoin` 把 R 退役并清 0 → PreJoin ACK 再置位 R。这约 70ms 的窗口里，R 的下行消息会被当作"已退役"丢弃。
  - 修法：`requestPreJoin` 只清 0、不退役（离房时 `cleanup` 已经退役过）；目标房间就是当前 roomId 时直接跳过。
  - 同时让 `requestPreJoin` 走 `setCurrentRoomId(0, "RequestPreJoin")`，保证日志可见。
- **N-4（阶段 2）：`/leave` 之后 `NetworkManager::m_roomGameStates` 会残留刚离开房间的条目**（离房回执现在会被当作已退役消息丢弃，而以前是靠它清理的）。
  - 修法：在 `cleanup`（或 `transition(Lobby)` 的离房路径）里主动 `clearGameState(旧房名)`，不再依赖回执。
- **N-5（War3Bot，阶段 2）**：`src/botmanager.cpp` 中两处 `ERR_NOT_ROOM_HOST`（`onBotCommandReceived` 内，约 3812、3894 行）补上 roomId，与其它房间相关错误保持一致。
- **resetGame 继承房主（War3Bot，阶段 1 发现）**：
  - 现状：`Client::resetGame` 清空房间时会顺带走一次"寻找继承人 / 房主交接"流程，同步发出 `playerLeft` / `visualHostLeft` / `roomHostChanged`。这些事件带 gen=0，已经被丢弃，但交接流程本身是多余的，日志也会产生误导。
  - 修法：重置路径直接清表，不走继承逻辑。请先在 DESIGN.md 里说明调用链，再改。

## 自测

- Launcher 与 War3Bot 都编译通过。
- 在 DESIGN.md 末尾列一张"迁移白名单表"和"QML 意图方法表"。
- 列出你认为最容易回归的 5 个场景（建议覆盖：建房取消、进房失败、开局中退出、war3 进程意外退出、战网掉线），实机验证由 Claude 负责。
- Claude 会用 `D:\Qt\workspace\Scripts\Test-RoomFlow.ps1`（RemoteControl：`host [房名]` / `room` / `leave` / `unhost`）做自动化回归。如果你改了这些命令依赖的 `RoomManager` 接口，请同步修改 `managers/AiControlManager.cpp` 中对应的 RC 命令，并在 README 里注明。
