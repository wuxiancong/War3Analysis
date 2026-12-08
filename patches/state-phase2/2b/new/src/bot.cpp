#include "bot.h"
#include "logger.h"
#include "war3bot.h"
#include "botmanager.h"
#include "memorymeasurer.h"

#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <sys/syscall.h>
#include <unistd.h>
#endif

Bot::Bot(quint32 id, QString userName, QString passWord)
    :
    id(id),
    port(0),
    botPid(2),
    userName(userName),
    passWord(passWord),
    state(BotState::Disconnected),
    gameState(GameState::GAME_STATE_IDLE)
{
    LOG_APP_THREAD(QString("🤖 [Bot-%1] 实例初始化启动").arg(id));

    QString currentThreadHex = "0x" + QString::number(reinterpret_cast<quintptr>(QThread::currentThread()), 16).toUpper();
    QString affinityThreadHex = "0x" + QString::number(reinterpret_cast<quintptr>(this->thread()), 16).toUpper();

    LOG_APP_THREAD(QString("│   ├─ 🤖  机器人登录用户名: %1").arg(userName));
    LOG_APP_THREAD(QString("│   ├─ 🛠 构造函数执行线程: %1").arg(currentThreadHex));
    LOG_APP_THREAD(QString("│   ├─ 🏠 Bot 初始依附线程: %1").arg(affinityThreadHex));
    LOG_APP_THREAD("│   ├─ ℹ 提示: 此时通常在主控线程，稍后将由 BotManager 调度 moveToThread");

    // 接收
    connect(War3Bot::instance(), &War3Bot::login, this, &Bot::onBotLogin, Qt::QueuedConnection);
    connect(War3Bot::instance(), &War3Bot::resetGame, this, &Bot::onBotResetGame, Qt::QueuedConnection);

    connect(BotManager::instance(), &BotManager::unhost, this, &Bot::onBotUnhost, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::setIdle, this, &Bot::onBotSetIdle, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::resetGame, this, &Bot::onBotResetGame, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::createGame, this, &Bot::onBotCreateGame, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::setupClient, this, &Bot::onBotSetupClient, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::connectToHost, this, &Bot::onBotConnectToHost, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::resetPendingTask, this, &Bot::onBotResetPendingTask, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::resetGameCreateInfo, this, &Bot::onBotResetGameCreateInfo, Qt::QueuedConnection);

    // 发送
    connect(this, &Bot::requestReportBotInfo, NetManager::instance(), &NetManager::onNetRequestReportBotInfo, Qt::QueuedConnection);
    connect(this, &Bot::clientSetupCompleted, BotManager::instance(), &BotManager::onBotClientSetupCompleted, Qt::QueuedConnection);
}

Bot::~Bot()
{
    if (client) {
        client->disconnectFromHost();
        client->deleteLater();
    }
    emit destroyed();
}

void Bot::resetGame(bool disconnectFlag, const QString &reason, const bool isForceReset)
{
    // 利用升级后的宏，直接将 userName 传入第二个参数，由 UI 统一生成用户标签
    LOG_CMD_CANCEL(QString("[重置请求] 线程:[%1] | 机器人ID: %2 | 原因: %3")
                     .arg(assignedThreadName).arg(id).arg(reason), userName);

    m_triggerCounts.clear();

    // 1. 延迟移除检查
    if (activeOperations > 0) {
        LOG_CMD_CANCEL(QString("│   ├─ ⚠ 状态挂起: 正在执行关键操作 (操作数:%1)，已标记为延迟移除")
                         .arg(activeOperations), userName);
        pendingRemoval = true;
        pendingRemovalReason = reason;
        pendingDisconnectFlag = disconnectFlag;
        return;
    }

    // 2. 状态锁定拦截校验
    if (!disconnectFlag && !isForceReset) {
        QString lockMsg = "│   └─ 🔒 [状态锁定] 拦截清理请求 -> 原因: %1 | 状态: %2";
        if (state == BotState::Connecting) {
            LOG_CMD_CANCEL(lockMsg.arg(reason, "正在发起网络连接 (Connecting)"), userName);
            return;
        }
        else if (state == BotState::Unregistered) {
            LOG_CMD_CANCEL(lockMsg.arg(reason, "尚未完成账号注册 (Unregistered)"), userName);
            return;
        }
        else if (state == BotState::Authenticated) {
            LOG_CMD_CANCEL(lockMsg.arg(reason, "已验证但未就绪 (Authenticated)"), userName);
            return;
        }
        else if (state == BotState::Creating) {
            LOG_CMD_CANCEL(lockMsg.arg(reason, "正在执行建房指令 (Creating)"), userName);
            return;
        }
    }

    // 3. 递归拦截校验
    if (state == BotState::Finishing && !isForceReset) {
        LOG_CMD_CANCEL(QString("│   └─ 🛡 [递归拦截] 已经在清理序列中，跳过重复请求 (原因: %1)").arg(reason), userName);
        return;
    }

    finishingStartTime = QDateTime::currentMSecsSinceEpoch();
    firstResetGameTime = QDateTime::currentMSecsSinceEpoch();

    LOG_CMD_CANCEL("│   ├─ 🧹 [执行清理] 状态切至 Finishing，开始清除缓存数据...", userName);

    botPid      = 2;
    displayName = "CC.Dota.XXX";

    newClientId = "";
    newHostName = "";
    oldClientId = "";
    oldHostName = "";

    pendingRemoval = false;
    pendingRemovalReason = "None";

    activeOperations      = 0;
    lastBnetKeepAliveTime = 0;

    commandSource = CommandSource::From_Server;
    gameState = GameState::GAME_STATE_IDLE;

    gameCreateInfo = GameCreateInfo();
    emit gameCreateInfoChanged(client, gameCreateInfo);

    // 4. Client 组件重置与网络切断
    if (client) {
        client->resetGame(reason);
        if (disconnectFlag && client->isConnected()) {
            LOG_CMD_CANCEL(QString("│   ├─ 🔌 [网络动作] 正在强制切断 Client-(ID:%1) 的 BNET 链路...").arg(id), userName);
            client->disconnectFromHost();
        }
    }

    pendingTask = PendingTask();

    // 5. 最终状态判定
    QString finalStateStr;
    if (disconnectFlag) {
        finishingStartTime = 0;
        setState(BotState::Disconnected);
        finalStateStr = "已断开连接 (Disconnected)";
    } else {
        if (client && client->isConnected()) {
            finishingStartTime = QDateTime::currentMSecsSinceEpoch();
            setState(BotState::Finishing);
            finalStateStr = "就绪并进入10秒解散冷却期 (Finishing)";
        } else {
            finishingStartTime = 0;
            setState(BotState::Disconnected);
            finalStateStr = "连接失效，被迫断开 (Disconnected)";
        }
    }

    LOG_CMD_CANCEL(QString("│   └─ ✅ 重置完成: 游戏数据已完全清空 | 最终状态: %1").arg(finalStateStr), userName);
}

void Bot::setupGameInfo(const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, CommandSource commandSource, bool isSolo, const QString &passWord, quint16 generation)
{
    LOG_BOT_INFO(QString("📋 [游戏设置] Bot-%1: 正在初始化房间设置 (gen=%2)...").arg(id).arg(generation));

    gameCreateInfo.botId            = id;
    gameCreateInfo.generation       = generation;
    gameCreateInfo.isSolo           = isSolo;
    gameCreateInfo.clientId         = clientId;
    gameCreateInfo.hostName         = hostName;
    gameCreateInfo.roomName         = roomName;
    gameCreateInfo.passWord         = passWord;
    gameCreateInfo.gameMode         = gameMode;
    gameCreateInfo.commandSource    = commandSource;
    gameCreateInfo.createTime       = QDateTime::currentMSecsSinceEpoch();
    gameCreateInfo.hostJoined       = false;

    if (client) {
        auto *udpSocket = client->getUdpSocket();
        if (udpSocket) {
            gameCreateInfo.port = udpSocket->localPort();
            LOG_BOT_INFO(QString("│   ├─ 🔌 端口捕获: %1 | 备注: 来自底层 Socket").arg(gameCreateInfo.port));
        } else {
            gameCreateInfo.port = 0;
            LOG_BOT_INFO(QString("│   ├─ 🔌 端口捕获: 0 | 备注: Socket 尚未就绪"));
        }
        emit gameCreateInfoChanged(client, gameCreateInfo);
    }

    LOG_BOT_INFO(QString("│   ├─ 🏠 房间名称: %1").arg(roomName));
    LOG_BOT_INFO(QString("│   └─ 👤 视觉房主: %1 | 客户端: %2").arg(hostName, clientId));
}

void Bot::setupPendingTask(const QString &hostName, const QString &roomName, const QString &gameMode, const QString &clientId, CommandSource commandSource, bool isSolo, const QString &displayName, const QString &passWord, quint16 generation)
{
    setState(BotState::Creating);

    pendingTask.hasTask         = true;
    pendingTask.generation      = generation;
    pendingTask.isSolo          = isSolo;
    pendingTask.clientId        = clientId;
    pendingTask.hostName        = hostName;
    pendingTask.roomName        = roomName;
    pendingTask.passWord        = passWord;
    pendingTask.gameMode        = gameMode;
    pendingTask.displayName     = displayName;
    pendingTask.commandSource   = commandSource;
    pendingTask.requestTime     = QDateTime::currentMSecsSinceEpoch();

    LOG_BOT_INFO(QString("⏳ [任务挂起] Bot-%1: 正在预约异步创建任务...").arg(id));
    LOG_BOT_INFO(QString("│   ├─ 👤 预约房主: %1").arg(hostName));
    LOG_BOT_INFO(QString("│   ├─ 📝 预约房名: %1").arg(roomName));
    LOG_BOT_INFO(QString("│   ├─ 🚩 预约模式: %1").arg(gameMode));
    LOG_BOT_INFO(QString("│   └─ 📅 戳记时间: %1").arg(pendingTask.requestTime));
}

quint32 Bot::makeRoomId(quint32 botId, quint16 generation)
{
    if (generation == 0) {
        return 0;
    }
    if (botId >= 65536u) {
        LOG_WARNING(QString("⚠ [roomId溢出] botId=%1 >= 65536，roomId 退回 0 (gen=%2)").arg(botId).arg(generation));
        return 0;
    }
    return (botId << 16) | static_cast<quint32>(generation);
}

bool Bot::isConnectedToBnet(BotState s)
{
    return s != BotState::Unregistered &&
           s != BotState::Disconnected &&
           s != BotState::Connecting;
}

bool Bot::isInLobbyPhase(BotState s)
{
    return s == BotState::Creating ||
           s == BotState::Reserved ||
           s == BotState::Waiting;
}

bool Bot::hasRoom(BotState s)
{
    return isInLobbyPhase(s) || isGameLaunched(s);
}

bool Bot::isGameLaunched(BotState s)
{
    return s == BotState::Starting ||
           s == BotState::Started;
}

bool Bot::isClosingRoom(BotState s)
{
    return s == BotState::Finishing;
}

bool Bot::isOccupied() const
{
    return pendingTask.hasTask || hasRoom() || isClosingRoom();
}

