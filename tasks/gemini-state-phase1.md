# Gemini 任务：状态管理重构 · 阶段 1（War3Bot 玩家会话表）—— 设计 + 补丁（不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-07
- 用户原话：「把阶段 1 也派给 Gemini」

## 背景与基准

- 阶段 0 已经合入并通过实机测试。
  - War3Bot：提交 `0ef17bf`，分支 `state-phase0`，工作区干净。
  - War3Launcher：提交 `4f422fd`。
  - 结果与 Claude 的额外修改见 `analyses/war3-room-game-player-state-review.md` 第 7 节。**先读第 6、7 节**，以及你的清点报告 `analyses/war3-state-inventory.md`。
- 阶段 0 里 Claude 改动了你补丁以外的地方（以 `0ef17bf` 为准）：
  - `bot.cpp` 的 `reconnectToHost` 改为不限次数的指数退避，单次最长 30 秒，加了 `m_reconnectPending`；
  - `afterDisconnected` 和 `afterSocketError` 的大厅态分支都会自动重连。
- **本阶段只改 War3Bot**（`D:\Qt\workspace\War3Bot`），**补丁基准为 `0ef17bf`**。
- 只有 C 小节允许改 `War3Launcher/Protocol.h` 与 `War3Bot/include/protocol.h` 之间的漂移，而且只准对齐，不准改布局。
- 协议不加 `roomId`（那是阶段 2），但本阶段引入的 `roomGeneration` 要能在阶段 2 直接拼成 `roomId = botId << 16 | generation`。

## 目标

1. 「玩家在哪个房间、什么角色」只有**一份真相**：`BotManager` 的玩家会话表。其他索引都由它派生，或在同一个函数里同步维护。
2. Bot 回传的房间生命周期事件带上**局次号 `roomGeneration`**。上一局迟到的事件一律丢弃，不再靠「删之前看值」做补丁式防护。
3. `BotState` 的「连接」与「房间阶段」两层语义用语义明确的谓词表达，删除 `isUnderway()` 这类歧义函数。
4. 顺带清掉清点报告里 War3Bot 侧、和上面改动同一处的遗留问题（见 1e）。

## 红线

