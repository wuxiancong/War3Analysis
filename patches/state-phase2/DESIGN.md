# 状态管理重构 · 阶段 2 设计文档（协议携带 `roomId`）

- **作者模型**: Gemini (Antigravity)
- **基线版本**:
  - `War3Bot`: `a032714`（分支 `state-phase1`，已含阶段 0 + 1a–1f + `SocketError` 元类型注册）
  - `War3Launcher`: `4f422fd` + 当前工作区（保留未提交改动，补丁 `orig` 取自当前工作区）
- **日期**: 2026-12-07
- **配套补丁**: `2a`（Bot + Launcher）→ `2b`（War3Bot）→ `2c`（War3Launcher）→ `2d`（War3Bot F-1）+ 可选 `2d-f3`（War3Launcher F-3）

---

## 1. `roomId` 编码约定与上限核实

- **编码公式**：`roomId = (quint32(botId) << 16) | generation`（`quint32`），`0` 表示“无房间 / 非房间消息 / 旧端未携带”。
- **非零保证**：阶段 1 已规定 `Bot::advanceRoomGeneration()` 跳过 `0`（`1..65535` 回绕到 `1`），因此任何有效房间的 `roomId` 必不为 `0`。
- **`botId` 上限核实**：
  - `BotManager::m_globalBotIdCounter` 从 `1` 开始单调递增（`src/botmanager.cpp:213, 586, 948`），每个进程生命周期内仅在初始化空闲池（默认 10~20 台）和动态扩容时递增，常规运行远低于 `65536`。
  - 仍提供防御性守卫：`Bot::makeRoomId(quint32 botId, quint16 generation)` 检查 `if (generation == 0) return 0;` 与 `if (botId >= 65536u)` 时打印 `LOG_WARNING("⚠ [roomId溢出] ...")` 并退回 `0`，避免高 16 位截断碰撞。
- **使用原则**：
  - 房间事件处理函数（`onBotGameCreateSuccess`、`onBotDisconnected`、`onBotVisualHostLeft`、`onBotSocketError`、`onBotRoomHostChanged`、`onBotGameCreateFail`、`onBotGameStateChanged`）统一用**事件自带的 `generation`** 拼接 `Bot::makeRoomId(bot->id, generation)`，绝不现读 `bot->currentRoomGeneration()`。
  - `/roomset` 热刷新不递增 `generation`，因此 `roomId` 保持不变。

---

## 2. 最终扩展包清单与两端长度检查核实

不升级 `PROTOCOL_VERSION`（保持 `0x01`），仅在**定长结构体尾部追加 `quint32 roomId`**，并通过 `k*BaseSize` 常量保持新旧双向兼容。

| 结构体 | 关联 PacketType | 旧长度 (`k*BaseSize`) | 新长度 (`sizeof`) | War3Bot 长度检查（文件:行） | War3Launcher 长度检查（文件:行） | 结论 |
|---|---|---:|---:|---|---|---|
| `SCMessagePacket` | `S_C_MESSAGE` / `S_C_ERROR` | 74 | **78** | 发送方（`netmanager.cpp:3336,3354`） | `NetworkManager.cpp:3559,3582` 原为 `>= sizeof(SCMessagePacket)` → 2c 改为 `>= kSCMessagePacketBaseSize` | **扩展** |
| `CSCommandPacket` | `C_S_COMMAND` | 321 | **325** | `netmanager.cpp:2657` 原为 `>= sizeof(CSCommandPacket)` → 2b 改为 `>= kCSCommandPacketBaseSize` | 发送方（`NetworkManager.cpp:2166`） | **扩展** |
| `SCCommandPacket` | `S_C_COMMAND` | 288 | **292** | 发送方（`netmanager.cpp:2936,3012,3048,3252`） | `NetworkManager.cpp:3592` 原为 `>= sizeof(SCCommandPacket)` → 2c 改为 `>= kSCCommandPacketBaseSize` | **扩展** |
| `SCPreJoinRoomPacket` | `S_C_PREJOINROOM` | 70 | **74** | 发送方（`netmanager.cpp:1710..1746`, `client.cpp:9290`） | `NetworkManager.cpp:3485` 原为 `>= sizeof(SCPreJoinRoomPacket)` → 2c 改为 `>= kSCPreJoinRoomPacketBaseSize` | **扩展** |
| `SCReportBotInfoPacket` | `S_C_REPORT_BOT_INFO` | 228（含 `serverName`） | **232** | 发送方（`netmanager.cpp:3187,3224`） | `NetworkManager.cpp:3546` 为 `>= offsetof(..., serverName)` (164)，天然兼容 | **扩展** |
| `S_C_GAME_PING_LIST` / `S_C_READY_LIST` | 同左 | 变长 JSON | 不变 | `netmanager.cpp:3435,3475` | `NetworkManager.cpp:3474,3479` | **不扩展**（变长包） |
| `SCStartWar3Packet` | `S_C_START_WAR3` | 定长头 + 变长 JSON | 不变 | `netmanager.cpp:3268` | `NetworkManager.cpp:3496` | **不扩展**（尾部变长） |
| `CSRoomPingPacket` / `SCRoomPongPacket` | `C_S_ROOM_PING` / `S_C_ROOM_PONG` | 104 / 106 | 不变 | UDP 严格 `!=` 检查 | UDP | **不扩展** |
| `CSPreJoinRoomPacket` | `C_S_PREJOINROOM` | 177（基长 161） | 不变 | `netmanager.cpp:2597` (`>= kCSPreJoinRoomPacketBaseSize`) | 发送方 | **不扩展**（见下说明） |

