# Batch 1 重构补丁集（README）

本目录交付 Batch 1 的全部 6 份统一 git 格式（`-p1`）补丁与设计说明 [DESIGN.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch1/DESIGN.md)。

---

## 一、补丁清单与叠加顺序

| 序号 | 补丁文件 | 目标仓库 | 基线提交 | 内容摘要 |
|---:|---|---|---|---|
| 1 | `b1-bot-platformcodec.diff` | `D:\Qt\workspace\War3Bot` | `main@44373f6` | 删除 `src/client.cpp` 内联密钥，抽离无状态 `PlatformCodec`（`include/platformcodec.h`、`src/platformcodec.cpp`），统一 `NetManager` 与 `Client` 封包/验签/CRC 校验 |
| 2 | `b2-bot-pool-cleanup.diff` | `D:\Qt\workspace\War3Bot` | 叠在 #1 之上 | 新增 `pruneDestroyedBotFromPools(botId)`（`destroyed` 路径仅清 `isNull()` 且校验 `m_bots` 无同 id 存活实例后再清 id 集合）与显式入口 `purgeBotFromAllPools(QPointer<Bot>)`；补齐 `cleanup()` 漏清的全部掉线/手动下线/风暴计时集合；`setManualOffline()` 同步发 `massDisconnectRecovered` |
| 3 | `b3-bot-quarantine.diff` | `D:\Qt\workspace\War3Bot` | 叠在 #2 之上 | 新增隔离集合 `m_quarantinedBots`、共享认证失败常量（`Bot::authFailWrongPassword()`/`authFailAccountNotFound()`）、永久认证失败立即隔离、5 分钟持续重连失败超时隔离（含全服断网风暴保护）、`Bot::setAutoReconnectEnabled` 停重连与手动登录解除隔离 |
| 4 | `b4-bot-protocol-asserts.diff` | `D:\Qt\workspace\War3Bot` | 叠在 #3 之上 | `include/protocol.h` 末尾补齐 `MatchPlayerResultWire`（102 字节）与 `SCMatchResultPacket`（1028 字节）`static_assert` |
| 5 | `b4-launcher-protocol-asserts.diff` | `D:\Qt\workspace\War3Launcher` | `master@45f6a9a` | `Protocol.h` 末尾补齐完全相同的两条 `static_assert`（与用户 `stash@{0}` 仅改第 227–240 行无任何冲突） |
| 6 | `b4-workspace-protocol-sync.diff` | `D:\Qt\workspace` | `main@383813b` | 新增 `Scripts/Check-ProtocolSync.ps1`（退出码 `0`=一致、`1`=不一致、`2`=文件缺失，diff 头使用 `bot/protocol.h` 与 `launcher/Protocol.h`） |

> 顺序应用验证：已在干净基线上依次执行 `git apply` 验证全部 6 份补丁（退出码均为 `0`）。

---

## 二、Worktree 编译记录（MSVC x86 Release + Ninja）

- **临时 Worktree 路径**（任务结束前已通过 `git worktree remove` 彻底清理）：
  - `C:\War3Build\b1\War3Bot` → 构建目录 `C:\War3Build\b1\build-bot`
  - `C:\War3Build\b1\War3Launcher` → 构建目录 `C:\War3Build\b1\build-launcher`
- **环境与配置命令**：
  ```bat
  call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86
  cmake -S C:\War3Build\b1\War3Bot      -B C:\War3Build\b1\build-bot      -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLED_AI_CONTROL=OFF
  cmake -S C:\War3Build\b1\War3Launcher -B C:\War3Build\b1\build-launcher -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLED_AI_CONTROL=OFF
  ```
- **逐步叠加编译结果**：

| 阶段 | 仓库 | 编译命令 | MSVC Warning | MSVC Error | 结果 |
|---|---|---|---:|---:|---|
| B1 | `War3Bot` | `cmake --build C:\War3Build\b1\build-bot --parallel` | 0 | 0 | 通过（+ 4/4 字节一致性自检 `MATCH`） |
| B1+B2 | `War3Bot` | `cmake --build C:\War3Build\b1\build-bot --parallel` | 0 | 0 | 通过 |
| B1+B2+B3 | `War3Bot` | `cmake --build C:\War3Build\b1\build-bot --parallel` | 0 | 0 | 通过 |
| B1+B2+B3+B4 | `War3Bot` | `cmake --build C:\War3Build\b1\build-bot --parallel` | 0 | 0 | 通过（`sizeof` 静态断言通过） |
| B1+B2(fix)+B3(fix)+B4 | `War3Bot` | `cmake --build C:\War3Build\b1fix\build-bot --parallel` | 0 | 0 | 通过（返工 F1/F5 后全量重编） |
| B4 | `War3Launcher` | `cmake --build C:\War3Build\b1\build-launcher --parallel` | 2（既有 `AiControlManager.cpp:3186,3208` `C4573`，本批新增 0） | 0 | 通过（`sizeof` 静态断言通过） |

