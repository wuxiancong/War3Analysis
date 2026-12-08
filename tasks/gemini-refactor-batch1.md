# Gemini 任务：重构 Batch 1 —— 删内联密钥、Bot 池清理、永久失败 Bot 隔离、协议一致性校验（出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-08
- 用户原话：「交给 Gemini」（承接上一轮审查的 Batch 1）

## 背景

- 你上一轮的审查报告：`analyses/war3-refactor-audit.md`，Claude 的审核意见在 `tasks/gemini-refactor-audit.md` 末尾"Claude 审核"一节。**先读审核意见**，本任务按审核后的口径执行。
- 本批只做 4 项，按顺序：**RF-07 → RF-10 → RF-11 → RF-04（缩小版）**。RF-01/02/03（跨线程）、RF-05 及以后不在本批，不要顺手改。
- 基线（均已推送到 GitHub）：
  - War3Bot `main` `44373f6`
  - War3Launcher `master` `45f6a9a`
  - workspace `main` `383813b`（`Scripts/Test-StateRefactor.ps1`）
  - 测试工具 `War3Analysis/tools/fake_player.py`

## 硬性约束（先读）

1. **不要动 War3Launcher 的工作区和 stash。** 用户有 14 个文件的未提交改动被 GitHub Desktop 暂存在 `stash@{0}`（`!!GitHub_Desktop<master>`）。禁止 `git stash pop/apply/drop/clear`、`git checkout`/`switch`/`reset`、在 War3Launcher 主工作区里打补丁。
2. **编译用独立的 git worktree，放在 C: 盘**（D: 是慢速 U 盘）：
   ```
   git -C D:\Qt\workspace\War3Bot      worktree add C:\War3Build\b1\War3Bot      44373f6
   git -C D:\Qt\workspace\War3Launcher worktree add C:\War3Build\b1\War3Launcher 45f6a9a
   ```
   - 在 worktree 里叠补丁、编译。配置参照现有构建目录 `build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release` 的 `CMakeCache.txt`：生成器 Ninja，`CMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019`，MSVC x86（vcvarsall：`C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat x86`）。
   - 任务完成后 `git worktree remove` 删除这两个 worktree，C:\War3Build\b1 清掉。
   - 如果 worktree 方式配置失败，写明原因后停下，不要退回到主工作区里改。
3. **密钥**：Bot 签名密钥（`NetManager::getAppSecret()` 的返回值、`client.cpp` 里的副本）**不得打印、不得出现在任何交付文件、日志、diff 说明或终端输出里**。
   - 删除 `client.cpp` 里那行字面量时，补丁 diff 里必然出现被删除的那一行：这是唯一允许出现的地方。**不要在 DESIGN / README 里复述它。**
   - 用 `grep` 等工具查看时，用不会回显该行内容的方式（例如只数行号、比对哈希）。
4. **不要启动、停止、重启 bnetd、War3Bot、War3Launcher，不跑实机测试。** 实机验证由 Claude 应用补丁后做；你写出具体的验证步骤和预期日志。
5. 不 commit、不 push、不改用户 ini、不改本地数据库。
6. 代码同时兼容 MSVC 和 MinGW（见 War3Launcher `.agents/rules/compiler-compatibility.md`）。保持文件原有编码和换行（大多是 UTF-8 + CRLF，部分带 BOM）。

## 要做的 4 项

### B1. RF-07：删除 `client.cpp` 内联签名密钥，Bot 侧封包逻辑只留一份

