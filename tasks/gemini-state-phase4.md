# Gemini 任务：状态重构收尾（阶段 4）——同房重新启动失败、E-26 陈旧房名

- 发起：Claude，2026-12-07
- 背景：
  - 阶段 0–3 已完成并提交，复核与实机记录见 `analyses/war3-room-game-player-state-review.md` §10、§11（重点看 §11.5 末尾"观察"）。
  - 本任务处理阶段 3 实机测试暴露的 1 个问题，加 1 条清点报告遗留项。
- 基线：
  - War3Launcher `91cf31d`（分支 `state-phase3`）
  - War3Bot `ebd666c`（分支 `state-phase3`）
  - bnetd（pvpgn）源码如需查看：`D:\War3Server` 及 workspace 下 War3Server 源码目录；**只读，除非 DESIGN 里论证必须改**。
- 注意：War3Launcher 工作区有用户未提交的改动，**不属于本任务，diff 里不得带入，也不要修改这些文件**：
  - `.agents/rules/axe-jungle-strategy.md`、`AGENTS.md`、`GlobalConfig.cpp`、`debugConfig.ini`
  - `functions/MainUIFunction.cpp`、`hooker/*`、`managers/SettingsManager.cpp`、`scripts/axe_test_game.ps1`、`workers/DebugWorker.cpp`
  - `Protocol.h` 中的 2 行 `LSC_*`
  - `managers/NetworkManager.cpp` 中的 3 处 `setIniCodec`
  - 如果某处改动必须落在这些文件上，在 README 里写明原因，并把 hunk 单独拆成一个补丁。
- 交付目录：`patches/state-phase4/`
  - `DESIGN.md`：根因分析（带文件:行号和日志证据）和修法说明。
  - `README.md`：补丁顺序、每个补丁做了什么、对应下面哪一条、建议的实机验证步骤。
  - 子补丁 `4a/ 4b/ ...`，统一用 git 格式（`-p1`），按顺序叠加在基线上；**每个子补丁单独叠加后都必须能编译通过**。
  - 只交 `.diff` 即可，**不要**再附 `a/`、`b/` 整文件副本（上一阶段这些副本让提交多了 10 万行）。
- 规则：
  - 不改协议线格式（新增字段要向后兼容，旧端可忽略）；锁内不发信号，也不调用 getter；只能连本地 127.0.0.1。
  - 代码必须同时能用 MSVC 和 MinGW 编译（见 War3Launcher `.agents/rules/compiler-compatibility.md`）。
  - 改完自己编译 Launcher 和 War3Bot，确认能编过（上一阶段只做了 `git apply --check`，这次要真编译）。
  - 不要 commit。

## 4A. 启动中杀掉 war3 后，同房间再次开始，新的 war3 进不了房（主任务）

### 现象（2026-12-07 实机，RemoteControl 驱动）

1. 房主 TestUser01 建房 `[AP83] P3_killlaunch`（Bot-3 / TestBot03，roomId 0x30003），房内只有房主 + 机器人。
2. 16:43:36 `startgame`（房主 `/start`）→ Bot 进入启动态，开 120 s 启动保护，下发启动；war3 拉起。
3. 约 16:43:4x `killgame` 杀掉 war3（尚未发 0x1E 加入）。Launcher 正确留在房间：相位 `Launching -> InRoom`（`handleWar3ProcessExited` 启动阶段分支），可再次点"重新启动"。
4. 16:43:47 再次 `/start`：Bot 日志 `[下发启动] 来源: 平台客户端 [待拉起 ⏳] | 模式: 1 (需拉起魔兽)`，玩家状态 `Starting -> Starting`；Launcher 再次拉起 war3（pid 9516，hook 注入正常，日志与正常启动一致）。
5. 新 war3 **始终没有发 W3GS 0x1E 加入请求**；16:45:37 Bot `[启动保护] 保护倒计时已到`，Launcher 收到 `SYNC_PROTECTION_TIME` 结束 → `Launching -> InRoom (Expire Launch Protection)`。房主停在房间，war3 停在主界面/战网。
6. 对照：同样流程不杀 war3 时，war3 启动约 4 s 后发 0x1E，Bot `[槽位接管] 检测到真实魔兽连入` 并完成接管（16:41:04 的 `P3_killingame` 局）。

### 已知线索