bool Bot::isOwner(const QString &senderClientId, const QString &senderUserName) const
{
    bool isMatched = (!gameCreateInfo.clientId.isEmpty() && gameCreateInfo.clientId == senderClientId)
                     || (!gameCreateInfo.hostName.isEmpty() && gameCreateInfo.hostName == senderUserName);

    if (isMatched) {
        LOG_BOT_INFO(QString("🛡 [鉴权成功] 确认 ClientId: [%1] 为 Bot-%2 的合法拥有者").arg(senderClientId).arg(id));
    } else {
        if (!gameCreateInfo.clientId.isEmpty()) {
            LOG_BOT_INFO(QString("🛡 [鉴权拒绝] 身份核对不一致 (Bot-%1)").arg(id));
            LOG_BOT_INFO(QString("│   ├─ 🏠 所在房间: [%1]").arg(gameCreateInfo.roomName));
            LOG_BOT_INFO(QString("│   ├─ 👑 记录主人: %1 (ClientId: %2)").arg(gameCreateInfo.hostName, gameCreateInfo.clientId));
            LOG_BOT_INFO(QString("│   └─ 🚫 请求来源: %1").arg(senderClientId));
        } else {
            LOG_BOT_INFO(QString("🛡 [鉴权跳过] 房间当前暂无绑定的所有者 ClientId (Bot-%1)").arg(id));
        }
    }

    return isMatched;
}

bool Bot::checkBotClient(const QString &context) const
{
    if (!client) {
        if (!context.isEmpty()) {
            LOG_ERROR(QString("❌ [有效检查] %1: Bot-%2 (%3) 的客户端为空")
                          .arg(context).arg(id).arg(userName));
        }
        return false;
    }

    return true;
}

void Bot::enterCriticalOperation()
{
    activeOperations++;
}

void Bot::leaveCriticalOperation()
{
    activeOperations--;

    if (activeOperations > 0) return;
    if (pendingRemoval) {
        QString finalReason = QString("关键操作结束，履行排队指令 | 原因: %1")
                                  .arg(pendingRemovalReason.isEmpty() ? "未知" : pendingRemovalReason);

        LOG_BOT_INFO(QString("⏳ [清理履约] 机器人: %1 (ID:%2)").arg(userName).arg(id));
        LOG_BOT_INFO(QString("│   └─ 🔍 溯源原因: %1").arg(pendingRemovalReason));

        if (BotManager::instance()) {
            QMetaObject::invokeMethod(BotManager::instance(), "removeGame", Qt::QueuedConnection,
                                      Q_ARG(Bot*, this),
                                      Q_ARG(bool, pendingDisconnectFlag),
                                      Q_ARG(QString, finalReason));
        }
    }
}