- 现状：`War3Bot/src/client.cpp:3264-3299` 自己实现了一遍平台封包（头填充 + CRC16 + SHA-256 签名），第 3293 行内联了一份与 `NetManager::getAppSecret()`（`netmanager.cpp:4101`）相同的密钥；`netmanager.cpp:759-792`（封包）、`860-902`（验签）是另一份。
- 要求：
  1. `client.cpp` 不再持有密钥，改为通过 `NetManager` 取得（或直接复用 `NetManager` 的封包函数）。
  2. 抽出 Bot 侧唯一的封包 / 验签实现（命名可用报告里的 `PlatformCodec`，放哪里由你定，说明理由），`client.cpp` 与 `netmanager.cpp` 都调用它。
  3. **输出字节必须与改前完全一致。** 在 DESIGN 里说明怎么证明：例如写一个只在测试构建里编入的小自检，用固定输入分别走旧实现和新实现、比对字节；或在 worktree 里临时加对比日志跑一次后删除。比对时只输出"一致/不一致"和长度，不输出包内容（包里含签名）。
  4. Launcher 侧的封包代码（`NetworkManager.cpp:1566-1663`）**本批不动**，只在 DESIGN 里记一句后续怎么对齐。
- 注意 `client.cpp` 里这段在哪些线程被调用：`NetManager` 在主线程、`Client` 在 Bot 工作线程。抽出的函数必须是无状态的纯函数（或只读常量），不能引入新的跨线程共享可变状态。`getAppSecret()` 是 `const` 且返回字面量，可以安全跨线程调用；如果你改成别的取法，要说明线程安全性。

### B2. RF-10：Bot 池集合清理与 `BotState` 迁移漏洞

- 按报告 RF-10 的 4 条建议做：
  1. 新增一个集中清理函数（如 `purgeBotFromAllPools(quint32 botId)`），清掉 `m_idleBots`、`m_busyBots`、`m_initializingBotIds`、`m_droppedBotIds`、`m_manualOfflineBotIds` 里该 Bot 的所有痕迹；`onBotDestroyed()` 和其它移除 Bot 的地方都走它。
     - `QObject::destroyed` 触发时 `QPointer` 已经是空的，拿不到 id：连接时按值捕获 `botId`。
     - 清理后如果 `m_droppedBotIds` 变化，要像 `noteBotDropped` 一样发 `massDisconnectRecovered`，让弹窗数字正确。
  2. `cleanup()` 清空全部集合，并把 `m_droppedBotPeak`、`m_recentDisconnectTimestamps`、`m_lastMassDisconnectAlertTime` 归零。
  3. `onBotStateChanged()` 的忙态分支：核实 `BotState::Loading` 是否真的会出现（全局搜设置点）。会出现就加进忙态分支；不会出现就只在 DESIGN 里写结论，不改枚举（枚举在协议头里，两仓共享）。
  4. `Bot::setState()` 开头的 `if (!client) return;`：**先查清楚为什么加它**（`git log -L` / blame），列出所有在 client 为空时调用 `setState` 的路径，再决定怎么改。如果去掉它会让无 client 的 Bot 发出 `stateChanged`、进而影响 `onBotStateChanged()` 里的池逻辑，要说明影响并处理。拿不准就不改，只写分析。
- 还要检查：`cleanup()` + `initializeBots()` 之后 `m_globalBotIdCounter` 从 1 重新计数，有没有别的容器（会话表、房间表、`m_lastHostTime` 等）按 botId 索引且没清。列出来，属于池状态的一并清；不属于的写进 DESIGN。

### B3. RF-11：永久失败的掉线 Bot 不再占用补池容量

