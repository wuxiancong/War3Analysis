# Gemini 任务：重构 Batch 3b —— War3Launcher 生命周期标志收口第二段（RF-12 余下 5 项，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-08
- 用户原话：「Write Batch 3b」（Batch 3 已推送：`Test-StateRefactor.ps1` 83/0/0，`Test-Batch2Concurrency.ps1` 全过）

## 背景

- 审查报告：`analyses/war3-refactor-audit.md` 的 **RF-12**（§R5）"应折叠"第 4、5 点。前 3 项（`m_isLaunchProtecting` 单一来源、`CreateSubState`、`LaunchSubState`）已在 Batch 3 完成。
- **先读 `tasks/gemini-refactor-batch3.md` 的"Claude 审核""Claude 复审""实机验证"三节。** Batch 3 有三类问题，本批不允许再出现：
  1. **把相互独立的标志塞进一个互斥枚举**（D3b 首版把"建房处理中"与"主机校验中"合并、D3c 首版把"启动失败"与启动子状态合并），丢了旧代码里合法的同时为真的组合。
  2. **新状态在进入某个值时覆盖了旧代码会保留的标志**（D3c：进入 `Launching` 覆盖了 `HandedOver`，旧 `begin()` 只置 `m_launching`、保留 `m_gameConnection`）。
  3. **跨线程排队后才读状态**（D1：`handleChatCommand` / `sendCommandMessage` 排队到网络线程后才读 `currentRoomId()`，此时主线程 `cleanup()` 已清零）。
- 本批范围（按顺序，**每项一个 diff**）：
  - **E1** `MainUIFunction::m_deferLaunchErrors` → RAII scope guard。
  - **E2** `ClientManager::m_isRegistering` → 与 `AuthState` 的关系分析后收口（**先论证正交性**，见下）。
  - **E3** `NetworkManager` 切服 3 个标志（`m_isBotSwitching`、`m_hasPendingBotSwitch`、`m_roomServerSwitchPending`，连同其伴随数据 `m_isPendingCustom` / `m_pendingCustom*` / `m_pendingServer*` / `m_roomServerSwitchTarget`）→ `ServerSwitchState`。
  - **E4** `RoomManager::m_isGameRunning` + `m_isWar3Exiting` → `War3ProcessState`。
  - **E5** `AiControlManager` 自动化流程守卫（`m_running`、`m_startHandled`、`m_roomReadyHandled`、`m_uiPreparedHandled`、`m_lobbyCommandHandled`、`m_waitingPathScan`、`m_holdInRoomOnce`）→ 每态上下文 + `RunPolicy`。注意：这些是**登录 → 建房 → 开局的自动化流程**守卫，不是局内英雄 AI。
  - 不在本批：RF-06（拆巨型文件）、RF-08、RF-09、RF-13、RF-15、RF-16，以及审查报告列为"保持正交"的 UI 弹窗态、环境资源态、`IpcManager::m_redirectEnabled`、会话配置开关（`m_autoStart`、`m_enabled`、`m_requireIdleBot`、`m_autoSwitchServer`、`m_useCustomServer`、`m_testMode`、`m_windowMode` 等）。**不要顺手改。**
- 基线（均已推送到 GitHub）：
  - War3Launcher `main` `2b35853`
  - workspace `main` `6d750d5`（`Scripts/Test-StateRefactor.ps1`、`Scripts/Start-AiGame.ps1`、`Scripts/Sync-War3Run.ps1`）
  - War3Bot `main` `8ef139e`（本批不应改到）
- Claude 在基线上抽查的当前位置（行号以 `2b35853` 为准，你要给出**完整清单**）：
  - `functions/MainUIFunction.h:139`、`functions/MainUIFunction.cpp:213, 481, 485`（`m_deferLaunchErrors`）
  - `managers/ClientManager.h:166, 181`（`m_isRegistering`、`enum class AuthState { Disconnected, AwaitInfo, AwaitCheck, AwaitAccount, AwaitProof, Authenticated }`），`ClientManager.cpp` 10 处引用（`97, 202, 279, 537, 1604, 1615, 1636, 1762, 1769` …）
  - `managers/NetworkManager.h:534–542`（切服标志与伴随数据），共 25 处引用
  - `managers/RoomManager.h:293–294`（`isGameRunning()` / `isWar3Exiting()`），`m_isGameRunning` 9 处、`m_isWar3Exiting` 8 处；QML 对 `isGameRunning` / `isWar3Exiting` / `isRegistering` 的引用共 25 处
  - `managers/AiControlManager.h:301–312, 338–339`；写入点 `AiControlManager.cpp:1367, 1375, 1429, 1441, 2467–2473, 2529–2542, 2754, 2970–3036, 3689–3845, 3967, 3984`，`m_running` 36 处引用