void Bot::setupClient(QPointer<Bot> targetBot)
{
    LOG_BOT_LINK(QString("🏗 [代理信号] 正在为 Bot-%1 构建底层客户端...").arg(id));

#if defined(Q_OS_WIN)
    this->osThreadId = static_cast<quint32>(GetCurrentThreadId());
#elif defined(Q_OS_LINUX)
    this->osThreadId = static_cast<quint32>(syscall(SYS_gettid));
#else
    this->osThreadId = static_cast<quint32>(reinterpret_cast<quintptr>(QThread::currentThreadId()));
#endif

    assignedThreadCode = "0x" + QString::number(reinterpret_cast<quintptr>( QThread::currentThreadId()), 16).toUpper();

    if (client) {
        LOG_BOT_LINK(QString("ℹ [保护指针] Bot-%1 客户端已存在，跳过重建流程").arg(id));
        return;
    }

    client = new Client(this, this->id, this->userName, this->passWord, Protocol_SRP_0x53);

    auto relayLog = [this](const QString &sig) {
        LOG_BOT_LINK(QString("│   │  📢 [信号中转] Bot-%1: 收到底层 Client::%2 -> 转发代理信号").arg(id).arg(sig));
    };

    auto checkRelay = [this](bool success, const char* name) {
        if (!success) {
            LOG_CRITICAL(QString("❌ [物理故障] Bot-%1 中转隧道建立失败: %2").arg(id).arg(name));
        } else {
            LOG_DEBUG(QString("│   │  🆗 [信号绑定] %1").arg(name));
        }
    };

    LOG_BOT_LINK(QString("│   ├─ 📡 正在铺设信号中转隧道..."));

    // 房间信息改变
    checkRelay(connect(this, &Bot::gameCreateInfoChanged, client, [this, relayLog](){
                   incrementSignalCount("gameCreateInfoChanged");
                   relayLog("gameCreateInfoChanged");
                   client->changeGameCreateInfo(client, gameCreateInfo);
               }), "gameCreateInfoChanged");

    // --- 29 路信号中转绑定 ---

    // 1. 网络连接
    checkRelay(connect(client, &Client::connected, this, [this, relayLog](){
                   incrementSignalCount("connected");
                   relayLog("connected");
                   afterConnected();
                   emit connected();
               }), "connected");

    // 2. 网络断开
    checkRelay(connect(client, &Client::disconnected, this, [this, relayLog](){
                   incrementSignalCount("disconnected");
                   relayLog("disconnected");
                   const QString cachedClientId = gameCreateInfo.clientId;
                   const QString cachedHostName = gameCreateInfo.hostName;
                   const QString cachedRoomName = gameCreateInfo.roomName;
                   const quint16 cachedGen      = gameCreateInfo.generation;
                   // M-1：在 afterDisconnected -> resetGame 清空 Client 玩家表之前，在 Bot 线程先抓取房间全员快照
                   QStringList memberClientIds = client ? client->getClientIdsInRoom() : QStringList();
                   if (!cachedClientId.isEmpty() && !memberClientIds.contains(cachedClientId)) {
                       memberClientIds.prepend(cachedClientId);
                   }
                   memberClientIds.removeAll(QString());
                   bool needRemove = true;
                   afterDisconnected(cachedClientId, cachedHostName, cachedRoomName, needRemove);
                   emit disconnected(cachedClientId, cachedHostName, cachedRoomName, needRemove, cachedGen, memberClientIds);
               }), "disconnected");

    // 3. 认证结果
    checkRelay(connect(client, &Client::authenticated, this, [this, relayLog](){
                   incrementSignalCount("authenticated");
                   relayLog("authenticated");
                   afterAuthenticated();
                   emit authenticated();
               }), "authenticated");

    checkRelay(connect(client, &Client::authenticationFailed, this, [this, relayLog](const QString &botUserName, const QString &botPassWord, const QString &reason){
                   incrementSignalCount("authenticationFailed");
                   relayLog("authenticationFailed");
                   afterAuthenticationFailed(botUserName, botPassWord, reason);
                   emit authenticationFailed(botUserName, botPassWord, reason);
               }), "authenticationFailed");

    // 4. 端口绑定
    checkRelay(connect(client, &Client::addressAndPortChanged, this, [this, relayLog](const QString &address, const quint16 port, const bool isLoaclAddress){
                   incrementSignalCount("addressAndPortChanged");
                   relayLog("addressAndPortChanged");
                   afterAddressAndPortChanged(state, gameCreateInfo.roomName, gameCreateInfo.hostName, userName, assignedThreadName, assignedThreadCode, address, port, isLoaclAddress);
                   emit addressAndPortChanged(state, gameCreateInfo.roomName, gameCreateInfo.hostName, userName, assignedThreadName, assignedThreadCode, address, port, isLoaclAddress);
               }), "addressAndPortChanged");

    // 5. 进入聊天
    checkRelay(connect(client, &Client::enteredChat, this, [this, relayLog](){
                   incrementSignalCount("enteredChat");
                   relayLog("enteredChat");
                   afterEnteredChat();
                   emit enteredChat();
               }), "enteredChat");

    // 6. 地图加载成功
    checkRelay(connect(client, &Client::mapLoadSuccess, this, [this, relayLog](const QString &mapPath, const QString &mapName, const quint32 mapCRC){
                   incrementSignalCount("mapLoadSuccess");
                   relayLog("mapLoadSuccess");
                   afterMapLoadSuccess(mapPath, mapName, mapCRC);
                   emit mapLoadSuccess(mapPath, mapName, mapCRC);
               }), "mapLoadSuccess");

    // 7. 创建房间成功
    checkRelay(connect(client, &Client::gameCreateSuccess, this, [this, relayLog](const CommandSource commandSource, const bool isHotRefresh){
                   incrementSignalCount("gameCreateSuccess");
                   QString commandSourceString = (commandSource == From_Client) ? "Client" :  (commandSource == From_Server) ? "Server" : "Unknown";
                   QString isHotRefreshString = isHotRefresh ? "true" : "false";
                   quint16 controlPort = client->getListenPort();
                   quint32 serverMapCrc = client->getMapCRC();
                   QString clientId = gameCreateInfo.clientId;
                   QString hostName = gameCreateInfo.hostName;
                   QString roomName = gameCreateInfo.roomName;
                   QString gameMode = gameCreateInfo.gameMode;
                   const quint16 cachedGen = gameCreateInfo.generation;
                   relayLog(QString("gameCreateSuccess (CommandSource: %1 HotRefresh: %2)").arg(commandSourceString, isHotRefreshString));
                   afterGameCreateSuccess(isHotRefresh, controlPort, serverMapCrc, clientId, hostName, roomName, gameMode, commandSource);
                   emit gameCreateSuccess(isHotRefresh, controlPort, serverMapCrc, clientId, hostName, roomName, gameMode, commandSource, cachedGen);
               }), "gameCreateSuccess");

    // 8. 游戏取消
    checkRelay(connect(client, &Client::gameCancelled, this, [this, relayLog](const QStringList &clientIds){
                   incrementSignalCount("gameCancelled");
                   relayLog("gameCancelled");
                   const QString cachedClientId = gameCreateInfo.clientId;
                   const QString cachedHostName = gameCreateInfo.hostName;
                   const QString cachedRoomName = gameCreateInfo.roomName;
                   const quint16 cachedGen      = gameCreateInfo.generation;
                   afterGameCancelled(cachedClientId, cachedHostName, cachedRoomName, clientIds);
                   emit gameCancelled(cachedClientId, cachedHostName, cachedRoomName, clientIds, cachedGen);
               }), "gameCancelled");

    // 9. 游戏启动
    checkRelay(connect(client, &Client::gameStarting, this, [this, relayLog](const QStringList &clientIds){
                   incrementSignalCount("gameStarting");
                   relayLog("gameStarting");
                   const quint16 cachedGen = gameCreateInfo.generation;
                   afterGameStarting(gameCreateInfo.roomName, clientIds);
                   emit gameStarting(gameCreateInfo.roomName, clientIds, cachedGen);
               }), "gameStarting");

    // 10. 游戏开始
    checkRelay(connect(client, &Client::gameStarted, this, [this, relayLog](const QStringList &clientIds){
                   incrementSignalCount("gameStarted");
                   relayLog("gameStarted");
                   const quint16 cachedGen = gameCreateInfo.generation;
                   afterGameStarted(gameCreateInfo.roomName, clientIds);
                   emit gameStarted(gameCreateInfo.roomName, clientIds, cachedGen);
               }), "gameStarted");

    // 11. 账号创建
    checkRelay(connect(client, &Client::accountCreated, this, [this, relayLog](){
                   incrementSignalCount("accountCreated");
                   relayLog("accountCreated");
                   emit accountCreated();
               }), "accountCreated");

    // 12. 虚拟房主离开
    checkRelay(connect(client, &Client::visualHostLeft, this, [this, relayLog](){
                   incrementSignalCount("visualHostLeft");
                   relayLog("visualHostLeft");
                   const QString cachedClientId = gameCreateInfo.clientId;
                   const QString cachedHostName = gameCreateInfo.hostName;
                   const QString cachedRoomName = gameCreateInfo.roomName;
                   const quint16 cachedGen      = gameCreateInfo.generation;
                   QString newHostName = "";
                   QString newClientId = "";
                   quint8 newHostPid = 0;
                   bool needRemove = false;
                   QHash<quint8, PlayerData> players;
                   afterVisualHostLeft(players, cachedClientId, cachedHostName, cachedRoomName, newClientId, newHostName, newHostPid, needRemove);
                   emit visualHostLeft(players, cachedClientId, cachedHostName, cachedRoomName, newClientId, newHostName, newHostPid, needRemove, cachedGen);
               }), "visualHostLeft");

    // 13. Socket错误
    checkRelay(connect(client, &Client::socketError, this, [this, relayLog](const QAbstractSocket::SocketError error, const QString &errorString){
                   incrementSignalCount("socketError");
                   relayLog("socketError");
                   const QString cachedClientId = gameCreateInfo.clientId;
                   const QString cachedHostName = gameCreateInfo.hostName;
                   const QString cachedRoomName = gameCreateInfo.roomName;
                   const quint16 cachedGen      = gameCreateInfo.generation;
                   const BotState cachedState = state;
                   // M-1：在 afterSocketError -> resetGame 清空 Client 玩家表之前，在 Bot 线程先抓取房间全员快照
                   QStringList memberClientIds = client ? client->getClientIdsInRoom() : QStringList();
                   if (!cachedClientId.isEmpty() && !memberClientIds.contains(cachedClientId)) {
                       memberClientIds.prepend(cachedClientId);
                   }
                   memberClientIds.removeAll(QString());
                   QString taskOwnerClientId = pendingTask.clientId;
                   bool needRemove = false;
                   bool taskInterrupted = false;
                   afterSocketError(error, errorString, userName, cachedClientId, cachedHostName, cachedRoomName, cachedState, needRemove, taskInterrupted, taskOwnerClientId);
                   emit socketError(error, errorString, userName, cachedClientId, cachedHostName, cachedRoomName, cachedState, needRemove, taskInterrupted, taskOwnerClientId, cachedGen, memberClientIds);
               }), "socketError");

    // 14. 人数变动
    checkRelay(connect(client, &Client::playerCountChanged, this, [this, relayLog](const quint8 count){
                   incrementSignalCount("playerCountChanged");
                   relayLog("playerCountChanged");
                   afterPlayerCountChanged(count);
                   emit playerCountChanged(count);
               }), "playerCountChanged");

    // 15. 玩家加入
    checkRelay(connect(client, &Client::playerJoined, this, [this, relayLog](const QString &clientId, const QString &userName){
                   incrementSignalCount("playerJoined");
                   relayLog("playerJoined");
                   const quint16 cachedGen = gameCreateInfo.generation;
                   afterPlayerJoined(clientId, userName);
                   emit playerJoined(clientId, userName, cachedGen);
               }), "playerJoined");

    // 16. 玩家离开
    checkRelay(connect(client, &Client::playerLeft, this, [this, relayLog](const QString &clientId, const QString &userName){
                   incrementSignalCount("playerLeft");
                   relayLog("playerLeft");
                   const quint16 cachedGen = gameCreateInfo.generation;
                   afterPlayerLeft(clientId, userName);
                   emit playerLeft(clientId, userName, cachedGen);
               }), "playerLeft");

    // 17. 房主进场
    checkRelay(connect(client, &Client::hostJoinedGame, this, [this, relayLog](const QString &hostName, const qint64 joinedTime){
                   incrementSignalCount("hostJoinedGame");
                   relayLog("hostJoinedGame");
                   bool needResponse = false;
                   afterHostJoinedGame(gameCreateInfo.clientId, hostName, joinedTime, needResponse);
                   emit hostJoinedGame(gameCreateInfo.clientId, hostName, joinedTime, needResponse);
               }), "hostJoinedGame");

    // 18. 房主更迭
    checkRelay(connect(client, &Client::roomHostChanged, this, [this, relayLog](const quint8 heirPid){
                   incrementSignalCount("roomHostChanged");
                   relayLog("roomHostChanged");
                   const quint16 cachedGen = gameCreateInfo.generation;
                   bool needResponse = false;
                   quint8 botPid = 2;
                   QHash<quint8, PlayerData> players;
                   afterRoomHostChanged(players, heirPid, botPid, oldClientId, oldHostName, needResponse);
                   emit roomHostChanged(players, heirPid, botPid, oldClientId, oldHostName, needResponse, cachedGen);
               }), "roomHostChanged");

    // 19. 创建失败
    checkRelay(connect(client, &Client::gameCreateFail, this, [this, relayLog](const GameCreationStatus gameCreationstatus){
                   incrementSignalCount("gameCreateFail");
                   relayLog("gameCreateFail");
                   const QString cachedClientId = gameCreateInfo.clientId;
                   const QString cachedHostName = gameCreateInfo.hostName;
                   const QString cachedRoomName = gameCreateInfo.roomName;
                   const quint16 cachedGen      = gameCreateInfo.generation;
                   bool needRemove = false;
                   afterGameCreateFail(gameCreationstatus, lastGameCreateFailErrorCode, lastGameCreateFailReason, cachedClientId, cachedHostName, cachedRoomName, needRemove);
                   emit gameCreateFail(gameCreationstatus, lastGameCreateFailErrorCode, lastGameCreateFailReason, cachedClientId, cachedHostName, cachedRoomName, needRemove, cachedGen);
               }), "gameCreateFail");

    checkRelay(connect(client, &Client::gamePingsUpdated, this, [this, relayLog](const QHash<quint8, quint32> &inPings){
                   incrementSignalCount("gamePingsUpdated");
                   relayLog("gamePingsUpdated");
                   QSet<QString> clientIds;
                   QVariantMap outPings;
                   afterGamePingsUpdated(inPings, outPings, clientIds, gameCreateInfo.clientId);
                   emit gamePingsUpdated(inPings, outPings, clientIds, gameCreateInfo.clientId);
               }), "gamePingsUpdated");

    // 21. 游戏状态
    checkRelay(connect(client, &Client::gameStateChanged, this, [this, relayLog](const GameState gameState, const QStringList &clientIds, const QString &clientId, const QString &roomName, const QString &hostName){
                   incrementSignalCount("gameStateChanged");
                   relayLog("gameStateChanged");
                   const quint16 cachedGen = gameCreateInfo.generation;
                   GameState oldState = this->gameState;
                   afterGameStateChanged(oldState, gameState, clientIds, clientId, roomName, hostName);
                   emit gameStateChanged(oldState, gameState, clientIds, clientId, roomName, hostName, cachedGen);
               }), "gameStateChanged");

    // 22. 准备状态
    checkRelay(connect(client, &Client::readyStateChanged, this, [this, relayLog](const QVariantMap &inReadyData){
                   incrementSignalCount("readyStateChanged");
                   relayLog("readyStateChanged");
                   QVariantMap outReadyData;
                   QSet<QString> clientIds;
                   afterReadyStateChanged(inReadyData, outReadyData, clientIds);
                   emit readyStateChanged(inReadyData, outReadyData, clientIds);
               }), "readyStateChanged");

    // 23. 重入拦截
    checkRelay(connect(client, &Client::rejoinRejected, this, [this, relayLog](const QString &clientId, const quint32 remainingMs){
                   incrementSignalCount("rejoinRejected");
                   relayLog("rejoinRejected");
                   afterRejoinRejected(clientId, remainingMs);
                   emit rejoinRejected(clientId, remainingMs);
               }), "rejoinRejected");

    // 24. 替换逻辑
    checkRelay(connect(client, &Client::playerTransitioned, this, [this, relayLog](const quint8 pid, const QString &clientId, const QString &playerName){
                   incrementSignalCount("playerTransitioned");
                   relayLog("playerTransitioned");
                   afterPlayerTransitioned(pid, clientId, playerName);
                   emit playerTransitioned(pid, clientId, playerName);
               }), "playerTransitioned");

    // 25. 保护状态
    checkRelay(connect(client, &Client::protectionTimeout, this, [this, relayLog](const QHash<quint8, PlayerData> &players, const quint8 botPid){
                   incrementSignalCount("protectionTimeout");
                   relayLog("protectionTimeout");
                   afterProtectionTimeout(players, botPid);
                   emit protectionTimeout(players, botPid);
               }), "protectionTimeout");

    // 26. 加载完成
    checkRelay(connect(client, &Client::gameLoadedSelf, this, [this, relayLog](const quint8 pid, const QString &clientId, const QHash<quint8, PlayerData> &players){
                   incrementSignalCount("gameLoadedSelf");
                   relayLog("gameLoadedSelf");
                   const quint16 cachedGen = gameCreateInfo.generation;
                   bool needResponse = false;
                   afterGameLoadedSelf(pid, clientId, players, gameCreateInfo.hostName, gameCreateInfo.roomName, needResponse);
                   emit gameLoadedSelf(pid, clientId, players, gameCreateInfo.hostName, gameCreateInfo.roomName, needResponse, cachedGen);
               }), "gameLoadedSelf");

    // 27. 进入选人
    checkRelay(connect(client, &Client::startLagFinished, this, [this, relayLog](const QHash<quint8, PlayerData> &players){
                   incrementSignalCount("startLagFinished");
                   relayLog("startLagFinished");
                   afterStartLagFinished(players, userName, gameCreateInfo.roomName, gameCreateInfo.gameMode);
                   emit startLagFinished(players, userName, gameCreateInfo.roomName, gameCreateInfo.gameMode);
               }), "startLagFinished");

    // 28. 指定动作
    checkRelay(connect(client, &Client::designatedActionReceived, this, [this, relayLog](const quint8 actionId, const quint8 pid, const QString &playerName, const quint32 interval, const QString &data, const QStringList &clientIds){
                   incrementSignalCount("designatedActionReceived");
                   relayLog("designatedActionReceived");
                   emit designatedActionReceived(actionId, pid, playerName, interval, data, clientIds);
               }), "designatedActionReceived");

    // 29. 保护时间
    checkRelay(connect(client, &Client::protectionTick, this, [this, relayLog](const quint8 remaining, const QStringList &clientIds){
                   incrementSignalCount("protectionTick");
                   relayLog("protectionTick");
                   afterProtectionTick(remaining, clientIds);
                   emit protectionTick(remaining, clientIds);
               }), "protectionTick");

    // 30. 玩家白名单
    checkRelay(connect(client, &Client::launchSnapshotCaptured, this, [this, relayLog](const QString &roomName, const QHash<QString, QString> &userToClientIdMap){
                   incrementSignalCount("launchSnapshotCaptured");
                   relayLog("launchSnapshotCaptured");
                   afterLaunchSnapshotCaptured(roomName, userToClientIdMap);
                   emit launchSnapshotCaptured(roomName, userToClientIdMap);
               }), "launchSnapshotCaptured");

    // 31. 冷却时间
    checkRelay(connect(client, &Client::cooldownCheckCompleted, this, [this, relayLog](const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, quint8 flag, const bool success){
                   incrementSignalCount("cooldownCheckCompleted");
                   relayLog("cooldownCheckCompleted");
                   afterCooldownCheckCompleted(clientId, userName, roomName, command, text, flag, success);
                   emit cooldownCheckCompleted(clientId, userName, roomName, command, text, flag, success);
               }), "cooldownCheckCompleted");

    // 32. 玩家是否在房间内
    checkRelay(connect(client, &Client::playerInRoomCheckCompleted, this, [this, relayLog](const QString &clientId, const QString &userName, const QString &text, quint8 flag, bool inRoom, const QString &roomName){
                   incrementSignalCount("playerInRoomCheckCompleted");
                   relayLog("playerInRoomCheckCompleted");
                   afterPlayerInRoomCheckCompleted(clientId, userName, text, flag, inRoom, roomName);
                   emit playerInRoomCheckCompleted(clientId, userName, text, flag, inRoom, roomName);
               }), "playerInRoomCheckCompleted");

    // 33. 战网游戏列表更新
    checkRelay(connect(client, &Client::gameListUpdated, this, [this, relayLog](const QVector<GameListInfo> &gameList){
                   incrementSignalCount("gameListUpdated");
                   relayLog("gameListUpdated");
                   emit gameListUpdated(gameList);
               }), "gameListUpdated");

    if (client) {
        port = client->getListenPort(false);
        LOG_BOT_LINK(QString("│   ├─ 🔌 [端口确认] 端口 %1 已绑定到机器人").arg(port));

        // 触发地址确认
        client->getListenAddr(false);
    } else {
        LOG_WARNING("│   ├─ ⚠ [通信端点] 底层 Client 为空，无法检索端口与地址");
    }

    emit clientSetupCompleted(targetBot);
    LOG_BOT_LINK(QString("│   └─ ✅ Bot-%1 引擎构建及信号代理完成").arg(id));
}

