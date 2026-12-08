# 房间 / 游戏 / 玩家状态重构：总结

- 作者：Claude Opus 5.5
- 时间：2026-12-08
- 目的：汇总阶段 0–4 及自动验证的全部改动、提交、验证结果和遗留项。
- 详细过程（问题清单、每阶段复核、实机记录）见 `war3-room-game-player-state-review.md` §0–§13.1。清点报告见 `war3-state-inventory.md`。
- 分工：Gemini 负责清点和写补丁；Claude 负责复核、修补、编译、实机测试和提交。

## 1. 结论：是否全部完成

| 部分 | 状态 |
|---|---|
| 阶段 0–4 重构 | **完成**。已编译、实机通过、已提交（未推送） |
| 逐项自动验证（`Test-StateRefactor.ps1`） | **完成**。默认全量 `pass=81 fail=0 skip=0` |
| 补齐验证缺口（G1–G5） | 已实机跑通，**还没提交**（见第 5 节） |
| 重构之外的遗留问题 | 有几项，见第 6 节。都不阻塞，也都不是重构引入的 |

## 2. 为什么要重构

起因：建房后立刻被退出房间、离房再建房时旧房消息误清新房，等等。根本问题有三个：

1. **没有房间 ID**：房间名就是主键，同名房、改名、旧房的迟到消息都会串。
2. **War3Bot 里"玩家在哪个房间"有多份真相**：多张映射表互相不同步。
3. **War3Launcher 用一组彼此独立的 bool 表示房间状态**，没有状态机，非法组合随处可见。

## 3. 各阶段改动

### 阶段 0：先修已确认的缺陷

**War3Bot**（`0ef17bf`）

- `/roomset`、`/leave` 的"已开局"判断改成显式的状态集合。
- `gameCancelled` 先缓存参数再 reset，以前发出的是已清空的值。
- `/unhost` 先校验房主身份再解锁。
- `onBotClientExpired` 区分房主和成员；房主过期时执行 `resetGame`。
- 4 处盲删改为 compare-and-remove。
- 连接状态机修了 3 处，原先断线后永远不重连。
  - 大厅态真实断线后自动重连；`afterDisconnected` 和 `afterSocketError` 两个入口都补上。
  - 重连改为指数退避（单次最长 30 秒），去掉"最多 5 次"的上限。

**War3Launcher**（`4f422fd`，同时含第三批跨线程修复）

- `GAME_STATE_STARTED` 不再清掉"游戏连接接管"标记。
- `/host` 查重改用完整房名。以前用短名查，永远查不到。
- `/roomset` 包里带旧房名，等服务端确认后才改本地，出错时回滚。
- 设置弹窗修了漏接失败信号的问题。
- 建房预览不再误改当前房名。

### 阶段 1：Bot 玩家会话表与房间代数（`a032714`，+906/−1034）

- 新增玩家会话表，作为"谁在哪个房间"的唯一来源；删除 `Client` 侧 7 张无人读取的映射副本。
- 引入房间代数（generation），每次建房 +1；过期事件直接丢弃。
- 用状态谓词代替散落的状态判断。
- 实测发现并修复：
  - `QAbstractSocket::SocketError` 没有注册元类型，`Bot::socketError` 从来没送到过 BotManager。
  - 因此 E-16 / E-17 通知、建房中断通知、批量掉线告警以前全部不生效。

### 阶段 2：协议携带 roomId

- **War3Bot**（`2d3bc40`）
  - `roomId = (botId<<16) | generation`。
  - 5 个包在尾部追加 `quint32 roomId`，靠包长区分新旧端，不升级协议版本。
  - 带过时 roomId 的指令回 `ERR_ROOM_EXPIRED`(37)。
  - Client 线程发出的消息也带上 roomId（R-1）。
  - **机器人账号让位**：Bot 发现账号正被在线玩家使用时，不登录战网，稍后再查。这解决了 Bot 与 Launcher 测试账号互相顶号、导致"建房后立刻退出房间"的问题。
- **War3Launcher**（`8bc82ae`）
  - 按 roomId 过滤过时房间消息。
  - 记录最近退役的 roomId 并丢弃其迟到消息（R-2）。
  - 收到 `ERR_ROOM_EXPIRED` 时区分"无会话"和"实际在另一房间"（R-3、R-5）。
  - 新增 RC 自动化命令：`host [房名]`、`room`、`leave`、`unhost`。
  - 新增 `Scripts/Test-RoomFlow.ps1`（workspace `23a75d5`）。

