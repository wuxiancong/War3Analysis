# 状态管理重构 · 阶段 1（War3Bot 玩家会话表）补丁说明

- **基线**: `War3Bot` `0ef17bf`（分支 `state-phase0`），协议线格式零变更
- **设计文档**: [DESIGN.md](DESIGN.md)
- **第二客户端模拟脚本**: [`tools/fake_player.py`](../../tools/fake_player.py)

---

## 1. 补丁清单与顺序应用

所有补丁均位于 `D:\Qt\workspace\War3Analysis\patches\state-phase1\`，采用递进叠加（`1b\orig == 1a\new`，依此类推），**必须按以下顺序**在 `War3Bot` 仓库中以 `-p2` 应用：

| 顺序 | 补丁文件 | 目标文件 | 核心变更 |
|---|---|---|---|
| 1 | `1a\1a-drop-client-map-copies.diff` | `include/client.h`, `src/client.cpp`, `include/botmanager.h`, `src/botmanager.cpp` | 删除 `Client` 侧 7 张零业务读取映射副本、2 把锁、4 个 `onClient*MapChanged` 槽及 `BotManager` 侧 4 个 `*MapChanged` 广播信号 |
| 2 | `1b\1b-room-generation.diff` | `include/client.h`, `include/bot.h`, `src/bot.cpp`, `include/botmanager.h`, `src/botmanager.cpp`, `src/main.cpp` | 引入 `Bot::roomGeneration`（`std::atomic<quint16>`，跳过 0）与 `GameCreateInfo::generation` / `PendingTask::generation`；13 个房间生命周期信号携带 `generation`；`BotManager::isStaleRoomEvent` 统一拦截过时事件 |
| 3 | `1c\1c-player-session.diff` | `include/botmanager.h`, `src/botmanager.cpp` | 用 `PlayerSession`（`m_sessions` + `m_sessionByUser` + `m_roomNameToBot`）取代 `BotManager` 7 张旧映射表；统一 `bindOwner`/`bindMember`/`unbindPlayer`/`unbindRoom`/`renameRoom`/`clearAllSessions`/`syncPlayerStateForRoom`；命令路由改为房主走 Owner 会话、成员走 Member/Owner 会话；加入 E-18 多端冲突监控告警 |
| 4 | `1d\1d-state-predicates.diff` | `include/bot.h`, `src/bot.cpp`, `src/botmanager.cpp`, `src/war3bot.cpp` | 引入 5 个状态谓词（`isConnectedToBnet`、`isInLobbyPhase`、`hasRoom`、`isGameLaunched`、`isClosingRoom`）；删除 `Bot::isUnderway()`；停止在内部逻辑引用 `BotState::Loading`（保留协议枚举值）；补齐 `botStateToString(Loading)` |
| 5 | `1e\1e-leftovers.diff` | `src/bot.cpp`, `src/botmanager.cpp`, `src/main.cpp` | 修复 E-14（补齐 `m_roomNameToBot` 读锁）、E-16（大厅房间态 `socketError` 走 `resetGame` + 自动重连）、E-17（`onBotSocketError` 覆盖 `BotState::Started` 解锁玩家状态）、E-20（`main.cpp` `cancel`/`start` 改为 `QueuedConnection` 投递） |
| 6 | `1f\1f-review-fixes.diff` | `include/bot.h`, `src/bot.cpp`, `include/botmanager.h`, `src/botmanager.cpp` | 阶段 1 复核修正：M-1（`disconnected`/`socketError` 中继在 `after*` 前先抓房间成员快照，彻底移除主线程跨线程 `getPlayers()`）；S-1（`unbindRoom` 校验代数，旧代解绑不动新房名映射）；S-2（`cleanupGhostRooms`/`isRoomExist` 区分整房失效与仅键陈旧） |
| 可选 | `c-protocol-drift.diff` | `include/protocol.h` | 从 `War3Launcher/Protocol.h` 同步 2 处纯声明漂移（非 Qt 环境的 `qint16` typedef；`LSC_CHECK_DISK_SPACE=14`、`LSC_ERR_DISK_SPACE_LOW=108`），不改任何结构体布局 |

应用命令示例（由 Claude 在合入阶段执行）：

```powershell
cd D:\Qt\workspace\War3Bot
git apply -p2 D:\Qt\workspace\War3Analysis\patches\state-phase1\1a\1a-drop-client-map-copies.diff
git apply -p2 D:\Qt\workspace\War3Analysis\patches\state-phase1\1b\1b-room-generation.diff
git apply -p2 D:\Qt\workspace\War3Analysis\patches\state-phase1\1c\1c-player-session.diff
git apply -p2 D:\Qt\workspace\War3Analysis\patches\state-phase1\1d\1d-state-predicates.diff
git apply -p2 D:\Qt\workspace\War3Analysis\patches\state-phase1\1e\1e-leftovers.diff
git apply -p2 D:\Qt\workspace\War3Analysis\patches\state-phase1\c-protocol-drift.diff
git apply -p2 D:\Qt\workspace\War3Analysis\patches\state-phase1\1f\1f-review-fixes.diff
```

---

## 2. `1a` 零业务读取 grep 证据

对 `War3Bot/include/client.h` 与 `War3Bot/src/client.cpp` 检索 7 张副本表及 2 把锁的所有引用，结果如下：

- **声明**：`include/client.h:1071-1080`（`m_botMapLock`、`m_ownerClientIdToBot`、`m_ownerHostNameToBot`、`m_memberClientIdToBot`、`m_memberUserNameToBot`、`m_ownerClientMapLock`、`m_ownerClientIdToClient`、`m_ownerHostNameToClient`、`m_ownerRoomNameToClient`）。
- **写入点**：仅 `src/client.cpp:9284-9347` 的 4 个 `onClient*MapChanged` 槽写入 4 张 `*ToBot` 表；3 张 `*ToClient` 表全仓 **0 处写入**。
- **读取点**：仅 `src/client.cpp:8111-8129` 的 `Client::estimateMemoryUsage()` 统计其内存占用。**全仓 0 处业务读取**。

---

## 3. `git apply --check -p2` 验证输出

在基线 `War3Bot`（`0ef17bf`）上直接校验独立补丁，并在隔离临时副本中按顺序执行 `check` + `apply`：

```text
War3Bot direct check 1a: 0
War3Bot direct check c-protocol-drift: 0
1a-drop-client-map-copies.diff -> check=0 apply=0
1b-room-generation.diff -> check=0 apply=0
1c-player-session.diff -> check=0 apply=0
1d-state-predicates.diff -> check=0 apply=0
1e-leftovers.diff -> check=0 apply=0
c-protocol-drift.diff -> check=0 apply=0
1f-review-fixes.diff -> check=0 apply=0
--- War3Bot git status ---
(clean - no modifications)
```

---

## 4. 真机验证步骤（含 `fake_player.py` 复现命令）

> 前提：Claude 合入补丁、编译并同步至 `C:\War3Run` 后，按 `Scripts\Start-LocalServers.ps1` 启动本地 `bnetd (:6112)` → `War3Bot (:6116)` → `War3Launcher`。所有 `fake_player.py` 命令默认连接 `127.0.0.1:6116`。
> 先在终端设置环境变量：`$env:WAR3BOT_APP_SECRET = "<本地签名密钥>"`

### 4.1 场景 A5(a)：跨房伪造 `roomName` 命令路由隔离

1. 玩家 A 在真机 Launcher 建房（房名 `RoomA`）。
2. 启动 `fake_player.py` 注册玩家 B（不在任何房间或作为房间 B 成员），携带 `RoomA` 发送 `/unhost` 或 `/roomset`：
   ```powershell
   python D:\Qt\workspace\War3Analysis\tools\fake_player.py cmd `
     --user playerB --client-id cid-playerB --room "RoomA" --command "/unhost"
   ```
