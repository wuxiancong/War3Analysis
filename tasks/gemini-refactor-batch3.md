# Gemini 任务：重构 Batch 3 —— 协议旧端清理 + 测试钩子隔离 + Launcher 状态收口第一段（RF-05 → RF-14 → RF-12 前 3 项，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-08
- 用户原话：「Start Batch 3」（Batch 2 已收尾：`Test-StateRefactor.ps1` 82/0/0，`Test-Batch2Concurrency.ps1` S1–S7 全过）

## 背景

- 审查报告：`analyses/war3-refactor-audit.md` 的 **RF-05**（§R2）、**RF-12**（§R5）、**RF-14**（§R6）。
- 前两批的经过与教训：`tasks/gemini-refactor-batch1.md`、`tasks/gemini-refactor-batch1-fix.md`、`tasks/gemini-refactor-batch2.md`（尤其 Batch 2 的三轮审核：改动牵涉的**每一个调用点**都要列清单，Claude 会自己 grep 核对，漏一处即退回）。
- **本批范围（Claude 定的，按顺序做）**：
  1. **D1 = RF-05**：协议 `0x02` 之后的旧端兼容分支清理（War3Bot + War3Launcher + 测试工具）。
  2. **D2 = RF-14**：测试专用远程命令与生产类里的测试钩子用编译开关 `ENABLE_TEST_HOOKS` 隔离（War3Launcher）。
  3. **D3 = RF-12 只做前 3 项**（War3Launcher）：
     - D3a：双份 `m_isLaunchProtecting` 收口为单一事实来源；
     - D3b：`m_isCreateProcessing` + `m_hostCreateValidationPending/Passed` 折叠为 `CreateSubState`，收口 QML 写权限；
     - D3c：`m_launchState` + `m_isLaunchFailed` 折叠为 `LaunchSubState`，消除 `"Revert To InRoom"` 字符串判断。
  - **RF-12 其余各项不在本批**：`War3ProcessState`（`m_isGameRunning` / `m_isWar3Exiting`）、`ServerSwitchState`、`m_deferLaunchErrors` scope guard、`ClientManager::m_isRegistering`、`AiControlManager` 7 个守卫 bool —— 留到 Batch 4，**不要顺手改**。RF-06、RF-13、RF-15、RF-16 同样不在本批。
- 基线（均已推送到 GitHub）：
  - War3Bot `main` `b6296f4`
  - War3Launcher `main` `e12d892`
  - workspace `main` `cd748b5`（`Scripts/Test-StateRefactor.ps1`、`Scripts/Test-Batch2Concurrency.ps1`、`Scripts/Invoke-BotCommand.ps1`、`Scripts/Sync-War3Run.ps1`）
  - War3Analysis `main` `0826945`（测试工具 `tools/fake_player.py`）
- **审查报告里的行号已经偏移。** Claude 在上述基线上抽查的当前位置：
  - RF-05：`War3Bot/include/protocol.h:341, 356, 365`、`War3Launcher/Protocol.h:339, 354, 363`（`kCSPreJoinRoomPacketBaseSize`、`clientSendTime` 别名）；`War3Bot/src/client.cpp:3353`、`War3Bot/src/netmanager.cpp:2550`（可选密码短包分支）；`War3Bot/src/botmanager.cpp:4519`（`roomId == 0` 放行）；`War3Launcher/hooker/war3hook_ipc.cpp:1892`（`// 0x01`）；`War3Launcher/managers/NetworkManager.cpp:5836`、`War3Launcher/managers/RoomManager.h:293`（"旧端"注释）。
  - RF-14：`War3Launcher/managers/AiControlManager.cpp:1457–1513` 一带（`probe` / `testfault` / `uileave` / `testlaunch` / `testdetect` / `testinject`）；`handleRemoteCommand` 里 `cmd == QLatin1String(...)` 共 30 处；`War3Launcher/CMakeLists.txt:121, 726`（`ENABLED_AI_CONTROL`）。
  - RF-12：`m_isLaunchProtecting` 在 `managers/NetworkManager.h:513` 与 `managers/IpcManager.h:69` 各一份，`managers/*` 共 11 处引用；`isCreateProcessing` 在 `RoomManager.cpp` 9 处、QML 25 处；`"Revert To InRoom"` 在 `RoomManager.cpp:2567, 2707`。
  - 你要给出**完整清单**（见交付），不能只按上面这几处改。

## 硬性约束（先读）

1. **编译用独立 git worktree，放在 C: 盘**（D: 是慢速 U 盘）：
   ```
   git -C D:\Qt\workspace\War3Bot      worktree add C:\War3Build\b3\War3Bot      b6296f4
   git -C D:\Qt\workspace\War3Launcher worktree add C:\War3Build\b3\War3Launcher e12d892
   ```
   - 配置参照各自 `build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\CMakeCache.txt`：Ninja，`CMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019`，MSVC x86（`C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat x86`）。
   - **每个 diff 叠完都要单独编译通过**（顺序见"交付"）。D2 要编两次：`-DENABLE_TEST_HOOKS=ON` 与 `OFF`。任何一步编译不过，停下写明原因。
   - 完成后两个 `git worktree remove`，清掉 `C:\War3Build\b3`。worktree 配置失败就停下写原因，不要退回主工作区改。
   - War3Launcher 有用户的 `stash@{0}`（`!!GitHub_Desktop<master>`），**不要碰**；只用 worktree，不在 `D:\Qt\workspace\War3Launcher` 里做任何 git 写操作。