### 阶段 3：Launcher 房间状态机

- **War3Launcher**（`91cf31d`，+459/−251）
  - 用 `RoomPhase { Lobby, Creating, Joining, InRoom, Launching, InGame }` 代替 4 个独立 bool。
  - 唯一入口 `transition()`：带白名单，锁内改相位，锁外发信号；非法迁移记 🚫 日志。
  - `isInRoom` / `isLaunching` 等改为由相位派生的只读属性；`RoomComponent.qml` 中 28 处直接写属性改为意图调用。
  - 自进新房时保留 roomId（R-4）；cleanup 时主动清理房间状态缓存（N-4）。
  - 复核时修的问题：
    - P3-1：打完一局回房后点"退出房间"，界面卡在房间。
    - P3-2：非房间启动（登录页、匹配页）被白名单拦截，`isLaunching` 一直为 false。
    - P3-6：回房来源名被改名后，接管保护失效。
- **War3Bot**（`ebd666c`）
  - N-5：`ERR_NOT_ROOM_HOST` 带上 roomId。
  - `resetGame` 先断开 socket 信号。

### 阶段 4：收尾

- **War3Bot**（`50e9585`）
  - 同一房间第二次 `/start` 时刷新 120 秒启动保护。
  - 已接管的玩家改下发 mode=2。
  - 已在启动中时不重复广播。
- **War3Launcher**（`3bda3ce`）
  - IpcManager 缓存 connect 重定向端点；共享内存重置后写回，离房时清除。
  - 离房时清空陈旧的 `m_lastRoomName`（E-26）。
  - `isTargetingMyRoom` 两端 roomId 都非 0 时按 roomId 判定；只在建房中才回退到房名。
  - **精确注入失败时不再误退房**（用户报的"卡在 35%，显示注入模块失败"）：
    - 精确注入阶段的错误先暂存；
    - 自动回退到延迟注入时，不上报，也不退出启动态；
    - 只有不走回退时才补报。
    - 原先错误上报会把相位退回房间，新 war3 登录战网后顶掉 Launcher 自己的连接，最终房间被清掉。

## 4. 自动验证

### 4.1 脚本

`D:\Qt\workspace\Scripts\Test-StateRefactor.ps1`（workspace `5a763e0`；补齐部分未提交）：

- 全程 RemoteControl + 日志断言，每条断言标注改动编号。
- 有 war3 在跑时拒绝执行，避免误杀对局。
- 用法：
  - `-Only <场景,...>`：只跑指定场景。
  - `-WithBnetdRestart`：加跑 G5，需要用户在自己的终端重启 bnetd。

| 场景 | 覆盖 |
|---|---|
| `roomflow` | 阶段 2 roomId 唯一 / 清零，R-5，4b，4c |
| `createcancel` / `leavelaunch` | 阶段 3：建房中取消、启动中离房 |
| `relaunch` | 阶段 3，0b 接管标记，4a / 4A 同房二次启动，4b 重定向，4d 按 roomId 命中 |
| `hostsame` | 0b：同名房查重 |
| `injectfallback` | §12.5：精确注入失败 → 延迟注入回退，不退出启动态 |
| `botperm` | 阶段 1 / 2：房外伪造房名、错误 roomId 回 37、旧包兼容 |
| `p31leave` | P3-1：带接管标记回房后，走 QML「退出房间」 |
| `nonroomlaunch` | P3-2：登录页 / 匹配页启动 |
| `roomisolation` | 4d 反向：其他房间、同名不同 roomId、同 roomId 改名 |
| `bnetdreconnect` | 阶段 0 Bot 重连、E-16 |

### 4.2 为验证新增的测试接口

全部仅供测试使用，不改变正常流程。

| 接口 | 位置 | 状态 |
|---|---|---|
| RC `probe`：状态机内部字段快照 | `AiControlManager` | 已提交 `9e5a579` |
| RC `testfault preciseinject`：一次性让精确注入失败 | `AiControlManager`、`MainUIFunction` | 已提交 |
| `[房间匹配] 依据=roomId/房名` 日志 | `NetworkManager` | 已提交 |
| RC `host` 固定停在房间。以前上一次 `startgame` 清掉 hold 后，`host` 会自动开局 | `AiControlManager` | 已提交 |
| RC `uileave`：走 QML `exitRoomAction` | `AiControlManager`、`RoomComponent.qml` | 未提交 |
| RC `testlaunch <login\|match>`、`testdetect` | `AiControlManager` | 未提交 |
| RC `testinject gamestate`、`NetworkManager::injectTestGameState` | `AiControlManager`、`NetworkManager` | 未提交 |
| `fake_player.py`：去掉 stdin 首行的 BOM；`prejoin` 支持带引号的房名 | `War3Analysis/tools` | 未提交 |