3. **预期**：`War3Bot` 日志按 Owner 会话路由未命中（或若 B 是某房普通成员则直接回 `ERR_NOT_ROOM_HOST`），**不会**把 `RoomA` 解散或修改配置。

### 4.2 场景 A5(b)：非房主成员发房主命令拦截

1. 玩家 A 建房 `RoomA`（查看 War3Bot 日志中该 Bot 的 W3GS 监听端口，例如 `6113`）。
2. 玩家 B 通过交互模式预加入并连入 W3GS 房间：
   ```powershell
   python D:\Qt\workspace\War3Analysis\tools\fake_player.py interactive --user playerB --client-id cid-playerB
   # 在交互提示符下依次输入：
   prejoin RoomA HostA
   w3gs join 6113
   room RoomA
   cmd /start
   cmd /unhost
   cmd /roomset -ap TestHack
   ```
3. **预期**：`fake_player.py` 收到 `S_C_ERROR`（`ERR_NOT_ROOM_HOST`），`War3Bot` 日志打印 `🚫 [权限拦截] 非房主成员 playerB ... 试图执行房主命令 ...`，`RoomA` 不受任何影响。

### 4.3 场景 A5(c)：同账号多 `clientId` 并发会话监控（E-18）

1. 玩家 A 用真机 Launcher 建房 `RoomA`。
2. 用另一个 `clientId` 但相同 `--user HostA` 连接 `fake_player.py` 并加入另一房间 `RoomB`（或在房间 B 触发 `bindMember`/`bindOwner`）：
   ```powershell
   python D:\Qt\workspace\War3Analysis\tools\fake_player.py join-and-leave `
     --user HostA --client-id cid-hostA-second --room "RoomB" --host-name "HostB" --w3gs-port 6114 --hold 5
   ```
3. **预期**：`War3Bot` 日志打印 `⚠ [多端冲突/E-18] 账号 [HostA] 已有活跃会话 ...`，且 `RoomA` 房主原 `clientId` 的会话仍可通过 `m_sessions[cid]` 正常操作。

### 4.4 场景 A5(d)：客户端停止心跳触发 60s `onBotClientExpired`

1. **普通成员过期**：玩家 B 通过 `fake_player.py` 进房后输入 `hb off`，等待 65 秒。
   - **预期**：`War3Bot` 日志打印 `🧹 [自动回收] 检测到 ClientId cid-playerB (成员) 会话已过期`，仅解绑 B 自身会话，**房主 A 的房间保持完好**。
2. **房主过期**：用 `fake_player.py` 建房（`cmd /host -ap ExpireRoom`）后输入 `hb off`，等待 65 秒。
   - **预期**：`War3Bot` 日志打印 `🧹 [自动回收] ... (房主) 会话已过期`，解绑房间并触发 `unhost`/`resetGame` 回收 Bot。

### 4.5 场景 E-5 / E-6：旧房迟到事件不误清玩家新房状态

1. 玩家 B 加入 `RoomA`（Bot-1，`gen=1`），快速退出 `RoomA` 并立即加入 `RoomB`（Bot-2，`gen=1`）或由同一 Bot-1 复用建立的新房（`gen=2`）。
   ```powershell
   python D:\Qt\workspace\War3Analysis\tools\fake_player.py join-and-leave `
     --user playerB --client-id cid-playerB --room "RoomA" --host-name "HostA" --w3gs-port 6113 --hold 2 --send-leave
   ```
