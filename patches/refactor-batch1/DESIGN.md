# Batch 1 重构设计说明（DESIGN）

- **任务来源**：`D:\Qt\workspace\War3Analysis\tasks\gemini-refactor-batch1.md`
- **基线提交**：
  - `War3Bot`：`main@44373f6`
  - `War3Launcher`：`master@45f6a9a`
  - `workspace`：`main@383813b`
- **本批范围**：按顺序执行 **B1 (RF-07) → B2 (RF-10) → B3 (RF-11) → B4 (RF-04 缩小版)**。

---

## B1. RF-07：删除 `client.cpp` 内联签名密钥，抽离 Bot 侧唯一封包/验签实现 `PlatformCodec`

### 1. 现状链路
- **封包 3 处重复**：
  - `War3Bot/src/netmanager.cpp:759-792`（`NetManager::sendUdpPacket`）：填充 `PacketHeader` → 复制 payload → 在 `checksum=0, signature=0` 下计算 `calculateStandardCRC16(buffer)` 写入 `header->checksum` → 计算 `SHA256(buffer + getAppSecret())` 取前 16 字节写入 `header->signature`。
  - `War3Bot/src/netmanager.cpp:860-902`（`NetManager::sendTcpPacket`）：完全相同的构包逻辑。
  - `War3Bot/src/client.cpp:3264-3299`（`Client::createPlatformPacket`）：完全相同的构包逻辑，但第 3293 行内联了一份与 `NetManager::getAppSecret()`（`netmanager.cpp:4101`）相同的密钥字面量，未复用 `NetManager::getAppSecret()`。
- **验签/校验 2 处**：
  - `War3Bot/src/netmanager.cpp:1025-1069`（`NetManager::handleIncomingDatagram`）：保存 `receivedChecksum` 与 `receivedSignature` → 同时清零 `signature` 与 `checksum` → 计算 `SHA256(data + getAppSecret())` 比对前 16 字节 → 恢复 `signature` 后计算 `calculateStandardCRC16(data)` 比对 `receivedChecksum`。
  - `War3Bot/src/client.cpp:3368-3376`（`Client::handlePlatformTcpPacket`）：清零 `checksum` 后校验 `calculateStandardCRC16(data)`。

### 2. 方案与选型理由
- 新增独立无状态模块 `War3Bot/include/platformcodec.h` 与 `War3Bot/src/platformcodec.cpp`（命名空间 `PlatformCodec`）：
  - `buildPacket(type, payload, payloadLen, sessionId, seq, secret)`：供 `NetManager::sendUdpPacket`、`NetManager::sendTcpPacket` 与 `Client::createPlatformPacket` 唯一复用。
  - `verifyPacket(data, secret, outDetail)`：供 `NetManager::handleIncomingDatagram` 复用，完整保留原有“先验签名再恢复签名验 CRC16”的客户端上行顺序，并通过 `VerifyDetail` 返回日志所需的摘要/CRC 数值，原有错误日志文案不变。
  - `verifyChecksum(data, outRecv, outCalc)`：供 `Client::handlePlatformTcpPacket` 复用。
- **为什么放独立文件而不是放进 `NetManager` 成员函数**：
  1. `War3Bot/CMakeLists.txt:42-43` 使用 `GLOB_RECURSE` 自动收录 `include/*.h` 与 `src/*.cpp`，无需改动构建文件；
  2. `Client` 运行在 Bot 工作线程、`NetManager` 运行在主线程，独立的纯函数命名空间天然不含任何可变成员状态，避免把 `NetManager` 的大头文件或状态语义耦合进编解码层。
- **线程安全性说明**：
  - `PlatformCodec::buildPacket` / `verifyPacket` / `verifyChecksum` 均为无状态纯函数，仅使用栈对象与只读输入参数，可安全在主线程与任意 Bot 工作线程并发调用。
  - `Client::createPlatformPacket` 改为调用 `NetManager::instance()->getAppSecret()`：`NetManager::instance()` 为 C++11 函数内局部静态变量（Meyers 单例，在主线程启动阶段即已初始化，构造线程安全），且 `getAppSecret()` 为 `const` 方法、仅返回字符串字面量构造的 `QByteArray` 值拷贝，不访问任何成员变量，可安全跨线程调用；同时不触碰 `netmanager.cpp:4101`，避免密钥出现在多余 diff 中。

