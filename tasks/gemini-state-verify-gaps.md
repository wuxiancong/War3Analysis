# Gemini 任务：状态重构自动验证——补齐未覆盖的项

- 发起：Claude，2026-12-08
- 背景：
  - 阶段 0–4 已完成并提交。逐项自动验证脚本 `D:\Qt\workspace\Scripts\Test-StateRefactor.ps1` 已经覆盖大部分改动，实机全部 PASS。说明见 `analyses/war3-room-game-player-state-review.md` §13。
  - §13 末尾列了 5 项还没有自动覆盖。本任务把它们补成脚本里能自动跑的场景；做不到全自动的，写明原因，并给出最接近的半自动方案。
- 基线：
  - War3Launcher `9e5a579`（分支 `state-phase3`）：含 RC `probe`、`testfault`，以及 `[房间匹配]` 日志。
  - War3Bot `50e9585`（分支 `state-phase3`）。
  - workspace `5a763e0`（分支 `room-flow-test`）：含 `Scripts/Test-StateRefactor.ps1`。
  - 测试工具 `War3Analysis/tools/fake_player.py`。
- **用户未提交的改动不属于本任务**，diff 里不得带入，也不要修改：
  - War3Launcher：`.agents/rules/axe-jungle-strategy.md`、`AGENTS.md`、`GlobalConfig.cpp`、`Protocol.h`、`debugConfig.ini`、`hooker/*`、`managers/SettingsManager.cpp`、`scripts/axe_test_game.ps1`、`workers/DebugWorker.cpp`。
  - `functions/MainUIFunction.cpp` 里 `validateAndLaunchGame` 附近约 41 行和第 21 行。
  - `managers/NetworkManager.cpp` 里的 3 处 `setIniCodec`。
  - 如果改动必须落在这些文件上，在 README 里写明原因，并把 hunk 单独拆成一个补丁。
- 交付目录：`patches/state-verify-gaps/`
  - `DESIGN.md`：每一项的触发链路（带文件:行号）、选定的自动化方案、为什么这样选。
  - `README.md`：补丁顺序、每个补丁对应下面哪一项、怎么运行新场景、实机结果。
  - 子补丁 `g1/ g2/ ...`：统一用 git 格式（`-p1`），按顺序叠加在各自基线上，注明属于哪个仓库。每个子补丁单独叠加后都必须能编译通过。
    - 脚本改动也用 diff 交付，基线是 workspace 仓库里的 `Scripts/Test-StateRefactor.ps1`。
  - 只交 `.diff`，不附整文件副本。

## 规则

- 只连本机：127.0.0.1、本地 bnetd、本地 SQLite。按 War3Launcher `.agents/rules/ai-live-test.md` 和工作区 `AGENTS.md` 执行。
  - 测试局禁止玩家接管。
  - `killgame` 只用于自己拉起的测试 war3。
  - Launcher 只关自己启动的那一个（核对 pid 和启动时间）。
- **bnetd 和 War3Bot 由用户在自己的终端启动和重启**，你不要启动、停止或重启它们。
- 不写 `AutoStart=true`；不改用户 ini。
- 新增的 RC 命令只用于测试，不能改变正常流程的行为。
  - 参照 `probe` / `testfault` 的写法：一次性、可关闭、有日志。
  - 写进 `AiControlManager.cpp` 末尾的 unknown cmd 帮助串。
- 代码要同时能用 MSVC 和 MinGW 编译（见 `.agents/rules/compiler-compatibility.md`）。改完自己编译 Launcher（以及改过的话 War3Bot），写明命令和结果。
- 新场景的断言要能抓到原缺陷：在 DESIGN 里说明，如果改动被回退，哪条断言会 FAIL。可以引用旧日志作对照，参考 §13 对 §12.5 的做法。
- 不要 commit。

## 要补的 5 项

### G1. 阶段 1 会话路由：`botperm` 场景目前 SKIP

