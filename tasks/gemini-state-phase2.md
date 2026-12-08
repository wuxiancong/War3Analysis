# Gemini 任务：状态管理重构 · 阶段 2（协议携带 roomId）—— 设计 + 补丁（不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-07
- 用户原话：「把阶段 2 也派给 Gemini」

## 背景与基准

- 阶段 0、1 已合入并通过实机测试。**先读** `analyses/war3-room-game-player-state-review.md` 第 6、8、9 节，以及 `patches/state-phase1/DESIGN.md`、`README.md` §6。
- **War3Bot**：提交 `a032714`，分支 `state-phase1`，工作区干净。
  - 阶段 1 的 `Bot::roomGeneration`（`std::atomic<quint16>`，跳过 0）已就位：`GameCreateInfo.generation`、`isStaleRoomEvent`、`PlayerSession.roomGeneration`。
  - Claude 在 1f 之外加了一行：`main.cpp` 中 `qRegisterMetaType<QAbstractSocket::SocketError>`。原因见第 9 节：此前 `Bot::socketError` 跨线程投递被 Qt 静默丢弃。
- **War3Launcher**：提交 `4f422fd`，分支 `axe-jungle-double-pull-hold`。**工作区里有别人未提交的改动**，至少涉及：
  - `Protocol.h`（+2 行：非 Qt `qint16` typedef 与 `LSC_CHECK_DISK_SPACE` / `LSC_ERR_DISK_SPACE_LOW`，与 Bot 侧已对齐）；
  - `managers/NetworkManager.cpp`（`setupServer` 与两处 `setIniCodec("UTF-8")`）；
  - `GlobalConfig.cpp`、`SettingsManager.cpp`、`MainUIFunction.cpp`、`DebugWorker.cpp`、`hooker/*`。
- **Launcher 补丁的 `orig` 取当前工作区文件**（含别人的改动），补丁不得改动、也不得紧贴那些行，确保 Claude 能只暂存自己的 hunk。

## 目标

阶段 1 只在 Bot 内部用 generation 丢弃过时事件。阶段 2 把房间身份带上线：

1. **Bot → Launcher**：凡是与房间相关的下行包都带 `roomId`。Launcher 记住"当前房间 roomId"，收到别的房间的迟到回包直接丢弃。
2. **Launcher → Bot**：房间指令带上 Launcher 认为的 `roomId`。Bot 发现与会话所在房间不一致时，拒绝执行（不再"按会话路由后照做"）。
3. **房名只用于显示**。路由、核对、丢弃都以 `roomId` 为准；`roomId == 0` 时退回阶段 1 的行为（兼容旧端）。

## 编码约定

- `roomId = (quint32(botId) << 16) | generation`，`quint32`，`0` 表示"无房间 / 旧端未携带"。
- `generation` 已跳过 0，所以有效 `roomId` 必不为 0。
- `botId` 必须 `< 65536`。请在 `BotManager` 分配 botId 处核实上限并在文档写明；超限时 `roomId` 记为 0 并打告警。
- 在 `Bot` 上提供 `quint32 currentRoomId() const`；`GameCreateInfo` / 中继信号已带 generation 的地方，用 `(id << 16) | cachedGen` 拼出。

## 线格式（不升级 `PROTOCOL_VERSION`）

- 只在**定长结构体尾部追加** `quint32 roomId`，靠 `header.payloadLen` 区分新旧：
  - 发送方总发新长度；
  - 接收方 `payloadLen >= sizeof(新结构)` 才读 `roomId`，否则视为 0。
- **先逐个核实**两端对每个要扩展的包的长度检查是 `>=` 还是 `!=` / `==`。
  - 已知：`War3Bot/src/netmanager.cpp` 大多是 `>=`，但 `CSRoomPingPacket` 是 `!=`（UDP，本阶段不碰）。
  - Launcher `NetworkManager.cpp:3485/3559/3582/3592` 是 `>=`。
  - 任何一端为严格相等的包，要么不扩展，要么先在同一补丁里改成 `>=` 并说明旧端兼容性。
