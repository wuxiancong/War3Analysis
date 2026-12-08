# 状态管理重构 · 阶段 2（协议携带 `roomId`）补丁说明

- **设计文档**: [DESIGN.md](DESIGN.md)
- **第二客户端测试脚本**: [`tools/fake_player.py`](../../tools/fake_player.py)（已同步升级支持 `--room-id` 与下行 `roomId` 打印）
- **基线**:
  - `War3Bot`: `a032714`（分支 `state-phase1`，工作区干净）
  - `War3Launcher`: `4f422fd` + 当前工作区（`orig` 取自当前工作区，未触碰他人未提交改动行）

---

## 1. 补丁清单与顺序应用

### War3Bot（在 `D:\Qt\workspace\War3Bot` 按序应用）

| 顺序 | 补丁文件 | 目标文件 | 核心变更 |
|---|---|---|---|
| 1 | `2a\bot\2a-bot-protocol.diff` | `include/protocol.h` | 5 个定长包尾部追加 `quint32 roomId` + `k*BaseSize` 常量 + `static_assert`；新增 `ERR_ROOM_EXPIRED = 37` |
| 2 | `2b\2b-bot-roomid.diff` | `include/bot.h`, `src/bot.cpp`, `include/netmanager.h`, `src/netmanager.cpp`, `include/botmanager.h`, `src/botmanager.cpp`, `src/client.cpp` | 新增 `Bot::makeRoomId` / `currentRoomId`；所有下行房间包填事件 `roomId`；`C_S_COMMAND` 兼容 321B 旧包并在 `onBotCommandReceived` 校验 `roomId`（不一致回 `ERR_ROOM_EXPIRED`，`/leave` 放行自愈） |
| 3 | `2d\2d-bot-metatypes.diff` (`-p2`) | `include/client.h`, `src/main.cpp` | F-1：补齐 `GameListInfo` / `QVector<GameListInfo>` / `QHostAddress` / `PlayerData` / `const Client*` 元类型注册；安装 `qInstallMessageHandler` 将 Qt `qWarning`/`qCritical` 接入 War3Bot 日志 |
| 4 | `2e\bot\2e-bot.diff` (`-p1`) | `include/client.h`, `src/client.cpp`, `include/netmanager.h`, `src/netmanager.cpp`, `src/main.cpp` | 阶段 2 复核修正：**R-1**（`Client::currentRoomId()`、`Client::sendMessageToClient` 与 `NetManager::onNetSendMessageToClient` 透传 `roomId`，全部 8 处 `emit sendMessageToClient` 补齐 `roomId`，断开/踢人路径先缓存 `cachedRoomId`）；**N-2**（`Logger::destroyInstance()` 前 `qInstallMessageHandler(s_prevQtMessageHandler)` 恢复旧钩子） |

### War3Launcher（在 `D:\Qt\workspace\War3Launcher` 按序应用）

| 顺序 | 补丁文件 | 目标文件 | 核心变更 |
|---|---|---|---|
| 1 | `2a\launcher\2a-launcher-protocol.diff` (`-p2`) | `Protocol.h`, `managers/NetworkManager.cpp` | 与 `War3Bot/include/protocol.h` 逐字节一致；`NetworkManager` 补齐 `ERR_ROOM_EXPIRED` 枚举名与文案 `"房间已变更，指令未执行"` |
| 2 | `2c\2c-launcher-roomid.diff` (`-p2`) | `managers/RoomManager.h`, `managers/RoomManager.cpp`, `managers/NetworkManager.h`, `managers/NetworkManager.cpp` | `RoomManager` 末尾追加 `m_currentRoomId`（`m_stateLock` 保护）；`C_S_COMMAND` 携带 `currentRoomId`；接收端兼容旧包基长并丢弃旧房间 `S_C_MESSAGE`/`S_C_ERROR`/`S_C_COMMAND`；处理 `ERR_ROOM_EXPIRED` 单次提示并解锁收尾 |
| 可选 | `2d-f3\2d-f3-launcher-roomlist.diff` (`-p2`) | `managers/ClientManager.cpp` | F-3：`ClientManager::onDisconnected()` 复位 `m_preserveRoomListDuringLogin`、清空 `m_currentRoomList` 与 `m_roomPasswords` 并 `publishGameList` 刷新为空 |
| 4 | `2e\launcher\2e-launcher.diff` (`-p1`) | `managers/RoomManager.h`, `managers/RoomManager.cpp`, `managers/NetworkManager.cpp` | 阶段 2 复核修正：**R-2**（`RoomManager` 维护最近 4 个已退役 `m_retiredRoomIds` + `isRetiredRoomId()`，在 `currentRoomId==0` 过渡窗口期也丢弃已退役房间的消息/错误/指令；建房取消时 Bot 下发的未曾见过的 `roomId` 不在退役集合内，不会误伤）；**R-3**（`ERR_ROOM_EXPIRED` 区分“无会话”与“实际在另一房间”，后者仅 `setCurrentRoomId(packetRoomId, "ErrRoomExpiredResync")` + 提示不清场）；**N-1**（`MSG_HOST_CREATED_GAME` 仅在非退役且处于建房流程或无当前房间时置位 `currentRoomId`） |