2. **密钥**：`NetManager::getAppSecret()`（War3Bot）及 Launcher 里对应的签名密钥不得打印、不得出现在任何交付文件、diff、日志或终端输出里。本批不应改到这些行；diff 里出现即说明改动范围错了。查看相关文件时用不回显该行的方式。`fake_player.py` 的密钥只经环境变量 `WAR3BOT_APP_SECRET` 传入，保持不变。
3. **不启动、停止、重启 bnetd / War3Bot / War3Launcher / war3，不跑实机测试。** 实机验证由 Claude 做；你写出步骤、命令和预期日志。
4. 不 commit、不 push、不改用户 ini、不改本地数据库（`D:\War3Server\var\users.db`）。
5. 兼容 MSVC 与 MinGW。保持文件原有编码和换行（大多 UTF-8 + CRLF，部分带 BOM；PowerShell 脚本含中文的必须 UTF-8 **带 BOM**）。
6. 不改变对外行为，除了本任务明确要求改的地方：协议字节布局（D1 只删别名与短包分支，不改字段顺序和大小）、日志里已有的关键字（`Scripts/Test-StateRefactor.ps1`、`Scripts/Test-Batch2Concurrency.ps1` 靠它们断言）、UI 显示内容、RemoteControl 命令的输出格式（`probe` / `room` 的 `key=value` 输出被脚本解析）。需要改已有日志文本或 `probe` 字段时，在 DESIGN 里列出并同步改脚本。
7. **玩家输入永远优先**（用户的长期规则）：D3 改动不得让 AI / 自动流程在玩家操作后"拉回"或自动重开；`AiControlManager` 本批不动（RF-14 的命令拆分除外）。

## 要做的 3 步

### D1. RF-05：清理 `0x02` 之后的旧端兼容分支

1. **`CSPreJoinRoomPacket` 统一包长**：两端解包统一要求 `payloadLen == sizeof(CSPreJoinRoomPacket)`，删除 `kCSPreJoinRoomPacketBaseSize`（两份协议头都删）及"短包无密码"的条件读分支（`client.cpp`、`netmanager.cpp`，以及你 grep 出的其它位置）。长度不符按现有"包长非法"路径丢弃并记日志。
   - 核对 Launcher 发预入房的所有路径都发完整结构；核对 `fake_player.py` 的 `prejoin` 也发完整结构（若它有专门发短包的测试选项，保留选项，但 Bot 端预期变为"丢弃"，在 README 里写明）。
2. **在房命令严格校验 `roomId`**（`War3Bot/src/botmanager.cpp:4519` 一带）：
   - `Client::commandNeedInRoom(cmd)` 为真且 `roomId == 0` 时**拒绝**，回 `ERR_ROOM_EXPIRED`（与现有"过时指令"拒绝同一路径、同一日志前缀 `⏭ [过时指令]`，文案注明 `roomId=0`）。
   - **例外**：`/leave` 维持现有"网开一面"语义（离开总是安全的）——`roomId == 0` 也放行。无房态命令（`/host`、`/list` 等，`commandNeedInRoom` 为假）不受影响。
   - **先核对 Launcher 每一条发 `C_S_COMMAND` 的路径**（`NetworkManager.cpp:2133` 一带 `pkt.roomId = ... RoomManager::instance().currentRoomId()`）：列出所有在房命令（`/unhost` `/roomset` `/start` `/kick` `/swap` `/ready` …）在 Launcher 里的触发点，以及触发时 `currentRoomId()` 是否**一定**已非 0（房主建房确认前、成员刚入房、换房主、重连回房、切服等过渡窗口逐一说明）。只要存在"在房但 roomId 仍为 0 还能发在房命令"的窗口，就在 Launcher 侧堵上（例如在拿到 roomId 前禁用对应按钮 / 命令，或推迟发送），不能靠 Bot 放行。把结论写进 `ROOMID-AUDIT.md`。
3. **`clientSendTime` 别名**：先把两端所有 `.clientSendTime` 调用点替换为 `.probeId`，再删掉 `union` 里的别名（保留字段大小与偏移；加 `static_assert` 证明 `sizeof` 不变）。
4. **过时注释**：`war3hook_ipc.cpp:1892` 的 `// 0x01`、`NetworkManager.cpp:5836` 与 `RoomManager.h:293` 的"旧端"字样改成当前语义。`NetworkManager.cpp:5836` 在"建房确认前"`roomId == 0` 回退房名匹配的**逻辑保留**，只改注释。
5. **测试工具与脚本同步**（否则 Batch 2 压测会因为在房命令带 `roomId=0` 全部被拒）：
   - `War3Analysis/tools/fake_player.py`：新增 `roomid auto`（并设为**默认**）——从 Bot 回给本玩家的报文中自动学习当前 roomId（建房成功、入房、房间信息等报文里带的非 0 `roomId`；先查清 Bot 回的哪些报文带 roomId，写进 README），之后的 `cmd` 自动携带。显式 `roomid <值>` / `roomid none` 仍可覆盖（用于测试过时 / 短包拒绝）。`[STATE]` 日志里打印学到的 roomId。
   - `Scripts/Test-Batch2Concurrency.ps1`、`Scripts/Test-StateRefactor.ps1`：核对所有经 `fake_player.py` 发在房命令的地方在 `roomid auto` 下能拿到正确 roomId；若某场景依赖"roomId=0 也放行"，改成显式学习或按新语义改断言，并在 DESIGN 里列出。
   - 新增断言（放进 `Test-Batch2Concurrency.ps1`，新场景 `S8 RoomIdStrict`）：房主建房后用 `roomid 0` 发 `/unhost` → 收到 `ERR_ROOM_EXPIRED` 且房间仍在；再用 `roomid auto` 发 `/unhost` → 成功；`roomid 0` 发 `/leave` → 放行。

### D2. RF-14：测试钩子用 `ENABLE_TEST_HOOKS` 隔离

**Claude 已定的构建策略**（审查报告没写清的部分，按此执行）：

