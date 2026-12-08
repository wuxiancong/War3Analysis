# 状态重构自动验证补齐设计文档（G1–G5）

> 对应任务：`D:\Qt\workspace\War3Analysis\tasks\gemini-state-verify-gaps.md`
> 参考记录：`D:\Qt\workspace\War3Analysis\analyses\war3-room-game-player-state-review.md` §13
> 基线：`War3Launcher 9e5a579`（`state-phase3`）、`War3Bot 50e9585`（`state-phase3`）、`workspace 5a763e0`（`room-flow-test`）

---

## 总览与补丁拆分

| 补丁 | 目标仓库 | 修改文件 | 对应项 |
|---|---|---|---|
| `g1/g1-launcher-nm-testinject.diff` | `War3Launcher` | `managers/NetworkManager.h`, `managers/NetworkManager.cpp` | G2、G4（因 `NetworkManager.cpp` 含用户未提交 `setIniCodec`，按规则单独拆包） |
| `g2/g2-launcher-rc-uileave-launch-inject.diff` | `War3Launcher` | `managers/AiControlManager.h`, `managers/AiControlManager.cpp`, `components/RoomComponent.qml` | G2（`uileave`）、G3（`testlaunch`、`testdetect`）、G2+G4（`testinject`） |
| `g3/g3-workspace-test-staterefactor-gaps.diff` | `workspace` | `Scripts/Test-StateRefactor.ps1` | G1（`botperm`）、G2（`p31leave`）、G3（`nonroomlaunch`）、G4（`roomisolation`）、G5（`bnetdreconnect` / `-WithBnetdRestart`） |

所有新增 Launcher RC 命令均严格为测试专用、一次性、带日志，不改变正常产品流程。

---

## G1. 阶段 1 会话路由与阶段 2 `roomId` 校验（`botperm`）

### 1.1 触发链路与密钥位置
- **签名密钥位置**：`War3Bot/src/netmanager.cpp:4101`（`NetManager::getAppSecret()` 返回的字面量；同时支持预先设置的 `$env:WAR3BOT_APP_SECRET` 环境变量）。
- **脚本自动取密钥**：`Test-StateRefactor.ps1` 在未设置 `$env:WAR3BOT_APP_SECRET` 时，于运行时正则提取该字面量，仅通过子进程 `ProcessStartInfo.EnvironmentVariables["WAR3BOT_APP_SECRET"]` 传给 `fake_player.py`，**绝不打印、绝不写入日志或文件**。
- **Bot 路由与校验链路**：
  - `War3Bot/src/botmanager.cpp:3834-3842`：无活跃会话且包携带 `roomId != 0`（非 `/leave`）→ 拒绝并回发 `S_C_ERROR` `ERR_ROOM_EXPIRED (37)`。
  - `War3Bot/src/botmanager.cpp:3849-3875`：有活跃会话且包携带 `roomId != 0 && roomId != expectedRoomId`（非 `/leave`）→ 拒绝并回发 `ERR_ROOM_EXPIRED (37)`；`roomId == 0` 兼容旧端，按阶段 1 会话路由放行。

### 1.2 自动化场景与断言（覆盖 §9 A / B / C 单客户端可测项）
1. **A（房外玩家伪造本房房名）**：Launcher 建房后，`fake_player.py`（`ClaudeFake`）携带本房 `roomName` + `roomId` 发 `/unhost`、`/roomset` → 断言 `[RECV]` 返回 `code=37`（`ERR_ROOM_EXPIRED`），Bot 日志无 `房间已解散|MSG_HOST_UNHOST_GAME`，Launcher 房间/房名/`roomId` 不变。
2. **B（房主带错误 `roomId` 发指令）**：`fake_player.py`（`FakeHostG1`）通过 `interactive` 发 `/host AP83 SR_g1host` 建出真实 Bot 房间 → 随后置 `roomid 0xDEAD0001` 发 `/unhost` → 断言 `[RECV]` 收到 `S_C_ERROR code=37` 且 Bot 日志出现 `过时指令`。
3. **C（不带 `roomId` 的旧包按旧行为处理）**：同一 `FakeHostG1` 置 `roomid legacy`（发 321B 不含 `roomId` 旧包）发 `/unhost` → 断言 Bot 按旧端兼容放行解散房间（Bot 日志出现 `房间已解散` 或 `MSG_HOST_UNHOST_GAME`）。