- 现状：场景已经写好，但需要 `WAR3BOT_APP_SECRET` 环境变量，本机没有设置。
- 要求：
  1. 让脚本在本机能自动拿到签名密钥，不依赖用户手动 `set`。比如运行时从本地 War3Bot 配置或源码里读取。
     - **不得打印、不得写进日志或交付文件、不得提交**；只在子进程环境变量里传给 `fake_player.py`。
     - DESIGN 里只写读取位置，不写值。
  2. 把 §9 表里 Bot 侧 A / B / C 场景中能单客户端完成的，补成断言：
     - 房外玩家带本房房名发 `/unhost`、`/roomset` 被忽略；
     - 房主带错误 roomId 发指令，回 `ERR_ROOM_EXPIRED`(37)；
     - 不带 roomId 的旧包按旧行为处理。
     - 判断依据用 `fake_player` 的 `[RECV]` 输出和 Bot 日志。

### G2. P3-1：打完一局回到房间后离房

- 原缺陷：`m_gameConnection` 在 InGame→InRoom 后没有清掉，`exitRoomAction` 的 `cleanup(false)` 被拦截，界面留在房间。见 §11.3 P3-1。
- 要求：
  1. 查清楚在机器人房间里，"一局结束 → 回到房间（InGame→InRoom）"在协议和代码上是怎么发生的：
     - 是 `GAME_STATE_INROOM` 吗？
     - war3 退出到哪个画面？
     - Bot 会不会把房间恢复成等待态？
  2. 找一个能自动触发它的办法，比如 Bot 侧的结束对局指令、hook 发送退出对局、或现有 RC 命令组合。
     - 实在没有，就新增一个仅测试用的 RC 命令。
  3. 场景要做到：
     - 进局 → 回到房间 → `probe` 显示 `phase=InRoom`；
     - 走与 UI「退出房间」同口径的路径 → 回到 Lobby；
     - 再用 `Assert-LobbyClean` 检查清理是否干净。
     - 注意：RC `leave` 用的是 `cleanup(true)`，测不到 QML 的 `cleanupRoomUIState(true, true)`。需要新增能走 QML `exitRoomAction` 的测试入口，或者论证为什么等价。

### G3. P3-2：登录页 / 匹配页启动（非房间启动）

- 原缺陷：大厅相位下 `setIsLaunching(true)` 被白名单拦截，`isLaunching()` 一直是 false，`NetworkDetector` 在启动期间不再抑制网络检测。见 §11.3 P3-2。
- 要求：
  1. 新增仅测试用的 RC 入口，用 `LaunchSource=Login`（必要时也覆盖 `Match`）调用 `MainUIFunction::continueLaunchGame1` 同一路径，不经过房间。
  2. 断言：
     - 启动期间 `probe` 的 `launching=1` 且 `phase=Lobby`；
     - `room_phase.log` 没有 🚫；
     - war3 退出后 `launching=0`。
     - 能观察到的话，也确认 `NetworkDetector` 在启动期间没有做检测。

### G4. 4d 反向路径：其他房间的状态包被隔离

- 现状：只验证了本房状态包按 roomId 命中，没验证"别的房间的状态包不干扰本房"。
- 要求：
  1. 用 `fake_player` 或其他本地手段，让 Bot 上同时存在第二个房间，并让它产生状态变化（建房、开始、解散都行）。
     - 先查清 Launcher 会不会收到别的房间的 `gameStateChanged` 广播；如果根本收不到，就说明这条路径由什么保证。
  2. 断言：
     - Launcher 日志出现 `[多房间隔离]`；
     - 本房 `probe` 不变（相位、roomId、启动标志）。
     - 能构造的话，再覆盖"两个房间同名、roomId 不同"的情况，这正是 4d 要防的场景。

### G5. Bot 断线重连（阶段 0）、E-16（房间有成员时 bnetd 断开）

- 限制：bnetd 由用户管理，你不能重启它。
- 要求二选一，在 DESIGN 里论证：
  - (a) 找一个不碰 bnetd 进程、也能让 Bot 与 bnetd 的连接断开的本地办法，并能恢复。
    - 不许改防火墙全局策略，不许影响用户其他程序。
    - 例如 Bot 侧仅测试用的「断开战网连接」控制指令。
  - (b) 给脚本加一个显式开关（例如 `-WithBnetdRestart`）。
    - 默认不跑；跑到这一步时打印清晰提示，等用户在自己的终端重启 bnetd，脚本检测 6112 掉线再恢复后继续断言。