---

## 三、实机验证步骤与预期日志（由 Claude 应用补丁并同步到 `C:\War3Run` 后执行）

### B1：平台封包与验签（RF-07）
1. 按序启动 `bnetd` → `War3Bot` → `War3Launcher`（`Scripts\Start-LocalServers.ps1` + `Scripts\Start-AiGame.ps1` 或常规登录）。
2. 执行登录、建房（`/host`）、另一客户端预加入（`C_S_PREJOINROOM`）、保持房间心跳（`C_S_ROOM_PING` / `S_C_ROOM_PONG`）。
3. **预期结果**：
   - 建房、预加入、心跳全部正常；
   - `D:\var\log\War3Bot` 与 `C:\War3Run\War3Launcher\logs` 中 **0 条** `签名失败`、`CRC 校验未通过` 或 `CRC16 校验失败` 告警；
   - `Scripts\Test-StateRefactor.ps1` 全套回归通过。

### B2：重新初始化 Bot 池无 ID 碰撞与残留（RF-10）
1. 启动 `bnetd` 与 `War3Bot`，等待初始 Bot 池上线（如 `Bot-1` ~ `Bot-10`）。
2. 在 `War3Bot` 界面中人为制造残留状态：
   - 对 `Bot-1` 点击“断开/下线”（写入 `m_manualOfflineBotIds`）；
   - 临时踢掉或断开 `Bot-2` 使其进入 `m_droppedBotIds`（或观察掉线计数）。
3. 在 `War3Bot` 主界面点击 **“停止服务”**（触发 `War3Bot::executeFinalStop()` → `BotManager::cleanup()`），待停服完成后再次点击 **“启动服务”**（触发 `NetManager::startServer` → `BotManager::initializeBots()`，`m_globalBotIdCounter` 重置为 `1`）。
4. **预期结果**：
   - 重启后新创建的 `Bot-1`、`Bot-2` 正常登录进入 `Idle` 空闲池，**不会被误判为手动下线或掉线**；
   - 再次触发一次断线测试时，掉线弹窗计数从 `0` 开始起算，不含停服前的历史 `m_droppedBotPeak`；
   - 日志里没有针对新 `Bot-1` / `Bot-2` 的异常池清理记录（注：`cleanup()` 在 `deleteLater()` 前已调用无参 `bot->disconnect()`，故停服重启路径不会触发旧 Bot 的 `destroyed` 回调）。

### B3：永久认证失败隔离补池 + 全服断网风暴保护（RF-11）

#### 场景 3A：单台 Bot 改错密码 → 断开重连 → 立即隔离并补池
> **账号存储核查说明**：本机 `D:\War3Server\var\users.db` 与 `D:\Qt\workspace\War3Server\run\var\users.db` 当前均为 0 字节空文件；实际生效的 `D:\War3Server\conf\bnetd.conf` 配置为纯文本存储 `storage_path = "file:mode=plain;dir=D:/Qt/workspace/War3Server/run/var/users;..."`，账号文件包含 `"BNET\\acct\\verifier"`（War3 SRP `0x53` 登录校验用）与 `"BNET\\acct\\passhash1"`。若未来切换为 SQLite（`sql_DB_layout.conf` 中 `${prefix}BNET` 即 `pvpgn_BNET`，列为 `username` / `acct_passhash1`），脚本也支持 `--sqlite`。