void Bot::reconnectToHost()
{
    // 不设次数上限（bnetd 重启可能远超几十秒），按指数退避、单次最长 MAX_RECONNECT_DELAY_MS；
    // 同一时刻只挂一个重连定时器，避免多个错误信号叠出并发连接
    if (m_reconnectPending) {
        LOG_BOT_INFO(QString("└─ ⏳ [重新连接] Bot-%1 已有待执行的重连，跳过重复调度").arg(id));
        return;
    }
    ++m_reconnectAttempts;
    const int base = 500 + (id * 100);
    const int shift = qMin(m_reconnectAttempts - 1, 6);
    const int retryDelay = qMin(base * (1 << shift), MAX_RECONNECT_DELAY_MS);
    m_reconnectPending = true;

    LOG_BOT_INFO(QString("└─ 🔄 [重新连接] 链路符合自动恢复条件，第 %1 次计划于 %2 ms 后发起削峰重连尝试")
                     .arg(m_reconnectAttempts).arg(retryDelay));

    QTimer::singleShot(retryDelay, this, [this]() {
        m_reconnectPending = false;
        // 延时到达后，二次检查状态，防止延时期间状态已被外部改变
        if (state == BotState::Disconnected) {
            LOG_BOT_INFO(QString("⚡ [自动重连] 🚀 Bot-%1 (%2) 削峰延时结束，正在发起连接...").arg(id).arg(userName));

            setState(BotState::Connecting);
            if (client) {
                client->connectToHost();
            } else {
                LOG_CRITICAL(QString("❌ [自动重连] 致命错误: Bot-%1 底层 Client 消失").arg(id));
            }
        } else {
            LOG_BOT_INFO(QString("ℹ [自动重连] 拦截: Bot-%1 当前状态为 %2，非断开状态，放弃重连")
                             .arg(id).arg(botStateToString(state)));
        }
    });
}

SignalAudit Bot::getAudit(const char* signalSignature)
{
    SignalAudit signalAudit;
    signalAudit.physicalLinks = receivers(signalSignature);

    QString sig = QString::fromUtf8(signalSignature);
    QString name = sig.section('(', 0, 0);
    int i = 0;
    while (i < name.length() && name.at(i).isDigit()) i++;
    name = name.mid(i);

    signalAudit.triggerCount = m_triggerCounts.value(name, 0);
    return signalAudit;
}

quint64 Bot::calculateRamUsage(bool needLog) const
{
    // 1. 固定基准开销
    quint64 staticBytes = sizeof(Bot);

    // 2. 测算 Bot 类自身的动态字符串
    quint64 botStrBytes = 0;
    botStrBytes += MemoryMeasurer::measureHeap(userName);
    botStrBytes += MemoryMeasurer::measureHeap(passWord);
    botStrBytes += MemoryMeasurer::measureHeap(newClientId);
    botStrBytes += MemoryMeasurer::measureHeap(newHostName);
    botStrBytes += MemoryMeasurer::measureHeap(oldClientId);
    botStrBytes += MemoryMeasurer::measureHeap(oldHostName);
    botStrBytes += MemoryMeasurer::measureHeap(assignedThreadName);
    botStrBytes += MemoryMeasurer::measureHeap(assignedThreadCode);
    botStrBytes += MemoryMeasurer::measureHeap(displayName);
    botStrBytes += MemoryMeasurer::measureHeap(lastGameCreateFailReason);
    botStrBytes += MemoryMeasurer::measureHeap(pendingRemovalReason);

    // 3. 测算内部子结构体中的动态堆数据
    quint64 pendingTaskBytes = 0;
    if (pendingTask.hasTask) {
        pendingTaskBytes += MemoryMeasurer::measureHeap(pendingTask.hostName);
        pendingTaskBytes += MemoryMeasurer::measureHeap(pendingTask.clientId);
        pendingTaskBytes += MemoryMeasurer::measureHeap(pendingTask.roomName);
        pendingTaskBytes += MemoryMeasurer::measureHeap(pendingTask.passWord);
        pendingTaskBytes += MemoryMeasurer::measureHeap(pendingTask.gameMode);
        pendingTaskBytes += MemoryMeasurer::measureHeap(pendingTask.displayName);
    }

    quint64 gameInfoBytes = 0;
    gameInfoBytes += MemoryMeasurer::measureHeap(gameCreateInfo.clientId);
    gameInfoBytes += MemoryMeasurer::measureHeap(gameCreateInfo.hostName);
    gameInfoBytes += MemoryMeasurer::measureHeap(gameCreateInfo.roomName);
    gameInfoBytes += MemoryMeasurer::measureHeap(gameCreateInfo.passWord);
    gameInfoBytes += MemoryMeasurer::measureHeap(gameCreateInfo.gameMode);
    gameInfoBytes += MemoryMeasurer::measureHeap(gameCreateInfo.mapPath);
    gameInfoBytes += MemoryMeasurer::measureHeap(gameCreateInfo.mapName);

    quint64 auditMapBytes = MemoryMeasurer::measureHeap(m_triggerCounts);

    // 4. 递归累加 Client 子模块开销
    quint64 clientBytes = 0;
    if (client) {
        clientBytes = client->calculateRamUsage(needLog);
    }

    quint64 totalBytes = staticBytes + botStrBytes + pendingTaskBytes + gameInfoBytes + auditMapBytes + clientBytes;

    // 5. 按需输出树状审计日志
    if (needLog) {
        LOG_APP_MEMORY(QString("🧠 [Bot-%1 内存审计] 用户: %2 | 总占用: %3 (%4 字节)")
                           .arg(id).arg(userName, ramUsageToString(totalBytes)).arg(totalBytes));
        LOG_APP_MEMORY(QString("│   ├─ 🧱 结构基准: %1 B (sizeof 基础)")
                           .arg(staticBytes));
        LOG_APP_MEMORY(QString("│   ├─ 🔤 自身字符: %1 B (用户名/状态等)")
                           .arg(botStrBytes));
        LOG_APP_MEMORY(QString("│   ├─ 📋 挂起任务: %1 B (PendingTask)")
                           .arg(pendingTaskBytes));
        LOG_APP_MEMORY(QString("│   ├─ 🏠 房间信息: %1 B (GameCreateInfo)")
                           .arg(gameInfoBytes));
        LOG_APP_MEMORY(QString("│   ├─ 📊 审计表项: %1 B (m_triggerCounts)")
                           .arg(auditMapBytes));
        LOG_APP_MEMORY(QString("│   └─ 🔌 核心终端: %1 (Client 总负载)")
                           .arg(ramUsageToString(clientBytes)));
    }

    return totalBytes;
}

QString Bot::getRamUsageString(bool needLog) const
{
    quint64 ramUsage = calculateRamUsage(needLog);
    return ramUsageToString(ramUsage);
}

void Bot::incrementSignalCount(const QString &sigName)
{
    m_triggerCounts[sigName]++;
}

void Bot::afterConnected()
{
    m_reconnectAttempts = 0;
    setState(BotState::Connected);
}

void Bot::afterDisconnected(const QString &clientId, const QString &hostName, const QString &roomName, bool &needRemove)
{
    LOG_BOT_INFO(QString("🔍 [网络中断] Bot-%1 收到断开后续处理请求 | 客户端:%2 | 房主:%3 | 房间:%4")
                     .arg(id).arg(clientId.isEmpty() ? "空" : clientId, hostName.isEmpty() ? "空" : hostName, roomName.isEmpty() ? "空" : roomName));

    // 判断是否为过期断开信号：若底层 Client 已经重新连上，或当前本就是 Disconnected，说明是旧连接残留信号
    if ((client && client->isConnected()) || state == BotState::Disconnected)
    {
        LOG_WARNING(QString("🛡 [安全策略] 拦截过期断开信号: Bot-%1 当前状态 [%2] (connected=%3)，拒绝重复重置！")
                        .arg(id).arg(botStateToString(state)).arg(client && client->isConnected() ? "true" : "false"));
        needRemove = false;
        return;
    }

    LOG_BOT_INFO(QString("🔌 [链路断开] Bot-%1 (%2) 物理连接确认失效，历史状态: %3")
                     .arg(id).arg(userName, botStateToString(state)));

    // 非房间活跃阶段（Connecting/Connected/Authenticated/Idle/Finishing/Unregistered）的真实断线：
    // 必须将状态同步回 Disconnected，避免在线池保留已离线 Bot，但无需清理房间映射；
    // 随后按指数退避自动重连（不限次数，单次间隔上限 MAX_RECONNECT_DELAY_MS），否则在线池只会越来越小
    if (!hasRoom()) {
        needRemove = false;
        setState(BotState::Disconnected);
        reconnectToHost();
        return;
    }

    if (pendingTask.hasTask) {
        LOG_WARNING(QString("⚠ [任务中断] Bot-%1 断开时存在未决任务！目标房间: %2 | 申请人: %3 | 任务请求时间: %4")
                        .arg(id).arg(pendingTask.roomName, pendingTask.hostName, QDateTime::fromMSecsSinceEpoch(pendingTask.requestTime).toString("yyyy-MM-dd HH:mm:ss.zzz")));
    }

    resetGame(true, "Disconnected");
}

void Bot::afterAuthenticated()
{
    authenticatedStartTime = QDateTime::currentMSecsSinceEpoch();
    setState(BotState::Authenticated);
}

void Bot::afterAuthenticationFailed(const QString &botUserName, const QString &botPassWord, const QString &reason)
{
    LOG_ERROR(QString("│   ├─ 🤖  账号: %1").arg(botUserName));
    LOG_ERROR(QString("│   ├─ 🔑 密码: %1").arg(botPassWord));
    LOG_ERROR(QString("│   └─ 🚨 错误: %1").arg(reason));

    if (reason == "账号不存在") {
        setState(BotState::Unregistered);
    } else {
        setState(BotState::Disconnected);
    }
}

void Bot::afterAddressAndPortChanged(const BotState botState, const QString &roomName, const QString &hostName, const QString &username, const QString &threadName, const QString &threadCode, const QString &address, const quint16 port, const bool isLocal)
{
    LOG_NET_PORT(QString("🔌 [PortChanged] Bot-%1 (%2) | 端口已变更为: %3:%4 | 是否为本地地址: %5").arg(username).arg(id).arg(address).arg(port).arg(isLocal ? "是" : "否"));
    LOG_NET_PORT(QString("│   ├─ 📊 机器人状态: %1").arg(Bot::botStateToString(botState)));
    LOG_NET_PORT(QString("│   ├─ 🏠 绑定房间  : %1").arg(roomName.isEmpty() ? "(空)" : roomName));
    LOG_NET_PORT(QString("│   ├─ 👑 绑定房主  : %1").arg(hostName.isEmpty() ? "(空)" : hostName));
    LOG_NET_PORT(QString("│   └─ 🧵 线程上下文: %1 (%2)").arg(threadName, threadCode));

    this->port = port;
}