---

## 2. 两仓库 `git apply --check -p2` 验证输出

在隔离临时副本中从两仓库当前基线依次执行 `git apply --check -p2` + `git apply -p2`：

```text
[War3Bot] 2a-bot-protocol.diff (-p2) -> check=0 apply=0
[War3Bot] 2b-bot-roomid.diff (-p2) -> check=0 apply=0
[War3Bot] 2d-bot-metatypes.diff (-p2) -> check=0 apply=0
[War3Bot] 2e-bot.diff (-p1) -> check=0 apply=0
[War3Launcher] 2a-launcher-protocol.diff (-p2) -> check=0 apply=0
[War3Launcher] 2c-launcher-roomid.diff (-p2) -> check=0 apply=0
[War3Launcher] 2d-f3-launcher-roomlist.diff (-p2) -> check=0 apply=0
[War3Launcher] 2e-launcher.diff (-p1) -> check=0 apply=0
```

两仓库工作区校验后均保持原样未修改。

---

## 3. F-1 元类型审计核对表（War3Bot 跨线程信号）

覆盖 `Bot` / `Client`（worker 线程）↔ `BotManager` / `NetManager`（主线程）所有非 QtCore 内置信号参数类型：

| 参数类型 | 使用信号（示例） | 原 `main.cpp` 状态 | `2d` 处理 |
|---|---|---|---|
| `QAbstractSocket::SocketError` | `Bot::socketError` | ✅ 已注册（`a032714`） | 保留 |
| `GameListInfo` / `QVector<GameListInfo>` | `Client::gameListUpdated` → `Bot::gameListUpdated` | ❌ **缺失**（且无 `Q_DECLARE_METATYPE`） | **已补齐**（`client.h` + `main.cpp`） |
| `const Client*` | `BotManager::checkCooldown` / `startGame` / `updateRoomSettings` 等 19 路信号 | ⚠ 仅注册了 `Client*` | **已补齐** `const Client*` |
| `QHostAddress` | `NetManager::roomPingReceived` | ❌ **缺失**（非 QtCore 内置） | **已补齐** |
| `PlayerData` | `QHash<quint8, PlayerData>`（已注册流算子） | ⚠ 仅注册容器与流算子 | **已补齐** `PlayerData` |
| `QHash<quint8, PlayerData>` | `Bot::visualHostLeft` / `roomHostChanged` / `gameLoadedSelf` / `startLagFinished` / `protectionTimeout` | ✅ 已注册 | 保留 |
| `QHash<quint8, quint32>` | `Bot::gamePingsUpdated` | ✅ 已注册 | 保留 |
| `QHash<QString, QString>` | `Bot::launchSnapshotCaptured` | ✅ 已注册 | 保留 |
| `QHash<QString, QPointer<QTcpSocket>>` | `NetManager::updateProgressResponse` | ✅ 已注册 | 保留 |
| `QSet<QString>` | `Bot::readyStateChanged` / `gamePingsUpdated` | ✅ 已注册 | 保留 |
| `QPointer<Bot>` | `BotManager::createGame` / `resetGame` / `setIdle` 等 | ✅ 已注册 | 保留 |
| `QTcpSocket*` / `Client*` | `Client::sendTcpPacket` / `NetManager::preJoinDataReceived` | ✅ 已注册 | 保留 |
| `GameCreateInfo` / `PreJoinData` / `CommandSource` / `GameCreationStatus` / `DisconnectFlag` / `PingSearchMode` | `Bot::gameCreateInfoChanged` / `gameCreateSuccess` / `gameCreateFail` 等 | ✅ 已注册 | 保留 |
| `Protocol::BotState` / `GameState` / `PlayerState` / `PacketType` / `ErrorCode` / `CSUpdateProgressPacket` | `Bot::stateChanged` / `gameStateChanged` / `requestReportBotInfo` 等 | ✅ 双名已注册 | 保留 |