1. 选一台当前在线的测试 Bot 账号（假设账号名为 `testbot01`，从 `War3Bot` 列表确认实际用户名）。
2. **使用本批自带的 Python 脚本备份并改坏该账号密码**（不打印哈希，备份保存在 `C:\War3Build\b1-test-backup\`，不污染任何仓库）：
   ```powershell
   python D:\Qt\workspace\War3Analysis\patches\refactor-batch1\tools\toggle_bot_password.py corrupt testbot01
   ```
   （如果 `bnetd` 改用 SQLite，则加 `--sqlite D:\War3Server\var\users.db --table pvpgn_BNET`。）
3. 使新密码生效并触发重连：在纯文本模式下重启 `bnetd`（使内存账号缓存重新读取文件，所有 Bot 同时掉线重连：其余健康 Bot 会立即重连回 `Idle`，而 `testbot01` 会收到 `0x02 密码错误`）。
4. **预期日志与行为**：
   - `War3Bot` 日志出现：`认证失败`（原因 `密码错误`）→ `🚧 [掉线隔离] Bot-X (testbot01) 已移出掉线重连集合并隔离 | 原因: 认证失败: 密码错误`；
   - 紧接着出现：`🔒 [自动重连开关] Bot-X (testbot01) 自动重连已禁用(隔离)`（不再每 30s 刷重连日志）；
   - 紧接着 `ensureIdleBotCapacity()` 触发：`♻️ [空闲池补充] 正在创建备用机器人: <新账号>`，空闲池恢复到目标容量；
   - 掉线弹窗中的待恢复数 N 减 1（其余健康 Bot 恢复后归零），点击“立即重连掉线的 N 台”不会重连该被隔离 Bot。
5. **恢复账号密码并解除隔离**：
   ```powershell
   python D:\Qt\workspace\War3Analysis\patches\refactor-batch1\tools\toggle_bot_password.py restore testbot01
   ```
   重启 `bnetd`（或在 SQLite 模式下直接执行下一步）后，在 `War3Bot` 界面对该 Bot 点击手动登录（`connectBot`），预期日志出现 `🔓 [解除隔离] Bot-X (testbot01) 已解除隔离并恢复自动重连` 且重新上线进入 `Idle`。

#### 场景 3B：`bnetd` 整体宕机 ≥ 6 分钟不误隔离（风暴保护）
1. 正常启动 `bnetd` 与 `War3Bot`，等待所有初始 Bot 上线（`m_idleBots.size() >= 10`）。
2. 停止 `bnetd`，保持宕机 **超过 6 分钟**（大于 5 分钟的 `DROPPED_QUARANTINE_TIMEOUT_MS`）。
3. **预期日志与行为**：
   - 宕机期间日志中 **0 条** `🚧 [掉线隔离]` / `持续重连失败超时`，**不触发**额外从 JSON 账号库拉起新号；
   - 6 分钟后重新启动 `bnetd`，所有原掉线 Bot 正常自动重连并回到 `Idle`，掉线弹窗剩余数归零。

### B4：协议一致性校验脚本与 `stash@{0}` 兼容性（RF-04）
1. 应用 `b4-workspace-protocol-sync.diff` 后，在当前已提交基线上运行：
   ```powershell
   powershell -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Check-ProtocolSync.ps1
   ```
   - **当前预期输出**：打印 `PROTOCOL SYNC MISMATCH`（diff 头为 `a/bot/protocol.h` vs `b/launcher/Protocol.h`），精确列出 `War3Bot/include/protocol.h` 多出的 2 行（`LSC_CHECK_DISK_SPACE = 14`、`LSC_ERR_DISK_SPACE_LOW = 108`），退出码 **`1`**。这是预期结果（这两行位于用户 `War3Launcher` 的 `stash@{0}` 中）。
   - **缺失文件测试**：传入不存在的路径（`-BotHeader C:\nonexistent.h`）预期输出 `ERROR: Bot protocol header not found: ...` 到 stderr，退出码 **`2`**。
   - **待用户恢复并提交 `stash@{0}` 后**：再次运行默认命令，预期输出 `PROTOCOL SYNC OK`，退出码 **`0`**。
2. `stash@{0}` 无冲突说明：`stash@{0}` 仅改 `War3Launcher/Protocol.h` 第 227–240 行，本批 `b4-launcher-protocol-asserts.diff` 仅追加第 555–557 行，二者完全不重叠，恢复 stash 不会产生冲突。

### 关于 `Test-StateRefactor.ps1` 自动化场景
- B1/B2/B3 涉及 War3Bot 进程内池状态、本地 SQLite 改密与 bnetd 6 分钟停服，超出当前 `Test-StateRefactor.ps1`（依赖在线 bnetd + Launcher RC 端口）的覆盖范围，故本批不修改 `Test-StateRefactor.ps1`，现有 S1–S10 场景可直接作为 B1/B2/B3 的回归基线。
