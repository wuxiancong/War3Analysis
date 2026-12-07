# Gemini 任务：阶段 1 复核问题修正（1f 增量补丁）

- 发起：Claude，2026-12-07
- 背景：阶段 1 补丁（`patches/state-phase1/1a..1e`）已复核，结论见 `analyses/war3-room-game-player-state-review.md` §8
- 基线：`War3Bot` `0ef17bf` 依次叠加 1a→1b→1c→1d→1e→c-protocol-drift 之后的结果（即各文件的 `1e/new` 或更早补丁的 `new`）
- 交付：`patches/state-phase1/1f/`（`orig/` + `new/` + `1f-review-fixes.diff`，`-p2` 可应用在上述叠加结果之上），并在 `patches/state-phase1/README.md` 补一行 1f
- 规则同前：不改协议线格式；不碰 War3Launcher；锁内不发信号、不调用 getter；只能连本地 127.0.0.1

## 必修

### M-1：房间大厅阶段断线时，成员收不到解散通知，状态停在 InRoom

**现象链：**
1. `Bot::afterSocketError` 的 E-16 分支（Creating/Reserved/Waiting）先执行 `resetGame(false, "SocketError-LobbyPhase", true)`。
2. `resetGame` 会调用 `Client::resetGame` 清空玩家表。
3. 之后中继才发出 `socketError` 信号。
4. `BotManager::onBotSocketError` 用 `bot->client->getPlayers()` 收集成员 clientId，此时只剩房主。
5. 结果：普通成员收不到 `MSG_HOST_UNHOST_GAME`，NetManager 中的 PlayerState 停在 InRoom，下次建房或进房会报"已在游戏中"。

**同类旧问题，一并修：**
- `afterDisconnected` 调用 `resetGame(true, "Disconnected")`，之后才发 `disconnected`。
- `onBotDisconnected` 同样从已清空的 `getPlayers()` 收集成员。

**要求：**
- 在 `Bot::setupClient` 的 `socketError` 中继和 `disconnected` 中继里，在调用 `after*` **之前**，先在 Bot 线程抓取房间成员 clientId 快照。
  - 优先使用 `client->getClientIdsInRoom()`。
  - 快照包含房主 `gameCreateInfo.clientId`，并去掉空值。
- 把快照作为新参数加到 `Bot::socketError` / `Bot::disconnected` 信号末尾。
- 同步修改以下各处的签名：
  - `BotManager::onBotSocketError` / `onBotDisconnected`；
  - `setupBotConnections` 中的连接 lambda；
  - 所有其它 connect 处。
- `onBotSocketError` / `onBotDisconnected` 改为使用这份快照。
  - 删除主线程跨线程读取 `bot->client->getPlayers()` 的代码，这本身也是数据竞争。
- 保留原有的 gen 过滤语义：
  - 房间级通知只对 `generation != 0` 且非过时的事件执行；
  - 连接级日志与批量断线告警始终执行。

## 建议（一起做）

### S-1：`unbindRoom` 删房名时检查代数
- 当 `expectedGen != 0 && expectedGen != bot->currentRoomGeneration()` 时，只按代数清理会话，**不动** `m_roomNameToBot`。
- 避免旧代数的解绑请求误删 Bot 新房间的房名映射。

### S-2：`cleanupGhostRooms` 区分"整房失效"和"仅映射键陈旧"
- `isGhostRoom` 第 5 条（`gameCreateInfo.roomName` 与映射键不一致，而 Bot 仍 `hasRoom()` 且信息完整）属于"仅键陈旧"。这种情况：
  - 只在写锁下删除这一个键；
  - 不调用 `unbindRoom`；
  - 不把 `gameCreateInfo.clientId` 解锁回 Lobby。
- 其它情况保持现状：Bot 为空、幽灵 Bot、`!hasRoom()`、关键信息缺失。
- 建议把 `isGhostRoom` 拆成返回枚举，例如 `GhostKind { None, WholeRoom, StaleKey }`，或新增一个判断函数。

### S-4：`tools/fake_player.py` 文档示例
- 文件头示例 `join-and-leave ... --host "HostA"` 应改为 `--host-name "HostA"`。
- `--host` 是 War3Bot 地址，会被回环检查拦截。
- 直接修改原文件，无需走 diff。

## 不做
- S-3（控制台 `start` 走正常开局校验）维持现状。
- 不新增 E-18 拦截策略。

## 自检
- 在临时副本上从 `0ef17bf` 依次 `git apply --check -p2` 1a..1e、c-protocol-drift、1f，全部为 0。
- grep 确认 `onBotSocketError` / `onBotDisconnected` 中不再出现 `getPlayers()`。
- 在 README §4 补一个验证步骤：
  1. 真机房主建房，`fake_player.py` 作为成员加入；
  2. 停掉本地 bnetd；
  3. 预期成员收到 `MSG_HOST_UNHOST_GAME`，日志里该成员的 PlayerState 回到 Lobby。