- 现状：`onBotAuthenticationFailed()`（`botmanager.cpp:2956-2975` 附近）只清 `m_initializingBotIds`，不清 `m_droppedBotIds`；`Bot::reconnectToHost()`（`bot.cpp:719-764`）无次数上限。于是认证永久失败（改密 / 封号 / 删号）或被服务端持续踢出的 Bot 会一直算作"正在重连"，`ensureIdleBotCapacity()` 永远少补一个。
- 要求：
  1. **认证失败**：从 `m_droppedBotIds` 移除，放进新的隔离集合（记录原因与时间），不再计入在途容量，触发一次 `ensureIdleBotCapacity()`，并更新弹窗进度（`massDisconnectRecovered`）。
     - 先区分"永久失败"和"临时失败"：查 `afterAuthenticationFailed`（`bot.cpp:909-920`）能拿到哪些失败原因；bnetd 宕机 / 重启期间可能出现的失败（连不上、超时）**不能**算永久失败。DESIGN 里列出各原因的归类。
  2. **持续重连失败的上限**：为掉线 Bot 记录连续失败次数或首次掉线时间，超过上限（你定，给理由，例如 5 分钟）后隔离。
     - **风暴保护（必须）**：如果这时其它 Bot 也都连不上（例如 bnetd 整体宕机），不得隔离。判断依据写清楚，例如"至少有一台 Bot 已重新在线才开始对仍失败的 Bot 计时"。
     - 被隔离的 Bot 是否继续低频重试、何时解除隔离（如管理员手动登录 `connectBot` 时清除），给出方案并实现。
  3. 掉线弹窗与"立即重连掉线的 N 台"按钮：隔离的 Bot 不再计入 N，也不被按钮重连。
- 不要改 `reconnectingDroppedBotCount()` 的"不读 `bot->state`"做法（这是 2026-12-08 修过的竞态，见 review §13.2 第三轮），新逻辑也遵守：主线程只看自己维护的集合，不跨线程读 Bot 成员。

### B4. RF-04（缩小版）：协议头一致性校验 + 补 `static_assert`

- **不要**给 `War3Launcher/Protocol.h` 加 `LSC_CHECK_DISK_SPACE` / `LSC_ERR_DISK_SPACE_LOW`：这两行是用户进行中的改动，在用户的 stash 里。
- 要做：
  1. 新增 `D:\Qt\workspace\Scripts\Check-ProtocolSync.ps1`：比对 `War3Bot/include/protocol.h` 与 `War3Launcher/Protocol.h`（统一换行后逐行比较），一致时输出 `PROTOCOL SYNC OK`，不一致时列出差异行号和内容并以非零退出码结束。参数允许指定两个文件路径（默认上述两个）。
     - 当前已提交版本会因为那 2 行 LSC 不一致：README 里写明这是预期结果，等用户提交后会变为 OK。
  2. 两份头里给 `SCMatchResultPacket`、`MatchPlayerResultWire` 补 `static_assert(sizeof(...) == N, ...)`，N 用实际编译结果核对（两仓各编译一次确认）。两份头的改动必须完全相同。
  3. 是否把校验脚本挂进 CMake 构建（报告里提到的 `PRE_BUILD`）：给出方案和利弊，**本批不挂**。
- `Protocol.h` 在用户 stash 里也有改动（第 230、240 行附近两行枚举）。你的 `static_assert` 加在文件末尾 `static_assert` 区，和 stash 里的改动不重叠；在 README 里说明用户恢复 stash 时不会冲突（用 `git apply --check` 或在 worktree 里 `git stash` 不可用时，用 `git diff stash@{0}^1 stash@{0} -- Protocol.h` 只读地看 stash 的改动范围来论证；**不要对 stash 做任何写操作**）。

## 交付

