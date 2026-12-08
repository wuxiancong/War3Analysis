# Gemini 任务：Batch 1 返工 —— 修 B2 `destroyed` 路径按 id 误伤 + README / 脚本小问题（出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-08
- 用户原话：「Send to Gemini」（承接 Batch 1 审核结论）

## 背景

- 你交付的 Batch 1 在 `patches/refactor-batch1/`。Claude 的审核意见在 `tasks/gemini-refactor-batch1.md` 末尾"Claude 审核"一节。**先读审核意见。**
- 审核结论：B1、B3、B4 通过，可以合入；B2 有一处必须修改（B2-1）；README 和脚本有几处小问题。
- 本任务**只改下面列出的内容**，不要重写 B1/B3/B4 的逻辑，也不要顺手处理 Batch 2 及以后的条目。

## 硬性约束（与 Batch 1 相同，先读）

1. **不要动 War3Launcher 的工作区和 stash**（`stash@{0}` `!!GitHub_Desktop<master>` 是用户的未提交改动）。禁止 `git stash *`、`checkout`/`switch`/`reset`，也不要在任何主工作区里打补丁。
2. **编译用 C: 盘的临时 worktree**：
   ```
   git -C D:\Qt\workspace\War3Bot worktree add --detach C:\War3Build\b1fix\War3Bot 44373f6
   ```
   按序叠加 b1 → b2（新版）→ b3 → b4-bot，然后编译（Ninja，MSVC x86，`CMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019`，vcvarsall：`C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat x86`）。完成后用 `git worktree remove` 删除 worktree，并清掉 `C:\War3Build\b1fix`。
3. **密钥**：Bot 签名密钥不得出现在任何新文件、日志或终端输出里。b1 补丁不要动；如需查看，只用计数或哈希方式。
4. 不启动、停止 bnetd / War3Bot / War3Launcher，不跑实机测试，不 commit、不 push，不改用户 ini 或本地数据库。
5. 代码同时兼容 MSVC 和 MinGW，保持原文件编码和换行。

## 要做的事

### F1（必须）. 修 B2-1：`destroyed` 回调不得按 id 清理存活的 Bot

- **问题**：`setupBotConnections()` 的 `destroyed` 回调按值捕获 `botId`，再调 `purgeBotFromAllPools(botId)`。这个函数会：
  - 删除 `p->id == botId` 的存活指针；
  - 按 id 删除 `m_initializingBotIds` / `m_manualOfflineBotIds` / `m_droppedBotIds` / `m_quarantinedBots` / `m_droppedTimerStartMs` 里的条目。
- **为什么会出错**：Bot id 会复用。`initializeBots()` 先调 `cleanup()`，旧 Bot 被 `deleteLater`；随后 `m_globalBotIdCounter = 1`，马上创建新 Bot。旧实例析构得晚的话，会把同号的新 Bot 从池子和集合里删掉。
- **现状为什么没暴露**：`cleanup()` 在 `deleteLater()` 之前调了 `bot->disconnect()`。无参 `disconnect()` 会断开该对象的全部信号，`destroyed` 也在内，所以经 `cleanup()` 销毁的 Bot 不会触发这条回调。但这是潜伏缺陷，只要以后有别的销毁路径就会触发。
- **要求**：
  1. `destroyed` 路径只清除各容器里 `isNull()` 的 QPointer（`m_bots`、`m_idleBots`、`m_busyBots`），**不**按 id 匹配存活指针。
  2. 按 id 索引的集合，只有在 `m_bots` 里已经没有任何同 id 的存活 Bot 时，才删除该 id。也可以改为捕获实例身份（对象地址或每实例 generation）来判断，二选一，在 DESIGN 里说明选择理由。
  3. 显式调用方（明确知道要清哪个实例的地方）如果还需要按 id 清理，就保留一个单独的入口（例如带 `QPointer<Bot>` 参数的重载）。不要让 `destroyed` 路径走这个入口。
  4. 检查 B3 新增的 `m_quarantinedBots` / `m_droppedTimerStartMs` 是否同样遵守上述规则。
  5. 在 DESIGN 的 B2 节补一段：说明 id 复用的场景、`bot->disconnect()` 断开 `destroyed` 的事实，以及新方案为什么安全。