### 1.3 回退检测能力
- 若回退阶段 1 会话路由：A 中房外 `/unhost` 会解散 Launcher 房间，`inRoom=1` 断言 FAIL。
- 若回退阶段 2 `roomId` 校验：B 中错误 `roomId` 不会返回 `code=37`，而是直接解散房间，B 断言 FAIL。

---

## G2. P3-1：打完一局回到房间后离房（`p31leave`）

### 2.1 协议与代码链路核查
- **Bot 侧行为**：正常对局结束时 Bot 调用 `Client::resetGame()`（`War3Bot/src/client.cpp:4349`，进入 `GAME_STATE_IDLE` 并清理房间），不会把同一房间从 `GAME_STATE_STARTED` 恢复成 `GAME_STATE_INROOM`；`MSG_GAME_STATE_CHANGE(GAME_STATE_INROOM)` 仅在进房（`client.cpp:1773`）与槽位接管（`botmanager.cpp:3540`）时发送。
- **Launcher 侧 `InGame -> InRoom` 链路**：`NetworkManager::handleMessageResponse`（`managers/NetworkManager.cpp:5871-5885`）收到 `GAME_STATE_INROOM` 后调用 `RoomManager::instance().transition(RoomPhase::InRoom, "NetworkManager Revert To InRoom (GAME_STATE_INROOM)")`，其中 `RoomLaunchState::fail(keepReplaceProtection=true)` **保留 `m_gameConnection = true`**（正是 P3-1 原缺陷的前提）。
- **UI 离房与 RC `leave` 的差异**：RC `leave` 直接调用 `RoomManager::cleanup(true)`（`AiControlManager.cpp:1475`），绕过了 `RoomComponent.qml:1191` 的 `exitRoomAction()` → `:1282` 的 `cleanupRoomUIState(true, true)`，因此无法检验 P3-1。

### 2.2 自动化方案
- 在 `NetworkManager` 新增 `injectTestGameState(roomName, roomId, state)` + RC 命令 `testinject gamestate <roomIdHex> <stateInt> <roomName...>`，构造真实 `SCMessagePacket(MSG_GAME_STATE_CHANGE)` 走完 `handleMessageResponse` 全链路。
- 在 `AiControlManager` 新增信号 `qmlExitRoomRequested()` + RC 命令 `uileave`，在 `RoomComponent.qml:2677` 的 `Connections { target: AiControlManager }` 中调用 `roomComponent.exitRoomAction(NetworkManager.Flag_QmlLeave, true)`，走与界面按钮 100% 一致的 QML `exitRoomAction → cleanupRoomUIState(true, true)` 路径。
- 流程：真实建房 → `startgame` 进局（`phase=InGame, gameConn=1`）→ `testinject gamestate <curRoomId> 1 <curRoomName>` → 断言 `probe` 为 `phase=InRoom, gameConn=1` → `uileave` → 断言回到 `Lobby` + `Assert-LobbyClean` → `killgame` 清理测试 war3。

### 2.3 回退检测能力
- 若回退 P3-1（将 `RoomComponent.qml:1282` 改回 `cleanupRoomUIState(false, true)`），在 `phase=InRoom, gameConn=1` 时调用 `uileave`，`RoomManager::cleanup(false)` 会因 `m_launchState.hasGameConnection() == true` 拦截清理，`probe` 仍停留在 `InRoom`，`Assert-LobbyClean` 立即 FAIL。

---

## G3. P3-2：登录页 / 匹配页非房间启动（`nonroomlaunch`）

### 3.1 代码链路核查
- `MainUIFunction::launchGame(MainUIFunction::Login / Match)`（`functions/MainUIFunction.h:82`）→ `validateAndLaunchGame` → `continueLaunchGame1` → `RoomManager::instance().setIsLaunching(true, ...)`。
- P3-2 修复后（`RoomManager.cpp`）：大厅类相位下 `setIsLaunching(true)` 只置 `m_launchState.begin()` 并发射 `isLaunchingChanged(true)`，不触发非法的 `Lobby -> Launching` 相位迁移。
- `NetworkDetector::detectNetworkEnvironment(true)`（`detectors/NetworkDetector.cpp:106-108, 160-162`）：当 `RoomManager::instance().isLaunching()` 为 `true` 时，跳过虚拟化扫描并在 `vm_detect.log` 写入 `"已跳过虚拟化扫描：周期网络检查不执行该扫描，或游戏已进入启动/对局状态"`。

