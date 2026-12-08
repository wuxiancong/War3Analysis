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

## 10. 阶段 2 补丁复核（Claude，2026-12-07）

> 模型：Claude Opus 5.5。目的：复核 Gemini 交付的 `patches/state-phase2`（2a 协议、2b Bot roomId、2c Launcher roomId、2d 元类型与 Qt 消息钩子、F-3 房间列表清空、fake_player）。方法：两个临时 worktree（Bot 基于 `a032714`，Launcher 基于 `4f422fd`）应用补丁并编译。

### 10.1 结论

方向正确，协议部分可以直接用。还有 1 个必修问题（R-1），以及 2 个建议修改（R-2、R-3），修完再上实机。

已核对通过的部分：
- 协议：5 个包在尾部追加 `quint32 roomId`，`k*BaseSize` 常量和 `static_assert` 都正确。接收端按 `>= BaseSize` 收包，并按实际长度决定是否读取 `roomId`，所以新旧两端可以互通。
- 所有扩展包构造前都先 `memset` 清零。
- `roomId = (botId<<16)|gen` 由 `Bot::makeRoomId` 统一生成。代数（gen）只在建房时 +1，房主交接热更新时不变，所以成员手里的 roomId 不会因为交接而过期。
- Bot 上行校验：
  - 以会话里的 gen 为准；
  - `roomId==0` 时保持阶段 1 行为；
  - `/leave` 放行；
  - 没有会话时回 `ERR_ROOM_EXPIRED`。
- BotManager 发出的房间事件统一带事件本身的 gen，不读 `currentRoomId()`，所以不会被已经开下一房的 Bot 串号。
- Launcher 侧：
  - `m_currentRoomId` 统一由 `m_stateLock` 保护；
  - 在 PreJoin ACK、`MSG_HOST_CREATED_GAME`、`ENTER_ROOM` 时置位；
  - 在 `cleanup` 和 `requestPreJoin` 时清零。
- 2d：补齐 `GameListInfo` 等元类型注册；Qt 消息钩子用 `thread_local` 防重入，并串接旧 handler。
- F-3：`ClientManager::onDisconnected` 清空房间缓存，并刷新 QML。
- `fake_player`：新增 `--room-id` / `roomid`；不传时发 321B 旧包，可以用来测旧端兼容；接收端会打印各包的 roomId。
- 编译：Bot 与 Launcher 都通过（MSVC x86 Release，无 error）。

### 10.2 问题

- **R-1（必修）Client 线程发出的消息不带 roomId。**
  - 原因：`Client::sendMessageToClient` 信号经 `NetManager::onNetSendMessageToClient` 中转，但这个槽没有 `roomId` 参数，所以这些消息的 roomId 恒为 0。Launcher 对 roomId=0 的消息不做过滤。
  - 影响最大的是 `client.cpp:8973` 的 `MSG_PLAYER_LEAVE_GAME`（踢人或断开通知）。设想：玩家已经进了另一个 Bot 的新房，旧 Bot 迟到的 LEAVE 仍会把他踢出新房。这正是阶段 2 要解决的那类问题。
  - 同一路径的还有：
    - `MSG_SYNC_PROTECTION_TIME`（3154）
    - `/leave` 回执（8700）
    - `ERR_NOT_IN_ROOM` / `ERR_NOT_ROOM_HOST` / `ERR_COOLDOWN`
  - 修法：
    - 给信号和槽都加上 `quint32 roomId = 0`；
    - Client 侧用 `m_gameCreateInfo.botId/generation` 算出 roomId，与 `client.cpp:9289` 的 PreJoin 写法一致，最好抽成一个 `Client::currentRoomId()`。
- **R-2（建议）Launcher 在 `currentRoomId==0` 的窗口期会接收任何旧房消息。**
  - 场景：
    - 离开 A 房后 `cleanup` 把 roomId 清成 0，接着 PreJoin B（或 `/host` 新建），在收到 ACK / CREATED 之前，A 房迟到的 `MSG_HOST_UNHOST_GAME` / `MSG_PLAYER_LEAVE_GAME` 会照常执行，可能打断 B 房的加入或建房流程。
    - 现有规则是 current=0 时一律放行，挡不住这种情况。
  - 修法：
    - 在 `setCurrentRoomId` / `cleanup` 中，把被清掉的非 0 roomId 记进一个小的"已退役集合"，保留最近 4 个即可；
    - 房间类消息如果 `packetRoomId` 在集合里就丢弃。
    - 建房取消时 Bot 发来的 UNHOST 带的是 Launcher 从没见过的 roomId，不会被误丢。
- **R-3（建议）`ERR_ROOM_EXPIRED` 一律 `cleanup(true)` 太激进。**
  - Bot 回这个错误有两种情况：
    1. Bot 端根本没有会话：回包带的是客户端自己发来的 roomId。
    2. 会话 gen 和客户端发来的不一致：回包带的是会话里的 `expectedRoomId`。
  - 第 2 种情况说明 Bot 认为玩家在另一个（当前）房间。此时清场会把玩家从他实际所在的房间踢出去。
  - 修法：
    - `packetRoomId == 自己当前的 roomId`（或为 0）→ 判定为无会话，执行 `cleanup`；
    - 否则 → `setCurrentRoomId(packetRoomId)` 重新同步，只弹提示，不清场。

### 10.3 小问题（不阻塞）

- N-1：`MSG_HOST_CREATED_GAME` 收到就无条件覆盖 `currentRoomId`。Bot 侧已经用 `isStaleRoomEvent` 拦掉了旧房的 CreateSuccess，风险低。可以考虑加一个条件：只在本地正处于建房中时才置位。
- N-2：Qt 消息钩子在 `QtFatalMsg` 时只是异步投递日志，进程随即 abort，最后一条日志多半写不进文件。另外 Logger 析构后如果 Qt 还在打 warning，钩子会访问已析构的 Logger。建议在 Logger 关闭前调用 `qInstallMessageHandler(s_prevQtMessageHandler)` 恢复旧钩子。
- N-3：`fake_player.py` 使用 `int | None` 注解，需要 Python ≥ 3.10。本机是 3.15，没有问题。

### 10.4 2e 复核（Claude，2026-12-07）

应用顺序：
- Bot：`a032714` 上依次应用 2a/2b/2d（`-p2`），再应用 2e（`-p1`）。
- Launcher：`4f422fd` 加上外部改动快照，依次应用 2a/2c/2d-f3（`-p2`），再应用 2e（`-p1`）。