2. **预期**：即使 `RoomA` 产生延迟的 `playerLeft` / `gameCancelled` 事件，也会被 `isStaleRoomEvent`（同 Bot 复用时 `eventGen != currentGen`）或 `unbindPlayer` + `syncPlayerStateForRoom`（跨 Bot 时 `(bot, gen)` 不匹配）拦截，`War3Bot` 日志出现 `⏭ [过时事件]` 或 `⏭ [状态保护]`，玩家 B 在新房的 `PlayerState::InRoom` 不会被清回 `Lobby`。

### 4.6 场景：普通成员 `/leave`

1. 玩家 B 通过 `join-and-leave --send-leave` 加入 `RoomA` 并在 5 秒后发 `/leave` + 断开 W3GS。
2. **预期**：仅断开玩家 B、`unbindPlayer` 清理 B 的会话并将 B 恢复至 `Lobby`；`RoomA` 继续正常运行，房主 A 与其他成员不受影响。

### 4.7 场景 E-16 / E-17 / M-1：断线回收、已开局解锁与房间成员全员通告

- **M-1（房间等待期断线全员通知与状态解锁）**：
  1. 真机房主 A 建房 `RoomA`（处于 `Waiting`），使用 `fake_player.py`（`interactive` 模式执行 `prejoin RoomA HostA` + `w3gs join <port>`）让普通成员 B 加入房间；
  2. 停掉本地 `bnetd` 触发 Bot `socketError` / `disconnected`；
  3. **预期**：`fake_player.py` 终端打印收到 `S_C_MESSAGE`（`code=MSG_HOST_UNHOST_GAME`），`War3Bot` 日志打印 `⚠ [房间大厅中断/E-16]` 与 `🚨 [等待中断] 客户端: cid-playerB | 决策: 恢复玩家状态为大厅`，成员 B 的 `PlayerState` 回到 `Lobby`（重新建房/进房不报“已在游戏中”），且 Bot 自动重连回 `Idle`。
