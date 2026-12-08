#include "../managers/SettingsManager.h"
#include "../managers/NetworkManager.h"
#include "../managers/ThreadManager.h"
#include "../managers/ClientManager.h"
#include "../managers/SettingsManager.h"
#include "../managers/RoomManager.h"
#include "../managers/IpcManager.h"
#include "../helpers/DebugHelper.h"
#include "../helpers/ProcessHelper.h"
#include "../helpers/BnetVersionCheckHelper.h"
#include "../functions/MainUIFunction.h"
#include "../helpers/pinghelper.h"
/*
#ifdef ENABLE_PERFORMANCE_MONITOR
#include "PerformanceMonitor.h"
#else
#define PERF_FUNCTION() do { } while (false)
#endif
*/
#include "../PerformanceProbe.h"
#include "../GlobalConfig.h"
#include <QDir>
#include <QFile>
#include <QTimer>
#include <QThread>
#include <QPointer>
#include <QtEndian>
#include <QFileInfo>
#include <QDataStream>
#include <QHostAddress>
#include <QNetworkProxy>
#include <QSharedPointer>
#include <QRandomGenerator>
#include <QCoreApplication>
#include <QRegularExpression>

static QString displayedBotServerName(const QString &reportedName)
{
    return reportedName.isEmpty() ? "—" : reportedName;
}

ClientManager &ClientManager::instance()
{
    static ClientManager instance;
    return instance;
}

ClientManager::ClientManager(QObject *parent)
    : QObject(parent)
{
    const QString logFile = "client_manager";

    // 1. 内部资源与信号槽组装（必须在 moveToThread 之前创建子对象，否则跨线程设父对象会失败）
    m_socket = new QTcpSocket(this);
    m_gameListUpdateTimer = new QTimer(this);
    m_roomPingRefreshTimer = new QTimer(this);

    // 2. 线程安全防护与迁移检查（子对象已挂载到 this，随 this 一同迁移到主线程）
    QThread *mainThread = qApp->thread();
    if (QThread::currentThread() != mainThread) {
        DebugHelper::recordTreeLog(logFile, "┌─ ⚠ [严重线程告警] ClientManager 在子线程中被初始化！", 0);
        DebugHelper::recordTreeLog(logFile, QString("├─ 当前执行线程: %1").arg(QString::asprintf("%p", QThread::currentThread())), 1);
        DebugHelper::recordTreeLog(logFile, QString("└─ 目标主线程: %1，正在强制迁移对象属主 (moveToThread)...")
                                                .arg(QString::asprintf("%p", mainThread)), 0, true);

        this->moveToThread(mainThread);
    }

    m_roomPingRefreshTimer->setInterval(5000);
    connect(m_roomPingRefreshTimer, &QTimer::timeout, this, [this]() {
        if (m_authState != AuthState::Authenticated || m_preserveRoomListDuringLogin || m_currentRoomList.isEmpty()) {
            return;
        }
        refreshAllRoomPings();
    });

    connect(m_gameListUpdateTimer, &QTimer::timeout, this, [this]() {
        requestGameList(m_currentFilter);
    });
    connect(m_socket, &QTcpSocket::connected, this, &ClientManager::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ClientManager::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ClientManager::onDisconnected);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, [this](QAbstractSocket::SocketError socketError) {
        DebugHelper::recordTreeLog(
            "client_auth",
            QString("❌ [SocketError] 错误码: %1 | 账号: %2 | 服务端: %3:%4 | 描述: %5")
                .arg(static_cast<int>(socketError))
                .arg(m_user,
                     m_socket ? m_socket->peerAddress().toString() : QStringLiteral("未知"),
                     m_socket ? QString::number(m_socket->peerPort()) : QStringLiteral("0"),
                     m_socket ? m_socket->errorString() : QStringLiteral("未知")),
            0,
            true);
    });
    connect(&SettingsManager::instance(), &SettingsManager::advancedSettingsChanged, this, [this]() {
        if (SettingsManager::instance().gameVersion() == m_authGameVersion) return;
        if (m_isRegistering || m_socket->state() != QAbstractSocket::ConnectedState) return;
        const QString host = m_socket->peerName();
        const quint16 port = m_socket->peerPort();
        m_gameListUpdateTimer->stop();
        m_currentRoomList.clear();
        publishGameList(m_currentRoomList);
        DebugHelper::recordTreeLog("client_auth", "游戏版本已切换，重新建立战网会话", 0, true);
        login(m_user, m_pass, host, port);
    });
    connect(&NetworkManager::instance(), &NetworkManager::botInfosUpdated, this, &ClientManager::onBotInfosUpdated);
    connect(&NetworkManager::instance(), &NetworkManager::roomPingUpdated, this, &ClientManager::onRoomPongReceived);
    setObjectName("ClientManager");
    ThreadManager::instance().registerInstance(this, "ClientManager");

    DebugHelper::recordTreeLog(logFile, "┌─ 🚀 ClientManager 全局实例初始化完成", 0);
    DebugHelper::recordTreeLog(logFile, "├─ 🔌 创建内置 TCP 套接字与房间列表更新定时器", 1);
    DebugHelper::recordTreeLog(logFile, "└─ ✅ 核心信号链路已绑定，并注册至 ThreadManager", 0, true);
}

ClientManager::~ClientManager()
{
    cleanup();
    if (m_srp) {
        delete m_srp;
        m_srp = nullptr;
    }
}

void ClientManager::cleanup()
{
    const QString logFile = "client_manager";

    DebugHelper::recordTreeLog(logFile, "┌─ 🧹 ClientManager 开始执行全量资源清理 (cleanup)", 0);

    // 1. 定时器停止
    if (m_gameListUpdateTimer) {
        m_gameListUpdateTimer->stop();
        DebugHelper::recordTreeLog(logFile, "├─ ⏰ 游戏列表自动刷新定时器已停用", 1);
    }
    if (m_roomPingRefreshTimer) {
        m_roomPingRefreshTimer->stop();
    }

    // 2. Socket 链路物理中断
    if (m_socket) {
        m_socket->disconnect();
        if (m_socket->state() != QAbstractSocket::UnconnectedState) {
            m_socket->abort();
            DebugHelper::recordTreeLog(logFile, "├─ 🔌 强制中断底层 TCP 套接字连接 (abort)", 1);
        }
    }

    // 3. 自身信号断开与内存缓存清空
    m_currentRoomList.clear();
    m_activeBnftpDownloads.clear();
    DebugHelper::recordTreeLog(logFile, "├─ 📋 房间缓存列表已清空，自身所有外发信号已解绑", 1);

    DebugHelper::recordTreeLog(logFile, "└─ ✅ ClientManager 资源清理彻底完成", 0, true);
}

// 本机/局域网战网（本地 War3Server 联调）强制直连：
// 开着系统 HTTP 代理时，QTcpSocket 经代理连内网地址会报
// "The proxy type is invalid for this operation" (UnsupportedSocketOperationError)
static void applyDirectConnectForLocalHost(QTcpSocket *socket, const QString &host, const QString &logFile)
{
    const QHostAddress target(host);
    const bool isLocalTarget = !target.isNull()
            && (target.isLoopback()
                || target.isInSubnet(QHostAddress(QStringLiteral("10.0.0.0")), 8)
                || target.isInSubnet(QHostAddress(QStringLiteral("172.16.0.0")), 12)
                || target.isInSubnet(QHostAddress(QStringLiteral("192.168.0.0")), 16)
                || target.isInSubnet(QHostAddress(QStringLiteral("169.254.0.0")), 16));
    socket->setProxy(isLocalTarget ? QNetworkProxy(QNetworkProxy::NoProxy)
                                   : QNetworkProxy(QNetworkProxy::DefaultProxy));
    if (isLocalTarget) {
        DebugHelper::recordTreeLog(logFile,
                                   QString("🔀 [直连] 目标 %1 为本机/局域网地址，绕过系统代理").arg(host), 0, true);
    }
}

void ClientManager::login(const QString &user, const QString &pass, const QString &host, quint16 port)
{
    const QString logFile = "client_auth";

    m_preserveRoomListDuringLogin = !m_currentRoomList.isEmpty();
    if (m_preserveRoomListDuringLogin) {
        DebugHelper::recordTreeLog(
            "game_list",
            QString("🔒 [重登录列表保护] 认证成功前冻结当前 %1 个房间").arg(m_currentRoomList.size()),
            0,
            true);
    }

    m_authState = AuthState::Disconnected;
    m_gameListUpdateTimer->stop();
    m_roomPingRefreshTimer->stop();

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }

    m_user = user.trimmed();
    m_pass = pass;
    m_bnetHost = host;
    m_bnetPort = port;
    m_isRegistering = false;
    emit currentUserNameChanged(m_user);

    // 树状日志记录登录参数
    DebugHelper::recordTreeLog(logFile, "┌─ 🔌 [ClientManager] 发起账号登录流程 (Login)", 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 👤 登录用户: %1").arg(m_user), 1);
    DebugHelper::recordTreeLog(logFile, QString("└─ 🌍 目标网关: %1:%2 (正在连接...)").arg(host).arg(port), 0, true);

    emit statusChanged(tr("正在连接服务器..."));

    applyDirectConnectForLocalHost(m_socket, host, logFile);
    m_socket->connectToHost(host, port);
}

/*
void ClientManager::lockRoomListUntilLoginRefresh()
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, "lockRoomListUntilLoginRefresh", Qt::QueuedConnection);
        return;
    }

    if (m_roomListLocked) {
        return;
    }

    if (m_roomListWarmupTimer) {
        m_roomListWarmupTimer->stop();
    }
    m_roomListLocked = true;
    m_waitingForRoomListAfterLogin = false;
    // m_emptyRoomListResponsesAfterLogin = 0;

    DebugHelper::recordTreeLog(
        "game_list",
        QString("🔒 [SocketClosed] 锁定当前房间列表及状态，保留 %1 个房间直到重新登录并取得新列表")
            .arg(m_currentRoomList.size()),
        0,
        true);
}
*/

void ClientManager::logout()
{
    const QString logFile = "client_auth";

    DebugHelper::recordTreeLog(logFile, "┌─ 🚪 [ClientManager] 执行账号注销与登出 (Logout)", 0);

    if (m_gameListUpdateTimer) {
        m_gameListUpdateTimer->stop();
        DebugHelper::recordTreeLog(logFile, "├─ ⏰ 已停用房间列表刷新定时器", 1);
    }
    if (m_roomPingRefreshTimer) {
        m_roomPingRefreshTimer->stop();
    }

    if (m_socket) {
        if (m_socket->state() == QAbstractSocket::ConnectedState) {
            DebugHelper::recordTreeLog(logFile, "├─ 🔌 正在主动断开与认证服务器的连接链路...", 1);
            m_socket->disconnectFromHost();
        }
    }

    DebugHelper::recordTreeLog(logFile, "└─ ✅ 账号登出完毕，本地监听与信号已安全解绑", 0, true);
}

void ClientManager::registerAccount(const QString &user, const QString &pass, const QString &email)
{
    const QString logFile = "client_auth";

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }

    m_user = user.trimmed();
    m_pass = pass;
    m_email = email;
    m_isRegistering = true;

    QString targetHost = GlobalConfig::instance().bnetLoginHost();
    m_bnetHost = targetHost;
    m_bnetPort = 6112;

    // 树状日志记录注册参数
    DebugHelper::recordTreeLog(logFile, "┌─ 📝 [ClientManager] 发起新账号注册流程 (Register)", 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 👤 注册用户名: %1").arg(m_user), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📧 绑定电子邮箱: %1").arg(m_email.isEmpty() ? "(未提供)" : m_email), 1);
    DebugHelper::recordTreeLog(logFile, QString("└─ 📡 注册目标网关: %1:6112 (正在连接...)").arg(targetHost), 0, true);

    emit statusChanged(tr("正在发起注册..."));
    applyDirectConnectForLocalHost(m_socket, targetHost, logFile);
    m_socket->connectToHost(targetHost, 6112);
}

QString ClientManager::makeRoomKey(const QString &roomName, const QString &hostName)
{
    return QString("%1_@_%2").arg(roomName.trimmed().toLower(), hostName.trimmed().toLower());
}