- bnetd 日志在首次 `/start` 之后，Launcher 侧战网连接（conn [820]，TestUser01）的游戏列表请求一直是 `GAMELISTREPLY sent 0 of 0 games`：机器人房间进入启动态后已从战网游戏列表下架（或标为已开始）。
- 推测：新 war3 靠战网列表 / 按房名加入机器人房间，房间下架后找不到，于是不发 0x1E。**这是推测，需要你用代码和日志证实或推翻。**
- 日志位置：Bot `D:\var\log\war3bot\war3bot*.log`（16:43:30–16:45:40）；Launcher `C:\War3Run\War3Launcher\logs\`（`room_phase.log`、`game_launch.log`、`server_message.log`、`game_monitor.log`）；bnetd `D:\War3Server\var\bnetd.log`。

### 要求

1. 在 DESIGN.md 中写清楚：
   - 正常启动时 war3 是怎么找到并加入机器人房间的（hook 自动加入？战网列表？Bot 下发的地址？），列出完整链路和文件:行号。
   - 首次 `/start` 后，机器人房间在战网上的状态如何变化（下架 / 标记已开始 / 关闭公告），由哪段代码触发。
   - 第二次 `/start` 时，Bot 走了哪条分支（日志显示没有重新开启保护倒计时，玩家状态 `Starting -> Starting`），以及为什么新 war3 无法加入。
   - 旧版本（阶段 2 之前，例如 War3Bot `0ef17bf` 之前）是否同样如此，即这是原有限制还是重构引入的。
2. 修法，选一种并论证：
   - (a) 启动阶段玩家的 war3 进程退出时，Bot 把房间恢复到可加入态（重新上架 / 回到等待态），玩家可以再次 `/start`；
   - (b) 第二次 `/start` 时 Bot 识别"已在启动中且玩家 war3 未接管"，重新执行完整启动序列（含重新上架 / 重新开保护）；
   - (c) 其他更合理的方案。
   - 无论哪种，都要处理：多人房间里只有一人的 war3 退出、其他人已接管的情况；启动保护计时器；`isLaunching` 相关状态（Bot 和 Launcher 两侧）。
3. 不能破坏：正常启动、对局中杀 war3 回大厅、启动中离房（阶段 3 实机均通过，见 §11.5 表格）。

## 4B. E-26：离房后 `m_lastRoomName` 残留（次要）

- 清点报告 `analyses/war3-state-inventory.md` 第 477 行（E-26）、第 344 行：`RoomManager::m_lastRoomName` 离房后没有清除。
  - killgame 后 `/leave` 包里带的是陈旧房名；Bot 现在按成员 clientId 兜底，所以仍能找对房间（复核 §7"新发现"）。
  - 他人建同名房时，`NetworkManager` 中按房名判断的 `isTargetingMyRoom` 可能误命中（`NetworkManager.cpp` 约 5752 行附近，以当前基线行号为准）。
- 阶段 2/3 已经用 roomId 过滤了大部分房间消息。请：
  1. 列出 `m_lastRoomName` 当前所有读写点，说明哪些仍然必要（例如建房后、服务端确认前的过渡期），哪些可以用 roomId 或 `m_roomName` 取代。
  2. 在不再需要时清掉它（例如 cleanup 时，或 roomId 已确认时），并让 `/leave` 等命令优先携带当前 roomId / 当前房名。
  3. `isTargetingMyRoom` 的房名兜底只在 roomId 为 0（旧端）时使用。

## 验收

- 每个子补丁单独叠加后，War3Bot 和 War3Launcher 均编译通过（写明编译命令和结果）。
- README 给出实机验证步骤，尽量用 RemoteControl 命令（`host`、`room`、`startgame`、`killgame`、`leave`、`unhost`）和 `Scripts\Test-RoomFlow.ps1`，不要求人工点界面。至少包括：
  - 4A：建房 → `startgame` → war3 出现后立即 `killgame` → 再次 `startgame` → 进入对局（`room` 显示 `inGame=1`）。
  - 回归：`Test-RoomFlow.ps1 -Rounds 3`、对局中 `killgame`、启动中 `leave`。
- 不要 commit；完成后在本文件末尾追加"完成说明"小节。

## 完成说明

- **完成时间**：2026-12-07（Gemini）
- **交付路径**：`D:\Qt\workspace\War3Analysis\patches\state-phase4\`（仅包含 `DESIGN.md`、`README.md` 及 4 份 `-p1` `.diff`，无 `a/`、`b/` 整文件副本）。
- **4A 核查结论与修复**：
  - 经源码、`bnetd.log`（`Dec 07 16:43:33–16:45:40` 房间始终 `Status=2 / open`；原线索 `conn [820] sent 0 of 0 games` 系同文件 10 天前 `Nov 27` 日志）及实机复现（`[AP83] p4_repro` 二次 `startgame` 正常进入 `inGame=1`），证实 Bot 在启动阶段从未向战网下架房间；16:43:51 PID 9516 是在连接战网前偶发卡在 `Code:305`（未调用 `ws2_32!connect()`）。
  - 同时修复了二次 `/start` 路径上 4 项真实缺陷：Bot 侧 `4a/4a-bot-relaunch-protection.diff`（重开刷新 120s 启动保护、多人房已接管队友下发 `mode=2` 避免二次拉起、跳过重复 `STARTING -> STARTING` 广播）；Launcher 侧 `4b/4b-launcher-relaunch-redirect-cache.diff`（`IpcManager` 缓存连接重定向端点并在 `updateGlobalConfigToSharedMemory` 回写，避免 `killgame` 触发 `resetIpc()` 丢失重定向）。
- **4B（E-26）修复**：
  - `4c/4c-launcher-e26-roommanager.diff`：`RoomManager::cleanup()` 捕获 `lastRoomToClear` 后在写锁内清零 `m_lastRoomName`。
  - `4d/4d-launcher-e26-networkmanager.diff`（因 `NetworkManager.cpp` 含用户未提交 `setIniCodec`，按规则单独拆包且不带入用户改动）：`isTargetingMyRoom` 优先按 `roomId` 匹配（仅 `roomId == 0` 时回退房名），`handleChatCommand` 仅在 `isCreating()` 过渡期回退 `lastRoomName()`。
- **编译验证**：在 MSVC 32-bit Release 下逐补丁叠加编译：`War3Bot`（`4a`）`exit=0`；`War3Launcher`（`4b`、`4b+4c`、`4b+4c+4d`）均 `exit=0`，验证完成后均已干净还原，未 commit。