**为什么 `CSPreJoinRoomPacket` 本阶段不扩展 `roomId`？**
Launcher 大厅房间列表来自 bnetd 的 `SID_GETADVLISTEX`，该协议包本身不含 `roomId`，玩家点击进房时尚不知晓目标房间 `roomId`；相反，是由 Bot 在 `SCPreJoinRoomPacket` 成功回执中把目标房间 `roomId` 下发给 Launcher 置位。

**新增错误码**：`ERR_ROOM_EXPIRED = 37`（接在 `ERR_WRONG_PASSWORD = 36` 之后），`War3Bot` 与 `War3Launcher` 同步定义；Launcher 文案为 `"房间已变更，指令未执行"`。

---

## 3. 新旧端四种组合行为表

| 组合 | 上行 `C_S_COMMAND` | 下行 `S_C_MESSAGE` / `S_C_ERROR` / `S_C_COMMAND` / `S_C_PREJOINROOM` | 兼容性 |
|---|---|---|---|
| **新 Bot + 新 Launcher** | Launcher 填 `currentRoomId`（`/host` 填 0），发 325B；Bot 读取 `roomId` 并与会话比对，不匹配回 `ERR_ROOM_EXPIRED`（`/leave` 除外） | Bot 填事件 `roomId`，发新长度；Launcher 置位并按 `roomId` 丢弃旧房迟到回包 | 完全启用阶段 2 双向防护 |
| **新 Bot + 旧 Launcher** | 旧 Launcher 发 321B；新 Bot 以 `>= kCSCommandPacketBaseSize (321)` 放行并视 `roomId = 0`，退回阶段 1 会话路由 | 新 Bot 发 78/292/74/232B；旧 Launcher 原有 `>= sizeof(旧结构)` 放行并忽略尾部 4B | 100% 向后兼容 |
| **旧 Bot + 新 Launcher** | 新 Launcher 发 325B；旧 Bot 原有 `>= sizeof(321)` 放行并忽略尾部 4B | 旧 Bot 发 74/288/70/228B；新 Launcher 以 `>= k*BaseSize` 放行并视 `roomId = 0`，不丢弃 | 100% 向前兼容 |
| **旧 Bot + 旧 Launcher** | 321B | 74/288/70/228B | 无变化 |

---

## 4. 房间范围消息与错误码清单（Launcher 丢弃策略）

### 4.1 `S_C_MESSAGE`（`MessageCode` 0–13）

| 分类 | `MessageCode` | 处理规则 |
|---|---|---|
| **新房建立（置位）** | `MSG_HOST_CREATED_GAME` (1) | 收到且 `packetRoomId != 0` 时直接 `RoomManager::setCurrentRoomId(packetRoomId)`，不丢弃 |
| **房间范围（按 `roomId` 过滤）** | `MSG_HOST_JOINED_GAME` (0)、`MSG_CHECK_MAP_CRC` (2)、`MSG_HOST_LEAVE_GAME` (3)、`MSG_PLAYER_LEAVE_GAME` (4)、`MSG_HOST_UNHOST_GAME` (5)、`MSG_ROOM_HOST_CHANGE` (6)、`MSG_REJECT_REJOIN` (7)、`MSG_GAME_STATE_CHANGE` (8)、`MSG_NOT_IN_ROOM` (9)、`MSG_STOP_PROTECTION` (10)、`MSG_PLAYER_REPLACE_OK` (11)、`MSG_SYNC_PROTECTION_TIME` (12)、`MSG_ROOM_SETTINGS_CHANGED` (13) | 当 `packetRoomId != 0 && currentRoomId != 0 && packetRoomId != currentRoomId` 时丢弃并打 `⏭ [过时消息]` 日志；其中 `MSG_ROOM_HOST_CHANGE` / `MSG_HOST_JOINED_GAME` 若 `currentRoomId == 0 && packetRoomId != 0` 则顺带补齐置位 |