### 3. 字节一致性证明
- 在临时独立测试程序 `C:\War3Build\b1\test_b1_bytes.cpp` 中，直接链接本次构建产出的 `platformcodec.cpp.obj` 与 `calculate.cpp.obj` + `Qt5Core.lib`，使用合成测试密钥（非生产密钥）对 4 组固定用例逐字节比对旧实现与 `PlatformCodec` 输出（只输出 `MATCH/MISMATCH` 与长度，不输出包内容）：
  - `Case1(empty)`（`S_C_PONG`，空负载）：`MATCH len=36`
  - `Case2(SCMessagePacket)`（78 字节负载）：`MATCH len=114`
  - `Case3(SCRoomPongPacket)`（`sessionId=0`，模拟 `Client::createPlatformPacket`）：`MATCH len=142`
  - `Case4(verifyPacket+verifyChecksum)`（正常包 / 篡改签名 / 篡改 CRC / 仅 CRC）：`MATCH len=140`
- 4/4 用例 100% 字节一致。

### 4. 后续与 Launcher 对齐说明
- `War3Launcher/managers/NetworkManager.cpp:1566-1663` 本批不动。后续在建立共享协议目录（见 RF-04）时，可将 `PlatformCodec` 下沉为双仓共享编解码头，并以显式参数区分上行/下行签名顺序（当前服务端下行先 CRC 后签名、客户端上行先签名后 CRC），保证线上兼容。

---

## B2. RF-10：Bot 池集合清理与 `BotState` 迁移核查

### 1. 现状链路与漏洞
- `BotManager::cleanup()`（`botmanager.cpp:556-592`）清空了 `m_initializingBotIds`、`m_bots`、`m_idleBots`、`m_busyBots`、`m_commandInfos`、`m_lastHostTime`、`m_activeLaunchGames` 和会话表，但**漏清**：
  - `m_droppedBotIds`、`m_droppedBotPeak`、`m_manualOfflineBotIds`、`m_recentDisconnectTimestamps`、`m_lastMassDisconnectAlertTime`、`m_registrationQueue`、`m_isMassRegistering`。
  - `initializeBots()`（`botmanager.cpp:210-213`）在 `cleanup()` 后将 `m_globalBotIdCounter` 重置为 `1`；运行期在 `war3bot.cpp:701`（停服）和 `war3bot.cpp:836, 1159`（启服）可重复触发，导致新 Bot 的 `id = 1, 2...` 直接撞上残留的 `m_droppedBotIds` / `m_manualOfflineBotIds`。
- `BotManager::onBotDestroyed()`（`botmanager.cpp:2746-2754`）仅清除 `m_bots` 里的空 `QPointer`，漏清 `m_idleBots`、`m_busyBots`、`m_initializingBotIds`、`m_droppedBotIds`、`m_manualOfflineBotIds`；且 `setupBotConnections` 连接 `Bot::destroyed` 时未捕获 `botId`（触发时 `QPointer` 已置空）。
- `BotManager::onBotStateChanged()`（`botmanager.cpp:2759`）在 `!checkBotClient(bot, "StateChanged")` 早退时未清理空指针或断开态残留。
- `BotManager::setManualOffline()`（`botmanager.cpp:468`）从 `m_droppedBotIds` 移除后未发 `massDisconnectRecovered`，导致掉线弹窗数字不同步。

### 2. 方案（含 B2-1 返工：防 ID 复用误伤）
1. **为什么 `destroyed` 路径不能直接按 `botId` 清理**：
   - `BotManager::initializeBots()` 先调用 `cleanup()` 对旧 `Bot` 执行 `deleteLater()`，紧接着将 `m_globalBotIdCounter` 重置为 `1` 并立即创建新的 `Bot-1, Bot-2...`（Bot ID 会复用）。
   - 如果旧 `Bot` 在新 `Bot-1` 创建之后才析构并触发 `destroyed` 回调，按 `botId == 1` 清理会把**同号的新存活 `Bot-1`** 从 `m_bots`/`m_idleBots`/`m_busyBots` 及所有按 id 索引的集合中误删。
   - **现状为什么没暴露**：`cleanup()` 在 `deleteLater()` 之前调用了无参 `bot->disconnect()`，按 Qt 约定这会断开该对象的全部信号（包括 `QObject::destroyed`），因此经 `cleanup()` 销毁的旧 Bot 不会触发 `onBotDestroyed`。但这只是巧合掩盖的潜伏缺陷，任何未先调用 `disconnect()` 的销毁路径都会触发。