全部干净应用，Bot 编译通过（Launcher 结果见下）。

- **R-1 已修好。**
  - 新增 `Client::currentRoomId()`，PreJoin 回包改用它。
  - 信号和槽都加了 `roomId` 并透传；8 处 emit 全部带上 roomId。
  - 踢人 / 断开路径在 `disconnectFromHost` 之前先缓存 `cachedRoomId`。
- **R-2 已修好。**
  - `m_retiredRoomIds` 保留最近 4 个，统一在 `m_stateLock` 下维护。
  - 退役的入口：`cleanup`、`requestPreJoin`、`setCurrentRoomId`（新值不同时退役旧值；新值如果在集合里就移除）。
  - 消息、错误、`MAP_CMD*` 三处在"与 current 比较"之前先查退役集合。
  - `ERR_ROOM_EXPIRED` 属于全局错误，不受退役过滤影响。
- **R-3 已修好。**
  - `packetRoomId` 为 0 或等于本地 roomId → 判定为无会话，执行清场。
  - 否则 → 重新同步 roomId，不清场。
- **N-1 已做。** `MSG_HOST_CREATED_GAME` 带的 roomId 若已退役就丢弃；只有在建房校验中、处于建房流程或当前无房间时才置位。由于 `ENTER_ROOM` 先于 CREATED 到达并已置位，正常流程不受影响。
- **N-2 已做。** `Logger::destroyInstance()` 之前恢复旧钩子。
- **N-4（新发现，小问题，实机观察）：`/leave` 的回执现在一定会被丢弃。**
  - 原因：Launcher 的 `MSG_TYPE_CMD_LEAVE` 和 war3 退出这两条路径，都是先发 `/leave`，然后立即 `cleanup`，roomId 随即被退役。Bot 随后回的 `MSG_PLAYER_LEAVE_GAME` 带的正是这个 roomId，于是被当作已退役消息丢掉。
  - 以前的效果：这条回执在 cleanup 之后执行 `clearGameState(roomName()=="")`，会清空整张 `m_roomGameStates`。
  - 现在的效果：刚离开那个房间的映射条目会残留。
  - 实际影响很小：
    - 没有地方以空房名调用 `gameState()`；
    - 用同名 `/host` 重建时有"Host 自愈"分支会清掉残留条目；
    - 其余按房名查询的地方只会看到那个房间的旧状态。
  - 建议后续修法：在 `RoomManager::cleanup` / `requestLeave` 中顺手调用 `NetworkManager::clearGameState(旧房名)`，不再依赖回执。

结论：R-1 到 R-3 都已正确修复，可以打补丁上实机。实机测试时重点观察：
- 离房再进新房时，日志里出现 `⏭ [已退役房间]`；
- 不应出现"踢出新房"或"建房被打断"；
- N-4 的残留条目。

### 10.5 阶段 2 + 2e 实机结果（Claude，2026-12-07）

环境：War3Bot 分支 `state-phase2`，已应用全部补丁（含 2e），未提交；Launcher 在用户未提交的工作区上应用了 2a/2c/2d-f3/2e。两边均已编译并同步到 `C:\War3Run`。

**Bot 侧（fake_player 驱动，全部符合预期）**

| 场景 | 结果 |
|---|---|
| 房主带正确 roomId 发 `/roomset` | 执行成功（改名为 P2Match） |
| 房主带错误 roomId 发 `/roomset` 或 `/unhost` | 回 `ERR_ROOM_EXPIRED`(37)，包内带会话 roomId 0x10001；日志打印 `⏭ [过时指令]` |
| 不带 roomId 的旧包（321B） | 按阶段 1 行为执行 |
| 房间解散后再发指令（Bot 端无会话） | 回 37，包内原样带回客户端发来的 roomId |
| 成员带错误 roomId 发 `/leave` | 放行（`过时指令放行/leave`）；离开通知 `MSG_PLAYER_LEAVE_GAME` 带 roomId 0x20001，说明 R-1 生效 |
| PreJoin ACK | 带 roomId 0x20001 |
| Qt 消息钩子 | 运行期间没有出现 `[QtWarning]` |

**Launcher 侧**

- 建房后 roomId 正确置位（0x30001、0x50001、0x60001），没有出现误丢消息。
- 未完成离房再建房的验证：用户反馈"创建房间后立刻就退出了房间"，经排查，原因与阶段 2 无关，见下。

**"建房后立刻退出房间"的根因（既有问题，不是阶段 2 引入）**

1. 15:20:46，我用 fake_player 建房，占用了空闲 Bot，触发 `ensureIdleBotCapacity` 补充空闲池。
2. 补充时 `getBotFromJsonFiles` 从 `config/bots_auto_00.json` 取到 **TestUser01**，也就是 Launcher 测试模式使用的账号，并创建了 Bot-TestUser01（ID 11）。
3. 防撞号检查只看该账号此刻是否已注册到 6116。当时 Launcher 已为同步而关闭，所以检查没有拦住。
4. Launcher 启动后用 TestUser01 登录 bnetd，与 Bot-TestUser01 互相顶号（bnetd 日志：`forcing logout of previous login`），陷入每 5 秒一次的循环：
   - Launcher 被断开；
   - `ClientManager::onDisconnected` 调用 `requestLeave`，执行 cleanup，房间被清掉；
   - 用户刚建的房间在约 1 秒内被清理。
5. 今天 12:48、13:08、14:18 出现的 AutoRelogin 循环也是同一原因。
6. 建议修法：
   - Launcher 登录到 6116 时，Bot 如果有同名机器人，应当让该机器人下线或换号；
   - 或者把测试账号从 `bots_auto_*.json` 中排除。

**新发现**

- **R-4（建议修）：房主自己的 PreJoin 会先把当前房间 roomId 退役。** 建房顺序是：`ENTER_ROOM` 置位 R → `joinGameRoom` → `requestPreJoin` 把 R 退役并清 0 → PreJoin ACK 再置位 R。在这约 70ms 的窗口里（本机实测；远程 RTT 下窗口更大），房间 R 的任何下行消息都会被当作"已退役"丢掉。修法：`requestPreJoin` 只清 0、不退役（离房时 cleanup 已经退役过）；或者目标就是当前房间时直接跳过。另外，`requestPreJoin` 中的清 0 没有经过 `setCurrentRoomId`，所以日志里看不到这次变更。
- **N-5（小问题）：** `botmanager.cpp:3812/3894` 下发的 `ERR_NOT_ROOM_HOST` 没有带 roomId（其值为 0，Launcher 不会过滤）。

