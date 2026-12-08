# Batch 3 D1（RF-05）：War3Launcher 在房命令 `roomId` 全量审计（ROOMID-AUDIT）

- **基线**：`War3Launcher main@e12d892`、`War3Bot main@b6296f4`
- **审计目标**：确认 War3Launcher 每一条发出 `C_S_COMMAND` 的路径在触发在房命令（`commandNeedInRoom`）时 `RoomManager::instance().currentRoomId()` 是否一定非 `0`；识别全部合法或异常的 `roomId == 0` 窗口并给出双端封堵方案。

---

## 一、`C_S_COMMAND` 唯一封包发送点与 `currentRoomId()` 生命周期

### 1. 唯一发送点
- `managers/NetworkManager.cpp:2062-2166`（`NetworkManager::sendCommandMessage`）：
  ```cpp
  pkt.roomId = (command.compare("/host", Qt::CaseInsensitive) == 0)
                   ? 0
                   : RoomManager::instance().currentRoomId();
  ```
- 全仓仅 **2 处**调用 `sendCommandMessage`：
  1. `managers/NetworkManager.cpp:5143`：`rollbackMismatchedRoomCreation()` 直接发送 `/unhost`；
  2. `managers/NetworkManager.cpp:8028`：`NetworkManager::handleChatCommand()` 统一出口。

### 2. `currentRoomId()` 写入与清零点
- **写入非 `0`**：
  1. `managers/NetworkManager.cpp:4371`：`handlePreJoinRoomResponse`（`status == 1 && packetRoomId != 0`，`reason="PreJoinSuccess"`）
  2. `managers/NetworkManager.cpp:5217`：`handleMessageResponse`（`MSG_HOST_CREATED_GAME`，`reason="HostCreatedGame"`）
  3. `managers/NetworkManager.cpp:5260`：`handleMessageResponse`（`MSG_ROOM_HOST_CHANGE` / `MSG_HOST_JOINED_GAME` 兜底补齐，`reason="RoomMsgSync"`）
  4. `managers/NetworkManager.cpp:6120`：`handleErrorResponse`（`ERR_ROOM_EXPIRED` 重同步，`reason="ErrRoomExpiredResync"`）
  5. `managers/NetworkManager.cpp:6518`：`handleServerCommand`（`ENTER_ROOM`，`reason="EnterRoom"`）
- **清零为 `0`**：
  1. `managers/RoomManager.cpp:463-466`：`RoomManager::cleanup()`（同时 retire 旧 `roomId`）
  2. `managers/RoomManager.cpp:671-673`：`RoomManager::requestPreJoin()`（非房主自预入房时清零等待新 `PreJoinSuccess`）
  3. `managers/NetworkManager.cpp:6132`：`handleErrorResponse`（`ERR_ROOM_EXPIRED` 无会话分支）

---

## 二、War3Launcher 全部 `C_S_COMMAND` 触发点逐条清单（共 36 处）

> 注：QML “开始游戏”按钮（`components/RoomComponent.qml:5155`）调用 `NetworkManager.sendStartWar3()`（走 `C_S_START_WAR3` 协议，非 `C_S_COMMAND`）；`/bots` 选区下拉框（`RoomComponent.qml:7870`）在本地处理，不发 `C_S_COMMAND`。以下覆盖全部经 `handleChatCommand` 或直接调用 `sendCommandMessage` 发出 `C_S_COMMAND` 的位置：