- `War3Launcher/CMakeLists.txt` 新增 `option(ENABLE_TEST_HOOKS "Compile automation-only remote commands and fault-injection hooks" OFF)`，开启时 `target_compile_definitions(War3Launcher PRIVATE ENABLE_TEST_HOOKS)`，并 `message(STATUS ...)` 打印开关状态。**默认 OFF**：任何人新配置的构建都不含测试钩子。
- 本机自动化测试用的构建目录（`War3Launcher\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release`）由 Claude 在合入后用 `cmake -DENABLE_TEST_HOOKS=ON <dir>` 打开一次，**你不要改 CMakeCache**。
- `Scripts/Sync-War3Run.ps1`：同步 Launcher 前读取对应构建目录 `CMakeCache.txt` 的 `ENABLE_TEST_HOOKS`，为 OFF 或缺失时打印一行黄色警告（"测试脚本将因缺少测试命令而失败"），**不阻止同步**。
- 测试脚本（`Test-StateRefactor.ps1` 等用到这些命令的脚本）启动时先发一次 `probe`：若回复是"未知命令"类错误，立即 `throw`，报错信息明确写"War3Launcher 未以 ENABLE_TEST_HOOKS=ON 构建"，不要跑下去产出一堆假 FAIL。

要求：

1. **先分类**：把 `AiControlManager::handleRemoteCommand` 里全部 30 个命令列表（`RC-COMMANDS.md`），每条标：
   - **测试钩子**（故障注入、协议伪造、只为断言存在的内部状态快照、绕过正常 UI 流程的测试入口）→ 进 `#ifdef ENABLE_TEST_HOOKS`；
   - **产品功能**（AI 托管的登录 / 建房 / 开局、`ui` 窗口控制、截图等正常 RemoteControl 能力）→ 保留。
   - 审查报告列的 6 条（`probe`、`testfault`、`uileave`、`testlaunch`、`testdetect`、`testinject`）默认归测试钩子；其它命令如你认为也属于测试钩子，写理由，**本批先不移**，留给 Claude 决定。`room` 查询命令保留（产品侧也用得上，且只读）。
2. 6 条命令的实现拆到新文件 `managers/AiTestCommands.cpp`（`AiControlManager` 的成员函数或友元，由你定，说明理由），`handleRemoteCommand` 里只留一处 `#ifdef ENABLE_TEST_HOOKS` 分派。
3. 生产类里的测试成员与连接全部包进 `#ifdef ENABLE_TEST_HOOKS`：`IpcManager::connectRedirectProbe()`、`MainUIFunction::armTestFault()` / `m_testFault` 及其在热路径上的判断、`NetworkManager::injectTestGameState()`、`AiControlManager::qmlExitRoomRequested()` 及 `RoomComponent.qml` 里的对应连接（QML 没有预处理器：说明你怎么让 OFF 构建里 QML 不连接一个不存在的信号——例如信号保留但 OFF 时永不发射，或用上下文属性开关，选一个并写理由）。grep 出审查报告没列的其它测试专用成员一并处理。
4. `help` 类命令的输出（若有）在 OFF 构建里不列出被隔离的命令。
5. 验证：OFF 构建产物里 `testfault`、`testinject`、`testlaunch`、`testdetect`、`uileave`、`precise_inject_fail` 等字符串**不出现**（给出你用的检查命令，例如对 exe 做字符串扫描，同时注意 Qt 资源里的 QML）；ON 构建与基线行为一致。

### D3. RF-12 前 3 项：Launcher 生命周期状态收口第一段

先交 `STATE-MAP.md`：本步涉及的每个 bool 的**全部**读写点（`文件:行`，以 `e12d892` 为准，含 QML），每处标读 / 写、所在流程（建房 / 取消 / 启动 / 启动失败回退 / 退出 / 切服）、改后形式。Claude 会自己 grep 核对。

- **D3a（单独一个 diff）**：`m_isLaunchProtecting` 只保留一份，归 `RoomManager` 托管（或你论证更合适的唯一 owner），`NetworkManager` / `IpcManager` 改为读它或接收单向同步；列出原来两份可能失步的时序，说明新设计下为什么不会再失步。注意 `IpcManager` 可能在 IPC 线程上读——确认线程归属，跨线程读用现有机制（`m_stateLock` 或原子量），**不新增 `BlockingQueuedConnection`**。
- **D3b（单独一个 diff）**：`m_isCreateProcessing` + `m_hostCreateValidationPending` / `m_hostCreateValidationPassed` 折叠为 `CreateSubState { Idle, Editing, Validating, Submitting }`（可按实际流程增删值，说明理由）。
  - QML 不再直接写属性：改为 `Q_INVOKABLE` 动作（如 `beginCreateEdit()` / `cancelCreateEdit()` / `submitCreate()`），由 C++ 校验转移是否合法、非法转移记日志并忽略。25 处 QML 引用逐一迁移。
  - 现有 `isCreating() || isCreateProcessing()` 这类组合判断收敛为一个具名谓词。
  - 对外读接口（含 `probe` 输出的 `creating=` 等字段、`room` 命令的 `creating=`）**语义不变**；若字段来源变了，在 DESIGN 里给"旧表达式 → 新表达式"对照。
- **D3c（单独一个 diff）**：`m_launchState`（4 个 bool）+ `m_isLaunchFailed` 折叠为 `LaunchSubState { Idle, Launching, ReplacingSlot, HandedOver, PendingDisconnect }` + `lastTransitionError`（可调整，说明理由）。
  - **消除 `source.contains("Revert To InRoom")`**：调用方显式传入"失败后回退到房内、保留替换保护"的意图（枚举或参数），不再靠日志字符串。列出 `fail()` 的全部调用点与各自应传的值。
  - `isLaunching()` 等谓词改由子状态推出，真值表写进 DESIGN（旧组合 → 新子状态），覆盖启动成功、启动失败回退房内、玩家中途取消、war3 进程异常退出四条路径。
- 每个子 diff 叠完都编译通过；`RoomPhase` 主状态机本身不改语义。

## 交付

全部放在 `War3Analysis/patches/refactor-batch3/`：