### 10.6 账号让位修复与房间流程自动化（Claude，2026-12-07）

**War3Bot：账号让位（`src/bot.cpp` `Bot::reconnectToHost`）**

- 重连定时器到点时，如果 `NetManager::getPlayerInfoByUserName(userName)` 命中在线玩家，就不登录战网，而是按退避节奏（最长 30 秒）稍后再查；日志为 `⏸ [账号让位]`。
- 玩家下线后，该 Bot 会自动回归。
- 空闲池在该 Bot 断线时已由 `ensureIdleBotCapacity` 用其它账号补足，补号时同样会跳过在线玩家正在使用的账号。
- 实测复现了原场景：Bot-TestUser01 处于空闲时启动 Launcher。bnetd 只出现 1 次 `forcing logout`（Launcher 顶掉 Bot），之后 Bot 让位，Launcher 不再触发 AutoRelogin，房间稳定保持。

**War3Launcher：新增 RemoteControl 命令（`managers/AiControlManager.cpp`，仅供自动化测试）**

- `host [房名]`：按配置的模式建房；带房名时只在本进程内覆盖 RoomName，不写回 ini。
- `room`：返回 `inRoom / inGame / creating / host / name / roomId`。
- `leave`：与 `RoomComponent.qml exitRoomAction` 规则一致：
  - 建房中 → 发 `/unhost`（取消建房）；
  - 房主且房内真人 ≤ 1 → 发 `/unhost`（人数按 slotStatus==2 且能解析出玩家名计数）；
  - 其余情况 → 发 `/leave`；
  - 发完后执行 `cleanup(false)`。
- `unhost`：仅房主可用，强制解散。
- 两个命令在游戏进行中都会拒绝执行。

**War3Launcher：R-5（本轮自修，2c 的 R-3 逻辑漏洞）**

- 漏洞：离房后迟到的 `ERR_ROOM_EXPIRED` 可能带着旧房 roomId。此时本地 roomId 为 0，被误判为"实际在另一房间"，Launcher 会重新认回旧房，并弹出"房间已变更"。
- 修复：本地 roomId 为 0，或回报的是已退役 roomId 时，一律按"无会话"处理；本地已不在房间时静默收尾，不弹提示。
- 现状：实测中 Launcher 发出的 `/unhost` 都带 roomId 0（`sendCommandMessage` 在 cleanup 之后才读 roomId），Bot 走旧端忽略分支，所以当前时序下不会触发此问题；这次修复是为防止时序变化后出问题。

**自动化测试脚本 `D:\Qt\workspace\scripts\Test-RoomFlow.ps1 [-Rounds N]`**

- 流程：`start hold` → (`leave` → `host RC_n` → 观察 8 秒) × N → `unhost`。
- 每步核对：离房后 roomId 清零；新房 roomId 与之前所有房间都不同；新房 8 秒后仍在。
- 结果：两次 3 轮全部 PASS（roomId 依次为 0x80001、0x50001、0x60001、0x90001 / 0xA0001、0xC0001、0xD0001、0x10002，最后一个是 Bot-1 复用后的第 2 代），Bot 侧所有房间都正常解散，空闲池恢复。
- 观察：Launcher 本地 cleanup 断开 vSocket 时，Bot 已因"房主离开且无继承人"解散房间；随后到达的 `/unhost`（roomId 0）被忽略，因此看不到 UNHOST 回执。这与界面按钮的行为一致。

## 11. 阶段 3 审核（Gemini 交付 `patches/state-phase3/`，审核：Claude Opus 5.5，2026-12-07）

目的：审核 Launcher 房间状态机重构（RoomPhase + `transition()`）及 Bot 残留项。基线 Launcher `8bc82ae`、Bot `2d3bc40`。

### 11.1 编译

在独立 worktree 中依次应用、每步单独编译（MSVC x86 Release）：

| 步骤 | 内容 | 结果 |
|---|---|---|
| 3a | Bot：N-5 `ERR_NOT_ROOM_HOST` 带 roomId；`Client::resetGame` 先 `socket->disconnect(this)` | exit=0，0 错误 |
| 3b | Launcher：R-4（自进新房保留 roomId，其余清 0 不退役）、N-4（cleanup 主动 `clearGameState` 含 `m_lastRoomName`） | exit=0，0 错误 |
| 3c | Launcher：`RoomPhase` + `transition()`，删除 4 个 bool，旧 setter 转发 | exit=0，0 错误 |
| 3d | Launcher：5 个属性去 WRITE，RoomComponent.qml 28 处写改意图调用 | exit=0，0 错误 |

Gemini 自检只做了 `git apply --check`，以上编译为本轮补做。

### 11.2 结论

- 3a、3b：通过。
- 3c：设计正确（单入口、锁内改相位、锁外发信号、派生属性只读），有 1 处必须修（P3-2）。
- 3d：有 1 处必须修（P3-1），否则会出现"点退出房间但界面留在房间"。
- 修完 P3-1、P3-2 后可应用并实机测试。

### 11.3 问题

**P3-1（必须修，3d）：显式离房被 cleanup 保护拦截，界面卡在房间。**

- 原因：`RoomLaunchState::m_gameConnection` 在 `confirmHandover()` 置位后，InGame→InRoom 不会清掉它（只有 cleanup / launch fail / 控制链路断开才 reset）。
- 旧代码：`exitRoomAction` 里 `cleanup(false)` 同样会被 `hasGameConnection()` 拦截，但 QML 随后强写 `isInRoom=false` 等，界面照样回大厅（状态分裂但用户无感）。
- 3d 删掉了这些强写，于是：打完一局回到房间 → 点"退出房间" → `/leave` 已发出、Bot 已移除玩家 → C++ cleanup 被拦截 → 界面仍在房间。替换槽位期间（`isReplacingSlot`）同理。
- 修法：用户/服务端明确离房的路径改为强制清理：
  - `exitRoomAction` → `cleanupRoomUIState(true, true)`；
  - `onUnhostCommandConfirmed`、`onRoomJoinedFailed`、`onRoomJoined(false)` 同样用 force。
  - `onDisconnected` 已自带启动/对局保护，保持 `false`。
  - 3c 已把 RC `leave` 改为 `cleanup(true)`，与此一致。