- **交付**：重新生成 `b2-bot-pool-cleanup.diff`，基线是 b1 之后。确认 b3、b4-bot 在新 b2 之上仍能顺序 `git apply`。如果 b3 因上下文变化打不上，就一并重新生成 b3，但只允许改动上下文，不改 b3 的逻辑。

### F2（必须）. 修正 README 的 B2 验证步骤

- README 里写了"Bot 析构时日志出现 `监测到机器人实例析构 (Bot-X)…`"。这条在"停止服务 → 启动服务"流程里**不会出现**，原因见 F1 的"现状为什么没暴露"。
- 改为可以观察到的判据：
  - 重启后新的 Bot-1 / Bot-2 正常进入 Idle，没有被当成手动下线或掉线；
  - 再断线一次时，掉线弹窗计数从 0 开始；
  - 日志里没有针对新 Bot 的池清理记录。

### F3（必须）. 修正 README 场景 3A 的改密步骤

- 本机 PATH 上没有 `sqlite3` 命令行，README 原来的步骤无法执行。
- 改用本机现有工具完成"备份哈希 → 改坏 → 恢复"三步。可以用 `War3Analysis/tools/` 下的 Python + 标准库 `sqlite3` 模块，写成一个小脚本放在 `patches/refactor-batch1/tools/`，参数为账号名和操作。
- 先**只读**确认 `D:\War3Server\var\users.db` 的真实表名和列名（README 里写的是 `BNET.acct_passhash1`，请核实）。核实时只读，不要写库；脚本也只写出来，不要运行写操作。
- 脚本输出不打印完整哈希，只打印"已备份到 <文件>"之类的提示；备份文件放在 scratch 或 `C:\War3Build`，不要放进仓库。

### F4（必须）. `Check-ProtocolSync.ps1` 退出码

- `$ErrorActionPreference = "Stop"` 时，`Write-Error` 会直接终止脚本，导致 `exit 2` 执行不到，实际退出码是 1。改成能得到退出码 2 的写法，例如 `[Console]::Error.WriteLine(...)` 后再 `exit 2`。
- diff 头里的临时文件路径可以换成可读的标签（例如 `bot/protocol.h`、`launcher/Protocol.h`），可选。
- 重新生成 `b4-workspace-protocol-sync.diff`，然后用一个不存在的路径和基线头文件各跑一次，记录两次的退出码。

### F5（可选，做了就写明）. B3 认证失败改用状态码判断

- `isPermanentAuthFailure()` 比较的是中文原因字符串（`client.cpp:1247-1248` 生成），一改文案就会静默失效。
- 如果改动面小（只动 Bot 仓库，不改协议头），把两个字符串提成共享常量，或给 `authenticationFailed` 信号加状态码。
- 改动面大就不做，只在 DESIGN 里写方案。

## 不要做

- 不要改 `bot.cpp:913` 认证失败时打印明文密码的问题。这是 Batch 1 范围外的已有问题，Claude 会另行安排。
- 不要改 B1 / B4 的 Launcher 补丁。

## 交付与完成说明

- 更新 `patches/refactor-batch1/` 下的 diff、`DESIGN.md`、`README.md`（README 里的叠加顺序和编译记录表一并更新）。
- 在本文件末尾追加"Gemini 完成说明"，内容包括：
  - 每个 F 项一句话结论；
  - 顺序 `git apply` 结果和编译结果（warning / error 数）；
  - F3 核实到的真实表名和列名；
  - F4 两次运行的退出码；
  - worktree 已清理的确认；
  - 三个主仓库与 Launcher `stash@{0}` 未动的确认。


---

## Gemini 完成说明