| 文件 | 内容 |
|---|---|
| `d1-bot-rf05.diff` | War3Bot，基于 `b6296f4` |
| `d1-launcher-rf05.diff` | War3Launcher，基于 `e12d892` |
| `d1-tools-fakeplayer.diff` | War3Analysis，基于 `0826945`（`tools/fake_player.py`） |
| `d1-workspace-tests.diff` | workspace，基于 `cd748b5`（脚本适配 + `S8 RoomIdStrict`） |
| `d2-launcher-testhooks.diff` | War3Launcher，叠在 `d1-launcher-rf05.diff` 之上 |
| `d2-workspace-sync.diff` | workspace，叠在 `d1-workspace-tests.diff` 之上（`Sync-War3Run.ps1` 警告 + 脚本 `probe` 前置检查） |
| `d3a-launcher-launchprotect.diff` | 叠在 D2 之上 |
| `d3b-launcher-createsubstate.diff` | 叠在 D3a 之上 |
| `d3c-launcher-launchsubstate.diff` | 叠在 D3b 之上 |
| `ROOMID-AUDIT.md` | D1 第 2 点：Launcher 全部在房命令发送点与 `roomId` 是否非 0 的逐条结论 |
| `RC-COMMANDS.md` | D2 第 1 点：30 个 RemoteControl 命令分类表 |
| `STATE-MAP.md` | D3：涉及 bool 的全部读写点与改后形式 |
| `DESIGN.md` | 各步设计、真值表、受影响日志文本 / `probe` 字段、已知残留风险 |
| `README.md` | 应用顺序（`git apply` 命令，四个仓库各自的路径）、编译命令（含 `ENABLE_TEST_HOOKS` ON/OFF）、实机验证步骤与预期、回滚方法 |

每个 diff 在各自基线上按顺序 `git apply --check` 必须通过。

## 验收标准（Claude 审核时会逐条检查）

1. 全部 diff 按顺序干净应用；War3Bot（D1）、War3Launcher 的 D1、D1+D2（ON 与 OFF 各一次）、+D3a、+D3b、+D3c 每个状态都能编译（MSVC x86 Release）。
2. D1：两份协议头里 `kCSPreJoinRoomPacketBaseSize`、`clientSendTime` 为 0 处；`static_assert` 证明结构体大小不变；在房命令 `roomId == 0` 被拒（`/leave` 例外）；`ROOMID-AUDIT.md` 覆盖 Launcher 全部在房命令发送点，Claude grep 出一处不在表里即退回。
3. D1：`fake_player.py` 默认 `roomid auto`，`Test-Batch2Concurrency.ps1` S1–S7 在新语义下仍应全过（你写出推理），新增 S8。
4. D2：OFF 构建不含测试命令字符串（给出检查命令与结果）；`RC-COMMANDS.md` 30 条齐全；`Sync-War3Run.ps1` 警告与脚本 `probe` 前置检查到位；无测试成员残留在 `#ifdef` 外。
5. D3：`STATE-MAP.md` 完整（含 QML）；`NetworkManager` / `IpcManager` 不再各自持有 `m_isLaunchProtecting`；QML 对创建状态 0 处直接赋值；`"Revert To InRoom"` 字符串判断 0 处；真值表能在代码里对上。
6. 无新增 `BlockingQueuedConnection`；`RoomPhase` 主状态机语义不变；`AiControlManager` 除 D2 拆分外未改。
7. 已有日志关键字、`probe` / `room` 输出字段未被无说明地改动；`Test-StateRefactor.ps1` 依赖的关键字全部保留或已同步改脚本。
8. 交付文件、diff、终端输出里不出现签名密钥。
9. 两个 worktree 已移除；四个主仓库工作区与 War3Launcher `stash@{0}` 未被改动。

## 完成说明