void Bot::afterEnteredChat()
{

    if (pendingTask.hasTask) {
        LOG_BOT_INFO(QString("│   ├─ 🎮 [任务触发] Bot-%1 立即执行挂起任务").arg(id));

        if (!client) {
            setState(BotState::Authenticated);
            return;
        }

        // 设置游戏信息（沿用预约时已分配的房间代数，不二次递增）
        setupGameInfo(pendingTask.clientId,
                      pendingTask.hostName,
                      pendingTask.roomName,
                      pendingTask.gameMode,
                      pendingTask.commandSource,
                      pendingTask.isSolo,
                      pendingTask.passWord,
                      pendingTask.generation);

        client->setBotFlag(true);
        client->setIsLaunching(false);
        client->setGameTickInterval(10);
        client->setSoloMode(pendingTask.isSolo);
        client->setGameCreator(pendingTask.hostName);
        client->setBotDisplayName(pendingTask.displayName);

        // 立即下发创建指令
        client->createGame(gameCreateInfo.roomName, gameCreateInfo.passWord, Provider_TFT_New, Game_TFT_Custom, SubType_None, Ladder_None, gameCreateInfo.commandSource);

        // 清理任务标记
        pendingTask.hasTask = false;

        // 设置机器人状态
        setState(BotState::Creating);
    } else {
        // 刚进大厅，不直接切 Idle，重置认证时间戳，等待 10 秒缓冲冷却
        authenticatedStartTime = QDateTime::currentMSecsSinceEpoch();
    }
}

void Bot::afterMapLoadSuccess(const QString &mapPath, const QString &mapName, const quint32 mapCRC)
{
    setState(BotState::Creating);

    gameCreateInfo.mapPath = mapPath;
    gameCreateInfo.mapName = mapName;
    gameCreateInfo.mapCRC  = mapCRC;

    emit gameCreateInfoChanged(client, gameCreateInfo);
}

void Bot::afterGameCreateSuccess(const bool isHotRefresh, const quint16 controlPort, const quint32 serverMapCrc, const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, const CommandSource commandSource)
{
    gameCreateInfo.commandSource = commandSource;
    gameCreateInfo.createTime    = QDateTime::currentMSecsSinceEpoch();
    gameCreateInfo.hostJoined    = isHotRefresh;
    gameCreateInfo.clientId      = clientId;
    gameCreateInfo.hostName      = hostName;
    gameCreateInfo.roomName      = roomName;
    gameCreateInfo.gameMode      = gameMode;
    gameCreateInfo.mapCRC        = serverMapCrc;

    emit gameCreateInfoChanged(client, gameCreateInfo);

    QString commandSourceString = (commandSource == From_Client) ? "Client" :  (commandSource == From_Server) ? "Server" : "Unknown";

    LOG_BOT_INFO(isHotRefresh ? "♻ [房间创建成功: 交换房主]" : "🎮 [房间创建成功: 首次创建]");
    LOG_BOT_INFO(QString("│   ├─ 👾 机器人实例: %1 (ID: %2)").arg(userName).arg(id));
    LOG_BOT_INFO(QString("│   ├─ 👤 房主名称:  %1").arg(hostName));
    LOG_BOT_INFO(QString("│   ├─ 🆔 客户端Id: %1").arg(clientId));
    LOG_BOT_INFO(QString("│   ├─ 🏠 房间名称:  %1").arg(roomName));
    LOG_BOT_INFO(QString("│   ├─ 🚩 游戏模式:  %1").arg(gameMode));
    LOG_BOT_INFO(QString("│   ├─ 💻 创建来源:  %1").arg(commandSourceString));
    LOG_BOT_INFO(QString("│   ├─ 🛡 地图校验:  0x%1").arg(QString::number(serverMapCrc, 16).toUpper()));
    LOG_BOT_INFO(QString("│   └─ ⚙ 当前状态:  %1").arg(botStateToString(state)));

    if (controlPort == 0) {
        LOG_ERROR("│   ├─ ❌ 端口错误: 获取到 0！(检查 bindToRandomPort 是否成功)");
    } else {
        LOG_BOT_INFO(QString("│   ├─ 🔌 分配端口:  %1").arg(controlPort));
    }

    newClientId = clientId;
    newHostName = hostName;
    port        = controlPort;

    setState(isHotRefresh ? BotState::Waiting : BotState::Reserved);

    LOG_APP_MEMORY(QString("🏁 -------------------- [创建游戏后] Bot-%1 内存占用情况 --------------------").arg(id));
    calculateRamUsage(true);

    if (client) {
        emit addressAndPortChanged(
            state,
            gameCreateInfo.roomName,
            gameCreateInfo.hostName,
            userName,
            assignedThreadName,
            assignedThreadCode,
            client->listenAddr(),
            client->listenPort(),
            client->isLocal()
            );
    }
}

void Bot::afterGameCancelled(const QString &clientId, const QString &hostName, const QString &roomName, const QStringList &clientIds)
{
    LOG_CMD_HOST(QString("🚫 [游戏取消] Bot-%1 收到取消信号，准备进入解散冷却期").arg(id));
    LOG_CMD_HOST(QString("│   ├─ 🏠 房间: %1").arg(roomName.isEmpty() ? "空" : roomName));
    LOG_CMD_HOST(QString("│   ├─ 👤 房主: %1").arg(hostName.isEmpty() ? "空" : hostName));
    LOG_CMD_HOST(QString("│   ├─ 🆔 房主客户端: %1").arg(clientId.isEmpty() ? "空" : clientId));
    LOG_BOT_INFO(QString("│   ├─ 🆔 全部客户端: [%1]").arg(clientIds.join(", ")));

    resetGame(false, "GameCancelled: 房间取消/最后玩家离开");
}

void Bot::afterGameStarting(const QString &roomName, const QStringList &clientIds)
{
    LOG_BOT_INFO(QString("⚔ [游戏开始] Bot-%1 (%2) 进入加载状态").arg(id).arg(userName));
    LOG_BOT_INFO(QString("│   ├─ 🏠 房间: %1").arg(roomName));
    LOG_BOT_INFO(QString("│   ├─ 🆔 全部客户端: [%1]").arg(clientIds.join(", ")));
    LOG_BOT_INFO(QString("│   └─ 👥 玩家槽位信息: %1").arg(client->getSlotInfoString()));

    setState(BotState::Starting);
}

void Bot::afterGameStarted(const QString &roomName, const QStringList &clientIds)
{
    LOG_BOT_INFO(QString("⚔ [游戏开始] Bot-%1 (%2) 进入游戏状态").arg(id).arg(userName));
    LOG_BOT_INFO(QString("│   ├─ 🏠 房间: %1").arg(roomName));
    LOG_BOT_INFO(QString("│   ├─ 🆔 全部客户端: [%1]").arg(clientIds.join(", ")));
    LOG_BOT_INFO(QString("│   └─ 👥 玩家槽位信息: %1").arg(client->getSlotInfoString()));

    gameCreateInfo.gameStartedTime = QDateTime::currentMSecsSinceEpoch();
    emit gameCreateInfoChanged(client, gameCreateInfo);

    setState(BotState::Started);
}

void Bot::afterVisualHostLeft(QHash<quint8, PlayerData> &players, const QString &clientId, const QString &hostName, const QString &roomName, QString &newClientId, QString &newHostName, quint8 &newHostPid, bool &needRemove)
{
    LOG_BOT_INFO(QString("👤 [房主离开] 房间: %1 | 原房主: %2 (ID: %3) 已断开连接")
                     .arg(roomName, hostName, clientId));

    if (state == BotState::Finishing || pendingRemoval) {
        LOG_BOT_INFO(QString("🛡 [静默拦截] Bot-%1 正在解散或已标记为待移除，中止寻找继承人").arg(id));
        return;
    }

    enterCriticalOperation();

    if (client) {
        players = client->getPlayers();
        quint8 botPid = client->getBotPid();

        bool foundSuccessor = false;
        for (auto it = players.begin(); it != players.end(); ++it) {
            if (it.key() != botPid && it.value().isVisualHost) {
                newClientId = it.value().clientId;
                newHostName = it.value().name;
                newHostPid = it.key();
                foundSuccessor = true;
                break;
            }
        }

        if (foundSuccessor) {
            LOG_BOT_INFO(QString("👑 [继承锁定] 房间: %1 | 新房主已确认: %2 (PID: %3)")
                             .arg(roomName, newHostName).arg(newHostPid));
            needRemove = false;
        } else {
            LOG_WARNING(QString("🚫 [无人继承] 房间: %1 | 提示: 找不到合法的继承人，可能需要销毁房间")
                            .arg(roomName));
            needRemove = true;
        }
    }

    leaveCriticalOperation();

    this->newClientId = newClientId;
    this->newHostName = newHostName;
    this->oldClientId = gameCreateInfo.clientId;
    this->oldHostName = gameCreateInfo.hostName;

    gameCreateInfo.clientId = newClientId;
    gameCreateInfo.hostName = newHostName;
    emit gameCreateInfoChanged(client, gameCreateInfo);
}

void Bot::afterSocketError(const QAbstractSocket::SocketError error, const QString &errorString, const QString &userName, const QString &clientId, const QString &hostName, const QString &roomName, BotState botState, bool &needRemove, bool &taskInterrupted, QString &taskOwnerClientId)
{
    // 1. 详细登记环境上下文
    LOG_BOT_INFO(QString("🔍 [网络连接] Bot-%1 发生套接字异常").arg(id));
    LOG_BOT_INFO(QString("│   ├─ 🤖 机器人账号: %1 | 房主客户端ID: %2").arg(userName, clientId.isEmpty() ? "空" : clientId));
    LOG_BOT_INFO(QString("│   ├─ 🏠 关联房间: %1 | 房间房主: %2").arg(roomName.isEmpty() ? "空" : roomName, hostName.isEmpty() ? "空" : hostName));
    LOG_BOT_INFO(QString("│   ├─ 📊 异常状态: %1 | 错误代码: %2").arg(botStateToString(botState)).arg(error));
    LOG_BOT_INFO(QString("│   └─ 🚨 错误根因: %1").arg(errorString));

    // 2. 如果本来就已经处于已断开或正在清理，绝不发起自动重连！
    if (state == BotState::Disconnected || state == BotState::Finishing) {
        LOG_BOT_INFO(QString("🛑 [重连拦截] Bot-%1 处于 %2 状态，忽略错误并不再重连")
                         .arg(id).arg(botStateToString(state)));
        needRemove = false;
        taskInterrupted = false;
        taskOwnerClientId.clear();
        return;
    }

    // 3. 只有在真正主动发起连接期间遇到网络闪断，才允许重试
    if (state == BotState::Connecting)
    {
        LOG_BOT_INFO(QString("⚠ [连接中断] 🛑 Bot-%1 在建立链路阶段遇到错误，先切回 Disconnected 再触发自动重连...").arg(id));
        needRemove = false;
        taskInterrupted = false;
        taskOwnerClientId.clear();
        setState(BotState::Disconnected);
        reconnectToHost();
        return;
    }

    // 4. 检查是否有未决的任务被此异常中断
    if (pendingTask.hasTask) {
        taskInterrupted = true;
        taskOwnerClientId = pendingTask.clientId;
        LOG_BOT_INFO(QString("│   ⚠ [任务告警] 异常中断了挂起的建房任务 (申请人: %1)").arg(taskOwnerClientId));
    } else {
        taskInterrupted = false;
        taskOwnerClientId.clear();
    }

    // 5. 未开局阶段遇到错误
    if (!isGameLaunched()) {
        if (isInLobbyPhase()) {
            // E-16：Creating/Reserved/Waiting 阶段断线必须走 resetGame 彻底回收 Client 与房间资源，
            // 并设 needRemove = true 通知 BotManager 清理会话映射与房间内玩家状态，随后按大厅重连规则重连
            LOG_BOT_INFO(QString("⚠ [房间大厅中断/E-16] 🛑 Bot-%1 在房间等待阶段 (%2) 发生连接异常，执行 resetGame 回收并重连")
                             .arg(id).arg(botStateToString(state)));
            needRemove = true;
            resetGame(false, "SocketError-LobbyPhase", true);
            if (state == BotState::Disconnected) {
                reconnectToHost();
            }
            return;
        }

        LOG_BOT_INFO(QString("⚠ [大厅中断] 🛑 Bot-%1 在大厅阶段连接断开，重置状态").arg(id));
        needRemove = false;
        // 纯大厅态（未挂房间）断线后自动重连；随后到达的 disconnected 信号会因状态已是 Disconnected 被当作过期信号忽略，
        // 所以重连必须在这里发起。
        setState(BotState::Disconnected);
        reconnectToHost();
        return;
    }

    // 6. 正常业务中断，需要移除并重置
    needRemove = true;
    resetGame(false, "SocketError", true);
}