void ClientManager::refreshAllRoomPings()
{
    const QString logFile = "room_ping";

    if (m_currentRoomList.isEmpty()) {
        DebugHelper::recordTreeLog(logFile, "ℹ️ [ClientManager] 当前房间列表为空，跳过批量延迟刷新", 0, true);
        return;
    }

    DebugHelper::recordTreeLog(logFile, QString("┌─ 🔄 [批量探测] 启动房间延迟批量探测流程 (待探测: %1 间)")
                                            .arg(m_currentRoomList.size()), 0);

    for (int i = 0; i < m_currentRoomList.size(); ++i) {
        QVariantMap room = m_currentRoomList[i].toMap();

        // 1. 提取必要字段
        QString host = room["host"].toString();      // 房主名
        QString cid  = room["clientId"].toString();  // 客户端ID
        QString ip   = room["ip"].toString();        // 目标IP
        quint16 port = GlobalConfig::instance().serverPort(); // 平台 Room Ping UDP 端口

        // 2. 有效性校验并发送
        if (!host.isEmpty() && !ip.isEmpty() && port > 0) {
            NetworkManager::instance().sendRoomPing(host, cid, ip, port, room["name"].toString());
            DebugHelper::recordTreeLog(logFile, QString("├─ 📡 探测目标: %1 (CID: %2 | @%3:%4)")
                                                    .arg(host, cid.isEmpty() ? "空" : cid, ip)
                                                    .arg(port), 1);
        } else {
            DebugHelper::recordTreeLog(logFile, QString("├─ ⚠ 异常条目: 信息缺失 (Host: %1, CID: %2, IP: %3, Port: %4)")
                                                    .arg(host.isEmpty() ? "空" : host,
                                                         cid.isEmpty() ? "空" : cid,
                                                         ip.isEmpty() ? "空" : ip)
                                                    .arg(port), 1);
        }
    }

    bool stalePingChanged = false;
    for (int i = 0; i < m_currentRoomList.size(); ++i) {
        QVariantMap room = m_currentRoomList[i].toMap();
        const int freshPing = PingHelper::instance().getRoomPing(
            room.value("name").toString(), room.value("host").toString(), 0);
        if (room.value("ping").toInt() != freshPing) {
            room["ping"] = freshPing;
            m_currentRoomList[i] = room;
            stalePingChanged = true;
        }
    }
    if (stalePingChanged) {
        publishGameList(m_currentRoomList);
    }

    DebugHelper::recordTreeLog(logFile, "└─ ✅ [批量探测] 探测指令已全部下发完毕", 0, true);
}

void ClientManager::createChatCommandPacket(const QString &message, const QString &target)
{
    if (m_socket->state() != QAbstractSocket::ConnectedState) return;

    QString msg = message.trimmed();
    if (msg.isEmpty()) return;

    // 大厅的私聊通常也是 /w 格式
    if (!target.isEmpty() && !msg.startsWith("/")) {
        msg = QString("/w %1 %2").arg(target, msg);
    }

    QByteArray payload;
    payload.append(msg.toUtf8());
    payload.append('\0');

    // 发送 SID_CHATCOMMAND (0x0E) 给战网服务器
    sendPacket(0x0E, payload);

    const QString logFile = "chat_command";
    DebugHelper::recordTreeLog(logFile, "┌─ 📤 [战网大厅协议] 发送指令/聊天 (SID_CHATCOMMAND 0x0E)", 0);
    if (!target.isEmpty()) {
        DebugHelper::recordTreeLog(logFile, QString("├─ 🎯 私聊目标: %1").arg(target), 1);
    }
    DebugHelper::recordTreeLog(logFile, QString("└─ 💬 最终内容: \"%1\" (载荷长度: %2 字节)").arg(msg).arg(payload.size()), 0, true);
}

void ClientManager::setAutoRefresh(bool enabled, int intervalSeconds)
{
    const QString logFile = "game_list";

    if (m_authState == AuthState::Authenticated && m_roomPingRefreshTimer) {
        m_roomPingRefreshTimer->start();
    }

    if (enabled) {
        if (m_socket->state() == QAbstractSocket::ConnectedState) {
            requestGameList();
            m_gameListUpdateTimer->start(intervalSeconds * 1000);
            DebugHelper::recordTreeLog(logFile, QString("⏱ [游戏列表] 自动刷新已激活 | 轮询周期: %1 秒").arg(intervalSeconds), 0, true);
        } else {
            DebugHelper::recordTreeLog(logFile, "⚠ [游戏列表] 套接字未连接，未能启动自动刷新定时器", 0, true);
        }
    } else {
        if (m_gameListUpdateTimer) {
            m_gameListUpdateTimer->stop();
        }
        DebugHelper::recordTreeLog(logFile, "⏱ [游戏列表] 自动刷新定时器已停用", 0, true);
    }
}

void ClientManager::removeRoomFromList(const QString &roomName)
{
    if (roomName.isEmpty()) return;

    bool removed = false;
    for (int i = m_currentRoomList.size() - 1; i >= 0; --i) {
        if (m_currentRoomList[i].toMap().value("name").toString() == roomName) {
            m_currentRoomList.removeAt(i);
            removed = true;
        }
    }
    if (!removed) return;

    m_roomPasswords.remove(roomName.trimmed().toLower());
    DebugHelper::recordTreeLog("game_list",
        QString("🧹 [游戏退出] 已从列表移除房间 [%1]").arg(roomName), 0, true);
    // 直接发射信号，绕过重登录期间的列表冻结保护
    emit gameListUpdated(m_currentRoomList);
}

void ClientManager::requestGameList(GameFilter filter)
{
    PERF_FUNCTION();
    PERF_PARAMETER("filter", QString::number(static_cast<int>(filter)));
    if (m_socket->state() != QAbstractSocket::ConnectedState || m_authState != AuthState::Authenticated) return;

    m_currentFilter = filter;

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // 1. 映射原生字节: 00 E0 7F 00
    out << static_cast<quint16>(0xE000); // (UINT16) Game Type
    out << static_cast<quint16>(0x007F); // (UINT16) Sub Game Type

    // 2. 根据过滤参数映射战网底层 Viewing Filter
    quint32 viewingFilter = 0x00000000;
    quint32 maxGames = 20;
    QString filterDesc;

    switch (filter) {
    case GameFilter::WaitingOnly:
        viewingFilter = 0x00000000; // 0x00
        maxGames = m_waitingGameListLimit;
        filterDesc = "仅等待中 (未开始)";
        break;

    case GameFilter::StartedOnly:
        viewingFilter = 0x00000008; // 0x08
        maxGames = 40;
        filterDesc = "仅已开始";
        break;

    case GameFilter::All:
        viewingFilter = 0xFFFFFFFF; // 0xFFFFFFFF
        maxGames = 60;
        filterDesc = "全部房间 (等待中 + 已开始)";
        break;
    }

    out << static_cast<quint32>(viewingFilter); // (UINT32) Viewing Filter
    out << static_cast<quint32>(0x00000000);    // (UINT32) Reserved
    out << static_cast<quint32>(maxGames);      // (UINT32) Number of Games

    // 4. 三个空字符串结尾 (\0)
    out.writeRawData("\0", 1); // Game Name
    out.writeRawData("\0", 1); // Game Password
    out.writeRawData("\0", 1); // Game Statstring

    sendPacket(0x09, payload);

    const QString logFile = "game_list";
    DebugHelper::recordTreeLog(logFile, "┌─ 📤 [战网协议] 发起游戏列表查询 (SID_GETADVLISTEX 0x09)", 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 🎯 当前请求过滤器: %1 (枚举值=%2)").arg(filterDesc).arg(static_cast<int>(filter)), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📋 底层发包参数: ViewingFilter=0x%1 | MaxGames=%2")
                                            .arg(QString::number(viewingFilter, 16).toUpper())
                                            .arg(maxGames), 1);
    DebugHelper::recordTreeLog(logFile, QString("└─ 🚀 报文已发送 (载荷大小: %1 字节)").arg(payload.size()), 0, true);
}