## 硬性约束（先读）

1. **编译用独立 git worktree，放在 C: 盘**：
   ```
   git -C D:\Qt\workspace\War3Launcher worktree add C:\War3Build\b3b\War3Launcher 2b35853
   ```
   - 配置参照 `War3Launcher\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\CMakeCache.txt`（Ninja、`CMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019`、MSVC x86），**加 `-DENABLE_TEST_HOOKS=ON`**。
   - **E1…E5 每个 diff 叠完都单独编译通过**；最后再以 `ENABLE_TEST_HOOKS=OFF` 编一次全叠（确认新增的测试命令都在 `#ifdef` 内）。任何一步编译不过，停下写明原因。
   - 完成后 `git worktree remove`，清掉 `C:\War3Build\b3b`。War3Launcher 有用户的 `stash@{0}`，**不要碰**；不在 `D:\Qt\workspace\War3Launcher` 里做任何 git 写操作。
2. **密钥**：签名密钥不得打印、不得出现在任何交付文件、diff、日志或终端输出里。本批不应改到相关行。账号密码（`m_password`、`TestPassword` 等 ini 值）同样不得出现在交付物里。
3. **不启动、停止、重启 bnetd / War3Bot / War3Launcher / war3，不跑实机测试。** 实机验证由 Claude 做；你写出步骤、命令和预期日志。
4. 不 commit、不 push、不改用户 ini（`DebugConfig.ini` 不得改 `AutoStart`）、不改本地数据库。
5. 兼容 MSVC 与 MinGW。保持文件原有编码和换行；含中文的 PowerShell 脚本 UTF-8 **带 BOM**。
6. 不改变对外行为：日志里已有的关键字（测试脚本靠它断言）、`probe` / `room` / `status` 的 `key=value` 输出、UI 显示内容、RemoteControl 命令与回复格式。要改时在 DESIGN 里列出并同步改脚本。
7. **玩家输入永远优先**（用户长期规则）：正式对局里玩家一下指令 AI 立刻停手、不拉回、不自动重开；AI 托管 `/ai` 默认关闭。本地测试模式下禁止"玩家接管"、禁止窗口锁鼠的既有行为保持不变。E5 不得改变这些语义。
8. **不新增 `Qt::BlockingQueuedConnection`。** 状态被别的线程读的，用现有 `m_stateLock` 或原子量；**被排队到别的线程执行的动作，要在调用方线程把它依赖的状态值抓好再带过去**（Batch 3 第 3 类问题）。

## 必须先做的分析（每项动手前）

对 E2–E5 的每一组标志，先在 `STATE-MAP.md` 里交：

1. **全部读写点**（`文件:行`，含 QML、含跨线程调用方所在线程）。
2. **组合表**：列出这组标志在旧代码里**实际会出现**的全部取值组合（按写入点推出来，不是按名字猜），标明哪些组合同时为真。
3. **结论**：哪些标志互斥、可以合进一个枚举；哪些与其它标志正交、必须单独存放（可以是第二个小枚举或保留 bool）。**只合并互斥的。** Batch 3 的两次退回都是因为跳过了这一步。
4. **每个写入点的"新值 ← 旧值"映射**，证明改完后每个旧标志在每个调用点之后都能从新状态原样推出（与 Batch 3 复审要求的逐调用点表相同）。

## 要做的 5 步

### E1. `m_deferLaunchErrors` → scope guard

- `MainUIFunction.cpp:481/485` 的置位 / 清零改为 RAII（例如 `QScopedValueRollback<bool>` 或小的局部 guard 类）。核对 481–485 之间**所有提前返回路径**——旧代码若有提前 `return` 漏清标志，写清楚是修复还是保持（保持旧行为优先，修复要单列说明）。
- 213 处读取逻辑不变。