- **完成时间**：2026-12-08
- **交付目录**：`D:\Qt\workspace\War3Analysis\patches\refactor-batch3\`（共 14 个文件：9 份 `-p1` 统一 diff + 5 份审计/设计/说明文档）
- **各 diff 改动规模**：
  - `d1-bot-rf05.diff`（War3Bot `b6296f4`）：135 行（4 文件：`include/protocol.h`、`src/client.cpp`、`src/netmanager.cpp`、`src/botmanager.cpp`）
  - `d1-launcher-rf05.diff`（War3Launcher `e12d892`）：106 行（4 文件：`Protocol.h`、`hooker/war3hook_ipc.cpp`、`managers/RoomManager.h`、`managers/NetworkManager.cpp`）
  - `d1-tools-fakeplayer.diff`（War3Analysis `0826945`）：117 行（`tools/fake_player.py`，默认 `roomid auto`）
  - `d1-workspace-tests.diff`（workspace `cd748b5`）：102 行（`Scripts/Test-StateRefactor.ps1` G1-C + `Scripts/Test-Batch2Concurrency.ps1` S8 `RoomIdStrict`）
  - `d2-launcher-testhooks.diff`（War3Launcher 叠在 D1 上）：405 行（11 文件，含新增 `managers/AiTestCommands.cpp`）
  - `d2-workspace-sync.diff`（workspace 叠在 D1 上）：36 行（`Scripts/Sync-War3Run.ps1` 警告 + `Scripts/Test-StateRefactor.ps1` `probe` 预检）
  - `d3a-launcher-launchprotect.diff`（叠在 D2 上）：212 行（6 文件，单一 `RoomManager::m_isLaunchProtecting` 原子源 + 单向同步 `IpcManager`）
  - `d3b-launcher-createsubstate.diff`（叠在 D3a 上）：649 行（6 文件，`CreateSubState` 5 态 + 移除 QML 直接赋值）
  - `d3c-launcher-launchsubstate.diff`（叠在 D3b 上）：721 行（4 文件，`LaunchSubState` + `LaunchRevertPolicy`，彻底消除 `"Revert To InRoom"` 字符串判断）
- **顺序应用与分步编译结果**（MSVC x86 Release + Ninja，均 0 新增 warning / 0 error）：
  - `War3Bot` `d1`：`git apply` 退出码 `0`，编译通过（0 warning / 0 error）。
  - `War3Launcher` `d1 → d2 (OFF & ON) → d3a → d3b → d3c`：全序列在全新 `e12d892` 上 `git apply` 退出码全为 `0`；每个叠加态均单独编译通过。
  - `War3Analysis` `d1`：`py_compile` 通过，`git apply --check` 退出码 `0`。
  - `workspace` `d1 → d2`：3 个 PowerShell 脚本 PS 5.1 AST `ParseErrors=0`（保留 UTF-8 BOM + CRLF），顺序 `git apply` 退出码全为 `0`。
- **OFF 构建字符串检查结果**：对 `ENABLE_TEST_HOOKS=OFF` 编译产出的 `War3Launcher.exe` 扫描 `testfault`、`testinject`、`testlaunch`、`testdetect`、`uileave`、`preciseinject`、`precise_inject_fail`（ASCII 与 UTF-16LE 双编码），**总计 0 命中**（`RoomComponent.qml` 中 `uileave` 日志字样已同步清除）。
- **偏离说明与未解决问题**：
  - `CreateSubState` 采用 5 态 `{ Idle, Editing, Submitting, Validating, ValidationPassed }` 以精确承接互斥的 `m_hostCreateValidationPending/Passed`；`LaunchSubState` 增加 `Failed` 态折叠 `m_isLaunchFailed`（详见 `DESIGN.md` 真值表）。
  - `War3Bot/src/botmanager.cpp` 在严格拒绝在房命令 `roomId == 0` 时，除 `/leave` 外额外豁免了 `Creating`/`Reserved` 阶段的 `/unhost`（房主在收到 `MSG_HOST_CREATED_GAME`/`ENTER_ROOM` 前点击取消建房时 `currentRoomId()` 合法为 `0`，详见 `ROOMID-AUDIT.md`）。
  - `AiControlManager::handleRemoteCommand` 中的 `testmode`、`bindemail` 按要求本批暂保留，供 Claude 后续决定。
  - 实机测试（`Test-StateRefactor.ps1`、`Test-Batch2Concurrency.ps1` S1–S8）按约束未执行，由 Claude 合入后执行。
- **安全与清理确认**：
  - 14 份交付文件密钥审计 **0 命中**；
  - 两个临时 worktree（`C:\War3Build\b3\War3Bot`、`C:\War3Build\b3\War3Launcher`）已通过 `git worktree remove --force` 移除，`C:\War3Build\b3` 已删除；
  - `War3Bot`、`War3Launcher`（`stash@{0}` 原样保留）、`workspace` 主工作区均保持完全干净。

---

## Claude 审核（2026-12-08）

审核方式：在 C: 上新建四个 worktree（War3Bot `b6296f4`、War3Launcher `e12d892`、workspace `cd748b5`、War3Analysis `0826945`），按 README 顺序 `git apply` 全部 9 个 diff（全部干净应用），自行编译 War3Bot 与 War3Launcher（`ENABLE_TEST_HOOKS=ON` / `OFF` 各一次），逐个读 diff 并对照基线代码核对调用点。交付文件密钥扫描 0 命中；四个主仓库与 War3Launcher `stash@{0}` 未被改动。

### 通过的部分

- **D1 War3Bot**：`kCSPreJoinRoomPacketBaseSize`、`clientSendTime` 清零；`CSPreJoinRoomPacket` / `CSRoomPingPacket` / `SCRoomPongPacket` 都有 `static_assert`（177 / 104 / 106，`#pragma pack(1)` 内）；在房命令 `roomId == 0` 拒绝走 `⏭ [过时指令]` + `ERR_ROOM_EXPIRED`，`/leave` 放行。额外豁免 `Creating` / `Reserved` 阶段的 `/unhost`（建房确认前取消）——同意，理由在 `ROOMID-AUDIT.md` 第 2、23、28、33 条里成立。
- **D1 War3Launcher**：`sendCommandMessage` 在发送前拦截 `roomId == 0` 的在房命令，与 Bot 端规则一致；两端 `commandNeedInRoom` 列表现在完全相同（Launcher 补了 `/roomset`，`NetworkManager.cpp:6245` 的"状态自愈"分支因此也覆盖 `/roomset`，合理）。注释清理到位，`NetworkManager.cpp:5836` 的建房确认前房名回退逻辑保留。
- **D1 测试工具**：`fake_player.py` 默认 `roomid auto`，从 `S_C_MESSAGE` code 1/2/10、成功的 `S_C_PREJOINROOM`、`S_C_COMMAND ENTER_ROOM` 学 roomId；`/host` 固定发 0。S8 与 G1-C 的改法正确。
- **D2**：`ENABLE_TEST_HOOKS` 默认 OFF；6 条命令拆入 `AiTestCommands.cpp`，仅在 ON 时加入编译；`MainUIFunction` / `IpcManager` / `NetworkManager` 的测试成员全部在 `#ifdef` 内（Claude grep 复核无遗漏）；QML 用 `testHooksEnabled ? AiControlManager : null` + `ignoreUnknownSignals` 的做法可以；`ERR unknown cmd` 帮助文本按开关分两版。`Sync-War3Run.ps1` 警告与 `Test-StateRefactor.ps1` 的 `probe` 前置检查符合要求（`ERR unknown cmd` 前缀与 Launcher 实际回复一致）。
- **D3a**：`m_isLaunchProtecting` 只剩 `RoomManager` 一份（`std::atomic<bool>`），`IpcManager` 不再持有；`lockLaunchPlayerList` 先在锁内写共享内存、出锁后再调 `RoomManager::setLaunchProtecting`，不会与 `setProtectionStatus` 的同一把互斥量自锁。原来两处写 `true`（`NetworkManager::handleStartWar3Response` 与 `RoomManager::startWar3`）都在"服务器准入通过"同一事件上，合并后时序不变。通过。
- **编译**：Claude 自编 War3Bot（D1）、War3Launcher D1→D3c 全叠 `ENABLE_TEST_HOOKS=ON` 均 0 error；ON 构建 2 条 `C4573`（`AiControlManager.cpp:3158, 3180`）在本批未改动的代码上，属既有警告。
- **OFF 构建复核**：`ENABLE_TEST_HOOKS=OFF` 编译 0 error；对 `War3Launcher.exe` 扫描 `testfault` / `testinject` / `testlaunch` / `testdetect` / `uileave` / `preciseinject` / `precise_inject_fail`，ASCII 与 UTF-16LE 均 0 命中（ON 构建中这些字符串都存在，说明扫描有效）。