void ClientManager::setEmail(const QString &email)
{
    const QString logFile = "client_auth";
    QString trimmedEmail = email.trimmed();

    if (m_socket->state() != QAbstractSocket::ConnectedState) {
        DebugHelper::recordTreeLog(logFile, "❌ [设置邮箱] 套接字未连接，无法发送 SID_SETEMAIL", 0, true);
        emit setEmailResult(false, tr("网络未连接"));
        return;
    }

    if (trimmedEmail.isEmpty()) {
        DebugHelper::recordTreeLog(logFile, "❌ [设置邮箱] 邮箱地址为空，拦截发送", 0, true);
        emit setEmailResult(false, tr("邮箱地址不能为空"));
        return;
    }

    // 构造 Payload: 以 \0 结尾的 ASCII/UTF-8 邮箱字符串
    QByteArray payload;
    payload.append(trimmedEmail.toUtf8());
    payload.append('\0');

    DebugHelper::recordTreeLog(logFile, "┌─ 📤 [战网协议] 发送设置邮箱请求 (SID_SETEMAIL 0x59)", 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📧 目标邮箱: %1").arg(trimmedEmail), 1);
    DebugHelper::recordTreeLog(logFile, QString("└─ 🚀 报文已下发 (载荷大小: %1 字节)").arg(payload.size()), 0, true);

    sendPacket(SID_SETEMAIL, payload);
}

void ClientManager::disconnect()
{
    if (m_socket) {
        m_socket->disconnectFromHost();
    }
}

void ClientManager::onConnected()
{
    const QString logFile = "client_auth";
    m_authState = AuthState::AwaitInfo;
    m_gameListUpdateTimer->stop();

    const QString version = SettingsManager::instance().gameVersion();
    const QStringList parts = version.split('.');
    bool validVersion = false;
    const quint32 versionByte = parts.value(1).toUInt(&validVersion);
    if (parts.size() != 4 || parts.first() != "1" || !validVersion || versionByte == 0 || versionByte > 255) {
        m_socket->abort();
        const QString error = tr("无法识别所选游戏版本：%1").arg(version);
        emit statusChanged(error);
        if (m_isRegistering) emit registerResult(false, error);
        else emit loginResult(false, error);
        return;
    }

    m_authGameVersion = version;
    DebugHelper::recordTreeLog(logFile, "┌─ ✅ [战网连接] TCP 物理链路握手建立 (onConnected)", 0);
    DebugHelper::recordTreeLog(logFile, "├─ 🤝 交互动作: 发送协议初始化首字节 (0x01) + SID_AUTH_INFO (0x50)", 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📋 客户端特征: Platform=IX86 | Product=W3XP | Version=%1 | VersionByte=%2")
                                            .arg(version).arg(versionByte), 1);

    m_socket->write(QByteArray::fromHex("01"));

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    out << static_cast<quint32>(0);                     // Protocol ID
    out.writeRawData("68XI", 4);                        // Platform: IX86
    out.writeRawData("PX3W", 4);                        // Product: W3XP
    out << versionByte;                                // 与所选游戏版本保持一致
    out.writeRawData("SUne", 4);                        // Language: enUS
    out << static_cast<quint32>(0);                     // Local IP
    out << static_cast<quint32>(0xFFFFFE20);            // TZ Bias
    out << static_cast<quint32>(2052) << static_cast<quint32>(2052); // Locale

    out.writeRawData("CHN", 3);    out.writeRawData("\0", 1);
    out.writeRawData("China", 5);  out.writeRawData("\0", 1);

    sendPacket(0x50, payload);

    DebugHelper::recordTreeLog(logFile, "└─ 🚀 认证报文已下发，状态切换为: 正在进行版本校验...", 0, true);

    emit statusChanged(tr("已连接，正在进行版本校验..."));
    emit isConnectedChanged(true);
}

void ClientManager::onDisconnected()
{
    const QString logFile = "client_auth";
    m_authState = AuthState::Disconnected;
    m_gameListUpdateTimer->stop();
    m_roomPingRefreshTimer->stop();
    // F-3：与战网断开时清空房间缓存与重登保护标记，并通知 QML 刷新为空列表，避免残留幽灵房间
    m_preserveRoomListDuringLogin = false;
    if (!m_currentRoomList.isEmpty() || !m_roomPasswords.isEmpty()) {
        m_currentRoomList.clear();
        m_roomPasswords.clear();
        publishGameList(m_currentRoomList);
    }

    DebugHelper::recordTreeLog(
        logFile,
        QString("┌─ 🔌 [战网连接] 物理链路已断开 (onDisconnected) | 账号: %1 | 服务端: %2:%3")
            .arg(m_user,
                 m_socket ? m_socket->peerAddress().toString() : QStringLiteral("未知"),
                 m_socket ? QString::number(m_socket->peerPort()) : QStringLiteral("0")),
        0);
    DebugHelper::recordTreeLog(logFile, "└─ 🚪 触发 RoomManager::requestLeave() 并广播断网信号", 0, true);

    // war3 已退出、启动器仍保持登录时，这次断线就是战网重登的前半段。
    // 先立退出旗，requestLeave 里的 cleanup 才不会关掉创建游戏模态框。
    if (RoomManager::instance().isCreating() &&
        GlobalConfig::instance().isLauncherLoggedIn() &&
        !ProcessHelper::instance().isProcessRunning(QStringLiteral("war3.exe"))) {
        RoomManager::instance().beginWar3Exit("ClientManager battle.net disconnected");
    }

    RoomManager::instance().requestLeave();
    emit statusChanged(tr("连接已断开"));
    emit isConnectedChanged(false);
}

void ClientManager::onError(QAbstractSocket::SocketError socketError)
{
    const QString logFile = "client_auth";
    QString errStr = m_socket ? m_socket->errorString() : "未知套接字错误";

    DebugHelper::recordTreeLog(
        logFile,
        QString("┌─ ❌ [战网连接异常] SocketError=%1 | 账号: %2 | 服务端: %3:%4")
            .arg(static_cast<int>(socketError))
            .arg(m_user,
                 m_socket ? m_socket->peerAddress().toString() : QStringLiteral("未知"),
                 m_socket ? QString::number(m_socket->peerPort()) : QStringLiteral("0")),
        0);
    DebugHelper::recordTreeLog(logFile, QString("└─ 🛑 错误描述: %1").arg(errStr), 0, true);

    emit loginResult(false, errStr);
}

void ClientManager::onReadyRead()
{
    const QString logFile = "client_bncs";

    while (m_socket->bytesAvailable() >= 4) {
        QByteArray header = m_socket->peek(4);
        // 校验 BNCS 协议前导魔数 (0xFF)
        if (static_cast<quint8>(header[0]) != 0xFF) {
            m_socket->read(1); // 丢弃错位字节寻找同步头
            continue;
        }

        quint16 len = static_cast<quint8>(header[2]) | (static_cast<quint8>(header[3]) << 8);
        // 长度 < 4 的包头非法：不丢字节会死循环、读 packet[1] 越界；丢 1 字节重新找同步头
        if (len < 4) {
            m_socket->read(1);
            continue;
        }
        if (m_socket->bytesAvailable() < len) {
            break; // 缓冲数据不足完整包，等待下次事件
        }

        QByteArray packet = m_socket->read(len);
        quint8 packetId = static_cast<quint8>(packet[1]);
        QByteArray payload = packet.mid(4);

        QString idHex = QString("0x%1").arg(packetId, 2, 16, QLatin1Char('0')).toUpper();
        DebugHelper::recordTreeLog(logFile, QString("📥 [BNCS 接收] 报文 ID: %1 | 长度: %2 字节 | 派发至 processBNCSPacket")
                                                .arg(idHex).arg(len), 0, true);

        processBNCSPacket(packetId, payload);
    }
}

void ClientManager::onBotInfosUpdated(const QHash<QString, BotInfo> &cachedBotInfos)
{
    PERF_FUNCTION();
    PERF_PARAMETER("botInfoCount", QString::number(cachedBotInfos.size()));
    m_cachedBotInfos = cachedBotInfos;
    if (m_preserveRoomListDuringLogin) {
        return;
    }
    DebugHelper::recordTreeLog("game_list",
        QString("🧭 [服务器标签诊断] 开始用 %1 条 Bot 缓存更新 %2 个房间")
            .arg(m_cachedBotInfos.size()).arg(m_currentRoomList.size()), 0);
    bool roomServerLabelChanged = false;
    for (int roomIndex = 0; roomIndex < m_currentRoomList.size(); ++roomIndex) {
        QVariantMap room = m_currentRoomList[roomIndex].toMap();
        const QString roomName = room.value("name").toString();
        const QString hostName = room.value("host").toString();
        const quint16 roomPort = static_cast<quint16>(room.value("port").toUInt());
        const QString mappedRoomServer = GlobalConfig::instance().serverNameForAddress(room.value("ip").toString());
        QString serverName = mappedRoomServer.isEmpty() ? "—" : mappedRoomServer;
        bool matchedBot = false;

        for (const BotInfo &bot : qAsConst(m_cachedBotInfos)) {
            if (bot.port == roomPort
                    && bot.hostName.compare(hostName, Qt::CaseInsensitive) == 0
                    && bot.roomName.compare(roomName, Qt::CaseInsensitive) == 0) {
                serverName = displayedBotServerName(bot.serverName);
                matchedBot = true;
                DebugHelper::recordTreeLog("game_list",
                    QString("├─ [服务器标签诊断] 房间[%1] 房主[%2] 端口[%3] IP[%4] 命中 Bot[%5] 标签=[%6]")
                        .arg(roomName, hostName).arg(roomPort)
                        .arg(room.value("ip").toString(), bot.userName,
                             bot.serverName.isEmpty() ? QStringLiteral("<空>") : bot.serverName), 1);
                break;
            }
        }

        if (!matchedBot) {
            DebugHelper::recordTreeLog("game_list",
                QString("├─ [服务器标签诊断] 房间[%1] 房主[%2] 端口[%3] IP[%4] 未命中 Bot；本地 IP 映射=[%5]；待匹配缓存数=%6")
                    .arg(roomName, hostName).arg(roomPort)
                    .arg(room.value("ip").toString(),
                         mappedRoomServer.isEmpty() ? QStringLiteral("<未命中>") : mappedRoomServer)
                    .arg(m_cachedBotInfos.size()), 1);
        }

        if (room.value("server").toString() != serverName) {
            room.insert("server", serverName);
            m_currentRoomList[roomIndex] = room;
            roomServerLabelChanged = true;
        }
    }

    if (roomServerLabelChanged) {
        DebugHelper::recordTreeLog("game_list",
            QString("└─ [服务器标签诊断] 房间标签已变化，重新发送 %1 个房间到 QML")
                .arg(m_currentRoomList.size()), 0, true);
        publishGameList(m_currentRoomList);
    }
    DebugHelper::recordTreeLog("game_list", QString("📥 [ClientManager] 已同步 Bot 节点缓存 (当前数量: %1)")
                                                .arg(m_cachedBotInfos.size()), 0, true);
}

void ClientManager::onRoomPongReceived(const QString &ip, quint16 port, int latency, int players,
                                       const QString &hostName, const QString &clientId, const QString &probeRoomName)
{
    const QString logFile = "game_list";

    if (m_preserveRoomListDuringLogin) {
        return;
    }

    QString cleanIp = ip;
    if (cleanIp.startsWith("::ffff:")) cleanIp = cleanIp.mid(7);

    // 1. 树状根节点展开
    DebugHelper::recordTreeLog(logFile, QString("┌─ 📡 [UDP Pong 处理] 节点: %1:%2 | 房间: %3 | 房主: %4")
                                            .arg(cleanIp).arg(port)
                                            .arg(probeRoomName.isEmpty() ? "未知" : probeRoomName,
                                                 hostName.isEmpty() ? "空" : hostName), 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 🆔 客户端ID: %1 | ⚡ 延迟: %2 ms | 👥 人数: %3")
                                            .arg(clientId.isEmpty() ? "空" : clientId).arg(latency).arg(players), 1);

    QString curHost = RoomManager::instance().hostName();
    QString curIp   = RoomManager::instance().host();
    if (curIp.startsWith("::ffff:")) curIp = curIp.mid(7);

    bool listChanged = false;
    QString matchedActiveTitle = "";

    // 2. 遍历列表进行精确匹配
    for (int i = 0; i < m_currentRoomList.size(); ++i) {
        QVariantMap room = m_currentRoomList[i].toMap();
        QString rIp = room["ip"].toString();
        if (rIp.startsWith("::ffff:")) rIp = rIp.mid(7);

        // IP 不匹配直接跳过
        if (rIp != cleanIp) continue;

        QString rName = room["name"].toString();
        QString rHost = room["host"].toString();
        QString rCid  = room["clientId"].toString();
        quint16 rPort = static_cast<quint16>(room["port"].toInt());
        const bool roomNameMatch = !probeRoomName.isEmpty() &&
                                   rName.compare(probeRoomName, Qt::CaseInsensitive) == 0;
        if (!probeRoomName.isEmpty() && !roomNameMatch) continue;

        // 必须有身份识别，严防同 IP 多房间误串
        bool clientIdMatch = (!clientId.isEmpty() && !rCid.isEmpty() && rCid == clientId);
        bool nameMatch     = (!hostName.isEmpty() && rHost.compare(hostName, Qt::CaseInsensitive) == 0);
        bool portMatch     = (rPort == port || port == 6116 || rPort == 6116);

        bool isSameRoom = probeRoomName.isEmpty()
                              ? (clientIdMatch || (nameMatch && portMatch))
                              : (roomNameMatch && (clientIdMatch || nameMatch));
        // 如果上面没匹上，且列表里只有这个房间属于这个IP，才允许IP+Port兜底
        if (probeRoomName.isEmpty() && !isSameRoom && hostName.isEmpty() && clientId.isEmpty() && portMatch) {
            isSameRoom = true;
        }

        if (isSameRoom) {
            bool itemChanged = false;

            // 房主名更迭
            if (!hostName.isEmpty() && rHost.compare(hostName, Qt::CaseInsensitive) != 0) {
                DebugHelper::recordTreeLog(logFile, QString("├─ 👑 [同步变更] 列表条目 [%1] 房主变更: %2 -> %3")
                                                        .arg(i).arg(rHost, hostName), 1);
                room["host"] = hostName;
                itemChanged = true;
            }

            // ClientId 绑定
            if (rCid != clientId && !clientId.isEmpty()) {
                room["clientId"] = clientId;
                itemChanged = true;
            }

            int smoothedPing = room["ping"].toInt();
            if (latency > 0) {
                smoothedPing = PingHelper::instance().recordRoomPing(
                    rName, hostName.isEmpty() ? rHost : hostName, latency);

                // 只有真正产生有效位移时才写回字典，触发更新
                if (room["ping"].toInt() != smoothedPing && smoothedPing > 0) {
                    room["ping"] = smoothedPing;
                    itemChanged = true;
                }
            }

            // 人数变动同步
            QString playerStr = QString("%1/10").arg(players);
            if (room["players"].toString() != playerStr) {
                room["players"] = playerStr;
                itemChanged = true;
            }

            if (itemChanged) {
                m_currentRoomList[i] = room;
                listChanged = true;
            }

            if ((!hostName.isEmpty() && hostName.compare(curHost, Qt::CaseInsensitive) == 0) || (clientIdMatch && !clientId.isEmpty())) {
                if (matchedActiveTitle.isEmpty()) {
                    matchedActiveTitle = rName;
                }
            }

            if (latency > 0 && smoothedPing != latency) {
                DebugHelper::recordTreeLog(logFile, QString("✅ [匹配成功] 索引: [%1] | 房名: \"%2\" | 瞬时值: %3 ms | 平滑均值: %4 ms")
                                                        .arg(i).arg(rName).arg(latency).arg(smoothedPing), 1);
            } else {
                DebugHelper::recordTreeLog(logFile, QString("✅ [匹配成功] 索引: [%1] | 房名: \"%2\" | 延迟更新: %3 ms")
                                                        .arg(i).arg(rName).arg(smoothedPing), 1);
            }
        }
    }

    // 3. 触发列表更新信号
    if (listChanged) {
        publishGameList(m_currentRoomList);
    }

    // 4. 标题同步与终态闭环
    if (!matchedActiveTitle.isEmpty()) {
        DebugHelper::recordTreeLog(logFile, QString("└─ 🚀 [标题同步] 命中当前活动房间，同步大厅标题: \"%1\"")
                                                .arg(matchedActiveTitle), 0, true);
        emit roomNameChanged(matchedActiveTitle);
        IpcManager::instance().updateGlobalConfigToSharedMemory("Bot Infos Updated");
    } else {
        DebugHelper::recordTreeLog(logFile, "└─ ℹ [标题同步] 本次回执未命中当前活动房间，维持现有标题", 0, true);
    }
}

void ClientManager::sendPacket(quint8 packetId, const QByteArray &payload)
{
    const QString logFile = "client_bncs";

    QByteArray packet;
    packet.append(static_cast<char>(0xFF));
    packet.append(static_cast<char>(packetId));
    quint16 len = static_cast<quint16>(payload.size() + 4);
    packet.append(static_cast<char>(len & 0xFF));
    packet.append(static_cast<char>((len >> 8) & 0xFF));
    packet.append(payload);

    m_socket->write(packet);

    QString idHex = QString("0x%1").arg(packetId, 2, 16, QLatin1Char('0')).toUpper();
    DebugHelper::recordTreeLog(logFile, QString("📤 [BNCS 发送] 报文 ID: %1 | 载荷长度: %2 字节 | 封包总长: %3 字节")
                                            .arg(idHex).arg(payload.size()).arg(len), 0, true);
}

void ClientManager::processBNCSPacket(quint8 packetId, const QByteArray &data)
{
    const QString logFile = "client_bncs";
    QString idHex = QString("0x%1").arg(packetId, 2, 16, QLatin1Char('0')).toUpper();

    switch (packetId) {
    case SID_GETADVLISTEX:
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ 识别为房间列表响应 (0x09)，调度进入 handleGameList", 0, true);
        handleGameList(data);
        break;

    case SID_CHATEVENT:
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ 识别为聊天事件报文 (0x0F)，调度进入 handleChatEvent", 0, true);
        handleChatEvent(data);
        break;

    case SID_PING: // SID_PING，立即回发保活
        sendPacket(0x25, data);
        break;

    case SID_GETICONDATA:
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ 识别为战网图标数据响应 (0x2D)，调度进入 handleGetIconData", 0, true);
        handleGetIconData(data);
        break;

    case SID_GETFILETIME:
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ 识别为战网文件时间戳响应 (0x33)，调度进入 handleGetFileTime", 0, true);
        handleGetFileTime(data);
        break;

    case SID_AUTH_INFO:
        handleAuthInfo(data);
        break;
    case SID_AUTH_CHECK:
        DebugHelper::recordTreeLog(logFile, "收到版本校验结果 (0x51)", 0, true);
        handleAuthCheck(data);
        break;

    case SID_AUTH_ACCOUNTCREATE:
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ 识别为账号注册结果 (0x52)，调度进入 handleAccountCreate", 0, true);
        handleAccountCreate(data);
        break;

    case SID_AUTH_ACCOUNTLOGON:
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ 识别为账号登录挑战 (0x53)，调度进入 handleAccountLogon", 0, true);
        handleAccountLogon(data);
        break;

    case SID_AUTH_ACCOUNTLOGONPROOF:
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ 识别为登录证明结果 (0x54)，调度进入 handleLogonProof", 0, true);
        handleLogonProof(data);
        break;

    case SID_SETEMAIL:
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ 识别为设置邮箱响应 (0x59)，调度进入 handleSetEmail", 0, true);
        handleSetEmail(data);
        break;

    default:
        DebugHelper::recordTreeLog(logFile, QString("└─ ❓ 收到未定义或未处理的 BNCS 报文 ID: %1").arg(idHex), 0, true);
        break;
    }
}

void ClientManager::processForwardedBNCSPacket(BNCSPacketID packetId, const QByteArray &data)
{
    const QString logFile = "network_sync";
    QString idHex = QString("0x%1").arg(static_cast<quint8>(packetId), 2, 16, QLatin1Char('0')).toUpper();

    switch (packetId) {
    case SID_GETADVLISTEX: // 0x09
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到游戏列表响应 (0x09)，调度进入 handleGameList", 0, true);
        handleGameList(data);
        break;

    case SID_CHATEVENT:    // 0x0F
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到聊天事件报文 (0x0F)，调度进入 handleChatEvent", 0, true);
        handleChatEvent(data);
        break;

    case SID_AUTH_CHECK: // 0x51
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到版本校验结果 (0x51)，调度进入 handleAuthCheck", 0, true);
        handleAuthCheck(data);
        break;

    case SID_AUTH_ACCOUNTCREATE: // 0x52
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到账号创建结果 (0x52)，调度进入 handleAccountCreate", 0, true);
        handleAccountCreate(data);
        break;

    case SID_AUTH_ACCOUNTLOGONPROOF: // 0x54
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到登录验证结果 (0x54)，调度进入 handleLogonProof", 0, true);
        handleLogonProof(data);
        break;

    case SID_SETEMAIL: // 0x59
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到设置邮箱响应 (0x59)，调度进入 handleSetEmail", 0, true);
        handleSetEmail(data);
        break;

    default:
        DebugHelper::recordTreeLog(logFile, QString("└─ ℹ [IPC转发同步] 收到未做特定分发的报文 ID: %1 (长度: %2 字节)")
                                                .arg(idHex).arg(data.size()), 0, true);
        break;
    }
}

void ClientManager::publishGameList(const QVariantList &roomList)
{
    PERF_FUNCTION();
    PERF_PARAMETER("roomCount", QString::number(roomList.size()));
    if (m_preserveRoomListDuringLogin) {
        DebugHelper::recordTreeLog(
            "game_list",
            "⏸ [重登录列表保护] 认证尚未成功，阻止房间列表模型更新",
            0,
            true);
        return;
    }

    emit gameListUpdated(roomList);
}

bool ClientManager::roomRequiresPassword(const QString &roomName) const
{
    const QString key = roomName.trimmed().toLower();
    if (key.isEmpty()) {
        return false;
    }
    return m_roomPasswords.contains(key) && !m_roomPasswords.value(key).isEmpty();
}

bool ClientManager::verifyRoomPassword(const QString &roomName, const QString &password) const
{
    const QString key = roomName.trimmed().toLower();
    if (key.isEmpty()) {
        return false;
    }
    if (!m_roomPasswords.contains(key)) {
        // 列表里没有缓存密码时，交给服务端最终校验
        return !password.trimmed().isEmpty();
    }
    return m_roomPasswords.value(key) == password;
}

void ClientManager::handleGameList(const QByteArray &data)
{
    PERF_FUNCTION();
    PERF_PARAMETER("payloadSizeBytes", QString::number(data.size()));
    const QString logFile = "game_list";

    const bool preserveRoomListDuringLogin = m_preserveRoomListDuringLogin;
    if (preserveRoomListDuringLogin) {
        DebugHelper::recordTreeLog(
            logFile,
            "🔎 [重登录状态诊断] 认证尚未成功，检查服务器返回状态但保持当前房间模型不变",
            0,
            true);
    }

    /*
    if (m_preserveRoomListDuringLogin) {
        DebugHelper::recordTreeLog(
            logFile,
            "⏸ [重登录列表保护] 认证尚未成功，忽略房间列表响应并保留当前模型",
            0,
            true);
        return;
    }
    */

    // 1. 基础校验 (BNET头部4字节 + 数量4字节)
    int offset = (data.startsWith("\xFF\x09")) ? 4 : 0;
    if (data.size() < offset + 4) {
        /*
        if (m_roomListLocked) {
            DebugHelper::recordTreeLog(logFile, "🔒 [重登录列表保护] 收到截断响应，继续保留当前列表", 0, true);
            return;
        }
        */
        DebugHelper::recordTreeLog(logFile, QString("⚠ [房间查询] 收到异常截断数据包 (长度: %1 < %2 字节)，强制清空列表")
                                                .arg(data.size()).arg(offset + 4), 0, true);
        if (!preserveRoomListDuringLogin) {
            m_currentRoomList.clear();
            publishGameList(m_currentRoomList);
        }
        return;
    }

    // 2. 获取房间总数
    quint32 count = qFromLittleEndian<quint32>(data.constData() + offset);
    if (!preserveRoomListDuringLogin && m_currentFilter == GameFilter::WaitingOnly) {
        if (count == m_waitingGameListLimit) {
            m_waitingGameListLimit += 20;
            DebugHelper::recordTreeLog(
                logFile,
                QString("📈 [房间查询] 等待列表返回数量达到请求上限 %1，下次请求上限调整为 %2")
                    .arg(count)
                    .arg(m_waitingGameListLimit),
                0,
                true);
        } else if (count < m_waitingGameListLimit && m_waitingGameListLimit > 20) {
            m_waitingGameListLimit -= 20;
            DebugHelper::recordTreeLog(
                logFile,
                QString("📉 [房间查询] 等待列表返回数量 %1 低于请求上限，下次请求上限调整为 %2")
                    .arg(count)
                    .arg(m_waitingGameListLimit),
                0,
                true);
        }
    }
    if (count == 0) {
        if (preserveRoomListDuringLogin) {
            DebugHelper::recordTreeLog(logFile, "⏸ [重登录状态诊断] 服务器返回空列表；仅记录，不清空当前房间模型", 0, true);
        } else {
            m_currentRoomList.clear();
            m_roomPasswords.clear();
            publishGameList(m_currentRoomList);
            DebugHelper::recordTreeLog(logFile, "ℹ [房间查询] 服务器返回列表为空 (Count: 0)，已清空并通知 UI 刷新", 0, true);
        }
        return;
    }

    if (!preserveRoomListDuringLogin) {
        m_roomPasswords.clear();
    }

    int currentPos = offset + 4;

    int waitingCount       = 0;  // 0x00 / 0x01 / 0x04 / 0x05   : 房间中等待
    int startedCount       = 0;  // 0x08                        : 游戏已开始
    int fullCount          = 0;  // 0x02                        : 房间满员
    int closedCount        = 0;  // 0x20                        : 已关闭
    int otherCount         = 0;  // 未知 / 异常状态码

    // 3. 树状根节点展开
    DebugHelper::recordTreeLog(logFile, QString("┌─ 📋 [房间列表解析] 发现房间: %1 个 (数据包长: %2 字节)")
                                            .arg(count).arg(data.size()), 0);

    QVariantList roomListForQml;
    QSet<QString> currentBatchRoomKeys; // 用于追踪当前批次所有活跃房间

    // 安全读取以 \0 结尾的字符串
    auto readString = [&](int &pos) -> QByteArray {
        if (pos >= data.size()) return QByteArray();
        int start = pos;
        while (pos < data.size() && data.at(pos) != '\0') pos++;
        QByteArray res = data.mid(start, pos - start);
        if (pos < data.size()) pos++; // 安全跳过 \0
        return res;
    };

    // 4. 循环解析每个游戏条目
    for (quint32 i = 0; i < count; ++i) {
        // 固定头部长度检查 (32 字节)
        if (currentPos + 32 > data.size()) {
            DebugHelper::recordTreeLog(logFile, QString("├─ ⚠ 数据提前截断，无法解析第 %1 个房间头部").arg(i + 1), 1);
            break;
        }

        const char *headerPtr = data.constData() + currentPos;

        // --- A. 解析固定头部 ---
        quint16 rawPort = 0;
        memcpy(&rawPort, headerPtr + 10, sizeof(quint16));
        quint16 port   = qFromBigEndian<quint16>(rawPort);
        quint32 status = qFromLittleEndian<quint32>(headerPtr + 24);

        QString ipStr = QString("%1.%2.%3.%4")
                            .arg(static_cast<quint8>(headerPtr[12]))
                            .arg(static_cast<quint8>(headerPtr[13]))
                            .arg(static_cast<quint8>(headerPtr[14]))
                            .arg(static_cast<quint8>(headerPtr[15]));

        currentPos += 32;

        // --- B. 解析变长字符串 ---
        QString roomName   = QString::fromLocal8Bit(readString(currentPos)).trimmed();
        QString roomPass   = QString::fromLocal8Bit(readString(currentPos)).trimmed();
        QByteArray statRaw = readString(currentPos);

        RoomStatus roomStatus = parseStatus(status);

        if (roomStatus == RoomStatus::Waiting) {
            bool previouslyReportedStarted = false;
            for (const QVariant &previousRoomValue : qAsConst(m_currentRoomList)) {
                const QVariantMap previousRoom = previousRoomValue.toMap();
                if (previousRoom.value("name").toString() == roomName
                        && previousRoom.value("isStarted").toBool()) {
                    previouslyReportedStarted = true;
                    DebugHelper::recordTreeLog(
                        logFile,
                        QString("⚠ [服务器房间状态回退] 房间[%1]当前解析为等待中，但此前服务器回报为游戏中；本次原始状态=0x%2，房主=[%3]，认证保护=%4")
                            .arg(roomName)
                            .arg(status, 8, 16, QLatin1Char('0'))
                            .arg(previousRoom.value("host").toString())
                            .arg(preserveRoomListDuringLogin ? "是" : "否"),
                        0,
                        true);
                    break;
                }
            }
            if (!previouslyReportedStarted && preserveRoomListDuringLogin) {
                DebugHelper::recordTreeLog(
                    logFile,
                    QString("🔎 [服务器等待状态回执] 房间[%1]原始状态=0x%2，解析为等待中；认证保护=%3")
                        .arg(roomName)
                        .arg(status, 8, 16, QLatin1Char('0'))
                        .arg(preserveRoomListDuringLogin ? "是" : "否"),
                    0,
                    true);
            }
        }

        // 统计计数与文本
        switch (roomStatus) {
        case RoomStatus::Waiting:
            waitingCount++;
            break;
        case RoomStatus::Started:
            startedCount++;
            break;
        case RoomStatus::Full:
            fullCount++;
            break;
        case RoomStatus::Closed:
            closedCount++;
            break;
        default:
            otherCount++;
            break;
        }

        QString statusString = statusToString(roomStatus);

        // 根据当前过滤模式进行过滤拦截
        if (m_currentFilter == GameFilter::WaitingOnly) {
            // 等待中：只保留 等待中 和 房间已满（未开局）
            if (roomStatus != RoomStatus::Waiting && roomStatus != RoomStatus::Full) {
                continue; // 过滤掉已开局/已关闭的房间，不推给 UI
            }
        } else if (m_currentFilter == GameFilter::StartedOnly) {
            // 游戏中：只保留 已开始
            if (roomStatus != RoomStatus::Started) {
                continue; // 过滤掉未开局的房间
            }
        }
        // 如果是 GameFilter::All，则不过滤，全部放行

        // --- C. 初始化房间信息结构 ---
        RoomInfo room;
        room.id       = static_cast<quint32>(qHash(roomName) & 0x7FFFFFFF);
        if (room.id == 0) room.id = i + 1;

        room.name     = roomName;
        room.passWord = roomPass;
        room.ip       = ipStr;
        room.port     = port;
        room.mode     = extractModeFromName(roomName);
        room.status   = statusString;

        // --- D. 安全解析 StatString ---
        if (statRaw.size() > 9) {
            int freeSlots = statRaw.at(0) - '0';
            room.players  = QString("%1/10").arg(qMax(0, 10 - freeSlots));

            QByteArray decoded = decodeStatString(statRaw.mid(9));
            if (decoded.size() > 13) {
                int p = 13;
                // 提取地图名
                QByteArray mapPath;
                while (p < decoded.size() && decoded.at(p) != '\0') {
                    mapPath.append(decoded.at(p++));
                }
                room.map = QString::fromLocal8Bit(mapPath).section('\\', -1).trimmed();

                // 安全跳过 \0 提取房主名
                if (p < decoded.size() && decoded.at(p) == '\0') {
                    p++;
                }

                QByteArray hostName;
                while (p < decoded.size() && decoded.at(p) != '\0') {
                    hostName.append(decoded.at(p++));
                }
                room.host = QString::fromLocal8Bit(hostName).trimmed();
            }
        }

        // --- 智能 IP 纠偏与详细诊断 ---
        bool botMatched     = false;
        bool isLocal = false;

        for (const BotInfo &bot : qAsConst(m_cachedBotInfos)) {
            bool portMatch = (bot.port > 0 && bot.port == room.port);
            bool hostMatch = (!bot.hostName.isEmpty() && bot.hostName.compare(room.host, Qt::CaseInsensitive) == 0);
            bool nameMatch = (!bot.roomName.isEmpty() && bot.roomName.compare(room.name, Qt::CaseInsensitive) == 0);

            // 端口一致但房主/房名冲突
            if (portMatch && (!hostMatch || !nameMatch)) {
                DebugHelper::recordTreeLog(logFile, QString("┌─ ⚠ [Bot匹配预警] 发现端口重合但元信息不匹配 (Port: %1)").arg(room.port), 1);
                DebugHelper::recordTreeLog(logFile, QString("│   ├─ 候选 Bot : [%1] (状态: %2)").arg(bot.userName, NetworkManager::instance().botStateToString(bot.botState)), 2);
                DebugHelper::recordTreeLog(logFile, QString("│   ├─ 房主比对 : 房间=[%1] vs Bot=[%2] -> [%3]")
                                                        .arg(room.host, bot.hostName, hostMatch ? "✅一致" : "❌冲突"), 2);
                DebugHelper::recordTreeLog(logFile, QString("│   └─ 房名比对 : 房间=[%1] vs Bot=[%2] -> [%3]")
                                                        .arg(room.name, bot.roomName, nameMatch ? "✅一致" : "❌冲突"), 2, true);
            }

            // 三项元信息精确命中
            if (portMatch && hostMatch && nameMatch) {
                botMatched     = true;
                isLocal = bot.isLocal;
                room.server = bot.serverName;
                DebugHelper::recordTreeLog(logFile,
                    QString("├─ [服务器标签诊断] 房间[%1] 房主[%2] 端口[%3] 广播IP[%4] 命中Bot[%5] 标签=[%6]")
                        .arg(room.name, room.host).arg(room.port)
                        .arg(ipStr, bot.userName,
                             bot.serverName.isEmpty() ? QStringLiteral("<空>") : bot.serverName), 1);

                DebugHelper::recordTreeLog(logFile, QString("┌─ 🎯 [Bot节点精确命中] 房间 \"%1\" 匹配到关联机器人").arg(room.name), 1);
                DebugHelper::recordTreeLog(logFile, QString("│   ├─ 🤖 目标 Bot   : %1 (当前状态: %2)").arg(bot.userName, NetworkManager::instance().botStateToString(bot.botState)), 2);
                DebugHelper::recordTreeLog(logFile, QString("│   ├─ 👑 房主绑定   : %1 (校验通过: %2)").arg(bot.hostName, room.host), 2);
                DebugHelper::recordTreeLog(logFile, QString("│   ├─ 🔌 监听端口   : %1 (与房间一致)").arg(bot.port), 2);
                DebugHelper::recordTreeLog(logFile, QString("│   ├─ 📍 节点属性   : %1 (isLocal=%2 | 上报时间: %3)")
                                                        .arg(bot.isLocal ? "🏠 局域网/内网节点" : "🌐 公网独立节点", bot.isLocal ? "true" : "false", bot.updateTime.toString("HH:mm:ss.zzz")), 2);

                // 执行局域网 IP 纠偏
                if (bot.isLocal && !bot.address.isEmpty()) {
                    QString oldIp = ipStr;
                    ipStr = bot.address;

                    DebugHelper::recordTreeLog(logFile, QString("│   ├─ 🔄 纠偏动作   : 执行公网 IP 替换 (标记为局域网地址)"), 2);
                    DebugHelper::recordTreeLog(logFile, QString("│   └─ 🚀 最终端点   : %1:%2 ➔ 【%3:%4】(局域网直连)")
                                                            .arg(oldIp).arg(room.port).arg(ipStr).arg(bot.port), 2, true);

                    // 同步至共享内存（供魔兽争霸3底层 DLL 的 Hook 模块重定向使用）
                    auto *sharedData = IpcManager::instance().m_pSharedData;
                    if (sharedData) {
                        sharedData->enable_connect_redirect = true;

                        // 1. 字符串格式 IP (例如 "192.168.1.100")
                        qstrncpy(sharedData->redirect_ip, bot.address.toUtf8().constData(), sizeof(sharedData->redirect_ip));

                        // 2. 二进制网络字节序 DWORD 格式 IP (等价于 inet_addr / in_addr.s_addr)
                        QHostAddress hostAddr(bot.address);
                        sharedData->redirect_ip_dword = qToBigEndian(hostAddr.toIPv4Address());

                        // 3. 目标端口与过滤端口
                        sharedData->redirect_port = bot.port;

                        DebugHelper::recordTreeLog(logFile, QString("│   ├─ 🔗 [共享内存] 已同步局域网重定向端点"), 2);
                        DebugHelper::recordTreeLog(logFile, QString("│   │   ├─ Redirect IP   : %1 (DWORD: 0x%2)").arg(sharedData->redirect_ip, QString::number(sharedData->redirect_ip_dword, 16).toUpper()), 3);
                        DebugHelper::recordTreeLog(logFile, QString("│   │   ├─ Redirect Port : %1").arg(sharedData->redirect_port), 3);
                        DebugHelper::recordTreeLog(logFile, QString("│   │   └─ Redirect State: 已激活 (enable=true)"), 3, true);
                    } else {
                        DebugHelper::recordTreeLog(logFile, "│   ├─ ⚠ [共享内存] IpcManager::m_pSharedData 为空，跳过重定向同步", 2, true);
                    }

                } else {
                    DebugHelper::recordTreeLog(logFile, QString("│   └─ ℹ 纠偏跳过   : 节点非局域网模式或地址为空，维持原公网 IP [%1:%2]")
                                                            .arg(ipStr).arg(room.port), 2, true);
                }
                break;
            }
        }

        if (!botMatched) {
            const QString mappedRoomServer = GlobalConfig::instance().serverNameForAddress(ipStr);
            room.server = mappedRoomServer;
            DebugHelper::recordTreeLog(logFile,
                QString("├─ [服务器标签诊断] 房间[%1] 房主[%2] 端口[%3] 广播IP[%4] 未命中 Bot 缓存[%5]；本地 IP 映射=[%6]")
                    .arg(room.name, room.host).arg(room.port).arg(ipStr).arg(m_cachedBotInfos.size())
                    .arg(mappedRoomServer.isEmpty() ? QStringLiteral("<未命中>") : mappedRoomServer), 1);
            // 如果原生 IP 属于 192.168.x.x / 10.x.x.x / 127.0.0.1，判定为局域网
            isLocal = NetworkManager::instance().isPrivateOrLocalIp(ipStr);

            if (!m_cachedBotInfos.isEmpty()) {
                DebugHelper::recordTreeLog(logFile, QString("├─ ℹ [Bot比对] 未匹配到托管 Bot (房间: \"%1\", 房主: \"%2\", 端口: %3) | 保持原生端点: %4:%3 (isLocal=%5)")
                                                        .arg(room.name, room.host).arg(room.port).arg(ipStr, isLocal ? "true" : "false"), 1);
            }
        }

        room.ip             = ipStr;
        room.isLocal        = isLocal;

        // --- E. 接入 PingHelper 继承平滑 Ping 并提取 ---
        QString roomKey = PingHelper::instance().makeRoomKey(room.name, room.host);
        currentBatchRoomKeys.insert(roomKey);

        int currentPing = PingHelper::instance().getRoomPing(room.name, room.host, 0);
        QString pingDisplay = (currentPing > 0) ? QString("%1 ms").arg(currentPing) : "待探测 (0 ms)";

        // --- F. 输出包含 Ping 信息的树状分支日志 ---
        DebugHelper::recordTreeLog(logFile, QString("├─ 🏠 房名: %1 | 👤 房主: %2 | 🗺 地图: %3 | 👥 人数: %4 | ⚡ 延迟: %5 | 🌐 端点: %6:%7 (%8)")
                                                .arg(room.name.isEmpty() ? "空" : room.name, room.host.isEmpty() ? "(未知)" : room.host, room.map.isEmpty() ? "(未知)" : room.map, room.players, pingDisplay, room.ip)
                                                .arg(room.port).arg(room.isLocal ? "🏠 局域网" : "🌐 公网"), 1);

        // --- G. 构造 QML 传输字典 ---
        QVariantMap qmlMap;
        qmlMap["id"]             = room.id;
        qmlMap["name"]           = room.name;
        qmlMap["host"]           = room.host;
        qmlMap["map"]            = room.map;
        qmlMap["mode"]           = room.mode;
        qmlMap["players"]        = room.players;
        qmlMap["status"]         = room.status;
        qmlMap["ip"]             = room.ip;
        qmlMap["port"]           = room.port;
        qmlMap["server"]         = room.server.isEmpty() ? "—" : room.server;
        qmlMap["isLocal"]        = room.isLocal;
        qmlMap["isStarted"]      = (roomStatus == RoomStatus::Started);
        DebugHelper::recordTreeLog(logFile,
            QString("📤 [服务器标签诊断] QML 房间[%1] 房主[%2] 服务器列=[%3]")
                .arg(room.name, room.host, qmlMap["server"].toString()), 0, true);
        qmlMap["hasPassword"]    = !room.passWord.isEmpty();
        qmlMap["ping"]           = currentPing;
        roomListForQml.append(qmlMap);

        const QString passwordKey = room.name.trimmed().toLower();
        if (!passwordKey.isEmpty()) {
            if (room.passWord.isEmpty()) {
                m_roomPasswords.remove(passwordKey);
            } else {
                m_roomPasswords.insert(passwordKey, room.passWord);
            }
        }

        QString filterModeStr = (m_currentFilter == GameFilter::WaitingOnly) ? "仅等待中" :
                                    (m_currentFilter == GameFilter::StartedOnly) ? "仅已开始" : "全部模式";

        DebugHelper::recordTreeLog(logFile, "==================== 📋 [房间列表回执诊断] ====================", 0);
        DebugHelper::recordTreeLog(logFile, QString("│ 🎯 客户端请求过滤 : 【%1】").arg(filterModeStr), 1);
        DebugHelper::recordTreeLog(logFile, QString("│ 📦 服务器返回总计 : %1 间").arg(count), 1);
        DebugHelper::recordTreeLog(logFile, QString("│ ├─ ⏳ 房间中等待 (Bit & 0x04) : %1 间").arg(waitingCount), 1);
        DebugHelper::recordTreeLog(logFile, QString("│ ├─ ⚔ 游戏中/已开局 (Bit & 0x08) : %1 间").arg(startedCount), 1);
        DebugHelper::recordTreeLog(logFile, QString("│ ├─ 🈵 人数已满房间 (Bit & 0x02) : %1 间").arg(fullCount), 1);
        if (closedCount > 0) {
            DebugHelper::recordTreeLog(logFile, QString("│ ├─ 🚪 即将关闭房间 (Bit & 0x20) : %1 间").arg(closedCount), 1);
        }
        DebugHelper::recordTreeLog(logFile, QString("│ └─ ❓ 其它未知状态             : %1 间").arg(otherCount), 1);
        DebugHelper::recordTreeLog(logFile, "================================================================", 0, true);

        // 发送延迟探测
        if (!preserveRoomListDuringLogin && !room.ip.isEmpty()) {
            quint16 srvPort = GlobalConfig::instance().serverPort();
            NetworkManager::instance().sendRoomPing(room.host, QString(), room.ip, srvPort, room.name);
        }
    }

    if (preserveRoomListDuringLogin) {
        DebugHelper::recordTreeLog(
            logFile,
            QString("⏸ [重登录状态诊断] 已解析服务器返回的 %1 间房间，但保留当前 %2 间房间模型")
                .arg(roomListForQml.size())
                .arg(m_currentRoomList.size()),
            0,
            true);
        return;
    }

    m_currentRoomList = roomListForQml;
    publishGameList(roomListForQml);

    DebugHelper::recordTreeLog(logFile, QString("└─ ✅ 房间列表更新完成，已广播 gameListUpdated 信号 (有效载入: %1 间)")
                                            .arg(roomListForQml.size()), 0, true);
}

void ClientManager::handleChatEvent(const QByteArray &data)
{
    if (data.size() < 12) return;

    const QString logFile = "client_chat";

    QDataStream in(data);
    in.setByteOrder(QDataStream::LittleEndian);

    quint32 eventId;
    in >> eventId;
    quint32 userFlags;
    in >> userFlags;
    quint32 ping;
    in >> ping;

    int offset = 12;
    auto readStr = [&](int &off) -> QString {
        int start = off;
        while (off < data.size() && data.at(off) != '\0') off++;
        QByteArray res = data.mid(start, off - start);
        if (off < data.size()) off++;
        return QString::fromUtf8(res);
    };

    QString sender = readStr(offset);
    QString text   = readStr(offset);

    // 1. 解析战网经典事件类型
    QString eventDesc;
    switch (eventId) {
    case 0x01: eventDesc = "用户展现 (SHOWUSER)"; break;
    case 0x02: eventDesc = "进入频道 (JOIN)"; break;
    case 0x03: eventDesc = "离开频道 (LEAVE)"; break;
    case 0x04: eventDesc = "收到私聊 (WHISPER)"; break;
    case 0x05: eventDesc = "频道发言 (TALK)"; break;
    case 0x06: eventDesc = "系统广播 (BROADCAST)"; break;
    case 0x07: eventDesc = "加入频道 (CHANNEL)"; break;
    case 0x0A: eventDesc = "发送私聊回显 (WHISPER_SENT)"; break;
    case 0x0D: eventDesc = "系统通知 (INFO)"; break;
    case 0x0E: eventDesc = "系统错误 (ERROR)"; break;
    case 0x17: eventDesc = "动作表情 (EMOTE)"; break;
    default:   eventDesc = QString("未知事件 (0x%1)").arg(eventId, 2, 16, QLatin1Char('0')).toUpper(); break;
    }

    // 2. 规范树状日志闭环
    DebugHelper::recordTreeLog(logFile, QString("┌─ 💬 [大厅聊天事件] %1 (EventID: 0x%2)")
                                            .arg(eventDesc).arg(eventId, 2, 16, QLatin1Char('0')).toUpper(), 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 👤 发言来源: %1 | 🏓 延迟: %2 ms | 🚩 标志: 0x%3")
                                            .arg(sender.isEmpty() ? "(系统)" : sender)
                                            .arg(ping)
                                            .arg(userFlags, 8, 16, QLatin1Char('0')).toUpper(), 1);
    DebugHelper::recordTreeLog(logFile, QString("└─ 📝 文本内容: \"%1\"").arg(text), 0, true);
}

void ClientManager::handleGetIconData(const QByteArray &data)
{
    const QString logFile = QStringLiteral("client_auth");
    if (data.size() < 9) {
        DebugHelper::recordTreeLog(logFile, QString("⚠ [SID_GETICONDATA 0x2D] 响应长度不足: %1").arg(data.size()), 0, true);
        return;
    }

    const quint64 fileTime = qFromLittleEndian<quint64>(data.constData());
    int endIdx = data.indexOf('\0', 8);
    if (endIdx < 0) {
        endIdx = data.size();
    }
    QString fileName = QString::fromLatin1(data.mid(8, endIdx - 8)).trimmed();
    if (fileName.isEmpty() && fileTime != 0) {
        fileName = QStringLiteral("icons-WAR3.bni");
    }

    DebugHelper::recordTreeLog(
        logFile,
        QString("📥 [SID_GETICONDATA 0x2D] File=%1 | FileTime=0x%2")
            .arg(fileName.isEmpty() ? QStringLiteral("<空>") : fileName)
            .arg(fileTime, 16, 16, QLatin1Char('0')),
        0, true);

    if (!fileName.isEmpty()) {
        ensureBnetFileCached(fileName, fileTime, true);
    }
}

void ClientManager::handleGetFileTime(const QByteArray &data)
{
    const QString logFile = QStringLiteral("client_auth");
    if (data.size() < 17) {
        DebugHelper::recordTreeLog(logFile, QString("⚠ [SID_GETFILETIME 0x33] 响应长度不足: %1").arg(data.size()), 0, true);
        return;
    }

    const quint32 requestId = qFromLittleEndian<quint32>(data.constData());
    const quint64 fileTime = qFromLittleEndian<quint64>(data.constData() + 8);
    int endIdx = data.indexOf('\0', 16);
    if (endIdx < 0) {
        endIdx = data.size();
    }
    const QString fileName = QString::fromLatin1(data.mid(16, endIdx - 16)).trimmed();

    DebugHelper::recordTreeLog(
        logFile,
        QString("📥 [SID_GETFILETIME 0x33] RequestId=0x%1 | File=%2 | FileTime=0x%3")
            .arg(requestId, 8, 16, QLatin1Char('0'))
            .arg(fileName.isEmpty() ? QStringLiteral("<空>") : fileName)
            .arg(fileTime, 16, 16, QLatin1Char('0')),
        0, true);

    if (!fileName.isEmpty()) {
        ensureBnetFileCached(fileName, fileTime, true);
    }
}

void ClientManager::handleAuthInfo(const QByteArray &data)
{
    const QString logFile = "client_auth";

    if (m_authState != AuthState::AwaitInfo) return;
    if (data.size() < 20) {
        failAuthentication(tr("服务器挑战报文不完整"));
        return;
    }

    // 1. 生成本地 Client Token 并读取服务端挑战头部字段
    m_clientToken = QRandomGenerator::global()->generate();
    m_logonType = qFromLittleEndian<quint32>(data.constData());
    m_serverToken = qFromLittleEndian<quint32>(data.constData() + 4);

    // 2. 使用所选版本核心文件构建唯一的权威 SID_AUTH_CHECK (0x51) 响应
    BnetVersionCheckHelper::Result result;
    if (!BnetVersionCheckHelper::buildResponse(data, SettingsManager::instance().getGamePath(),
                                         m_authGameVersion, m_clientToken, result)) {
        failAuthentication(tr("版本校验失败：%1").arg(result.error));
        if (result.error == QStringLiteral("请先设置游戏安装路径")) {
            emit MainUIFunction::instance().switchToSetPath();
        }
        return;
    }

    DebugHelper::recordTreeLog(logFile, QString("├─ 📥 [服务端挑战参数] LogonType: %1 | ServerToken: 0x%2 | ClientToken: 0x%3")
                                            .arg(m_logonType)
                                            .arg(QString::number(m_serverToken, 16).toUpper())
                                            .arg(QString::number(m_clientToken, 16).toUpper()), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📂 [版本校验 MPQ] File: %1 | FileTime: 0x%2 | Formula: %3")
                                            .arg(result.mpqFileName)
                                            .arg(result.mpqFileTime, 16, 16, QLatin1Char('0'))
                                            .arg(result.formula), 1);

    // 3. 登录阶段提前检查并预下载 CheckRevision MPQ 至 bncache.dat
    ensureBnetFileCached(result.mpqFileName, result.mpqFileTime, false);

    DebugHelper::recordTreeLog(logFile,
                               QString("└─ 🚀 发送 SID_AUTH_CHECK (0x51)：Version=0x%1 | Checksum=0x%2")
                                   .arg(result.version, 8, 16, QLatin1Char('0'))
                                   .arg(result.checksum, 8, 16, QLatin1Char('0')), 0, true);
    m_authState = AuthState::AwaitCheck;
    sendPacket(0x51, result.payload);
}

void ClientManager::handleAuthCheck(const QByteArray &data)
{
    if (m_authState != AuthState::AwaitCheck) return;
    if (data.size() < 4) {
        failAuthentication(tr("版本校验回复不完整"));
        return;
    }
    const quint32 status = qFromLittleEndian<quint32>(data.constData());
    if (status != 0) {
        failAuthentication(tr("服务器拒绝游戏版本，错误码：0x%1").arg(status, 8, 16, QLatin1Char('0')));
        return;
    }
    DebugHelper::recordTreeLog("client_auth",
                               "版本校验通过 (0x51)，开始账号认证", 0, true);
    if (!m_isRegistering) {
        // 提前查询并预缓存战网配置与图标文件，避免进游戏首次登录触发 BNFTP 下载
        requestBnetFileTime(QStringLiteral("bnserver-WAR3.ini"), 0x80000007u);
        requestBnetIconData();
    }
    m_authState = AuthState::AwaitAccount;
    beginAccountAuthentication();
}

void ClientManager::handleAccountCreate(const QByteArray &data)
{
    if (m_authState != AuthState::AwaitAccount || !m_isRegistering) return;
    if (data.size() < 4) return;

    const QString logFile = "client_auth";
    quint32 status = qFromLittleEndian<quint32>(*((const quint32*)data.data()));

    DebugHelper::recordTreeLog(logFile, QString("┌─ 🏁 [注册终态] 收到服务端账号创建回执 (Status: 0x%1)")
                                            .arg(status, 2, 16, QChar('0')).toUpper(), 0);

    if (status == 0) {
        DebugHelper::recordTreeLog(logFile, "└─ 🎉 战网账号注册成功！", 0, true);
        emit registerResult(true, tr("注册成功"));
    } else {
        DebugHelper::recordTreeLog(logFile, QString("└─ ❌ 注册失败: 账号已存在或服务器拒绝 (Status: 0x%1)")
                                                .arg(status, 2, 16, QChar('0')).toUpper(), 0, true);
        emit registerResult(false, tr("账号已存在"));
    }
}

void ClientManager::handleAccountLogon(const QByteArray &data)
{
    if (m_authState != AuthState::AwaitAccount || m_isRegistering) return;
    if (data.size() < 68) return;

    const QString logFile = "client_auth";

    QDataStream in(data);
    in.setByteOrder(QDataStream::LittleEndian);
    quint32 status;
    in >> status;

    if (status != 0) {
        QString err = tr("账号错误 (0x%1)").arg(status, 2, 16, QChar('0'));
        DebugHelper::recordTreeLog(logFile, "┌─ ❌ [SRP 阶段二失败] 服务端拒绝登录挑战", 0);
        DebugHelper::recordTreeLog(logFile, QString("└─ 🛑 状态码: 0x%1 (%2)")
                                                .arg(status, 2, 16, QChar('0')).arg(err), 0, true);

        emit loginResult(false, err);
        return;
    }

    if (!m_srp) {
        DebugHelper::recordTreeLog(logFile, "❌ [SRP 错误] 本地 SRP3 上下文指针为空，无法计算证明", 0, true);
        emit loginResult(false, tr("本地认证上下文失效"));
        return;
    }

    QByteArray s_bytes = data.mid(4, 32);
    QByteArray B_bytes = data.mid(36, 32);

    DebugHelper::recordTreeLog(logFile, "┌─ ⚙ [SRP 握手阶段二] 收到服务端安全挑战 (0x53 回执)", 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📥 提取 Salt (前导 Hex): %1...").arg(QString(s_bytes.left(8).toHex().toUpper())), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📥 提取服务端公钥 B (前导 Hex): %1...").arg(QString(B_bytes.left(8).toHex().toUpper())), 1);

    m_srp->setSalt(BigInt((const unsigned char*)s_bytes.constData(), 32, 4, false));
    BigInt B_val((const unsigned char*)B_bytes.constData(), 32, 1, false);

    BigInt K  = m_srp->getHashedClientSecret(B_val);
    BigInt A  = m_srp->getClientSessionPublicKey();
    BigInt M1 = m_srp->getClientPasswordProof(A, B_val, K);

    QByteArray payload;
    payload.append(M1.toByteArray(20, 1, false));
    payload.append(QByteArray(20, 0));

    DebugHelper::recordTreeLog(logFile, "├─ 💎 会话密钥 K 与密码凭据证明 M1 已成功计算", 1);
    DebugHelper::recordTreeLog(logFile, "└─ 🚀 发送 M1 证明响应 (SID_AUTH_ACCOUNTLOGONPROOF 0x54)", 0, true);

    m_authState = AuthState::AwaitProof;
    sendPacket(0x54, payload);
}