2. **双入口安全拆分**：
   - **`pruneDestroyedBotFromPools(quint32 botId, const QString &reason)`（`destroyed` / 空指针路径专用）**：
     - 对 `m_bots`、`m_idleBots`、`m_busyBots` **只清除 `p.isNull()` 的悬空指针**，绝不按 `p->id == botId` 匹配存活指针；
     - 在清理 `m_initializingBotIds`、`m_manualOfflineBotIds`、`m_droppedBotIds`（以及 B3 新增的 `m_quarantinedBots`、`m_droppedTimerStartMs`）之前，先扫描 `m_bots`：**仅当池中已没有任何同 `botId` 的存活 `Bot` 实例时**才按 `botId` 删除集合条目；若发现新存活实例则打日志跳过；
     - **选型理由（对比捕获原始 `Bot*` 地址）**：`destroyed` 触发时 `QPointer<Bot>` 已置空，而原始堆地址在 `delete` 后可能立即被 `new Bot` 复用（ABA 问题）；以 `m_bots` 中是否存在同 `id` 存活 `QPointer` 为判据不受地址复用影响，逻辑简单且零额外字段。
   - **`purgeBotFromAllPools(QPointer<Bot> targetBot, const QString &reason)`（显式调用方专用）**：
     - 面向明确持有目标实例的显式调用方，按**指针身份**（`p == targetBot`）从 `QVector` 剔除，再同样校验 `m_bots` 中无其他同 `id` 存活实例后才清 id 集合。`destroyed` 路径不走此入口。
3. `setupBotConnections()`（`botmanager.cpp:689`）连接 `Bot::destroyed` 时按值捕获 `botId` 并调用 `onBotDestroyed(botId)` → `pruneDestroyedBotFromPools(botId, "destroyed")`。
4. `cleanup()` 补全清理上述全部状态集合与计数器。
5. `setManualOffline()` 从 `m_droppedBotIds` 移除时同步发射 `massDisconnectRecovered`。
6. `onBotStateChanged()` 早退前对空 `bot` 调用 `pruneDestroyedBotFromPools(0, ...)`，对无 `client` 且 `Disconnected` 的 `bot` 清理出池集合。

### 3. `cleanup()` + `initializeBots()` 关联容器完整盘点
| 容器 / 字段 | 键类型 | 是否属于池状态 | 处置结论 |
|---|---|---|---|
| `m_bots`, `m_idleBots`, `m_busyBots`, `m_initializingBotIds` | `QPointer<Bot>` / `botId` | 是 | 原已清 |
| `m_droppedBotIds`, `m_droppedBotPeak`, `m_manualOfflineBotIds`, `m_recentDisconnectTimestamps`, `m_lastMassDisconnectAlertTime` | `botId` / 时间戳 | 是 | **本批补清** |
| `m_quarantinedBots`, `m_droppedTimerStartMs`（B3 新增） | `botId` | 是 | **B3 一并补清** |
| `m_registrationQueue`, `m_isMassRegistering` | 账号对 / bool | 是（注册态） | **本批补清** |
| `m_commandInfos`, `m_lastHostTime`, `m_activeLaunchGames` | `QString` | 是（会话/指令） | 原已清 |
| `m_sessions`, `m_sessionByUser`, `m_roomNameToBot` | `QString` | 是（房间映射） | 原由 `clearAllSessions()` 清 |
| `m_threadIds`, `m_workerThreads` | `QThread*` | 否（常驻工作线程池） | 不应清理，整个进程复用 |
| `NetManager::m_reportBotInfos` | `QString`（房名/账号） | 否（属 `NetManager`） | 停服时由 `NetManager::stopServer()` 独立清理 |