### 需要修改

**R1（必须）D3b：把相互独立的标志折叠进了一个互斥枚举，丢了信息。**

旧代码里 `m_isCreateProcessing` 与 `m_hostCreateValidationPending` / `m_hostCreateValidationPassed` 是**正交**的：正常建房时"处理中"和"校验中"同时为真。DESIGN 只论证了 Pending 与 Passed 互斥，没有处理它们与 Processing 的独立性，所以 `{ Idle, Editing, Submitting, Validating, ValidationPassed }` 表达不了旧的组合，以下调用点行为都变了：

1. QML 的 `abortCreateFlow(...)`（`onShowMessageError`、`networkDisconnect*`、`safetyTimeout`、`mapMissingCancel`、`versionSwitchFailed`、`onRoomCreatedFailed`）在 `Validating` 时会把校验一起清掉（→ `Editing` / `Idle`）。旧代码只清 Processing，校验继续。之后 `MSG_HOST_CREATED_GAME` 到达时 `markCreateValidationPassed` 因"非法转移"被忽略 → `dispatchValidatedHostEnterRoom` 校验不过 → `rollbackMismatchedRoomCreation` 回滚服务器上的房间。
2. `clearCreateValidation(...)`（`HostCreateError`、`CreateValidationTimeout`、`HostUnhostGame`、`rollbackMismatchedRoomCreation`）现在连 Processing 一起清掉；旧代码只清校验，Processing 留给 QML 的失败处理去清。
3. `dispatchValidatedHostEnterRoom` 调 `completeCreateFlow` → `Idle`，`isCreateProcessing` 在真正进房之前就变 false；旧代码只清 Passed，Processing 一直保持到 QML `finishEnteringRoom`。界面上依赖 `isCreateProcessing` 的元素（单独读它的那些 QML 绑定）会提前翻转。
4. `beginCreateSubmitting` 在 `Validating` / `ValidationPassed` 时直接 return——这条本身没问题，但它说明"Submitting"和"Validating"其实是两个维度。

**改法**：拆成两个正交的小状态，各自只有一个写者：
- `CreateSubState { Idle, Editing, Submitting }`：只替代 `m_isCreateProcessing`（+ `Editing`），`isCreateProcessing() == (state == Submitting)`，QML 动作只动它；
- `HostCreateValidation { None, Pending, Passed }`：只替代两个校验 bool（消除 Pending 与 Passed 同时为真的组合），只由 `NetworkManager` 写。

交一张**逐调用点**的表：每个原写入点 → 旧的三个 bool 的值 → 新的两个状态的值，证明三个旧 bool 在每个调用点后都能从新状态原样推出。`isCreateActive()` 保持 `isCreating() || isCreateProcessing()`。

**R2（必须）D3c：`Failed` 也是正交标志，不能和启动子状态共用一个枚举。**

`setIsLaunchFailed(true)` 现在直接把 `m_launchSubState` 覆盖成 `Failed`，无论当前是 `Launching` / `PendingDisconnect` / `ReplacingSlot` / `HandedOver`。基线上有 4 个置位点（`MainUIFunction.cpp:238`、`NetworkManager.cpp:2636`、`RoomManager.cpp:284, 2647`）。具体会出错的路径：

- `NetworkManager.cpp:2636`（IPC 进度报错，`IPC Progress Error Reported`）发生在仍处于 `Launching` 相位时：子状态被改成 `Failed`；随后 `Launching -> InRoom` 回退走 `applyLaunchFailLocked`，`Failed` 既不是 `HandedOver` 也不是 `PendingDisconnect`，于是被重置成 `Idle`：
  - `isLaunchFailed()` 变回 false（旧代码 `m_isLaunchFailed` 保持 true，界面显示启动失败）；
  - 若报错前是 `PendingDisconnect`（启动中虚拟连接已断），`shouldLeave` 信息丢失，玩家留在一个连接已经断掉的房间里——旧代码 `fail()` 会让他退房。
- 若置 `Failed` 时是 `HandedOver`，接管保护随之丢失，之后旧虚拟连接断开会把玩家踢出房间。

**改法**：`LaunchSubState` 只保留 `{ Idle, Launching, ReplacingSlot, HandedOver, PendingDisconnect }`（折叠原 4 个 bool，这部分可以），失败单独存（`m_isLaunchFailed` 或 `m_lastTransitionError` 非空即失败，二选一，写理由）。DESIGN 真值表改为三列（`RoomPhase`、`LaunchSubState`、`failed`），并补两行：
- 仍在 `Launching` 相位时确认接管（旧 `launching=1, gameConnection=1`，`confirmGameConnection` 在 `transition` 之后调 `confirmHandover`）；
- 槽位替换后确认接管：旧代码 `confirmHandover` 不清 `m_replacingSlot`，所以旧 `probe` 的 `replacing=1` 会一直保持到复位；新代码进 `HandedOver` 后 `isReplacingSlot()` 变 false。说明这个变化对 `RoomManager.cpp` 里 `wasReplacing` 的几处判断（基线 `402, 1688, 2706, 2732`）和 QML 绑定有没有影响；有影响就保持旧语义。

**R3（建议，可选）**
- `botmanager.cpp` 新增的 `roomId == 0` 拒绝分支与下面 `roomId != 0` 分支重复了一段"求 `expectedRoomId`"的代码，可以提到分支前算一次。
- Launcher 拦截 `roomId == 0` 的在房命令时只写日志，玩家在 war3 聊天框打的 `/ready` 等会被静默丢弃。窗口极短，可以不改；改的话给本地一条聊天提示即可。

### RemoteControl 命令的决定