| # | 文件:行 | 命令 | 触发场景 | 是否 `commandNeedInRoom` | 触发时 `currentRoomId()` 是否一定非 0 | 结论与处理 |
|---:|---|---|---|---|---|---|
| 1 | `managers/NetworkManager.cpp:5143` | `/unhost` | `rollbackMismatchedRoomCreation`（由 `:5166,:5188,:5366,:5373,:5384` 调用） | 是 | **是**（`:5366/5373/5384` 已过 `:5217` `HostCreatedGame`；`:5166/5188` 已过 `:6518` `EnterRoom`） | 安全（若极端情况为 0 且 Bot 尚在 Creating，Bot 端 Creating `/unhost` 分支亦可兜底） |
| 2 | `components/RoomComponent.qml:1258` | `/unhost` | `exitRoomAction()`：建房中取消（`isCreatingNow`） | 是 | **否（合法为 0）**：建房确认 `MSG_HOST_CREATED_GAME` / `ENTER_ROOM` 到达前 `currentRoomId() == 0` | **必须保留**：Bot 端先处理 `cancelPendingGameRequest`（`:4421`）及 `Creating`/`Reserved` `/unhost`（`:4559`），放行该合法取消窗口 |
| 3 | `components/RoomComponent.qml:1265` | `/leave` | `exitRoomAction()`：房主离开有他人房间 | 是（`/leave` 例外） | 是（已进入房间） | `/leave` 例外，任何时候放行 |
| 4 | `components/RoomComponent.qml:1269` | `/unhost` | `exitRoomAction()`：房主离开空房 | 是 | 是（已收到 `HostCreatedGame`/`EnterRoom`） | 安全 |
| 5 | `components/RoomComponent.qml:1276` | `/leave` | `exitRoomAction()`：普通玩家退房 | 是（`/leave` 例外） | 是（已过 `PreJoinSuccess`） | `/leave` 例外，放行 |
| 6 | `components/RoomComponent.qml:1292` | `/unhost` | `exitGameAction()`：游戏中房主强退 | 是 | 是（开局前已确认 `roomId`） | 安全 |
| 7 | `components/RoomComponent.qml:1295` | `/leave` | `exitGameAction()`：游戏中成员强退 | 是（`/leave` 例外） | 是 | `/leave` 例外，放行 |
| 8 | `components/RoomComponent.qml:1340` | `/ready` / `/unready` | `handleReadyAction()`：准备按钮 | 是 | 是（仅在 `InRoom` 显示；`PreJoinSuccess`/`EnterRoom` 已写入） | 安全；且 Launcher 侧加 `roomId == 0` 门禁兜底 |
| 9 | `components/RoomComponent.qml:1416` | 任意 `/...` | `dispatchOutgoingChat()`：房内聊天框手动输入命令 | 视命令而定 | 正常 `InRoom` 非 0；若用户在大厅误输入在房命令则为 0 | Launcher 侧 `sendCommandMessage` 拦截 `roomId == 0` 非法在房命令；Bot 端严格拒绝 `ERR_ROOM_EXPIRED` |
| 10 | `components/RoomComponent.qml:1512` | `/host` 等 | `submitLobbyChatCommand()`：大厅命令行 | `/host` 为否；若误输在房命令为是 | 0（大厅态） | `/host` 合法；若误输在房命令由双端拒绝 |
| 11 | `components/RoomComponent.qml:6005` | `/kick`（映射 `/rkick`） | 槽位右键菜单：踢人 | 是 | 是（仅 `InRoom` 可见） | 安全 |
| 12 | `components/RoomComponent.qml:6015` | `/ban`（映射 `/rban`） | 槽位右键菜单：封禁 | 是 | 是 | 安全 |
| 13 | `components/RoomComponent.qml:6036` | `/close` | 槽位右键菜单：关闭槽位 | 是 | 是 | 安全 |
| 14 | `components/RoomComponent.qml:6046` | `/open` | 槽位右键菜单：打开槽位 | 是 | 是 | 安全 |
| 15 | `components/RoomComponent.qml:6056` | `/hold` | 槽位右键菜单：保留槽位 | 是 | 是 | 安全 |
| 16 | `components/RoomComponent.qml:6074` | `/comp` | 槽位右键菜单：添加电脑 | 是 | 是 | 安全 |
| 17 | `components/RoomComponent.qml:6085` | `/open` | 槽位右键菜单：移除电脑 | 是 | 是 | 安全 |
| 18 | `components/RoomComponent.qml:6095` | `/close` | 槽位右键菜单：关闭电脑槽位 | 是 | 是 | 安全 |
| 19 | `components/RoomComponent.qml:6118` | `/f add` | 槽位右键菜单：加好友 | 否 | — | 无房态命令，不受影响 |
| 20 | `components/RoomComponent.qml:11194` | `/swap` | 槽位拖拽/点击换位 | 是 | 是（仅 `InRoom`） | 安全 |
| 21 | `managers/RoomManager.cpp:59` | `/swapself` | `m_swapSelfTimer` 到期（颜色刷新） | 是 | 正常为是；若房间已清理则 `currentRoomId()==0` | Launcher 侧 `sendCommandMessage` 拦截 `roomId == 0` 防止迟到定时器发出无房命令 |
| 22 | `managers/RoomManager.cpp:308` | `/leave` | `notifyExitedGame`：War3 进程退出自动退房 | 是（`/leave` 例外） | 是 | `/leave` 例外，放行 |
| 23 | `managers/RoomManager.cpp:605` | `/unhost` | `onAppQuitCleanup()`：应用退出清理房主房间 | 是 | 若在 `Creating` 退出则为 0；`InRoom` 非 0 | Bot 端 `Creating`/`Reserved` `/unhost` 窗口兼容 |
| 24 | `managers/RoomManager.cpp:840` | `/swap` | 房主点击槽位换位 | 是 | 是 | 安全 |
| 25 | `managers/RoomManager.cpp:859` | `/swap` | 玩家点击槽位换位 | 是 | 是 | 安全 |
| 26 | `managers/RoomManager.cpp:3252` | `/host` | `sendCreateRoomCommand()` | 否 | 0（建房前） | 无房态命令，显式填 `roomId = 0` |
| 27 | `managers/RoomManager.cpp:3347` | `/roomset` | `updateGameRoomSettings()` | 是 | 是（仅 `InRoom` 可编辑设置） | 安全（同时补齐 `NetworkManager::commandNeedInRoom` 包含 `"/roomset"`） |
| 28 | `managers/AiControlManager.cpp:1573` | `/unhost` / `/leave` | RemoteControl `leave` / `unhost` | 是 | `Creating` 时 `/unhost` 可为 0；`InRoom` 非 0 | `/leave` 例外 + `Creating` `/unhost` 合法窗口 |
| 29 | `managers/AiControlManager.cpp:2858` | `/leave` | `start hold` 清理残余房间 | 是（`/leave` 例外） | 是 | `/leave` 例外，放行 |
| 30 | `managers/AiControlManager.cpp:3915` | `/host` `/start` `/comp` `/swap` 等 | `sendChatCommandFallback()` | 视命令而定 | `/host` 为 0；其余均在 `isInRoom()` 后发送，非 0 | 安全 |
| 31 | `managers/NetworkManager.cpp:6643` | `/host` | `RETRY_HOST` 服务端重试建房 | 否 | 0 | 无房态命令 |
| 32 | `managers/NetworkManager.cpp:8472` | `/host` | IPC `MSG_TYPE_CMD_CREATE`（war3hook） | 否 | 0 | 无房态命令 |
| 33 | `managers/NetworkManager.cpp:8485` | `/unhost` | IPC `MSG_TYPE_CMD_UNHOST`（war3hook） | 是 | 若在 `Creating` 触发为 0；`InRoom` 非 0 | Bot 端 `Creating`/`Reserved` `/unhost` 合法窗口 |
| 34 | `managers/NetworkManager.cpp:8502,8514,8524,8534,8548,8563,8593,8621` | `/swap` `/swapself` `/ready` `/unready` `/kick` `/ban` `/latency` `/start` | IPC `MSG_TYPE_CMD_*`（war3hook 局内命令） | 是 | **存在极短窗口可能为 0**：War3 原生客户端直连入房（`JoinSource::War3Client`）时，`MSG_TYPE_PRE_JOIN_ROOM`（`:8651`）触发异步 TCP `S_C_PREJOINROOM` 回包写 `currentRoomId`；回包前若玩家立即在 War3 聊天框打 `/ready`/`/latency` 等，则 `currentRoomId() == 0` | **Launcher 侧封堵**：在 `NetworkManager::sendCommandMessage` 对 `commandNeedInRoom(cmd)`（排除 `/leave` 及建房中的 `/unhost`）检查 `pkt.roomId == 0`，若为 0 则拒发并打明确告警日志，不靠 Bot 放行 |
| 35 | `managers/NetworkManager.cpp:8574` | `/leave` | IPC `MSG_TYPE_CMD_LEAVE`（war3hook） | 是（`/leave` 例外） | 视入房状态 | `/leave` 例外，放行 |