**P3-2（必须修，3c）：非房间启动被白名单拦截，`RoomManager.isLaunching` 语义改变。**

- `MainUIFunction::continueLaunchGame1`（登录页 / 匹配页 / 录像启动也走这里）在大厅调用 `setIsLaunching(true)`。白名单没有 Lobby→Launching，每次启动都打一条 🚫 日志，`isLaunching()` 保持 false。
- 旧行为：`m_launchState.begin()` 使 `isLaunching()` 为 true。受影响：
  - `NetworkDetector.cpp:107/151` 用它在启动期间抑制网络检测；
  - `MainUIFunction::shouldReuseRunningWar3Process` 还 OR 了共享内存标志，基本不受影响。
- `MainUIFunction.cpp` 是用户未提交的文件，不宜改它。
- 修法（二选一）：
  1. `setIsLaunching(true)` 在相位不在房间时退回旧行为：`m_launchState.begin()` + 发 `isLaunchingChanged`，并令 `isLaunching() = phase()==Launching || (phase()==Lobby && m_launchState.isLaunching())`。
  2. 引入独立的"平台启动中"标志给非房间启动用，`isLaunching` 只表示房间启动。
- 推荐 1（改动最小，保持外部语义）。

**P3-3（建议）：InGame→Launching 不在白名单。**

- `GAME_STATE_STARTING/LOADING` 若在 InGame 时到达（状态乱序，或两局之间未经 `GAME_STATE_INROOM`），会被拦截；旧代码会接受。
- 影响小，且有 🚫 日志可查。实测若出现再加。

**P3-4（说明）：跨线程 `transition()` 返回 true 仅代表"已投递"。**

- 目前没有调用方依赖返回值，可接受。
- `cleanup()` 本身没有线程转发：若在工作线程被调用，其余字段同步复位，相位稍后异步复位。现有调用点都在主线程，保持现状。

**P3-5（3b 说明）：R-4 不退役旧 roomId。**

- 正常离房时 cleanup 已退役旧 id，因此只影响"未经 cleanup 直接 PreJoin 另一房间"的窗口。窗口内本地 roomId 为 0，旧房迟到消息会通过过滤。
- 概率低，可接受。

### 11.4 实机测试计划（修完 P3-1/P3-2 后）

- `Test-RoomFlow.ps1 -Rounds 3`（回归）。
- Gemini 列出的 5 个场景：
  - 建房取消；
  - 加入失败；
  - 启动中退出；
  - 对局中杀 war3；
  - 建房弹窗打开时 bnetd 断开。
- 补充 P3-1 场景：进局 → 退回房间 → RC `leave`。
- 检查 `room_phase.log` 中没有 🚫 拦截记录（启动阶段除外，需 P3-2 修好后为 0）。

### 11.5 修复与实机结果（Claude Opus 5.5，2026-12-07）

已把 3a 应用到 War3Bot 工作区、3b/3c/3d 应用到 War3Launcher 工作区（未提交），并做以下修复：

- **P3-1**（`components/RoomComponent.qml`）：`exitRoomAction`、`onRoomJoined(false)`、`onRoomJoinedFailed`、`onUnhostCommandConfirmed` 改为 `cleanupRoomUIState(true, true)`。`onDisconnected` / `onNetworkDisconnected` 保持非强制。
- **P3-2**（`managers/RoomManager.{h,cpp}`）：
  - `setIsLaunching(true)` 在大厅类相位（Lobby / Creating / Joining）只置 `m_launchState` 标志并发出 `isLaunchingChanged`，不做相位迁移。
  - `isLaunching() = phase==Launching || (大厅类相位 && m_launchState.isLaunching())`。
  - `transition()` 新旧 launching 判断都按此公式计算。
  - 只有离开房间时才 `m_launchState.reset()`；大厅类相位 → InRoom 时 `finishLaunch()`，清掉大厅启动标志。
  - `setIsLaunching(false)` 兜底路径、`cleanup()`、`onNetworkDisconnected()` 补发 `isLaunchingChanged(false)`。
  - `onNetworkDisconnected` 原先在 Launching 相位下漏发 `isReplacingSlotChanged(false)`（reset 早于 transition），一并修正。
- **P3-6（实机发现，3c 回归）**：
  - 旧 `"NetworkManager Revert To InRoom"` 是 `RoomLaunchState::fail(keepReplaceProtection)` 唯一的保护触发来源，3c 把它改名为 `NetworkManager::GAME_STATE_INROOM`。
  - 后果：war3 回到房间时（槽位替换 / 已接管）会清掉 `m_gameConnection` / `m_replacingSlot` 保护，之后旧虚拟连接断开可能把玩家踢出房间。
  - 修复：来源恢复为 `NetworkManager Revert To InRoom (GAME_STATE_INROOM)`。

编译：Bot、Launcher 均 exit=0、0 错误；已同步到 `C:\War3Run\War3Launcher`。Bot 同步到 `C:\War3Run\War3Bot` 时 robocopy 返回 11 失败；用户运行的 Bot 来自 `D:\War3Run\War3Bot`，3a 未在实机中生效。

实机（RemoteControl 自动化，脚本 `Test-RoomFlow.ps1` + 临时场景脚本）：

| 场景 | 相位序列 | 结果 |
|---|---|---|
| 房间流程回归 3 轮 + 2 轮 | Lobby→Joining→InRoom→Lobby ×N，roomId 全部唯一 | PASS |
| 建房中取消 | Lobby→Joining→InRoom→Lobby，8 s 后无残留 | PASS |
| 启动中杀 war3 | InRoom→Launching→InRoom，仍在房间（可重新启动） | PASS |
| 启动中离房 | InRoom→Launching→Lobby | PASS |
| 对局中杀 war3 | …→Launching→InGame→Lobby（cleanup） | PASS（两次） |
| `room_phase.log` 🚫 拦截 | 0 条 | PASS |

未覆盖：
- 加入失败：RC 无 join 命令。
- 建房弹窗打开时 bnetd 断开：bnetd 归用户管。
- P3-1 的"对局结束回房后离房"：需要正常打完一局。
- P3-2 的登录页 / 匹配页启动：RC 不能触发。
- 以上仅经代码审查。