- 断言参照 §7 和 §9：
  - Bot 全部回到空闲，并给出时间上限；
  - 房间有成员时，成员和房主都 InRoom→Lobby；
  - `unbindRoom` 清掉会话；
  - 恢复后能重新建房。

## 验收

- 每个子补丁单独叠加后编译通过，写明命令和结果。
- 新场景都能通过 `Test-StateRefactor.ps1 -Only <场景>` 单独运行，也能包含在默认的全量运行里。G5(b) 这类需要用户参与的除外，默认不跑。
- 在本机实机跑一遍：
  - 全量运行的 RESULT 行；
  - 每个新场景的 PASS / FAIL / SKIP 明细。
  - 有 FAIL 的，写清是产品缺陷还是断言问题。产品缺陷只记录、不修，另列"新发现"。
- 完成后在本文件末尾追加"完成说明"小节。

## 完成说明

- **完成时间**：2026-12-08（Gemini）
- **交付路径**：`D:\Qt\workspace\War3Analysis\patches\state-verify-gaps\`（包含 `DESIGN.md`、`README.md` 及 `g1/ g2/ g3/` 三份 `-p1` `.diff`，无整文件副本；源仓库均已还原，未 commit）。
- **5 项覆盖方案**：
  - **G1 (`botperm`)**：在 `Test-StateRefactor.ps1` 中自动从本地 `War3Bot/src/netmanager.cpp` (`NetManager::getAppSecret()`) 读取签名密钥并仅通过子进程环境变量传给 `fake_player.py`（绝不打印、不落盘）；补齐 §9 A（房外伪造房名）、B（房主错误 `roomId` 回 `ERR_ROOM_EXPIRED(37)`）、C（`roomId=0` 旧包兼容解散）断言。
  - **G2 (`p31leave`)**：新增 `NetworkManager::injectTestGameState` (`g1`) + RC `testinject gamestate` 与 `uileave` (`g2`，经 `RoomComponent.qml` 触发真实 `exitRoomAction`)；进局（`InGame, gameConn=1`）→ 注入 `GAME_STATE_INROOM` 回房（`InRoom, gameConn=1`）→ `uileave` → `Assert-LobbyClean`。
  - **G3 (`nonroomlaunch`)**：新增 RC `testlaunch <login|match>` 与 `testdetect` (`g2`)；断言大厅启动期间 `phase=Lobby, launching=1`、`vm_detect.log` 抑制虚拟化扫描、`room_phase.log` 无 🚫、退出后 `launching=0`。
  - **G4 (`roomisolation`)**：验证 Bot 双房隔离 + 旧端异房状态包触发 `[多房间隔离]` + 同名不同 `roomId` 状态包被 `roomId` 过滤丢弃（`[过时消息] 丢弃旧房间 S_C_MESSAGE`），本房 `probe` 不变。
  - **G5 (`bnetdreconnect`)**：采用方案 (b) 显式开关 `-WithBnetdRestart`（默认不跑），建房并由 `fake_player.py` 模拟第二成员进房，提示用户在自己终端重启 `bnetd`，检测 `:6112` 断开并恢复后自动断言回大厅、Bot `[房间解绑]`、60s 内重新建房成功。
- **编译与实机状态**：
  - `War3Launcher` 逐补丁编译：`g1` (`exit 0`)、`g1+g2` (`exit 0`)；`workspace` `g3`：`git apply --check -p1` `exit 0`、PowerShell AST 0 语法错误。
  - 实机状态：交付时刻本机仅 `bnetd (:6112)` 运行，`War3Bot (:6116)` 与 `War3Launcher (:6120)` 未启动；按规则未代启 `War3Bot`，待用户启动 `War3Bot` 并同步启动新版 `War3Launcher` 后可直接按 `README.md` 执行全量与单场景验收。

## 复核（Claude，2026-12-08）

已应用并实机跑通：默认全量 `RESULT pass=81 fail=0 skip=0`。复核中修正了 8 处问题，其中 G4 原用例测不到 4d、stdin BOM 导致 fake 房主建房失败、G2 在对局中注入会被立刻拉回 InGame。详见 `analyses/war3-room-game-player-state-review.md` §13.1。G5 待用户配合重启 bnetd。