- **变长包不扩展**（例如 `SCStartWar3Packet` 尾部是 JSON）。READY_LIST / GAME_PING_LIST 请先核实是否定长。
- `War3Bot/include/protocol.h` 与 `War3Launcher/Protocol.h` 的结构体必须**逐字节一致**，两边同一补丁里一起改。
- 候选扩展清单。请核实后定稿，并在 DESIGN 里列出最终清单与理由：
  - `SCMessagePacket`（S_C_MESSAGE / S_C_ERROR 共用）：非房间消息填 0。
  - `CSCommandPacket`：Launcher 填当前 roomId。
  - `SCCommandPacket`（ENTER_ROOM 等）。
  - `SCPreJoinRoomPacket`：成功时填目标房间 roomId。
  - `SCReportBotInfoPacket`：填该 Bot 当前 roomId。

## 子补丁

补丁目录：`D:\Qt\workspace\War3Analysis\patches\state-phase2\`，做法同阶段 1。
- 每层单独存 `orig\` / `new\` 快照，加 `git diff --no-index` 生成的 `.diff`。
- 子补丁允许按顺序依赖。
- 每个子补丁都必须能在前一个之上用 `git -C <仓库> apply --check -p2` 通过。

### 2a｜协议结构（War3Bot + War3Launcher）
- 两份 `protocol.h` 追加 `roomId` 字段。
- 新增错误码 `ERR_ROOM_EXPIRED`：取下一个未用值，两边同值，Launcher `NetworkManager.cpp` 错误文案表补一句"房间已变更，指令未执行"。
- 只改声明，不改逻辑；静态断言新 `sizeof`。

### 2b｜War3Bot 下行填充 + 上行校验
- **下行**：所有发送上述包的地方填 roomId。
  - 房间事件处理函数（`onBotGameCreateSuccess`、`onBotGameCancelled`、`onBotSocketError`、`onBotDisconnected`、prejoin 回包、`sendEnterRoomCommand`、READY / PING 若已扩展等）用**事件自带的 generation** 拼 roomId，不要现读 `bot->currentRoomGeneration()`。
  - 建议给 `NetManager::sendMessageToClient` 加一个默认参数 `quint32 roomId = 0`，避免改动几十个调用点。
- **上行**：`onBotCommandReceived` 拿到 `roomId != 0` 时，与路由到的会话 `(bot, roomGeneration)` 拼出的 roomId 比对。
  - 不一致：回 `ERR_ROOM_EXPIRED`，打 `⏭ [过时指令]` 日志，不执行。
  - `roomId == 0`：维持阶段 1 行为。
  - 对 `/leave` 网开一面：roomId 不一致但会话存在时，按会话执行离开。理由：离开总是安全的，且能自愈。请在 DESIGN 写明。
- prejoin：`CSPreJoinRoomPacket` 若也扩展 roomId（可选），用于"按 roomId 精确进房"；不扩展也可，请给出取舍。

### 2c｜War3Launcher 记录 + 丢弃
- `RoomManager`（或现有的房间状态持有者）新增 `currentRoomId`（主线程持有；NetworkManager 线程读取走既有的跨线程约定，参考第二、三批补丁的 `m_stateLock` 与 invokeMethod 守卫）。
  - 何时置位：建房成功（`MSG_HOST_CREATED_GAME` 或 ENTER_ROOM）、预加入成功、房主热交接（`MSG_ROOM_HOST_CHANGE` 等）时置位。
  - 何时清零：离开房间、解散、`cleanup` 时清零。
  - `/roomset` 热刷新：Bot 不增代数，roomId 不变。
- 发送 `C_S_COMMAND` 时填 `currentRoomId`。
- 接收房间范围的 `S_C_MESSAGE` / `S_C_ERROR` / `S_C_COMMAND`：`roomId != 0 && currentRoomId != 0 && roomId != currentRoomId` 时丢弃并打日志。
  - 请列出哪些 msg code 属于"房间范围"。
  - 例如 `MSG_HOST_UNHOST_GAME`、`MSG_ROOM_SETTINGS_CHANGED`、`MSG_HOST_LEAVE_GAME` 属于；全局消息不属于，不丢。
- 收到 `ERR_ROOM_EXPIRED`：提示文案，并按"已不在该房间"收尾。不弹多次，不卡"保存中"——参考阶段 0 `RoomComponent.qml` 的 `isSavingSettings` / `roomSettingsUpdateFailed` 处理。

### 2d｜阶段 1 实测遗留（与本阶段同处，顺手做）
- **F-1 元类型审计（War3Bot）**：
  - 列出所有跨线程（Bot / Client 在 worker，BotManager / NetManager 在主线程）信号的参数类型，逐一核对 `main.cpp` 是否已注册。
  - 已知 `Bot::gameListUpdated(QVector<GameListInfo>)` 中 `GameListInfo` 未注册，转发是信号到信号，日志看不出是否送达。
  - 补齐注册，在 README 附核对表。
  - 另外建议安装一个 `qInstallMessageHandler`，把 `qWarning` / `qCritical` 转进 War3Bot 日志，避免此类问题再次静默。若 Logger 已有对应接口则复用。
- **F-3 Launcher 房间列表（可选，单独子补丁 `2d-f3`）**：
  - `ClientManager` 与 bnetd 断开时清空 `m_currentRoomList`，并 `emit gameListUpdated(空)`。
  - 重连后按现有流程重新查询。
  - 注意 `m_roomListLocked` / warm-up 计时器的状态复位。

## 不做

- 不改 `PROTOCOL_VERSION`，不改 UDP 包（`CSRoomPingPacket` / `SCRoomPongPacket`）。
- 不做"服务端权威 roomSnapshot"与 Launcher `RoomPhase` 状态机（阶段 3）。DESIGN 里可写一段接口草案，不出代码。
- 不处理 E-18（同账号多端）策略、`Client::resetGame` 中途走继承房主的问题（F-2，留阶段 3）。

## 红线

- 不准修改 `D:\Qt\workspace\War3Bot`、`D:\Qt\workspace\War3Launcher` 下任何文件。
- 不准编译、不准启动程序、不准写入 git（只读 git 命令可以用）。
- 线程约束：
  - 会话表只在 BotManager 线程写；
  - worker 侧不读会话表；
  - 锁内不发信号、不调会加锁的函数；
  - Launcher 跨线程读写遵循第二、三批补丁的约定。
- `BotState` 等已上线字段的数值不变；新字段只能追加在尾部。
- 测试只连本地 `127.0.0.1`。不在任何文件里写入明文密钥（`fake_player.py` 继续走 `--secret` 或环境变量）。

## 交付物

1. `patches/state-phase2/DESIGN.md`：
   - 编码；
   - 最终扩展包清单，以及每个包两端的长度检查核实结果（文件:行）；
   - 新旧端四种组合（新 Bot / 旧 Bot × 新 Launcher / 旧 Launcher）的行为表；
   - 房间范围 msg code 清单；
   - `/leave` 例外的理由；
   - roomSnapshot 草案。
2. `patches/state-phase2/README.md`：补丁清单与顺序、两仓库的 `apply --check` 输出、F-1 元类型核对表、真机验证步骤。
3. 子补丁 2a、2b、2c、2d（以及可选的 2d-f3）。
4. `tools/fake_player.py` 同步升级（直接改原文件即可）：
   - 发送 `C_S_COMMAND` 支持 `--room-id`；
   - 解析下行包尾部的 roomId 并打印。
   - 用于复现"旧 roomId 的指令在重建房后被 `ERR_ROOM_EXPIRED` 拒绝"。

## 真机验证建议（写进 README，由 Claude 执行）

1. **新旧兼容**：新 Bot + 新 Launcher 正常建房、改设置、开局；`fake_player` 不带 roomId（等价旧端）发指令，行为同阶段 1。
2. **过时指令**：
   - 建房得到 roomId=R1，`killgame` 后在同一 Bot 重建得到 R2；
   - `fake_player` 以房主身份带 R1 发 `/roomset`；
   - 预期回 `ERR_ROOM_EXPIRED`，房间不变。
   - 注：fake 无法冒充真房主的 clientId 时，改为 fake 自己 `/host` 建房后重建，再带旧 roomId 发指令。
3. **Launcher 丢弃过时回包**：
   - 在旧房 `MSG_HOST_UNHOST_GAME` 迟到场景下，Launcher 日志出现丢弃记录，当前房间状态不变。
   - 若无法自然构造，写明用 `fake_player` 如何构造。
4. **F-1**：重启 bnetd，Bot 日志能看到 `gameListUpdated` 送达（或对应接收方日志），无 Qt 投递告警。