void ClientManager::handleLogonProof(const QByteArray &data)
{
    if (m_authState != AuthState::AwaitProof) return;
    if (data.size() < 4) return;

    const QString logFile = "client_auth";
    quint32 status = qFromLittleEndian<quint32>(*((const quint32*)data.data()));

    DebugHelper::recordTreeLog(logFile, QString("┌─ 🏁 [登录终态] 收到服务端密码证明结果 (Status: 0x%1)")
                                            .arg(status, 2, 16, QChar('0')).toUpper(), 0);

    if (status == 0x00) {
        // 1. 完全正常的已验证账号
        m_authState = AuthState::Authenticated;
        m_preserveRoomListDuringLogin = false;
        DebugHelper::recordTreeLog(logFile, "└─ 🎉 登录证明核验通过，认证成功！已开启游戏列表自动刷新", 0, true);
        
        setAutoRefresh(true);
        // requestGameList();
        emit loginResult(true, tr("登录成功"));

    } else if (status == 0x0E) {
        // 2. 状态码 0x0E：允许登录，但提示邮箱尚未验证/绑定
        m_authState = AuthState::Authenticated;
        m_preserveRoomListDuringLogin = false;
        DebugHelper::recordTreeLog(logFile, "└─ ⚠ [邮箱警告] 服务端返回 0x0E：该账号尚未绑定或验证邮箱！", 0, true);
        
        setAutoRefresh(true);
        // requestGameList();
        emit loginResult(true, tr("登录成功"));

        // 发射信号通知 QML 弹出黄色警告
        emit emailVerificationRequired(tr("当前账号尚未绑定或验证邮箱，请及时完成邮箱绑定以保障游戏启动！"));

    } else {
        // 3. 密码错误或其他异常
        DebugHelper::recordTreeLog(logFile, QString("└─ ❌ 证明核验失败: 密码错误或算法不匹配 (Status: 0x%1)")
                                                .arg(status, 2, 16, QChar('0')).toUpper(), 0, true);
        emit loginResult(false, tr("密码错误"));
    }
}

