# Gemini 任务：阶段 2 复核问题修正（2e 增量补丁）

- 发起：Claude，2026-12-07
- 背景：阶段 2 补丁（`patches/state-phase2/2a..2d、2d-f3`）已复核，结论见 `analyses/war3-room-game-player-state-review.md` §10。Bot 和 Launcher 叠加全部补丁后都能编译通过。
- 基线：
  - War3Bot：`a032714`（分支 `state-phase1`），依次叠加 2a-bot → 2b → 2d 之后的结果。
  - War3Launcher：`4f422fd`，依次叠加 2a-launcher → 2c → 2d-f3 之后的结果。
  - 注意：Launcher 工作区里有不属于本任务的未提交改动，见 `tasks/gemini-state-phase2.md` 的说明。只改本任务涉及的函数，diff 里不要带入这些改动。
- 交付：`patches/state-phase2/2e/`，结构如下，并在 `patches/state-phase2/README.md` 补一行 2e。
  - `bot/2e-bot.diff`
  - `launcher/2e-launcher.diff`
  - 两个 diff 都要能用 `-p1` 应用到上面两份基线上。
- 规则同前：
  - 不再改协议包格式（2a 已定）。
  - 锁内不发信号，不调用 getter。
  - 只连本地 127.0.0.1。
  - 改完自己编译 Bot 与 Launcher，确认能编过。

## 必修

### R-1：Client 线程发出的消息不带 roomId

**问题：**
- `Client::sendMessageToClient` 信号（`client.cpp:195` 的 connect）中转到 `NetManager::onNetSendMessageToClient`，这个槽没有 `roomId` 参数，转调 `sendMessageToClient` 时 roomId 恒为 0。
- Launcher 对 roomId=0 的消息不做过滤，所以下面这些房间相关消息都绕过了阶段 2 的保护：
  - `client.cpp:8973`：`MSG_PLAYER_LEAVE_GAME`（踢人或断开通知）。这是破坏性消息：玩家已在另一个 Bot 的新房里时，旧 Bot 迟到的这条消息会把他踢出新房。
  - `client.cpp:8700`：`/leave` 回执。
  - `client.cpp:3154`：`MSG_SYNC_PROTECTION_TIME`。
  - `client.cpp:8707/8719/8755`：`ERR_NOT_IN_ROOM` / `ERR_NOT_ROOM_HOST` / `ERR_COOLDOWN`。

**要求：**
1. `Client::sendMessageToClient` 信号与 `NetManager::onNetSendMessageToClient` 槽都在末尾加上 `quint32 roomId = 0`，槽把它透传给 `sendMessageToClient`。
2. 新增 `quint32 Client::currentRoomId() const`，算法与 `client.cpp:9289` 的 PreJoin 回包一致：
   - `botId < 65536` 且 `generation != 0` 时，返回 `(botId<<16)|generation`；
   - 否则返回 0。
   - 9289 处改为调用这个函数。
3. 上面列出的每个 `emit sendMessageToClient(...)` 都带上 `currentRoomId()`。
   - 断开或踢人路径：要在清空 `m_gameCreateInfo` **之前**取值。确认 8973 处 emit 时 `m_gameCreateInfo` 仍然有效；如果已被清空，就在函数开头先存一份。
4. 用 grep 确认 `client.cpp` 里没有其它漏掉的房间相关 emit。

## 建议（一起做）

### R-2：Launcher 在 currentRoomId==0 的窗口期会接收任何旧房消息

**问题：**
- 离开 A 房后 `cleanup` 会把 roomId 清成 0，接着 PreJoin B（或 `/host` 新建房）。
- 在收到 ACK / CREATED 之前，A 房迟到的 `MSG_HOST_UNHOST_GAME` / `MSG_PLAYER_LEAVE_GAME` / 房间类错误仍会照常执行，可能打断 B 房的加入或建房流程。

**要求：**
1. `RoomManager` 增加"已退役 roomId"集合：
   - 在 `m_stateLock` 下维护，保留最近 4 个即可（`QVector` 环形或定长队列都行）。
   - 凡是把一个非 0 的 `m_currentRoomId` 改成别的值，都把旧值加入集合。涉及 `cleanup`、`requestPreJoin`、`setCurrentRoomId`。
   - 新的 roomId 被置位时，如果它在集合中，就把它从集合移除。
2. 提供 `bool RoomManager::isRetiredRoomId(quint32 id) const`（读锁）。
3. 在 `handleMessageResponse` / `handleErrorResponse` / `handleServerCommand` 的房间类过滤里，在现有判断之外增加一条：
   - 当 `packetRoomId != 0 && isRetiredRoomId(packetRoomId)` 时丢弃，并记录树状日志"⏭ [已退役房间]"。
   - 这条判断与 `currentRoomId` 是否为 0 无关。
4. 不能误伤：建房被取消时 Bot 发来的 UNHOST 带的是 Launcher 从未见过的 roomId，不在退役集合里，仍要正常处理。在补丁说明里写明这一点。

### R-3：ERR_ROOM_EXPIRED 一律 cleanup(true) 太激进

**问题：** Bot 端有两种情况会回 `ERR_ROOM_EXPIRED`：
- `onBotCommandReceived` 找不到会话（`!bot` 分支）：回包带的是**客户端自己发来的** roomId，含义是"你已经没有房间了"。
- 会话 gen 不一致：回包带的是**会话的** `expectedRoomId`，含义是"你实际在这个房间"。

第二种情况下清场，会把玩家从他实际所在的房间踢出去。

**要求：** 修改 Launcher 的 `ERR_ROOM_EXPIRED` 处理：
- 如果 `packetRoomId == 0`，或等于发出指令时本地的 `currentRoomId`：判定为无会话，维持现有行为（`isInRoom && !isInGame` 时 `cleanup(true)`，并提示）。
- 否则：`setCurrentRoomId(packetRoomId, "ErrRoomExpiredResync")`，只弹提示"房间已变更，指令未执行"，**不清场**。
- 这个比较在处理时读取 `currentRoomId()` 即可，不必记录每条指令发出时的值。

## 可选（小问题，顺手做即可）

- N-1：`MSG_HOST_CREATED_GAME` 只在本地正处于建房流程时才置位 `currentRoomId`（判断条件用 RoomManager 现有的建房中状态）。没有合适的状态可用就跳过，在说明里写原因。
- N-2：War3Bot 在 Logger 关闭或析构之前，执行 `qInstallMessageHandler(s_prevQtMessageHandler)` 恢复旧钩子，避免 Logger 析构后 Qt 再打 warning 时访问已析构对象。

## 自测建议（不要求实机）

- 编译：Bot 和 Launcher 都要编过。
- `fake_player`：
  - 用 `--room-id` 发一个错误的 roomId 的 `/roomset`，期望收到 `ERR_ROOM_EXPIRED`，回包 roomId = 会话的 roomId。
  - 不带 roomId 发送，期望行为与阶段 1 一致。
- 在补丁 README 里写明每条改动对应 R-1 / R-2 / R-3 / N-x。
