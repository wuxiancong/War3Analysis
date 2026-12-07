# Gemini 任务：状态管理重构 · 阶段 0 热修 —— 写补丁（不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-07
- 用户原话：「交给 Gemini」（指阶段 0 热修由你写补丁，Claude 审查、打补丁、实机测试）

## 背景

你的清点报告 `analyses/war3-state-inventory.md` 已经由 Claude 复核，复核结论和合并后方案见 `analyses/war3-room-game-player-state-review.md` **第 6 节**。

本任务只做**阶段 0**：

- 不引入 roomId、PlayerSession、RoomPhase，不拆 `BotState` 枚举；
- 这些留到阶段 1–3。

每个子项**最小改动**，只修列出的问题，不顺手重构。

## 红线

- **不准修改** `D:\Qt\workspace\War3Bot`、`D:\Qt\workspace\War3Launcher` 下任何文件，不准编译、不准启动程序、不准写入 git。
- 补丁目录：`D:\Qt\workspace\War3Analysis\patches\state-phase0\`
  - Bot：从**当前工作区**复制要改的文件到 `bot\orig\<相对路径>` 和 `bot\new\<相对路径>`，只改 `new\`；用 `git diff --no-index orig new > <补丁>.diff` 生成补丁；用 `git -C D:\Qt\workspace\War3Bot apply --check -p2 <补丁>` 验证（只准 `--check`）。
  - Launcher：同样做法，放在 `launcher\orig|new\`，用 `git -C D:\Qt\workspace\War3Launcher apply --check -p2` 验证。
- **基准是当前工作区**，不是 HEAD。
  - War3Launcher 工作区有别的 agent 未提交的改动：`NetworkManager.cpp` 里的斧王打野相关内容，你的补丁不准碰。
  - 还有 Claude 未提交的第三批补丁：`RoomManager.h/.cpp` 的 `m_stateLock`、`RoomComponent.qml`。这是现状，照常在它上面改。
  - `RoomManager` 的 `QReadWriteLock m_stateLock` 不可重入：锁内不准发信号、不准调用 getter。
- UTF-8，保留每个文件原来的换行符（CRLF / LF）。
- 每个子项一个 `.diff`，互相独立，可以单独 apply；如果两个子项改同一个函数，合成一个补丁并说明。
- 另交 `README.md`（同目录），写清：
  - 每个补丁改了什么、为什么、行为前后对比；
  - 实机验证方法（RemoteControl 命令或 UI 操作、看哪个日志的哪一行）；
  - 哪些子项本地测不了，以及原因。

## 子项 · 0a War3Bot

| 补丁 | 问题（清点报告编号） | 要求 |
|---|---|---|
| `0a1-predicates.diff` | E-1、E-15：`/roomset`（`botmanager.cpp:2499`）与 `/leave`（`:2286`）误用 `isUnderway()` | 各自改成显式状态集合。「已开局」= `{Starting, Loading, Started}`，`Finishing` 是否算进去要说明理由。**不准修改 `isUnderway()` 本身的定义**（还有别的调用点），只改这两个调用点。 |
| `0a2-gamecancelled.diff` | E-11：`bot.cpp:432` | 在调用 `afterGameCancelled` 之前，先把 `clientId / hostName / roomName` 复制成局部变量，`emit` 时用这些局部值。检查其他信号中继（`:420` 附近同一模式的 `connect`）有没有同样的「先 reset 再读 gameCreateInfo」问题，有就一起列出并修复。 |
| `0a3-unhost.diff` | E-5、E-12：`botmanager.cpp:3816, 3872` | `unlockPlayerCreating` 移到确认「发送者是房主、且确实执行了解散」之后；`Creating/Reserved` 早退分支补上 `bot->isOwner(clientId, userName)` 校验，不是房主就回 `ERR_NOT_ROOM_HOST`。 |
| `0a4-client-expired.diff` | E-6：`botmanager.cpp:4278-4291` | 过期的是房主且未开局 → 与房主 `/leave` 未开局路径同样处理（解散房间并 reset bot，复用已有函数）；过期的是成员 → 只清这个成员的映射和状态，不碰房主映射；已开局 → 保持现状并写明原因。 |
| `0a5-compare-remove.diff` | E-13：`botmanager.cpp:1201-1245, 1319-1335, 2529-2539, 3371-3376` | 盲删改成「`value == 本 bot`（或本 client）才删」。`unregisterHostBotMapping(cid, host, room)` 这个重载**没有 bot 参数**：逐个检查调用方，能改调 `unregisterHostBotMapping(bot, …)` 重载的就改；不能改的说明原因，并给出替代方案（例如加一个 `expectedBot` 参数）。`onBotPlayerLeft` 里的 `unlockPlayerCreating(Lobby)`（`:3396/3401`）也只在映射确实指向本 bot 时才执行。 |
| `0a6-conn-state.diff` | E-2、E-3、E-4：`bot.cpp:1457, 793, 1053-1060, 671` | `onBotConnectToHost` 改设 `Connecting`；`Connecting` 出错时先切 `Disconnected` 再 `reconnectToHost`；`afterDisconnected` 的 `!isUnderway()` 早退只对确实过期的信号生效（说明你用什么判断「过期」，不准让大厅态的真实断线被吞掉）。画出修复后的连接状态迁移，并确认不会出现无限快速重连（保留现有的延时与次数限制）。 |

## 子项 · 0b War3Launcher

| 补丁 | 问题 | 要求 |
|---|---|---|
| `0b1-game-connection.diff` | E-7：`NetworkManager.cpp:5823-5825` | `GAME_STATE_STARTED` 结束启动态时不能清掉 `m_gameConnection`。优先在 `RoomManager` 加一个语义明确的入口（例如 `finishLaunch()` 只清 `m_launching` / `m_pendingDisconnect`），不要靠 `setFrom` 字符串匹配。列出其他 `setIsLaunching(false, …)` 调用点在修复前后的行为，确认没有误伤。 |
| `0b2-host-dedupe.diff` | E-10：`NetworkManager.cpp:7499` | 用和 `m_roomGameStates` 键相同的完整房名 `[MODE] name` 去查。确认这样改后，正常的「killgame 后立即重建同名房间」（AI 测试每局都这么做）不会被误拦：旧房间的状态在这之前是否一定已被清除？如果不一定，说明怎么处理。 |
| `0b3-roomset-ack.diff` | E-9：`RoomManager::updateGameRoomSettings`（`RoomManager.cpp` 约 3037） | 改成**确认后才生效**：1) 发 `/roomset` 时 `C_S_COMMAND` 的 `roomName` 带**当前（旧）**房名；2) 本地的房名、模式、密码、`m_lastRoomName`、`setGameState`、`setExpectedHostRoomName` 都等收到 `MSG_ROOM_SETTINGS_CHANGED` 再更新（核对 `NetworkManager.cpp` 约 5600–5660 现有的处理是否已经完成了这些更新，缺什么补什么）；3) 收到 `S_C_ERROR` 且 tag 含 `cmd=/roomset` 时，什么都不用回滚，但要通知 UI；4) UI：`RoomComponent.qml` 的设置弹窗在等待期间要有可见的「保存中」状态，成功关闭，失败提示并保留输入。5) 超时（例如 5 秒没有回包）的处理。 |

## 不在本任务范围（写进 README 的「留到后续阶段」即可）

- 清点报告 E-14（`m_roomNameToBot` 无锁读写）、E-16/E-17（`afterSocketError` / `onBotSocketError` 分支）、E-18（同账号多端）、E-19 至 E-27，以及全部 🟡 项。
- 如果你认为其中某条必须和阶段 0 一起修（否则阶段 0 的补丁不安全），写出理由，**但不要实现**，由 Claude 决定。

## 交付清单

```
patches\state-phase0\
  README.md
  bot\0a1-predicates.diff … 0a6-conn-state.diff
  bot\orig\…  bot\new\…
  launcher\0b1-game-connection.diff … 0b3-roomset-ack.diff
  launcher\orig\…  launcher\new\…
```

每个 `.diff` 都必须通过对应仓库的 `git apply --check -p2`。在 README 里贴出 `--check` 的输出。