---

## 三、关键过渡窗口逐一结论

1. **房主建房确认前（`Creating` / `Reserved`）**：
   - `currentRoomId()` 尚未下发（仍为 `0`），此时房主取消建房（`/unhost`）是**唯一合法的 `roomId == 0` 非 `/leave` 在房命令**。
   - **处理**：War3Bot 保留 `cancelPendingGameRequest`（`botmanager.cpp:4421`）以及将 `Creating`/`Reserved` `/unhost` 分支（`botmanager.cpp:4559`）置于严格 `roomId == 0` 拒绝之前（或在校验中显式豁免 `Creating`/`Reserved` 态 `/unhost`）；Launcher 侧在 `isCreating() || isCreateProcessing()` 时同样允许 `/unhost` 携带 `roomId == 0` 发出。
2. **成员刚入房（Launcher 预入房 / War3 原生入房）**：
   - Launcher 预入房：`S_C_PREJOINROOM (status=1)` 在进房前已通过 `PreJoinSuccess` 写入非 0 `currentRoomId()`，安全。
   - War3 原生入房（`JoinSource::War3Client`）：存在异步 `MSG_TYPE_PRE_JOIN_ROOM` 回包前的极短窗口；已在 `NetworkManager::sendCommandMessage` 统一拦截 `roomId == 0` 的非 `/leave` 在房命令并记录日志。
3. **换房主（`MSG_ROOM_HOST_CHANGE`）**：
   - `NetworkManager.cpp:5258-5262` 在 `currentRoomId == 0` 时自动用报文 `roomId` 补齐；成员本就持有非 0 `currentRoomId`，安全。
4. **TCP 控制连接断线重连（`onTcpDisconnected` / `onTcpConnected`）**：
   - 断线与重连均不清零 `RoomManager::m_currentRoomId`，安全。
5. **切服（`setupServer` / `changeServerAddress`）**：
   - 房内切服经 `m_hasPendingBotSwitch`（`NetworkManager.cpp:7883-7935`）延迟到离房后执行，不会在房内清零 `currentRoomId`，安全。
6. **两端 `commandNeedInRoom` 对齐**：
   - 审计发现 `War3Launcher/managers/NetworkManager.cpp:11059` 的 `commandNeedInRoom` 漏了 `"/roomset"`（`War3Bot/src/client.cpp:6891` 有 `"/roomset"`），在 `d1-launcher-rf05.diff` 中一并补齐。