void ClientManager::handleSetEmail(const QByteArray &data)
{
    const QString logFile = "client_auth";

    bool success = false;

    if (data.isEmpty()) {
        success = true;
    } else if (data.size() >= 4) {
        quint32 status = qFromLittleEndian<quint32>(*((const quint32*)data.data()));
        success = (status == 0x00);
    }

    DebugHelper::recordTreeLog(logFile, QString("┌─ 🏁 [设置邮箱回执] 收到服务端 S>C 0x59 报文 (载荷长度: %1 字节)")
                                            .arg(data.size()), 0);

    if (success) {
        DebugHelper::recordTreeLog(logFile, "└─ 🎉 战网邮箱绑定/设置成功！", 0, true);
        emit setEmailResult(true, tr("邮箱绑定成功"));
    } else {
        DebugHelper::recordTreeLog(logFile, "└─ ❌ 设置邮箱失败 (服务器返回错误)", 0, true);
        emit setEmailResult(false, tr("设置邮箱失败"));
    }
}

void ClientManager::failAuthentication(const QString &message)
{
    m_authState = AuthState::Disconnected;
    m_gameListUpdateTimer->stop();
    m_roomPingRefreshTimer->stop();
    m_socket->abort();
    DebugHelper::recordTreeLog("client_auth", message, 0, true);
    emit statusChanged(message);
    if (m_isRegistering) emit registerResult(false, message);
    else emit loginResult(false, message);
}

