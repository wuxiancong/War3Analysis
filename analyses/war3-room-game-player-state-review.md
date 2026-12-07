# War3Launcher / War3Bot 房间·游戏·玩家状态管理审查（初稿）

- 模型：Claude（Opus 5.5）
- 时间：2026-12-07
- 目的：用户要求审查 Launcher 与 Bot 的房间 / 游戏 / 玩家状态管理是否合理，并与 Gemini 一起规划重构。
- 触发：第三批跨线程实机测试中，房主在 `start hold` 房间里点「编辑房间设置」，被拒绝并弹出「游戏已经开始」。
- 命名：`War3Bot` 源码 `D:\Qt\workspace\War3Bot\src`；`War3Launcher` 源码 `D:\Qt\workspace\War3Launcher`。
- 本稿是 Claude 的快速通读。逐行清点交给 Gemini（任务 `tasks/gemini-state-management-review.md`）。

## 0. 触发问题的直接原因（已确认）

`War3Bot/src/bot.cpp:241`：

```cpp
bool Bot::isUnderway() const {
    return state == Creating || Reserved || Waiting || Starting || Loading || Started;
}
```

`isUnderway()` 的意思是「房间被占用」，范围包含 `Waiting`，也就是正常等人的房间。

`botmanager.cpp:2499` 的 `/roomset` 却把它当作「已开局」来判断：

```cpp
if (bot->isUnderway() || state == Starting || state == Started || state == Loading) → ERR_GAME_STARTED
```

结果：**任何房间都改不了设置**，所以 `/roomset` 从来没有成功过。这跟第二、三批跨线程补丁无关。

同一个函数在别的地方也有语义混用：

- `botmanager.cpp:2286`：`!isUnderway() || Waiting || Reserved` 等价于「未开局」。写法绕，但结果碰巧是对的。
- `botmanager.cpp:1482`、`bot.cpp:793`：待核对。

## 1. 根本问题：没有房间 ID，房间名就是主键

- 协议里所有指向房间的地方都只用名字：`Protocol.h` 中 `CSCommandPacket / CSPreJoinRoomPacket / CSStartWar3Packet / CSUpdateProgressPacket / SCReportBotInfoPacket / SCMatchAssignPacket` 都是 `char roomName[32]`。全程没有 roomId，也没有局次号。
- Bot 的 `m_roomNameToBot` 以小写房名为键。`insert` 会**静默覆盖**同名房间（测试一直复用 `AI_DEBUG`）。
- Launcher 收到服务端状态推送后，靠「房名 == 我的当前房名」判断是不是自己的房间（`NetworkManager.cpp` 约 5755 的 `isTargetingMyRoom`）。
- 改房名 `/roomset` 等于「改主键」。Launcher 在服务端确认前就先改了本地房名（`RoomManager::updateGameRoomSettings` 先 `setRoomName(new)` 再发指令），所以指令包里带的是**新名字**。Bot 按房名找不到房间，只能退回按 clientId 去成员表查。
  - 这个顺序在补丁之前就存在（`fd4e7a0~1` 已是如此）。

## 2. War3Bot：「玩家在哪个房间」有多份真相

| 存放位置 | 键 | 写入点 |
|---|---|---|
| `m_ownerClientIdToBot` / `m_ownerHostNameToBot` | 房主 clientId / 名字 | `registerHostBotMapping`（约 1010） |
| `m_memberClientIdToBot` / `m_memberUserNameToBot` | 成员 clientId / 名字 | 建房时插入房主（1025/1040）；`onBotPlayerJoined`（3322） |
| `m_roomNameToBot` | 房名 | 1053、2532 |
| `m_ownerClientIdToClient` | clientId | — |
| `NetManager` 的 `PlayerState` + 房名 | clientId | `setPlayerState`（12 处）、`unlockPlayerCreating`（19 处） |
| `Bot` 自身的玩家槽位 | — | `Client` 线程 |
| `Client` 线程里的映射副本 | — | `memberClientIdMapChanged` 等信号把整张表复制过去 |

问题：

1. **删除不校验值**：`unregisterHostBotMapping`（1208/1230）和 `onBotPlayerLeft`（3371/3376）直接按 key `remove`。
   - 后果：旧房间迟到的「离开」事件会把玩家在**新房间**的映射一并删掉。killgame 后立刻重建房间，正好是这个时序。
   - 应改成「值等于本 bot 才删」（compare-and-remove）。