void Bot::afterPlayerCountChanged(const quint8 count)
{
    gameCreateInfo.currentPlayerCount = count;
    emit gameCreateInfoChanged(client, gameCreateInfo);

    LOG_BOT_INFO(QString("📊 [玩家数量] 接收到 Bot-%1 的人数更新").arg(id));
    LOG_BOT_INFO(QString("│   ├─ 🏠 房间: %1").arg(gameCreateInfo.roomName));
    LOG_BOT_INFO(QString("│   └─ ✅ 结果: 真人玩家数已同步为 %1").arg(count));
}

void Bot::afterPlayerJoined(const QString &clientId, const QString &userName)
{
    LOG_CMD_JOIN(QString("🔍 [加入游戏] Bot-%1 收到玩家加入信号 | 玩家: %2 | 客户端: %3 | 机器人当前状态: %5")
                     .arg(id).arg(userName.isEmpty() ? "未知" : userName, clientId.isEmpty() ? "空" : clientId, botStateToString(state)));
}

void Bot::afterPlayerLeft(const QString &clientId, const QString &userName)
{
    LOG_CMD_LEAVE(QString("🔍 [离开游戏] Bot-%1 收到玩家离开信号 | 玩家: %2 | 客户端: %3 | 机器人当前状态: %5")
                     .arg(id).arg(userName.isEmpty() ? "未知" : userName, clientId.isEmpty() ? "空" : clientId, botStateToString(state)));
}

void Bot::afterHostJoinedGame(const QString &clientId, const QString &hostName, const quint64 joinedTime, bool &needResponse)
{
    LOG_CMD_JOIN(QString("🔍 [加入游戏] Bot-%1 收到房主加入信号 | 房主: %2 | 客户端: %3 | 携带时间戳: %4 | 机器人当前状态: %5")
                     .arg(id).arg(hostName.isEmpty() ? "未知" : hostName, clientId.isEmpty() ? "空" : clientId)
                     .arg(joinedTime).arg(botStateToString(state)));

    if (state == BotState::Reserved) {
        LOG_CMD_JOIN(QString("👤 [房主进入] 🔑 核心验证通过！Bot-%1 | 玩家 [%2] 成功占领房间 | 动作: 房间解锁成功 (State -> Waiting)")
                         .arg(id)
                         .arg(hostName));

        gameCreateInfo.hostJoindeTime = QDateTime::currentMSecsSinceEpoch();
        gameCreateInfo.hostJoined     = true;
        emit gameCreateInfoChanged(client, gameCreateInfo);

        LOG_CMD_JOIN(QString("├─ 🕒 时间戳同步: 成功记录房主加入高精度时间戳 [%1]")
                         .arg(QDateTime::fromMSecsSinceEpoch(gameCreateInfo.hostJoindeTime).toString("yyyy-MM-dd HH:mm:ss.zzz")));

        setState(BotState::Waiting);

        needResponse = true;

    } else {
        LOG_WARNING(QString("🛡 [策略拦截] 状态不匹配: Bot-%1 收到房主 [%2] 加入信号，但当前状态为 [%3]，非预期的预留阶段 | 忽略此操作")
                        .arg(id).arg(hostName, botStateToString(state)));

        needResponse = false;
    }

    LOG_CMD_JOIN(QString("└─ 🏁 [房主加入] 流程处理完毕 | 最终决策: %1")
                     .arg(needResponse ? "允许回复，触发后续发包。" : "拒绝回复，阻断后续响应。"));
}

void Bot::afterRoomHostChanged(QHash<quint8, PlayerData> &players, const quint8 heirPid, quint8 &botPid, QString &oldClientId, QString &oldHostName, bool &needResponse)
{

    if (state == BotState::Finishing || pendingRemoval) {
        LOG_BOT_INFO(QString("🛡 [静默拦截] Bot-%1 正在解散或已标记为待移除，丢弃房主交接广播").arg(id));
        needResponse = false;
        return;
    }

    if (!client) {
        needResponse = false;
        return;
    }

    botPid  = client->getBotPid();
    players = client->getPlayers();

    if (!players.contains(heirPid)) {
        needResponse = false;
        return;
    }

    if (oldClientId.isEmpty() || oldHostName.isEmpty()) {
        LOG_BOT_INFO(QString("❌ [房主交接] Bot-%1 原房主信息存在空值，跳过注销步骤").arg(id));
    }

    LOG_BOT_INFO(QString("👑 [房主权限] Bot-%1: 从 %2 转移至 %3")
                     .arg(id).arg(oldHostName.isEmpty() ? "未知" : oldHostName, newHostName));

    if (newHostName.isEmpty() || newClientId.isEmpty()) {
        LOG_BOT_INFO(QString("❌ [房主交接] Bot-%1: 新房主(PID:%2) 数据不完整 (玩家名:%3 | 客户端:%4)")
                         .arg(id).arg(heirPid).arg(newHostName, newClientId));
        needResponse = false;
        return;
    }

    needResponse = true;
    gameCreateInfo.hostJoined = true;
    emit gameCreateInfoChanged(client, gameCreateInfo);
}

void Bot::afterGameCreateFail(const GameCreationStatus gameCreationStatus, ErrorCode &errorCode, QString &reason, const QString &clientId, const QString &hostName, const QString &roomName, bool &needRemove)
{
    errorCode = ERR_UNKNOWN;
    reason = "未知错误";

    quint8 statusCode = static_cast<quint8>(gameCreationStatus);

    switch (statusCode) {
    case 0x01: // GameCreate_NameExists
        errorCode = ERR_GAME_NAME_EXISTS;
        reason = "房间名已经存在";
        break;
    case 0x02: // GameCreate_TypeUnavailable
        errorCode = ERR_MAP_NOT_SUPPORTED;
        reason = "地图类型不支持";
        break;
    case 0x03: // GameCreate_Error
        errorCode = ERR_CREATE_ERROR;
        reason = "游戏创建有错误";
        break;
    default:
        errorCode = ERR_UNKNOWN;
        reason = QString("未知错误（0x%1）").arg(statusCode, 0, 16);
        break;
    }

    lastGameCreateFailErrorCode = errorCode;
    lastGameCreateFailReason    = "None";

    LOG_ERROR(QString("❌ [创建失败] Bot-%1 (%2) | 目标房间: %3")
                  .arg(id).arg(userName, roomName.isEmpty() ? gameCreateInfo.roomName : roomName));
    LOG_BOT_INFO(QString("│   ├─ 👤 申请人: %1 (Client: %2)")
                     .arg(hostName.isEmpty() ? "未知" : hostName, clientId.isEmpty() ? gameCreateInfo.clientId : clientId));
    LOG_BOT_INFO(QString("│   └─ 📝 结果定义: [%1] -> 映射错误码: %2").arg(reason).arg(errorCode));

    resetGame(false, "CreateFail");

    needRemove = true;
}

void Bot::afterGamePingsUpdated(const QHash<quint8, quint32> &inPings, QVariantMap &outPings, QSet<QString> &clientIds, const QString &clientId)
{
    if (!client) return;

    QString summaryPings;

    for (auto it = inPings.constBegin(); it != inPings.constEnd(); ++it) {
        outPings.insert(QString::number(it.key()), it.value());
        if (!summaryPings.isEmpty()) summaryPings += ", ";
        summaryPings += QString("P%1:%2ms").arg(it.key()).arg(it.value());
    }

    if (!gameCreateInfo.clientId.isEmpty()) {
        clientIds.insert(gameCreateInfo.clientId);
    }

    const QHash<quint8, PlayerData> players = client->getPlayers();
    for (const auto &player : players) {
        if (!player.clientId.isEmpty()) {
            clientIds.insert(player.clientId);
        }
    }

    LOG_BOT_INFO(QString("📡 [延迟同步] 房间: %1").arg(gameCreateInfo.roomName));
    LOG_BOT_INFO(QString("│   ├─ 📊 实时数据: [%1]").arg(summaryPings.isEmpty() ? "空" : summaryPings));
    LOG_BOT_INFO(QString("│   ├─ 👥 接收目标: %1 个实例").arg(clientIds.size()));
    LOG_BOT_INFO(QString("│   └─ 🆔 主机客户端: %1").arg(clientId));
}

void Bot::afterGameStateChanged(const GameState &oldState, const GameState &newState, const QStringList &clientIds, const QString &clientId, const QString &roomName, const QString &hostName)
{
    gameState = newState;

    QString finalRoom = roomName.isEmpty() ? gameCreateInfo.roomName : roomName;
    QString finalHost = hostName.isEmpty() ? gameCreateInfo.hostName : hostName;

    LOG_GAME_STATE(QString("📡 [游戏状态] 房间: %1 | 房主: %2 | 机器人状态: %3 | 游戏状态: [%4] -> [%5] | 发送目标: %6 (共 %7 人)")
                      .arg(finalRoom, finalHost, botStateToString(state), gameStateToString(oldState), gameStateToString(newState), clientId.isEmpty() ? "全员广播" : clientId)
                      .arg(clientIds.size()));
}

void Bot::afterReadyStateChanged(const QVariantMap &inReadyData, QVariantMap &outReadyData, QSet<QString> &clientIds)
{
    if (!client) return;

    LOG_BOT_INFO(QString("📡 [状态同步] 开始处理数据同步 (双索引模式)..."));
    LOG_BOT_INFO(QString("│   ├─ 🏠 房间名称: %1").arg(gameCreateInfo.roomName));
    LOG_BOT_INFO(QString("│   ├─ 🤖 负责机器人: Bot-%1 (%2)").arg(id).arg(userName));

    outReadyData = inReadyData;

    LOG_BOT_INFO("│   ├─ 📦 待下发玩家状态列表:");

    if (outReadyData.isEmpty()) {
        LOG_WARNING("│   └─ ⚠ [警告] 状态列表为空！");
    } else {
        int loggedCount = 0;
        int totalPlayers = 0;

        totalPlayers = outReadyData.size() / 2;

        for (auto it = outReadyData.constBegin(); it != outReadyData.constEnd(); ++it) {
            QString key = it.key();

            bool isPidKey;
            key.toInt(&isPidKey);
            if (!isPidKey) continue;

            QVariantMap innerData   = it.value().toMap();
            bool isReady            = innerData.value("r").toBool();
            int countdown           = innerData.value("c").toInt();
            QString pName           = innerData.value("name").toString();
            int realPid             = innerData.value("pid").toInt();

            loggedCount++;
            bool isLast = (loggedCount >= totalPlayers);
            QString prefix = isLast ? "│   └─ " : "│   ├─ ";

            LOG_BOT_INFO(QString("%1[%2] PID:%3 -> { 状态: %4, 倒计时: %5s }")
                             .arg(prefix)
                             .arg(pName, -15)
                             .arg(realPid)
                             .arg(isReady ? "✅ 已就绪" : "⏳ 未准备")
                             .arg(countdown));
        }
    }

    LOG_BOT_INFO("│   ├─ 🎯 正在构建广播目标列表...");

    if (!gameCreateInfo.clientId.isEmpty()) {
        clientIds.insert(gameCreateInfo.clientId);
        LOG_BOT_INFO(QString("│   ├─ 🏠 房主 %1 已加入: %2").arg(gameCreateInfo.hostName, gameCreateInfo.clientId));
    } else {
        LOG_WARNING("│   ├─ ⚠ [警告] 机器人 gameCreateInfo 中没有房主 ClientId");
    }

    const QHash<quint8, PlayerData> players = client->getPlayers();
    for (const auto &player : players) {
        if (player.pid == client->getBotPid()) continue;

        if (!player.clientId.isEmpty()) {
            clientIds.insert(player.clientId);
            LOG_BOT_INFO(QString("│   ├─ 👤 玩家 %1 (PID:%2) ID 已加入: %3")
                             .arg(player.name, -15).arg(player.pid).arg(player.clientId));
        } else {
            LOG_ERROR(QString("│   ├─ ❌ [失败] 无法获取玩家 %1 (PID:%2) 的 ClientId，他将无法收到同步！")
                          .arg(player.name).arg(player.pid));
        }
    }

    LOG_BOT_INFO(QString("│   ├─ 📡 最终广播发送目标: %1 个去重后的终端").arg(clientIds.size()));
}