### 4. 专项核查结论（按任务要求先查清楚）
- **`BotState::Loading`**：全局搜索整个 `War3Bot` 源码，仅在 `bot.cpp:1883` 的 `botStateToString` 中出现 1 次，**全仓没有任何地方设置 `BotState::Loading`**。因此不改共享枚举，也不动 `onBotStateChanged()` 的忙态分支。
- **`Bot::setState()` 开头的 `if (!client) return;`（`bot.cpp:1846`）**：
  - `git log -L 1844,1856:src/bot.cpp` 查明：commit `117a3a2` 在 `setState()` 末尾加入 `emit requestReportBotInfo(..., client->listenAddr(), client->listenPort(), ..., client->isLocal())`；紧接着 commit `b5bb37e` 加上 `if (!client) return;` 以防止 `client == nullptr` 时空指针解引用。
  - 当前 `client` 可能为空时的 `setState` 调用路径：
    1. `Bot::setupPendingTask()`（`bot.cpp:197`），由 `BotManager::addBotAndCreateGame()`（`botmanager.cpp:1004`）在 `setupClient` 之前调用；
    2. `Bot::resetGame()`（`bot.cpp:146, 151, 155`），若在 `setupClient` 完成前被清理触发；
    3. `Bot::afterEnteredChat()`（`bot.cpp:940`）的防御分支 `if (!client) { setState(BotState::Authenticated); return; }`。
  - **本批保留 `if (!client) return;` 不改的理由**：若去掉它，`addBotAndCreateGame()` 会在 `setupClient` 前把 `bot->state` 置为 `Creating`；一旦首次连接失败触发 `reconnectToHost()`（`bot.cpp:739` 检查 `state == BotState::Disconnected`），可能改变未连上前的重连行为。且 `onBotStateChanged()` 第 2759 行本就要求 `checkBotClient` 通过才入池。故本批只记录根因分析，待 Batch 2 引入 `BotMirror` 时一并重构。

---

## B3. RF-11：永久失败的掉线 Bot 隔离与风暴保护

### 1. 现状链路
- 掉线记账：`onBotStateChanged()`（`2764-2768`）与 `onBotSocketError()`（`3325-3329`）对“原在线且非手动下线”的 Bot 调用 `noteBotDropped(bot->id)` 加入 `m_droppedBotIds`。
- 认证失败：`Client::handleBNETTcpPacket`（`client.cpp:1246-1252`）解析 `SID_AUTH_ACCOUNTLOGONPROOF`（`0x54`）状态码并 emit `authenticationFailed(userName, passWord, reason)`；`Bot::afterAuthenticationFailed`（`bot.cpp:909-920`）置 `Unregistered` 或 `Disconnected` 后停止重连，但 `BotManager::onBotAuthenticationFailed`（`botmanager.cpp:2956-2975`）**只移除了 `m_initializingBotIds`，未移除 `m_droppedBotIds`**。
- 持续重连失败：`Bot::reconnectToHost()`（`bot.cpp:719-764`）无次数上限（最大退避 30s），被服务端持续踢出的单台 Bot 会永久留在 `m_droppedBotIds`，永久占据 `ensureIdleBotCapacity()` 的 `reconnectingCount`。

### 2. 认证失败原因归类与共享常量（核查 `client.cpp:1246-1252` + F5）
- 为避免 `isPermanentAuthFailure()` 硬编码中文文案在未来改文案时静默失效，在 `War3Bot/include/bot.h` 中提炼共享常量 `Bot::authFailWrongPassword()`（`"密码错误"`）与 `Bot::authFailAccountNotFound()`（`"账号不存在"`），`client.cpp:1247-1248`、`bot.cpp:915` 与 `botmanager.cpp:isPermanentAuthFailure()` 三处统一引用（不改信号签名，不改协议头）。