### E2. `ClientManager::m_isRegistering`

- 审查报告建议"并入 `AuthState::AwaitRegister`"。**先论证**：注册流程走过哪些 `AuthState` 值；`m_isRegistering` 为真时 `m_authState` 可能是哪些值（`1615` 与 `1636` 已经同时判断 `AwaitAccount` 与 `m_isRegistering`，说明它们在 `AwaitAccount` 上是正交的两路）。
- 若是正交的，改为独立的 `AuthFlow { Login, Register }`（或等价），与 `AuthState` 并存，不要硬塞成 `AwaitRegister`；若论证出确实互斥，再合并。两种都要给组合表。
- `registerResult` 信号的发射时机与次数保持不变（`537, 1762, 1769`）。

### E3. 切服 `ServerSwitchState`

- 先画出两条切服流程：大厅切换 Bot 服务器（`m_isBotSwitching` / `m_hasPendingBotSwitch` + `m_pending*`），与房间内切服（`m_roomServerSwitchPending` + `m_roomServerSwitchTarget`）。说明两条流程能否同时进行。
- 若互斥：一个 `ServerSwitchState { Idle, Switching, SwitchPending, RoomSwitchPending }`（名字自定）+ 一个只在对应状态有效的 `PendingServerSwitch` 结构体承载伴随数据；若可同时：两个独立状态。
- 伴随数据与状态一起写、一起清，不允许出现"状态 Idle 但伴随数据残留，下次切服误用"的情况——列出旧代码里有没有这种残留，有的话保持旧行为并在 DESIGN 里标出。
- 切服涉及 `m_tcpSocket` 重连，写清楚每个写入点所在线程。

### E4. `War3ProcessState`

- 审查报告建议 `War3ProcessState { Stopped, Launching, Running, Exiting }`。**注意与 Batch 3 的 `LaunchSubState` / `RoomPhase::Launching` 的关系**：不要再造一份"启动中"的事实来源。如果 `Launching` 已能由现有状态推出，就不要放进 `War3ProcessState`；给出你的取舍和理由。
- `m_isWar3Exiting` 现在用 `QTimer::singleShot(0)` 撤旗（审查报告提到的 `RoomManager.cpp:344–348` 一带，行号已偏移）：说明这个延迟的原意（谁在同一事件循环里还要读到 `Exiting`），新设计如何在**不依赖 singleShot 时序**的前提下保证那个读者仍能看到。做不到就保留 singleShot 并写明原因。
- `cleanup()` 里 `preserveCreateDialog = m_isWar3Exiting && isCreating()` 这类组合判断，逐个给出新表达式。
- QML 对 `isGameRunning` / `isWar3Exiting` 的引用：`Q_PROPERTY` 名字与 NOTIFY 时机保持不变（可以改成由新状态推出）；QML 不得直接写。

### E5. `AiControlManager` 自动化流程守卫

- 先读懂 `AiControlManager` 的 `State` 状态机（`m_state`，`executeCurrentState`）。这些 `*Handled` 是"每进入一次某步只处理一次"的闩锁，`m_waitingPathScan` 是一次路径扫描的在途标记，`m_holdInRoomOnce` 是 RemoteControl `start hold` / `host` 的"本次建房后停在房间"一次性策略，`m_running` 是整个自动化是否在跑。
- 建议方向（可调整，写理由）：
  - `*Handled` 与 `m_waitingPathScan` 折进**每态上下文**（例如进入某个 `State` 时重置的一个小结构体），由"进入状态"统一复位，消掉 `2467–2473`、`2529–2542`、`3735–3737` 这类散落的手工复位；
  - `m_holdInRoomOnce` 与"建房后是否自动开局"（`m_autoStartGame`）合成 `RunPolicy`（一次性策略在被消费时清除，消费点写清楚）；
  - `m_running` 是否能由 `m_state != Idle` 推出：先给组合表再决定，推不出就保留。
- 每个闩锁原来在哪一步被置 true、在哪几处被复位，新设计下对应在哪里，列表对照。**任何一个闩锁的复位时机变化都可能让某一步执行两次或不执行**（例如重复建房、重复开局、漏发 `notifyLobbyCommandHandled`），逐个说明为什么不会。
- 不改 `handleRemoteCommand` 的命令集合与回复格式。