void Bot::afterRejoinRejected(const QString &clientId, const quint32 remainingMs)
{
    LOG_BOT_INFO(QString("📢 [重入拦截] 房间: %1 | 通知客户端: %2 | 冷却: %3ms")
                     .arg(gameCreateInfo.roomName, clientId).arg(remainingMs));

}

void Bot::afterPlayerTransitioned(const quint8 pid, const QString &clientId, const QString &playerName)
{
    if (!client) return;

    LOG_BOT_INFO(QString("🚀 [接管完成] 机器人: %1 | 房间: %2 | 客户端: %3 | 玩家名称: %4 | 玩家PID: %5")
                     .arg(userName, gameCreateInfo.roomName, clientId, playerName).arg(pid));

    const QHash<quint8, PlayerData> players = client->getPlayers();

    if (players.contains(pid)) {
        QTcpSocket *war3Socket = players.value(pid).socket;

        client->sendHandshakeSequence(pid, war3Socket);

        LOG_BOT_INFO(QString("│   ├─ 🎮 已驱动 Client 发送 W3GS 握手序列 (0x04, 0x06, 0x3D, 0x09)"));
    }
}

void Bot::afterProtectionTimeout(const QHash<quint8, PlayerData> &players, const quint8 botPid)
{
    if (!client) return;

    LOG_BOT_INFO(QString("📢 [保护超时] 房间: [%1], 玩家总数: %2, 当前Bot PID: %3")
                     .arg(gameCreateInfo.roomName)
                     .arg(players.size())
                     .arg(botPid));

    LOG_BOT_INFO(QString("📢 [保护超时] 正在通知所有 Launcher 解除 DLL 拦截保护: [%1]").arg(gameCreateInfo.roomName));
}

void Bot::afterGameLoadedSelf(const quint8 pid, const QString &clientId, const QHash<quint8, PlayerData> &players, const QString &hostName, const QString &roomName, bool &needResponse)
{
    if (!client) return;

    if (!players.contains(pid)) {
        LOG_ERROR(QString("❌ [加载失败] Bot-%1 无法在房间中找到玩家数据").arg(id));
        LOG_ERROR(QString("│   ├─ 🏠 房间: %1").arg(roomName.isEmpty() ? "空" : roomName));
        LOG_ERROR(QString("│   ├─ 👤 房主: %1").arg(hostName.isEmpty() ? "空" : hostName));
        LOG_ERROR(QString("│   └─ 🆔 缺失的 PID: %1").arg(pid));
        needResponse = false;
        return;
    }

    LOG_BOT_INFO(QString("🚀 [加载完成] Bot-%1 (%2) 已成功加载完地图").arg(id).arg(userName));
    LOG_BOT_INFO(QString("│   ├─ 🏠 房间: %1").arg(roomName.isEmpty() ? "空" : roomName));
    LOG_BOT_INFO(QString("│   ├─ 👤 房主: %1").arg(hostName.isEmpty() ? "空" : hostName));
    LOG_BOT_INFO(QString("│   ├─ 🆔 客户端: %1").arg(clientId.isEmpty() ? "空" : clientId));
    LOG_BOT_INFO(QString("│   ├─ 🆔 分配的 PID: %1").arg(pid));
    LOG_BOT_INFO(QString("│   └─ 👥 当前房间人数: %1").arg(players.size()));

    needResponse = true;
}

void Bot::afterStartLagFinished(const QHash<quint8, PlayerData> &players, const QString &userName, const QString &roomName, const QString &gameMode)
{
    if (!client) return;

    LOG_BOT_INFO(QString("🎬 [启动延迟] Bot-%1 (%2) 进入选人阶段")
                     .arg(id).arg(userName));
    LOG_BOT_INFO(QString("│   ├─ 🏠 房间名称: %1").arg(roomName));
    LOG_BOT_INFO(QString("│   └─ 🚩 游戏模式: %1").arg(gameMode.isEmpty() ? "未指定" : gameMode));

    int humanCount = 0;
    for (auto it = players.constBegin(); it != players.constEnd(); ++it) {
        if (it.key() != client->getBotPid()) {
            humanCount++;
        }
    }

    LOG_BOT_INFO(QString("│   └─ 👥 状态校验: 场景加载完毕，当前房间共有 %1 名真人玩家")
                     .arg(humanCount));
}

void Bot::afterProtectionTick(const quint8 remaining, const QStringList &clientIds)
{
    LOG_BOT_TIME(QString("🛡 [启动保护] Bot-%1 触发 Tick 校验")
                     .arg(id));
    LOG_BOT_TIME(QString("│   ├─ ⏳ 剩余保护时间: %1 秒").arg(remaining));

    if (clientIds.isEmpty()) {
        LOG_BOT_TIME(QString("│   └─ 👥 目标客户端ID: (空列表 / 未分配)"));
    } else {
        LOG_BOT_TIME(QString("│   └─ 👥 目标客户端ID (%1 个): [ %2 ]")
                         .arg(clientIds.size())
                         .arg(clientIds.join(", ")));
    }
}

void Bot::afterLaunchSnapshotCaptured(const QString &roomName, const QHash<QString, QString> &userToClientIdMap)
{
    LOG_BOT_INFO(QString("📸 [快照捕获] 房间: [%1], 包含用户映射数: %2")
                     .arg(roomName).arg(userToClientIdMap.size()));
}

void Bot::afterCooldownCheckCompleted(const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, const quint8 flag, const bool success)
{
    LOG_BOT_INFO(QString("⏳ [冷却检查] 房间: [%1], 用户: %2(%3), 指令: [%4], 内容: %5, 客户端状态: %6, 结果: %7")
                     .arg(roomName, userName, clientId, command, text)
                     .arg(flag).arg(success ? "通过" : "拦截"));
}

void Bot::afterPlayerInRoomCheckCompleted(const QString &clientId, const QString &userName, const QString &text, quint8 flag, bool inRoom, const QString &roomName)
{
    LOG_BOT_INFO(QString("🔍 [在房检查] Bot-%1 | 房间: [%2] | 玩家: %3 (%4) | 核验结果: %5 | 标志位: 0x%6 | 携带文本: [%7]")
                     .arg(id).arg(roomName.isEmpty() ? "无" : roomName, userName, clientId,
                          inRoom ? "在房间槽位中 (已占用)" : "不在房间槽位中 (空闲/已离场)",
                          QString::number(flag, 16).toUpper().rightJustified(2, '0'), text.isEmpty() ? "空" : text));
}

void Bot::onBotConnectToHost(QPointer<Bot> targetBot, const QString &server, quint16 port)
{
    // 1. 过滤：判断是不是发给自己
    if (this != targetBot) {
        return;
    }
    m_reconnectAttempts = 0;
    setState(BotState::Connecting);

    LOG_BOT_INFO(QString("🔌 [%1] 收到连接指令，正在连接 %2:%3...").arg(userName, server).arg(port));

    if (client) {
        client->connectToHost(server, port);
    }
}

void Bot::onBotResetPendingTask(QPointer<Bot> targetBot)
{
    // 1. 过滤：判断是不是发给自己
    if (this != targetBot) {
        return;
    }
    pendingTask = PendingTask();
}

void Bot::onBotSetupClient(QPointer<Bot> targetBot)
{
    // 1. 过滤：判断是不是发给自己
    if (this != targetBot) {
        return;
    }
    setupClient(targetBot);
}

void Bot::onBotResetGameCreateInfo(QPointer<Bot> targetBot)
{
    // 1. 过滤：判断是不是发给自己
    if (this != targetBot) {
        return;
    }
    gameCreateInfo = GameCreateInfo();
    emit gameCreateInfoChanged(client, gameCreateInfo);
}