- **不准修改** `D:\Qt\workspace\War3Bot`、`D:\Qt\workspace\War3Launcher` 下任何文件，不准编译、不准启动程序、不准写入 git（只读 git 命令可以用）。
- 补丁目录：`D:\Qt\workspace\War3Analysis\patches\state-phase1\`。
  - 做法与阶段 0 相同：`orig\` / `new\` 加 `git diff --no-index`。
  - 本阶段的子补丁**允许按顺序依赖**（1b 依赖 1a，以此类推），但每个子补丁必须能在前一个之上用 `git -C D:\Qt\workspace\War3Bot apply --check -p2` 通过。
  - 请给每一层单独存一份 `orig` / `new` 快照，例如 `1a\orig`、`1a\new`、`1b\orig`（= `1a\new`）……
- **线程**：BotManager 在主线程，`Bot` / `Client` 在 worker 线程（`moveToThread`）。
  - 会话表只在 BotManager 线程写。
  - worker 侧不准直接读会话表，需要的数据通过排队信号或快照传过去。
  - 锁内不准发信号、不准调用会加锁的函数。
- **协议不变**：
  - `S_C_REPORT_BOT_INFO.botState` 等上线字段必须保持现有 `BotState` 数值。Launcher 的 `AiControlManager.cpp:3155,3395,3421` 依赖 `BotState::Idle`。
  - 如果你内部拆了枚举，上线前要映射回原值。
- 编码 UTF-8，保留原换行符（CRLF）。日志风格沿用现有的树形中文日志。
- 不改与本阶段无关的代码，不重新排版。

## 子项

### 1a `1a-drop-client-map-copies.diff` —— 删除 Client 侧死副本

- 删除 `include/client.h:1072-1080` 的 7 张映射副本，以及 `Client` 侧的写入槽（`client.cpp:9294-9342`）、`estimateMemoryUsage` 中的统计。
- 删除 `BotManager` 的 `memberClientIdMapChanged` / `memberUserNameMapChanged` / `owner*MapChanged` 等信号，连同所有 `emit` 和 `connect`（`client.cpp:182-185`）。
- 在 README 里列出删除前「零业务读取」的证据（grep 结果）。

### 1b `1b-room-generation.diff` —— 局次号

- 给 `Bot` 加 `quint16 roomGeneration`（跳过 0，回绕）。在「开一个新房间」的**唯一入口**自增：找出 `setupGameInfo` / `onBotCreateGame` / 热刷新 `/roomset` 中哪个是真正的新局起点，并说明热刷新**不**自增的理由。
- 在 `GameCreateInfo` 里保存当前局次。
- 从 `Bot` 发给 `BotManager` 的房间生命周期信号都带上 `generation`，至少包括：
  - `gameCreateSuccess / gameCreateFail / gameCancelled / gameStarting / gameStarted`；
  - `playerJoined / playerLeft / visualHostLeft / roomHostChanged / disconnected / socketError`；
  - `gameStateChanged / gameLoadedSelf`。
- `BotManager` 各个槽开头统一调用 `isStaleRoomEvent(bot, generation, where)`。过期事件只打日志、直接返回。
  - 注意：`disconnected` / `socketError` 涉及连接层（重连），要分开处理。连接层动作照常执行，只丢弃其中「房间」部分。

### 1c `1c-player-session.diff` —— 玩家会话表（核心）

- 新增结构，名字可自定，写清楚各字段：

  ```cpp
  struct PlayerSession {
      QString clientId; QString userName;
      QPointer<Bot> bot; quint16 generation;
      enum Role { Owner, Member } role;
      QString roomName;
  };
  QHash<QString /*clientId*/, PlayerSession> m_sessions;
  QHash<QString /*lower userName*/, QString /*clientId*/> m_sessionByUser;
  QHash<QString /*lower roomName*/, QPointer<Bot>> m_roomNameToBot; // 保留，但只由会话 API 维护
  ```

- 提供**唯一**的写接口，例如 `bindOwner(bot, cid, user)`、`bindMember(bot, gen, cid, user)`、`unbind(cid, bot, gen, where)`、`unbindRoom(bot, gen, where)`、`renameRoom(bot, old, new)`。
  - 所有 `unbind` 都要校验 `(bot, generation)`。
  - 所有现有的 `register/unregisterHostBotMapping`、`onBotPlayerJoined/Left` 映射代码、`/roomset` 改名代码都改成调用这些接口。
- `m_owner*ToBot` / `m_member*ToBot` 6 张表**删除**；`findBotBy*` 改为查会话表。
  - `m_ownerClientIdToClient` 等 `*ToClient` 表如果确实有业务读取（`getClientByRoomOrHost`），改成从会话表加 `bot->client` 推出来；做不到就说明。
- `NetManager` 的 `PlayerState`：本阶段**不搬家**，但 BotManager 里所有 `setPlayerState` / `unlockPlayerCreating` 调用都要收口到会话 API 内部。也就是说，玩家状态只在会话绑定 / 解绑时同步改，并且只在 `(bot, generation)` 匹配时才改。列出收口前后每个调用点的对应关系。
- 指令路由 `onBotCommandReceived`：按清点报告 A6 改为「房主指令按 Owner 会话找，成员指令按 Member / Owner 会话找」。数据包里的 `roomName` 只用于校验和日志，不再作为第一路由依据。
  - 要求：`/roomset`、`/unhost`、`/start`、`/swap`、`/rkick`、`/rban`、`/open`、`/close`、`/hold`、`/comp`、`/latency` 都按 Owner 路由。
- 同一账号多个 clientId（清点报告 E-18）：本阶段只要求会话表能检测到这种冲突，并打 WARNING 日志。拒绝策略留给用户决定，在 README 里给出两种可选方案即可，不实现。

### 1d `1d-state-predicates.diff` —— 状态谓词

- 在 `Bot` 上提供语义明确的谓词，并替换全部手写组合（清点报告 A2 表中的每一行）：
  - `isConnectedToBnet()`：已连接到战网；
  - `isInLobbyPhase()`：空闲或已认证、可接新任务；
  - `hasRoom()`：`Creating / Reserved / Waiting / Starting / Loading / Started`；
  - `isGameLaunched()`：`Starting / Loading / Started`；
  - `isClosingRoom()`：`Finishing`。
- 删除 `isUnderway()`。逐个说明它原来的调用点替换成了什么，以及行为有没有变。
- 删除死状态 `Loading` 的使用前，先确认它在线上协议里没有被 Launcher 解读。如果有，保留枚举值，只是内部不再引用。
- `botStateToString` 补齐所有分支。

### 1e `1e-leftovers.diff` —— 同处遗留问题

逐个修复，并写明位置：

- **E-14**：`m_roomNameToBot` 无锁读写；`cleanupGhostRooms` 在遍历中修改容器（迭代器失效）。
- **E-16**：`afterSocketError` 对 `Creating / Reserved / Waiting` 只切到 `Disconnected`，没走 `resetGame`，导致映射泄漏。改成走 `resetGame`，并通知房内玩家；之后按大厅态规则重连。
- **E-17**：`onBotSocketError` 缺 `Started` 分支，玩家 `PlayerState` 一直卡在 `InGame`。
- **E-20**：`main.cpp:1080, 1184` 在主线程直接操作 `Bot`。改为排队调用，或删掉这条控制台命令，二选一并说明理由。
- **E-29**：死状态 `Loading` / `botStateToString` 缺分支（如果 1d 已处理，这里注明即可）。

### C. 协议头漂移（可选，单独补丁 `c-protocol-drift.diff`）

- 把清点报告 C1 列出的 2 处漂移，从 `War3Launcher/Protocol.h` 对齐到 `War3Bot/include/protocol.h`（只在 Bot 侧补缺），不改结构体布局。

### T. 第二客户端测试工具（强烈建议）

阶段 0 有几个场景本地测不了，因为没有第二个玩家：非房主 `/unhost`、成员超时、成员 `/leave`、旧房迟到事件。

`War3Bot/test/tcp.py` 已经能构造 W3GS `REQJOIN`（0x1E）。请写 `War3Analysis/tools/fake_player.py`（**放在 War3Analysis，不放进仓库**），要求如下：

- 控制通道（Bot `:6116` TCP，`PacketHeader` 魔数 `0xF801`）：
  - 能完成 `C_S_REGISTER`；
  - 能发 `C_S_COMMAND`（任意指令文本 + 房名）；
  - 能发 `C_S_PREJOINROOM`；
  - 能打印收到的 `S_C_MESSAGE` / `S_C_ERROR`；
  - 能停止心跳，模拟超时。
- W3GS 通道：根据 Bot 回传的 `SCPreJoinRoomPacket` 连接房间端口，发 `REQJOIN` 进入槽位；能主动断开，模拟成员离开。
- **默认地址必须是 `127.0.0.1`。** 不准连任何远程地址（`tcp.py` 里默认的远程 IP 不准沿用）。账号从命令行参数传入，脚本里不写明文密码。
- 写清楚怎么用它复现以下场景：A5 (a)–(d)、E-5（非房主 `/unhost`）、E-6（成员超时）、成员 `/leave`。
- 如果某个包的格式你不确定（例如 `C_S_REGISTER` 字段），写成「推测」并标出要核对的源码位置，由 Claude 实测时修正。

## 交付

```
patches\state-phase1\
  DESIGN.md        —— 会话表与局次号的设计：数据结构、写接口、线程模型、迁移前后对照表、风险
  README.md        —— 每个补丁改了什么、行为前后对比、实机验证方法；--check 输出
  1a\ 1b\ 1c\ 1d\ 1e\ （各含 orig\ new\ 与 .diff）
  c-protocol-drift.diff（可选）
War3Analysis\tools\fake_player.py
```

- `DESIGN.md` 要给出「改造后全部写点」清单，证明会话表之外再没有地方写玩家与房间的归属关系。
- `README.md` 末尾列出本阶段**没有**处理、留给阶段 2 / 3 的条目。