2. **插入不校验冲突**：同名房间或同一玩家进了第二个房间，都会直接覆盖，也不打日志。
3. **多张平行表加跨线程副本**：没有一个统一入口保证这几张表彼此一致；`Client` 线程手里还有旧副本。
4. **找房间的优先级不对**：`onBotCommandReceived` 依次按「房名 → 成员 clientId → 成员名 → 忙碌 bot」查找。
   - `/roomset`、`/unhost`、`/swap` 这类只有房主能用的指令，应该先按房主身份查。
5. **`BotState` 身兼两职**：同一个枚举既表示机器人连接状态（`Unregistered … Authenticated / Idle`），又表示房间阶段（`Creating … Finishing`）。各处判断「是否开局」时各写各的集合，见第 0 节。
6. **玩家在对局中离开**（`/leave` 的 `else` 分支，约 2310）：只做了 `disconnectPlayer`。成员映射要等 `playerLeft` 事件才删除，而它什么时候到不确定。

## 3. War3Launcher：一组彼此独立的 bool，而不是状态机

`RoomManager` 里与房间 / 游戏有关的布尔量：

- `m_isCreating`、`m_isJoining`、`m_isInRoom`、`m_isInGame`、`m_isOnHost`、`m_isCreateProcessing`、`m_isGameRunning`、`m_isWar3Exiting`、`m_isLaunchFailed`、`m_isEditingSettings`、`m_isVerifyingMap`、`m_isVersionSwitching`；
- 再加上 `RoomLaunchState` 里的 `m_launching`、`m_gameConnection`、`m_pendingDisconnect`、`m_replacingSlot`。

另外还有几份状态：

- `NetworkManager` 有一张**按房名索引的 `GameState` 表**（`setGameState` / `clearGameState`，12 处清理），另有 `m_isLaunchProtecting`、`m_isBotSwitching`、`m_isPendingCustom`、`m_registrationState`。
- `IpcManager` 也有一个 `m_isLaunchProtecting`，和 `NetworkManager` 那个重复。

这些量的写入来源很分散：

- `setIsInGame` 有 11 处调用，来源包括服务端推送（`NetworkManager` 5787–5826）、W3GS 收包（`RoomManager` 1334）、QML 选英雄阶段（`RoomComponent.qml` 2210/2251/2262）和 `cleanup`。
- `setIsInRoom` 有 7 处，来源包括 W3GS、服务端推送和 AiControl。

问题：

1. **非法组合无人阻止**：例如 `isInGame && !isInRoom`，或 `isLaunching && isEditingSettings`。各处只能靠「先 set A 再 set B」的顺序来维持。
2. **同一事实多份真相**：「是否在对局中」同时由 Bot 推送、W3GS 收包和 QML 推断，谁最后写谁说了算。
3. **乐观更新没有回滚**：`/roomset` 先改本地状态。Bot 拒绝后，本地房名、模式、密码、`expectedHostRoomName` 都没有恢复。
   - 实机日志 11:14 显示大厅标题已经回到 `[AP83] AI_DEBUG`，可见本地与服务端短暂不一致。
4. **QML 直接写业务状态**：`RoomComponent.qml` 调用 `RoomManager.setIsInGame(true, …)`，视图层在驱动状态。

## 4. 重构方向（草案，待与 Gemini 清点结果合并）

- **阶段 0｜热修（可立即做，小改）**
  - Bot `/roomset` 改用明确的状态集合 `{Starting, Loading, Started, Finishing}`。
  - Bot 所有映射删除改成 compare-and-remove。
  - Launcher `/roomset` 包里带**旧**房名；收到 `MSG_ROOM_SETTINGS_CHANGED` 后才改本地，失败时回滚。
- **阶段 1｜Bot 玩家会话表**
  - `BotManager` 只维护一张 `clientId → PlayerSession{botId, role(Owner/Member), roomGeneration, PlayerState}` 的表，作为唯一真相。房名、用户名索引都从它派生。
  - 拆开 `BotState`：连接状态和房间阶段分成两个枚举，或者至少提供 `isInLobbyPhase()` / `isLaunchedPhase()` 这类语义明确的谓词，删除 `isUnderway()` 的歧义用法。