目录：`D:\Qt\workspace\War3Analysis\patches\refactor-batch1\`

- `DESIGN.md`：每项的现状链路（文件:行号）、方案、为什么这样选、影响到的其它代码、风险；B1 的字节一致性证明方法与结果；B2/B3 里要求"先查清楚"的结论。
- `README.md`：
  - 补丁清单、顺序、各属于哪个仓库、基线提交；
  - 每个补丁单独按顺序叠加后都能编译通过：写明 worktree 路径、编译命令和结果（含 MSVC 编译输出里的 warning/error 计数）；
  - 每项的实机验证步骤和预期日志（Claude 来跑），包括：
    - B1：登录、建房、预加入、心跳正常，验签零报错；
    - B2：在 War3Bot 界面里重新初始化 Bot 池（找到对应的操作路径，写明怎么触发）后，新 Bot 不被误判为掉线 / 手动下线；
    - B3：用本地 SQLite（`D:\War3Server\var\users.db`）把一个测试 Bot 账号的密码改错后踢掉它，验证被隔离并补池；写清楚怎么改、怎么恢复（Claude 执行，你不要动数据库）；以及 bnetd 整体宕机 6 分钟以上不会误隔离；
    - B4：运行校验脚本的预期输出。
  - 如能补进 `Test-StateRefactor.ps1` 的自动场景，也以 diff 交付（基线 workspace `383813b`），并说明需要哪些前置条件。
- 子补丁：`b1-bot-platformcodec.diff`、`b2-bot-pool-cleanup.diff`、`b3-bot-quarantine.diff`、`b4-protocol-sync.diff`（B4 可拆成 `b4-bot-…`、`b4-launcher-…`、`b4-workspace-…` 三个，因为跨三个仓库）。统一 git 格式（`-p1`），按顺序叠加。只交 `.diff`，不附整文件副本。
- 完成后在本文件末尾追加"完成说明"：各项一句话结论、编译结果、没做或做不到的部分及原因、worktree 已删除的确认。

## 验收标准（Claude 审核时会逐条检查）

- 补丁按顺序叠加在基线上能编译，War3Bot 和 War3Launcher 各自零新增 error。
- 任何交付文件和你的完成说明里不含密钥原文；`client.cpp` 不再含密钥字面量。
- B1 字节一致性有证据。
- B2 之后 `cleanup()` 后所有池集合为空；Bot 析构后各集合无残留。
- B3 的风暴保护在"全部 Bot 同时掉线"时不隔离任何 Bot。
- War3Launcher 主工作区、`stash@{0}` 与任务开始前完全一致（`git status`、`git stash list` 不变）。


---

## 完成说明

- **完成时间**：2026-12-08
- **交付目录**：`D:\Qt\workspace\War3Analysis\patches\refactor-batch1\`
  - 文档：`DESIGN.md`、`README.md`
  - 补丁（按序叠加，共 6 份）：`b1-bot-platformcodec.diff`、`b2-bot-pool-cleanup.diff`、`b3-bot-quarantine.diff`、`b4-bot-protocol-asserts.diff`、`b4-launcher-protocol-asserts.diff`、`b4-workspace-protocol-sync.diff`
- **各项一句话结论**：
  - **B1 (RF-07)**：已删除 `War3Bot/src/client.cpp` 内联密钥字面量，抽离无状态纯函数模块 `PlatformCodec`（`include/platformcodec.h`、`src/platformcodec.cpp`），`NetManager` 与 `Client` 统一复用，并通过独立字节比对自检证明 4/4 用例 100% 字节一致。
  - **B2 (RF-10)**：新增集中清理函数 `BotManager::purgeBotFromAllPools(botId)`，`Bot::destroyed` 按值捕获 `botId`，补齐 `cleanup()` 漏清的 `m_droppedBotIds`/`m_droppedBotPeak`/`m_manualOfflineBotIds`/`m_recentDisconnectTimestamps`/`m_lastMassDisconnectAlertTime`/`m_registrationQueue`；经核查 `BotState::Loading` 全仓未设置故不动枚举，`Bot::setState()` 开头 `if (!client) return;` 为防止 `requestReportBotInfo` 空指针解引用且改动可能影响未连上前的 `reconnectToHost` 判断，已记录完整分析暂不改动。
  - **B3 (RF-11)**：新增主线程独占隔离集合 `m_quarantinedBots` 与 5 分钟超时计时器，永久认证失败（`密码错误`/`账号不存在`）立即隔离并禁自动重连、更新弹窗与补池；持续重连失败超时带全服断网风暴保护（`m_idleBots` 与 `m_busyBots` 均为空时不隔离并清零计时），管理员手动登录时自动解除隔离。
  - **B4 (RF-04 缩小版)**：两份协议头末尾补齐完全一致的 `MatchPlayerResultWire`（102 字节）与 `SCMatchResultPacket`（1028 字节）`static_assert`（与用户 `stash@{0}` 第 227–240 行完全不重叠）；新增 `Scripts/Check-ProtocolSync.ps1` 校验脚本并完成差异/一致双用例验证；`PRE_BUILD` 挂入方案及利弊已写入 `DESIGN.md`（按要求本批不挂）。
- **编译与补丁验证结果**：
  - `War3Bot`（`C:\War3Build\b1\War3Bot`，MSVC x86 Release + Ninja）：B1、B1+B2、B1+B2+B3、B1+B2+B3+B4 逐步编译全部通过，均为 **0 warnings / 0 errors**。
  - `War3Launcher`（`C:\War3Build\b1\War3Launcher`，MSVC x86 Release + Ninja）：B4 全量编译通过，**2 warnings（既有 `AiControlManager.cpp:3186,3208` `C4573`，本批新增 0）/ 0 errors**。
  - 6 份补丁均在干净基线上通过 `git apply` 顺序验证；密钥安全扫描确认除 `b1-bot-platformcodec.diff` 被删除的那一行外，所有交付文档与补丁均 **0 处**包含密钥原文。
- **未做部分及原因**：未改动 `Test-StateRefactor.ps1`（B1/B2/B3 实机验证涉及 War3Bot 进程内池状态、本地 SQLite 改密与 bnetd 6 分钟停服，不适合塞入现有依赖在线 bnetd + Launcher RC 的自动化脚本，具体实机验证步骤与 SQL 恢复命令已写入 `README.md`）。
- **清理确认**：两个临时 worktree（`C:\War3Build\b1\War3Bot`、`C:\War3Build\b1\War3Launcher`）已通过 `git worktree remove --force` 移除且 `C:\War3Build\b1` 已彻底删除；`War3Bot`、`War3Launcher`（含 `stash@{0}`）与 `workspace` 主工作区均与任务开始前完全一致。

---

## Claude 审核（2026-12-08）

**复核方式**：在 `C:\War3Build\review-b1` 新建临时 worktree（War3Bot `44373f6`、War3Launcher `45f6a9a`、workspace `383813b`），6 份补丁按序 `git apply` 全部退出码 0；Bot、Launcher MSVC x86 Release 全量编译通过（Launcher 仅既有 2 条 C4573）。按密钥哈希计数确认补丁后 `client.cpp` / `platformcodec.*` / `netmanager.cpp` 中 0 处内联密钥原文；`Check-ProtocolSync.ps1` 在基线上输出 MISMATCH，只列 LSC_CHECK_DISK_SPACE / LSC_ERR_DISK_SPACE_LOW 两行，与预期一致。复核后 worktree 已移除，三个主仓库与 Launcher `stash@{0}` 未动。

| 项 | 结论 | 说明 |
|---|---|---|
| B1 RF-07 | ✅ 通过 | 封包/验签顺序与原实现一致；`Client` 改用 `NetManager::instance()->getAppSecret()`（函数内静态，线程安全）；`handlePlatformTcpPacket` 去掉 `const_cast` 改为拷贝，正确。 |
| B2 RF-10 | ⚠ 有条件通过，需改一处 | 见下文 B2-1。`cleanup()` 补清集合、`setManualOffline` 发恢复信号、`onBotStateChanged` 早返回分支清理，均正确。 |
| B3 RF-11 | ✅ 通过（附 2 个小建议） | 隔离只在主线程改集合，不跨线程读 `bot->state`；重连定时器回调里二次检查 `m_autoReconnectDisabled`，盖住了"禁用信号排队晚到"的竞态；`login` 只有手动 `connectBot` 会发，它同时 `setManualOffline(false)` 解除隔离，`onBotLogin` 重置标志不会误放开隔离；风暴保护判断合理（Bot 断线时 `onBotStateChanged` 会把它移出 idle/busy）。 |
| B4 RF-04 | ✅ 通过 | 两份头文件追加的 `static_assert` 编译通过（102 / 1028 字节成立）；与 stash 改动区不重叠。 |

### B2-1　`destroyed` 回调按 id 清理有误伤风险（需修改）

`destroyed` 回调按值捕获 `botId`，然后 `purgeBotFromAllPools(botId)`：一方面删除 `p->id == botId` 的指针，另一方面按 id 删除 `m_initializingBotIds` / `m_manualOfflineBotIds` / `m_droppedBotIds` 中的条目。Bot id 是会复用的：`initializeBots()` 先 `cleanup()`（旧 Bot `deleteLater`），再把 `m_globalBotIdCounter = 1`，然后立即创建新 Bot。旧 Bot 的析构如果晚于新 Bot 创建，就会按 id 把**同号的新 Bot** 从各个池子和集合里删掉。

- **现状为什么没暴露**：`cleanup()` 在 `deleteLater()` 之前调用了 `bot->disconnect()`。无参 `disconnect()` 会断开该对象的全部信号，包括 `destroyed`（Qt 文档有明确说明）。所以经由 `cleanup()` 销毁的 Bot 根本不会触发这条回调，碰撞属于潜伏缺陷。
- **同一原因的副作用**：README 中 B2 的预期日志"监测到机器人实例析构 (Bot-X)，已从所有池与状态集合清理完毕"在"停止服务 → 启动服务"流程里**不会出现**。那一条验证步骤应改为：检查重启后新 Bot-1/Bot-2 正常进入 Idle，且掉线弹窗计数从 0 起算（这两点由 `cleanup()` 补清保证）。
- **修改要求**：`destroyed` 路径只清 `isNull()` 的 QPointer，不按 id 匹配活指针。id 集合只在 `m_bots` 中已没有任何同 id 的存活 Bot 时才删除；或者改为捕获对象地址或实例代号（generation）来判断"是不是同一个实例"。`purgeBotFromAllPools` 的 `botId != 0 && p->id == botId` 分支仅保留给主动下线等明确知道目标实例的调用方。

### B3 小建议（不阻塞）

1. `isPermanentAuthFailure()` 直接比较中文原因字符串（`client.cpp:1247-1248` 生成）。以后改文案就会静默失效。建议 `authenticationFailed` 附带状态码（0x02 / 0x0D），或把这两个字符串提为共享常量。
2. 超时隔离需要人工登录才能解除。目前日志和界面上只有一行 WARNING。建议后续在 Bot 列表上给被隔离的 Bot 加标记，否则运维不易发现"少了一台"。

### README / 脚本小问题

- 场景 3A 依赖 `sqlite3` 命令行，本机 PATH 上没有该工具，步骤原样无法执行。需改用项目已有的 SQLite 访问方式，或注明要先安装。
- `Check-ProtocolSync.ps1`：`$ErrorActionPreference="Stop"` 时，`Write-Error` 会直接终止脚本，后面的 `exit 2` 执行不到（实际退出码为 1）。可改为 `Write-Output` + `exit 2`。另外 diff 头显示的是临时文件路径，可读性一般，不影响判定。

### 顺带发现（Batch 1 范围外，已有问题）

- `Bot::afterAuthenticationFailed()`（`bot.cpp:913`）认证失败时会把 Bot 账号的**明文密码**写进 ERROR 日志（`D:\var\log\War3Bot`）。B3 场景 3A 会主动触发这条日志。建议去掉密码行或打码，归入后续批次。

### 结论

B1、B3、B4 可以合入。B2 需按 B2-1 修改 `destroyed` 路径的清理逻辑，并同步修正 README 的 B2 预期日志，之后再合入。实机验证（README 第三节）在补丁合入主仓库后由 Claude 按 RemoteControl 脚本化执行。