| 原因常量 / 来源 | 协议状态码 | 归类 | 处理策略 |
|---|---|---|---|
| `Bot::authFailWrongPassword()`（`"密码错误"`） | `SID_AUTH_ACCOUNTLOGONPROOF` `0x02` | **永久失败** | 立即隔离（移出 `m_droppedBotIds`，禁自动重连，更新弹窗并补池） |
| `Bot::authFailAccountNotFound()`（`"账号不存在"`） | `SID_AUTH_ACCOUNTLOGONPROOF` `0x0D` | **永久失败** | 立即隔离（同上） |
| `"未知错误"` | `SID_AUTH_ACCOUNTLOGONPROOF` 其他非 `0/0x0E` | **非立即永久** | 可能是临时服务端异常或封禁，不立即隔离；若在其它 Bot 在线时持续 5 分钟恢复不了，由超时隔离兜底 |
| 连接拒绝 / 断开 / 超时 | `socketError` / `disconnected`（不发 `authenticationFailed`） | **临时故障** | 绝不判为永久认证失败；受风暴保护 |

### 3. 方案设计（严格主线程单源，不跨线程读 `bot->state`）
1. **隔离集合**：`BotManager` 新增主线程独占的 `QHash<quint32, QuarantinedBotInfo> m_quarantinedBots`（记录原因与时间戳）和 `QHash<quint32, qint64> m_droppedTimerStartMs`。
2. **隔离动作 `quarantineBot(botId, reason)`**：
   - 写入 `m_quarantinedBots`，从 `m_initializingBotIds`、`m_droppedBotIds`、`m_droppedTimerStartMs`、`m_idleBots`、`m_busyBots` 全面移出；
   - 通过新增信号 `setAutoReconnectEnabled(targetBot, false)`（`Qt::QueuedConnection`）通知工作线程 `Bot` 置 `m_autoReconnectDisabled = true`，停止 30s 无限重试；
   - 若从 `m_droppedBotIds` 移除，立即发射 `massDisconnectRecovered(remaining, m_droppedBotPeak)`（归零时清 `m_droppedBotPeak`），弹窗数字与“立即重连掉线的 N 台”按钮自动排除该 Bot；
   - 调用 `ensureIdleBotCapacity()` 立即从 JSON 账号池补入替代 Bot。
3. **持续重连失败超时（5 分钟 = `300,000 ms`）与风暴保护**：
   - **选 5 分钟的理由**：`Bot::reconnectToHost()` 最大退避间隔为 `30s`，5 分钟足以覆盖 ≥10 轮完整退避重连，避免网络抖动误杀，同时能在单号卡死时及时补池。
   - **风暴保护（`checkDroppedBotTimeouts()`，挂载于每秒一次的 `onBotPeriodicCheck()`）**：
     - 仅读主线程自身维护的 `m_idleBots` 与 `m_busyBots`（严守 §13.2 约定，不读 `bot->state`）：
     - `hasOnlineBot = !m_idleBots.isEmpty() || !m_busyBots.isEmpty()`。
     - 当 `hasOnlineBot == false`（例如 `bnetd` 整体宕机，全部 Bot 掉线）时，**不隔离任何 Bot，并清空 `m_droppedTimerStartMs`**。即使 `bnetd` 宕机 6 分钟或数小时，也不会误隔离。
     - 当 `bnetd` 恢复、至少 1 台 Bot 重新上线（`hasOnlineBot == true`）后，才开始为仍留在 `m_droppedBotIds` 中的 Bot 记录计时起点；满 5 分钟仍未恢复者才调用 `quarantineBot()`。
     - 处于“账号让位”（`NetManager::getPlayerInfoByUserName` 命中在线真人玩家）的 Bot 暂停计时，不被误隔离。
4. **解除隔离与停止重连策略**：
   - 被隔离的 Bot **停止自动重连**（避免无效刷 `bnetd` 认证失败日志）。
   - 当管理员修复密码后在界面点击手动登录（`War3Bot::connectBot` → `BotManager::setManualOffline(botId, false)`）时，自动调用 `clearBotQuarantine(botId)` 移出 `m_quarantinedBots` 并发送 `setAutoReconnectEnabled(bot, true)`；`Bot::onBotLogin()` 也会清零 `m_autoReconnectDisabled` 与 `m_reconnectAttempts`。若该 Bot 后续成功进入 `Idle`，`onBotStateChanged()` 也会防御性清理 `m_quarantinedBots`。