- **阶段 2｜协议加 roomId**
  - `roomId = botId << 16 | generation`，每次建房自增。所有房间包和状态推送都带上它；房名只用于显示。
  - 需要协议版本号升级，Launcher 和 Bot 同时发布。
- **阶段 3｜Launcher 状态机**
  - `RoomManager` 改用单一 `enum class RoomPhase { Lobby, Creating, Joining, InRoom, Launching, Loading, InGame, Exiting }`，加上正交的 `isHost`。
  - 原来那些 bool 改成从 phase 派生的只读 `Q_PROPERTY`，保证 QML 兼容。
  - 所有迁移走同一个 `transition(from, to, source)` 并校验合法性；非法迁移只打日志、不执行。
  - QML 不再直接写 `setIsInGame`，改为发意图信号。

## 5. 分工建议

- **Gemini**：逐行清点。
  - 两个工程里所有状态写点（文件:行号、线程、触发事件）；
  - 实际发生的状态迁移表；
  - 能到达的非法组合与竞态时序；
  - 所有 `isUnderway()` / `isOccupied()` 调用的语义核对。
  - 只出报告，不改代码。
- **Claude**：
  - 阶段 0 热修与实机验证；
  - 根据 Gemini 清单定稿阶段 1–3 的设计；
  - 分阶段实施，每阶段单独提交、单独实机测试。

## 6. Gemini 清点结果复核与合并方案（Claude，2026-12-07）

Gemini 报告：`war3-state-inventory.md`。Claude 已对照源码抽查其中的高危结论。

**已确认属实**：

- `bot.cpp:432`：`afterGameCancelled` 内部调用了 `resetGame`（`:957`），随后 `emit gameCancelled(gameCreateInfo.…)` 发出去的是已清空的值。
- `botmanager.cpp:3816`：`/unhost` 在任何校验之前就先 `unlockPlayerCreating(Lobby)`。
- `botmanager.cpp:4278-4291`：`onBotClientExpired` 用 `bot->gameCreateInfo`（房主信息）去清映射；不调用 `resetGame` 或 `unhost`。
- `bot.cpp:1457`：连接时写的是 `Unregistered`。
- `bot.cpp:1053-1060`：`Connecting` 状态出错后调用 `reconnectToHost()`，而后者在 `:671` 要求 `state == Disconnected`，条件不成立，于是永远不会重连。
- `bot.cpp:793`：`!isUnderway()` 时直接 return，吞掉真实的断线。
- `NetworkManager.cpp:5823-5825` 加上 `RoomManager.h` 中的 `fail(false)`：`fail(false)` 调用 `reset()`，把刚 `confirmHandover` 置上的 `m_gameConnection` 清掉了。
- `NetworkManager.cpp:7499`：`/host` 查重用的是短房名（`AI_DEBUG`），表里的键带 `[MODE]` 前缀，查重永远查不到。

**有出入**：

- `GAME_STATE_FINISHED` 的 `cleanup(false)` 被拦截后，状态并不是「永久卡死」：war3 退出时 `RoomManager.cpp:314` 会执行 `cleanup(true)`。实际影响是，从对局结束（计分画面）到 war3 退出这段时间，状态一直停在局内。
- 其余条目（A3 无锁读、A5 竞态、B4 非法组合）未逐条复核。实施时按条验证。

**采纳 Gemini 的修订**：

- 阶段 2（roomId）不升级 `PROTOCOL_VERSION`，改为在 TCP 结构体尾部追加 `quint32 roomId`，靠 `payloadLen` 区分新旧，实现兼容。`SCStartWar3Packet` 尾部是变长 JSON，不能追加。
- 阶段顺序：阶段 1 内部先引入 `roomGeneration`，worker 回传的信号都带上它，过期事件直接丢弃。阶段 2 放在阶段 3 之前。
- 阶段 3 的 `RoomPhase` 精简为 `{Lobby, Creating, Joining, InRoom, Launching, InGame}`，`isHost`、弹窗状态、`isWar3Running`、`isWar3Exiting` 保持为独立字段。
- 阶段 1 直接删除 `Client` 侧 7 张无人读取的映射副本。