观察（与阶段 3 无关）：
- 同一房间里启动中杀 war3 后再次 `/start`，新 war3 进不了房，120 s 启动保护到期后回到 InRoom。
- bnetd 日志显示首次 `/start` 之后游戏列表为 "sent 0 of 0 games"：Bot 房间已进入启动态、从战网列表下架，新 war3 找不到房间。
- Launcher 两次启动的日志一致，判断为 Bot / 战网侧原有限制（未在旧版本上复现确认）。

## 12. 阶段 4 审核（Gemini 交付 `patches/state-phase4/`，审核：Claude Opus 5.5，2026-12-07）

基线：War3Launcher `91cf31d`、War3Bot `ebd666c`（均为 `state-phase3` 分支）。

### 12.1 4A 根因：§11.5 的推测不成立

- 我在 §11.5 引用的 bnetd 证据有误：`GAMELISTREPLY sent 0 of 0 games` 是 **Nov 27** 的旧日志（bnetd.log 是追加写入，我只按时分秒过滤，没核对日期）。
- Gemini 核对当天日志：`[AP83] P3_killlaunch` 在 16:43–16:45 一直是 `open (2)`，`sent 1 of 1 games`。Bot 在启动阶段不会下架房间：`SID_STARTADVEX3` 只在 `createGame` / `resetGame` 中发送。
- 失败的那次（war3 PID 9516）停在 `Code:305`（连接战网对话框），之后从未调用 `ws2_32!connect()`，属于偶发卡住。
- Gemini 用相同的 RemoteControl 序列复现（`[AP83] p4_repro`，17:21）：二次 `startgame` 正常进入对局。
- 旧版 `0ef17bf` 的 `executeStartSequence` 与当前一致，不是重构引入的问题。
- 结论：同房重启本身可用；16:43 那次是 war3 连接战网阶段的偶发卡死。卡死原因不在本任务范围内。

### 12.2 补丁审核

| 补丁 | 内容 | 编译（逐个叠加） | 结论 |
|---|---|---|---|
| 4a（Bot） | 二次 `/start` 刷新 120 s 启动保护；已接管的 Launcher 玩家改下发 mode=2；状态已是 STARTING 时不重复广播 | exit=0，0 错误 | 可合入，见注 1 |
| 4b（Launcher） | `IpcManager` 缓存 connect 重定向端点，`updateGlobalConfigToSharedMemory` 时写回共享内存，cleanup 时清除，避免 `resetIpc()` 后重定向丢失 | exit=0，0 错误 | 可合入 |
| 4c（Launcher） | cleanup 时清空 `m_lastRoomName`（E-26） | exit=0，0 错误 | 可合入，见注 2 |
| 4d（Launcher） | `isTargetingMyRoom` 两端 roomId 都非 0 时按 roomId 判定；`handleChatCommand` 只在 `isCreating()` 时回退到 `lastRoomName` | exit=0，0 错误 | 可合入，见注 3 |

注：

1. **mode=2 不会避免重新拉起。** Launcher 的 `handleStartWar3Response` 对 status 1 和 2 走同一个 `RoomManager::startWar3`，只差初始进度（5 / 255），war3 复用仍由 QML 的复用判断决定。
   - 此外，首次启动时已接管的 Launcher 玩家（例如槽位替换后）也会改收 mode=2。行为基本等价，属于界面细节。
   - DESIGN 中"避免重复拉起"的说法不准确，但改动无害。
2. **preserveCreateDialog 下 `m_lastRoomName` 也会被清掉。** 退出 war3 / 战网重登且建房弹窗保留时，cleanup 同样清空它；之后重新 `/host` 时 `createGameRoom` 会重写，影响很小。
3. **AI 建房不经过 Creating 相位。** AiControl `host` 走 `stepCreateRoom`，相位是 Lobby→Joining，不会进入 Creating，所以 `isCreating()` 回退不会触发。不过这段时间 `createGameRoom` 已执行 `setRoomName(m_lastRoomName)`，`roomName()` 不为空，实际不受影响。
   - 建议（非必须）：回退条件改为 `isCreating() || isCreateProcessing()`。

### 12.3 实机计划（应用后）

- 4A：建房 → `startgame` → war3 出现后立即 `killgame` → 再次 `startgame` → `room` 显示 `inGame=1`。重复 2–3 次，观察是否再出现 `Code:305` 卡死。
- 回归：`Test-RoomFlow.ps1 -Rounds 3`、启动中离房、对局中 `killgame`。
- 4B：离房后 `/leave` 和 `/unhost` 不再带旧房名（看 Bot 日志）。

### 12.4 应用与实机结果（Claude Opus 5.5，2026-12-07 18:00）

- 4a–4d 已应用到工作区（未提交），Bot、Launcher 编译 0 错误，已同步；用户的 Bot 从 `D:\War3Run\War3Bot` 启动，exe 与新构建一致，4a 已生效。
- `Test-RoomFlow.ps1 -Rounds 3`：PASS（roomId 0x20001/0x10001/0x40001/0x30001）。
- 同房重启第 1 轮：PASS。
  - 启动中 `killgame` 后仍留在房间；二次 `startgame` 后进入对局（`inGame=1`）。
  - Bot 日志出现 `刷新保护倒计时: 113s -> 120s | 来源: executeStartSequence::relaunch` 和 `跳过重复状态广播`，4a 生效。
- 同房重启第 2 轮：**失败**，用户看到界面卡在 35%，提示"模块注入失败"。经过：
  1. 18:00:17 二次启动走精确注入：`WaitForInputIdle` 9 ms 就返回，等 200 ms 后 hook.dll 仍未被 load.dll 加载，`injectHookDll` 补注入也失败，于是上报 `LSC_ERR_INJECT_FAILED (142)`。
  2. `MainUIFunction::reportLaunchError` 执行 `setIsLaunching(false)` 并弹错误框，QML 的 `onLaunchProgress(0)` 随之执行 `notifyLaunchStopped`，相位 Launching → InRoom。
  3. 随后 `MainUIFunction` 自动切到延迟注入，重新拉起 war3（pid 11000，注入成功），但此时**相位已不是 Launching**。
  4. 18:00:20 新 war3 用 TestUser01 登录战网，Launcher 自己的战网连接被同账号顶下线，`ClientManager::onDisconnected` → `RoomManager::requestLeave()`；该函数只靠 `isLaunching()` 拦截，此时拦不住，于是执行 cleanup → Lobby，房间丢失。