- `testmode` / `debugmode`：产品 AI 测试模式（`--ai-testmode`），**保留**，不进 `ENABLE_TEST_HOOKS`。
- `bindemail` / `email` / `bindmail`：涉及账号绑定，**本批不动**，留到最后的安全专项一起处理（用户已决定安全问题放到最后）。

### 结论

D1、D2、D3a 通过；**D3b、D3c 退回**（R1、R2）。请在 D3a 之上重出 `d3b-launcher-createsubstate.diff`、`d3c-launcher-launchsubstate.diff`，同步更新 `STATE-MAP.md` / `DESIGN.md`（逐调用点表、三列真值表），每个叠加态仍需单独编译通过。D1、D2、D3a 的 diff 不要动。R3 自行决定。

---

## 返工说明（2026-12-08）

已完成 **R1（D3b）** 与 **R2（D3c）** 全部返工与验证；已通过审核的 `d1-*`、`d2-*`、`d3a-*` 均未改动，R3 按“D1/D2/D3a diff 不动”未改。

1. **R1 — `d3b-launcher-createsubstate.diff`（577 行，6 文件）**：
   - 将原耦合在一起的两个维度拆分为严格正交、各自单写者的两个小状态：
     - `RoomManager::CreateSubState { Idle = 0, Editing = 1, Submitting = 2 }`：仅替代 `m_isCreateProcessing`（+ `Editing`），`isCreateProcessing() == (createSubState() == CreateSubState::Submitting)`，`isCreateActive() == (isCreating() || isCreateProcessing())`；仅主线程 `RoomManager` 与 QML `Q_INVOKABLE` 写入，绝不触碰校验态。
     - `NetworkManager::HostCreateValidation { None = 0, Pending = 1, Passed = 2 }`：私有枚举，仅替代 `m_hostCreateValidationPending/Passed`（消除两者同为 `true` 的非法组合），仅由 `NetworkManager`（`networkThread`）独占写入，绝不触碰 `CreateSubState`。
   - QML 对 `isCreateProcessing` 直接赋值 0 处；已在 `DESIGN.md` 补充 13 处原写入点的逐调用点等价证明表。

2. **R2 — `d3c-launcher-launchsubstate.diff`（717 行，4 文件）**：
   - `RoomManager::LaunchSubState { Idle = 0, Launching = 1, ReplacingSlot = 2, HandedOver = 3, PendingDisconnect = 4 }`：仅折叠原 `RoomLaunchState`（4 bool），**不含 `Failed`**，由 `m_stateLock` 保护。
   - 失败标记改为正交字段 `QString m_lastTransitionError;`（`m_stateLock` 保护，非空即 `isLaunchFailed() == true`，`setIsLaunchFailed(true, "")` 兜底填 `"Launch Failed"`），`setIsLaunchFailed` 绝不覆盖 `m_launchSubState`，彻底修复 `NetworkManager.cpp:2636`（`IPC Progress Error Reported`）在 `Launching` / `PendingDisconnect` / `HandedOver` 下置失败导致的状态丢失。
   - `confirmGameConnection()` 在 `ReplacingSlot → HandedOver` 时主动发射 `isReplacingSlotChanged(false)`，避免接管完成后 UI 滞留替换态；已在 `DESIGN.md` 补充三列真值表 `(RoomPhase, LaunchSubState, failed)`（含 `Launching` 确认接管与 `ReplacingSlot` 确认接管两行）及对 `wasReplacing` 与 QML 绑定的影响分析。

3. **文档、顺序应用、编译与清理确认**：
   - 已同步更新 `STATE-MAP.md`、`DESIGN.md`、`README.md`。
   - 全新 worktree（`War3Launcher e12d892`）按序 `git apply d1 → d2 → d3a → d3b → d3c` 全部干净通过（`RoomManager` 残余 `Revert To InRoom`/`m_launchState`/`m_isLaunchFailed` = 0，QML `isCreateProcessing =` = 0）。
   - `D1+D2+D3a+D3b` 与 `D1+D2+D3a+D3b+D3c`（`ENABLE_TEST_HOOKS=ON`，MSVC x86 Release + Ninja）均单独编译通过（0 新增 warning / 0 error）。
   - 14 份交付文件密钥审计 **0 命中**；临时 worktree 与 `C:\War3Build\b3fix`、`C:\War3Build\b3check` 已彻底移除；四个主仓库与 `War3Launcher` `stash@{0}` 均未被改动。

---

## Claude 复审（2026-12-08）

在 C: 新 worktree（War3Launcher `e12d892`）按序 `git apply` d1 → d2 → d3a → d3b → d3c 全部干净；`ENABLE_TEST_HOOKS=ON` 全叠编译 0 error（仅 `AiControlManager.cpp:3158, 3180` 两条既有 `C4573`）。D1 / D2 / D3a 文件未变，沿用上轮结论。

### 逐项结论

- **R1（D3b）通过。**
  - `NetworkManager::HostCreateValidation { None, Pending, Passed }` 只在 `NetworkManager` 内写，每个原写入点与旧两个 bool 一一对应（`/host` → Pending；`HostCreatedGame` → 房名空则 None、否则 Passed；`dispatchValidatedHostEnterRoom` / `rollback` / 超时 / `HostUnhostGame` / `HostCreateError` → None）。
  - `RoomManager::CreateSubState { Idle, Editing, Submitting }`，`isCreateProcessing() == (state == Submitting)`：旧 `m_isCreateProcessing = true` 的点全部变 Submitting，`= false` 的点变 Idle / Editing，两者对 `isCreateProcessing` 等价；QML 的 abort / complete 不再碰校验态，上轮列的 4 条行为差异全部消失。
  - 进入 `Creating` 时若已是 `Submitting`（QML 先发了 `/host`），`beginCreateEdit` 拒绝并记一条"忽略非法创建子状态转移"日志，保持 Submitting——与旧行为一致，只是多一条日志，可接受。