**阶段 0 扩充后拆成两部分**：

- **0a｜War3Bot**：
  - `/roomset` 与 `/leave` 的「已开局」判断改成显式状态集合；
  - `gameCancelled` 先缓存参数再 reset；
  - `/unhost` 先校验房主身份、再解锁；
  - `onBotClientExpired` 区分房主和成员，房主过期时执行 `resetGame`；
  - 4 处盲删改为 compare-and-remove；
  - 连接状态机修 3 处（`:1457`、`:793`、`:1053`）。
- **0b｜War3Launcher**：
  - `GAME_STATE_STARTED` 不再清掉 `m_gameConnection`；
  - `/host` 查重改用完整房名；
  - `/roomset` 包里带旧房名，等 `MSG_ROOM_SETTINGS_CHANGED` 到达后才改本地，出错时回滚，设置弹窗要能看到结果。

## 7. 阶段 0 实施与实机结果（Claude，2026-12-07）

Gemini 的 9 个补丁（`patches/state-phase0`）全部应用。Claude 在应用时追加了以下修改：

- **War3Bot `bot.cpp`**：
  - 大厅态真实断线后自动重连，两处入口都补上：`afterDisconnected` 的 `!isUnderway()` 分支和 `afterSocketError` 的「大厅中断」分支。
  - 实测证实只改前者不够：bnetd 断开时先到的是 `socketError`，随后到的 `disconnected` 会被当成过期信号忽略。
- **War3Bot 重连策略**：去掉「最多 5 次」的上限，改为指数退避（`(500+id*100)·2^n`，单次最长 30 秒），并加 `m_reconnectPending`，避免重复调度。
- **War3Launcher `RoomComponent.qml`**：
  - 设置弹窗先进入「保存中」再调 C++。否则本地校验失败时同步发出的失败信号会被漏接，只能等 5 秒超时。
  - 失败提示统一由 C++ `showMessage` 弹出，避免重复弹窗。
  - 建房弹窗的房名预览在房间内不再写 `RoomManager.roomName`。原因：改设置时写 `sendName` 会经绑定触发预览，把当前房名改成「旧模式+新名」，`/roomset` 就带错了路由房名。这个问题补丁之前就存在，阶段 0 的测试把它暴露出来了。
- **War3Launcher `RoomManager.cpp`**：本地校验失败时恢复原来的 `showMessage`。

实机结果（本地 bnetd + Bot + Launcher，`-tester Claude`）：

| 场景 | 结果 |
|---|---|
| 房主改设置 `[AP83] AI_DEBUG` → `[RD83] RenameTest`（带密码），再改为 `RenameTest2`（清除密码） | ✅ 包内路由房名都是当前旧名；本地房名只在 `MSG_ROOM_SETTINGS_CHANGED` 到达后才改；弹窗自动关闭；Bot 无报错 |
| 正常开局 | ✅ `game_launch.log` 出现「启动流程正常完成 (保留游戏连接接管标记)」 |
| 局中 killgame 后立刻 `start hold` 重建同名房 `[AP83] AI_DEBUG` | ✅ 没有被 `[Host拦截]` 拦下，建房成功 |
| bnetd 停约 30 秒再启动 | ✅ TestBot01–10 在 bnetd 恢复后约 35 秒内全部回到空闲；之后建房成功 |

未覆盖：

- `/roomset` 的服务端拒绝路径：本地状态检查会先拦下，单人场景构造不出来。
- 非房主 `/unhost`、成员超时：都需要第二个客户端。

新发现（留到后续阶段）：

- killgame 后 `/leave` 包里带的是陈旧的 `m_lastRoomName`（即清点报告 E-26）。Bot 改按成员 clientId 兜底，所以仍然找对了房间。
- 房间阶段（`Creating/Reserved/Waiting`）的 socket 断线依然不 reset、也不重连（E-16）。

## 8. 阶段 1 补丁复核（Claude，2026-12-07）

基线 War3Bot `0ef17bf`，按 1a→1b→1c→1d→1e→c-protocol-drift 叠加，全部可应用；Release 编译通过，0 警告。9 文件 +820/−1001。

**结论：方向正确，修 1 处必修问题后可合入实测。**