void ClientManager::beginAccountAuthentication()
{
    const QString logFile = "client_auth";
    if (m_isRegistering) {
        DebugHelper::recordTreeLog(logFile, "├─ 📋 执行分支: 账号注册流程 (SID_AUTH_ACCOUNTCREATE 0x52)", 1);

        // 1. 生成 32 字节的随机 Salt (盐值)
        QByteArray s_bytes(32, 0);
        for (int i = 0; i < 32; ++i) {
            s_bytes[i] = static_cast<char>(QRandomGenerator::global()->generate() & 0xFF);
        }

        // 2. 将密码放入 32 字节的 Verifier 缓冲区
        QByteArray v_bytes(32, 0);
        QByteArray passRaw = m_pass.toLatin1();
        int copyLen = qMin(passRaw.size(), 32);
        memcpy(v_bytes.data(), passRaw.constData(), copyLen);

        // 3. 构造 Payload (Salt[32] + Verifier[32] + Username\0)
        QByteArray payload;
        payload.append(s_bytes);
        payload.append(v_bytes);

        // 用户名转小写并去除空格
        QByteArray userBytes = m_user.toLower().trimmed().toUtf8();
        payload.append(userBytes);
        payload.append('\0');

        DebugHelper::recordTreeLog(logFile, QString("├─ 🎲 随机盐值 (Salt 前导 Hex): %1...")
                                                .arg(QString(s_bytes.left(8).toHex().toUpper())), 1);
        DebugHelper::recordTreeLog(logFile, QString("├─ 🔑 密码凭据安全载入: 已注入 Verifier 缓冲区 (长度: %1 字节, 明文脱敏)")
                                                .arg(copyLen), 1);
        DebugHelper::recordTreeLog(logFile, QString("└─ 🚀 下发注册报文 0x52 (用户: %1)").arg(QString::fromUtf8(userBytes)), 0, true);

        sendPacket(0x52, payload);

    } else {
        DebugHelper::recordTreeLog(logFile, "├─ 📋 执行分支: 发起 SRP 第一阶段密钥协商 (SID_AUTH_ACCOUNTLOGON 0x53)", 1);

        if (m_srp) delete m_srp;
        m_srp = new BnetSRP3(m_user, m_pass);

        BigInt A = m_srp->getClientSessionPublicKey();
        QByteArray payload;
        payload.append(A.toByteArray(32, 1, false));
        payload.append(m_user.toUtf8());
        payload.append('\0');

        DebugHelper::recordTreeLog(logFile, QString("├─ 🔑 客户端公钥 A (前导 Hex): %1...")
                                                .arg(QString(A.toByteArray(32, 1, false).left(8).toHex().toUpper())), 1);
        DebugHelper::recordTreeLog(logFile, QString("└─ 🚀 下发 SRP 阶段一报文 0x53 (账号: %1)").arg(m_user), 0, true);

        sendPacket(0x53, payload);
    }
}