- **R2（D3c）通过。**
  - `LaunchSubState` 不再含 `Failed`；失败改为 `m_lastTransitionError` 非空，`setIsLaunchFailed` 不碰子状态。上轮的 `IPC Progress Error Reported` 路径：子状态保持，回退时 `PendingDisconnect` 仍能触发退房，失败标记保留。
  - `applyLaunchFailLocked` 与旧 `RoomLaunchState::fail()` 在全部组合下等价（`KeepReplaceProtection` 遇 `HandedOver` / `ReplacingSlot` 保持；否则 `shouldLeave == PendingDisconnect`，而 `PendingDisconnect` 与 `HandedOver` 互斥，等价于旧 `pending && !gameConnection`）。
  - `confirmGameConnection` 在替换中确认接管时补发 `isReplacingSlotChanged(false)`，DESIGN 已说明。
- **已知的两处小语义差异（接受，不需返工）**：失败标记现在除了 `cleanup()` 之外，还会在 ① `transition` 离开房间相位、② `onNetworkDisconnected` 时清掉（两处都补发了 `isLaunchFailedChanged(false)` / `lastTransitionErrorChanged`）。旧代码只在 `cleanup()` 清。影响仅是"启动失败"提示提前消失，不影响房间存续与退房判断。

### 结论

**Batch 3 全部审核通过**（D1、D2、D3a、D3b、D3c）。下一步由 Claude 合入四个仓库、重新配置本机 Launcher 构建为 `ENABLE_TEST_HOOKS=ON`、编译同步，跑 `Test-StateRefactor.ps1` 全套与 `Test-Batch2Concurrency.ps1`（含 S8）实机验证。

---

## 实机验证（Claude，2026-12-08）

合入：四个仓库按 README 顺序 `git apply`（War3Bot D1；War3Launcher D1→D2→D3a→D3b→D3c；workspace D1→D2；War3Analysis D1）。本机 Launcher 构建目录用 `cmake -DENABLE_TEST_HOOKS=ON` 重新配置；War3Bot / War3Launcher 编译、`Sync-War3Run.ps1` 同步到 `C:\War3Run`，`Start-LocalServers.ps1` 重启 bnetd + Bot，Launcher 以管理员重启。

### 首轮结果与处理

`Test-Batch2Concurrency.ps1`：S1–S4、S6、S7 全过；3 条失败。`Test-StateRefactor.ps1`：79 / 4 / 0。逐条原因：

| 失败 | 原因 | 处理 |
|---|---|---|
| S8 roomId=0 `/unhost` 未被拒、房间被解散 | **测试问题**：假房主只建房、没经 W3GS 进房，Bot 停在 `Reserved`，`/unhost` 走的是"进房前取消建房"（`CancelCreatingEarly`），RF-05 特意放行 | S8 建房后先 `Join-RoomAsHost` 进房再测 |
| S5 恢复耗时 5 s > 3 s | **测试问题**：Bot 在失败后 24 ms 就解绑；5 s 是第一次 `mirrordump` 的 IPC 往返耗时被算进了"恢复时间" | 改为断言"失败后第一次 `mirrordump` 就已不含该房间" |
| G1-C roomId=0 `/unhost` 未被拒 | 同 S8：`FakeHostG1` 未进房，处于 `Reserved` | G1-C 改为断言 `Reserved` 下按"进房前取消"放行（严格拒绝由 S8 覆盖） |
| 0b 进局后 `gameConn=0` | **D3c 回归**：旧 `RoomLaunchState::begin()` 只置 `m_launching`、保留 `m_gameConnection`；新 `transition(... Launching)` 把 `HandedOver` 覆盖成 `Launching`，打完一局回房再开局时接管标记丢失 | `RoomManager::transition` 进 `Launching` 时保留 `HandedOver`（与 `ReplacingSlot` 同样处理） |
| 4b 取消建房后 connect 重定向未清 | **D1 回归**的连带：见下一条，取消建房的 `/unhost` 被 Launcher 拦下，房间留在列表里，下一次房间列表刷新又写回了重定向 | 随下一条修复 |
| （日志发现）Launcher `⛔ [Bot 指令拦截] 在房命令 /unhost 触发时 currentRoomId==0` 共 3 次 | **D1 回归，`ROOMID-AUDIT.md` 漏掉的时序**：`handleChatCommand` / `sendCommandMessage` 会先排队到网络线程，而界面（`RoomComponent.qml:1258–1295` 的离房 / 取消建房按钮）与 RemoteControl `leave` 发完命令紧接着在主线程 `cleanup()` 清零 `currentRoomId`、结束建房态；网络线程上再读 roomId 已是 0，房主离开空房的 `/unhost` 被拦，Bot 上的房间不解散 | `NetworkManager`：两个函数在**调用方线程**抓取 `currentRoomId()` 与 `isCreateActive()`，经 `m_commandRoomIdOverride` / `m_commandCreateActiveOverride` 带到网络线程上的同步发送；`pkt.roomId` 与"建房中取消"放行判断优先用抓取值 |

### 复测结果

- `Test-Batch2Concurrency.ps1`（S5、S8、S6 + 全局断言复跑）：**ALL PASS**；S8 4 条全过（roomId=0 被拒且房间仍在、auto roomId 正常解散、roomId=0 `/leave` 放行）；Qt 跨线程警告 0、War3Bot 进程未退出、`mismatch=0`。
- `Test-StateRefactor.ps1`：**83 / 0 / 0**（较 Batch 2 的 82 多 1 条 G1-C）。复测期间 Launcher 日志 `Bot 指令拦截` 0 次。

### Claude 额外改动（未回 Gemini）

- War3Launcher `managers/RoomManager.cpp`（`transition` 保留 `HandedOver`）、`managers/NetworkManager.{h,cpp}`（调用方线程抓取 roomId / 建房态）。
- workspace `Scripts/Test-Batch2Concurrency.ps1`（S5 断言方式、S8 先进房）、`Scripts/Test-StateRefactor.ps1`（G1-C 语义）。