### 4.2 `S_C_ERROR`（`ErrorCode`）

| 分类 | `ErrorCode` | 处理规则 |
|---|---|---|
| **房间过期（特殊收尾）** | `ERR_ROOM_EXPIRED` (37) | 绝不丢弃；若 `tag` 含 `cmd=/roomset` 先清密码并触发 `roomSettingsUpdateFailed` 解锁“保存中”；单次提示 `"房间已变更，指令未执行"`；清零 `currentRoomId`，若 `isInRoom() && !isInGame()` 则执行 `cleanup(true)` 退出僵死房间界面 |
| **全局/认证/匹配错误（永不丢弃）** | `ERR_DUPLICATE_CLIENTID`、`ERR_INVALID_SESSION`、`ERR_ALREADY_IN_QUEUE`、`ERR_NOT_IN_QUEUE`、`ERR_MATCH_PROPOSAL_INVALID`、`ERR_PARTY_NOT_SUPPORTED`、`ERR_MATCH_COOLDOWN`、`ERR_NO_BOTS_AVAILABLE`、`ERR_VERSION_SWITCH_FAILED`、`ERR_BANNED_USER` | 永不按 `roomId` 丢弃 |
| **其余房间错误** | `ERR_TASK_INTERRUPTED`、`ERR_CREATE_INTERRUPTED`、`ERR_WAIT_HOST_TIMEOUT`、`ERR_TASK_TIMEOUT`、`ERR_NOT_IN_ROOM`、`ERR_NOT_ROOM_HOST`、`ERR_GAME_STARTED`、`ERR_PLAYERS_NOT_READY`、`ERR_PARAM_ERROR`、`ERR_GAME_NAME_EXISTS` 等 | 若 `packetRoomId != 0 && currentRoomId != 0 && packetRoomId != currentRoomId` 则丢弃并打 `⏭ [过时错误]` 日志 |

### 4.3 `S_C_COMMAND`

- `ENTER_ROOM`：若 `roomId != 0`，置位 `RoomManager::setCurrentRoomId(roomId)`。
- `MAP_CMD_TO_HOST` / `MAP_CMD`：若 `roomId != 0 && currentRoomId != 0 && roomId != currentRoomId`，丢弃并打日志。
- `RETRY_HOST`：全局鉴权重试（`roomId == 0`），不丢弃。

---

## 5. `/leave` 例外理由

在 `BotManager::onBotCommandReceived` 中，当 `roomId != 0` 且与当前会话 `(bot, sessionGen)` 拼出的 `expectedRoomId` 不一致时：
- **其他所有指令**（`/roomset`、`/unhost`、`/start`、`/swap`、`/rkick` 等）一律拒绝执行并回 `ERR_ROOM_EXPIRED`，防止客户端对旧房间的操作误伤新房间；
- **唯独 `/leave` 网开一面**，仍按玩家当前活跃会话执行离开并记录 `ℹ [过时指令放行/leave]` 日志：
  1. **语义安全**：离开房间只会释放玩家自身占位，不会破坏他人房间设置或误拆整房；
  2. **强自愈能力**：当 Launcher 本地 `currentRoomId` 因极端丢包/竞态滞后时，允许用户点“离开房间”立刻脱困回大厅，避免玩家被死锁在房间内无法退出。

---

## 6. 阶段 3 草案：服务端权威 `roomSnapshot` 与 Launcher `RoomPhase`

（本阶段不出代码，仅作接口方向预留）：

```cpp
// 阶段 3 草案：War3Bot -> War3Launcher 房间全量权威快照（替代分散的零碎状态消息）
struct SCRoomSnapshotPacket {
    quint32 roomId;          // 阶段 2 已就位的房间唯一标识
    quint32 revision;        // 同 roomId 内单调递增的快照版本号
    quint8  roomPhase;       // 0=None, 1=Creating, 2=Waiting, 3=Starting, 4=InGame, 5=Closing
    quint8  hostPid;         // 当前视觉房主 PID
    quint8  hasPassword;     // 0/1
    quint8  slotCount;       // 有效槽位数
    char    roomName[32];    // 当前权威房名
    char    gameMode[16];    // 当前权威模式
    // 尾部跟定长槽位数组或 JSON 扩展，Launcher 仅接受 revision > lastRevision 的快照
};
```

Launcher 侧将在阶段 3 以单一 `GameRoomController`（持有 `RoomPhase` 枚举 + `currentRoomId` + `lastRevision`）取代分散在 `RoomManager` / `GameManager` / `NetworkManager` 的布尔标记组合。