同时在 `main.cpp` 安装 `qInstallMessageHandler(qtMessageToLogger)`（带 `thread_local` 防重入保护，保留原 handler 转发），将 Qt 发出的 `qWarning` / `qCritical` 全部写入 War3Bot 日志。

---

## 4. 真机验证步骤（由 Claude 执行）

> 前提：按 §1 合入两仓库补丁、编译并同步至 `C:\War3Run`，本地启动 `bnetd (:6112)` → `War3Bot (:6116)` → `War3Launcher`。所有脚本仅连 `127.0.0.1`。

### 4.1 新旧兼容验证
1. **新 Bot + 新 Launcher**：正常建房、`/roomset` 改名改密码、开局；确认 Launcher `room_manager` 日志打印 `🆔 [RoomId变更] 0x0 -> 0x...`，且 `/roomset` 后 `roomId` 不变。
2. **旧端兼容（`fake_player.py` 不带 `--room-id`，发 321B 旧包）**：
   ```powershell
   $env:WAR3BOT_APP_SECRET = "<本地签名密钥>"
   python D:\Qt\workspace\War3Analysis\tools\fake_player.py interactive --user FakeLegacy --client-id cid-legacy
   # 交互输入（默认 roomId=None 即 321B 旧包）：
   cmd /host -ap LegacyRoom
   cmd /roomset -rd LegacyRoom2
   cmd /unhost
   ```
   **预期**：War3Bot 正常接收 321B 包并按阶段 1 会话路由执行成功，响应打印 `roomId=0x...`。

### 4.2 过时指令被 `ERR_ROOM_EXPIRED` (37) 拒绝
1. 使用 `fake_player.py` 交互模式自己建房并记录首次 `roomId`（记为 `R1`，例如 `0x00010001`）：
   ```powershell
   python D:\Qt\workspace\War3Analysis\tools\fake_player.py interactive --user FakeOwner --client-id cid-fake-owner
   # 交互输入：
   cmd /host -ap RoomOne
   # 观察 [RECV] S_C_MESSAGE code=1 ... roomId=0x00010001 (记录为 R1)
   cmd /unhost
   # 等待 Bot 回到空闲后重建房（或同一 Bot 重建得到 R2 = 0x00010002）：
   cmd /host -ap RoomTwo
   # 携带旧的 R1 发送 /roomset：
   roomid 0x00010001
   cmd /roomset -rd StaleHack
   ```
2. **预期**：
   - `fake_player.py` 收到 `[RECV] S_C_ERROR ... code=37 ...`（`ERR_ROOM_EXPIRED`）；
   - `War3Bot` 日志打印 `⏭ [过时指令] 拒绝玩家 FakeOwner ... | 包携带 roomId=0x10001 != 当前会话 roomId=0x...`；
   - `RoomTwo` 名称与模式未被修改；
   - 随后仍带着旧 `roomid 0x00010001` 发送 `cmd /leave`，预期日志打印 `ℹ [过时指令放行/leave]` 并正常离开当前房间（验证 `/leave` 例外自愈）。

### 4.3 Launcher 丢弃过时下行回包
- **自然场景**：房主快速解散旧房并建新房时，若旧房延迟的 `MSG_HOST_UNHOST_GAME` 到达，Launcher `server_message` 日志打印 `⏭ [过时消息] 丢弃旧房间 S_C_MESSAGE (code=5, packetRoomId=0x... != currentRoomId=0x...)`，当前新房状态不受影响。
- **可控构造方式**：若本地回环延迟太低不易自然复现，可在真机 Launcher 建房后观察日志得到 `currentRoomId = R2`，再由本地测试断点/延迟注入或用 `fake_player` 配合重放一个 `code=5`（`MSG_HOST_UNHOST_GAME`）且尾部 `roomId = R1 != R2` 的下行包，验证 Launcher 丢弃并保持新房状态。

### 4.4 F-1 与 F-3 验证
- **F-1**：重启本地 `bnetd`，查看 `War3Bot` 日志无 `[QtWarning] QObject::connect: Cannot queue arguments of type 'QVector<GameListInfo>'` 或 `SocketError` 投递告警。
- **F-3**（若合入 `2d-f3`）：Launcher 大厅显示房间列表时停掉本地 `bnetd`，确认大厅房间列表立即清空；重启 `bnetd` 重连后列表自动恢复查询。