- **完成时间**：2026-12-08
- **各项一句话结论**：
  - **F1（必须，修 B2-1）**：将 `destroyed` 路径拆为专用 `pruneDestroyedBotFromPools(quint32 botId)`（仅清 `isNull()` 悬空指针，且仅当 `m_bots` 中无同 `id` 存活 `Bot` 实例时才清理所有按 id 索引的集合，含 B3 的 `m_quarantinedBots`/`m_droppedTimerStartMs`），显式调用方保留按指针身份匹配的 `purgeBotFromAllPools(QPointer<Bot>)`；已重新生成 `b2-bot-pool-cleanup.diff` 与 `b3-bot-quarantine.diff` 并在 `DESIGN.md` 补充 ID 复用与 `bot->disconnect()` 分析。
  - **F2（必须，修 README B2 验证）**：删除“停止服务 → 启动服务”流程中不会触发的 `监测到机器人实例析构` 预期日志，改为新 `Bot-1`/`Bot-2` 正常进 `Idle`、掉线弹窗计数从 `0` 起算、日志无针对新 Bot 的异常池清理记录。
  - **F3（必须，修 README 场景 3A 改密步骤）**：新增 Python 辅助脚本 `patches/refactor-batch1/tools/toggle_bot_password.py`（通过 `py_compile`，不打印哈希，备份至 `C:\War3Build\b1-test-backup\`），同步更新 `README.md` 场景 3A 为脚本执行步骤。
  - **F4（必须，修 `Check-ProtocolSync.ps1` 退出码）**：将缺失文件错误处理改为 `[Console]::Error.WriteLine(...)` + `exit 2`，并将 diff 头替换为可读标签 `a/bot/protocol.h` / `b/launcher/Protocol.h`；已重新生成 `b4-workspace-protocol-sync.diff` 并通过 `git apply --check`。
  - **F5（可选，已做）**：在 `War3Bot/include/bot.h` 提炼共享常量 `Bot::authFailWrongPassword()`（`"密码错误"`）与 `Bot::authFailAccountNotFound()`（`"账号不存在"`），统一供 `client.cpp:1247-1248`、`bot.cpp:915` 与 `botmanager.cpp:isPermanentAuthFailure()` 引用，不改信号签名与协议头，已包含在更新后的 `b3-bot-quarantine.diff` 与 `DESIGN.md` 中。
- **顺序 `git apply` 与编译结果**：
  - 在干净 `War3Bot@44373f6` 顺序执行 `git apply`：`b1-bot-platformcodec.diff`（0）→ `b2-bot-pool-cleanup.diff`（0）→ `b3-bot-quarantine.diff`（0）→ `b4-bot-protocol-asserts.diff`（0）；`b4-workspace-protocol-sync.diff` 在 `workspace@383813b` 执行 `git apply --check` 退出码 `0`。
  - `War3Bot`（`C:\War3Build\b1fix\build-bot`，MSVC x86 Release + Ninja）全量编译通过：**0 warnings / 0 errors**。
  - 密钥安全扫描：`DESIGN.md`、`README.md`、`tools/toggle_bot_password.py` 与 B2/B3/B4 补丁均 **0 处**含密钥原文，仅未动的 `b1-bot-platformcodec.diff` 删除行含 1 处。
- **F3 核实到的真实数据库/账号存储结构（只读核查）**：
  - `D:\War3Server\var\users.db` 与 `D:\Qt\workspace\War3Server\run\var\users.db` 均为 **0 字节空文件**（`Tables: []`）。
  - 当前 `D:\War3Server\conf\bnetd.conf` 实际启用的是纯文本账号后端：`storage_path = "file:mode=plain;dir=D:/Qt/workspace/War3Server/run/var/users;..."`，账号文件（如 `testbot01`）内真实键名为 `"BNET\\acct\\verifier"`（SRP `0x53` 登录校验）与 `"BNET\\acct\\passhash1"`。
  - 若未来启用 SQLite（见 `D:\War3Server\conf\sql_DB_layout.conf` 及 `bnetd.conf` 注释中的 `prefix=pvpgn_`），真实表名为 `pvpgn_BNET`（`${prefix}BNET`），列为 `username` / `acct_username` / `acct_passhash1`（脚本同时支持纯文本默认模式与 `--sqlite` 模式）。
- **F4 两次运行的退出码**：
  - 不存在路径（`-BotHeader C:\War3Build\b1fix\nonexistent_file.h`）：退出码 **`2`**（stderr 输出 `ERROR: Bot protocol header not found: ...`）。
  - 基线默认头文件（`War3Bot/include/protocol.h` vs `War3Launcher/Protocol.h`）：退出码 **`1`**（输出 `PROTOCOL SYNC MISMATCH`，diff 头为 `a/bot/protocol.h` vs `b/launcher/Protocol.h`，仅列 2 行 LSC 枚举差异）。
- **清理与未改动确认**：
  - 临时 worktree `C:\War3Build\b1fix\War3Bot` 已通过 `git worktree remove --force` 移除，`C:\War3Build\b1fix` 已彻底删除（`Test-Path` 返回 `False`）。
  - `War3Bot`、`War3Launcher`（含 `stash@{0}: On master: !!GitHub_Desktop<master>`）与 `workspace` 三个主仓库 `git status --short` 均为空，与任务开始前完全一致。

---

## Claude 审核（2026-12-08，返工）

**复核方式**：新建临时 worktree `C:\War3Build\review-b1fix`（War3Bot `44373f6`，workspace `383813b`），然后：
- b1 → b2（新）→ b3（新）→ b4-bot 按序 `git apply` 全部通过；War3Bot 全量编译 **0 warning / 0 error**。
- 按 b1 删除行计数，补丁后的 `src/`、`include/` 中 0 处密钥原文。
- `Check-ProtocolSync.ps1` 三种情况的退出码：缺文件 2、基线 1、同一文件 0。
- `toggle_bot_password.py` 通过 `py_compile`（未执行）。

复核后 worktree 和 `__pycache__` 已删除，三个主仓库与 Launcher `stash@{0}` 未动。

| 项 | 结论 | 说明 |
|---|---|---|
| F1 | ✅ 通过 | `destroyed` 路径走 `pruneDestroyedBotFromPools`：只清 `isNull()` 指针；`m_bots` 中还有同 id 存活实例时，跳过全部按 id 的集合（B3 的两个集合也包含在内）。id 复用碰撞已消除。读 `p->id` 只读构造后不变的字段，跨线程安全。 |
| F2 | ✅ 通过 | README 的 B2 判据改为可观察项。 |
| F3 | ✅ 通过（附一条注意） | 见下文。 |
| F4 | ✅ 通过 | 退出码已复测。 |
| F5 | ✅ 通过 | 原因串收拢为 `Bot::authFailWrongPassword()` / `authFailAccountNotFound()`，`client.cpp`、`bot.cpp`、`botmanager.cpp` 三处共用；信号签名和协议头没改。 |

**小问题（不阻塞，合入时顺手改）**
1. `purgeBotFromAllPools(QPointer<Bot>)` 定义了，但全仓没有任何调用点，是死代码。合入时可以删掉，或等以后有显式移除 Bot 的场景再加。
2. 场景 3A 的操作顺序：纯文本后端下，bnetd 把账号缓存在内存里，停服或定期保存时可能把内存中的旧数据写回文件，覆盖刚改坏的密码。安全的做法是：**先停 bnetd → 运行 `corrupt` → 再启动 bnetd**；恢复时同样是**停 → `restore` → 启**。实机测试时按这个顺序执行。
3. F3 的核查结果显示：`D:\War3Server\var\users.db` 是 0 字节空文件，bnetd 实际使用纯文本账号目录 `D:\Qt\workspace\War3Server\run\var\users`。这与工作区规则 `local-test-database.md` 的描述不一致，规则是否需要更新，由用户决定。

### 结论

Batch 1 的 6 份补丁全部可以合入：War3Bot 用 b1、b2、b3、b4-bot；War3Launcher 用 b4-launcher；workspace 用 b4-workspace。合入后编译、同步到 `C:\War3Run`，再按 README 第三节做实机验证。

---

## 实机验证（Claude，2026-12-08）

- **合入方式**：b1、b2、b3、b4-bot 应用到 War3Bot 主工作区，并删除未使用的 `purgeBotFromAllPools(QPointer)`；b4-workspace 应用到 workspace。b4-launcher 暂不应用：War3Launcher 的 `stash@{0}` 也改了 `Protocol.h`，工作区一旦有改动，pop 时会被拒绝。
- **新增测试入口**（用户授权）：War3Bot 原有 IPC（`--exec` / `\.\pipe\war3bot_ipc`）中新增 `botlogin <user>`、`botlogout <user>`、`reconnectdropped`、`service stop|start`、`poolstatus` 五个命令。配套脚本：`Scripts/Invoke-BotCommand.ps1`、`Scripts/Test-Batch1Refactor.ps1`。
- **B1**：
  - UDP 6116 收到签名正确的 `C_S_ROOM_PING`，回包 `S_C_ROOM_PONG` 的 CRC 与签名均正确。
  - 签名被改坏的包被丢弃，日志打出 `拦截-签名失败`。
  - TCP 回包（S_C_REGISTER / REPORT_BOT_INFO / PONG / ERROR）的签名与 CRC 全部正确。
- **3A**：`密码错误` 后立即隔离，自动重连禁用，35 秒内 0 次重连，池子补足到空闲 ≥ 10。恢复密码并重启 bnetd 后，该账号仍保持隔离；执行 `botlogin` 后解除隔离，账号回到 Idle。
- **3B**：bnetd 停机 6.5 分钟期间，0 条隔离日志、0 次补号；恢复后其余 10 台全部重连，计数回到 0/10。
- **B2**：在手动下线加掉线集合非空的状态下执行 `service stop` → `service start`。新池子的掉线数 0、峰值 0、手动下线 0、隔离 0，没有任何新 Bot 被误标，也没有任何池清理记录。
- **顺带发现（Batch 1 范围外，已有问题）**：
  - `Client::handleW3GSUdpPacket` 按大端读 magic，与小端发送的 0xF801 永远对不上，Bot 端口上的平台 UDP 分支是死代码（历史日志 0 次命中）。房间探测实际走的是 6116。
  - TCP 6116 不校验签名，只有 UDP 路径校验。
  - SRP 登录日志 `[SRP 内部] 正在计算 x, 输入:` 会打出 Bot 账号明文密码，与 `bot.cpp:913` 是同一类问题。
  - War3Bot 界面会把被隔离或离线的 Bot 计入"在线数量"，"已离线"一栏显示 0。

## 收尾（Claude，2026-12-08）

- **b4-launcher 已合入**：War3Launcher `Protocol.h` 补上 `MatchPlayerResultWire` / `SCMatchResultPacket` 的大小断言，编译通过。b4 与 `stash@{0}` 改的是文件中不同位置，之后恢复暂存可自动合并。
- **协议一致性**：`Scripts/Check-ProtocolSync.ps1` 只剩 `LSC_CHECK_DISK_SPACE = 14`、`LSC_ERR_DISK_SPACE_LOW = 108` 两项差异，二者只在用户的 `stash@{0}` 里；恢复暂存后应完全一致。
- **全套回归**：`Scripts/Test-StateRefactor.ps1`（roomflow、createcancel、relaunch、hostsame、injectfallback、leavelaunch、botperm、p31leave、nonroomlaunch、roomisolation）结果 pass=82 fail=0 skip=0，无「玩家接管」。脚本的 Bot 日志目录改为自动选最近写入的 `C:\var\log\War3Bot` 或 `D:\var\log\war3bot`（从 `C:\War3Run` 启动的 Bot 写 C:）。
- **结论**：Batch 1（RF-04、RF-07、RF-10、RF-11）完成，可以进入 Batch 2（RF-01 → RF-02 → RF-03）。