- 判断：这是**原有缺陷**，不是阶段 3/4 引入的。
  - 旧 QML 在 `onLaunchProgress(0)` 时同样写 `RoomManager.isLaunching = false`。
  - `reportLaunchError` 本来就会调用 `setIsLaunching(false)`。
  - 延迟注入回退路径从不重新置启动态。
  - 触发条件是精确注入偶发失败（两次都发生在启动中 kill 之后的重新启动，原因未查）。
- 待定修法（需改 `functions/MainUIFunction.cpp`，该文件含用户未提交改动）：精确注入失败、且接下来会走延迟注入回退时，不调用 `reportLaunchError`（只记日志、保持启动态）；只有回退也失败时才上报错误。

### 12.5 延迟注入回退修复与复测（Claude Opus 5.5，2026-12-07 18:05–18:12）

修复（`functions/MainUIFunction.{h,cpp}`，只改回退相关逻辑，不动用户原有改动）：

- `continueLaunchGame2` 调用 `launchGameWithPreciseInjection` 前置 `m_deferLaunchErrors = true`。精确注入阶段里所有 `reportLaunchError` 只暂存第一条错误并记日志（`⏸ [启动失败暂存]`），不改启动态、不弹框、不上报 0 进度。
- 精确注入返回非 0：
  - 如果走延迟注入回退，丢弃暂存的错误（回退路径自己负责上报）；
  - 如果因 war3 仍在运行而跳过回退，补报暂存的错误。
- 精确注入返回 0 但中途有暂存错误：按原行为补报。

复测（Launcher pid 12884，新构建）：

| 测试 | 结果 |
|---|---|
| 同房重启 5 轮（启动中 kill → 二次 `startgame` → 进局 → 局中 kill） | 4 轮 PASS；第 2 轮二次启动的 war3 卡在载图（见下） |
| `Test-RoomFlow.ps1 -Rounds 2` | PASS |
| `room_phase.log` 拦截 | 无 |

- 本轮 5 次启动都没有出现精确注入失败，所以回退路径**未在实机中触发**，修复只经代码审查和编译验证。
- 第 2 轮：war3（pid 13996）18:07:21 发 0x1E 进房，Bot 倒计时结束、18:07:26 进入 Loading，此后 war3 一直没发 0x23（GAMELOADED）。hook 日志显示进程存活、scene=6，载图卡住约 2 分钟。
  - Launcher 侧一直保持 Launching、没有退房，状态机行为正确。
- 观察：三次二次启动异常都发生在"启动中 kill 后约 7 秒内重新启动"：
  - 16:43 卡在连接战网（Code 305）；
  - 18:00 精确注入失败；
  - 18:07 载图卡住。

  疑似快速 kill/重启后 war3 或 hook 侧有残留状态（共享内存、IPC、文件句柄等）。这超出状态重构范围，建议单独排查。

## 13. 逐项自动验证（Claude Opus 5.5，2026-12-08）

目的：给每项状态重构改动配一条能自动跑的检查，全程 RemoteControl + 日志断言，不用人工点界面。

**脚本**：`D:\Qt\workspace\Scripts\Test-StateRefactor.ps1 [-Only 场景,...] [-Rounds N]`

- 前提：bnetd(6112)、War3Bot(6116)、Launcher(RC 6120) 已启动，且没有 war3 在跑（否则脚本拒绝执行，避免误杀对局）。
- 场景：`roomflow`、`createcancel`、`relaunch`、`hostsame`、`injectfallback`、`leavelaunch`、`botperm`。
- 日志断言只看脚本打标记之后追加的内容（按文件句柄取真实长度）。
- 退出码：有 FAIL 时为 1。

**为此新增的 Launcher 测试接口**（不影响正常流程）：

| 接口 | 用途 |
|---|---|
| RC `probe` | 返回相位、`isLaunching`、`m_gameConnection`、`m_replacingSlot`、roomId、`lastRoomName`、connect 重定向缓存与共享内存值 |
| RC `testfault preciseinject` / `off` | 一次性故障：下次精确注入直接按「模块注入失败」返回，用来实机走延迟注入回退路径 |
| `NetworkManager` 日志 `✅ [房间匹配] 命中本地房间，依据=roomId/房名` | 观察 4d 的匹配依据 |
| RC `host` 固定停在房间 | 修正：之前一次 `startgame` 清掉 hold 后，下一次 `host` 建好房会自动开局 |

**改动 → 检查对照**（实机 2026-12-08：全场景一轮 50 PASS、2 条断言写错、1 SKIP；修正断言后复跑 relaunch、injectfallback 全部 PASS）：

| 改动 | 检查 | 结果 |
|---|---|---|
| 阶段 2 roomId | 离房 roomId 清零；新房 roomId 与之前所有房间不同 | PASS |
| R-5 | 新房 8 s 后仍在 | PASS |
| 阶段 3 相位机 | 建房取消 / 启动中 kill / 启动中离房 / 局中 kill 的相位序列与最终状态；整轮 `room_phase.log` 无 🚫 | PASS |
| P3-2 | 每次离房后 `launching/gameConn/replacing` 全部复位 | PASS |
| 0b `GAME_STATE_STARTED` | 进局后 `phase=InGame` 且 `gameConn=1` | PASS |
| 0b `/host` 查重 | 局中 kill 后立刻重建同名房成功、无 `[Host拦截]` | PASS |
| 4A / 4a | 同房启动中 kill 后二次 `startgame` 进局；Bot 日志有「刷新保护倒计时 … relaunch」「跳过重复状态广播」 | PASS |
| 4b | 对局中重定向缓存 = 共享内存；离房后两者都清零 | PASS |
| 4c (E-26) | 每次离房后 `lastRoomName` 为空 | PASS |
| 4d | 本房状态包按 roomId 命中，没有走房名兜底 | PASS |
| §12.5 回退修复 | `testfault` 触发 → 错误暂存 → 延迟注入 → 无 `notifyLaunchStopped` / 回大厅 → 进局且房间不变 | PASS |
| 阶段 1 会话路由 | `botperm`：fake_player 房外玩家带本房房名发 `/unhost`、`/roomset`，房间不受影响 | SKIP（需 `WAR3BOT_APP_SECRET` 环境变量） |

断言修正记录：