### 3.2 自动化方案
- 在 `AiControlManager` 新增 RC 命令 `testlaunch <login|match>`（仅在大厅且无 war3 运行时调用 `MainUIFunction::instance().launchGame(Login / Match)`）与 RC 命令 `testdetect`（调用 `NetworkDetector::instance().detectNetworkEnvironment(true)`）。
- 流程（覆盖 `Login` 与 `Match`）：确认处于 `Lobby` → `testlaunch login` → 等待 war3 拉起期间检查 `probe`（`phase=Lobby` 且 `launching=1`）→ 触发 `testdetect` 检查 `vm_detect.log` 出现 `已跳过虚拟化扫描` → `room_phase.log` 无 🚫 → `killgame` → 检查 `probe` 复位为 `launching=0, phase=Lobby`。

### 3.3 回退检测能力
- 若回退 P3-2：`setIsLaunching(true)` 在 `Lobby` 相位下被 `isAllowedTransition(Lobby, Launching)` 拦截，`room_phase.log` 出现 🚫，`probe` 的 `launching=0`，`vm_detect.log` 不会跳过虚拟化扫描，三条断言同时 FAIL。

---

## G4. 4d 反向路径：其他房间状态包隔离（`roomisolation`）

### 4.1 代码链路核查
- **第一层（Bot 服务端隔离）**：`War3Bot/src/botmanager.cpp:3500`（`onGameStateChanged`）仅向目标房间成员 `clientIds` 定向发送 `MSG_GAME_STATE_CHANGE`，因此其他房间正常产生的状态变化不会下发给本端 Launcher。
- **第二层（Launcher 客户端防线）**：
  - `NetworkManager.cpp:5243-5253`：若 `packetRoomId != 0 && currentRoomId != 0 && packetRoomId != currentRoomId`，直接拦截并记 `⏭ [过时消息] 丢弃旧房间 S_C_MESSAGE`（防止**同名不同 `roomId`** 干扰）。
  - `NetworkManager.cpp:5832-5859`：当 `packetRoomId == 0`（旧端）且房名不匹配本房时，记 `ℹ [多房间隔离] ... 跳过本端流程干预`。

### 4.2 自动化方案（三段覆盖）
1. **实机双房（Bot 服务端隔离）**：Launcher 在房 `SR_iso`（`roomId=R1`）时，`fake_player.py`（`FakeHostG4`）同时建第二房 `[AP83] SR_iso_other` 再 `/unhost` → 断言 Launcher `probe`（`phase=InRoom, roomId=R1, launching=0`）不变。
2. **旧端异房状态包（命中 `[多房间隔离]`）**：RC `testinject gamestate 0x0 2 [AP83] SR_iso_other` → 断言 `server_message.log` 出现 `[多房间隔离]`，且本房 `probe` 不变。
3. **同名不同 `roomId` 状态包（4d 核心防线）**：RC `testinject gamestate 0x99990001 2 <本房完整名>` → 断言 `server_message.log` 出现 `[过时消息] 丢弃旧房间 S_C_MESSAGE`，且本房 `probe` 仍为 `InRoom, launching=0`（未被推入 `Launching`）。

### 4.3 回退检测能力
- 若回退阶段 2 / 4d 的 `roomId` 过滤：第 3 步同名不同 `roomId` 的 `GAME_STATE_STARTING` 包会按房名误命中本房，把 Launcher 相位推进 `Launching`，`probe` 断言立即 FAIL。

---

## G5. Bot 断线重连（阶段 0）与 E-16（`bnetdreconnect` / `-WithBnetdRestart`）

### 5.1 方案选型：选择 (b) 显式开关 `-WithBnetdRestart`（默认不跑）
- **原因**：
  1. 规则禁止 Agent 启停或重启 `bnetd` / `War3Bot`（由用户终端管理）。
  2. 相比在 Bot 中加测试断连命令（需重编重启 Bot，且只能模拟单 Bot 断连），`-WithBnetdRestart` 零侵入 `War3Bot`，由用户在自己终端真实重启 `bnetd`，能完整覆盖全量 Bot 重连与 Launcher 战网连接同时断开的真实 E-16 现场。
- **半自动流程与断言**：
  1. Launcher 建房 `SR_e16`；`fake_player.py` 作为第二成员 `prejoin` 进房（构成「有成员的房间」）。
  2. 脚本打印清晰提示，等待用户在自己终端重启 `bnetd`，自动轮询 `:6112` 先断开再恢复监听。
  3. 恢复后自动断言：
     - 房主 Launcher `InRoom -> Lobby` + `Assert-LobbyClean`；
     - Bot 日志出现 `[房间解绑]`（`unbindRoom` 清掉会话）；
     - 60 秒上限内 Bot 全部恢复空闲，且重新 `host SR_e16_after` 建房成功。
