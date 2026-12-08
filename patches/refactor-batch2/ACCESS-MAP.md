# Batch 2 主线程跨线程访问完整清单（ACCESS-MAP）
- **基线提交**：`War3Bot main@957c878`
- **扫描范围**：全部主线程源文件（`src/botmanager.cpp`、`src/war3bot.cpp`、`src/netmanager.cpp`、`src/main.cpp`、`src/matchmanager.cpp`、`src/aicontrolmanager.cpp`、`src/botlistmodel.cpp`、`src/portlistmodel.cpp`）。
- **总计命中行数**：**323 行**（`botmanager.cpp` 213、`war3bot.cpp` 63、`netmanager.cpp` 18、`main.cpp` 27、`matchmanager.cpp` 2；其余 3 个文件 0 行）。

## 分类统计
| 类别 | 处理步骤 | 行数 |
|---|---|---:|
| 写 IO / 副作用 | C1 | 11 |
| 写字段 | C2 | 9 |
| 白名单 | 保留 | 79 |
| 读可变 | C2 | 8 |
| 读可变 | C3 | 216 |

## 全量逐行清单（以 `957c878` 行号为准）
| 文件:行 | 类别 | 步骤 | 原代码片段 | 处理后形式 |
|---|---|---|---|---|
| `src/botmanager.cpp:204` | 白名单 | 保留 | `m_tempRegistrationClient->disconnectFromHost();` | m_tempRegistrationClient 创建与使用均在主线程 |
| `src/botmanager.cpp:423` | 白名单 | 保留 | `if (!bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:499` | 读可变 | C3 | `if (bot->state != BotState::Disconnected) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:500` | 读可变 | C3 | `LOG_INFO(QString("│   ├─ ⏭ Bot-%1 (%2) 当前状态 %3，无需重连").arg(botId).arg(name, Bot::botStateToSt...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:512` | 读可变 | C3 | `if (bot && bot->state == BotState::Disconnected) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:574` | 白名单 | 保留 | `m_tempRegistrationClient->disconnectFromHost();` | m_tempRegistrationClient 创建与使用均在主线程 |
| `src/botmanager.cpp:666` | 白名单 | 保留 | `bot->assignedThreadName = targetThread->objectName();` | moveToThread() 之前在主线程完成的构造期初始化 |
| `src/botmanager.cpp:670` | 白名单 | 保留 | `.arg(bot->assignedThreadName));` | moveToThread() 前一次性写入的不可变字段 |
| `src/botmanager.cpp:990` | 白名单 | 保留 | `if (!bot \|\| !bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:993` | 白名单 | 保留 | `if (bot->client->thread() == QThread::currentThread()) {` | 规则 6 要求保留既有 BlockingQueuedConnection（仅在主线程检查线程归属后投递） |
| `src/botmanager.cpp:994` | 白名单 | 保留 | `bot->client->clearMatchRoster();` | 规则 6 要求保留既有 BlockingQueuedConnection（仅在主线程检查线程归属后投递） |
| `src/botmanager.cpp:996` | 白名单 | 保留 | `QMetaObject::invokeMethod(bot->client, "clearMatchRoster", Qt::BlockingQueuedConnection);` | 规则 6 要求保留既有 BlockingQueuedConnection（仅在主线程检查线程归属后投递） |
| `src/botmanager.cpp:1023` | 白名单 | 保留 | `bot->setupPendingTask(hostName, roomName, gameMode, clientId, commandSource, isSolo, m_botDi...` | moveToThread() 之前在主线程完成的构造期初始化 |
| `src/botmanager.cpp:1035` | 白名单 | 保留 | `bot->assignedThreadName = targetThread->objectName();` | moveToThread() 之前在主线程完成的构造期初始化 |
| `src/botmanager.cpp:1343` | 白名单 | 保留 | `if (bot && bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:1345` | 白名单 | 保留 | `return bot->client;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:1353` | 白名单 | 保留 | `if (sess.role == PlayerRole::Owner && sess.bot && sess.bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:1354` | 白名单 | 保留 | `return sess.bot->client;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:1365` | 白名单 | 保留 | `Client *c = it.value() ? it.value()->client : nullptr;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:1375` | 白名单 | 保留 | `Client *c = it.value().bot ? it.value().bot->client : nullptr;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:1418` | 读可变 | C3 | `.arg(bot ? bot->gameCreateInfo.roomName : QStringLiteral("空")));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1423` | 读可变 | C3 | `.arg(lowerName, bot ? Bot::botStateToString(bot->state) : "空"));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1429` | 读可变 | C3 | `.arg(lowerName, bot ? Bot::botStateToString(bot->state) : "空"));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1450` | 读可变 | C3 | `if (bot->state == BotState::Disconnected) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1455` | 读可变 | C3 | `if (bot->state == BotState::Idle) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1456` | 读可变 | C3 | `if (!bot->gameCreateInfo.clientId.isEmpty() \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1457` | 读可变 | C3 | `!bot->gameCreateInfo.roomName.isEmpty() \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1458` | 读可变 | C3 | `!bot->gameCreateInfo.hostName.isEmpty())` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1465` | 读可变 | C3 | `if (bot->state == BotState::Creating) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1467` | 读可变 | C3 | `if (bot->pendingTask.hasTask) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1468` | 读可变 | C3 | `createStartTime = bot->pendingTask.requestTime;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1470` | 读可变 | C3 | `createStartTime = bot->gameCreateInfo.createTime;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1481` | 读可变 | C3 | `if (bot->state == BotState::Finishing && !bot->pendingTask.hasTask) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1483` | 读可变 | C2 | `if (bot->finishingStartTime > 0 && (now - bot->finishingStartTime > FINISHING_TIMEOUT_MS)) {` | 改读主线程 BotMirror 时间戳（已从 Bot 移除） |
| `src/botmanager.cpp:1499` | 读可变 | C3 | `if (!bot->hasRoom()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1504` | 读可变 | C3 | `if (bot->state == BotState::Creating && bot->pendingTask.hasTask) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1509` | 读可变 | C3 | `if (bot->gameCreateInfo.clientId.isEmpty() \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1510` | 读可变 | C3 | `bot->gameCreateInfo.hostName.isEmpty() \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1511` | 读可变 | C3 | `bot->gameCreateInfo.roomName.isEmpty())` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1517` | 读可变 | C3 | `if (bot->gameCreateInfo.roomName.compare(mappedName, Qt::CaseInsensitive) != 0) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1537` | 读可变 | C3 | `if (bot->state == BotState::Disconnected) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1538` | 读可变 | C3 | `unbindRoom(bot, 0, bot->gameCreateInfo.roomName, "cleanupGhostBots-Disconnected");` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1540` | 读可变 | C3 | `.arg(bot->id).arg(bot->botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1541` | 读可变 | C3 | `if (!bot->gameCreateInfo.clientId.isEmpty() \|\| !bot->gameCreateInfo.roomName.isEmpty()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1558` | 读可变 | C3 | `.arg(bot->id).arg(bot->botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1561` | 读可变 | C3 | `if (bot->state == BotState::Creating) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1563` | 读可变 | C3 | `if (bot->pendingTask.hasTask) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1564` | 读可变 | C3 | `notifyClientId = bot->pendingTask.clientId;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1566` | 读可变 | C3 | `notifyClientId = bot->gameCreateInfo.clientId;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1576` | 读可变 | C3 | `unbindRoom(bot, 0, bot->gameCreateInfo.roomName, "cleanupGhostBots-BusyTimeout");` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1578` | 读可变 | C3 | `.arg(bot->id).arg(bot->botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1595` | 读可变 | C3 | `.arg(bot->gameCreateInfo.roomName));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1597` | 读可变 | C3 | `unbindRoom(bot, 0, bot->gameCreateInfo.roomName, "cleanupGhostBots-IdleDirtyData");` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1599` | 读可变 | C3 | `.arg(bot->id).arg(bot->botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1640` | 读可变 | C3 | `bot ? bot->gameCreateInfo.roomName : "N/A"));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1647` | 读可变 | C3 | `bot ? bot->botStateToString(bot->state) : "N/A"));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1652` | 读可变 | C3 | `.arg(roomKey, bot->userName, bot->botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1654` | 读可变 | C3 | `QString ghostHostId = bot->gameCreateInfo.clientId;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1683` | 读可变 | C3 | `bool isInActiveRoom = (existingBot->state == BotState::Started \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1684` | 读可变 | C3 | `existingBot->state == BotState::Starting \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1685` | 读可变 | C3 | `existingBot->state == BotState::Waiting \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1686` | 读可变 | C3 | `existingBot->state == BotState::Reserved);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1690` | 读可变 | C3 | `.arg(userName).arg(existingBot->id).arg(existingBot->botStateToString(existingBot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1697` | 读可变 | C3 | `.arg(userName).arg(existingBot->id).arg(existingBot->botStateToString(existingBot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1700` | 白名单 | 保留 | `if (existingBot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:1708` | 白名单 | 保留 | `emit disconnectPlayer(existingBot->client, clientId, 0, userName, Flag_GhostSession);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:1735` | 读可变 | C3 | `.arg(roomName, Bot::botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1740` | 读可变 | C3 | `bool occupied = bot->isOccupied();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1779` | 读可变 | C3 | `bool occupied   = bot->isOccupied();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1781` | 读可变 | C3 | `bool nameSet    = !bot->gameCreateInfo.roomName.isEmpty();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1782` | 读可变 | C3 | `bool hostSet    = !bot->gameCreateInfo.hostName.isEmpty();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1787` | 读可变 | C3 | `.arg(bot->id).arg(bot->gameCreateInfo.roomName, bot->gameCreateInfo.hostName));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1818` | 读可变 | C3 | `bool occupied   = bot->isOccupied();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1849` | 读可变 | C3 | `bool occupied = bot->isOccupied();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1877` | 读可变 | C3 | `bool occupied = bot->isOccupied();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1903` | 读可变 | C3 | `bool occupied = bot->isOccupied();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1936` | 读可变 | C3 | `bool occupied = bot->isOccupied();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:1977` | 白名单 | 保留 | `emit startGame(bot->client, clientId, userName, roomName, m_isRunningDebugMode);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:1992` | 白名单 | 保留 | `emit replaceSlot(bot->client, clientId, userName);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2008` | 白名单 | 保留 | `emit designatedAction(bot->client, clientId, userName, actionId, data, dataSize);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2035` | 读可变 | C3 | `if (existingBot->state == BotState::Waiting  \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2036` | 读可变 | C3 | `existingBot->state == BotState::Reserved \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2037` | 读可变 | C3 | `existingBot->state == BotState::Starting \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2038` | 读可变 | C3 | `existingBot->state == BotState::Started)` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2044` | 白名单 | 保留 | `if (isBotActive && existingBot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2046` | 读可变 | C3 | `.arg(existingBot->id).arg(Bot::botStateToString(existingBot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2049` | 白名单 | 保留 | `emit checkPlayerInRoom(existingBot->client, clientId, userName, text, flag);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2240` | 读可变 | C3 | `QString roomName = bot->gameCreateInfo.roomName;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2303` | 白名单 | 保留 | `if (bot && bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2304` | 白名单 | 保留 | `emit alreadyInGame(bot->client, clientId, userName);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2323` | 白名单 | 保留 | `Client *client = bot->client;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2339` | 读可变 | C3 | `bool isHost = bot->isOwner(clientId, userName);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2349` | 读可变 | C3 | `if (!bot->isGameLaunched()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2395` | 读可变 | C3 | `bool isHost = bot->isOwner(clientId, userName);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2417` | 读可变 | C3 | `bool isBotInGame = bot->isGameLaunched();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2422` | 读可变 | C3 | `.arg(Bot::botStateToString(bot->state), NetManager::playerStateToString(hostState));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2435` | 白名单 | 保留 | `emit rejectUnhostWithNotice(bot->client, clientId, userName);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2440` | 读可变 | C3 | `if (bot->state == BotState::Creating \|\| hostState == PlayerState::CreatingRoom) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2463` | 白名单 | 保留 | `if (bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2464` | 读可变 | C3 | `roomMembers = bot->client->getClientIdsInRoom();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2486` | 读可变 | C3 | `if (!bot->isOwner(clientId, userName)) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2496` | 白名单 | 保留 | `emit startGame(bot->client, clientId, userName, roomName, m_isRunningDebugMode);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2501` | 白名单 | 保留 | `emit kickPlayer(bot->client, clientId, userName, text);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2516` | 白名单 | 保留 | `emit roomSlotCommand(bot->client, clientId, userName, command, text);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2520` | 读可变 | C3 | `if (!bot->isOwner(clientId, userName)) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2528` | 白名单 | 保留 | `emit queryGameTickInterval(bot->client);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2542` | 白名单 | 保留 | `emit setGameTickInterval(bot->client, static_cast<quint16>(applied));` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2559` | 读可变 | C3 | `if (bot->isGameLaunched() \|\| bot->isClosingRoom()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2560` | 读可变 | C3 | `LOG_WARNING(QString("│   └─ 🛑 [/roomset] 房间 [%1] 已进入启动/对局阶段，拒绝热更新").arg(bot->gameCreateInfo....` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2568` | 读可变 | C3 | `const QString oldRoomName = bot->gameCreateInfo.roomName;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2581` | 写字段 | C2 | `bot->gameCreateInfo.roomName = finalGameName;` | 迁入主线程独占 BotMirror（/roomset 经 updateBotRoomSettings 信号在工作线程写 Bot::gameCreateInfo） |
| `src/botmanager.cpp:2582` | 写字段 | C2 | `bot->gameCreateInfo.passWord = passWord;` | 迁入主线程独占 BotMirror（/roomset 经 updateBotRoomSettings 信号在工作线程写 Bot::gameCreateInfo） |
| `src/botmanager.cpp:2583` | 写字段 | C2 | `bot->gameCreateInfo.gameMode = displayMode;` | 迁入主线程独占 BotMirror（/roomset 经 updateBotRoomSettings 信号在工作线程写 Bot::gameCreateInfo） |
| `src/botmanager.cpp:2584` | 写字段 | C2 | `bot->gameCreateInfo.isSolo = isSolo;` | 迁入主线程独占 BotMirror（/roomset 经 updateBotRoomSettings 信号在工作线程写 Bot::gameCreateInfo） |
| `src/botmanager.cpp:2595` | 白名单 | 保留 | `emit updateRoomSettings(bot->client, finalGameName, passWord, displayMode);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2603` | 白名单 | 保留 | `if (bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2604` | 读可变 | C3 | `memberIds = bot->client->getClientIdsInRoom();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2631` | 白名单 | 保留 | `if (bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2633` | 白名单 | 保留 | `bot->client, &Client::gameListResponse, this,` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:2646` | 白名单 | 保留 | `.arg(bot->id).arg(bot->userName, bot->assignedThreadName).arg(bot->osThreadId));` | moveToThread() 前一次性写入的不可变字段 |
| `src/botmanager.cpp:2647` | 读可变 | C3 | `emit threadAssigned(bot->userName, bot->osThreadId);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2709` | 读可变 | C3 | `const QString currentRoomName = roomBot->gameCreateInfo.roomName.trimmed();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2722` | 读可变 | C3 | `const BotState botState = roomBot->state;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2744` | 读可变 | C3 | `roomBot->gameCreateInfo.currentPlayerCount != 0 \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2750` | 读可变 | C3 | `.arg(roomBot->gameCreateInfo.currentPlayerCount)` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2897` | 读可变 | C3 | `if (candidate && candidate->state == BotState::Idle &&` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:2898` | 读可变 | C3 | `candidate->client && !candidate->pendingTask.hasTask) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3081` | 读可变 | C3 | `.arg(bot->id).arg(bot->userName, Bot::botStateToString(bot->state), flags.join(',')));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3207` | 读可变 | C3 | `QString finalRoomName = roomName.isEmpty() ? (bot ? bot->gameCreateInfo.roomName : "") : roo...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3208` | 读可变 | C3 | `QString finalHostName = hostName.isEmpty() ? (bot ? bot->gameCreateInfo.hostName : "") : hos...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3243` | 读可变 | C3 | `LOG_CMD_HOST(QString("│   ├─ 📊 当前状态: %1").arg(Bot::botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3263` | 白名单 | 保留 | `QString ptrStr = QString("0x%1").arg(QString::number(reinterpret_cast<quintptr>(bot ? bot->c...` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:3341` | 读可变 | C3 | `const QString address = bot->client ? bot->client->listenAddr() : QString();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3604` | 读可变 | C3 | `.arg(bot->id).arg(bot->gameCreateInfo.roomName));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3606` | 白名单 | 保留 | `Client *targetClient = bot->client;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:3612` | 读可变 | C3 | `bot->gameCreateInfo.roomName,` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3613` | 读可变 | C3 | `bot->gameCreateInfo.hostName, false);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3615` | 读可变 | C3 | `MatchManager::instance()->onPlayerJoinedRoom(bot->gameCreateInfo.roomName, clientId);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3622` | 读可变 | C3 | `LOG_BOT_FIND(QString("│   ├─ 👑 所属房主:   %1").arg(bot->gameCreateInfo.hostName.isEmpty() ? "<空...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3623` | 读可变 | C3 | `LOG_BOT_FIND(QString("│   ├─ 🏠 房间名称:   %1").arg(bot->gameCreateInfo.roomName.isEmpty() ? "<空...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3631` | 读可变 | C3 | `MatchManager::instance()->onPlayerLeftRoom(bot->gameCreateInfo.roomName, clientId);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3679` | 读可变 | C3 | `bindOwner(bot, bot->gameCreateInfo.clientId, bot->gameCreateInfo.hostName, bot->gameCreateIn...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3680` | 读可变 | C3 | `LOG_BOT_FIND(QString("🔗 [映射房主] 房主已改变 -> 房间: %1 \| 旧房主: %2 \| 新房主: %3").arg(bot->gameCreateIn...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:3735` | 读可变 | C3 | `QString roomName = bot->gameCreateInfo.roomName.isEmpty() ? "未命名房间" : bot->gameCreateInfo.ro...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4008` | 读可变 | C3 | `QString roomName = bot->gameCreateInfo.roomName;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4013` | 读可变 | C3 | `.arg(bot->gameCreateInfo.roomName, actName, playerName)` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4113` | 读可变 | C3 | `if (busyBot && (busyBot->state == BotState::Creating \|\| busyBot->state == BotState::Reserv...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4114` | 读可变 | C3 | `if (busyBot->gameCreateInfo.clientId == clientId \|\| busyBot->pendingTask.clientId == clien...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4200` | 读可变 | C3 | `!bot->gameCreateInfo.roomName.isEmpty() &&` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4201` | 读可变 | C3 | `bot->gameCreateInfo.roomName.compare(roomName, Qt::CaseInsensitive) != 0) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4203` | 读可变 | C3 | `.arg(userName, clientId, trimmedCommand, roomName, bot->gameCreateInfo.roomName)` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4208` | 读可变 | C3 | `if (trimmedCommand == "/unhost" && (bot->state == BotState::Creating \|\| bot->state == BotS...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4209` | 读可变 | C3 | `if (!bot->isOwner(clientId, userName)) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4221` | 读可变 | C3 | `unbindRoom(bot, bot->currentRoomGeneration(), bot->gameCreateInfo.roomName, "onBotCommandRec...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4230` | 白名单 | 保留 | `Client *targetClient = bot->client;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:4312` | 白名单 | 保留 | `if (!bot \|\| !bot->client \|\| seenBots.contains(bot.data())) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:4328` | 白名单 | 保留 | `if (selected.second && selected.second->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:4332` | 白名单 | 保留 | `emit updateGameList(selected.second->client);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:4344` | 读可变 | C3 | `if (bot->state != BotState::Disconnected &&` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4345` | 读可变 | C3 | `bot->state != BotState::Connecting   &&` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4346` | 读可变 | C3 | `bot->state != BotState::Unregistered)` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4349` | 写字段 | C2 | `if (bot->lastBnetKeepAliveTime == 0) {` | 迁入主线程独占 BotMirror（/roomset 经 updateBotRoomSettings 信号在工作线程写 Bot::gameCreateInfo） |
| `src/botmanager.cpp:4351` | 写字段 | C2 | `bot->lastBnetKeepAliveTime = now + staggerDelayMs;` | 迁入主线程独占 BotMirror（/roomset 经 updateBotRoomSettings 信号在工作线程写 Bot::gameCreateInfo） |
| `src/botmanager.cpp:4359` | 读可变 | C2 | `else if (now - bot->lastBnetKeepAliveTime >= KEEP_ALIVE_INTERVAL) {` | 改读主线程 BotMirror 时间戳（已从 Bot 移除） |
| `src/botmanager.cpp:4360` | 读可变 | C2 | `quint64 elapsedMs = now - bot->lastBnetKeepAliveTime;` | 改读主线程 BotMirror 时间戳（已从 Bot 移除） |
| `src/botmanager.cpp:4361` | 写字段 | C2 | `bot->lastBnetKeepAliveTime = now;` | 迁入主线程独占 BotMirror（/roomset 经 updateBotRoomSettings 信号在工作线程写 Bot::gameCreateInfo） |
| `src/botmanager.cpp:4366` | 读可变 | C3 | `LOG_BOT_TIME(QString("│   ├─ 📊 当前状态: %1").arg(Bot::botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4371` | 白名单 | 保留 | `if (bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:4373` | 白名单 | 保留 | `emit sendBnetKeepAlive(bot->client);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/botmanager.cpp:4381` | 读可变 | C3 | `if (bot->state == BotState::Authenticated && !bot->pendingTask.hasTask) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4382` | 读可变 | C2 | `if (bot->authenticatedStartTime > 0) {` | 改读主线程 BotMirror 时间戳（已从 Bot 移除） |
| `src/botmanager.cpp:4383` | 读可变 | C2 | `quint64 elapsed = now - bot->authenticatedStartTime;` | 改读主线程 BotMirror 时间戳（已从 Bot 移除） |
| `src/botmanager.cpp:4385` | 写字段 | C2 | `bot->authenticatedStartTime = 0;` | 迁入主线程独占 BotMirror（/roomset 经 updateBotRoomSettings 信号在工作线程写 Bot::gameCreateInfo） |
| `src/botmanager.cpp:4396` | 读可变 | C3 | `else if (bot->state == BotState::Finishing && !bot->pendingTask.hasTask) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4397` | 读可变 | C2 | `if (bot->finishingStartTime > 0) {` | 改读主线程 BotMirror 时间戳（已从 Bot 移除） |
| `src/botmanager.cpp:4398` | 读可变 | C2 | `quint64 elapsed = now - bot->finishingStartTime;` | 改读主线程 BotMirror 时间戳（已从 Bot 移除） |
| `src/botmanager.cpp:4400` | 写字段 | C2 | `bot->finishingStartTime = 0;` | 迁入主线程独占 BotMirror（/roomset 经 updateBotRoomSettings 信号在工作线程写 Bot::gameCreateInfo） |
| `src/botmanager.cpp:4416` | 读可变 | C3 | `if (bot->state == BotState::Creating) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4418` | 读可变 | C3 | `if (bot->pendingTask.hasTask) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4419` | 读可变 | C3 | `startTime = bot->pendingTask.requestTime;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4421` | 读可变 | C3 | `startTime = bot->gameCreateInfo.createTime;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4429` | 读可变 | C3 | `if (bot->pendingTask.hasTask) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4430` | 读可变 | C3 | `notifyClientId = bot->pendingTask.clientId;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4432` | 读可变 | C3 | `notifyClientId = bot->gameCreateInfo.clientId;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4442` | 读可变 | C3 | `LOG_BOT_FIND(QString("🧹 [移除映射] 房间 %1 创建超时").arg(bot->gameCreateInfo.roomName));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4443` | 读可变 | C3 | `unbindRoom(bot, 0, bot->gameCreateInfo.roomName, "onBotPeriodicCheck-CreatingTimeout");` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4450` | 读可变 | C3 | `if (bot->state == BotState::Reserved && !bot->gameCreateInfo.hostJoined) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4451` | 读可变 | C3 | `quint64 diff = now - bot->gameCreateInfo.createTime;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4454` | 读可变 | C3 | `if (!bot->gameCreateInfo.clientId.isEmpty()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4455` | 读可变 | C3 | `NetManager::instance()->sendMessageToClient(bot->gameCreateInfo.clientId, S_C_ERROR,` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4459` | 读可变 | C3 | `LOG_PLAYER_STATE(QString("🚨 [进房超时] 玩家: %1 \| 客户端: %2 \| 决策: 释放房主状态为大厅").arg(bot->gameCreateI...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4460` | 读可变 | C3 | `NetManager::instance()->unlockPlayerCreating(bot->gameCreateInfo.clientId, PlayerState::Lobby);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4462` | 读可变 | C3 | `LOG_BOT_FIND(QString("🧹 [移除映射] 房主 %1 加入超时").arg(bot->gameCreateInfo.hostName));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4463` | 读可变 | C3 | `unbindRoom(bot, 0, bot->gameCreateInfo.roomName, "onBotPeriodicCheck-WaitHostTimeout");` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4513` | 读可变 | C3 | `Bot::botStateToString(bot->state),` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4514` | 读可变 | C3 | `bot->gameCreateInfo.roomName.isEmpty() ? "无" : bot->gameCreateInfo.roomName,` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4515` | 读可变 | C3 | `bot->pendingTask.hasTask ? "是" : "否"));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4537` | 读可变 | C3 | `bot ? Bot::botStateToString(bot->state) : "N/A"));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4557` | 读可变 | C3 | `.arg(sess.bot ? Bot::botStateToString(sess.bot->state) : "N/A"));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4608` | 读可变 | C3 | `current = bot->gameCreateInfo.currentPlayerCount;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4609` | 读可变 | C3 | `max     = bot->gameCreateInfo.maxPlayers;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4618` | 读可变 | C3 | `LOG_ROOM_INFO(QString("│   ├─ 🎯 命中目标: %1").arg(bot->gameCreateInfo.roomName));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4620` | 读可变 | C3 | `LOG_ROOM_INFO(QString("│   ├─ 🏠 房间状态: %1").arg(Bot::botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4631` | 读可变 | C3 | `outHost = bot->gameCreateInfo.hostName;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4632` | 读可变 | C3 | `outClientId = bot->gameCreateInfo.clientId;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4652` | 读可变 | C3 | `const bool isGameLaunched = bot->isGameLaunched();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4655` | 读可变 | C3 | `.arg(clientId, isOwner ? "房主" : "成员").arg(bot->id).arg(Bot::botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4660` | 读可变 | C3 | `.arg(bot->id).arg(Bot::botStateToString(bot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4666` | 读可变 | C3 | `const QString hostName = bot->gameCreateInfo.hostName;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4667` | 读可变 | C3 | `unbindRoom(bot, bot->currentRoomGeneration(), bot->gameCreateInfo.roomName, "onBotClientExpi...` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4668` | 读可变 | C3 | `if (bot->state == BotState::Creating \|\| bot->state == BotState::Reserved) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/botmanager.cpp:4895` | 白名单 | 保留 | `m_tempRegistrationClient->disconnectFromHost();` | m_tempRegistrationClient 创建与使用均在主线程 |
| `src/botmanager.cpp:4930` | 白名单 | 保留 | `m_tempRegistrationClient->connectToHost(m_targetServer, m_targetPort);` | m_tempRegistrationClient 创建与使用均在主线程 |
| `src/war3bot.cpp:69` | 读可变 | C3 | `QString botRamStr = bot ? bot->getRamUsageString() : "0.0 MB";` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:72` | 读可变 | C3 | `m_botListModel->updateBot(Bot::botStateToString(bot->state),` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:74` | 白名单 | 保留 | `bot->assignedThreadName,` | moveToThread() 前一次性写入的不可变字段 |
| `src/war3bot.cpp:75` | 读可变 | C3 | `bot->assignedThreadCode,` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:76` | 读可变 | C3 | `bot->client ? bot->client->getListenPort(false) : 0,` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:334` | 白名单 | 保留 | `if (bot && bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/war3bot.cpp:335` | 写 IO / 副作用 | C1 | `bot->client->getListenAddr(false);` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/war3bot.cpp:532` | 白名单 | 保留 | `if (bot && bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/war3bot.cpp:533` | 写 IO / 副作用 | C1 | `bot->client->getListenAddr(false);` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/war3bot.cpp:570` | 读可变 | C3 | `quint16 port = bot->client ? bot->client->getListenPort(false) : 0;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:571` | 读可变 | C3 | `QString botRamStr = bot->getRamUsageString();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:573` | 读可变 | C3 | `m_botListModel->updateBot(Bot::botStateToString(bot->state),` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:575` | 白名单 | 保留 | `bot->assignedThreadName,` | moveToThread() 前一次性写入的不可变字段 |
| `src/war3bot.cpp:576` | 读可变 | C3 | `bot->assignedThreadCode,` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:614` | 白名单 | 保留 | `if (bot && bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/war3bot.cpp:615` | 读可变 | C3 | `quint16 p = bot->client->getListenPort(false);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:636` | 白名单 | 保留 | `if (!bot \|\| !bot->client) continue;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/war3bot.cpp:638` | 读可变 | C3 | `quint16 p = bot->client->getListenPort(false);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:645` | 读可变 | C3 | `item.state = bot->client->isConnected() ? "已连接" : "未连接";` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:647` | 读可变 | C3 | `item.connected = bot->client->isConnected();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:903` | 读可变 | C3 | `if (targetBot->isOccupied() && targetBot->state != BotState::Disconnected) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:905` | 读可变 | C3 | `.arg(userName, targetBot->botStateToString(targetBot->state)));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:951` | 白名单 | 保留 | `if (bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/war3bot.cpp:952` | 读可变 | C3 | `quint16 port = bot->client->getListenPort(false);` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:959` | 读可变 | C3 | `bool isOnline = (bot->state != BotState::Disconnected &&` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:960` | 读可变 | C3 | `bot->state != BotState::Unregistered) \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:961` | 读可变 | C3 | `(bot->client && bot->client->isConnected());` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:967` | 读可变 | C3 | `switch (bot->state) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1089` | 白名单 | 保留 | `if (bot && bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/war3bot.cpp:1090` | 写 IO / 副作用 | C1 | `bot->client->getListenAddr(false);` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/war3bot.cpp:1126` | 白名单 | 保留 | `if (targetBot && targetBot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/war3bot.cpp:1127` | 白名单 | 保留 | `emit bm->getGameCreateInfo(targetBot->client);` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/war3bot.cpp:1335` | 读可变 | C3 | `if (!bot->gameCreateInfo.roomName.trimmed().isEmpty()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1336` | 读可变 | C3 | `selfRoom = bot->gameCreateInfo.roomName.trimmed();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1337` | 读可变 | C3 | `} else if (bot->client && !bot->client->currentRoomName().trimmed().isEmpty() &&` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1338` | 读可变 | C3 | `bot->client->currentRoomName() != QStringLiteral("DotaMatch")) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1339` | 读可变 | C3 | `selfRoom = bot->client->currentRoomName().trimmed();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1344` | 读可变 | C3 | `(bot->hasRoom() && bot->state != BotState::Creating) \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1345` | 读可变 | C3 | `bot->isClosingRoom() \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1346` | 读可变 | C3 | `bot->gameState == GAME_STATE_INROOM \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1347` | 读可变 | C3 | `bot->gameState == GAME_STATE_STARTING \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1348` | 读可变 | C3 | `bot->gameState == GAME_STATE_LOADING \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1349` | 读可变 | C3 | `bot->gameState == GAME_STATE_STARTED \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1350` | 读可变 | C3 | `(bot->client && bot->client->isLiveMatchActive())` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1359` | 读可变 | C3 | `quint16 p = bot->client ? bot->client->getListenPort(false) : bot->port;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1362` | 读可变 | C3 | `QString addr = bot->client ? bot->client->listenAddr() : QString();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1368` | 读可变 | C3 | `bool isGaming = (bot->isGameLaunched() \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1369` | 读可变 | C3 | `bot->isClosingRoom() \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1370` | 读可变 | C3 | `bot->gameState == GAME_STATE_STARTING \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1371` | 读可变 | C3 | `bot->gameState == GAME_STATE_LOADING \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1372` | 读可变 | C3 | `bot->gameState == GAME_STATE_STARTED \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1373` | 读可变 | C3 | `(bot->client && bot->client->isLiveMatchActive()));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1377` | 读可变 | C3 | `item["isLiveActive"] = (bot->client && bot->client->isLiveMatchActive());` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1383` | 读可变 | C3 | `if (bot->client && bot->client->matchStartTime() > 0) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1384` | 读可变 | C3 | `elapsedSec = (QDateTime::currentMSecsSinceEpoch() - bot->client->matchStartTime()) / 1000;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1385` | 读可变 | C3 | `} else if (bot->gameCreateInfo.createTime > 0) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1386` | 读可变 | C3 | `elapsedSec = (QDateTime::currentMSecsSinceEpoch() - bot->gameCreateInfo.createTime) / 1000;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1401` | 白名单 | 保留 | `if (bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/war3bot.cpp:1402` | 读可变 | C3 | `humanCount = bot->client->getHumanCount();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1405` | 读可变 | C3 | `const auto &players = bot->client->getPlayers();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1407` | 读可变 | C3 | `if (it.key() != bot->client->getBotPid()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1465` | 读可变 | C3 | `if (bot && bot->client && bot->client->isConnected()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/war3bot.cpp:1466` | 写 IO / 副作用 | C1 | `bot->client->onClientUpdateGameList(nullptr);` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/netmanager.cpp:1336` | 白名单 | 保留 | `clientSocket->disconnectFromHost();` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/netmanager.cpp:1678` | 读可变 | C3 | `const QString requiredPass = targetClient->getRoomPassword();` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/netmanager.cpp:1680` | 读可变 | C3 | `const bool isOwner = targetClient->isOwner(clientId)` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/netmanager.cpp:1681` | 读可变 | C3 | `\|\| targetClient->getHostName().compare(userName, Qt::CaseInsensitive) == 0;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/netmanager.cpp:1925` | 白名单 | 保留 | `if (targetBot && targetBot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/netmanager.cpp:1927` | 写 IO / 副作用 | C1 | `targetBot->client->relayPlayerMessage(` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/netmanager.cpp:1934` | 读可变 | C3 | `LOG_NET_DATA(QString("│   └─ ✅ 房间内定向中继完成 (房间: %1)").arg(targetBot->gameCreateInfo.roomName));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/netmanager.cpp:1942` | 读可变 | C3 | `if (bot && bot->client && bot->client->isConnected()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/netmanager.cpp:1943` | 写 IO / 副作用 | C1 | `bot->client->relayPlayerMessage(` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/netmanager.cpp:2155` | 白名单 | 保留 | `socket->disconnectFromHost();` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/netmanager.cpp:2233` | 白名单 | 保留 | `socket->disconnectFromHost();` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/netmanager.cpp:2242` | 白名单 | 保留 | `socket->disconnectFromHost();` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/netmanager.cpp:2258` | 白名单 | 保留 | `socket->disconnectFromHost();` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/netmanager.cpp:2265` | 白名单 | 保留 | `socket->disconnectFromHost();` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/netmanager.cpp:2280` | 白名单 | 保留 | `socket->disconnectFromHost(); // 任务完成，断开即可` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/netmanager.cpp:2289` | 白名单 | 保留 | `socket->disconnectFromHost();` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/netmanager.cpp:2326` | 白名单 | 保留 | `socket->disconnectFromHost();` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/netmanager.cpp:2416` | 白名单 | 保留 | `socket->disconnectFromHost();` | 主线程 NetManager 自有 QTcpSocket（非 Bot/Client） |
| `src/main.cpp:1044` | 白名单 | 保留 | `if (!bot \|\| !bot->client) continue;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/main.cpp:1048` | 读可变 | C3 | `if (bot->client->isConnected()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1049` | 读可变 | C3 | `LOG_WARNING(QString("⚠ 机器人 %1 已经在线 (状态: %2)，请先执行 stop 断开").arg(user).arg((int)bot->state));` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1054` | 写 IO / 副作用 | C1 | `bot->passWord = pass;` | 不再写 `bot->passWord`（保持其构造期不可变白名单），将 `effectivePass` 按值传给工作线程 `setCredentials()`（F4 返工） |
| `src/main.cpp:1063` | 写 IO / 副作用 | C1 | `bot->client->setCredentials(bot->userName, bot->passWord, Protocol_SRP_0x53);` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/main.cpp:1064` | 写 IO / 副作用 | C1 | `bot->client->connectToHost(targetServer, targetPort);` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/main.cpp:1106` | 白名单 | 保留 | `if (!bot \|\| !bot->client) continue;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/main.cpp:1111` | 读可变 | C3 | `if (isTarget && bot->state != BotState::Idle && bot->state != BotState::Disconnected) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1114` | 白名单 | 保留 | `bot->resetGame(false, "Cancel Command");` | 已在 QMetaObject::invokeMethod(bot, ..., Qt::QueuedConnection) lambda 内（工作线程执行） |
| `src/main.cpp:1142` | 白名单 | 保留 | `if (bot && bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/main.cpp:1143` | 写 IO / 副作用 | C1 | `bot->client->cancelGame();` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/main.cpp:1151` | 读可变 | C3 | `if (bot && bot->client && bot->client->isConnected()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1153` | 写 IO / 副作用 | C1 | `bot->client->cancelGame();` | 改为 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 或 emit updateGameList(bot->client)（值拷贝+QPointer） |
| `src/main.cpp:1179` | 读可变 | C3 | `if (bot->state == BotState::Disconnected) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1207` | 读可变 | C3 | `if (!bot->client \|\| !bot->client->isConnected()) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1212` | 读可变 | C3 | `if (bot->state == BotState::Idle) {` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1222` | 白名单 | 保留 | `if (!bot \|\| !bot->client \|\| !BotManager::instance()) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/main.cpp:1226` | 白名单 | 保留 | `bot->client,` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/main.cpp:1227` | 读可变 | C3 | `bot->gameCreateInfo.clientId,` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1228` | 读可变 | C3 | `bot->gameCreateInfo.hostName,` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1229` | 读可变 | C3 | `bot->gameCreateInfo.roomName,` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1405` | 读可变 | C3 | `bool isOnline = (bot->state != BotState::Disconnected &&` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1406` | 读可变 | C3 | `bot->state != BotState::Unregistered) \|\|` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1407` | 读可变 | C3 | `(bot->client && bot->client->isConnected());` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1410` | 读可变 | C3 | `stateCounts[bot->state]++;` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/main.cpp:1411` | 读可变 | C2 | `if (bot->state == BotState::Finishing && (nowMs - bot->finishingStartTime) > 180000)` | 改读主线程 BotMirror 时间戳（已从 Bot 移除） |
| `src/main.cpp:1413` | 读可变 | C3 | `if (bot->state == BotState::Creating && (nowMs - bot->gameCreateInfo.createTime) > 60000)` | 改读主线程 BotMirror（由工作线程 BotSnapshot 推送 + 主线程 PendingCommand/意图合并） |
| `src/matchmanager.cpp:448` | 白名单 | 保留 | `if (bot && bot->client) {` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |
| `src/matchmanager.cpp:462` | 白名单 | 保留 | `Client *client = bot->client;` | 仅作判空/指针比较/不透明信号目标令牌（Client* 在 setupClient 后不可变，不解引用） |

## C3 完成后复核命令与预期结果

在依次应用 `c1-bot-crossthread-io.diff`、`c2-bot-mirror-writes.diff`、`c3-bot-mirror-reads.diff` 后，执行以下 PowerShell 复核命令：

```powershell
# 1. 检查主线程文件是否残留对 Bot 可变字段的赋值（仅应剩 2 处 moveToThread 前 assignedThreadName 白名单）
Select-String -Path srcotmanager.cpp, src\war3bot.cpp, src
etmanager.cpp, src\main.cpp `
  -Pattern "\b\w*[Bb]ot\w*->\w+(?:\.\w+)*\s*=(?!=)"

# 2. 检查主线程文件是否残留对 Bot/Client 可变成员或方法的跨线程访问
Select-String -Path srcotmanager.cpp, src\war3bot.cpp, src
etmanager.cpp, src\main.cpp, src\matchmanager.cpp `
  -Pattern "\b(bot|targetBot|existingBot|roomBot|busyBot|idleBot|candidate|selected\.second|sess\.bot|targetClient)->(client->\w+|state\b|gameState\b|pendingTask\b|gameCreateInfo\b|port\b|lastBnetKeepAliveTime\b|authenticatedStartTime\b|finishingStartTime\b|isOccupied\b|hasRoom\b|isGameLaunched\b|isClosingRoom\b|isOwner\b|getRamUsageString\b|osThreadId\b|assignedThreadCode\b|getRoomPassword\b|getHostName\b|getClientIdsInRoom\b|getHumanCount\b|getPlayers\b|getBotPid\b|getListenAddr\b|getListenPort\b|isConnected\b|isLiveMatchActive\b|currentRoomName\b|matchStartTime\b|listenAddr\b|listenPort\b|relayPlayerMessage\b|onClientUpdateGameList\b|cancelGame\b|setCredentials\b)"
```

- **预期结果**：
  - 命令 1：仅剩 **2 处**白名单（`addBot` / `addBotAndCreateGame` 中 `moveToThread()` 之前的 `bot->assignedThreadName = targetThread->objectName()`）。
  - 命令 2：仅剩 **2 处**白名单（`dissolveMatchRoom` 中规则 6 要求保留的 `bot->client->thread() == QThread::currentThread()` 判别与同线程分支 `bot->client->clearMatchRoster()`）；其余跨线程读写均为 **0 处**。