- 0b 原想断言 `game_launch.log` 的「保留游戏连接接管标记」：阶段 3 以后进局时相位已是 InGame，`finishLaunch` 不再打这条日志，改为直接看 `probe` 的 `gameConn`。
- §12.5 不能断言「没有 Launching → InRoom」：war3 进房时的 `Revert To InRoom (GAME_STATE_INROOM)` 是正常流程。改为排除这一来源；对照 2026-12-07 18:00 的故障日志（`Launching -> InRoom | QML::onLaunchProgress::0`），新断言能抓到原缺陷。
- RC `host` 建房不经 `createGameRoom`，房内 `lastRoomName` 本来为空，不作断言。

仍未自动覆盖：

- P3-1（打完一局回房后离房）：需要正常结束一局。
- P3-2 登录页 / 匹配页启动：RC 不能触发。
- 4d 的反向路径（其他房间的状态包被隔离）：需要第二个房间。
- Bot 断线重连（阶段 0）、E-16：需要重启 bnetd，bnetd 由用户管理。

### 13.1 补齐未覆盖项：Gemini 交付审核与实机结果（Claude Opus 5.5，2026-12-08）

Gemini 交付 `patches/state-verify-gaps/`（g1、g2：Launcher；g3：workspace 脚本），编译通过，但没有实机运行（交付时 Bot 未启动）。

**审核发现并已修正：**

| # | 问题 | 后果 | 修正 |
|---|---|---|---|
| 1 | G4「同名不同 roomId」包在阶段 2 的过时消息过滤处就被丢弃，到不了 4d 的 `isTargetingMyRoom` | 回退 4d 后这条断言仍然 PASS，测不到 4d | 新增「同 roomId、不同房名」用例：必须按 roomId 认作本房（`[房间匹配] 依据=roomId`），且不出现 `[多房间隔离]` |
| 2 | RC `testinject` 的房名取自已整体转小写的 `cmd` | 注入包的房名被改成小写 | 改为从原始 `line` 取 |
| 3 | PowerShell 写子进程 stdin 时首行带 UTF-8 BOM，`fake_player` 把 `\ufeffcmd` 判为未知指令 | fake 房主的 `/host` 从未发出；G1-B 的 37 实际来自「无会话」分支，G1-C 无房可解散 | `fake_player` 读行时去掉 BOM |
| 4 | `fake_player` 的 `prejoin` 按空格切分，房名 `[AP83] xxx` 被拆开 | G5 的第二成员进不了房 | `prejoin` 改用 `shlex` 解析，房名可加引号 |
| 5 | G2 在对局中注入 `GAME_STATE_INROOM` | war3 仍在发对局动作，下一条 Incoming Action 立刻把相位拉回 InGame；`uileave` 实际在 InGame 下执行，没测到 P3-1 前提 | 改为在启动流程中等「Launching → InRoom（Revert To InRoom）」这一刻（war3 已进房、倒计时前约 5 秒）：此时相位 InRoom 且 `gameConn=1`，与「打完一局回房」是同一状态，再 `uileave` |
| 6 | G1-C 断言过宽（`resetGame|已取消|…`） | 无关日志也能命中 | 改为要求本房的 `[房间解绑] … <房名>`（fake 房主走的是「建房中取消」分支，不打「房间已解散」） |
| 7 | 进局瞬间 Launcher 主线程忙，`probe` / `room` 800 ms 内可能不回包 | 偶发假 FAIL（0b、4b 各一次） | 新增 `Send-RcOk`，重试直到拿到 `OK` 行 |
| 8 | 未使用的 `$stdinLines` 代码块 | — | 删除 |

**实机结果**（2026-12-08，Bot pid 9252，Launcher pid 10108）：

- 默认全量运行：`RESULT pass=81 fail=0 skip=0`。
- 新增场景全部 PASS：
  - G1 `botperm`：A 房外伪造被忽略并回 37；B 房主带错 roomId 回 37，且来自 roomId 不符分支；C 旧包按旧行为解散。
  - G2 `p31leave`：InRoom + `gameConn=1` 时走 QML `exitRoomAction` 回大厅，5 s 后未被拉回。
  - G3 `nonroomlaunch`：login / match 两种来源启动期间 `phase=Lobby, launching=1`，虚拟化扫描被抑制，无 🚫，退出后复位。
  - G4 `roomisolation`：Bot 第二房间不影响本房；旧端异房包被 `[多房间隔离]`；同名不同 roomId 被过时过滤丢弃；同 roomId 不同房名按 roomId 命中。
- G5 `bnetdreconnect`（`-WithBnetdRestart`）：用户 03:18 在自己终端运行。以下结论来自日志：
  - 03:18:57 bnetd 断开，房主 `InRoom → Lobby`；Bot `[房间解绑] [AP83] SR_e16`（`onBotSocketError`，移除会话 1）。
  - 03:19:19 起各 Bot 自动重连；03:19:37 新建房 `SR_e16_after` 成功。
  - 只移除了 1 个会话（房主）：`fake_player` 只发 prejoin、没走 W3GS 进房，"有真实成员"的前提没有构造出来。
  - 我先启动的两次都超时：bnetd 没有重启，且 180 s 等待太短、提示只打到控制台。已改为默认等 600 s（`-BnetdWaitSec`），提示也写进输出。

**新增测试接口**：

- Launcher RC：`uileave`、`testlaunch <login|match>`、`testdetect`、`testinject gamestate <roomId> <state> <房名>`。
- `NetworkManager::injectTestGameState`。

均为测试专用，不改变正常流程。

### 13.2 协议 0x02（roomId 首字段）与 Bot 掉线弹窗修复（Claude Opus 5.5，2026-12-08 04:00）

目的：用户要求两份协议头保持一致、roomId 放到字段最前；修复 bnetd 重启后掉线弹窗反复弹出、"一键全部重新上线"不加筛选的问题。

**协议（`War3Bot/include/protocol.h` 与 `War3Launcher/Protocol.h` 逐字节一致）**