void Bot::onBotRequestAudit(QPointer<Bot> targetBot, const quint32 index)
{
    // 1. 过滤：判断是不是发给自己
    if (this != targetBot) {
        return;
    }

    // 2. 基本连接状态
    bool online = (client && client->isConnected());
    QString connectString = online ? "🌐 Online" : "🔌 Offline";

    // 3. 打印核心快照行
    LOG_CMD_HOST(QString("│   │ [%1] %2 | %3 | 状态: %4 | 任务: %5")
                     .arg(index + 1, 2)
                     .arg(userName.leftJustified(12), connectString, botStateToString(state), pendingTask.hasTask ? "🔴 Busy" : "🟢 Free"));

    // 4. 定义 28 路信号全量清单 (签名必须与 connect 时完全一致)
    struct SigDef { const char* signature; QString name; bool isCritical; };
    QList<SigDef> auditList = {
        {SIGNAL(gameCreateInfoChanged()), "状态变更", true},
        {SIGNAL(stateChanged(BotState,QString,QString,QString,quint16)), "状态变更", true},
        {SIGNAL(authenticated()), "认证成功", true},
        {SIGNAL(socketError(QString,QString,QString,QString,QString,BotState,bool,bool,QString)), "链路异常", true},
        {SIGNAL(connected(QString,QString,QString,bool)), "网络连接", true},
        {SIGNAL(disconnected(QString,QString,QString,bool)), "网络断开", true},
        {SIGNAL(addressAndPortChanged(BotState,QString,QString,QString,quint16)), "端口同步", true},
        {SIGNAL(enteredChat()), "进入大厅", false},
        {SIGNAL(mapLoadSuccess(QString,QString,quint32)), "地图加载", false},
        {SIGNAL(gameCreateSuccess(bool,quint16,quint32,QString,QString,QString,QString,CommandSource)), "建房成功", false},
        {SIGNAL(gameCreateFail(GameCreationStatus,ErrorCode,QString,QString,QString,QString,bool)), "建房失败", false},
        {SIGNAL(gameStarting()), "游戏启动中", false},
        {SIGNAL(gameStarted()), "游戏已开始", false},
        {SIGNAL(gameCancelled(QString,QString,QString)), "游戏取消", false},
        {SIGNAL(accountCreated()), "账号创建", false},
        {SIGNAL(visualHostLeft(QHash<quint8,PlayerData>,QString,QString,QString,QString,QString,quint8,bool)), "房主离开", false},
        {SIGNAL(playerCountChanged(int)), "人数变动", false},
        {SIGNAL(hostJoinedGame(QString,QString,quint64,bool)), "房主进场", false},
        {SIGNAL(roomHostChanged(QHash<quint8,PlayerData>,quint8,quint8,QString,QString,bool)), "权限交接", false},
        {SIGNAL(gamePingsUpdated(QHash<quint8,quint32>,QVariantMap,QSet<QString>,QString)), "对局延迟更新", false},
        {SIGNAL(gameStateChanged(GameState,GameState,QSet<QString>,QString)), "房间状态", false},
        {SIGNAL(readyStateChanged(QVariantMap,QVariantMap,QSet<QString>)), "准备状态", false},
        {SIGNAL(rejoinRejected(QString,quint32)), "重入拦截", false},
        {SIGNAL(playerTransitioned(quint8,QString,QString)), "玩家替换", false},
        {SIGNAL(protectionTimeout(QHash<quint8,PlayerData>,quint8)), "保护结束", false},
        {SIGNAL(gameLoadedSelf(quint8,QHash<quint8,PlayerData>,QString,bool)), "自加载完", false},
        {SIGNAL(startLagFinished(QHash<quint8,PlayerData>,QString,QString,QString)), "启动卡顿完", false},
        {SIGNAL(designatedActionReceived(quint8,quint8,QString,quint32,QString,QStringList)), "指定动作", false},
        {SIGNAL(protectionTick(quint8,QStringList)), "保护倒计时", false},
        {SIGNAL(launchSnapshotCaptured(QString,QHash<QString,QString>)), "白名单快照", false}
    };

    // 5. 执行全量审计
    int totalLinks = 0;
    int brokenCriticals = 0;
    QStringList brokenNames;

    for (const auto &item : auditList) {
        SignalAudit audit = getAudit(item.signature);
        totalLinks += audit.physicalLinks;

        if (audit.physicalLinks == 0) {
            brokenNames << item.name;
            if (item.isCritical) brokenCriticals++;
        }
    }

    // 6. 输出汇总审计报告
    QString auditSummary = QString("   📊 [全量审计] 信号通路: %1/%2 正常 | 总计: %3")
                               .arg(auditList.size() - brokenNames.size())
                               .arg(auditList.size()).arg(totalLinks);

    if (brokenNames.isEmpty()) {
        LOG_BOT_INFO(auditSummary + " ✅ 物理链路完美");
    } else {
        if (brokenCriticals > 0) {
            LOG_ERROR(auditSummary + QString(" ❌ 发现 %1 处断路").arg(brokenNames.size()));
            LOG_ERROR(QString("│   └─ 🚫 断路列表: %1").arg(brokenNames.join(", ")));
        } else {
            LOG_WARNING(auditSummary + QString(" ⚠ 发现 %1 处非关键断路").arg(brokenNames.size()));
            LOG_DEBUG(QString("│   └─ ℹ 待观察列表: %1").arg(brokenNames.join(", ")));
        }
    }
}

void Bot::onBotLogin(QPointer<Bot> targetBot, const QString &userName, const QString &passWord, const QString &server, quint16 port)
{
    // 1. 过滤：判断是不是发给自己
    if (this != targetBot || this->userName != userName || this->passWord != passWord) {
        return;
    }

    if (client) {
        client->setCredentials(this->userName, this->passWord, Protocol_SRP_0x53);
        client->connectToHost(server, port);
        setState(BotState::Connecting);
    }
}

void Bot::onBotUnhost(QPointer<Bot> targetBot, const QString &clientId, const QString &userName)
{
    // 1. 过滤：判断是不是发给自己
    if (this != targetBot) {
        return;
    }

    LOG_BOT_INFO(QString("🧹 [Unhost处理] Bot-%1 收到房主 %2 (Client: %3) 的解散/退房请求")
                     .arg(id).arg(userName, clientId), userName);

    if (!client) {
        LOG_WARNING(QString("⚠ [Unhost失败] Bot-%1 底层 Client 实例为空").arg(id), userName);
        return;
    }

    // 2. 统计当前房间内除机器人之外的真实真人玩家数
    int humanCount = 0;
    const auto &players = client->getPlayers();
    for (auto it = players.constBegin(); it != players.constEnd(); ++it) {
        if (it.key() != client->getBotPid()) {
            humanCount++;
        }
    }

    LOG_BOT_INFO(QString("│   ├─ 👥 房间真人人数核对: 当前共有 %1 名玩家").arg(humanCount), userName);

    // 场景 A：只有房主一个人 -> 强制彻底解散房间
    if (humanCount <= 1) {
        LOG_BOT_INFO("│   ├─ 🚪 [单人解散] 房间仅有房主一人，触发解散并回到大厅", userName);

        // 1. 通知房主 UI 退出
        if (NetManager::instance()) {
            NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_HOST_UNHOST_GAME, 0, "", false, makeRoomId(id, gameCreateInfo.generation));
        }

        // 2. 通知战网停止游戏、回到大厅 (内部会发 0x02 + 0x0A)
        client->cancelGame();

        // 3. 复位内存状态（保持连接，进入 10 秒缓冲）
        resetGame(false, "房主单人执行 /unhost 解散", true);

        LOG_BOT_INFO("│   └─ ✅ 房间已解散，Bot 保持在线并在大厅待命", userName);
    }
    // 场景 B：房间内还有其他玩家 -> 仅断开房主，由 Client 触发自动房主交接
    else {
        LOG_BOT_INFO(QString("│   ├─ 👑 [房主离线] 房间尚有 %1 名其他玩家，仅断开原房主，触发自动继承")
                         .arg(humanCount - 1), userName);

        // B-1. 通知原房主客户端 UI 退出房间
        if (NetManager::instance()) {
            NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_HOST_UNHOST_GAME, 0, "", false, makeRoomId(id, gameCreateInfo.generation));
        }

        // B-2. 断开原房主的物理连接
        bool disconnected = client->disconnectPlayerByClientId(clientId);
        if (!disconnected) {
            disconnected = client->disconnectPlayerByUserName(userName);
        }

        // 内部底层触发 Client::handlePlayerLeave -> 寻找新继承人 -> updateAdv() 同步新房主给战网
        LOG_BOT_INFO(QString("│   └─ %1 原房主链路已断开，交由 Client 协议栈执行继承人接管")
                         .arg(disconnected ? "✅" : "⚠"), userName);
    }
}

void Bot::onBotSetIdle(QPointer<Bot> targetBot)
{
    if (this != targetBot) {
        return;
    }

    if (state == BotState::Authenticated || state == BotState::Finishing) {
        LOG_BOT_INFO(QString("✅ [冷却完毕] Bot-%1 缓冲期结束，状态切换至空闲 (Idle)").arg(id));
        setState(BotState::Idle);
    }
}

void Bot::onBotResetGame(QPointer<Bot> targetBot, const bool disconnectFlag, const QString &reason, const bool isForceReset)
{
    // 1. 过滤：判断是不是发给自己
    if (this != targetBot) {
        return;
    }

    // 2. 重置游戏
    resetGame(disconnectFlag, reason, isForceReset);
}

void Bot::onBotCreateGame(QPointer<Bot> targetBot, quint16 generation, const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, CommandSource commandSource, const bool isSolo, const QString &displayName, const QString &passWord)
{
    // 1. 过滤：判断是不是发给自己
    if (this != targetBot) {
        return;
    }

    // 2. 基本安全检查
    if (!BotManager::instance()) {
        LOG_ERROR(QString("❌ [创建游戏] Bot-%1 的管理器指针为空").arg(id));
        return;
    }
    LOG_APP_MEMORY(QString("🏁 -------------------- [创建游戏前] Bot-%1 内存占用情况 --------------------").arg(id));
    calculateRamUsage(true);

    // 3. 状态与信息初始化（携带 BotManager 分配的房间代数）
    setupGameInfo(clientId, hostName, roomName, gameMode, commandSource, isSolo, passWord, generation);

    // 4. 检查连接状态并分发处理
    if (client && client->isConnected()) {
        if (state == BotState::Authenticated ||
            state == BotState::Idle)
        {
            // 设置状态
            setState(BotState::Creating);
            // 设置客户端
            client->setBotFlag(true);
            client->setSoloMode(isSolo);
            client->setIsLaunching(false);
            client->setGameTickInterval(10);
            client->setGameCreator(hostName);
            client->setBotDisplayName(displayName);

            // 执行真正的游戏创建
            client->createGame(roomName, passWord, Provider_TFT_New, Game_TFT_Custom, SubType_None, Ladder_None, commandSource);
            LOG_CMD_HOST(QString("🚀 [创建游戏] 机器人 [%1] 正在发送 0x1C 指令...").arg(userName));
        }
        else {
            // 设置状态
            setState(BotState::Creating);
            // 未认证完成，挂起任务排队
            setupPendingTask(hostName, roomName, gameMode, clientId, commandSource, isSolo, displayName, passWord, generation);
            LOG_CMD_HOST(QString("⏳ [创建游戏] 机器人 [%1] 状态为 %2，任务已加入预约")
                             .arg(userName, botStateToString(state)));
        }
    }
    else {
        // 未建立连接，触发断线重连并挂起任务
        setupPendingTask(hostName, roomName, gameMode, clientId, commandSource, isSolo, displayName, passWord, generation);
        client->connectToHost(BotManager::instance()->m_targetServer, BotManager::instance()->m_targetPort);
        LOG_CMD_HOST(QString("🔌 [创建游戏] 机器人 [%1] 正在重新连接并预约任务").arg(userName));
    }
}

void Bot::setState(const BotState newState)
{
    if (!client) return;
    if (state == newState) return;

    BotState oldState = state;
    state = newState;

    emit stateChanged(oldState, newState, userName, assignedThreadName, assignedThreadCode, port);
    const quint32 reportRoomId = hasRoom(newState) ? makeRoomId(id, gameCreateInfo.generation) : 0;
    emit requestReportBotInfo(gameCreateInfo.roomName, gameCreateInfo.hostName, userName, client->listenAddr(), client->listenPort(), newState, client->isLocal(), reportRoomId);
}

QString Bot::gameStateToString(const GameState gameState)
{
    switch (gameState) {
    case GAME_STATE_IDLE:     return "空闲的";
    case GAME_STATE_INROOM:   return "在房间";
    case GAME_STATE_STARTING: return "正在开始";
    case GAME_STATE_LOADING:  return "加载中";
    case GAME_STATE_STARTED:  return "在游戏中";
    case GAME_STATE_FINISHED: return "在结算中";
    default:                  return QString("Unknown(0x%1)").arg(static_cast<quint8>(gameState), 0, 16);
    }
}

QString Bot::botStateToString(const BotState botState)
{
    switch (botState) {
    case BotState::Unregistered:  return "未注册";
    case BotState::Disconnected:  return "已断开";
    case BotState::Connecting:    return "连接中";
    case BotState::Connected:     return "已连接";
    case BotState::Authenticated: return "已认证";
    case BotState::Idle:          return "空闲的";
    case BotState::Creating:      return "创建中";
    case BotState::Reserved:      return "已预留";
    case BotState::Waiting:       return "等待中";
    case BotState::Starting:      return "启动中";
    case BotState::Loading:       return "加载中";
    case BotState::Started:       return "游戏中";
    case BotState::Finishing:     return "清理中";
    default:                      return QString("未知状态 (%1)").arg(static_cast<quint8>(botState));
    }
}

QString Bot::ramUsageToString(const quint64 ramUsage)
{
    if (ramUsage < 1024 * 1024) {
        // 小于 1MB 时显示 KB，直观精确
        double kb = ramUsage / 1024.0;
        return QString::number(kb, 'f', 1) + " KB";
    } else {
        double mb = ramUsage / (1024.0 * 1024.0);
        return QString::number(mb, 'f', 1) + " MB";
    }
}