- **E-17（已开局断线解锁）**：对局进入 `Started` 后触发 Bot `socketError`，验证 `War3Bot` 日志打印 `🚨 [对局中断]` 并将全员 `PlayerState` 解锁回 `Lobby`。

---

## 5. E-18（同账号多端登录冲突）后续策略选项

本阶段按要求仅在 `bindOwner` / `bindMember` 中记录 `⚠ [多端冲突/E-18]` 监控告警，**不做强制拦截**。后续建议在以下两种策略中择一落盘：

| 策略 | 行为 | 优点 | 代价/注意点 |
|---|---|---|---|
| **方案 A：拒绝新端（推荐）** | 当账号在 `m_sessionByUser` 已有活跃会话且 `clientId` 不同时，拒绝新端的 `/host` 或 `preJoinRoom`，回发明确错误码（如 `ERR_ALREADY_IN_ROOM` / 新增 `ERR_ACCOUNT_BUSY_OTHER_CLIENT`） | 零副作用、不打断正在进行或等待中的原客户端，符合“先来先占”预期 | 若旧端异常崩溃未发 `/leave`，用户需等待 60s 心跳过期（或提供手动顶号确认） |
| **方案 B：顶号踢旧端** | 新端建房/进房时主动注销旧 `clientId` 的会话并向旧端下发通知/断开 W3GS，再绑定新端 | 旧端僵尸连接可立即被新端自愈，无需等 60s | 若旧端是房主或已开局（`isGameLaunched()`），强制顶号会误拆房间或踢掉局内玩家，需对已开局做豁免 |

---

## 6. 留给阶段 2 / 阶段 3 的遗留项

以下事项超出阶段 1 边界，已明确保留至后续阶段：

1. **阶段 2（协议演进）**：
   - 在控制协议中正式引入 `roomId = (botId << 16) | roomGeneration`（本阶段 `generation` 跳过 0 已为该编码铺好路）。
   - `C_S_COMMAND` / `S_C_MESSAGE` / `S_C_ERROR` 携带 `roomId`，让 Launcher 侧也能丢弃过时房间的异步回包。
   - 服务端权威下发 `roomSnapshot`，替代 Launcher 侧分散的本地乐观状态推导。
2. **阶段 3（Launcher 状态机收敛 & `NetManager` 整合）**：
   - Launcher 侧 `GameRoomController` 统一管理房间/对局状态机（消灭 `RoomManager` / `GameManager` / `NetworkManager` 的重复字段）。
   - `NetManager::m_players` 与 `BotManager::m_sessions` 进一步打通或合并玩家生命周期事件，并落地上述 E-18 的最终选定策略。
   - 清理 `War3Bot` 中仍存在的零星跨线程控制台辅助命令（如 `main.cpp` 中的 `stop` 直接调用 `bot->client->cancelGame()`，本次 `1e` 已按任务范围修复 E-20 指定的 `cancel` 与 `start`）。