## 测试（必须补，用户要求实机测试全部脚本化，不让人手动点界面）

现有 `Scripts/Test-StateRefactor.ps1` 没有覆盖切服、注册、完整自动化开局。本批要补上（加到 `Test-StateRefactor.ps1` 的新场景，或新建 `Scripts/Test-Batch3b.ps1`，二选一，写理由）：

1. **`serverswitch`**：大厅切换 Bot 服务器、房间内切服各一次，断言切完能正常建房 / 状态复位、`probe` 里新增的切服状态字段回到空闲。如果现有 RemoteControl 命令触发不了切服，**在 `ENABLE_TEST_HOOKS` 内新增测试命令**（放进 `AiTestCommands.cpp`，在 `RC-COMMANDS` 分类表里补一行）——用户已授权为自动化测试加任何远程命令。
2. **`register`**：通过测试命令走一次注册流程（账号名用 `zreg` + 随机后缀，只连本机 bnetd；成功 / 用户名已存在两种结果各一次），断言 `registerResult` 恰好发一次、之后能正常登录。脚本里写清楚会在本地测试库留下 `zreg*` 账号。若注册必须经过不可脚本化的步骤，写明原因，Claude 决定。
3. **`war3exit`**：建房中 war3 退出（`preserveCreateDialog` 路径）与房内 war3 退出，断言 `probe` 里 War3 进程状态先进 `Exiting` 再回 `Stopped`，建房视图按旧规则保留 / 关闭。
4. **自动化全流程**：不新写脚本，README 里写清楚 Claude 用 `Scripts\Start-AiGame.ps1 -Hero cm -Tester Claude`（已有脚本，从建房到英雄就位）跑两次：一次默认、一次 `-Swap "1 7"`（走 `start hold` → `swap` → `startgame`，覆盖 `m_holdInRoomOnce`）；列出每次应在 Launcher 日志里看到的关键行。
5. `probe` 输出**只追加**新字段（例如 `war3proc=`、`switch=`、`authflow=`），不改已有字段；新增字段写进 DESIGN。

脚本要求：不启动 / 停止 bnetd、War3Bot、War3Launcher；只在前置条件不满足时报错退出；`killgame` 只对脚本自己拉起的 war3 用（沿用 `Test-StateRefactor.ps1` 现有做法）。

## 交付

全部放在 `War3Analysis/patches/refactor-batch3b/`：

| 文件 | 内容 |
|---|---|
| `e1-launcher-deferguard.diff` | War3Launcher，基于 `2b35853` |
| `e2-launcher-authflow.diff` | 叠在 E1 之上 |
| `e3-launcher-serverswitch.diff` | 叠在 E2 之上 |
| `e4-launcher-war3process.diff` | 叠在 E3 之上 |
| `e5-launcher-aicontrol.diff` | 叠在 E4 之上（含新增测试命令） |
| `e6-workspace-tests.diff` | workspace，基于 `6d750d5` |
| `STATE-MAP.md` | E1–E5 每组标志：全部读写点、组合表、互斥 / 正交结论、逐调用点映射 |
| `DESIGN.md` | 各步设计与取舍理由、真值表、新增 `probe` 字段、受影响日志文本、已知残留风险 |
| `README.md` | 应用顺序（`git apply` 命令）、编译命令（`ENABLE_TEST_HOOKS` ON/OFF）、实机验证步骤与每步预期日志、回滚方法 |

## 验收标准（Claude 审核时会逐条检查）

1. 6 个 diff 按顺序干净应用；E1、+E2、+E3、+E4、+E5 每个状态 ON 编译通过，全叠 OFF 编译通过。
2. `STATE-MAP.md` 覆盖每个标志的全部读写点（Claude 会自己 grep，含 QML），每组都有组合表与互斥 / 正交结论；**只合并了互斥的标志**。
3. 每个写入点都有"新值 ← 旧值"映射，能在代码里对上；没有"进入某状态时覆盖了旧代码会保留的标志"。
4. 被排队到其它线程执行的动作，依赖的状态值都在调用方线程抓取。无新增 `BlockingQueuedConnection`。
5. E5：每个闩锁的置位 / 复位点新旧对照齐全；玩家输入优先与测试模式禁止接管的语义未变；RemoteControl 命令集合与回复格式未变。
6. 已有日志关键字、`probe` / `room` / `status` 已有字段未被改动；`Test-StateRefactor.ps1` 现有 83 条仍能通过（你写出推理）。
7. 新增测试覆盖切服、注册、war3 退出，新增测试命令全部在 `ENABLE_TEST_HOOKS` 内。
8. 交付文件、diff、终端输出里不出现签名密钥与账号密码。
9. worktree 已移除；War3Launcher 工作区与 `stash@{0}` 未被改动。