### 4.3 实机结果（2026-12-08）

- 默认全量：`RESULT pass=81 fail=0 skip=0`。
- G5（用户 03:18 手动运行，以下根据日志判断）：
  - 03:18:57 bnetd 断开，房主 Launcher `InRoom → Lobby`；Bot 解绑房间 `[AP83] SR_e16`（`onBotSocketError`）。
  - 03:19:19 起各 Bot 自动重连。
  - 03:19:37 新建房 `[AP83] SR_e16_after` 成功。
  - 注意：解绑时只移除了 1 个会话（房主）。`fake_player` 只发了 prejoin，没有走 W3GS 进房，所以"房间里有真实成员"这一前提没有真正构造出来。
- 没有自动覆盖、只经代码审查的：
  - 正常打完一局（计分画面）后的流程。P3-1 用"war3 进房后、倒计时前"的同一状态代替。

## 5. 未提交的内容

| 仓库 | 文件 | 内容 |
|---|---|---|
| War3Launcher（`state-phase3`） | `components/RoomComponent.qml`、`managers/AiControlManager.{h,cpp}`、`managers/NetworkManager.h` | 补齐验证用的测试接口 |
| War3Launcher | `managers/NetworkManager.cpp` | 只提交 `injectTestGameState` 那一段；文件里另有用户的 `setIniCodec` 改动 |
| workspace（`room-flow-test`） | `Scripts/Test-StateRefactor.ps1` | G1–G5 场景及修正 |
| War3Analysis（`state-refactor-docs`） | `tools/fake_player.py`、复核文档 §13.1、`tasks/gemini-state-verify-gaps.md`、`patches/state-verify-gaps/`、本文档 | — |

所有提交都没有推送。用户自己的未提交改动（`hooker/*`、`Protocol.h`、`SettingsManager.cpp`、`MainUIFunction.cpp` 中用户的部分等）从未被提交。

## 6. 遗留问题

都不是重构引入的，也不阻塞；按建议优先级排列。

1. **快速 kill 后重新启动，war3 偶发卡住。** 三次都发生在"启动中 kill 后约 7 秒内重新启动"：
   - 卡在连接战网（Code 305）；
   - 精确注入失败；
   - 载图时不发 0x23。

   疑似 war3 或 hook 侧有残留状态（共享内存、IPC、句柄）。超出重构范围，已建议单独排查。
2. **E-16 的"有真实成员"场景**：需要 `fake_player` 走 W3GS 0x1E 真正进房后再重启 bnetd。
3. **`Bot::gameListUpdated(QVector<GameListInfo>)` 可能送不到。** 阶段 2 的 2d 已经补注册 `GameListInfo` 元类型，但没有专门验证这条信号。
4. **`Client::resetGame` 中途多走一次"继承房主"流程**：多余，但无害。
5. P3-3：`InGame → Launching` 不在白名单；目前实测没有出现。
6. 4d 的建房回退条件，可以考虑改为 `isCreating() || isCreateProcessing()`（§12.2 注 3）。
7. RC `host` 不经 `createGameRoom`，所以房内 `lastRoomName` 为空。只影响测试路径，界面建房不受影响。

## 7. 提交一览

| 仓库 / 分支 | 提交 |
|---|---|
| War3Bot `state-phase3` | `0ef17bf` 阶段 0 → `a032714` 阶段 1 → `2d3bc40` 阶段 2 → `ebd666c` 阶段 3 → `50e9585` 阶段 4 |
| War3Launcher `state-phase3` | `4f422fd` 阶段 0 → `8bc82ae` 阶段 2 → `91cf31d` 阶段 3 → `3bda3ce` 阶段 4 → `9e5a579` 自动验证接口 |
| workspace `room-flow-test` | `23a75d5` Test-RoomFlow.ps1 → `5a763e0` Test-StateRefactor.ps1 |
| War3Analysis `state-refactor-docs` | `95c8c8d` 阶段 0/1 → `446b074` → `52086ce` 阶段 2 → `41c2036` 阶段 3 → `6c00241` 阶段 4 → `e05397e` §13 |