// ============================================================================
// 战网文件预下载与 bncache.dat 缓存同步模块 (BNFTP 0x02)
// ============================================================================
void ClientManager::requestBnetFileTime(const QString &fileName, quint32 requestId)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState || fileName.trimmed().isEmpty()) {
        return;
    }

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out << requestId;
    out << static_cast<quint32>(0); // Unknown / Reserved
    const QByteArray nameBytes = fileName.trimmed().toLatin1();
    out.writeRawData(nameBytes.constData(), nameBytes.size());
    out << static_cast<quint8>(0);

    DebugHelper::recordTreeLog(
        QStringLiteral("client_auth"),
        QString("📤 [SID_GETFILETIME 0x33] 查询服务端文件时间: %1 (RequestId=0x%2)")
            .arg(fileName)
            .arg(requestId, 8, 16, QLatin1Char('0')),
        0, true);
    sendPacket(SID_GETFILETIME, payload);
}

void ClientManager::requestBnetIconData()
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }

    DebugHelper::recordTreeLog(
        QStringLiteral("client_auth"),
        QStringLiteral("📤 [SID_GETICONDATA 0x2D] 查询服务端 icons-WAR3.bni 版本信息"),
        0, true);
    sendPacket(SID_GETICONDATA, QByteArray());
}

void ClientManager::ensureBnetFileCached(const QString &fileName, quint64 expectedFileTime, bool writeToGameDir)
{
    const QString logFile = QStringLiteral("client_auth");
    const QString trimmedName = fileName.trimmed();
    if (trimmedName.isEmpty()) {
        return;
    }

    const QString gamePath = SettingsManager::instance().getGamePath();
    if (gamePath.trimmed().isEmpty()) {
        return;
    }

    const QFileInfo location(gamePath);
    const QDir gameDir(location.isFile() ? location.absolutePath() : location.absoluteFilePath());
    const QString gameBncachePath = gameDir.filePath(QStringLiteral("bncache.dat"));
    const QString version = m_authGameVersion.isEmpty()
                                ? SettingsManager::instance().gameVersion()
                                : m_authGameVersion;
    const QString versionDirPath = version.isEmpty()
                                       ? QString()
                                       : QDir(QCoreApplication::applicationDirPath())
                                             .filePath(QStringLiteral("versions/%1").arg(version));
    const QString versionBncachePath = versionDirPath.isEmpty()
                                           ? QString()
                                           : QDir(versionDirPath).filePath(QStringLiteral("bncache.dat"));

    // 1. 游戏目录 bncache.dat 已包含未过期且时间戳完全一致的条目：直接命中并保持版本目录同步
    if (BnetVersionCheckHelper::hasValidBncacheEntry(gameBncachePath, trimmedName, expectedFileTime)) {
        DebugHelper::recordTreeLog(
            logFile,
            QString("📦 [BNFTP 预缓存] %1 已命中游戏目录 bncache.dat (FileTime=0x%2)")
                .arg(trimmedName)
                .arg(expectedFileTime, 16, 16, QLatin1Char('0')),
            0, true);

        QByteArray cachedData;
        quint64 cachedTime = 0;
        const bool needVersionSync = !versionBncachePath.isEmpty() &&
                                     QDir(versionDirPath).exists() &&
                                     !BnetVersionCheckHelper::hasValidBncacheEntry(versionBncachePath, trimmedName, expectedFileTime);
        const bool needDiskCopy = writeToGameDir && !QFile::exists(gameDir.filePath(trimmedName));

        if ((needVersionSync || needDiskCopy) &&
            BnetVersionCheckHelper::readBncacheEntry(gameBncachePath, trimmedName, expectedFileTime, cachedData, cachedTime)) {
            if (needVersionSync) {
                BnetVersionCheckHelper::upsertBncacheEntry(versionBncachePath, trimmedName, cachedTime, cachedData);
            }
            if (needDiskCopy) {
                BnetVersionCheckHelper::writeDiskFileWithTime(gameDir.filePath(trimmedName), cachedData, cachedTime);
            }
        }
        return;
    }

    // 2. 若旧缓存中文件数据与服务端 FileTime 完全一致，只是 expireTime2 过期（例如 2010 年旧时间戳），直接续期并同步
    QByteArray existingData;
    quint64 existingTime = 0;
    if (expectedFileTime != 0 &&
        (BnetVersionCheckHelper::readBncacheEntry(gameBncachePath, trimmedName, expectedFileTime, existingData, existingTime) ||
         (!versionBncachePath.isEmpty() &&
          BnetVersionCheckHelper::readBncacheEntry(versionBncachePath, trimmedName, expectedFileTime, existingData, existingTime)))) {
        if (BnetVersionCheckHelper::syncBncacheTargets(gamePath, version, trimmedName, existingTime, existingData, writeToGameDir)) {
            DebugHelper::recordTreeLog(
                logFile,
                QString("♻️ [BNFTP 预缓存] %1 缓存数据完整且 FileTime 一致 (0x%2)，已续期至 10 年后并同步双端")
                    .arg(trimmedName)
                    .arg(existingTime, 16, 16, QLatin1Char('0')),
                0, true);
            return;
        }
    }

    // 3. 若服务端声明 FileTime == 0（未下发该文件），则不发起无效 BNFTP 连接
    if (expectedFileTime == 0) {
        DebugHelper::recordTreeLog(
            logFile,
            QString("ℹ [BNFTP 预缓存] %1 服务端 FileTime 为 0，跳过下载").arg(trimmedName),
            0, true);
        return;
    }

    // 4. 通过独立 TCP 连接 + 协议选择字节 0x02 (BNFTP v1) 异步预下载
    startBnftpDownload(trimmedName, expectedFileTime, writeToGameDir);
}