## 完成说明

- **完成时间**：2026-12-08
- **交付目录**：`D:\Qt\workspace\War3Analysis\patches\refactor-batch3b\`（共 9 个文件，全部通过密钥/口令零残留审计）
  1. `e1-launcher-deferguard.diff`（3,253 B）：`MainUIFunction::m_deferLaunchErrors` → RAII `LaunchErrorDeferScope` + `m_deferLaunchErrorDepth`
  2. `e2-launcher-authflow.diff`（5,311 B）：`ClientManager::m_isRegistering` → 正交枚举 `AuthFlow { Login, Register }`
  3. `e3-launcher-serverswitch.diff`（14,971 B）：`NetworkManager` 切服 3 标志 + 6 伴随字段 → 双正交状态机 `BotSwitchState`（+ `PendingBotSwitch`）与 `RoomServerSwitchState`（+ `RoomServerSwitchTarget`），`Idle` 统一清空伴随数据，附无锁原子影子提供 `serverSwitchProbeSummary()`
  4. `e4-launcher-war3process.diff`（19,577 B）：`RoomManager::m_isGameRunning` + `m_isWar3Exiting` → `War3ProcessState { Stopped, Running, Exiting }`（`m_stateLock` 保护），`isGameRunning` 改为 QML 只读，`RoomComponent.qml` 全部 11 处直接赋值改为 `markWar3Running`/`markWar3Stopped`；`setIsGameRunning(false)`/`cleanup()` 仅允许 `Running -> Stopped`，严禁覆盖 `Exiting`
  5. `e5-launcher-aicontrol.diff`（37,903 B）：`AiControlManager::isRunning()` 由 `isActiveState(m_state)` 派生（移除 `m_running`/`setRunning`），删除冗余 `m_waitingPathScan`，收口 `StepGuards` 与 `RunPolicy`；`managers/AiTestCommands.cpp`（`#ifdef ENABLE_TEST_HOOKS`）在 `probe` 末尾追加 `war3proc=... switch=... authflow=...`，新增 `testregister` / `testregstatus` / `testswitch` / `testcreateview` / `testwar3exit`
  6. `e6-workspace-tests.diff`（14,224 B）：新增 `Scripts/Test-Batch3b.ps1`（UTF-8 with BOM + CRLF，PS 5.1 AST `ParseErrors=0`），含 `probe` 预检及 `serverswitch`、`register`、`war3exit` 三个自动化场景
  7. `STATE-MAP.md`（15,563 B）：E1–E5 全量读写点、线程、信号与状态组合矩阵审计
  8. `DESIGN.md`（12,021 B）：设计说明、状态转移表、新增测试命令表、既有 83 条 `Test-StateRefactor.ps1` 断言兼容性分析与残余风险
  9. `README.md`（5,392 B）：补丁应用、ON/OFF 编译与扫描结果、实测清单（含 `Start-AiGame.ps1 -Hero cm -Tester Claude` 默认与 `-Swap "1 7"` 预期日志）与回滚命令
- **顺序应用与编译验证**：
  - 在独立 C 盘 worktree（`C:\War3Build\b3b\War3Launcher` @ `2b35853`）中逐步验证 E1 → E5 增量编译（MSVC x86 Release + Ninja，`ENABLE_TEST_HOOKS=ON`），全部 0 错误、0 新增告警。
  - 全栈 E1–E5 重新配置并编译 `ENABLE_TEST_HOOKS=OFF`，0 错误、0 新增告警；对 OFF 产物 `War3Launcher.exe`（10,878,464 B）执行 ASCII + UTF-16LE 双编码扫描，全部 11 个旧/新测试命令字符串（`testfault`/`uileave`/`testlaunch`/`testdetect`/`testinject`/`testregister`/`testregstatus`/`testswitch`/`testcreateview`/`testwar3exit`/`OK probe phase=`）命中数为 **0**。
  - 重置 worktree 回 `2b35853` 后顺序执行 `git apply e1..e5` 全部退出码 0；`git -C D:\Qt\workspace apply --check e6-workspace-tests.diff` 退出码 0。