### 必修
- **M-1（E-16 新回归）**：`Bot::afterSocketError` 在 Creating/Reserved/Waiting 分支里先 `resetGame(...)`，再由中继发 `socketError`。`resetGame` → `Client::resetGame` 会清空玩家表。之后 `BotManager::onBotSocketError` 用 `bot->client->getPlayers()` 收集成员 clientId，结果只剩房主，**普通成员收不到 UNHOST，NetManager 状态停在 InRoom**，正是"已在游戏中"那一类 bug。
  - 修法：在中继里、调 `afterSocketError` 之前，抓一次 `client->getClientIdsInRoom()` 快照，随 `socketError` 信号带出。或者 E-16 分支先不 reset，等 BotManager 通知完成员后再 `emit resetGame`。
  - `afterDisconnected → resetGame(true)` → `onBotDisconnected` 也有同样的顺序问题，属于旧问题，顺手一起修。

### 建议（不阻塞）
- **S-1**：`unbindRoom(bot, expectedGen)` 删 `m_roomNameToBot` 时不看 generation。若传入的 gen 不等于 `bot->currentRoomGeneration()`，应只清会话、不动房名。目前调用方都先做了 stale 检查，属于防御性加固。
- **S-2**：`cleanupGhostRooms` 第 5 条（映射键与当前房名不一致）调用 `unbindRoom(bot, 0)` 时，会把该 Bot **当前房间**的会话一起清掉，并把当前房主解锁回 Lobby。这是旧逻辑原样搬过来的；1c 有了 `renameRoom` 后陈旧键不该再出现。建议这一情况只删这个键。
- **S-3**：控制台 `start` 改为走 `BotManager::startGame` → `Client::onClientStartGame(isRunningDebugMode=true)`，会经过 `checkStartCondition`，已不是原来那种无条件强开。只影响调试命令，记录在案即可。
- **S-4**：`fake_player.py` 文件头示例写的是 `--host "HostA"`，应为 `--host-name`（`--host` 是 War3Bot 地址，会被回环检查拦截）。README 写的是对的。

### 已核对、无问题
- generation 在 3 个派发入口 `advanceRoomGeneration` 递增，`/roomset` 热刷新不递增。中继在调 `after*` 之前缓存 `cachedGen`，`resetGame` 清掉 `gameCreateInfo` 不影响已缓存的值。
- `onBotDisconnected` / `onBotSocketError` 中，连接级处理（日志、批量断线告警）不受 gen 影响，房间级处理才按 gen 过滤。
- 会话 API 都在锁内只改表；`syncPlayerStateForRoom` 的读锁在调用 NetManager 之前就释放了。没有在锁内发信号。
- 谓词定义：`isInLobbyPhase` = Creating/Reserved/Waiting（指"房间大厅"阶段），`isGameLaunched` = Starting/Started。`Loading` 状态全仓无人写入，去掉后行为不变。`isOccupied` 与旧实现等价。
- 命令路由：房主命令只走 Owner 会话（含 Creating/Reserved 兜底）；成员发房主命令回 `ERR_NOT_ROOM_HOST`；`roomName` 只用于记告警。E-26（`m_lastRoomName` 残留）因此自然消失。
- `onBotClientExpired`：区分房主和成员，已开局的跳过。
- `fake_player.py`：默认 127.0.0.1:6116，非回环地址需显式开关，密钥走 `--secret` 或环境变量，脚本里没有明文。

### 8.1 1f 复核（Claude，2026-12-07）
- 1a→1f 加 c-protocol-drift 全部叠加通过：9 文件，+904/−1034。Release 编译通过，0 警告、0 错误。
- **M-1 已修好。**
  - `disconnected` / `socketError` 两个中继在 `after*`（会 resetGame）之前，先在 Bot 线程调用 `client->getClientIdsInRoom()` 抓成员快照（跳过 botPid，含房主，去掉空值），随信号带出。
  - `onBotDisconnected` / `onBotSocketError` 改用这份快照，不再跨线程读 `getPlayers()`。