void ClientManager::startBnftpDownload(const QString &fileName, quint64 expectedFileTime, bool writeToGameDir)
{
    const QString logFile = QStringLiteral("client_auth");
    const QString downloadKey = fileName.trimmed().toLower();
    if (downloadKey.isEmpty() || m_activeBnftpDownloads.contains(downloadKey)) {
        return;
    }

    QString targetHost = m_bnetHost.trimmed();
    if (targetHost.isEmpty() && m_socket) {
        targetHost = m_socket->peerName().trimmed();
        if (targetHost.isEmpty()) {
            targetHost = m_socket->peerAddress().toString();
            if (targetHost.startsWith(QStringLiteral("::ffff:"))) {
                targetHost = targetHost.mid(7);
            }
        }
    }
    if (targetHost.isEmpty()) {
        targetHost = GlobalConfig::instance().bnetLoginHost();
    }
    quint16 targetPort = m_bnetPort;
    if (targetPort == 0) {
        targetPort = (m_socket && m_socket->peerPort() != 0) ? m_socket->peerPort() : 6112;
    }

    const QString gamePath = SettingsManager::instance().getGamePath();
    const QString version = m_authGameVersion.isEmpty()
                                ? SettingsManager::instance().gameVersion()
                                : m_authGameVersion;
    if (gamePath.trimmed().isEmpty()) {
        return;
    }

    struct TransferState {
        QByteArray buffer;
        quint16 headerLen = 0;
        quint32 fileSize = 0;
        quint64 serverFileTime = 0;
        bool completed = false;
        bool cleanedUp = false;
    };

    m_activeBnftpDownloads.insert(downloadKey);
    auto state = QSharedPointer<TransferState>::create();
    auto *bnftpSocket = new QTcpSocket(this);
    auto *timeoutTimer = new QTimer(bnftpSocket);
    timeoutTimer->setSingleShot(true);

    QPointer<ClientManager> self(this);
    QPointer<QTcpSocket> socketPtr(bnftpSocket);

    auto finishTransfer = [self, socketPtr, timeoutTimer, state, downloadKey, fileName, expectedFileTime, gamePath, version, logFile](bool aborted) {
        if (state->cleanedUp) {
            return;
        }
        state->cleanedUp = true;
        timeoutTimer->stop();
        if (self) {
            self->m_activeBnftpDownloads.remove(downloadKey);
        }

        if (!state->completed) {
            const QFileInfo location(gamePath);
            const QDir gameDir(location.isFile() ? location.absolutePath() : location.absoluteFilePath());
            const QString gameBncachePath = gameDir.filePath(QStringLiteral("bncache.dat"));
            bool refreshed = BnetVersionCheckHelper::refreshBncacheEntryMeta(gameBncachePath, fileName, expectedFileTime);
            if (!version.isEmpty()) {
                const QString versionDirPath = QDir(QCoreApplication::applicationDirPath())
                                                   .filePath(QStringLiteral("versions/%1").arg(version));
                if (QDir(versionDirPath).exists()) {
                    const QString versionBncachePath = QDir(versionDirPath).filePath(QStringLiteral("bncache.dat"));
                    refreshed = BnetVersionCheckHelper::refreshBncacheEntryMeta(versionBncachePath, fileName, expectedFileTime) || refreshed;
                }
            }
            DebugHelper::recordTreeLog(
                logFile,
                refreshed
                    ? QString("⚠ [BNFTP 0x02 兜底] 服务端未下发 %1，已尝试续期本地 bncache.dat 条目与时间戳").arg(fileName)
                    : QString("⚠ [BNFTP 0x02 失败] 未能下载 %1，且本地无可用缓存供续期").arg(fileName),
                0, true);
        }

        if (socketPtr) {
            if (aborted) {
                socketPtr->abort();
            } else if (socketPtr->state() != QAbstractSocket::UnconnectedState) {
                socketPtr->disconnectFromHost();
            }
            socketPtr->deleteLater();
        }
    };

    connect(bnftpSocket, &QTcpSocket::connected, bnftpSocket, [socketPtr, fileName, logFile]() {
        if (!socketPtr) {
            return;
        }
        QByteArray req;
        QDataStream out(&req, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::LittleEndian);

        const QByteArray nameBytes = fileName.toLatin1();
        // 先发送 1 字节协议选择器 0x02 (BNFTP)，而非 BNCS 的 0x01
        out << static_cast<quint8>(0x02);
        out << static_cast<quint16>(32 + nameBytes.size() + 1); // 请求头长度
        out << static_cast<quint16>(0x0100);                    // BNFTP v1
        out.writeRawData("68XI", 4);                            // Platform: IX86
        out.writeRawData("PX3W", 4);                            // Product: W3XP
        out << static_cast<quint32>(0);                         // Banner ID
        out << static_cast<quint32>(0);                         // Banner Extension
        out << static_cast<quint32>(0);                         // Start Position
        out << static_cast<quint64>(0);                         // Local Filetime
        out.writeRawData(nameBytes.constData(), nameBytes.size());
        out << static_cast<quint8>(0);

        socketPtr->write(req);
        DebugHelper::recordTreeLog(
            logFile,
            QString("🚀 [BNFTP 0x02] 已连接并发送下载请求: %1 (%2 字节)")
                .arg(fileName)
                .arg(req.size()),
            0, true);
    });

    connect(bnftpSocket, &QTcpSocket::readyRead, bnftpSocket, [socketPtr, state, finishTransfer, fileName, expectedFileTime, writeToGameDir, gamePath, version, logFile]() {
        if (!socketPtr || state->cleanedUp) {
            return;
        }
        state->buffer.append(socketPtr->readAll());

        if (state->headerLen == 0) {
            if (state->buffer.size() < 2) {
                return;
            }
            const quint16 hdrLen = qFromLittleEndian<quint16>(state->buffer.constData());
            if (hdrLen < 24) {
                DebugHelper::recordTreeLog(logFile, QString("❌ [BNFTP 0x02] 非法响应头长度: %1 (%2)").arg(hdrLen).arg(fileName), 0, true);
                finishTransfer(true);
                return;
            }
            if (state->buffer.size() < hdrLen) {
                return;
            }

            state->headerLen = hdrLen;
            state->fileSize = qFromLittleEndian<quint32>(state->buffer.constData() + 4);
            state->serverFileTime = qFromLittleEndian<quint64>(state->buffer.constData() + 16);

            // 文件大小为 0 或异常超大（> 64 MB）时安全中止
            if (state->fileSize == 0 || state->fileSize > 64u * 1024u * 1024u) {
                DebugHelper::recordTreeLog(
                    logFile,
                    QString("⚠ [BNFTP 0x02] 服务端返回异常文件大小 (%1 字节): %2")
                        .arg(state->fileSize)
                        .arg(fileName),
                    0, true);
                finishTransfer(true);
                return;
            }
        }

        const qint64 totalExpected = static_cast<qint64>(state->headerLen) + static_cast<qint64>(state->fileSize);
        if (state->buffer.size() < totalExpected) {
            return;
        }

        const QByteArray payload = state->buffer.mid(state->headerLen, static_cast<int>(state->fileSize));
        const quint64 effectiveTime = (state->serverFileTime != 0) ? state->serverFileTime : expectedFileTime;
        const bool synced = BnetVersionCheckHelper::syncBncacheTargets(
            gamePath, version, fileName, effectiveTime, payload, writeToGameDir);

        state->completed = true;
        DebugHelper::recordTreeLog(
            logFile,
            QString("✅ [BNFTP 0x02 完成] 已预下载 %1 (%2 字节, FileTime=0x%3) -> bncache 同步%4")
                .arg(fileName)
                .arg(payload.size())
                .arg(effectiveTime, 16, 16, QLatin1Char('0'))
                .arg(synced ? QStringLiteral("成功") : QStringLiteral("失败")),
            0, true);
        finishTransfer(false);
    });

    connect(bnftpSocket, &QTcpSocket::disconnected, bnftpSocket, [finishTransfer]() {
        finishTransfer(false);
    });

    connect(bnftpSocket, &QAbstractSocket::errorOccurred, bnftpSocket, [socketPtr, finishTransfer, fileName, logFile](QAbstractSocket::SocketError) {
        if (socketPtr) {
            DebugHelper::recordTreeLog(
                logFile,
                QString("⚠ [BNFTP 0x02 连接异常] %1: %2").arg(fileName, socketPtr->errorString()),
                0, true);
        }
        finishTransfer(true);
    });

    connect(timeoutTimer, &QTimer::timeout, bnftpSocket, [finishTransfer, fileName, logFile]() {
        DebugHelper::recordTreeLog(
            logFile,
            QString("⏱ [BNFTP 0x02 超时] 预下载 %1 超时，转入兜底处理").arg(fileName),
            0, true);
        finishTransfer(true);
    });

    DebugHelper::recordTreeLog(
        logFile,
        QString("🌐 [BNFTP 0x02] 开始从 %1:%2 预下载 %3 (期望 FileTime=0x%4)")
            .arg(targetHost)
            .arg(targetPort)
            .arg(fileName)
            .arg(expectedFileTime, 16, 16, QLatin1Char('0')),
        0, true);

    applyDirectConnectForLocalHost(bnftpSocket, targetHost, logFile);
    timeoutTimer->start(10000);
    bnftpSocket->connectToHost(targetHost, targetPort);
}

bool ClientManager::checkRevisionFlat(const QString &valueString, const QStringList &filePaths, quint32 &checksum) {
    PERF_FUNCTION();
    PERF_PARAMETER("fileCount", QString::number(filePaths.size()));
    PERF_PARAMETER("formulaLength", QString::number(valueString.size()));
    quint32 a = 0;
    quint32 b = 0;
    quint32 c = 0;
    quint32 s = 0;

    // 1. 解析 valueString
    // 标准格式示例: "A=3378566139 B=3275727145 C=2643806954 4 A=A^S 5 B=B-C 6 C=C-A 7 A=A-B"
    static const QRegularExpression regex("\\s+");
    QStringList tokens = valueString.split(regex, Qt::SkipEmptyParts);
    QVector<QString> operations;

    for (const QString &token : qAsConst(tokens)) {
        // 区分初始值赋值 (如 A=12345) 和 运算逻辑 (如 A=A^S)
        if (token.startsWith("A=") && token.length() > 2 && token.at(2).isDigit()) {
            a = token.mid(2).toUInt();
        } else if (token.startsWith("B=") && token.length() > 2 && token.at(2).isDigit()) {
            b = token.mid(2).toUInt();
        } else if (token.startsWith("C=") && token.length() > 2 && token.at(2).isDigit()) {
            c = token.mid(2).toUInt();
        } else if (token.contains("=")) {
            // 收集所有代数运算指令
            operations.append(token);
        }
    }

    // 2. 遍历并校验所有本地文件
    quint64 totalBytes = 0;
    int openedFileCount = 0;
    for (const QString &filePath : filePaths) {
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly)) {
            PERF_PARAMETER("openedFileCount", QString::number(openedFileCount));
            PERF_PARAMETER("totalBytes", QString::number(totalBytes));
            qWarning() << "无法打开文件以进行 CheckRevision 校验:" << filePath;
            return false;
        }
        ++openedFileCount;
        totalBytes += static_cast<quint64>(qMax<qint64>(0, file.size()));

        // 3. 按 1024 字节块处理文件流
        while (!file.atEnd()) {
            QByteArray buffer = file.read(1024);

            // 若末尾字节块不是 4 的倍数，需要用 '\0' 补齐以对齐 32 位整数
            while (buffer.size() % 4 != 0) {
                buffer.append('\0');
            }

            int numDwords = buffer.size() / 4;
            const quint32 *dwords = reinterpret_cast<const quint32 *>(buffer.constData());

            // 核心哈希运算循环
            for (int i = 0; i < numDwords; ++i) {
                // 确保读取为小端序 (Little-Endian)
                s = qFromLittleEndian<quint32>(dwords[i]);

                for (const QString &op : operations) {
                    if (op == "A=A^S")      a ^= s;
                    else if (op == "A=A-S") a -= s;
                    else if (op == "A=A+S") a += s;
                    else if (op == "B=B^C") b ^= c;
                    else if (op == "B=B-C") b -= c;
                    else if (op == "B=B+C") b += c;
                    else if (op == "C=C^A") c ^= a;
                    else if (op == "C=C-A") c -= a;
                    else if (op == "C=C+A") c += a;
                    else if (op == "A=A^B") a ^= b;
                    else if (op == "A=A-B") a -= b;
                    else if (op == "A=A+B") a += b;
                }
            }
        }
        file.close();
    }

    // 战网 CheckRevision 最终的有效哈希值总是保留在寄存器 C 中
    checksum = c;
    PERF_PARAMETER("operationCount", QString::number(operations.size()));
    PERF_PARAMETER("openedFileCount", QString::number(openedFileCount));
    PERF_PARAMETER("totalBytes", QString::number(totalBytes));
    return true;
}

QByteArray ClientManager::decodeStatString(const QByteArray &encoded)
{
    if (encoded.isEmpty()) {
        return QByteArray();
    }

    QByteArray decoded;
    unsigned char mask = 0;

    for (int i = 0; i < encoded.size(); ++i) {
        if (i % 8 == 0) {
            mask = static_cast<unsigned char>(encoded.at(i));
        } else {
            if ((mask & (1 << (i % 8))) == 0) {
                decoded.append(static_cast<char>(encoded.at(i) - 1));
            } else {
                decoded.append(encoded.at(i));
            }
        }
    }

    // 防御性校验：如果解码结果小于魔兽地图最小数据包头（13字节），记录异常提示
    if (decoded.size() < 13) {
        const QString logFile = "game_list";
        DebugHelper::recordTreeLog(logFile, QString("⚠ [StatString解码] 产物长度过短 (%1 字节)，可能存在脏数据")
                                                .arg(decoded.size()), 0, true);
    }

    return decoded;
}

QString ClientManager::extractModeFromName(const QString &name)
{
    if (name.isEmpty()) {
        return tr("未知模式");
    }

    QString upperName = name.toUpper().trimmed();
    const QStringList modes = GlobalConfig::instance().gameModes();

    // 1. 优先提取方括号内的模式
    if (upperName.startsWith("[") && upperName.contains("]")) {
        int endIdx = upperName.indexOf("]");
        QString modeInBracket = upperName.mid(1, endIdx - 1);

        for (const QString &mode : modes) {
            if (modeInBracket.contains(mode)) {
                return mode;
            }
        }

        // 括号内有自定义标识但不在预设列表中
        return modeInBracket;
    }

    // 2. 尝试从房名全文模糊匹配模式关键字
    for (const QString &mode : modes) {
        if (upperName.contains(mode)) {
            return mode;
        }
    }

    // 3. 兜底判定为未知模式
    return tr("未知模式");
}

int ClientManager::extractMPQNumber(const QString &mpqName) {
    // 使用 Qt5 的正则表达式提取字符串中连续的数字部分
    static const QRegularExpression re("\\d+");
    QRegularExpressionMatch match = re.match(mpqName);

    if (match.hasMatch()) {
        return match.captured(1).toInt();
    }

    return 0; // 若未匹配到数字，默认返回 0
}

ClientManager::RoomStatus ClientManager::parseStatus(quint32 status)
{
    // 1. 优先判断是否包含开局位 (0x08)
    if (status & static_cast<quint32>(BnetGameFlag::Started)) {
        // 如果是 0x0C (Started | Open，但没有 Full 位)，代表游戏已结束
        if (status == 0x0C) {
            return RoomStatus::Closed;
        }
        // 如果是 0x0E (Started | Open | Full)，代表正在对战进行中
        return RoomStatus::Started;
    }

    // 2. 判断是否满员 (0x06，包含 0x02 位)
    if (status & static_cast<quint32>(BnetGameFlag::Full)) {
        return RoomStatus::Full;
    }

    // 3. 判断是否在大厅等待 (0x04)
    if (status & static_cast<quint32>(BnetGameFlag::Open)) {
        return RoomStatus::Waiting;
    }

    return RoomStatus::Unknown;
}

QString ClientManager::statusToString(RoomStatus status)
{
    switch (status) {
    case RoomStatus::Waiting:  return tr("等待中");
    case RoomStatus::Full:     return tr("房间已满");
    case RoomStatus::Started:  return tr("游戏中");
    case RoomStatus::Closed:   return tr("已关闭");
    default:                   return tr("未知");
    }
}