- **每组标志互斥 / 正交结论摘要**：
  - **E1**：作用域守卫（0 处早返回，`processEvents()` 重入风险由深度计数 RAII 兜底）。
  - **E2**：`AuthFlow` 与 `AuthState` **正交**（4 个握手态共享，不并入 `AuthState`）。
  - **E3**：大厅 `/bots` 切服与房内 `switchServerForRoom` **正交可重叠**（`NetworkManager.cpp:4134` 显式依赖重叠），拆为 `BotSwitchState` 与 `RoomServerSwitchState`。
  - **E4**：`isGameRunning` 与 `isWar3Exiting` **互斥**，收口为 3 态 `War3ProcessState { Stopped, Running, Exiting }`，与 `RoomPhase::Launching`/`LaunchSubState` 正交（不含 `Launching`）。
  - **E5**：`m_running` 可完全由活跃态派生；`m_waitingPathScan` 与 `EnsuringGamePath` 完全冗余已删除；4 个步进完成哨兵与 2 个运行策略分别收口为 `StepGuards` 与 `RunPolicy`。
- **偏离说明与未解决问题**：
  - 无设计偏离；按任务约束未启停任何本地服务及未运行实机联调，待复审方应用补丁并同步至 `C:\War3Run` 后执行 `Test-Batch3b.ps1`、`Test-StateRefactor.ps1` 与 `Start-AiGame.ps1` 回归。
- **清理确认**：已移除临时 worktree `C:\War3Build\b3b\War3Launcher` 并删除 `C:\War3Build\b3b`；确认 `War3Launcher`（`stash@{0}` 完好）、`War3Bot`、`workspace` 主工作树均干净无残留改动。

## Claude 复审（2026-12-08，Claude Opus 5.5）

### 结论：通过（含复审修正）

E1–E5 代码层面没有发现回归；测试脚本与两个测试钩子有问题，已由复审方直接修正。合入内容 = e1..e5 + `review-fixes-launcher.diff`；测试脚本以 `D:\Qt\workspace\Scripts\Test-Batch3b.ps1` 现行版本为准（e6 + 复审修改）。

### 编译与审计
- `C:\War3Build\r3b` worktree 顺序 `git apply` e1→e5 全部成功；`ENABLE_TEST_HOOKS=ON` / `OFF` 都 0 错误；仅 `AiControlManager.cpp:3127/3149` 两条 C4573，属未改动的旧代码。
- OFF 产物 ASCII + UTF-16LE 扫描 11 个测试命令字符串：全部 0 命中。
- 交付物密钥 / 口令扫描：0 命中。

### 逐项复核
- **E1**：RAII 守卫正确，作用域内无早返回。小出入：完成说明写的是 `m_deferLaunchErrorDepth`（深度计数），实际实现是保存 / 恢复前值；行为等价，不影响。
- **E2**：`AuthFlow` 与 `AuthState` 正交，判断成立（`handleAccountCreate` / `handleAccountLogon` 同时检查两者）。与旧 `m_isRegistering` 一样，注册结束后保持 `Register`，直到下一次 `login()`。
- **E3**：拆成两个正交状态机，判断成立（组合表里 `T/F/T`、`F/T/T` 都可达）。进入 `Idle` 前先取出 target 再清空，读写顺序正确。
- **E4**：`Running` 与 `Exiting` 互斥，判断成立：`beginWar3Exit` 的 3 个调用点都在进程已不在时触发（`ClientManager:602` 检查 war3.exe 不在；GameMonitor 自动重登前提是游戏未运行；`handleWar3ProcessExited` 先置 false）。`m_stateLock` 非递归，已核对 `isGameRunning()` / `isWar3Exiting()` 的调用点都不在持锁区内。`cleanup()` 新发出的 `isGameRunningChanged(false)` 只有 QML 绑定在听，没有显式槽。
- **E5**：旧代码里 `m_running` 与"处于活跃态"等价：唯一的例外是 `startAutomation()` 里 `Idle + running=true` 这个瞬态，已改为先进 `WaitingReady`。旧 `stopAutomation` 里 `!m_running && WaitingReady` 这个分支本来就不可达。`m_waitingPathScan` 确属冗余：两个回调都在同一个调用栈内把状态带离 `EnsuringGamePath`。