- `SCMessagePacket`、`CSCommandPacket`、`SCCommandPacket`、`SCPreJoinRoomPacket`、`SCReportBotInfoPacket`：`quint32 roomId` 移为首字段，包长不变（78 / 325 / 292 / 74 / 232），新增 `static_assert(offsetof(..., roomId) == 0)`。
- `PROTOCOL_VERSION` 0x01 → 0x02，强制升级；删除 `kSCMessagePacketBaseSize` 等 5 个旧长度常量与按 `payloadLen` 判断旧包的分支，不足完整长度一律丢弃。
- Launcher TCP 接收补版本校验（原来只校验魔数）：不一致时记 `❌ [TCP 致命] 协议版本不匹配` 并断开。
- `tools/fake_player.py` 同步新布局；`roomid short` 发 321B 短包，用于验证丢弃。

**Bot 掉线弹窗（`botmanager.cpp/.h`、`war3bot.cpp/.h`、`main.qml`）**

- 原因：bnetd 宕机期间每次重连失败（状态 Connecting）都走 `onBotSocketError` 并再次计入，约 21 s 弹一次；按钮调用 `connectAllBotsToHost()`，对池内所有 Bot 发起连接，不看状态、手动下线或账号让位。
- bnetd 重启后"全部上线"本身是正常的自动重连：每台 Bot 只重连自己，之前就离线的不会被拉起；当时全部 Bot 都掉了，所以全部回来。
- 修复：只有掉线前状态 ≥ Connected 且非手动下线的 Bot 计入 `m_droppedBotIds`；Bot 回到 Idle 时移除并发 `massDisconnectRecovered(remaining,total)`，弹窗显示恢复进度，全部恢复后自动关闭；按钮改为 `reconnectDroppedBots()`，只重连本轮掉线、当前 Disconnected、非手动下线、账号未被在线玩家使用的 Bot。手动下线由 `disconnectBot` 记入、手动登录 `connectBot` 清除。
- 已知不足：掉线期间被移出池的 Bot 会一直算作未恢复。

**实机**：两端重编、同步后重启；`Test-StateRefactor.ps1` 默认全量 `RESULT pass=82 fail=0 skip=0`。G1-C 改为：321B 短包被丢弃且房间未解散；roomId=0 的完整包 `/unhost` 正常解散。弹窗修复需重启 bnetd 才能触发，本轮未实机验证（可用 `-WithBnetdRestart` 配合观察弹窗）。

**弹窗实机（`-Only bnetdreconnect -WithBnetdRestart`，2026-12-08 04:08–04:10）**：`RESULT pass=11 fail=0 skip=0`。Bot 日志：
- 告警只在 04:09:04 弹了 1 次（"3秒内有 3 台机器人被战网切断连接"）；bnetd 宕机期间 71 条 `[网络故障]` 重连失败不再触发告警。旧版在同样情况下每 ~20 s 弹一次（03:53:57、03:54:17）。
- 本轮掉线 12 台，`[掉线恢复]` 从 04:09:43 到 04:09:53 逐台记录，最终 `剩余未恢复: 0/12`，此时已发出 `massDisconnectRecovered(0,12)`，弹窗按设计自动关闭。弹窗关闭画面没有截图，结论依据日志。
- 按钮 `reconnectDroppedBots()` 本轮未点击，未实机验证。

**bnetd 重启截图复测（2026-12-08 04:08–04:26，用户要求：初始化 10 个账号，验证 bnetd 重启后只重连这 10 个）**

- 第一轮（04:08，含 popup 修复、未修补池）：停 bnetd 后 TestUser02–10（原本已离线）被分配线程/端口；bnetd 恢复后在线 19 个账号。原因是 `ensureIdleBotCapacity()`：掉线 Bot 离开空闲池，补池逻辑立刻拉起备用账号，bnetd 恢复后它们一起登录。这才是"bnetd 重启后全部上线"的根因，之前"只是 Bot 各自重连"的判断不完整。
- 修复：`ensureIdleBotCapacity()` 把"在线后掉线、正在重连"的 Bot（`reconnectingDroppedBotCount()`）计入在途容量；账号正被在线玩家使用而让位的 Bot 不计入，仍按原设计补位。掉线在 `onBotStateChanged`（Connected 及以上 → Disconnected）就记入 `m_droppedBotIds`，保证补池前已经知道是掉线。新增 `noteBotDropped()`，掉线时也发 `massDisconnectRecovered`，用于实时更新弹窗数量。
- 第二轮（04:24，新 Bot）：停 bnetd 后只有 TestBot01–10 变为"连接中/已断开"，TestUser01–10 保持"已离线"，日志没有 `[空闲池补充]`；bnetd 恢复后 04:25:06–04:25:36 只有这 10 台依次记录 `[掉线恢复]`，最终 `0/10`；截图显示 10 个 TestBot 空闲、10 个 TestUser 离线，弹窗已自动关闭。
- 第二轮弹窗按钮仍显示"3 台"：QML 用 `opened` 判断，它要等 200 ms 打开动画结束才为 true，其余 7 台的掉线更新在动画期间到达，被丢弃了。已改为 `visible` 并重编（04:27），尚未同步、复测。
- 已知不足：掉线后永远登录不上（如密码被改）的 Bot 会一直占着在途容量，不再补池。
- 第三轮（04:29，`visible` 修复后）：停 bnetd 后弹窗实时显示"已掉线 10 台机器人，战网恢复后将自动重连"，按钮"立即重连掉线的 10 台"；恢复中显示"已重新上线 2 台，仍有 8 台未上线"，按钮随之变为 8 台；全部恢复后弹窗自动关闭。
- 第三轮仍多拉起 1 个账号（TestUser02，04:30:11.936）。原因是竞态：Bot-4、Bot-5 在同一毫秒进入 Idle，主线程处理 Bot-5 时 `reconnectingDroppedBotCount()` 读到 Bot-4 跨线程的 `state == Idle` 就跳过了它，而 Bot-4 的 stateChanged 尚未处理、还不在空闲池，于是算出缺口 1。已去掉对 `bot->state` 的读取，只看主线程维护的 `m_droppedBotIds`，已重编（04:31:40）。
- 第四轮（04:34–04:35，竞态修复后，最终）：停 bnetd 后弹窗显示"已掉线 10 台"、按钮"10 台"，TestUser01–10 保持离线；恢复时 Bot-2、Bot-3 同一毫秒（04:35:02.031）回到 Idle，正是上一轮触发误补池的情形，本轮没有 `[空闲池补充]`；10 台依次恢复到 `0/10`，弹窗自动关闭，截图为 10 个 TestBot 空闲、10 个 TestUser 离线。**结论：bnetd 重启后只重连之前在线的 10 个账号。**