- **S-1 已修好。** `unbindRoom` 只有在 `expectedGen == 0` 或等于当前代数时，才删房名映射。
- **S-2 已修好。** 改为 `classifyGhostRoom` 返回 `{None, WholeRoom, StaleKey}`。`cleanupGhostRooms` 和 `isRoomExist` 遇到 StaleKey 时只删这一个键，不解绑会话、不解锁房主。
- **S-4 已修好。** `fake_player.py` 示例改为 `--host-name`。
- 小提示（不阻塞）：空闲 Bot 断线时也会调用 `getClientIdsInRoom()`，日志里会多一行"目标房间: []"。可以按 `hasRoom()` 限定，不改也行。
- **结论：阶段 1（1a–1f）可以合入并做实机测试。**

## 9. 阶段 1 实机结果（Claude，2026-12-07）

War3Bot 分支 `state-phase1`（基于 `0ef17bf`），叠加 1a→1f + c-protocol-drift，另加 1 行修复（见下）。本地 bnetd + Bot + Launcher；第二客户端由 `tools/fake_player.py` 模拟，只连 127.0.0.1。

| 场景 | 结果 |
|---|---|
| 建房 `start hold`（每次 gen=1，房主会话绑定） | ✅ |
| A：房外玩家带他人房名发 `/unhost`、`/roomset` | ✅ 按会话路由未命中，判为"不在任何房间"并忽略；房间不受影响 |
| B：成员发 `/unhost`、`/roomset`、`/start` | ✅ 三条都回 `ERR_NOT_ROOM_HOST`(6)，日志有 `[权限拦截] 非房主成员` |
| B：成员 `/leave` | ✅ 只解绑该成员会话；该成员 InRoom → Lobby；房主房间完好 |
| C：成员停止心跳 | ✅ 约 67 秒后出现 `(成员) 会话已过期`，只解绑该成员；房间仍在"等待中" |
| E-16：房间有成员时重启 bnetd | ✅（修复后）成员快照共 2 人；FakeD 收到 `MSG_HOST_UNHOST_GAME`；成员和房主都 InRoom → Lobby；`unbindRoom` 移除 2 个会话、1 个房名；19 个 Bot 约 100 秒内全部回到空闲 |
| bnetd 恢复后重新建房 | ✅ |
| `/roomset` 改名 `[AP83] AI_DEBUG` → `[AP83] RenameTest` | ✅ 热刷新不增代数（仍是 gen=1）；房名映射换成新名；用旧名预加入已不能按房名命中，只能走"按房主名"兜底 |

**实测新发现（阶段 1 之前就存在的问题）：**
- **`Bot::socketError` 从来没有送到过 BotManager。**
  - 原因：信号参数 `QAbstractSocket::SocketError` 没有注册元类型，跨线程排队投递时 Qt 只打一条 qWarning（War3Bot 没装 message handler，不进日志），然后直接丢弃。
  - 后果：`onBotSocketError` 一直是死代码，E-16 / E-17 通知、建房中断通知、批量掉线告警都从未生效过。阶段 0 那次 13:08 的 bnetd 测试也是这样。
  - 修复：在 `main.cpp` 注册 `qRegisterMetaType<QAbstractSocket::SocketError>("QAbstractSocket::SocketError")`。修复后批量掉线告警第一次真正触发。
- **`Client::resetGame` 会同步发出 `playerLeft` / `visualHostLeft` / `roomHostChanged` / `gameCancelled`**（中途还会执行一次"继承房主"）。这时 Bot 已清空 `gameCreateInfo`，所以这些事件带的 gen=0，全部被 `isStaleRoomEvent` 丢弃。成员靠 M-1 快照得到兜底，所以这是期望行为。不过 `resetGame` 中途走继承房主流程本身是多余的，留待后续处理。
- **`Bot::gameListUpdated(QVector<GameListInfo>)` 可能同样没送到**：这是信号到信号的转发，`GameListInfo` 也没有注册元类型。未验证，待查。
- **Launcher 的房间列表来自它自己向 bnetd 发的 `SID_GETADVLISTEX` 查询**，bnetd 断开后不清空，仍显示旧房间。双击时 Bot 正确回复 `ERR_GAME_NOT_FOUND`（"该房间已解散"）。属于 Launcher 侧问题，不在阶段 1 范围内。
- **`fake_player.py` 的 W3GS REQJOIN 字段布局有误**：PeerKey 前多塞了 4 字节，导致 Bot 解析出的名字为空。已按 `client.cpp` 的解析顺序修正。