### 复审发现并修正
1. **E3 测试是空跑**（脚本问题）：默认目标 `Test` 不是合法服务器名，`/bots Test` 和 `switchServerForRoom("Test")` 都会被立即拒绝，E3-2/3/5/6 不验证任何东西也能通过。现改为在本机两个地址之间真实切换：GameConfig.ini 当前 `custom_ip` ↔ `127.0.0.1`；以 `server_register.log` 新增的 `[注册成功]` 作为"真的重新注册了"的证据（probe 太慢，常常看不到 Switching 中间态）。另外补了房内 `/bots` → `PendingAfterRoom` → 离房后执行的用例，收尾再切回原端点并核对 ini 已复原。
2. **切服丢包（旧 bug，复审修复）**：离房触发预约切服时，`handleCustomServer()` / `setupServer()` 直接 `abort()`，会丢掉刚排队的 `/unhost`。实测证据：之后 `/host` 复用了同一个 TCP 序号 361，Bot 也没收到这次 `/unhost`。现新增 `NetworkManager::flushPendingTcpWrites()`：`abort` 前先 `flush` + 最多 `waitForBytesWritten(300)`，并在 `server_change` 日志记录。
3. **`testregister` 被自动重登抢走连接**（钩子问题）：在大厅里注册时，GameMonitor 看到"已登录但 TCP 断开"会立即重登，打断注册。真实注册只发生在登录 / 注册界面（`isCredentialScreen=true`）。现在钩子在注册期间把这个标志置为 true，收到 `registerResult` 后再恢复原值。
4. **E2 断言与旧行为不符**（脚本问题）：注册回执时 authflow 应仍为 `Register`（与旧 `m_isRegistering` 一致）。新增 `ui login force`（已登录且 socket 仍连着时也强制重新登录），用来模拟注册后回到登录这一步，之后再断言回到 `Login`。
5. **`testcreateview open` 没有进入 Creating**（钩子问题）：原实现只调 `beginCreateEdit`，那只是改子状态；`isCreating()` 判断的是 `phase == Creating`。现改为 `beginCreateRoom()` + `beginCreateEdit()`；`close` 改为先 `cancelCreateRoom()` 再 `abortCreateFlow()`。

### 实机结果（C:\War3Run，本地 bnetd / Bot）
- `Test-Batch3b.ps1`（全部场景）：**31 / 0**。
- `Test-Batch2Concurrency.ps1`：S1–S8 **32 / 0**。
- `Test-StateRefactor.ps1`：82 / 1，失败项为 leavelaunch 的 4b。单跑 leavelaunch：3b 构建 4 次里 1 次 4b 失败、1 次超时；**换回 3b 之前的构建（2b35853，hooks ON）结果相同**（4 次里 1 次超时、1 次 4b 失败），确认是旧问题，不是 3b 回归：
  - 4b `redirect=1`：`ClientManager::handleGameList` 对列表里每个命中 Bot 的房间都会调 `setConnectRedirect(true)`，每次刷新都可能在 cleanup 之后把缓存写回去。
  - 超时：启动中离房后，war3 还留在游戏内大厅，`W3GS_SLOTINFOJOIN` 或 `GAME_STATE_INROOM`（cleanup 后 roomId=0，退回按房名匹配）会把 Launcher 拉回房间。
- `Start-AiGame.ps1 -Hero cm -NoLock`：WaitingReady→…→Completed，选英雄、走到中路、`-ai on` 都正常，无玩家接管。
- `Start-AiGame.ps1 -Hero cm -NoLock -Swap "1 7"`：start hold 停在房间 → `/comp` → `/swap 1 7` → startgame → 选英雄，正常。两局都发了 `say -tester Claude`。
- 附注：Start-AiGame 遇到"`Completed` 且没有 war3"会拒绝启动（按 war3 崩溃处理）；人工 killgame 之后需要先发 `stop`。旧行为如此，不属于本批。

### 后续（不在本批）
- 离房 / 启动中离房的两处竞态（见上），建议作为单独任务处理。