5. **与 `reconnectingDroppedBotCount()`、`reconnectDroppedBots()` 及 `destroyed` 路径一致性**：
   - `reconnectingDroppedBotCount()` 与 `reconnectDroppedBots()` 均保持主线程集合判定并增加 `m_quarantinedBots.contains(botId)` 防御跳过，隔离 Bot 既不计入在途容量、也不计入弹窗数量 N、也不被“立即重连”按钮触发。
   - `m_quarantinedBots` 与 `m_droppedTimerStartMs` 在 `pruneDestroyedBotFromPools` / `purgeBotFromAllPools` 中同样受 `m_bots` 无同 id 存活实例校验保护，不会因旧 Bot 晚析构误清同号新 Bot 的隔离或计时状态。

---

## B4. RF-04（缩小版）：协议一致性校验脚本 + 补齐 `static_assert`

### 1. `static_assert` 核对结果
- 在 `#pragma pack(push, 1)` 约束下：
  - `MatchPlayerResultWire`：`32 + 40 + 8 + 2 + 2 + 2 + 1 + 1 + 2 + 2 + 2 + 2 + 2 + 1 + 1 + 1 + 1 = 102` 字节；
  - `SCMatchResultPacket`：`4 + 1 + 2 + 1 + 10 * 102 = 1028` 字节。
- 在 `War3Bot/include/protocol.h` 与 `War3Launcher/Protocol.h` 末尾 `static_assert` 区追加完全相同的两行，均经 MSVC x86 实编通过：
  ```cpp
  static_assert(sizeof(MatchPlayerResultWire) == 102, "MatchPlayerResultWire wire size changed");
  static_assert(sizeof(SCMatchResultPacket) == 1028, "SCMatchResultPacket wire size changed");
  ```
- **与用户 `stash@{0}` 无冲突证明**：只读查看 `git -C D:\Qt\workspace\War3Launcher diff stash@{0}^1 stash@{0} -- Protocol.h` 确认，用户 `stash@{0}` 仅修改第 227–240 行（`LSC_CHECK_DISK_SPACE = 14`、`LSC_ERR_DISK_SPACE_LOW = 108`），与本次追加的第 555–557 行相距超过 300 行，无任何行段重叠，后续恢复 stash 不会产生合并冲突。

### 2. `Scripts/Check-ProtocolSync.ps1`
- 支持 `-BotHeader` 与 `-LauncherHeader` 参数（默认指向 `D:\Qt\workspace\War3Bot\include\protocol.h` 与 `D:\Qt\workspace\War3Launcher\Protocol.h`）。
- 文件缺失时使用 `[Console]::Error.WriteLine(...)` 输出错误到 stderr 并精确以退出码 `2` 结束（避免 `$ErrorActionPreference = "Stop"` 下 `Write-Error` 提前以退出码 `1` 终止）。
- 统一将 CRLF/CR 归一化为 LF 后逐字比对：一致输出 `PROTOCOL SYNC OK` 并退出 `0`；不一致输出 `PROTOCOL SYNC MISMATCH`、打印可读标签（`bot/protocol.h` vs `launcher/Protocol.h`）的 `git -c core.autocrlf=false diff --no-index -U2`（无 git 时回退逐行对比）并以退出码 `1` 退出。

### 3. 是否挂入 CMake `PRE_BUILD` 的方案与利弊评估（本批不挂）
- **方案**：在两仓 `CMakeLists.txt` 中增加 `add_custom_target(CheckProtocolSync ...)`（仅当兄弟仓库路径存在时执行 `powershell -File ../Scripts/Check-ProtocolSync.ps1`）并让主目标 `add_dependencies`。
- **利**：开发者改了一端 `protocol.h` 忘同步另一端时，编译期立即失败，零漏网。
- **弊**：
  1. **强耦合目录布局**：若未来任一仓库在独立 CI 容器或不同相对路径下构建，脚本路径不存在需加容错跳过；
  2. **阻塞开发期局部改动**：像当前用户正在开发磁盘空间检查（只改了 `War3Bot` 或只暂存在 `War3Launcher`）时，挂死 `PRE_BUILD` 会阻断单仓快速试编。
- **建议**：优先集成到发布/同步脚本 `Scripts/Sync-War3Run.ps1`（默认警告或加 `-StrictProtocolCheck` 阻断）以及 PR/CI 门禁，而非强制阻断本地单仓增量编译；待未来两仓迁至共享协议头后再自然消除双份同步问题。
