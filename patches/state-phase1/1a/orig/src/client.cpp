#include "client.h"
#include "war3bot.h"
#include "bnethash.h"
#include "bnetsrp3.h"
#include "dbmanager.h"
#include "calculate.h"
#include "botmanager.h"
#include "memorymeasurer.h"
#include "ladderscoreengine.h"
#include "bncsutil/checkrevision.h"

#include <QDir>
#include <QUuid>
#include <QThread>
#include <QtEndian>
#include <QProcess>
#include <QFileInfo>
#include <QHostInfo>
#include <QDateTime>
#include <QTextCodec>
#include <QJsonArray>
#include <QJsonObject>
#include <QDataStream>
#include <QtConcurrent>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QFutureWatcher>
#include <QSharedPointer>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QCoreApplication>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QNetworkAccessManager>
#include <QMessageAuthenticationCode>

#include <zlib.h>
#include <algorithm>
#include <limits>
#include <chrono>

const QString COLOR_YELLOW      = "|cffffff00";
const QString COLOR_GREEN       = "|cff00ff00";
const QString COLOR_BLUE        = "|cff0000ff";
const QString COLOR_RED         = "|cffff0000";
const QString COLOR_END         = "|r";
const quint32 FONT_SIZE         = 20;
const quint64 DEFAULT_COOLDOWN  = 1000;

namespace {
constexpr int GAME_PING_INTERVAL_MS = 2000;
constexpr qint64 GAME_PING_PROBE_TIMEOUT_MS = 10000;
constexpr qint64 GAME_PING_STALE_TIMEOUT_MS = 10000;
constexpr int MAX_PENDING_GAME_PING_PROBES = 8;

qint64 monotonicMilliseconds()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
}

QDataStream &operator<<(QDataStream &out, const PlayerData &data) {
    //  Serialize only primitive/Qt core types
    out << data.pid << data.clientId << data.name << data.isReady;
    return out;
}

QDataStream &operator>>(QDataStream &in, PlayerData &data) {
    // Ensure read order strictly matches write order
    in >> data.pid >> data.clientId >> data.name >> data.isReady;
    return in;
}

// =========================================================
// 1. 生命周期 (构造与析构)
// =========================================================

Client::Client(QObject *parent, const quint32 id, const QString &userName, const QString &passWord, const LoginProtocol loginProtocol)
    : QObject(parent)
    , m_botId(id)
    , m_botUserName(userName)
    , m_botPassWord(passWord)
    , m_loginProtocol(loginProtocol)
{
    // 1. 打印根节点
    LOG_APP_THREAD(QString("🧩 [Client-%1] 实例初始化启动").arg(id));

    QString currentThreadHex = "0x" + QString::number(reinterpret_cast<quintptr>(QThread::currentThread()), 16).toUpper();
    QString affinityThreadHex = "0x" + QString::number(reinterpret_cast<quintptr>(this->thread()), 16).toUpper();
    QString parentThreadHex = parent ? ("0x" + QString::number(reinterpret_cast<quintptr>(parent->thread()), 16).toUpper()) : "NULL";

    LOG_APP_THREAD(QString("│   ├─ 🤖  客户端所属机器人: %1").arg(userName));
    LOG_APP_THREAD(QString("│   ├─ 🛠 构造函数执行线程: %1").arg(currentThreadHex));
    LOG_APP_THREAD(QString("│   ├─ 🏠 Client 依附线程: %1").arg(affinityThreadHex));
    LOG_APP_THREAD(QString("│   ├─ 🔗 Parent 上级线程: %1").arg(parentThreadHex));

    if (currentThreadHex != affinityThreadHex) {
        LOG_APP_THREAD("│   └─ ⚠ 警告: Client 的创建线程与依附线程不一致！");
    } else {
        LOG_APP_THREAD("│   └─ ✅ 状态: Client 线程归属正常");
    }

    m_pingLoopTimer = new QTimer(this);
    m_udpSocket = new QUdpSocket(this);
    m_tcpServer = new QTcpServer(this);
    m_tcpSocket = new QTcpSocket(this);
    m_tcpSocket->setSocketOption(QAbstractSocket::LowDelayOption, 1);

    m_disbandTickTimer = new QTimer(this);
    m_disbandTickTimer->setInterval(1000);

    m_protectionTickTimer = new QTimer(this);
    m_protectionTickTimer->setInterval(1000);

    m_gameStartCutdownTimer = new QTimer(this);
    m_gameStartCutdownTimer->setInterval(1000);

    m_startLagFinishedTimer = new QTimer(this);
    m_startLagFinishedTimer->setSingleShot(true);

    m_gameTickTimer = new QTimer(this);
    m_gameTickTimer->setInterval(m_gameTickInterval);

    m_enableGameTickLog             = War3Bot::instance()->enableGameTickLog();
    m_gameTickLogFrequency          = War3Bot::instance()->gameTickLogFrequency();
    m_gameTickLogSpecificActionOnly = War3Bot::instance()->gameTickLogSpecificActionOnly();
    m_enableEmptyActionLog          = War3Bot::instance()->enableEmptyActionLog();
    m_enableKeepAliveLog            = War3Bot::instance()->enableKeepAliveLog();

    // 2. 信号槽连接
    connect(m_gameTickTimer, &QTimer::timeout, this, &Client::onGameTick);
    connect(m_pingLoopTimer, &QTimer::timeout, this, &Client::onPingLoop);
    connect(m_disbandTickTimer, &QTimer::timeout, this, &Client::onDisbandTick);
    connect(m_protectionTickTimer, &QTimer::timeout, this, &Client::onProtectionTick);
    connect(m_gameStartCutdownTimer, &QTimer::timeout, this, &Client::onGameStartCutdown);
    connect(m_startLagFinishedTimer, &QTimer::timeout, this, &Client::onStartLagFinished);

    // 初始化主机侧反作弊监控器：胜负信号达到法定票数后才触发归档与结算
    m_acMonitor = new AntiCheatMonitor(this);
    connect(m_acMonitor, &AntiCheatMonitor::winnerConfirmed, this, [this](quint8 winnerTeam) {
        LOG_PLAYER_ACTION(QString("🏆 [DotA 胜负已定] 反作弊投票确认胜方 = %1，立即持久化全员动作流并执行天梯结算").arg(winnerTeam));
        saveAllPlayerMatchLogs();
        settleMatchResult(winnerTeam);
    });

    connect(m_tcpSocket, &QTcpSocket::connected, this, &Client::onConnected);
    connect(m_tcpSocket, &QTcpSocket::readyRead, this, &Client::onTcpReadyRead);
    connect(m_tcpSocket, &QTcpSocket::disconnected, this, &Client::onDisconnected);
    connect(m_tcpServer, &QTcpServer::newConnection, this, &Client::onNewConnection);
    connect(m_tcpSocket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError error){
        LOG_ERROR(QString("战网连接错误: %1").arg(m_tcpSocket->errorString()));
        emit socketError(error, socketErrorToString(error, m_tcpSocket->errorString()));
    });
    connect(m_udpSocket, &QUdpSocket::readyRead, this, &Client::onUdpReadyRead);

    // 接收
    connect(BotManager::instance(), &BotManager::swapSlots, this, &Client::onClientSwapSlots, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::startGame, this, &Client::onClientStartGame, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::kickPlayer, this, &Client::onClientKickPlayer, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::roomSlotCommand, this, &Client::onClientRoomSlotCommand, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::replaceSlot, this, &Client::onClientReplaceSlot, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::swapSelfSlot, this, &Client::onClientSwapSelfSlot, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::checkCooldown, this, &Client::onClientCheckCooldown, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::setReadyState, this, &Client::onClientSetReadyState, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::alreadyInGame, this, &Client::onClientAlreadyInGame, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::updateGameList, this, &Client::onClientUpdateGameList, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::disconnectPlayer, this, &Client::onClientDisconnectPlayer, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::designatedAction, this, &Client::onClientDesignatedAction, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::checkPlayerInRoom, this, &Client::onClientCheckPlayerInRoom, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::getGameCreateInfo, this, &Client::onClientGetGameCreateInfo, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::sendBnetKeepAlive,  this, &Client::onClientSendBnetKeepAlive, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::controlPortChanged, this, &Client::onClientControlPortChanged, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::setGameTickInterval, this, &Client::onClientSetGameTickInterval, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::updateRoomSettings, this, &Client::onClientUpdateRoomSettings, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::queryGameTickInterval, this, &Client::onClientQueryGameTickInterval, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::rejectUnhostWithNotice, this, &Client::onClientRejectUnhostWithNotice, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::rejectCommandWithNotice, this, &Client::onClientRejectCommandWithNotice, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::memberClientIdMapChanged, this, &Client::onClientMemberClientIdMapChanged, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::memberUserNameMapChanged, this, &Client::onClientMemberUserNameMapChanged, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::ownerClientIdMapChanged,  this, &Client::onClientOwnerClientIdMapChanged,  Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::ownerHostNameMapChanged,  this, &Client::onClientOwnerHostNameMapChanged,  Qt::QueuedConnection);

    connect(NetManager::instance(), &NetManager::preJoinDataReceived, this, &Client::onClientPreJoinDataReceived, Qt::QueuedConnection);
    connect(NetManager::instance(), &NetManager::updateProgressResponse, this, &Client::onClientUpdateProgressResponse, Qt::QueuedConnection);

    connect(War3Bot::instance(), &War3Bot::enableGameTickLogChanged, this, &Client::onClientEnableGameTickLogChanged, Qt::QueuedConnection);
    connect(War3Bot::instance(), &War3Bot::gameTickLogFrequencyChanged, this, &Client::onClientGameTickLogFrequencyChanged, Qt::QueuedConnection);
    connect(War3Bot::instance(), &War3Bot::gameTickLogSpecificActionOnlyChanged, this, &Client::onClientGameTickLogSpecificActionOnlyChanged, Qt::QueuedConnection);
    connect(War3Bot::instance(), &War3Bot::enableEmptyActionLogChanged, this, &Client::onClientEnableEmptyActionLogChanged, Qt::QueuedConnection);
    connect(War3Bot::instance(), &War3Bot::enableKeepAliveLogChanged, this, &Client::onClientEnableKeepAliveLogChanged, Qt::QueuedConnection);

    // 发送
    connect(this, &Client::sendTcpPacket, NetManager::instance(), &NetManager::onNetSendTcpPacket, Qt::QueuedConnection);
    connect(this, &Client::sendStartWar3, NetManager::instance(), &NetManager::onNetSendStartWar3, Qt::QueuedConnection);
    connect(this, &Client::sendMessageToClient, NetManager::instance(), &NetManager::onNetSendMessageToClient, Qt::QueuedConnection);
    connect(this, &Client::sendCustomUIMessage, NetManager::instance(), &NetManager::onNetSendCustomUIMessage, Qt::QueuedConnection);
    connect(this, &Client::sendReceivedMapCommand, NetManager::instance(), &NetManager::onNetSendReceivedMapCommand, Qt::QueuedConnection);

    connect(this, &Client::gameCreateInfoReady, War3Bot::instance(), &War3Bot::onBotGameCreateInfoReady, Qt::QueuedConnection);

    LOG_APP_RUN("✅ 环境构建: 定时器/Socket对象已创建，信号已连接");

    // 优先载入 INI 配置文件
    QString iniPath = getIniPath();
    if (QFile::exists(iniPath)) {
        QSettings settings(iniPath, QSettings::IniFormat);
        m_isLocal = settings.value("server/is_local", false).toBool();
        m_serverAddr = settings.value("bnet/server", "127.0.0.1").value<QString>();
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
        settings.setIniCodec("UTF-8");
#endif

        // 读取是否为局域网模式
        bool isLocal = settings.value("server/is_local", false).toBool();

        m_serverAddr = settings.value("bnet/server", "").value<QString>();
        m_serverPort = settings.value("bnet/port", 6112).value<quint16>();
        m_controlPort = settings.value("server/control_port", 6116).value<quint16>();
        m_configDisbandTime = settings.value("room/disband_time", 120).value<quint8>();
        m_configProtectionTime = settings.value("room/protection_time", 120).value<quint8>();

        if (m_controlAddr.isEmpty()) {
            m_controlAddr = m_isLocal ? getLocalPrimaryIPv4() : "127.0.0.1";
        }
        m_listenAddr = m_controlAddr;
        // 根据 is_local 决定控制地址 m_controlAddr
        if (isLocal) {
            QString configuredAddr = settings.value("server/control_addr", "").toString().trimmed();
            QString localIp = getLocalPrimaryIPv4();
            if (localIp.isEmpty()) {
                localIp = "127.0.0.1";
                LOG_WARNING("⚠ [本地模式] 未检测到物理网卡，回退至 127.0.0.1");
            }

            // 已配置非回环地址时优先沿用；TUN/Docker 虚拟段则纠正为探测到的物理网卡
            const bool configuredIsTunLike = configuredAddr.startsWith(QStringLiteral("172.17."))
                || configuredAddr.startsWith(QStringLiteral("172.18."))
                || configuredAddr.startsWith(QStringLiteral("172.19."));
            const bool preferDetectedPhysical = configuredIsTunLike
                && localIp != QStringLiteral("127.0.0.1")
                && !localIp.startsWith(QStringLiteral("172.17."))
                && !localIp.startsWith(QStringLiteral("172.18."))
                && !localIp.startsWith(QStringLiteral("172.19."));
            if (!configuredAddr.isEmpty()
                && configuredAddr != QStringLiteral("127.0.0.1")
                && !configuredAddr.startsWith(QStringLiteral("127."))
                && !preferDetectedPhysical) {
                localIp = configuredAddr;
            }

            m_controlAddr = localIp;
            m_listenAddr = localIp; // 预同步监听地址

            // 若配置文件的旧值不是当前选用 IP，立即更新并持久化写回
            if (configuredAddr != localIp) {
                settings.setValue("server/control_addr", localIp);
                settings.sync();
                LOG_APP_RUN(QString("📝 [本地模式] control_addr 已自动更正为局域网 IP 并写回 INI: %1").arg(localIp));
            }
        } else {
            // 公网模式直接读取配置的值
            m_controlAddr = settings.value("server/control_addr", "").value<QString>();
        }

        LOG_APP_RUN("✅ [配置载入] 成功定位并读取 INI 配置文件");
        LOG_APP_RUN(QString("│   ├─ 📄 物理路径: %1").arg(iniPath));
        LOG_APP_RUN(QString("│   ├─ 🏠 运行模式: %1").arg(isLocal ? "本地测试 (Local LAN)" : "公网运营 (Public)"));
        LOG_APP_RUN(QString("│   ├─ 🌐 战网目标: %1:%2").arg(m_serverAddr.isEmpty() ? "127.0.0.1 (默认)" : m_serverAddr).arg(m_serverPort));
        LOG_APP_RUN(QString("│   ├─ 🔌 控制端点: %1:%2").arg(m_controlAddr).arg(m_controlPort));
        LOG_APP_RUN(QString("│   ├─ 🛡 房间保护: %1 秒").arg(m_configProtectionTime));
        LOG_APP_RUN(QString("│   └─ ⏳ 房间解散: %1 秒").arg(m_configDisbandTime));
    } else {
        m_isLocal = true;
        m_configProtectionTime = 120;
        m_configDisbandTime = 120;
        m_controlAddr = getLocalPrimaryIPv4();
        if (m_controlAddr.isEmpty()) m_controlAddr = "127.0.0.1";
        m_listenAddr = m_controlAddr;
        LOG_APP_RUN(QString("⚠ [配置缺失] 未检测到配置文件: %1").arg(iniPath));
        LOG_APP_RUN(QString("│   └─ ⚙ 策略应用: 已使用系统内置兜底参数 (保护: %1s | 解散: %2s)")
                    .arg(m_configProtectionTime).arg(m_configDisbandTime));
    }

    // 网络随机端口与地址绑定
    if (!bindToRandomPort()) {
        LOG_ERROR("│   ├─ ❌ 网络绑定: 随机端口绑定失败");
    } else {
        LOG_APP_RUN(QString("│   ├─ 📡 网络绑定: TCP/UDP 监听端口 %1").arg(m_udpSocket->localPort()));
    }

    // 3. 资源路径搜索
    QStringList searchPaths;
    searchPaths << QCoreApplication::applicationDirPath() + "/war3files";
#ifdef Q_OS_LINUX
    searchPaths << "/opt/War3Bot/war3files";
#endif
    searchPaths << QDir::currentPath() + "/war3files";
    searchPaths << QCoreApplication::applicationDirPath();

    LOG_BOT_MAP("🔍 资源扫描: War3 核心文件检查");

    for (const QString &pathStr : qAsConst(searchPaths)) {
        QDir dir(pathStr);
        // 尝试寻找 War3.exe
        if (dir.exists("War3.exe")) {
            // --- 🎯 找到 War3 核心 ---
            m_war3ExePath = dir.absoluteFilePath("War3.exe");
            m_gameDllPath = dir.absoluteFilePath("Game.dll");
            m_stormDllPath = dir.absoluteFilePath("Storm.dll");
            m_dota683dPath = dir.absoluteFilePath("maps/DotA v6.83d.w3x");

            // 设置默认地图
            m_currentMapPath = m_dota683dPath;

            LOG_BOT_MAP(QString("✅ 命中路径: %1").arg(dir.absolutePath()));

            // --- 🗺 检查默认地图 ---
            if (QFile::exists(m_dota683dPath)) {
                LOG_BOT_MAP(QString("🗺 发现地图: %1").arg(m_dota683dPath));

                // 尝试加载地图
                if (m_war3Map.load(m_dota683dPath)) {
                    m_mapData = m_war3Map.getMapRawData();
                    m_mapSize = (quint32)m_mapData.size();

                    LOG_BOT_MAP(QString("✅ 加载成功: %1 bytes").arg(m_mapSize));
                } else {
                    // 地图坏了
                    m_mapSize = 0;
                    LOG_ERROR(QString("❌ 加载失败: 格式错误或文件损坏"));
                }
            } else {
                // War3 找到了，但没地图
                m_mapSize = 0;
                LOG_BOT_MAP(QString("⚠ 地图缺失: %1 (下载功能将不可用)").arg(m_dota683dPath));
            }

            // 既然找到了 War3，就不需要继续循环了，直接跳出
            break;
        }
    }

    // 4. 最终检查
    if (m_war3ExePath.isEmpty()) {
        LOG_CRITICAL("❌ 致命错误: 未能找到 War3.exe！");
        LOG_CRITICAL("❌ 请确保 'war3files' 目录存在于程序运行目录");
        LOG_CRITICAL("❌ 已扫描路径:");
        for(const QString &p : qAsConst(searchPaths)) {
            LOG_CRITICAL(QString("• %1").arg(p));
        }
    }

    // 设置登录凭据
    setCredentials(m_botUserName, m_botPassWord, m_loginProtocol);

    connect(this, &Client::addressChanged, this, [this](const bool isLocal) {
        LOG_NET_PORT(QString("🚀 端点确认: %1:%2 (本地模式: %3)")
                     .arg(m_listenAddr).arg(m_listenPort).arg(isLocal ? "是" : "否"));
        emit addressAndPortChanged(m_listenAddr, m_listenPort, isLocal);
    });
}

Client::~Client()
{
    disconnectFromHost();
    if (m_srp) {
        delete m_srp;
        m_srp = nullptr;
    }
    if (m_tcpSocket) {
        m_tcpSocket->close();
        delete m_tcpSocket;
    }
    if (m_udpSocket) {
        m_udpSocket->close();
        delete m_udpSocket;
    }
}

QString Client::getIniPath() const
{
    QStringList searchPaths;

#ifdef Q_OS_LINUX
    searchPaths << "/etc/War3Bot/config";
#endif
    searchPaths << QCoreApplication::applicationDirPath() + "/config";
    searchPaths << QDir::currentPath() + "/config";

    for (const QString &dirPath : qAsConst(searchPaths)) {
        QString fullPath = dirPath + "/war3bot.ini";
        if (QFile::exists(fullPath)) {
            return fullPath;
        }
    }

    return QCoreApplication::applicationDirPath() + "/config/war3bot.ini";
}

// =========================================================
// 2. 连接控制与配置
// =========================================================

void Client::setCredentials(const QString &user, const QString &pass, LoginProtocol protocol)
{
    m_botUserName = user.trimmed();
    m_botPassWord = pass.trimmed();
    m_loginProtocol = protocol;

    QString protoName;
    if (protocol == Protocol_Old_0x29) protoName = "Old (0x29)";
    else if (protocol == Protocol_Logon2_0x3A) protoName = "Logon2 (0x3A)";
    else protoName = "SRP (0x53)";

    // 树状日志
    LOG_INFO("🔧 [配置设定] 更新凭据");
    LOG_INFO(QString("│   ├─ 👤 用户: %1").arg(m_botUserName));
    LOG_INFO(QString("│   ├─ 🔑 密码: %1").arg(m_botPassWord));
    LOG_INFO(QString("│   └─ 📡 协议: %1").arg(protoName));
}

void Client::connectToHost(const QString &address, quint16 port)
{
    QString finalAddr = address;
    quint16 finalPort = port;

    if (!finalAddr.isEmpty() && finalPort != 0) {
        LOG_INFO("🎯 [连接定位] 使用传入参数发起连接");
    }
    else {
        if (!m_serverAddr.isEmpty() && m_serverPort != 0) {
            finalAddr = m_serverAddr;
            finalPort = m_serverPort;
            LOG_INFO("层级 2: 使用成员变量缓存地址");
        }
        else {
            QString iniPath = getIniPath();
            if (QFile::exists(iniPath)) {
                QSettings settings(iniPath, QSettings::IniFormat);
                finalAddr = settings.value("bnet/server", "").toString();
                finalPort = settings.value("bnet/port", 0).value<quint16>();
                LOG_INFO(QString("层级 3: 从配置文件 [%1] 读取").arg(QFileInfo(iniPath).fileName()));
            }

            if (finalAddr.isEmpty() || finalPort == 0) {
                finalAddr = "127.0.0.1";
                finalPort = 6112;
                LOG_WARNING("层级 4: 配置无效，使用系统默认兜底 (127.0.0.1:6112)");
            }
        }
    }

    m_serverAddr = finalAddr;
    m_serverPort = finalPort;

    LOG_INFO("🔌 [网络请求] 发起战网连接序列");
    LOG_INFO(QString("│   ├─ 🎯 目标地址: %1").arg(m_serverAddr));
    LOG_INFO(QString("│   ├─ 🔢 目标端口: %1").arg(m_serverPort));
    LOG_INFO(QString("│   └─ 🚀 动作执行: %1").arg("m_tcpSocket->connectToHost"));

    // 可选：[bnet] bind_addr 指定出站本地网卡地址（本机开着 TUN 类 VPN 时，绕过虚拟网卡直连战网）
    {
        QString bindAddr;
        const QString bindIniPath = getIniPath();
        if (QFile::exists(bindIniPath)) {
            QSettings bindSettings(bindIniPath, QSettings::IniFormat);
            bindAddr = bindSettings.value("bnet/bind_addr", "").toString().trimmed();
        }
        if (!bindAddr.isEmpty() && m_tcpSocket->state() == QAbstractSocket::UnconnectedState) {
            // 系统代理下 QTcpSocket 不支持 bind（Unsupported socket operation），直连网卡必须先关代理
            m_tcpSocket->setProxy(QNetworkProxy::NoProxy);
            const bool bound = m_tcpSocket->bind(QHostAddress(bindAddr), 0);
            LOG_INFO(QString("🔗 [出站绑定] bind_addr=%1 -> %2")
                         .arg(bindAddr, bound ? "成功" : ("失败: " + m_tcpSocket->errorString())));
        }
    }

    // 目标为本机/局域网地址（本地 War3Server 联调）时强制直连：
    // 开着系统 HTTP 代理时，QTcpSocket 经代理连内网地址会报 UnsupportedSocketOperationError (10)
    {
        const QHostAddress target(m_serverAddr);
        const bool isLocalTarget = !target.isNull()
                && (target.isLoopback()
                    || target.isInSubnet(QHostAddress(QStringLiteral("10.0.0.0")), 8)
                    || target.isInSubnet(QHostAddress(QStringLiteral("172.16.0.0")), 12)
                    || target.isInSubnet(QHostAddress(QStringLiteral("192.168.0.0")), 16)
                    || target.isInSubnet(QHostAddress(QStringLiteral("169.254.0.0")), 16));
        if (isLocalTarget && m_tcpSocket->state() == QAbstractSocket::UnconnectedState) {
            m_tcpSocket->setProxy(QNetworkProxy::NoProxy);
            LOG_INFO(QString("🔀 [直连] 目标 %1 为本机/局域网地址，绕过系统代理").arg(m_serverAddr));
        }
    }

    m_tcpSocket->connectToHost(m_serverAddr, m_serverPort);
}

void Client::disconnectFromHost()
{
    m_tcpSocket->disconnectFromHost();
}

bool Client::isConnected() const
{
    return m_tcpSocket->state() == QAbstractSocket::ConnectedState;
}

bool Client::isConnecting() const
{
    return m_tcpSocket->state() == QAbstractSocket::HostLookupState ||
            m_tcpSocket->state() == QAbstractSocket::ConnectingState;
}

void Client::onDisconnected()
{
    m_joinRandomChannelAfterEnterChat = false;

    LOG_INFO("🔌 [网络状态] 战网连接断开");
    LOG_INFO("│   └─ ⚠ 状态: Disconnected");

    emit disconnected();
}

void Client::onConnected()
{
    if (m_tcpSocket) {
        m_tcpSocket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    }
    // 树状日志
    LOG_INFO("✅ [网络状态] TCP 链路已建立 (已启用 LowDelayOption)");
    LOG_INFO("│   ├─ 🤝 握手: 发送协议字节 (0x01)");
    LOG_INFO("│   └─ 🚀 动作: 发送 AuthInfo -> 触发 connected 信号");

    char protocolByte = 1;
    m_tcpSocket->write(&protocolByte, 1);
    sendAuthInfo();
    emit connected();
}

void Client::onNewConnection()
{
    while (m_tcpServer->hasPendingConnections()) {
        QTcpSocket *socket = m_tcpServer->nextPendingConnection();
        if (!socket) continue;

        if (m_gameStarted || m_playerSockets.size() >= 15) {
            socket->disconnectFromHost();
            socket->deleteLater();
            continue;
        }

        socket->setParent(this);
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        QString peerAddr = socket->peerAddress().toString();
        quint16 peerPort = socket->peerPort();

        LOG_INFO(QString("🎮 [玩家连接] 来源: %1:%2").arg(peerAddr).arg(peerPort));

        m_playerSockets.append(socket);
        m_playerBuffers.insert(socket, QByteArray());

        connect(socket, &QTcpSocket::readyRead, this, &Client::onPlayerReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &Client::onPlayerDisconnected);
        connect(socket, &QAbstractSocket::errorOccurred, this, [peerAddr, peerPort](QAbstractSocket::SocketError error){
            LOG_ERROR(QString("❗ [Socket错误] %1:%2 | 错误码: %3").arg(peerAddr).arg(peerPort).arg(error));
        });
    }
}

// =========================================================
// 3. TCP 核心处理 (收发包)
// =========================================================

void Client::sendPacket(BNCSPacketID id, const QByteArray &payload)
{
    if (!m_tcpSocket) {
        LOG_ERROR("❌ 发送失败: Socket 未初始化");
        return;
    }

    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // BNET 协议头 (通常是 0xFF)
    out << (quint8)BNET_HEADER;
    out << (quint8)id;
    out << (quint16)(payload.size() + 4);

    if (!payload.isEmpty()) {
        packet.append(payload);
    }

    m_tcpSocket->write(packet);

    // 1. 获取可读名称
    QString packetName = getBnetPacketName(id);
    QString idHex = QString("0x%1").arg((quint8)id, 2, 16, QChar('0')).toUpper();

    // 2. 格式化 Hex
    QString hexData = packet.toHex().toUpper();
    QString formattedHex;
    int maxPreviewBytes = 256;

    int previewLen = qMin(packet.size(), maxPreviewBytes);
    for (int i = 0; i < previewLen; ++i) {
        formattedHex += hexData.mid(i * 2, 2) + " ";
    }

    if (packet.size() > maxPreviewBytes) {
        formattedHex += "... (Total " + QString::number(packet.size()) + " bytes)";
    } else {
        formattedHex = formattedHex.trimmed();
    }

    // 3. 树状输出
    LOG_INFO("📤 [BNET 协议发送]");
    LOG_INFO(QString("│   ├─ 🆔 指令: %1 [%2]").arg(packetName, idHex));
    LOG_INFO(QString("│   ├─ 📏 长度: %1 字节 (Payload: %2)").arg(packet.size()).arg(payload.size()));
    LOG_INFO(QString("│   └─ 📦 数据: %1").arg(formattedHex));
}

void Client::initiateMapDownload(quint8 pid)
{
    // 1. 安全检查
    if (!m_players.contains(pid)) return;
    PlayerData &playerData = m_players[pid];
    QTcpSocket* socket = playerData.socket;

    LOG_INFO(QString("🚀 [下载流程] 触发初始化/重置下载 [pID: %1]").arg(pid));

    // --- 步骤 A: 发送开始信号 (0x3F) ---
    // 告诉客户端：你是下载者，去那个位置准备接收
    socket->write(createW3GSStartDownloadPacket(m_botPid));

    // --- 步骤 B: 更新大厅槽位状态 (0x09) ---
    // 立即发一个 SlotInfo 更新状态
    socket->write(createW3GSSlotInfoPacket());

    // 强制刷入网络，确保客户端先收到这两个控制包
    socket->flush();

    // --- 步骤 C: 准备状态 ---
    playerData.currentDownloadOffset    = 0;
    playerData.lastDownloadOffset       = 0;
    playerData.bytesSentInWindow        = 0;
    playerData.bytesSentThisSecond      = 0;
    playerData.isDownloadStart          = true;
    playerData.downloadStartTime        = QDateTime::currentMSecsSinceEpoch();
    playerData.lastSpeedUpdateTime      = playerData.downloadStartTime;
    playerData.secondStartTime          = playerData.downloadStartTime;

    // --- 步骤 D: 立即发送第一波数据 ---
    sendNextMapPart(pid);

    LOG_INFO(QString("│   └─ 📤 初始序列完成，首块数据已发送"));
}

void Client::sendNextMapPart(quint8 toPid, quint8 fromPid)
{
    if (!m_players.contains(toPid)) return;
    PlayerData &playerData = m_players[toPid];

    if (!playerData.isDownloadStart || m_mapSize == 0) return;

    qint64 now = QDateTime::currentMSecsSinceEpoch();

    quint32 maxBytesPerSecond = (m_maxDownloadSpeed == 0) ? 0xFFFFFFFF : (m_maxDownloadSpeed * 1024);

    if (now - playerData.secondStartTime >= 1000) {
        playerData.secondStartTime = now;
        playerData.bytesSentThisSecond = 0;
    }

    if (playerData.bytesSentThisSecond >= maxBytesPerSecond) {
        QTimer::singleShot(300, this, [this, toPid, fromPid](){ sendNextMapPart(toPid, fromPid); });
        return;
    }

    while (playerData.socket->bytesToWrite() < 64 * 1024)
    {
        if (playerData.bytesSentThisSecond >= maxBytesPerSecond) break;

        int chunkSize = MAX_CHUNK_SIZE;
        if (playerData.currentDownloadOffset + chunkSize > m_mapSize) {
            chunkSize = m_mapSize - playerData.currentDownloadOffset;
        }

        if (chunkSize <= 0) break;

        QByteArray chunk = m_mapData.mid(playerData.currentDownloadOffset, chunkSize);
        QByteArray packet = createW3GSMapPartPacket(toPid, fromPid, playerData.currentDownloadOffset, chunk);

        if (playerData.socket->write(packet) > 0) {
            playerData.currentDownloadOffset += chunkSize;
            playerData.bytesSentThisSecond += packet.size();
            playerData.bytesSentInWindow += packet.size();
        } else {
            playerData.isDownloadStart = false;
            return;
        }
    }
}

void Client::onTcpReadyRead()
{
    while (m_tcpSocket->bytesAvailable() > 0) {
        if (m_tcpSocket->bytesAvailable() < 4) return;

        QByteArray headerData = m_tcpSocket->peek(4);
        if ((quint8)headerData[0] != BNET_HEADER) {
            LOG_ERROR(QString("⚠ [网络] 发现非法协议头: 0x%1，跳过该字节").arg((quint8)headerData[0], 2, 16, QChar('0')));
            m_tcpSocket->read(1);
            continue;
        }

        quint16 length;
        QDataStream lenStream(headerData.mid(2, 2));
        lenStream.setByteOrder(QDataStream::LittleEndian);
        lenStream >> length;
        LOG_DEBUG(QString("📥 [TCP流] 捕获包头: ID=0x%1, 声明长度=%2, 当前缓冲区=%3")
                  .arg((quint8)headerData[1], 2, 16, QChar('0')).arg(length).arg(m_tcpSocket->bytesAvailable()));

        if (m_tcpSocket->bytesAvailable() < length) return;

        QByteArray packetData = m_tcpSocket->read(length);
        quint8 packetIdVal = (quint8)packetData[1];
        handleBNETTcpPacket((BNCSPacketID)packetIdVal, packetData.mid(4));
    }
}

void Client::handleBNETTcpPacket(BNCSPacketID id, const QByteArray &data)
{
    // 忽略心跳包的日志，避免刷屏
    if (id != SID_PING) {
        // 1. 打印根节点 (包名 + ID)
        QString packetName = getBnetPacketName(id);
        LOG_INFO(QString("📥 [BNET] 收到数据包: %1 (0x%2)")
                 .arg(packetName, QString::number(id, 16).toUpper()));
    }

    switch (id) {
    case SID_PING:
    {
        if (data.size() < 4) return;
        quint32 pingValue;
        QDataStream ds(data);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds >> pingValue;

        // Debug 级别，平时不可见
        LOG_INFO(QString("💓 [Ping] Value: %1 -> 回应 Pong").arg(pingValue));
        sendPacket(SID_PING, data);
    }
        break;

    case SID_GETADVLISTEX: // 0x09
    {
        LOG_NET_LIST(QString("│   └─ [协议追踪] Bot-%1 收到房间列表响应 (0x09)").arg(m_botUserName));

        if (data.size() < 4) {
            LOG_ERROR("│   └─ ❌ [异常] 房间列表数据包过短");
            return;
        }

        QDataStream ds(data);
        ds.setByteOrder(QDataStream::LittleEndian);

        // 根据 BNET 协议，0x09 响应的前 4 个字节通常是返回的房间数量
        quint32 gamesCount;
        ds >> gamesCount;
        const quint32 requestedLimit = m_pendingGameListRequestLimit;
        m_pendingGameListRequestLimit = 0;

        LOG_NET_LIST(QString("│   ├─ 📋 房间列表: 共查询到 %1 个游戏").arg(gamesCount));
        const auto adjustGameListRequestLimit = [this, requestedLimit, gamesCount](const bool validResponse) {
            if (!validResponse || requestedLimit == 0) {
                return;
            }

            if (gamesCount == requestedLimit) {
                if (m_gameListRequestLimit <= std::numeric_limits<quint32>::max() - 20) {
                    m_gameListRequestLimit += 20;
                    LOG_INFO(QString("📈 [房间列表] 返回数量 %1 达到本次请求上限 %2，下一次请求上限增加至 %3")
                                 .arg(gamesCount)
                                 .arg(requestedLimit)
                                 .arg(m_gameListRequestLimit));
                } else {
                    LOG_WARNING(QString("⚠ [房间列表] 请求上限 %1 已接近协议最大值，无法再增加 20")
                                    .arg(m_gameListRequestLimit));
                }
            } else if (gamesCount < requestedLimit && m_gameListRequestLimit > 20) {
                const quint32 previousLimit = m_gameListRequestLimit;
                m_gameListRequestLimit = qMax<quint32>(20, m_gameListRequestLimit - 20);
                LOG_INFO(QString("📉 [房间列表] 返回数量 %1 小于本次请求上限 %2，下一次请求上限从 %3 减少至 %4（最低 20）")
                             .arg(gamesCount)
                             .arg(requestedLimit)
                             .arg(previousLimit)
                             .arg(m_gameListRequestLimit));
            }
        };

        if (gamesCount == 0) {
            LOG_NET_LIST("│   └─ ℹ 当前无可用房间或未找到匹配条件的游戏");
            quint32 responseStatus = 0;
            const bool hasResponseStatus = data.size() >= 8;
            if (hasResponseStatus) {
                responseStatus = qFromLittleEndian<quint32>(
                    reinterpret_cast<const uchar *>(data.constData() + 4));
            }
            const bool authoritativeEmptyList = requestedLimit > 0 &&
                                                hasResponseStatus &&
                                                responseStatus == 0;
            adjustGameListRequestLimit(authoritativeEmptyList);
            emit gameListResponse(QStringList(), 0, authoritativeEmptyList);
            if (!authoritativeEmptyList) {
                LOG_WARNING(QString("⚠ [房间列表] 空列表响应无效（请求上限=%1，状态码=0x%2），不调整上限或清理房间")
                                .arg(requestedLimit)
                                .arg(responseStatus, 8, 16, QChar('0')));
            }
            const QString roomName = m_gameCreateInfo.roomName.trimmed();
            if (roomName.isEmpty()) {
                LOG_WARNING("⚠ [空房核验] 战网返回 0 个房间，Client 当前也没有绑定本地房间名");
            } else {
                LOG_INFO(QString("ℹ [空房核验] 本次有效房间列表为空，未找到本地房间 [%1]，不会执行取消")
                             .arg(roomName));
            }
        } else {
            LOG_NET_LIST("│   └─ 🚀 动作: 准备解析房间详细数据...");
            QVector<GameListInfo> gameList = parseGameList(data.constData(), data.size());

            if (gameList.empty()) {
                LOG_WARNING(QString("⚠ [空房核验] 收到非空列表但未解析出完整房间: 声明数量=%1，数据长度=%2")
                                .arg(gamesCount)
                                .arg(data.size()));
            } else {
                LOG_NET_LIST(QString("│   ├─ 📋 房间列表: 成功解析出 %1 个可用游戏房间").arg(gameList.size()));
                emit gameListUpdated(gameList);
                QStringList roomNames;
                roomNames.reserve(gameList.size());
                for (const GameListInfo &game : gameList) {
                    roomNames.append(QString::fromStdWString(game.gameName).trimmed());
                }
                const bool parseComplete = static_cast<quint32>(gameList.size()) == gamesCount;
                const bool authoritative = requestedLimit > 0 &&
                                           parseComplete &&
                                           gamesCount < requestedLimit;
                adjustGameListRequestLimit(parseComplete);
                emit gameListResponse(roomNames, gamesCount, authoritative);
                const QString roomName = m_gameCreateInfo.roomName.trimmed();
                int humanCount = 0;
                for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
                    if (it.key() != m_botPid) {
                        ++humanCount;
                    }
                }

                LOG_INFO(QString("🔎 [空房核验] 收到游戏列表: 声明数量=%1，解析数量=%2 | 本地房间=[%3] | 真人=%4 | 房间状态=%5 | 房主已进房=%6 | 启动中=%7 | 游戏已开始=%8")
                             .arg(gamesCount)
                             .arg(gameList.size())
                             .arg(roomName.isEmpty() ? "<空>" : roomName)
                             .arg(humanCount)
                             .arg(static_cast<int>(m_gameState))
                             .arg(m_gameCreateInfo.hostJoined ? "是" : "否")
                             .arg(m_isLaunching ? "是" : "否")
                             .arg(m_gameStarted ? "是" : "否"));

                if (static_cast<quint32>(gameList.size()) == gamesCount) {
                    if (roomName.isEmpty()) {
                        LOG_WARNING("⚠ [空房核验] 跳过：Client 当前房间名为空，无法匹配战网列表");
                    } else {
                        const auto listedGame = std::find_if(
                            gameList.cbegin(), gameList.cend(),
                            [&roomName](const GameListInfo &game) {
                                return QString::fromStdWString(game.gameName).trimmed()
                                    .compare(roomName, Qt::CaseInsensitive) == 0;
                            });

                        if (listedGame == gameList.cend()) {
                            LOG_WARNING(QString("⚠ [空房核验] 完整战网列表中未找到本地房间 [%1]")
                                         .arg(roomName));
                        }

                        const bool isKnownRoomStatus =
                            listedGame != gameList.cend() &&
                            (listedGame->status == 0x04 ||
                             listedGame->status == 0x06 ||
                             listedGame->status == 0x0E ||
                             listedGame->status == 0x0C ||
                             listedGame->status == 0x10 ||
                             listedGame->status == 0x11);
                        if (listedGame != gameList.cend() && !isKnownRoomStatus) {
                            LOG_WARNING(QString("⚠ [空房核验] 房间 [%1] 状态异常: 0x%2，不执行自动清理")
                                            .arg(roomName)
                                            .arg(listedGame->status, 2, 16, QChar('0')));
                        }

                        const bool isStableRoomState =
                            m_gameState == GAME_STATE_INROOM ||
                            m_gameState == GAME_STATE_STARTED;
                        const bool isStarting =
                            m_isLaunching ||
                            m_gameState == GAME_STATE_STARTING ||
                            m_gameState == GAME_STATE_LOADING ||
                            (m_gameStarted && m_gameState != GAME_STATE_STARTED) ||
                            (m_gameStartCutdownTimer && m_gameStartCutdownTimer->isActive());

                        if (listedGame != gameList.cend() &&
                            isKnownRoomStatus &&
                            humanCount == 0 &&
                            m_gameCreateInfo.hostJoined &&
                            isStableRoomState &&
                            !isStarting) {
                            const QString hostClientId = m_gameCreateInfo.clientId;
                            const quint32 listedStatus = listedGame->status;
                            QTimer::singleShot(0, this, [this, roomName, hostClientId, listedStatus]() {
                                int currentHumanCount = 0;
                                for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
                                    if (it.key() != m_botPid) {
                                        ++currentHumanCount;
                                    }
                                }

                                const bool stillStableRoomState =
                                    m_gameState == GAME_STATE_INROOM ||
                                    m_gameState == GAME_STATE_STARTED;
                                const bool stillStarting =
                                    m_isLaunching ||
                                    m_gameState == GAME_STATE_STARTING ||
                                    m_gameState == GAME_STATE_LOADING ||
                                    (m_gameStarted && m_gameState != GAME_STATE_STARTED) ||
                                    (m_gameStartCutdownTimer && m_gameStartCutdownTimer->isActive());
                                if (m_gameCreateInfo.roomName.trimmed() != roomName ||
                                    m_gameCreateInfo.clientId != hostClientId ||
                                    !m_gameCreateInfo.hostJoined ||
                                    currentHumanCount != 0 ||
                                    !stillStableRoomState ||
                                    stillStarting) {
                                    return;
                                }

                                LOG_WARNING(QString("🛑 [空房核验] 战网有效列表仍包含无人房间 [%1] (状态: 0x%2)，执行房间取消与停止广播")
                                                .arg(roomName)
                                                .arg(listedStatus, 2, 16, QChar('0')));
                                cancelGame("GameListEmptyRoom");
                            });
                        } else if (listedGame != gameList.cend() && isKnownRoomStatus) {
                            const bool isReserved = !m_gameCreateInfo.hostJoined;
                            LOG_INFO(QString("ℹ [空房核验] 匹配到房间 [%1] (战网状态=0x%2)，真人=%3，房主已进房=%4，Reserved阶段=%5，启动流程=%6，稳定房间状态=%7")
                                         .arg(roomName)
                                         .arg(listedGame->status, 2, 16, QChar('0'))
                                         .arg(humanCount)
                                         .arg(m_gameCreateInfo.hostJoined ? "是" : "否")
                                         .arg(isReserved ? "是" : "否")
                                         .arg(isStarting ? "是" : "否")
                                         .arg(isStableRoomState ? "是" : "否"));
                        }
                    }
                } else {
                    LOG_WARNING(QString("⚠ [空房核验] 跳过：战网列表解析不完整，声明数量=%1，成功解析数量=%2")
                                    .arg(gamesCount)
                                    .arg(gameList.size()));
                }
            }
        }
    }
        break;

    case SID_ENTERCHAT: // 0x0A
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到进入聊天确认 (0x0A)").arg(m_botUserName));
        requestChannelList();
        setGameState(GAME_STATE_IDLE);

        if (m_joinRandomChannelAfterEnterChat) {
            m_joinRandomChannelAfterEnterChat = false;
            LOG_CMD_CANCEL("│   └─ ✅ 已收到进入聊天确认，正在加入随机频道以释放服务器游戏关联");
            joinRandomChannel();
        }

        emit enteredChat();
    }
        break;

    case SID_GETCHANNELLIST: // 0x0B
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到获取频道列表(0x0B)").arg(m_botUserName));
        m_channelList.clear();
        int offset = 0;
        while (offset < data.size()) {
            int strEnd = data.indexOf('\0', offset);
            if (strEnd == -1) {
                if (offset < data.size()) {
                    QString lastStr = QString::fromUtf8(data.mid(offset));
                    if (!lastStr.isEmpty()) m_channelList.append(lastStr);
                }
                break;
            }
            QByteArray rawStr = data.mid(offset, strEnd - offset);
            QString channelName = QString::fromUtf8(rawStr);
            if (!channelName.isEmpty()) m_channelList.append(channelName);
            offset = strEnd + 1;
        }

        LOG_INFO(QString("│   ├─ 📋 频道列表: 共 %1 个").arg(m_channelList.size()));

        // 打印前几个频道作为示例，防止列表太长刷屏
        int printLimit = qMin(m_channelList.size(), 3);
        for(int i=0; i<printLimit; ++i) {
            LOG_INFO(QString("│   ├─ %1").arg(m_channelList[i]));
        }
        if (m_channelList.size() > printLimit) {
            LOG_INFO(QString("│   └─ ... (还有 %1 个)").arg(m_channelList.size() - printLimit));
        }

        if (m_channelList.isEmpty()) {
            LOG_INFO("│   └─ ⚠ [异常] 列表为空 -> 加入默认频道 'The Void'");
            joinChannel("The Void");
        }
        else {
            QString target;
            if (m_isBot) {
                int index = QRandomGenerator::global()->bounded(m_channelList.size());
                target = m_channelList.at(index);
                LOG_INFO(QString("│   └─ 🎲 [Bot随机] 选中频道: %1").arg(target));
            }
            else {
                target = m_channelList.first();
                LOG_INFO(QString("│   └─ ➡ [默认] 加入首个频道: %1").arg(target));
            }
            joinChannel(target);
        }
    }
        break;

    case SID_CHATCOMMAND: // 0x0E
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到聊天命令消息(0x0E)").arg(m_botUserName));
        QString cmdText = QString::fromUtf8(data).trimmed();
        QString hexData = data.toHex(' ').toUpper();
        LOG_INFO("💬 [BNET] 捕获到聊天/指令包 (SID_CHATCOMMAND - 0x0E)");
        LOG_INFO(QString("│   ├─ 📦 原始 Hex: %1").arg(hexData));
        LOG_INFO(QString("│   ├─ 📝 文本内容: %1").arg(cmdText.isEmpty() ? "<空>" : cmdText));
        LOG_INFO("│   └─ ℹ️ 状态: 仅记录日志，跳过逻辑处理");
    }
        break;

    case SID_CHATEVENT:
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到聊天事件消息(0x0F)").arg(m_botUserName));
        if (data.size() < 24) return;

        QDataStream in(data);
        in.setByteOrder(QDataStream::LittleEndian);
        quint32 eventId, flags, ping, ipAddress, accountNum, regAuthority;
        in >> eventId >> flags >> ping >> ipAddress >> accountNum >> regAuthority;

        int currentOffset = 24;
        auto readString = [&](int &offset) -> QString {
            if (offset >= data.size()) return QString();
            int end = data.indexOf('\0', offset);
            if (end == -1) return QString();
            QString s = QString::fromUtf8(data.mid(offset, end - offset));
            offset = end + 1;
            return s;
        };

        QString userName = readString(currentOffset);
        QString text = readString(currentOffset);

        // 显示事件类型
        LOG_INFO(QString("│   ├─ 🎫 事件ID: 0x%1").arg(QString::number(eventId, 16).toUpper()));
        LOG_INFO(QString("│   ├─ 👤 用户名: %1").arg(userName));

        // 指令捕获逻辑
        if (text.startsWith("/")) {
            LOG_INFO(QString("│   ├─ ⚡ [指令捕获] %1").arg(text));
        }

        // 分类日志输出
        QString contentLog;
        switch (eventId) {
        case 0x01: contentLog = QString("用户展示 (Ping: %1)").arg(ping); break;
        case 0x02: contentLog = "加入频道"; break;
        case 0x03: contentLog = "离开频道"; break;
        case 0x04: contentLog = QString("来自私聊: %1").arg(text); break;
        case 0x05: contentLog = QString("频道发言: %1").arg(text); break;
        case 0x06: contentLog = QString("系统广播: %1").arg(text); break;
        case 0x07: contentLog = QString("进入频道: %1").arg(text); break;
        case 0x09: contentLog = QString("状态更新 (Flags: %1)").arg(QString::number(flags, 16)); break;
        case 0x0A: contentLog = QString("发送私聊 -> %1").arg(text); break;
        case 0x12: contentLog = QString("Info: %1").arg(text); break;
        case 0x13: contentLog = QString("Error: %1").arg(text); break; // 错误特殊处理
        case 0x17: contentLog = QString("表情: %1").arg(text); break;
        default:   contentLog = "未知事件"; break;
        }

        if (eventId == 0x13) {
            LOG_INFO(QString("📧 [系统消息] %1").arg(text));
            LOG_INFO(QString("│   └─ 📝 内容: %1").arg(contentLog));
        } else {
            LOG_INFO(QString("│   └─ 📝 内容: %1").arg(contentLog));
        }
    }
        break;

    case SID_STARTADVEX3:
    {
        LOG_CMD_HOST(QString("│   └─ [协议追踪] Bot-%1 收到房间创建结果 (0x1C)").arg(m_botUserName));
        if (data.size() < 4) return;
        GameCreationStatus status;
        QDataStream ds(data);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds >> status;

        if (status == GameCreate_Ok) {
            LOG_CMD_HOST("│   ✅ 结果: 房间创建成功");
            LOG_CMD_HOST("│   └─ 📢 状态: 广播已启动");
            emit gameCreateSuccess(From_Client, m_isRefreshingAdv);
        } else {
            QString errStr;
            switch (status) {
            case GameCreate_NameExists:      errStr = "房间名已存在"; break;
            case GameCreate_TypeUnavailable: errStr = "游戏类型不可用"; break;
            case GameCreate_Error:           errStr = "游戏创建错误"; break;
            default:                         errStr = QString("Code 0x%1").arg(QString::number(status, 16)); break;
            }
            LOG_ERROR(QString("│   ├─ ❌ 结果: 创建失败"));
            LOG_ERROR(QString("│   └─ 📝 原因: %1").arg(errStr));

            // 触发失败信号，BotManager 会处理并通知客户端
            emit gameCreateFail(status);
        }
    }
        break;

    case SID_LOGONRESPONSE: // 0x29
    case SID_LOGONRESPONSE2: // 0x3A
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到登录结果响应 (0x29/0x3A)").arg(m_botUserName));
        if (data.size() < 4) return;
        quint32 result;
        QDataStream ds(data);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds >> result;

        // 兼容两种协议的成功码 (0x29是1, 0x3A是0)
        bool isSuccess = (id == SID_LOGONRESPONSE && result == 1) || (id == SID_LOGONRESPONSE2 && result == 0);

        if (isSuccess) {
            LOG_INFO("│   ├─ 🎉 结果: 验证成功");

            // =========================================================================
            // ⚠ 极其关键的时序警告：
            //
            // 1. 此处的 enterChat() 必须紧跟在 emit authenticated() 下方直接调用！
            // 2. 严禁挪到外部槽函数/Lambda 表达式（如 onAuthenticated）中调用！
            //
            // 原因：外部槽函数若监听了 authenticated()，可能会同步触发此信号。
            // 若将 enterChat() 放在外部槽函数尾部，建主数据包会在进入聊天数据包之前执行
            // 被塞入 Socket 缓冲区，导致服务器建立主机后立刻进入聊天大厅而退出房间。
            // =========================================================================

            emit authenticated();

            LOG_INFO("│   └─ ⚠ 注意: 必须在此发送 SID_ENTERCHAT 数据包请求进入聊天室，否则后续将无法创建游戏！");
            enterChat();
        } else {
            LOG_ERROR(QString("│   └─ ❌ 结果: 失败 (Code: 0x%1)").arg(QString::number(result, 16)));
        }
    }
        break;

        // 处理服务端下发的哈希公式
    case SID_AUTH_INFO: // 0x50
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到认证挑战 (0x50)").arg(m_botUserName));
        handleAuthInfo(data);
    }
        break;

        // 处理服务端的成功/失败响应
    case SID_AUTH_CHECK: // 0x51
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到校验结果 (0x51)").arg(m_botUserName));
        handleAuthCheck(data);
    }
        break;

    case SID_AUTH_ACCOUNTCREATE:
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到账号创建结果 (0x52)").arg(m_botUserName));
        if (data.size() < 4) return;
        quint32 status;
        QDataStream ds(data);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds >> status;

        if (status == 0) {
            LOG_INFO("│   ├─ 🎉 结果: 注册成功");
            LOG_INFO("│   └─ 🚀 动作: 自动尝试登录...");
            emit accountCreated();
            sendLoginRequest(Protocol_SRP_0x53);
        } else if (status == 0x04) {
            LOG_INFO("│   ├─ ⚠ 结果: 账号已存在");
            LOG_INFO("│   └─ 🚀 动作: 尝试直接登录...");
            sendLoginRequest(Protocol_SRP_0x53);
        } else {
            LOG_ERROR(QString("│   └─ ❌ 结果: 注册失败 (Code: 0x%1)").arg(QString::number(status, 16)));
        }
    }
        break;

    case SID_AUTH_ACCOUNTLOGON:
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到登录挑战响应 (0x53)").arg(m_botUserName));
        if (m_loginProtocol == Protocol_SRP_0x53) {
            handleSRPLoginResponse(data);
        }
    }
        break;

    case SID_AUTH_ACCOUNTLOGONPROOF:
    {
        LOG_INFO(QString("│   └─ [协议追踪] Bot-%1 收到登录最终证明 (0x54)").arg(m_botUserName));
        if (data.size() < 4) return;
        quint32 status;
        QDataStream ds(data);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds >> status;

        if (status == 0 || status == 0x0E) {
            LOG_INFO("│   ├─ 🎉 结果: SRP 验证通过");
            if (status == 0x0E) {
                // 0x0E：服务端要求绑定邮箱（未绑定时建房会被提示未绑定邮箱）。
                // 机器人/测试账号统一使用 <小写账号名>@ccdzpt.com，如 TestBot01 -> testbot01@ccdzpt.com
                const QString email = m_botUserName.toLower() + QStringLiteral("@ccdzpt.com");
                QByteArray payload = email.toUtf8();
                payload.append('\0');
                sendPacket(SID_SETEMAIL, payload);
                LOG_INFO(QString("│   ├─ 📧 账号未绑定邮箱 (0x0E)，已发送 SID_SETEMAIL: %1").arg(email));
            }
            LOG_INFO("│   └─ 🚀 动作: 进入聊天");
            emit authenticated();
        } else {
            QString reason = "未知错误";
            if (status == 0x02) reason = "密码错误";
            else if (status == 0x0D) reason = "账号不存在";

            LOG_ERROR(QString("│   ├─ ❌ 结果: 验证失败 (0x%1)").arg(QString::number(status, 16)));
            LOG_ERROR(QString("│   └─ 📝 原因: %1").arg(reason));
            emit authenticationFailed(m_botUserName, m_botPassWord, reason);
        }
    }
        break;

    default: break;
    }
}

void Client::onPlayerReadyRead()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;

    QString peerIp = socket->peerAddress().toString();
    if (socket->peerAddress().protocol() == QAbstractSocket::IPv6Protocol) {
        quint32 ipv4 = socket->peerAddress().toIPv4Address();
        if (ipv4 != 0) peerIp = QHostAddress(ipv4).toString();
    }
    quint16 peerPort  = socket->peerPort();
    quint16 localPort = socket->localPort();

    quint8 currentPid = getPidBySocket(socket);
    QString playerTag = (currentPid != 0)
        ? QString("玩家: %1 (PID: %2)").arg(getPlayerNameByPid(currentPid)).arg(currentPid)
        : "未分配PID(新连接/未握手)";

    if (!m_playerBuffers.contains(socket)) {
        m_playerBuffers.insert(socket, QByteArray());
    }

    QByteArray &buffer = m_playerBuffers[socket];
    buffer.append(socket->readAll());

    // 缓冲区防溢出保护
    if (buffer.size() > 1024 * 1024) {
        LOG_ERROR(QString("❌ [缓冲溢出] 强制断开来源: %1:%2 (目标端口:%3) | %4")
                  .arg(peerIp).arg(peerPort).arg(localPort).arg(playerTag));
        m_playerBuffers.remove(socket);
        socket->disconnectFromHost();
        return;
    }

    while (true) {
        if (!m_playerBuffers.contains(socket)) return;

        // 至少要能读到 4 字节
        if (buffer.size() < 4) break;

        // 优先检测是否为平台自定义数据包 (0xF801)
        quint16 magic = *reinterpret_cast<const quint16*>(buffer.constData());
        if (magic == PROTOCOL_MAGIC) {
            // 如果连一个头部都没收全，等待后续分片
            if (buffer.size() < static_cast<int>(sizeof(PacketHeader))) {
                break;
            }

            const PacketHeader *header = reinterpret_cast<const PacketHeader*>(buffer.constData());
            int totalPacketSize = sizeof(PacketHeader) + header->payloadLen;

            // 整个自定义包还没收全，跳出循环等待后续 TCP 数据
            if (buffer.size() < totalPacketSize) {
                break;
            }

            // 提取出整个自定义包
            QByteArray packetData = buffer.mid(0, totalPacketSize);
            buffer.remove(0, totalPacketSize); // 从缓冲区移出

            LOG_NET_CUSTOM(QString("📥 [自定义包] 来源: %1:%2 | 总长: %3 字节 | 指令: 0x%4 | Seq: %5")
                           .arg(peerIp).arg(peerPort).arg(totalPacketSize)
                           .arg(QString::number(header->command, 16).toUpper())
                           .arg(header->seq));

            // 平台自定义数据包业务处理
            handlePlatformTcpPacket(packetData, socket);

            continue;
        }

        // 原有的魔兽 W3GS (0xF7)
        if ((quint8)buffer.at(0) != 0xF7) {
            QString hexPreview = buffer.left(16).toHex(' ').toUpper();

            LOG_WARNING(QString("⚠ [异常协议] 来源: %1:%2 -> 本地端口:%3 | %4")
                        .arg(peerIp).arg(peerPort).arg(localPort).arg(playerTag));
            LOG_WARNING(QString("│   └─ 首字节: 0x%1 | 前16字节: [%2]")
                        .arg((quint8)buffer.at(0), 2, 16, QChar('0')).arg(hexPreview));

            int nextSyncPos = buffer.indexOf('\xF7');
            if (nextSyncPos != -1) {
                buffer.remove(0, nextSyncPos);
                if (buffer.size() < 4) break;
            } else {
                if (buffer.size() > 256) {
                    m_playerBuffers.remove(socket);
                    socket->disconnectFromHost();
                    return;
                }
                buffer.clear();
                break;
            }
        }

        quint16 length = (quint8)buffer.at(2) | ((quint8)buffer.at(3) << 8);
        if (length < 4) {
            buffer.remove(0, 1);
            continue;
        }

        if (buffer.size() < length) {
            break; // 半包等待
        }

        QByteArray packet = buffer.mid(0, length);
        buffer.remove(0, length);

        quint8 msgId = (quint8)packet.at(1);
        QByteArray payload = packet.mid(4);

        handleW3GSPacket(socket, msgId, payload);

        if (socket->state() == QAbstractSocket::UnconnectedState) {
            return;
        }
    }
}

void Client::handleW3GSPacket(QTcpSocket *socket, quint8 id, const QByteArray &payload)
{
    // 忽略高频包的入口日志，避免刷屏
    if (id != W3GS_MAPSIZE && id != W3GS_MAPPARTOK && id != W3GS_PONG_TO_HOST
            && id != W3GS_OUTGOING_ACTION && id != W3GS_OUTGOING_KEEPALIVE) {
        LOG_INFO(QString("📥 [W3GS] 收到数据包: 0x%1").arg(QString::number(id, 16).toUpper()));
    }

    quint8 currentPid = getPidBySocket(socket);
    if (id != W3GS_REQJOIN && currentPid == 0) return;
    QString playerName = getPlayerNameByPid(currentPid);

    switch (id) {
    case W3GS_REQJOIN: //  [0x1E] 客户端请求加入游戏
    {
        LOG_CMD_JOIN(QString("📥 [W3GS] 收到 0x1E 加入请求 | 数据长度: %1").arg(payload.size()));
        // 1. 解析客户端请求
        QDataStream in(payload);
        in.setByteOrder(QDataStream::LittleEndian);

        quint32 clientHostCounter = 0;
        quint32 clientEntryKey = 0;
        quint8  clientUnknown8 = 0;
        quint16 clientListenPort = 0;
        quint32 clientPeerKey = 0;
        QString clientPlayerName = "";
        quint32 clientUnknown32 = 0;
        quint16 clientInternalPort = 0;
        quint32 clientInternalIP = 0;

        qint64 now = QDateTime::currentMSecsSinceEpoch();

        if (payload.size() >= 15) {
            in >> clientHostCounter >> clientEntryKey >> clientUnknown8 >> clientListenPort >> clientPeerKey;
            if (in.status() != QDataStream::Ok) {
                LOG_ERROR("│   └─ ❌ 诊断: QDataStream 读取基础字段失败 (数据截断?)");
                return;
            }
            QByteArray nameBytes;
            int safetyCounter = 0;
            char c;
            while (!in.atEnd() && safetyCounter++ < 32) {
                in.readRawData(&c, 1);
                if (c == 0) break;
                nameBytes.append(c);
            }
            clientPlayerName = QString::fromUtf8(nameBytes);
            if (clientPlayerName.isEmpty()) {
                LOG_ERROR("│   └─ ❌ 诊断: 解析出的玩家名为空，拒绝进一步处理");
                return;
            }
            if (!in.atEnd()) {
                in >> clientUnknown32 >> clientInternalPort >> clientInternalIP;
            }
        } else {
            LOG_ERROR(QString("│   └─ ❌ 诊断: 包长度 %1 太短，甚至不足以解析头部").arg(payload.size()));
            return;
        }

        QHostAddress iAddr(qToBigEndian(clientInternalIP));

        LOG_CMD_JOIN(QString("│   ├─ 👤 玩家名: %1").arg(clientPlayerName));
        LOG_CMD_JOIN(QString("│   ├─ 🌍 内网IP: %1:%2").arg(iAddr.toString()).arg(clientInternalPort));
        LOG_CMD_JOIN(QString("│   ├─ 🔧 监听端口: %1").arg(clientListenPort));

        PreJoinData preJoinData = getClientIdByPreJoinName(clientPlayerName);
        LOG_CMD_JOIN(QString("│   ├─ 🎫 平台报备: ClientId=%1 | 来源=%2")
                     .arg(preJoinData.clientId.isEmpty() ? "未报备" : preJoinData.clientId,
                          preJoinData.joinSource == War3Client ? "War3" : "Launcher"));

        QString currentClientId = preJoinData.clientId;
        QString identifier = currentClientId.isEmpty() ? clientPlayerName : currentClientId;

        if (m_bannedNames.contains(clientPlayerName.toLower())) {
            LOG_CMD_JOIN(QString("🚫 [封禁拦截] 玩家 %1 已被房主封禁（/ban），拒绝加入").arg(clientPlayerName));
            socket->write(createW3GSRejectJoinPacket(BAD_GAME));
            socket->flush();
            socket->disconnectFromHost();
            return;
        }

        if (!identifier.isEmpty() && m_rejoinCooldowns.contains(identifier)) {
            PlayerRejoin playerRejoin = m_rejoinCooldowns.value(identifier);
            qint64 elapsed = now - playerRejoin.leaveTime;

            // 房主限制 1500ms，普通玩家 500ms
            int cooldownLimit = playerRejoin.isVisualHost ? 1500 : 500;

            if (elapsed < cooldownLimit) {
                quint32 remaining = static_cast<quint32>(cooldownLimit - elapsed);
                LOG_CMD_JOIN(QString("🛑 [重入拦截] 玩家 %1 离场不足 %2ms (当前: %3ms)，拒绝加入房间")
                             .arg(clientPlayerName)
                             .arg(cooldownLimit)
                             .arg(elapsed));
                emit rejoinRejected(currentClientId, remaining);
                socket->write(createW3GSRejectJoinPacket(BAD_GAME));
                socket->flush();
                socket->disconnectFromHost();
                return;
            } else {
                m_rejoinCooldowns.remove(identifier);
            }
        }

        bool isClientIdMatch = (!m_gameCreateInfo.clientId.isEmpty() && !currentClientId.isEmpty() && m_gameCreateInfo.clientId == currentClientId);
        bool isNameMatch = (!m_gameCreator.isEmpty() && m_gameCreator.compare(clientPlayerName, Qt::CaseInsensitive) == 0);
        bool isInWhitelist = m_playerWhitelist.contains(clientPlayerName, Qt::CaseInsensitive);
        bool isHostPlayer = isClientIdMatch || isNameMatch;

        LOG_CMD_JOIN(QString("│   ├─ 🔍 房主鉴权: 判定结果 -> %1 (ClientId匹配:%2, 名字匹配:%3)")
                     .arg(isHostPlayer ? "👑 是房主" : "👤 普通玩家", isClientIdMatch ? "是" : "否", isNameMatch ? "是" : "否"));

        if (m_isLaunching) {
            LOG_CMD_JOIN("│   ├─ 🛡 状态: 处于启动保护模式，尝试匹配现有槽位...");
            quint8 existingPid = 0;

            for(auto it = m_players.begin(); it != m_players.end(); ++it) {
                if (it.value().name.compare(clientPlayerName, Qt::CaseInsensitive) == 0 &&
                        it.value().joinSource == Launcher) {
                    existingPid = it.key();
                    break;
                }
            }

            if (existingPid != 0) {
                int slotIdx = getSlotIndexByPid(existingPid);

                LOG_CMD_JOIN(QString("🔄 [槽位接管] 检测到真实魔兽连入: 玩家 [%1]")
                             .arg(clientPlayerName));
                LOG_CMD_JOIN(QString("│   ├─ 继承 PID: %1").arg(existingPid));
                LOG_CMD_JOIN(QString("│   └─ 继承槽位: %1 (Index: %2)")
                             .arg(slotIdx + 1).arg(slotIdx));

                PlayerData &playerData = m_players[existingPid];
                playerData.name = clientPlayerName;
                if (isHostPlayer) {
                    playerData.isVisualHost = true;
                    m_gameCreator = clientPlayerName;
                }

                // A. 断开旧的虚拟 Socket
                if (playerData.socket && playerData.socket != socket) {
                    LOG_CMD_JOIN(QString("│   ├─ 🧹 清理虚拟通道 (SocketID: %1)").arg(playerData.socket->socketDescriptor()));
                    playerData.socket->disconnect(this);
                    playerData.socket->disconnectFromHost();
                }

                // B. 连接新的物理 Socket
                playerData.socket = socket;
                playerData.extIp = socket->peerAddress();
                playerData.extPort = socket->peerPort();
                playerData.intIp = QHostAddress(qToBigEndian(clientInternalIP));
                playerData.intPort = clientInternalPort;
                playerData.joinedTime = now;
                playerData.lastResponseTime = now;

                // C. 标记状态：替换成功
                playerData.isReady = true;
                playerData.isRealConnection = true;
                LOG_CMD_JOIN(QString("│   └─ ✅ 替换完成，魔兽进程已成功接管 PID %1").arg(existingPid));

                // D. 发射信号，由 BotManager 处理后续握手包下发和 Launcher 状态同步
                emit playerTransitioned(existingPid, currentClientId, clientPlayerName);
                syncPlayerReadyStates();
                checkRealConnection();
                return;
            }
        }

        // 1.1 房主校验
        LOG_CMD_JOIN(QString("│   ├─ 🔍 房主校验: 预设[%1] vs 玩家[%2] -> %3")
                     .arg(m_gameCreator, clientPlayerName, isNameMatch ? "✅ 匹配" : "❌ 不匹配"));

        // 1.2 逻辑判断：房主是否在场。匹配局按名单进房，不要求房主先到。
        if (m_matchRosterActive) {
            if (isHostPlayer && isHostJoined()) {
                LOG_WARNING("│   └─ 🛑 [拒绝] 匹配房主已在场");
                socket->write(createW3GSRejectJoinPacket(BAD_GAME));
                socket->disconnectFromHost();
                return;
            }
            if (isHostPlayer && !isHostJoined()) {
                LOG_CMD_JOIN(QString("│   ├─ 👑 [匹配房主到达] %1").arg(clientPlayerName));
                emit hostJoinedGame(clientPlayerName, now);
            }
        } else if (!isHostJoined()) {
            if (!isHostPlayer) {
                LOG_WARNING(QString("│   └─ 🛑 [拒绝] 触发 0x05: 锁定房主模式 (等待: %1, 实际: %2)").arg(m_gameCreator, clientPlayerName));
                socket->write(createW3GSRejectJoinPacket(BAD_GAME));
                socket->flush();
                socket->disconnectFromHost();
                return;
            }
            LOG_CMD_JOIN(QString("│   ├─ 👑 [房主到达] 房间锁定解除，允许其他人加入"));
            emit hostJoinedGame(clientPlayerName, now);
        }
        else if (isHostPlayer) {
            LOG_WARNING("│   └─ 🛑 [拒绝] 触发 0x05: 防止重名攻击，房主已在场");
            socket->write(createW3GSRejectJoinPacket(BAD_GAME));
            socket->disconnectFromHost();
            return;
        }

        // 2. 槽位分配
        int slotIndex = -1;
        if (m_matchRosterActive) {
            slotIndex = matchSlotIndexFor(currentClientId, clientPlayerName);
            if (slotIndex < 0) {
                LOG_WARNING(QString("│   └─ 🛑 [拒绝] 玩家 %1 不在匹配名单中").arg(clientPlayerName));
                socket->write(createW3GSRejectJoinPacket(BAD_GAME));
                socket->flush();
                socket->disconnectFromHost();
                return;
            }
            if (slotIndex >= m_gameSlots.size() || m_gameSlots[slotIndex].slotStatus != Open || m_gameSlots[slotIndex].pid != 0) {
                LOG_ERROR(QString("│   └─ 🛑 [拒绝] 匹配槽位 %1 不可用").arg(slotIndex));
                socket->write(createW3GSRejectJoinPacket(FULL));
                socket->flush();
                socket->disconnectFromHost();
                return;
            }
            LOG_CMD_JOIN(QString("│   ├─ 📍 [匹配分配] 玩家[%1] -> Slot %2").arg(clientPlayerName).arg(slotIndex + 1));
        } else if (m_isSoloMode) {
            // 1. 统计当前房间内的真人数量 (不含机器人)
            int currentHumanCount = 0;
            for (const auto &slot : qAsConst(m_gameSlots)) {
                if (slot.slotStatus == Occupied && slot.pid != 0 && slot.pid != m_botPid) {
                    currentHumanCount++;
                }
            }

            // 2. 奇偶判定规则：
            // 第0、2、4...个加入的玩家 -> 去左边 (Sentinel, 0-4)
            // 第1、3、5...个加入的玩家 -> 去右边 (Scourge, 5-9)
            bool preferLeftSide = (currentHumanCount % 2 == 0);

            // 房主特权：房主始终强制尝试先占领左边
            if (isHostPlayer) {
                preferLeftSide = true;
            }

            // 3. 执行分配
            if (preferLeftSide) {
                // 优先找左边 (0-4)
                for (int i = 0; i < 5; ++i) {
                    if (m_gameSlots[i].slotStatus == Open) { slotIndex = i; break; }
                }
                // 如果左边满了(超过5人)，尝试去右边 (5-9)
                if (slotIndex == -1) {
                    for (int i = 5; i < 10; ++i) {
                        if (m_gameSlots[i].slotStatus == Open) { slotIndex = i; break; }
                    }
                }
            } else {
                // 优先找右边 (5-9)
                for (int i = 5; i < 10; ++i) {
                    if (m_gameSlots[i].slotStatus == Open) { slotIndex = i; break; }
                }
                // 如果右边满了，尝试去左边 (0-4)
                if (slotIndex == -1) {
                    for (int i = 0; i < 5; ++i) {
                        if (m_gameSlots[i].slotStatus == Open) { slotIndex = i; break; }
                    }
                }
            }

            // 4. 观战/裁判位处理 (Slot 11, 12)
            if (slotIndex == -1 && m_gameSlots.size() > 10) {
                for (int i = 10; i < m_gameSlots.size(); ++i) {
                    if (m_gameSlots[i].slotStatus == Open) {
                        slotIndex = i;
                        break;
                    }
                }
            }

            QString sideName = (slotIndex < 5) ? "近卫" : (slotIndex < 10 ? "天灾" : "裁判位");
            LOG_CMD_JOIN(QString("│   ├─ 📍 [SOLO分配] 玩家[%1] 序列:%2 -> 分配至%3 Slot %4")
                         .arg(clientPlayerName)
                         .arg(currentHumanCount)
                         .arg(sideName)
                         .arg(slotIndex + 1));
        } else {
            LOG_CMD_JOIN(QString("│   ├─ 🔍 [普通分配] 模式: 顺序查找 | 玩家: %1").arg(clientPlayerName));

            for (int i = 0; i < m_gameSlots.size(); ++i) {
                if (m_gameSlots[i].slotStatus == Open && m_gameSlots[i].pid == 0) {
                    slotIndex = i;
                    LOG_CMD_JOIN(QString("│   └─ ✅ 匹配成功: 选中第一个可用槽位 Slot %1").arg(i + 1));
                    break;
                }
            }

            if (slotIndex == -1) {
                LOG_ERROR(QString("│   └─ ❌ 匹配失败: 房间已满，无法为玩家 [%1] 分配位置").arg(clientPlayerName));
            }
        }

        if (slotIndex == -1) {
            LOG_ERROR(QString("│   └─ 🛑 [拒绝] 触发 0x05: 房间物理槽位已满 (Total Slots: %1)").arg(m_gameSlots.size()));
            socket->write(createW3GSRejectJoinPacket(FULL));
            socket->flush();
            socket->disconnectFromHost();
            return;
        }

        if (m_gameStarted) {
            LOG_WARNING("│   └─ 🛑 [拒绝] 触发 0x05: 游戏已经处于 Started 状态");
            socket->write(createW3GSRejectJoinPacket(STARTED));
            socket->flush();
            socket->disconnectFromHost();
            return;
        }

        // 分配 PID
        QString existingPids;
        quint8 botPidFound = 0;

        for(auto it = m_players.begin(); it != m_players.end(); ++it) {
            existingPids += QString::number(it.key()) + " ";
            if (it.key() == m_botPid) botPidFound = m_botPid;
        }

        // 执行分配
        quint8 newPid = findFreePid();

        LOG_CMD_JOIN(QString("🔍 [PID 分配诊断] 玩家: %1").arg(clientPlayerName));
        LOG_CMD_JOIN(QString("│   ├─ 📊 当前已存 PID: [ %1]").arg(existingPids));
        LOG_CMD_JOIN(QString("│   ├─ 🤖 机器人 PID: %1").arg(botPidFound != 0 ? QString::number(botPidFound) : "未找到(危险!)"));

        if (newPid == 0) {
            LOG_ERROR("│   └─ 🛑 [拒绝] 触发 0x05: PID 资源池枯竭 (findFreePid 返回 0)");
            socket->write(createW3GSRejectJoinPacket(FULL));
            socket->disconnectFromHost();
            return;
        }

        if (newPid == botPidFound) {
            LOG_CRITICAL(QString("│   └─ 💥 [严重冲突] 新玩家分配了 PID %1，但这与机器人重叠！").arg(newPid));
            while (m_players.contains(newPid) || newPid == m_botPid) {
                newPid++;
            }
            LOG_CMD_JOIN(QString("│   └─ 🔧 自动修正为: PID %1").arg(newPid));
        } else {
            LOG_CMD_JOIN(QString("│   └─ ✅ 分配成功: PID %1 (无冲突)").arg(newPid));
        }

        m_gameSlots[slotIndex].pid = newPid;
        m_gameSlots[slotIndex].slotStatus = Occupied;
        m_gameSlots[slotIndex].downloadStatus = DownloadStart;
        m_gameSlots[slotIndex].computer = Human;

        // 注册玩家
        PlayerData playerData;
        playerData.pid = newPid;
        playerData.name = clientPlayerName;
        playerData.socket = socket;
        playerData.extIp = socket->peerAddress();
        playerData.extPort = socket->peerPort();
        playerData.intIp = QHostAddress(qToBigEndian(clientInternalIP));
        playerData.intPort = clientInternalPort;
        playerData.language = "en";
        playerData.codec = QTextCodec::codecForName("Windows-1252");
        playerData.lastResponseTime = now;
        playerData.lastDownloadTime = now;
        playerData.isVisualHost = isHostPlayer;
        playerData.readyCountdown = 10;
        playerData.isReady = isHostPlayer || m_matchRosterActive || (m_isLaunching && isInWhitelist);
        playerData.joinedTime = now;
        playerData.lastResponseTime = now;
        playerData.clientId = currentClientId;

        if (isHostPlayer) {
            m_gameCreator = clientPlayerName;
        }

        if (!playerData.clientId.isEmpty()) {
            LOG_CMD_JOIN(QString("🔗 [关联成功] 玩家: %1 <-> ClientId: %2")
                         .arg(clientPlayerName, playerData.clientId));
        } else {
            LOG_WARNING(QString("⚠ [关联失败] 玩家 %1 确实没有申报 ClientId").arg(clientPlayerName));
        }
        if (preJoinData.joinSource == War3Client) {
            playerData.joinSource = War3Client;
            playerData.isRealConnection = true;
            LOG_CMD_JOIN(QString("👤 [%1] 来源: 魔兽客户端").arg(clientPlayerName));
        } else {
            playerData.joinSource = Launcher;
            playerData.isRealConnection = false;
            LOG_CMD_JOIN(QString("👤 [%1] 来源: 平台客户端").arg(clientPlayerName));
        }

        m_players.insert(newPid, playerData);
        setGameState(GAME_STATE_INROOM, currentClientId);

        if (!currentClientId.isEmpty() || !clientPlayerName.isEmpty()) {
            emit playerJoined(currentClientId, clientPlayerName);
        }

        LOG_CMD_JOIN(QString("│   ├─ 💾 玩家注册: PID %1 (Slot %2)").arg(newPid).arg(slotIndex));
        int humanCount = qMax(0, m_players.size() - 1);
        emit playerCountChanged(humanCount);
        LOG_CMD_JOIN(QString("│   ├─ 👥 状态更新: 房间真人数量变动为 %1，已发射同步信号").arg(humanCount));

        // 3. 构建握手响应
        QByteArray finalPacket;
        QHostAddress hostIp = socket->peerAddress();
        quint16 hostPort = m_udpSocket->localPort();

        finalPacket.append(createW3GSSlotInfoJoinPacket(newPid, hostIp, hostPort)); // 0x04
        finalPacket.append(createPlayerInfoPacket(m_botPid, m_botDisplayName, QHostAddress("0.0.0.0"), 0, QHostAddress("0.0.0.0"), 0)); // 0x06 (Bot)

        for (auto it = m_players.begin(); it != m_players.end(); ++it) {
            const PlayerData &playerData = it.value();
            if (playerData.pid == newPid || playerData.pid == m_botPid || playerData.socket == nullptr) continue;
            finalPacket.append(createPlayerInfoPacket(playerData.pid, playerData.name, playerData.extIp, playerData.extPort, playerData.intIp, playerData.intPort));
        }

        finalPacket.append(createW3GSMapCheckPacket()); // 0x3D
        finalPacket.append(createW3GSSlotInfoPacket()); // 0x09

        socket->write(finalPacket);
        socket->flush();

        LOG_CMD_JOIN("│   ├─ 📤 发送握手: 0x04 -> 0x06 -> 0x3D -> 0x09");

        // 4. 广播
        QByteArray newPlayerInfoPacket = createPlayerInfoPacket(
                    playerData.pid, playerData.name, playerData.extIp, playerData.extPort, playerData.intIp, playerData.intPort);
        broadcastPacket(newPlayerInfoPacket, newPid);
        sendJoinRoomMessage(clientPlayerName);
        syncPlayerReadyStates();
        broadcastSlotInfo();
        LOG_CMD_JOIN("│   └─ 📢 广播状态: 同步新玩家信息 & 刷新槽位");
        dumpPlayers(Logger::LOG_CMD_JOIN);
        break;
    }

    case W3GS_LEAVEREQ: // [0x21] 客户端发送离开房间
    {
        LOG_INFO(QString("│   └─ 👋 [离开请求] 来源: %1").arg(socket->peerAddress().toString()));
        socket->disconnectFromHost();
        break;
    }

    case W3GS_GAMELOADED_SELF: // [0x23] 客户端发送加载完成信号
    {
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        qint64 duration = now - m_loadingStartTime;

        m_players[currentPid].isFinishedLoading = true;
        m_players[currentPid].lastResponseTime = now;
        m_players[currentPid].loadDurationMs = duration;

        LOG_INFO(QString("⏳ [加载完成] 玩家: %1 (PID: %2) | 耗时: %3ms")
                 .arg(m_players[currentPid].name)
                 .arg(currentPid).arg(duration));

        emit gameLoadedSelf(currentPid, getClientIdByPid(currentPid), getPlayers());

        // 触发检查
        checkAllPlayersLoaded();
        break;
    }

    case W3GS_OUTGOING_ACTION: // [0x26] 客户端发送的游戏内操作
    {
        if (payload.size() < 4) {
            LOG_ERROR(QString("❌ [W3GS] 动作包长度不足: %1").arg(payload.size()));
            return;
        }

        QByteArray crcData = payload.left(4);
        QDataStream crcStream(crcData);
        quint32 crcValue;

        crcStream.setByteOrder(QDataStream::LittleEndian);
        crcStream >> crcValue;

        QByteArray actionData = payload.mid(4);

        if (!actionData.isEmpty()) {
            // [动作拦截入口] 统一解析、分类并记录日志（为 AI 反作弊与 3D 轨迹统计做准备）
            processPlayerActions(currentPid, playerName, actionData);

            unsigned char actionId = static_cast<unsigned char>(actionData[0]);
            qint64 currentTime = QDateTime::currentMSecsSinceEpoch();

            if (actionId == 0x60 || actionId == 0x6B)
            {
                // 获取当前房间关联的所有 ClientId
                QStringList roomClientIds = getClientIdsInRoom();

                // 阶段 1: 捕获房主发出的合法指令 (0x60)
                if (actionId == 0x60) {
                    // 使用 constData() 确保遇到 \0 时截断字符串，防止带入垃圾字节导致对比失败
                    QString chatContent = QString::fromLocal8Bit(actionData.mid(9).constData()).trimmed();

                    // 校验：必须是房主发的，且必须符合地图指令格式
                    LOG_CMD_MAP("┌────────────────────────────────────────────────────────");
                    LOG_CMD_MAP(QString("🎯 [动作捕获] 来源玩家: %1 | PID: %2").arg(playerName).arg(currentPid));
                    LOG_CMD_MAP(QString("│   ├─ 📝 内容文本: [%1]").arg(chatContent));

                    bool isHost = isVisualHostSend(currentPid);
                    bool isMapCmd = isMapCommand(chatContent);
                    int latencyMs = 0;
                    int requestedLatencyMs = 0;
                    bool latencyRecognized = false;
                    bool latencyQuery = false;
                    bool latencyNumeric = false;
                    {
                        const QStringList latencyParts = chatContent.mid(1).split(QLatin1Char(' '), Qt::SkipEmptyParts);
                        if (chatContent.startsWith(QLatin1Char('-')) && !latencyParts.isEmpty()) {
                            const QString latencyCmd = latencyParts.at(0).toLower();
                            latencyRecognized = latencyCmd == QLatin1String("latency")
                                    || latencyCmd == QLatin1String("lat")
                                    || latencyCmd == QLatin1String("l");
                            if (latencyRecognized && latencyParts.size() < 2) {
                                latencyQuery = true;
                            } else if (latencyRecognized) {
                                bool latencyOk = false;
                                const int parsed = latencyParts.at(1).toInt(&latencyOk);
                                if (latencyOk) {
                                    latencyNumeric = true;
                                    requestedLatencyMs = parsed;
                                    latencyMs = qBound(10, parsed, 100);
                                }
                            }
                        }
                    }

                    LOG_CMD_MAP(QString("│   ├─ 👑 房主校验: %1 | 🗺 指令规则: %2")
                                .arg(isHost ? "✅ 是房主" : "❌ 非房主", isMapCmd ? "✅ 匹配" : "❌ 不匹配"));

                    if (latencyRecognized) {
                        if (!isHost) {
                            LOG_CMD_LAT(QString("│   └─ 🛑 非房主 %1 不能设置延迟").arg(playerName));
                        } else if (latencyQuery) {
                            LOG_CMD_LAT(QString("│   └─ 🔍 房主查询当前游戏延迟: %1 ms").arg(m_gameTickInterval));
                            announceCurrentGameTickInterval();
                        } else if (!latencyNumeric) {
                            LOG_CMD_LAT(QString("│   └─ ⚠ 游戏内延迟参数无效: [%1]，允许范围 10-100 ms").arg(chatContent));
                        } else {
                            if (requestedLatencyMs != latencyMs) {
                                LOG_CMD_LAT(QString("│   └─ 🚀 请求 %1 ms 超出 10-100，按 %2 ms 生效").arg(requestedLatencyMs).arg(latencyMs));
                            } else {
                                LOG_CMD_LAT(QString("│   └─ 🚀 游戏内延迟指令生效: %1 ms").arg(latencyMs));
                            }
                            publishGameTickInterval(static_cast<quint16>(latencyMs));
                        }
                        LOG_CMD_MAP("└────────────────────────────────────────────────────────");
                    } else if (isHost && isMapCmd) {
                        m_mapCommandStartTime = currentTime;
                        m_receivedMapCommand = chatContent;

                        LOG_CMD_MAP(QString("│   └─ 🔒 [指令锁定] 记录激活指令: [%1]，开始闭环测时").arg(chatContent));
                        LOG_CMD_MAP("└────────────────────────────────────────────────────────");

                        emit designatedActionReceived(actionId, currentPid, playerName, 0, chatContent, roomClientIds);
                    } else {
                        LOG_CMD_MAP("│   └─ ⏭ 跳过锁定: 不满足 (房主 && 有效地图指令)");
                        LOG_CMD_MAP("└────────────────────────────────────────────────────────");
                    }
                }
                // 阶段 2: 捕获随后的同步包 (0x6B)
                else if (actionId == 0x6B) {
                    // 只有房主产生的 0x6B 且之前有锁定指令时才计算闭环
                    LOG_CMD_MAP("┌────────────────────────────────────────────────────────");
                    LOG_CMD_MAP(QString("🎯 [动作捕获] 来源玩家: %1 | PID: %2").arg(playerName).arg(currentPid));
                    LOG_CMD_MAP(QString("│   ├─ 📌 当前挂起的激活指令: [%1]").arg(m_receivedMapCommand.isEmpty() ? "(空)" : m_receivedMapCommand));

                    if (isVisualHostSend(currentPid) && !m_receivedMapCommand.isEmpty()) {
                        if (m_mapCommandStartTime > 0 && (currentTime - m_mapCommandStartTime < 30000)) {
                            quint32 interval = static_cast<quint32>(currentTime - m_mapCommandStartTime);

                            LOG_CMD_MAP(QString("│   └─ 🏁 [测时完成] 地图指令 [%1] 耗时: %2 ms，发射回执信号")
                                        .arg(m_receivedMapCommand).arg(interval));
                            LOG_CMD_MAP("└────────────────────────────────────────────────────────");

                            emit designatedActionReceived(actionId, currentPid, playerName, interval, m_receivedMapCommand, roomClientIds);

                            m_mapCommandStartTime = 0;
                            m_receivedMapCommand.clear();
                        } else {
                            LOG_CMD_MAP(QString("│   └─ ⚠ [测时超时] 耗时超 30s，丢弃指令: %1").arg(m_receivedMapCommand));
                            LOG_CMD_MAP("└────────────────────────────────────────────────────────");
                            m_mapCommandStartTime = 0;
                            m_receivedMapCommand.clear();
                        }
                    } else {
                        LOG_CMD_MAP("│   └─ ℹ 常规地图同步 0x6B (非地图指令引起)");
                        LOG_CMD_MAP("└────────────────────────────────────────────────────────");
                        emit designatedActionReceived(actionId, currentPid, playerName, 0, "", roomClientIds);
                    }
                }
            }

            m_actionQueue.append({currentPid, actionData});
            m_players[currentPid].lastResponseTime = QDateTime::currentMSecsSinceEpoch();

            bool shouldLog = false;
            if (m_enableGameTickLog) {
                if (m_gameTickLogSpecificActionOnly) {
                    shouldLog = true;
                } else {
                    shouldLog = (m_actionLogCount % m_gameTickLogFrequency == 0);
                }
            }

            if (shouldLog) {
                QString hexData = actionData.toHex().toUpper();
                if (hexData.length() > 256) hexData = hexData.left(253) + "...";
                LOG_PLAYER_ACTION(QString("🎮 [游戏动作] 收到玩家指令 (0x26)"));
                LOG_PLAYER_ACTION(QString("│   ├─ 👤 来源: %1 (PID: %2)").arg(playerName).arg(currentPid));
                LOG_PLAYER_ACTION(QString("│   ├─ 🛡 CRC32: 0x%1").arg(QString::number(crcValue, 16).toUpper().rightJustified(8, '0')));
                LOG_PLAYER_ACTION(QString("│   ├─ 📦 数据: %1 (%2 bytes)").arg(hexData).arg(actionData.size()));
                LOG_PLAYER_ACTION(QString("│   └─ 📥 状态: 已加入广播队列 (当前队列深度: %1)").arg(m_actionQueue.size()));
            }

            m_actionLogCount++;

        } else {
            m_players[currentPid].lastResponseTime = QDateTime::currentMSecsSinceEpoch();

            // 如果允许记录空动作，且未开启仅记录特定动作，才打印空动作心跳
            if (m_enableEmptyActionLog && m_enableGameTickLog && !m_gameTickLogSpecificActionOnly) {
                LOG_DEBUG(QString("💓 [游戏心跳] 玩家 %1 发送了空动作包 (KeepAlive)").arg(currentPid));
            }
        }
        break;
    }

    case W3GS_OUTGOING_KEEPALIVE: // [0x27] 客户端发送的保持连接包
    {
        if (payload.size() < 5) {
            if (m_enableKeepAliveLog) {
                LOG_PLAYER_ACTION(QString("│   └─ ⚠ [警告] KeepAlive 包长度异常: %1 (期望 >= 5)").arg(payload.size()));
            }
            return;
        }

        QDataStream in(payload);
        in.setByteOrder(QDataStream::LittleEndian);

        quint8 unknownByte;
        quint32 checkSum;
        in >> unknownByte >> checkSum;

        qint64 now = QDateTime::currentMSecsSinceEpoch();
        m_players[currentPid].lastResponseTime = now;

        // 实时反作弊：记录本帧状态校验和并比对少数派
        if (m_acMonitor) {
            m_acMonitor->onKeepAliveChecksum(currentPid, checkSum);
        }

        // ✅ 0x27 纯心跳包：若心跳包开关开启，且总开关开启，且没有勾选“仅记录特定动作”，则按频率打印
        bool shouldLog = false;
        if (m_enableKeepAliveLog && m_enableGameTickLog && !m_gameTickLogSpecificActionOnly) {
            shouldLog = (m_keepAliveLogCount % m_gameTickLogFrequency == 0);
        }

        if (shouldLog) {
            LOG_PLAYER_ACTION(QString("💓 [保持连接] 收到心跳包 (0x27)"));
            LOG_PLAYER_ACTION(QString("│   ├─ 👤 来源: %1 (PID: %2)").arg(playerName).arg(currentPid));
            LOG_PLAYER_ACTION(QString("│   ├─ ❓ 标志: 0x%1").arg(QString::number(unknownByte, 16).toUpper().rightJustified(2, '0')));
            LOG_PLAYER_ACTION(QString("│   ├─ 🛡 校验: 0x%1 (CheckSum)").arg(QString::number(checkSum, 16).toUpper().rightJustified(8, '0')));
            LOG_PLAYER_ACTION(QString("│   └─ ⏱ 动作: 刷新活跃时间戳 -> %1").arg(now));
        }

        m_keepAliveLogCount++;

        break;
    }

    case W3GS_CHAT_TO_HOST: // [0x28] 客户端发送聊天/大厅指令
    {
        if (payload.size() < 3) return;

        QDataStream in(payload);
        in.setByteOrder(QDataStream::LittleEndian);

        quint8 numReceivers;
        in >> numReceivers;

        if (payload.size() < 1 + numReceivers + 2) {
            LOG_ERROR(QString("│   └─ ❌ [错误] 包长度不足 (Receivers: %1)").arg(numReceivers));
            return;
        }

        QList<quint8> receiverPids;
        for (int i = 0; i < numReceivers; ++i) {
            quint8 rpid;
            in >> rpid;
            receiverPids.append(rpid);
        }

        quint8 fromPid, flag;
        in >> fromPid >> flag;

        QTextCodec *codec  = getCodecByPid(currentPid);

        QString typeStr;
        switch(flag) {
        case 0x10: typeStr = "消息 (Message)"; break;
        case 0x11: typeStr = "变更队伍 (Team)"; break;
        case 0x12: typeStr = "变更颜色 (Color)"; break;
        case 0x13: typeStr = "变更种族 (Race)"; break;
        case 0x14: typeStr = "变更让分 (Handicap)"; break;
        case 0x20: typeStr = "扩展消息 (Extra)"; break;
        default:   typeStr = QString("未知 (0x%1)").arg(QString::number(flag, 16)); break;
        }

        LOG_NET_CHAT(QString("│   ├─ 👤 发送者: %1 (PID: %2)").arg(playerName).arg(currentPid));
        LOG_NET_CHAT(QString("│   ├─ 🚩 类型: %1").arg(typeStr));

        int currentOffset = 1 + numReceivers + 2; // 当前解析到的字节位置

        if (flag == 0x10) // [16] 聊天消息
        {
            if (currentOffset < payload.size()) {
                QByteArray rawMsg = payload.mid(currentOffset + (flag == 0x20 ? 4 : 0));
                // 1. 移除末尾的 \0
                if (rawMsg.endsWith('\0')) rawMsg.chop(1);

                // 2. 转码并立即去除前后空格
                QString msg = QString::fromUtf8(rawMsg).trimmed();
                 if (codec && (msg.contains(QChar(0xFFFD)) || msg.isEmpty())) {
                     msg = codec->toUnicode(rawMsg).trimmed();
                 }

                // 3. 检查处理后是否为空
                if (msg.isEmpty()) return;

                LOG_NET_CHAT(QString("│   └─ 💬 内容: %1").arg(msg));

                // A. 指令处理
                if (msg.startsWith("/")) {
                    LOG_NET_CHAT(QString("│   └─ ⚡ [指令] 检测到命令，转交机器人处理..."));
                    handleChatCommand(currentPid, msg);
                }
                // B. 普通聊天转发
                else {
                    bool isToAll = (numReceivers == 0 || receiverPids.contains(m_botPid));
                    LOG_NET_CHAT(QString("│   └─ 💬 [%1] 对 [%2] 说: %3")
                             .arg(playerName, isToAll ? "所有人" : "指定玩家", msg));
                    relayPlayerMessage(currentPid, msg, isToAll ? QList<quint8>() : receiverPids);
                }
            }
        }
        else if (flag >= 0x11 && flag <= 0x14) // [17-20] 状态变更请求
        {
            if (currentOffset < payload.size()) {
                quint8 byteVal;
                in >> byteVal;

                QString actionLog;

                switch(flag) {
                case 0x11: // Team
                    actionLog = QString("请求换至队伍: %1").arg(byteVal);
                    break;
                case 0x12: // Color
                    actionLog = QString("请求更换颜色: %1").arg(byteVal);
                    break;
                case 0x13: // Race
                {
                    QString raceStr;
                    if(byteVal == 1) raceStr = "Human";
                    else if(byteVal == 2) raceStr = "Orc";
                    else if(byteVal == 3) raceStr = "Undead";
                    else if(byteVal == 4) raceStr = "NightElf";
                    else raceStr = "Random";
                    actionLog = QString("请求更换种族: %1 (%2)").arg(raceStr).arg(byteVal);
                }
                    break;
                case 0x14: // Handicap
                    actionLog = QString("请求变更生命值: %1%").arg(byteVal);
                    break;
                }

                LOG_NET_CHAT(QString("│   └─ ⚙ 动作: %1").arg(actionLog));
            }
        }
        else if (flag == 0x20) // [32] 带额外标志的消息
        {
            if (payload.size() >= currentOffset + 4) {
                quint32 extraFlags;
                in >> extraFlags;

                QByteArray rawMsg = payload.mid(currentOffset + 4);
                if (rawMsg.endsWith('\0')) rawMsg.chop(1);
                QString msg = codec->toUnicode(rawMsg).trimmed();

                if (msg.isEmpty()) return;

                LOG_NET_CHAT(QString("│   ├─ 🔧 额外标志: %1").arg(extraFlags));
                LOG_NET_CHAT(QString("│   └─ 💬 内容: %1").arg(msg));

                // A. 游戏内指令处理
                if (msg.startsWith("/")) {
                    LOG_NET_CHAT(QString("│   └─ ⚡ [/] 游戏内检测到命令，转交处理..."));
                    handleChatCommand(currentPid, msg);
                }
                // B. 游戏内聊天转发
                else {
                    if (msg.startsWith("-")) {
                        if (isMapCommand(msg)) {
                            QString cmdLower = msg.trimmed().toLower();
                            LOG_NET_CHAT(QString("│   └─ 🗺 [地图指令] 捕捉到合法指令: %1").arg(cmdLower));

                        }
                    }
                    bool isToAll = (numReceivers == 0 || receiverPids.contains(m_botPid));
                    relayPlayerMessage(currentPid, msg, isToAll ? QList<quint8>() : receiverPids, extraFlags);
                }
            }
        }
        else {
            LOG_NET_CHAT("│   └─ ⚠ [未知] 无法解析的 Payload 数据");
        }
        break;
    }

    case W3GS_CLIENTINFO: // [0x37] 客户端信息
        LOG_INFO(QString("ℹ️ [W3GS] 客户端 PID %1 已确认收到槽位信息 (0x37)").arg((quint8)payload[8]));
        break;

    case W3GS_STARTDOWNLOAD: // [0x3F] 客户端主动请求开始下载
    {
        PlayerData &playerData = m_players[currentPid];

        LOG_INFO(QString("📥 [W3GS] 收到请求: 0x3F (StartDownload)"));
        LOG_INFO(QString("│   └─ 👤 玩家: %1 (PID: %2)").arg(playerData.name).arg(currentPid));

        if (playerData.isDownloadStart) {
            LOG_INFO("│   └─ ⚠ 忽略: 已经在下载进程中");
            return;
        }

        bool validSlot = false;
        for (int i = 0; i < m_gameSlots.size(); ++i) {
            if (m_gameSlots[i].pid == currentPid) {
                if (m_gameSlots[i].downloadStatus != Completed) {
                    m_gameSlots[i].downloadStatus = DownloadStart   ;
                    validSlot = true;
                }
                break;
            }
        }

        if (validSlot) {
            initiateMapDownload(currentPid);
        } else {
            LOG_INFO("│   └─ ℹ️ 忽略: 玩家已有地图或槽位无效");
        }
        break;
    }

    case W3GS_MAPSIZE: // [0x42] 客户端报告地图状态
    {
        if (payload.size() < 9) return;
        QDataStream in(payload);
        in.setByteOrder(QDataStream::LittleEndian);
        quint32 unknown; quint8 sizeFlag; quint32 clientMapSize;
        in >> unknown >> sizeFlag >> clientMapSize;

        quint32 hostMapSize = m_war3Map.getMapSize();
        PlayerData &playerData = m_players[currentPid];
        playerData.lastResponseTime = QDateTime::currentMSecsSinceEpoch();

        if (sizeFlag != 1 && sizeFlag != 3) {
            LOG_INFO(QString("⚠ [W3GS] 收到罕见 Flag: %1 (Size: %2)").arg(sizeFlag).arg(clientMapSize));
        }

        bool isMapMatched = (clientMapSize == hostMapSize && sizeFlag == 1);
        bool isDownloadFinished = (clientMapSize == hostMapSize);

        bool slotUpdated = false;
        for (int i = 0; i < m_gameSlots.size(); ++i) {
            if (m_gameSlots[i].pid == currentPid) {

                // [A] 下载完成
                if (isMapMatched || isDownloadFinished) {
                    if (m_gameSlots[i].downloadStatus != Completed) {
                        m_gameSlots[i].downloadStatus = Completed;
                        playerData.isDownloadStart    = false;
                        slotUpdated = true;
                        LOG_INFO("│   └─ ✅ 状态: 地图完整/校验通过");
                    }
                }
                // [B] 需要下载
                else {
                    if (m_gameSlots[i].downloadStatus != DownloadStart   ) {
                        m_gameSlots[i].downloadStatus = DownloadStart   ;
                    }

                    // 情况 1: 初始请求 / 开始下载 (Flag=1)
                    if (sizeFlag == 1) {
                        if(clientMapSize == 0) {
                            initiateMapDownload(currentPid);
                        }
                    }
                    // 情况 2: 进度同步 / 重传请求 (Flag=3)
                    else {
                        // 每传输 ~1MB 触发一次
                        if (clientMapSize % (1024 * 1024) < 2000) {
                            LOG_INFO(QString("🔄 重发分块"));
                            LOG_INFO(QString("│   ├─ 💻 客户端报告: %1").arg(clientMapSize));
                            LOG_INFO(QString("│   ├─ 💻 服务端最后: %1").arg(playerData.lastDownloadOffset));
                            LOG_INFO(QString("│   ├─ 💻 服务端当前: %1").arg(playerData.currentDownloadOffset));
                        }
                        if(playerData.lastDownloadOffset != clientMapSize) {
                            sendNextMapPart(currentPid);
                            LOG_ERROR(QString("│   └─ ❌ 客户端(%1) != 服务端(%2) 需要重传").arg(clientMapSize, playerData.lastDownloadOffset));
                        } else {
                            if (clientMapSize % (1024 * 1024) < 2000) {
                                LOG_INFO(QString("│   └─ ✅ 客户端(%1) == 服务端(%2) 无需重传").arg(clientMapSize, playerData.lastDownloadOffset));
                            }
                        }
                    }
                }
                break;
            }
        }
        if (slotUpdated) broadcastSlotInfo();
        break;
    }

    case W3GS_MAPPARTOK: //  [0x44] 客户端报告成功
    {
        if (payload.size() < 10) return;
        QDataStream in(payload);
        in.setByteOrder(QDataStream::LittleEndian);
        quint8 fromPid, toPid; quint32 unknownFlag, clientOffset;
        in >> fromPid >> toPid >> unknownFlag >> clientOffset;

        if (m_mapSize == 0) return;

        if (m_players.contains(currentPid)) {
            PlayerData &playerData = m_players[currentPid];
            qint64 now = QDateTime::currentMSecsSinceEpoch();

            playerData.lastResponseTime = now;
            playerData.lastDownloadOffset = clientOffset;

            // 每传输 ~1MB 触发一次
            if (playerData.lastDownloadOffset % (1024 * 1024) < 2000) {
                LOG_INFO(QString("🔄 接收成功"));
                LOG_INFO(QString("│   └─ ✅ 客户端接收: %1").arg(clientOffset));
                int percent = (int)((double)playerData.lastDownloadOffset / m_mapSize * 100);
                if (percent > 99) percent = 99;
                LOG_INFO(QString("📤 [分块传输] 缓冲中... %1% (Offset: %2)")
                         .arg(percent)
                         .arg(playerData.lastDownloadOffset));
                bool needBroadcast = false;
                for (int i = 0; i < m_gameSlots.size(); ++i) {
                    if (m_gameSlots[i].pid == toPid) {
                        quint8 oldStatus = m_gameSlots[i].downloadStatus;
                        if (oldStatus != Completed && percent > oldStatus && (percent - oldStatus >= 5)) {
                            m_gameSlots[i].downloadStatus = static_cast<quint8>(percent);
                            needBroadcast = true;
                        }
                        break;
                    }
                }
                if (needBroadcast) broadcastSlotInfo();
            }

            // 传输完成判断
            if (playerData.lastDownloadOffset >= m_mapSize) {
                LOG_INFO(QString("✅ [分块传输] 传输完成: %1").arg(playerData.name));
                LOG_INFO(QString("│   ├─ 📊 数据统计: %1 / %2 bytes").arg(playerData.currentDownloadOffset).arg(m_mapSize));

                playerData.isDownloadStart = false;

                // 更新槽位为 100%
                for (int i = 0; i < m_gameSlots.size(); ++i) {
                    if (m_gameSlots[i].pid == toPid) {
                        m_gameSlots[i].downloadStatus = 100;
                        break;
                    }
                }
                broadcastSlotInfo();

                // 发送完成确认包
                playerData.socket->write(createW3GSSlotInfoPacket());
                playerData.socket->flush();
                return;
            }

            // 每 1 秒计算一次平均速度
            qint64 elapsed = now - playerData.lastSpeedUpdateTime;
            if (elapsed >= 1000) {
                // 速度 = (这段时间发的字节 / 1024) / (秒)
                playerData.currentSpeedKBps = (playerData.bytesSentInWindow / 1024.0) / (elapsed / 1000.0);

                // 重置窗口
                playerData.bytesSentInWindow = 0;
                playerData.lastSpeedUpdateTime = now;

                LOG_INFO(QString("📊 [下载监控] 玩家: %1 | 进度: %2% | 速度: %3 KB/s")
                         .arg(playerData.name)
                         .arg((int)((double)playerData.lastDownloadOffset/m_mapSize*100))
                         .arg(playerData.currentSpeedKBps, 0, 'f', 1));
            }

            // 发送下一块
            sendNextMapPart(currentPid);
        }
        break;
    }

    case W3GS_MAPPARTNOTOK: // [0x45] 客户端报告失败
    {
        quint32 unknownValue = 0;
        QString rawHex = payload.toHex().toUpper();

        if (payload.size() >= 4) {
            QDataStream in(payload);
            in.setByteOrder(QDataStream::LittleEndian);
            in >> unknownValue;
        }

        LOG_INFO(QString("🚀 下载错误 (C>S 0x45 W3GS_MAPPARTNOTOK) [pID: %1]").arg(currentPid));
        LOG_INFO(QString("│   ├─ ❓ [Unknown] Value: %1 (0x%2)")
                 .arg(unknownValue)
                 .arg(unknownValue, 8, 16, QChar('0')).toUpper());
        LOG_INFO(QString("│   ├─ 📦 [Payload] Raw: %1").arg(rawHex));

        LOG_INFO("│   └─ 可能原因: (以下错误会跳转到 Game.dll + 67FBF9) [v1.26.0.6401]");
        LOG_INFO("│   ├─ ❶ [Game.dll + 67FA78] 状态异常: 客户端期望偏移量 >= 地图总大小");
        LOG_INFO("│   ├─ ❷ [Game.dll + 67FA82] 偏移量不匹配: Packet Offset != Client Expected");
        LOG_INFO("│   ├─ ❸ [Game.dll + 67FA8C] 数据越界: (Offset + ChunkSize) > MapTotalSize");
        LOG_INFO("│   └─ ❹ [Game.dll + 67FAA3] CRC 校验失败: 算出值(EAX) != 包内值(Stack)");
        break;
    }

    case W3GS_PONG_TO_HOST: //  [0x46] 客户端回复 PING
    {
        if (payload.size() < 4) return;
        QDataStream in(payload);
        in.setByteOrder(QDataStream::LittleEndian);
        quint32 sentTick; in >> sentTick;

        PlayerData &playerData = m_players[currentPid];
        /*
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        quint32 nowTick = static_cast<quint32>(QDateTime::currentMSecsSinceEpoch() & 0xFFFFFFFF);
        playerData.currentLatency = nowTick - sentTick;
        playerData.lastResponseTime = now;
        */

        auto probeIt = playerData.pendingGamePingProbes.find(sentTick);
        if (probeIt == playerData.pendingGamePingProbes.end()) {
            LOG_DEBUG(QString("⚠ [Game Ping] 忽略未匹配或重复 Pong | PID: %1 | Tick: %2")
                      .arg(currentPid).arg(sentTick));
            break;
        }

        const qint64 nowMonotonic = monotonicMilliseconds();
        const qint64 latency = nowMonotonic - probeIt.value();
        playerData.pendingGamePingProbes.erase(probeIt);
        if (latency < 0 || latency > GAME_PING_PROBE_TIMEOUT_MS) {
            LOG_DEBUG(QString("⌛ [Game Ping] 忽略过期 Pong | PID: %1 | RTT: %2 ms")
                      .arg(currentPid).arg(latency));
            break;
        }

        playerData.currentLatency = static_cast<quint32>(qMax<qint64>(1, latency));
        playerData.lastPingUpdateTime = nowMonotonic;
        playerData.lastResponseTime = QDateTime::currentMSecsSinceEpoch();

        LOG_INFO(QString("💓 Pid: %1 | Pong: %2 ms").arg(currentPid).arg(playerData.currentLatency));

        // syncPingsToLauncher();
        break;
    }

    default:
        LOG_INFO(QString("│   └─ ❓ [未知包] 忽略处理"));
        break;
    }
}

void Client::handleChatCommand(quint8 senderPid, const QString &fullMsg)
{
    if (!m_players.contains(senderPid)) return;
    PlayerData &sender = m_players[senderPid];

    // 1. 解析指令和参数
    QString trimmed = fullMsg.trimmed();
    QStringList parts = trimmed.split(" ", Qt::SkipEmptyParts);
    if (parts.isEmpty()) return;

    QString cmd = parts[0].toLower();
    QString args = trimmed.mid(parts[0].length()).trimmed();

    LOG_CMD_ALL(QString("⚡ [指令处理器] 来源: %1 | 指令: %2 | 参数: %3")
             .arg(sender.name, cmd, args));

    // --- 分支 1: /ready ---
    if (cmd == "/ready" || cmd == "/unready" || cmd == "/swap") {
        if (isGameUnderway()) return;
    }
    if (cmd == "/ready") {
        if (!sender.isReady) {
            sender.isReady = true;
            sender.readyCountdown = 10;
            LOG_CMD_READY(QString("│   └─ ✅ 玩家 [%1] 已准备").arg(sender.name));

            // 获取着色后的名字
            QString cName = coloredGreenText(sender.name);

            MultiLangMsg msg;
            msg.add("zh_CN", QString("[%1] 已准备。").arg(cName))
                    .add("en", QString("[%1] is ready.").arg(cName));

            broadcastChatMessage(msg);
            syncPlayerReadyStates();
        }
        return;
    }

    // --- 分支 2: /unready ---
    else if (cmd == "/unready") {
        if (!sender.isVisualHost && BotManager::instance()->isRunningDebugMode()) {
            // 调试模式下非房主玩家总是自动准备（updateCountdowns），取消了下一秒也会被设回，直接说明
            MultiLangMsg msg;
            msg.add("zh_CN", QString("调试模式下所有玩家自动准备，不能取消准备。"))
                    .add("en", QString("Debug mode: all players are ready automatically; /unready is disabled."));
            sendChatMessage(msg, sender.pid);
            LOG_CMD_READY(QString("│   └─ ℹ [调试模式] 玩家 [%1] 输入 /unready：已提示不能取消").arg(sender.name));
            return;
        }
        if (sender.isReady && !sender.isVisualHost) {
            sender.isReady = false;
            sender.readyCountdown = 10;
            LOG_CMD_READY(QString("│   └─ 🔄 玩家 [%1] 取消准备").arg(sender.name));

            QString cName = coloredRedText(sender.name);
            QString cReady = coloredReady();

            MultiLangMsg msg;
            msg.add("zh_CN", QString("[%1] 取消了准备，请在 10 秒内输入 %2 重新准备。").arg(cName, cReady))
                    .add("en", QString("[%1] is no longer ready. Type %2 within 10s to ready up.").arg(cName, cReady));

            broadcastChatMessage(msg);
            syncPlayerReadyStates();
        } else if (sender.isVisualHost) {
            LOG_INFO("│   └─ ⚠ 房主无需取消准备");
        }
        return;
    }

    // --- 分支 3: /w 或 /whisper (房间内私聊转发) ---
    else if (cmd == "/w" || cmd == "/whisper") {
        if (parts.size() < 3) {
            LOG_INFO("│   └─ ❌ 私聊格式错误。用法: /w <玩家名> <内容>");
            return;
        }

        QString targetName = parts[1];
        QString content = trimmed.mid(trimmed.indexOf(targetName) + targetName.length()).trimmed();

        // 在房间内查找目标 PID
        quint8 targetPid = 0;

        for (auto it = m_players.begin(); it != m_players.end(); ++it) {
            if (it.value().name.compare(targetName, Qt::CaseInsensitive) == 0) {
                targetPid = it.key();
                break;
            }
        }

        if (targetPid == 0 || !m_players.contains(targetPid)) return;

        if (m_players[targetPid].socket) {
            LOG_INFO(QString("│   └─ 🔒 私聊转发: %1 -> %2").arg(sender.name, targetName));

            QByteArray msgBytes = content.toUtf8();
            QByteArray pkt = createW3GSChatFromHostPacket(msgBytes, senderPid, targetPid, ChatFlag::Message);
            m_players[targetPid].socket->write(pkt);
            m_players[targetPid].socket->flush();
        } else {
            LOG_INFO(QString("│   └─ ❌ 找不到目标玩家: %1").arg(targetName));
        }
    }
}

bool Client::disconnectPlayerByPid(quint8 pid)
{
    if (m_players.contains(pid)) {
        QTcpSocket *socket = m_players[pid].socket;
        if (socket && socket->state() == QAbstractSocket::ConnectedState) {
            LOG_CMD_LEAVE(QString("🔌 [主动断开] 触发 PID: %1 (%2) 的连接断开")
                          .arg(pid).arg(m_players[pid].name));
            socket->disconnectFromHost();
            return true;
        } else {
            LOG_CMD_LEAVE(QString("⚠ [断开失败] 玩家 %1 (PID: %2) 的 Socket 已失效或不在线")
                          .arg(m_players[pid].name).arg(pid));
            handlePlayerLeave(pid, LEAVE_LOBBY);
        }
    } else {
        LOG_CMD_LEAVE(QString("⚠ [断开失败] 找不到 PID 为 [%1] 的玩家").arg(pid));
    }
    return false;
}

bool Client::disconnectPlayerByClientId(const QString &clientId)
{
    if (clientId.isEmpty()) {
        LOG_CMD_LEAVE("⚠ [断开尝试] 传入的 ClientId 为空");
        return false;
    }

    quint8 pid = getPidByClientId(clientId);
    if (pid != 0 && m_players.contains(pid)) {
        QTcpSocket *socket = m_players[pid].socket;
        if (socket && socket->state() == QAbstractSocket::ConnectedState) {
            LOG_CMD_LEAVE(QString("🔌 [主动断开] 匹配 ClientId: [%1] | 玩家: %2 (PID: %3)")
                          .arg(clientId, m_players[pid].name).arg(pid));
            socket->disconnectFromHost();
            return true;
        } else {
            LOG_CMD_LEAVE(QString("⚠ [断开失败] 玩家 %1 (PID: %2) 的 Socket 已失效或不在线")
                          .arg(m_players[pid].name).arg(pid));
            handlePlayerLeave(pid, LEAVE_LOBBY);
        }
    } else {
        LOG_CMD_LEAVE(QString("⚠ [断开失败] 房间内找不到 ClientId 为 [%1] 的活跃玩家").arg(clientId));
    }
    return false;
}

bool Client::disconnectPlayerByUserName(const QString &userName)
{
    if (userName.isEmpty()) {
        LOG_CMD_LEAVE("⚠ [断开尝试] 传入的 UserName 为空");
        return false;
    }

    quint8 pid = getPidByUserName(userName);
    if (pid != 0 && m_players.contains(pid)) {
        QTcpSocket *socket = m_players[pid].socket;
        if (socket && socket->state() == QAbstractSocket::ConnectedState) {
            LOG_CMD_LEAVE(QString("🔌 [主动断开] 匹配 UserName: [%1] (PID: %2)")
                          .arg(userName).arg(pid));
            socket->disconnectFromHost();
            return true;
        } else {
            LOG_CMD_LEAVE(QString("⚠ [断开失败] 玩家 %1 (PID: %2) 的 Socket 已失效或不在线")
                          .arg(userName).arg(pid));
            handlePlayerLeave(pid, LEAVE_LOBBY);
        }
    } else {
        LOG_CMD_LEAVE(QString("⚠ [断开失败] 房间内找不到名字为 [%1] 的活跃玩家").arg(userName));
    }
    return false;
}

void Client::handlePlayerLeave(quint8 pidToRemove, LeaveReason leaveReason)
{
    if (pidToRemove == 0 || !m_players.contains(pidToRemove)) return;

    LOG_CMD_LEAVE("┌────────────────────────────────────────────────────────");
    LOG_CMD_LEAVE(QString("│ 🚪 [离开流程] 处理玩家 PID: %1 离开事件...").arg(pidToRemove));

    // --- 1. 预提取信息 ---
    PlayerData &playerData = m_players[pidToRemove];
    QString nameToRemove = playerData.name;
    QString clientIdToRemove = playerData.clientId;
    bool wasVisualHost = playerData.isVisualHost;
    QTcpSocket *socket = playerData.socket;

    // --- 2. 启动保护判定 ---
    int whitelistSize = m_playerWhitelist.size();
    int slotHumanCount = getHumanCount();

    int liveHumanCount = 0;
    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.key() != m_botPid) {
            liveHumanCount++;
        }
    }

    bool condWhitelistSolo = (whitelistSize <= 1);
    bool condLiveHumanSolo = (liveHumanCount <= 1);
    bool condSlotHumanSolo = (slotHumanCount <= 1);
    bool isSinglePlayerTest = condWhitelistSolo || condLiveHumanSolo || condSlotHumanSolo;

    bool isTransitioning = !isSinglePlayerTest &&
                           !m_allPlayersEntered &&
                           m_isLaunching &&
                           (playerData.joinSource == Launcher) &&
                           !playerData.isRealConnection;

    if (isTransitioning) {
        LOG_CMD_LEAVE(QString("│  ├─ ⏳ [启动保护] 玩家 [%1] (PID: %2) 的 Launcher 虚拟连接已断开，等待魔兽接管")
                      .arg(nameToRemove).arg(pidToRemove));
        if (socket) {
            m_playerSockets.removeAll(socket);
            m_playerBuffers.remove(socket);
        }
        playerData.socket = nullptr;
        LOG_CMD_LEAVE("└───────────────────────────────────────────────────────");
        return;
    }

    // 从白名单、保护列表、预报备数据中彻底抹除该玩家
    if (!nameToRemove.isEmpty()) {
        int removedCount = m_playerWhitelist.removeAll(nameToRemove);
        if (removedCount > 0) {
            LOG_CMD_LEAVE(QString("│  ├─ 📋 [白名单清理] 已移除玩家 [%1] (剩余白名单: %2 人)")
                          .arg(nameToRemove).arg(m_playerWhitelist.size()));
        }

        // 清理预加入缓存
        {
            QWriteLocker locker(&m_preJoinLock);
            m_preJoinData.remove(nameToRemove.toLower());
        }
    }

    if (!clientIdToRemove.isEmpty()) {
        // 清理启动保护名单
        m_protectionClientIds.remove(clientIdToRemove);
        // 清理冷却记录
        m_commandCooldowns.remove(clientIdToRemove);
        // 清理确认动作映射
        for (auto it = m_actionConfirmMap.begin(); it != m_actionConfirmMap.end(); ++it) {
            it.value().remove(clientIdToRemove);
        }
        LOG_CMD_LEAVE(QString("│  ├─ 🛡 [客户端清理] 已从保护名单/冷却表/动作对齐表中移除 ClientId: %1")
                      .arg(clientIdToRemove));
    }

    // --- 3. 向外发射玩家离开信号 ---
    if (!nameToRemove.isEmpty() || !clientIdToRemove.isEmpty()) {
        emit playerLeft(clientIdToRemove, nameToRemove);
        LOG_CMD_LEAVE(QString("│  ├─ 📢 [离开通知] 玩家: %1 | 客户端: %2 | 离开原因: %3")
                      .arg(nameToRemove, clientIdToRemove, leaveReasonToString(leaveReason)));
    }

    // 记录重入冷却逻辑
    QString identifier = clientIdToRemove.isEmpty() ? nameToRemove : clientIdToRemove;
    if (!identifier.isEmpty()) {
        PlayerRejoin playerRejoin;
        playerRejoin.leaveTime = QDateTime::currentMSecsSinceEpoch();
        playerRejoin.isVisualHost = wasVisualHost;
        m_rejoinCooldowns.insert(identifier, playerRejoin);
        LOG_CMD_LEAVE(QString("│  ├─ ⏳ [重入限制] 已记录玩家 [%1] 的离开时间，启用重入限制").arg(nameToRemove));
    }

    // --- 4. 房主交接逻辑 ---
    quint8 heirPid = 0;
    int oldHostSlotIndex = -1;
    int heirCurrentSlotIdx = -1;

    if (wasVisualHost) {
        LOG_CMD_LEAVE(QString("│  ├─ 👑 [房主交接] 原房主 [%1] 离线，开始寻找继承人...").arg(nameToRemove));

        for (int i = 0; i < m_gameSlots.size(); ++i) {
            if (m_gameSlots[i].pid == pidToRemove) {
                oldHostSlotIndex = i;
                break;
            }
        }

        for (auto pIt = m_players.begin(); pIt != m_players.end(); ++pIt) {
            if (pIt.key() != m_botPid && pIt.key() != pidToRemove && !pIt.value().name.isEmpty()) {
                heirPid = pIt.key();
                break;
            }
        }

        if (heirPid != 0 && oldHostSlotIndex != -1) {
            if (!m_gameStarted) {
                for (int i = 0; i < m_gameSlots.size(); ++i) {
                    if (m_gameSlots[i].pid == heirPid) {
                        heirCurrentSlotIdx = i;
                        break;
                    }
                }

                if (heirCurrentSlotIdx != -1) {
                    LOG_CMD_LEAVE(QString("│  │  ├─ 🔍 选中继承人: %1 (PID: %2)")
                                  .arg(m_players[heirPid].name).arg(heirPid));

                    GameSlot &hostSlot = m_gameSlots[oldHostSlotIndex];
                    GameSlot &heirSlot = m_gameSlots[heirCurrentSlotIdx];

                    std::swap(hostSlot.pid,            heirSlot.pid);
                    std::swap(hostSlot.downloadStatus, heirSlot.downloadStatus);
                    std::swap(hostSlot.slotStatus,     heirSlot.slotStatus);
                    std::swap(hostSlot.computer,       heirSlot.computer);
                    std::swap(hostSlot.computerType,   heirSlot.computerType);
                    std::swap(hostSlot.handicap,       heirSlot.handicap);

                    m_players[heirPid].isVisualHost = true;
                    m_players[heirPid].isReady = true;
                    m_players[heirPid].readyCountdown = 10;
                    m_gameCreator = m_players[heirPid].name;

                    //  房主交接时，立即更新 m_gameCreateInfo 中的房主与 ClientId
                    m_gameCreateInfo.hostName = m_players[heirPid].name;
                    m_gameCreateInfo.clientId = m_players[heirPid].clientId;

                    updateAdv();

                    emit visualHostLeft();
                    emit roomHostChanged(heirPid);
                    LOG_CMD_LEAVE(QString("│  │  └─ ✅ 继承人移至 Slot %1，新房主已置为 [%2] (CID: %3)")
                                  .arg(oldHostSlotIndex + 1).arg(m_gameCreator, m_gameCreateInfo.clientId));
                }
            }
        } else {
            // 无人继承，立即清空房主数据
            m_gameCreator.clear();
            m_gameCreateInfo.hostName.clear();
            m_gameCreateInfo.clientId.clear();
            LOG_CMD_LEAVE("│  │  └─ ⚠ 未能找到合法的房主继承人，已清理创作者信息");
        }
    } else {
        // 普通玩家离开时，如果 m_gameCreateInfo 碰巧记录的是该玩家，清空之
        if (m_gameCreateInfo.clientId == clientIdToRemove) {
            m_gameCreateInfo.clientId.clear();
        }
    }

    // 物理容器中彻底移除该玩家，切断所有残留指针
    if (socket) {
        m_playerSockets.removeAll(socket);
        m_playerBuffers.remove(socket);
    }
    m_players.remove(pidToRemove); // 彻底从 m_players 移除！
    if (m_acMonitor) {
        m_acMonitor->onPlayerLeft(pidToRemove);
    }

    // 更新真人数量
    int humanCount = 0;
    for (const auto &player : qAsConst(m_players)) {
        if (player.pid != m_botPid) humanCount++;
    }
    emit playerCountChanged(humanCount);

    LOG_CMD_LEAVE(QString("│  ├─ 🧹 [清理完成] 离线玩家: %1 (PID: %2) | 当前剩余真人: %3")
                  .arg(nameToRemove).arg(pidToRemove).arg(humanCount));

    // --- 5. 房间存续判定（无人全退） ---
    if (humanCount == 0) {
        LOG_CMD_LEAVE("│  └─ 🛑 [房间解散] 所有真实玩家已离开，立即彻底回收房间");
        LOG_CMD_LEAVE("└───────────────────────────────────────────────────────");
        stopProtectionTick("handlePlayerLeave - All Left");
        if (m_disbandTickTimer && m_disbandTickTimer->isActive()) {
            m_disbandTickTimer->stop();
        }
        if (m_gameTickTimer && m_gameTickTimer->isActive()) {
            m_gameTickTimer->stop();
        }

        m_gameStarted = false;
        m_isLaunching = false;
        cancelGame("All Left");
        return;
    }

    // --- 6. 清理离开者的物理槽位 ---
    for (int i = 0; i < m_gameSlots.size(); ++i) {
        // if (m_gameSlots[i].pid == pidToRemove || (m_gameSlots[i].pid == 0 && m_gameSlots[i].slotStatus == Occupied)) {
        if (m_gameSlots[i].pid == pidToRemove ||
            (m_gameSlots[i].pid == 0 &&
             m_gameSlots[i].slotStatus == Occupied &&
             m_gameSlots[i].computer != Computer)) {
            m_gameSlots[i].pid = 0;
            m_gameSlots[i].slotStatus = Open;
            m_gameSlots[i].downloadStatus = NotStarted;
        }
    }

    // --- 7. 向房间内剩余的其他玩家广播离开协议 ---
    broadcastPacket(createW3GSPlayerLeftPacket(pidToRemove, leaveReason), 0);

    if (!m_gameStarted) {
        QString newHost = (heirPid != 0) ? m_gameCreator : "";
        sendLeaveRoomMessage(nameToRemove, newHost);
        syncPlayerReadyStates();
        broadcastSlotInfo();
    }

    LOG_CMD_LEAVE(QString("│  └─ 📢 [广播同步] 离线处理完毕，全网广播新状态 | 当前房主: %1").arg(m_gameCreator));
    LOG_CMD_LEAVE("└───────────────────────────────────────────────────────");
}

void Client::onPlayerDisconnected()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;

    qintptr socketId = socket->socketDescriptor();
    QString socketStr = (socketId == -1) ? "已失效(-1)" : QString::number(socketId);
    QString reason = socketErrorToString(socket->error(), socket->errorString());

    LOG_CMD_LEAVE(QString("🔌 [断开信号] Socket ID: %1 | 来源: %2:%3 | 原因: %4")
                  .arg(socketStr, socket->peerAddress().toString())
                  .arg(socket->peerPort())
                  .arg(reason));

    quint8 pidToRemove = 0;

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it.value().socket == socket) {
            pidToRemove = it.key();
            break;
        }
    }

    if (pidToRemove != 0) {
        handlePlayerLeave(pidToRemove, LEAVE_LOBBY);
    } else {
        LOG_CMD_LEAVE(QString("⚠ [未知Socket断开] 清理未绑定的 Socket (ID: %1)").arg(socketStr));
        m_playerSockets.removeAll(socket);
        m_playerBuffers.remove(socket);
    }

    socket->deleteLater();
}

void Client::onGameTick()
{
    if (!m_gameStarted) {
        LOG_PLAYER_ACTION("🛑 [GameTick] 游戏标志位为 False，停止定时器");
        m_gameTickTimer->stop();
        return;
    }

    // 1. 检测 [逻辑队列堆积]：在打包前获取队列深度
    int queueDepthBeforePack = m_actionQueue.size();

    QByteArray packet = createW3GSIncomingActionPacket(m_gameTickInterval);

    bool hasAction = (packet.size() > 8);
    bool isQueueJam = (queueDepthBeforePack > 10);

    // 总开关、频率、是否允许空动作、以及是否仅记录特定动作
    bool shouldLog = false;
    if (m_enableGameTickLog) {
        if (isQueueJam) {
            shouldLog = true; // 严重堆积时，无视频率强制报警
        } else if (!hasAction && !m_enableEmptyActionLog) {
            shouldLog = false; // 当前是空心跳/空动作包，且未允许记录空动作，直接跳过
        } else if (m_gameTickLogSpecificActionOnly && !hasAction) {
            shouldLog = false; // 勾选了仅动作且当前是空心跳包，直接跳过
        } else {
            shouldLog = (m_gameTickLogCount % m_gameTickLogFrequency == 0);
        }
    }

    if (shouldLog) {
        LOG_PLAYER_ACTION(QString("⏰ [GameTick] 周期 #%1 执行中... (粘合模式)").arg(m_gameTickLogCount));

        // 触发队列深度警告
        if (isQueueJam) {
            LOG_WARNING(QString("│   ├─ ⚠ [严重堆积] 未处理动作堆积达 %1 个！(GameTick 定时器可能被饿死/延迟)").arg(queueDepthBeforePack));
        }

        // [A] 包内容分析
        QString hexData = packet.toHex().toUpper();
        LOG_PLAYER_ACTION(QString("│   ├─ 📦 总发送数据: %1 bytes").arg(packet.size()));
        LOG_PLAYER_ACTION(QString("│   ├─ 🔢 HEX: %1").arg(hexData));

        if (hasAction)
            LOG_PLAYER_ACTION("│   ├─ ⚡ 类型: [动作包]");
        else
            LOG_PLAYER_ACTION("│   ├─ 💓 类型: [空心跳]");

        // [B] 发送通道检查
        LOG_PLAYER_ACTION(QString("│   └─ 📡 广播目标检查 (当前玩家数: %1):").arg(m_players.size() - 1));

        int validTargets = 0;
        bool canSend = false;

        for (auto it = m_players.begin(); it != m_players.end(); ++it) {
            quint8 pid = it.key();
            const PlayerData &playerData = it.value();

            if (pid == m_botPid) continue;

            QString statusStr;
            if (!playerData.socket) {
                statusStr = "❌ [错误] Socket 指针为空";
            }
            else if (playerData.socket->state() != QAbstractSocket::ConnectedState) {
                statusStr = QString("⚠ [异常] Socket 状态不对 (%1)").arg(playerData.socket->state());
            }
            else if (!playerData.socket->isValid()) {
                statusStr = "❌ [错误] Socket 句柄无效";
            }
            else {
                // 🔍 2. 检测 [底层网络堆积]
                qint64 bufferedBytes = playerData.socket->bytesToWrite();
                if (bufferedBytes > 2048) {
                    // 如果积压超过 2KB，说明底层发包被彻底堵死
                    statusStr = QString("🔥 [网络拥堵] 严重积压: %1 bytes 未发").arg(bufferedBytes);
                    LOG_ERROR(QString("玩家 [%1] %2 出现网络底层拥堵!").arg(pid).arg(playerData.name));
                } else {
                    statusStr = QString("✅ [同步正常] 缓冲: %1 bytes").arg(bufferedBytes);
                }
                canSend = true;
                validTargets++;
            }

            LOG_PLAYER_ACTION(QString("│   ├─ 🎯 玩家 [%1] %2 -> %3")
                           .arg(pid)
                           .arg(playerData.name, statusStr));
        }

        if (validTargets == 0 || !canSend) {
            LOG_ERROR("│   └─ ❌ [严重故障] 没有有效的发送目标！");
        }
    }

    m_gameTickLogCount++;

    // 6. 执行发送
    broadcastPacket(packet, 0);
}

void Client::onPingLoop()
{
    if (!m_gameStarted && !m_gameStartCutdownTimer->isActive()) {
        updateCountdowns();
        checkPlayerTimeout();
    }

    if (!isConnected() || m_players.isEmpty()) {
        return;
    }

    const int interval = m_gameStarted ? GAME_PING_INTERVAL_MS : 1000;
    if (m_pingLoopTimer->interval() != interval) {
        m_pingLoopTimer->setInterval(interval);
    }

    quint32 sentTick = 0;
    QByteArray pingPacket = createW3GSPingFromHostPacket(&sentTick);
    const qint64 sentAt = monotonicMilliseconds();
    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        PlayerData &playerData = it.value();
        if (playerData.socket && playerData.socket->state() == QAbstractSocket::ConnectedState) {
            for (auto probeIt = playerData.pendingGamePingProbes.begin();
                 probeIt != playerData.pendingGamePingProbes.end();) {
                if (sentAt - probeIt.value() > GAME_PING_PROBE_TIMEOUT_MS) {
                    probeIt = playerData.pendingGamePingProbes.erase(probeIt);
                } else {
                    ++probeIt;
                }
            }
            while (playerData.pendingGamePingProbes.size() >= MAX_PENDING_GAME_PING_PROBES) {
                auto oldest = playerData.pendingGamePingProbes.begin();
                for (auto probeIt = playerData.pendingGamePingProbes.begin();
                     probeIt != playerData.pendingGamePingProbes.end(); ++probeIt) {
                    if (probeIt.value() < oldest.value()) {
                        oldest = probeIt;
                    }
                }
                playerData.pendingGamePingProbes.erase(oldest);
            }

            if (playerData.socket->write(pingPacket) == pingPacket.size()) {
                playerData.pendingGamePingProbes.insert(sentTick, sentAt);
            }
        }
    }

    syncPingsToLauncher();
}

void Client::onStartLagFinished()
{
    LOG_CMD_MAP("🎬 [缓冲结束] onStartLagFinished 触发");

    if (!m_gameStarted) {
        LOG_CMD_MAP("│   └─ 🛑 状态: 游戏已取消，停止后续开局命令");
        return;
    }

    if (m_players.size() < 1) {
        LOG_CMD_MAP("│   └─ 🛑 状态: 房间无真人，取消游戏");
        cancelGame();
        return;
    }

    m_gameTickTimer->start();

    // [全场动作归档] 初始化当局所有玩家的动作记录容器
    initPlayerMatchLogs();

    broadcastWelcomeMessage(true);
    broadcastLoadingTimes(true);

    LOG_CMD_MAP(QString("│   └─ 🚀 正在发射 startLagFinished 信号至 Bot (房间模式: %1)").arg(m_gameCreateInfo.gameMode));
    emit startLagFinished(m_players);
    setGameState(GAME_STATE_STARTED);
}

void Client::onGameStartCutdown()
{
    if (m_gameStartCutdownValue > 0) {
        LOG_BOT_TIME(QString("📢 游戏即将开始倒计时: %1").arg(m_gameStartCutdownValue));
        // broadcastPacket(...); // 发送对应数字的广播包

        m_gameStartCutdownValue--;
    } else {
        m_gameStartCutdownTimer->stop();
        startLoadGame();
    }
}

void Client::onDisbandTick()
{
    if (m_disbandRemaining > 0) {
        m_disbandRemaining--;

        if (m_disbandRemaining % 30 == 0 || m_disbandRemaining <= 10) {
            LOG_BOT_TIME(QString("⏳ [解散倒计时] 剩余: %1s").arg(m_disbandRemaining));
        }
    }
    else {
        if (m_disbandTickTimer && m_disbandTickTimer->isActive()) {
            m_disbandTickTimer->stop();
        }

        LOG_BOT_TIME("🚨 [房间解散] 解散倒计时已到，强制解散房间并回收资源！");

        m_gameStarted = false;
        cancelGame();
    }
}

void Client::onProtectionTick()
{
    if (m_protectionRemaining > 0) {
        m_protectionRemaining--;

        bool shouldLog = m_protectionRemaining % 30 == 0 || m_protectionRemaining <= 10;
        if (shouldLog) {
            LOG_BOT_TIME(QString("⏳ [保护倒计时] 剩余: %1s").arg(m_protectionRemaining));
        }

        QSet<QString> targetIds = m_protectionClientIds;

        for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
            if (it.key() == m_botPid) continue;
            const PlayerData &pd = it.value();
            if (!pd.clientId.isEmpty() && !pd.isRealConnection) {
                targetIds.insert(pd.clientId);
            }
        }

        // 1. 获取完整的客户端 ID 列表
        QStringList clientIdsList = targetIds.values();

        // 2. 发送每秒倒计时信号，向外传递剩余时间与目标客户端集合
        emit protectionTick(m_protectionRemaining, clientIdsList);

        if (!targetIds.isEmpty()) {
            int successCount = 0;
            quint64 tickTime = static_cast<quint64>(m_protectionRemaining);

            for (const QString &clientId : qAsConst(targetIds)) {
                successCount++;
                emit sendMessageToClient(clientId, S_C_MESSAGE, MSG_SYNC_PROTECTION_TIME, tickTime);
            }

            if (shouldLog) {
                LOG_BOT_TIME(QString("│   └─ 🛰 状态: 已向 %1/%2 个客户端发送倒计时数据包").arg(successCount).arg(targetIds.size()));
            }

            if (successCount == 0) {
                LOG_ERROR(QString("🔥 [广播失败] 存在目标但数据包发送全部失败！"));
            }
        } else if (m_protectionRemaining % 10 == 0) {
            LOG_WARNING(QString("⚠ [倒计时广播] 当前没有可推送的客户端"));
        }

    }
    else {
        LOG_WARNING(QString("🚨 [启动保护] 保护倒计时已到，允许其他玩家加入。"));

        // 3. 停止定时器并发送结束信号
        stopProtectionTick("onProtectionTick");

        if (!m_gameStarted) {
            m_disbandRemaining = m_configDisbandTime;
            if (m_disbandTickTimer && !m_disbandTickTimer->isActive()) {
                m_disbandTickTimer->start(1000);
                LOG_BOT_TIME(QString("⏳ [解散倒计时] 已启动，%1 秒后将强制解散房间").arg(m_disbandRemaining));
            }
        }

        emit protectionTimeout(m_players, m_botPid);
    }
}

// =========================================================
// 4. UDP 核心处理
// =========================================================

void Client::onUdpReadyRead()
{
    while (m_udpSocket->hasPendingDatagrams()) {
        QNetworkDatagram datagram = m_udpSocket->receiveDatagram();
        handleW3GSUdpPacket(datagram.data(), datagram.senderAddress(), datagram.senderPort());
    }
}

void Client::handleW3GSUdpPacket(const QByteArray &data, const QHostAddress &sender, quint16 senderPort)
{
    // 1. 基础长度校验
    if (data.size() < 4) return;

    quint16 magic = qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(data.data()));
    if (magic == PROTOCOL_MAGIC) {
        LOG_INFO("🔌 [Bot-UDP] 捕获到平台自定义协议包 (F801)");
        LOG_INFO(QString("│   ├─ 🌍 来源地址: %1:%2").arg(sender.toString()).arg(senderPort));
        LOG_INFO(QString("│   └─ 🚀 执行动作: 进入 handlePlatformUdpPacket 处理器"));

        handlePlatformUdpPacket(data, sender, senderPort);
        return;
    }

    QDataStream in(data);
    in.setByteOrder(QDataStream::LittleEndian);
    quint8 header, msgId;
    quint16 length;
    in >> header >> msgId >> length;

    // 2. 协议头校验 (W3GS UDP 必须以 0xF7 开头)
    if (header != 0xF7) return;

    // 3. 打印根节点信息
    LOG_INFO(QString("📨 [UDP] 收到数据包: 0x%1").arg(QString::number(msgId, 16).toUpper()));
    LOG_INFO(QString("│   ├─ 🌍 来源: %1:%2 (Len: %3)")
             .arg(sender.toString()).arg(senderPort).arg(data.size()));

    // 4. 格式化 Hex 字符串 (每字节加空格)
    QString hexStr = data.toHex().toUpper();
    for(int i = 2; i < hexStr.length(); i += 3) hexStr.insert(i, " ");

    // 如果包太大，截断显示，防止日志刷屏
    if (hexStr.length() > 60) {
        hexStr = hexStr.left(57) + "...";
    }
    LOG_INFO(QString("│   ├─ 📦 内容: %1").arg(hexStr));

    // 5. 分发处理
    switch (msgId) {
    case W3GS_TEST: // 0x88
    {
        // 读取剩余的数据作为字符串
        QByteArray payload = data.mid(4);
        QString msg = QString::fromUtf8(payload);

        LOG_INFO("│   ├─ 🧪 类型: 连通性测试 (W3GS_TEST)");
        LOG_INFO(QString("│   ├─ 📝 消息: %1").arg(msg));

        // 回显数据
        m_udpSocket->writeDatagram(data, sender, senderPort);

        LOG_INFO("│   └─ 🚀 动作: 已执行 Echo 回显");
    }
        break;

        // 可以在这里添加更多 case，比如 W3GS_SEARCHGAME (0x2F) 等

    default:
        LOG_INFO("│   └─ ❓ 状态: 未知/未处理的包 ID");
        break;
    }
}

QByteArray Client::createPlatformPacket(PacketType type, const void *payload, quint16 payloadSize)
{
    // 1. 计算总长度并初始化缓冲区
    int headerSize = sizeof(PacketHeader);
    int totalSize = headerSize + payloadSize;
    QByteArray buffer(totalSize, 0);

    // 2. 填充包头基础字段
    PacketHeader *header = reinterpret_cast<PacketHeader*>(buffer.data());
    header->magic      = PROTOCOL_MAGIC;
    header->version    = PROTOCOL_VERSION;
    header->command    = static_cast<quint8>(type);
    header->sessionId  = 0;
    header->seq        = ++m_platformSeq;
    header->payloadLen = payloadSize;

    // 预清空校验位
    header->checksum = 0;
    memset(header->signature, 0, 16);

    // 3. 拷贝负载数据
    if (payload && payloadSize > 0) {
        memcpy(buffer.data() + headerSize, payload, payloadSize);
    }

    // 4. 计算标准 CRC16 校验
    header->checksum = calculateStandardCRC16(buffer);

    // 5. 计算安全签名
    QByteArray secret = "CC_War3_@#_Platform_2026_SecureKey";
    QByteArray signSource = buffer + secret;
    QByteArray fullHash = QCryptographicHash::hash(signSource, QCryptographicHash::Sha256);

    // 取 Hash 的前 16 字节作为签名
    memcpy(header->signature, fullHash.constData(), 16);

    // 6. 打印构建日志
    LOG_DEBUG(QString("📦 [Bot-Packet] 构建完成: Type=0x%1, Size=%2, Seq=%3")
              .arg(QString::number(type, 16).toUpper())
              .arg(totalSize).arg(header->seq));

    return buffer;
}

void Client::handlePlatformUdpPacket(const QByteArray &data, const QHostAddress &sender, quint16 senderPort)
{
    // 1. 头部长度校验
    if (data.size() < (int)sizeof(PacketHeader)) {
        LOG_ERROR("│   └─ ❌ 协议错误: 数据包长度不足以解析 Header");
        return;
    }

    PacketHeader *header = (PacketHeader*)data.data();
    PacketType cmd = static_cast<PacketType>(header->command);
    const char* payload = data.data() + sizeof(PacketHeader);

    // 2. 打印指令基础信息
    LOG_INFO(QString("│   ├─ 🆔 指令编号: 0x%1").arg(QString::number(header->command, 16).toUpper()));

    // 3. 针对不同指令的分发处理
    if (cmd == PacketType::C_S_ROOM_PING) {
        LOG_INFO("│   ├─ 🎯 业务类型: C_S_ROOM_PING (直连探测)");

        if (header->payloadLen != sizeof(CSRoomPingPacket) ||
                data.size() != static_cast<int>(sizeof(PacketHeader) + sizeof(CSRoomPingPacket))) {
            LOG_ERROR("│   └─ ❌ 校验失败: 探测包 Payload 长度不匹配");
            return;
        }

        const CSRoomPingPacket *ping = reinterpret_cast<const CSRoomPingPacket*>(payload);

        // 获取房间实时状态
        quint8 current = static_cast<quint8>(getOccupiedSlots());
        quint8 max     = static_cast<quint8>(getTotalSlots());

        // 构造响应数据
        SCRoomPongPacket responsePacket;
        responsePacket.probeId = ping->probeId;
        responsePacket.currentPlayers = current;
        responsePacket.maxPlayers     = max;

        // 封包
        QByteArray response = createPlatformPacket(PacketType::S_C_ROOM_PONG, &responsePacket, sizeof(responsePacket));

        // 原路返回数据包
        m_udpSocket->writeDatagram(response, sender, senderPort);

        // 4. 打印完成日志
        LOG_INFO(QString("│   ├─ 📊 房间状态: %1 / %2 (实时同步)").arg(current).arg(max));
        LOG_INFO(QString("│   └─ ✅ 响应成功: 已回发 S_C_ROOM_PONG (%1 字节)").arg(response.size()));
    }
    else {
        LOG_INFO(QString("│   └─ ❓ 处理中止: 指令 0x%1 暂无 Bot 侧逻辑实现")
                 .arg(QString::number(header->command, 16).toUpper()));
    }
}

void Client::handlePlatformTcpPacket(const QByteArray &data, QTcpSocket *socket)
{
    if (data.size() < static_cast<int>(sizeof(PacketHeader))) return;

    // 1. 映射包头
    PacketHeader *header = reinterpret_cast<PacketHeader*>(const_cast<char*>(data.constData()));

    // 2. 校验 CRC16
    quint16 recvChecksum = header->checksum;
    header->checksum = 0;
    quint16 calcChecksum = calculateStandardCRC16(data);
    if (calcChecksum != recvChecksum) {
        LOG_NET_CUSTOM(QString("❌ [自定义包] CRC16 校验失败！接收值: 0x%1 | 计算值: 0x%2")
                       .arg(QString::number(recvChecksum, 16).toUpper(), QString::number(calcChecksum, 16).toUpper()));
        return;
    }

    const char *payload = data.constData() + sizeof(PacketHeader);
    PacketType cmd = static_cast<PacketType>(header->command);

    // 3. 业务指令分发
    switch (cmd) {
    case PacketType::C_S_PREJOINROOM: {
        if (header->payloadLen < kCSPreJoinRoomPacketBaseSize) {
            LOG_NET_CUSTOM(QString("❌ [C_S_PREJOINROOM 失败] 载荷长度不足！实际: %1, 需要: %2")
                           .arg(header->payloadLen).arg(kCSPreJoinRoomPacketBaseSize));
            break;
        }

        // 解析载荷内容
        const CSPreJoinRoomPacket *packet = reinterpret_cast<const CSPreJoinRoomPacket*>(payload);

        QString userName = QString::fromUtf8(packet->userName, strnlen(packet->userName, sizeof(packet->userName))).trimmed();
        QString clientId = QString::fromUtf8(packet->clientId, strnlen(packet->clientId, sizeof(packet->clientId))).trimmed();
        QString roomName = QString::fromUtf8(packet->roomName, strnlen(packet->roomName, sizeof(packet->roomName))).trimmed();
        QString hostName = QString::fromUtf8(packet->hostName, strnlen(packet->hostName, sizeof(packet->hostName))).trimmed();
        QString passWord;
        if (header->payloadLen >= sizeof(CSPreJoinRoomPacket)) {
            passWord = QString::fromUtf8(packet->passWord, strnlen(packet->passWord, sizeof(packet->passWord))).trimmed();
        }

        if (userName.isEmpty()) {
            LOG_NET_CUSTOM("❌ [C_S_PREJOINROOM 失败] 解析失败: 玩家名称为空！");
            break;
        }

        // 加密房：魔兽原生进房也校验密码（房主免密）
        if (hasRoomPassword()) {
            const bool ownerPlayer = this->isOwner(clientId)
                    || getHostName().compare(userName, Qt::CaseInsensitive) == 0;
            if (!ownerPlayer && passWord != getRoomPassword()) {
                LOG_NET_CUSTOM(QString("🔐 [C_S_PREJOINROOM] 加密房密码错误，拒绝玩家 %1 进入 [%2]")
                                   .arg(userName, roomName.isEmpty() ? m_gameConfig.roomName : roomName));
                // 魔兽原生 Socket 不能回平台包，直接断开
                socket->disconnectFromHost();
                break;
            }
        }

        // 组装 PreJoinData
        PreJoinData preJoinData;
        preJoinData.socket       = socket;
        preJoinData.targetClient = this;
        preJoinData.hostName     = hostName;
        preJoinData.userName     = userName;
        preJoinData.clientId     = clientId;

        // 此类从魔兽 Game Socket 发出的抢先包，物理来源必然是 War3Client，强制设为 0x02
        preJoinData.joinSource   = JoinSource::War3Client;

        QString searchKey = userName.toLower();
        int currentTotalEntries = 0;

        // 写入并立即校验成员变量
        {
            QWriteLocker locker(&m_preJoinLock);
            m_preJoinData.insert(searchKey, preJoinData);
            currentTotalEntries = m_preJoinData.size();
        }

        // 详细输出落库状态
        LOG_NET_CUSTOM("┌─ 🎯 [C_S_PREJOINROOM 成功] 物理魔兽客户端预加入身份已锁定！");
        LOG_NET_CUSTOM(QString("│   ├─ 👤 玩家名称: %1 (检索键: %2)").arg(userName, searchKey));
        LOG_NET_CUSTOM(QString("│   ├─ 🆔 ClientId: %1").arg(clientId));
        LOG_NET_CUSTOM(QString("│   ├─ 🏠 目标房间: %1").arg(roomName));
        LOG_NET_CUSTOM(QString("│   ├─ 🔐 房间密码: %1").arg(passWord.isEmpty() ? "无" : "有"));
        LOG_NET_CUSTOM(QString("│   ├─ 🏷 来源标记: JoinSource = %1 (War3Client: 0x02)").arg(static_cast<int>(preJoinData.joinSource)));
        LOG_NET_CUSTOM(QString("│   ├─ 🔌 关联Socket: %1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort()));
        LOG_NET_CUSTOM(QString("│   └─ 💾 成员变量: m_preJoinData 已写入 (当前缓存总数: %1)").arg(currentTotalEntries));

        // ⚠ 注意：绝对不能给 socket 发送任何回包，因为魔兽争霸原生引擎正准备接收 0xF7 握手包
        break;
    }

    default:
        LOG_NET_CUSTOM(QString("⚠ [自定义包] 收到未注册的平台指令: 0x%1 (%2)")
                       .arg(QString::number(header->command, 16).toUpper())
                       .arg(static_cast<int>(header->command)));
        break;
    }
}
// =========================================================
// 5. 认证与登录逻辑 (Hash, SRP, Register)
// =========================================================

void Client::sendAuthInfo()
{
    QString localIpStr = getLocalPrimaryIPv4();
    quint32 localIp = localIpStr.isEmpty() ? 0 : ipToUint32(localIpStr);

    // 1. 打印根节点
    LOG_INFO("📤 [Auth Info] 发送认证信息 (0x50)");

    // 2. 打印关键参数分支
    LOG_INFO(QString("│   ├─ 🌍 汇报 IP: %1 (本地模式: %2)").arg(localIpStr, m_isLocal ? "是" : "否"));

    // 硬编码的常量参数解释
    // Platform: IX86, Product: W3XP (冰封王座), Version: 26 (1.26)
    LOG_INFO("│   ├─ 🎮 客户端: W3XP (IX86) | Ver: 26");

    // Locale: 2052 (zh-CN), Timezone: -480 (UTC+8)
    LOG_INFO("│   ├─ 🌏 区域: CHN (China) | LCID: 2052 | TZ: UTC+8");

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // Protocol ID
    out << (quint32)0;

    // Platform ("IX86" reversed -> "68XI")
    out.writeRawData("68XI", 4);

    // Product ("W3XP" reversed -> "PX3W")
    out.writeRawData("PX3W", 4);

    // Version Byte
    out << (quint32)27;

    // Language ("enUS" reversed -> "SUne")
    out.writeRawData("SUne", 4);

    // Local IP
    out << localIp;

    // Timezone Bias (UTC+8 = -480 min)
    out << (quint32)0xFFFFFE20;

    // Locale ID & Language ID (2052 = zh-CN)
    out << (quint32)2052 << (quint32)2052;

    // Country Abbr & Name
    out.writeRawData("CHN", 3); out.writeRawData("\0", 1);
    out.writeRawData("China", 5); out.writeRawData("\0", 1);

    // 3. 闭环日志
    LOG_INFO("│   └─ 🚀 动作: 数据打包发送 -> 等待 Auth Check (0x51)");

    sendPacket(SID_AUTH_INFO, payload);
}

void Client::handleAuthInfo(const QByteArray &data)
{
    // 1. 打印根节点
    LOG_INFO(QString("🔍 [Auth Info] 处理认证挑战 (0x50) | 有效载荷长度: %1").arg(data.size()));

    dumpPacket(data);

    // 0x50 包必定大于等于 20 字节
    if (data.size() < 20) {
        LOG_CRITICAL("❌ [协议错误] 服务端返回的数据过短，无法解析 Token。");
        LOG_CRITICAL("👉 可能原因: 1. 服务器拒绝了你的 Version(26) 或 ProductID(W3XP); 2. 你的 IP 被服务器防火墙拉黑。");
        return;
    }

    QDataStream in(data);
    in.setByteOrder(QDataStream::LittleEndian);
    quint32 udpToken; quint64 mpqFileTime;
    in >> m_logonType >> m_serverToken >> udpToken >> mpqFileTime;
    m_clientToken = QDateTime::currentMSecsSinceEpoch() & 0xFFFFFFFF;

    int offset = 20;
    int strEnd = data.indexOf('\0', offset);
    QByteArray mpqFileName = data.mid(offset, strEnd - offset);
    offset = strEnd + 1;
    strEnd = data.indexOf('\0', offset);
    if (strEnd == -1) {
        if (offset < data.size()) {
            strEnd = data.size();
        } else {
            LOG_ERROR("│   └─ ❌ [错误] 无法找到 Formula String");
            return;
        }
    }
    QByteArray formulaString = data.mid(offset, strEnd - offset);
    int mpqNumber = extractMPQNumber(mpqFileName.constData());

    // 2. 打印解析出的服务端参数
    LOG_INFO("│   ├─ 📥 [服务端参数]");
    LOG_INFO(QString("│   ├─ Logon Type:   %1").arg(m_logonType));
    LOG_INFO(QString("│   ├─ Server Token: 0x%1").arg(QString::number(m_serverToken, 16).toUpper()));
    LOG_INFO(QString("│   ├─ MPQ File:     %1").arg(QString(mpqFileName)));
    LOG_INFO(QString("│   └─ Formula:      %1").arg(QString(formulaString)));

    // 3. 执行哈希计算
    unsigned long checkSum = 0;
    if (QFile::exists(m_war3ExePath)) {
        checkRevisionFlat(formulaString.constData(), m_war3ExePath.toUtf8().constData(),
                          m_stormDllPath.toUtf8().constData(), m_gameDllPath.toUtf8().constData(),
                          mpqNumber, &checkSum);

        LOG_INFO("│   ├─ 🧮 [版本校验]");
        LOG_INFO(QString("│   ├─ Core Path: %1").arg(m_war3ExePath));
        LOG_INFO(QString("│   └─ Checksum:  0x%1").arg(QString::number(checkSum, 16).toUpper()));
    } else {
        LOG_CRITICAL(QString("│   └─ ❌ [严重错误] War3.exe 缺失: %1").arg(m_war3ExePath));
        return;
    }

    // 4. 构造向服务端发送的 0x51 响应包
    QByteArray response;
    QDataStream out(&response, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    quint32 exeVersion = 0x011a0001; // 1.26a 版本号
    out << m_clientToken << exeVersion << (quint32)checkSum << (quint32)1 << (quint32)0;
    out << (quint32)20 << (quint32)18 << (quint32)0 << (quint32)0;
    out.writeRawData(QByteArray(20, 0).data(), 20);

    QString exeInfoString;
    QFileInfo fileInfo(m_war3ExePath);
    if (fileInfo.exists()) {
        exeInfoString = QString("%1 %2 %3").arg(fileInfo.fileName(), fileInfo.lastModified().toString("MM/dd/yy HH:mm:ss"), QString::number(fileInfo.size()));
        out.writeRawData(exeInfoString.toUtf8().constData(), exeInfoString.length());
        out << (quint8)0;
    } else {
        exeInfoString = "War3.exe 03/18/11 02:00:00 471040";
        out.writeRawData("War3.exe 03/18/11 02:00:00 471040\0", 38);
    }
    out.writeRawData(m_botUserName.toUtf8().constData(), m_botUserName.toUtf8().size());
    out << (quint8)0;

    LOG_INFO("│   ├─ 📤 [构造响应]");
    LOG_INFO(QString("│   ├─ Client Token: 0x%1").arg(QString::number(m_clientToken, 16).toUpper()));
    LOG_INFO(QString("│   └─ Exe Info:     %1").arg(exeInfoString));

    // 5. 发送 CheckSum 给服务器，等待服务器返回 0x51 结果
    sendPacket(SID_AUTH_CHECK, response);

    // ⚠ 注意：这里绝对不能调 sendLoginRequest！要等服务器告诉你 CheckSum 对不对！
}

void Client::handleAuthCheck(const QByteArray &data)
{
    LOG_INFO(QString("🔍 [Auth Check] 处理版本校验结果 (0x51) | 有效载荷长度: %1").arg(data.size()));

    dumpPacket(data);

    // 服务端返回的结果包通常只有 4~5 个字节
    if (data.size() < 4) {
        LOG_CRITICAL("❌ [协议错误] AuthCheck 结果包长度小于 4 字节。");
        return;
    }

    QDataStream in(data);
    in.setByteOrder(QDataStream::LittleEndian);

    quint32 result;
    in >> result;

    LOG_INFO("│   ├─ 📥 [校验结果]");

    // 判断服务端返回的结果码
    switch (result) {
    case 0x00:
        LOG_INFO("│   └─ ✅ [版本校验通过] 准备发起登录请求...");
        // 只有这里确实验证成功了，才发起真正的登录！
        sendLoginRequest(m_loginProtocol);
        break;
    case 0x01:
        LOG_ERROR("│   └─ ❌ [校验失败] 游戏版本过旧 (Old game version)");
        break;
    case 0x02:
        LOG_ERROR("│   └─ ❌ [校验失败] 游戏版本无效 (Invalid version)");
        break;
    case 0x100:
        LOG_ERROR("│   └─ ❌ [校验失败] 必须更新游戏 (Must upgrade)");
        break;
    case 0x101:
        LOG_ERROR("│   └─ ❌ [校验失败] CD-Key 无效 (Invalid CD key)");
        break;
    case 0x102:
        LOG_ERROR("│   └─ ❌ [校验失败] CD-Key 正在使用中 (CD key in use)");
        break;
    default:
        LOG_ERROR(QString("│   └─ ❌ [校验失败] 未知错误码: 0x%1").arg(result, 8, 16, QChar('0')));
        break;
    }
}

void Client::sendLoginRequest(LoginProtocol protocol)
{
    // 1. 打印根节点
    LOG_INFO(QString("🔑 [登录请求] 发起身份验证 (Protocol: 0x%1)").arg(QString::number(protocol, 16).toUpper()));

    if (protocol == Protocol_Old_0x29 || protocol == Protocol_Logon2_0x3A) {
        // === 旧版 DoubleHash 逻辑 ===
        LOG_INFO("│   ├─ 📜 算法: SRP (Secure Remote Password) [多线程模式]");

        QString user = m_botUserName.trimmed();
        QString pass = m_botPassWord;

        auto *watcher = new QFutureWatcher<QPair<BnetSRP3*, QByteArray>> (this);

        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher]() {
            auto result = watcher->result();
            watcher->deleteLater();
            this->onSRPStep1Finished(result.first, result.second);
        });

        // 在线程池中执行昂贵的数学运算
        QFuture<QPair<BnetSRP3*, QByteArray>> future = QtConcurrent::run([user, pass]() {
            BnetSRP3 *srp = new BnetSRP3(user, pass);
            BigInt A = srp->getClientSessionPublicKey();
            QByteArray A_bytes = A.toByteArray(32, 1, false);
            return qMakePair(srp, A_bytes);
        });

        watcher->setFuture(future);
        LOG_INFO("│   └─ ⏳ [异步] 正在后台线程计算公钥 A...");
    }
    else if (protocol == Protocol_SRP_0x53) {
        // === 新版 SRP 逻辑 ===
        LOG_INFO("│   ├─ 📜 算法: SRP (Secure Remote Password)");
        LOG_INFO("│   ├─ 🔢 步骤: 1/2 (Client Hello)");

        if (m_srp) delete m_srp;
        m_srp = new BnetSRP3(m_botUserName, m_botPassWord);

        BigInt A = m_srp->getClientSessionPublicKey();
        QByteArray A_bytes = A.toByteArray(32, 1, false);

        LOG_INFO("│   ├─ 🧮 计算: 生成客户端公钥 (A)");

        QByteArray payload;
        QDataStream out(&payload, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::LittleEndian);
        out.writeRawData(A_bytes.constData(), 32);
        out.writeRawData(m_botUserName.trimmed().toUtf8().constData(), m_botUserName.length());
        out << (quint8)0;

        LOG_INFO("│   └─ 🚀 动作: 发送公钥 A + 用户名 -> 等待 0x53");
        sendPacket(SID_AUTH_ACCOUNTLOGON, payload);
    }
}

void Client::onSRPStep1Finished(BnetSRP3 *srp, const QByteArray &A_bytes)
{
    if (m_srp) delete m_srp;
    m_srp = srp;

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData(A_bytes.constData(), 32);
    out.writeRawData(m_botUserName.trimmed().toUtf8().constData(), m_botUserName.length());
    out << (quint8)0;

    LOG_INFO("│   └─ ✅ [计算完成] 正在通过 TCP 发送公钥 A...");
    sendPacket(SID_AUTH_ACCOUNTLOGON, payload);
}

void Client::onSRPStep2Finished(const QByteArray &M1_bytes)
{
    QByteArray response;
    QDataStream out(&response, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData(M1_bytes.constData(), 20);
    out.writeRawData(QByteArray(20, 0).data(), 20);

    LOG_INFO("│   └─ 🚀 [证明完成] 发送 M1 证明包 (0x54)");
    sendPacket(SID_AUTH_ACCOUNTLOGONPROOF, response);
}

void Client::handleSRPLoginResponse(const QByteArray &data)
{
    if (data.size() < 68 || !m_srp) return;

    QDataStream in(data);
    in.setByteOrder(QDataStream::LittleEndian);
    quint32 status;
    QByteArray saltBytes(32, 0);
    QByteArray serverKeyBytes(32, 0);
    in >> status;
    in.readRawData(saltBytes.data(), 32);
    in.readRawData(serverKeyBytes.data(), 32);

    if (status != 0) {
        if (status == 0x01) {
            LOG_INFO("│   ├─ ⚠ 状态: 账号不存在 (Code 0x01)");
            LOG_INFO("│   └─ 🔄 动作: 触发自动注册流程 -> createAccount()");
            createAccount();
        } else if (status == 0x05) {
            LOG_ERROR("│   └─ ❌ 状态: 密码错误 (Code 0x05)");
        } else {
            LOG_ERROR(QString("│   └─ ❌ 状态: 登录拒绝 (Code 0x%1)").arg(QString::number(status, 16)));
        }
        return;
    }

    LOG_INFO("🔐 [SRP 响应] 收到服务端公钥 B，启动后台计算 M1 证明...");

    // 获取服务端参数
    BigInt B_val((const unsigned char*)serverKeyBytes.constData(), 32, 1, false);
    BigInt salt_val((const unsigned char*)saltBytes.constData(), 32, 4, false);

    // 异步计算
    auto *watcher = new QFutureWatcher<QByteArray>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher]() {
        QByteArray M1_bytes = watcher->result();
        watcher->deleteLater();
        this->onSRPStep2Finished(M1_bytes);
    });

    // 核心计算移入线程池
    QFuture<QByteArray> future = QtConcurrent::run([this, salt_val, B_val]() {
        // 因为 Lambda 捕获的 salt_val 和 B_val 是 const 的
        // 而 BnetSRP3 的函数签名需要非 const 引用，所以我们要拷贝一份
        BigInt local_salt = salt_val;
        BigInt local_B = B_val;

        m_srp->setSalt(local_salt);

        // 现在 local_B 是非 const 的，可以安全传递
        BigInt K = m_srp->getHashedClientSecret(local_B);

        BigInt A = m_srp->getClientSessionPublicKey();

        // 同样，local_B 和 K 都作为非 const 引用传递
        BigInt M1 = m_srp->getClientPasswordProof(A, local_B, K);

        return M1.toByteArray(20, 1, false);
    });

    watcher->setFuture(future);
}

void Client::createAccount()
{
    // 1. 打印根节点
    LOG_INFO("📝 [账号注册] 发起注册请求 (0x52)");

    if (m_botUserName.isEmpty() || m_botPassWord.isEmpty()) {
        LOG_ERROR("│   └─ ❌ [错误] 用户名或密码为空");
        return;
    }

    LOG_INFO(QString("│   ├─ 👤 用户: %1").arg(m_botUserName));

    // 生成随机 Salt 和 Verifier (模拟)
    QByteArray s_bytes(32, 0);
    for (int i = 0; i < 32; ++i) s_bytes[i] = (char)(QRandomGenerator::global()->generate() & 0xFF);

    QByteArray v_bytes(32, 0); // 明文密码模式 (PVPGN常见配置)
    QByteArray passRaw = m_botPassWord.toLatin1();
    memcpy(v_bytes.data(), passRaw.constData(), qMin(passRaw.size(), 32));

    LOG_INFO("│   ├─ 🎲 生成: Random Salt (32 bytes) & Password Hash");

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData(s_bytes.constData(), 32);
    out.writeRawData(v_bytes.constData(), 32);
    out.writeRawData(m_botUserName.toLower().trimmed().toLatin1().constData(), m_botUserName.length());
    out << (quint8)0;

    // 2. 闭环日志
    LOG_INFO("│   └─ 🚀 动作: 数据打包发送 -> 等待结果");
    sendPacket(SID_AUTH_ACCOUNTCREATE, payload);
}

// =========================================================
// 6. 数据加密与算法
// =========================================================

QByteArray Client::calculateBrokenSHA1(const QByteArray &data)
{
    t_hash hashOut;
    bnet_hash(&hashOut, data.size(), data.constData());
    QByteArray result;
    QDataStream ds(&result, QIODevice::WriteOnly);
    ds.setByteOrder(QDataStream::BigEndian);
    for(int i = 0; i < 5; i++) ds << hashOut[i];
    return result;
}

QByteArray Client::calculateOldLogonProof(const QString &passWord, quint32 clientToken, quint32 serverToken)
{
    QByteArray passHashBE = calculateBrokenSHA1(passWord.toLatin1());
    QByteArray buffer;
    QDataStream ds(&buffer, QIODevice::WriteOnly);
    ds.setByteOrder(QDataStream::LittleEndian);
    ds << clientToken << serverToken;
    QDataStream dsReader(passHashBE);
    dsReader.setByteOrder(QDataStream::BigEndian);
    for(int i=0; i<5; i++) { quint32 val; dsReader >> val; ds << val; }

    QByteArray finalHashBE = calculateBrokenSHA1(buffer);
    QByteArray proofToSend;
    QDataStream dsFinal(&proofToSend, QIODevice::WriteOnly);
    dsFinal.setByteOrder(QDataStream::LittleEndian);
    QDataStream dsFinalReader(finalHashBE);
    dsFinalReader.setByteOrder(QDataStream::BigEndian);
    for(int i=0; i<5; i++) { quint32 val; dsFinalReader >> val; dsFinal << val; }
    return proofToSend;
}

// =========================================================
// 7. 聊天与频道管理
// =========================================================

void Client::enterChat()
{
    // 树状日志
    LOG_NET_CHAT("🚪 [进入聊天] 发送 SID_ENTERCHAT (0x0A)");
    LOG_NET_CHAT("│   └─ 🚀 动作: 请求进入聊天室环境");

    sendPacket(SID_ENTERCHAT, QByteArray(2, '\0'));
}

void Client::requestChannelList()
{
    // 树状日志
    LOG_INFO("📜 [频道列表] 发起查询请求 (0x0B)");
    LOG_INFO("│   └─ 🚀 动作: 等待服务器返回列表...");

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out << (quint32)0;
    sendPacket(SID_GETCHANNELLIST, payload);
}

void Client::joinChannel(const QString &channelName) {
    if (channelName.isEmpty()) return;

    // 树状日志
    LOG_INFO(QString("💬 [加入频道] 请求加入: %1").arg(channelName));
    LOG_INFO("│   ├─ 🚩 标志: First Join (0x01)");
    LOG_INFO("│   └─ 🚀 动作: 发送 SID_JOINCHANNEL (0x0C)");

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out << (quint32)0x01; // First Join
    out.writeRawData(channelName.toUtf8().constData(), channelName.toUtf8().size());
    out << (quint8)0;
    sendPacket(SID_JOINCHANNEL, payload);
}

void Client::joinRandomChannel()
{
    // 1. 打印根节点
    LOG_INFO(QString("🎲 [随机频道] Bot-%1 正在选择...").arg(m_botUserName));

    QStringList channels = {"The Void", "Frozen Throne", "Chat", "USA-1", "Human Castle", "Op War3Bot"};
    QString source = "默认列表 (Default)";

    // 2. 尝试从配置文件读取
    QString configPath = QCoreApplication::applicationDirPath() + "/config/war3bot.ini";
    if (QFile::exists(configPath)) {
        QSettings settings(configPath, QSettings::IniFormat);
        QString configChans = settings.value("bots/channels", "").toString();

        if (!configChans.isEmpty()) {
            QStringList customList = configChans.split(",", Qt::SkipEmptyParts);
            if (!customList.isEmpty()) {
                channels = customList;
                source = "配置文件 (Config)";
            }
        }
    }

    // 3. 打印候选池信息
    LOG_INFO(QString("│   ├─ 📚 候选池来源: %1").arg(source));
    LOG_INFO(QString("│   ├─ 📊 候选数量: %1 个").arg(channels.size()));

    // 4. 随机选择并执行
    if (!channels.isEmpty()) {
        int index = QRandomGenerator::global()->bounded(channels.size());
        QString targetChannel = channels.at(index).trimmed();

        LOG_INFO(QString("│   └─ 🎯 命中目标: %1 -> 执行 joinChannel").arg(targetChannel));
        joinChannel(targetChannel);
    } else {
        LOG_WARNING("│   └─ ⚠ [警告] 候选列表为空，无法加入");
    }
}

// =========================================================
// 8. 房间列表获取
// =========================================================

QVector<GameListInfo> Client::parseGameList(const char *buf, int len)
{
    QVector<GameListInfo> gameListInfo;

    if (len < 4) {
        LOG_NET_LIST("  [错误] 数据包长度不足以读取游戏数量");
        return gameListInfo;
    }

    // [Offset 4] (UINT32) 游戏数量（小端序）
    quint32 count = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(buf));
    LOG_NET_LIST(QString("  游戏数量:     %1").arg(count));

    if (count == 0) {
        // === 场景 A: 请求失败或无数据 ===
        // 修复 2：状态码紧随 count 之后，在 Offset 4
        if (len >= 8) {
            quint32 status = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(buf + 4));
            QString statusStr = "未知错误";
            switch (status) {
            case 0x00: statusStr = "未找到/无匹配房间"; break;
            case 0x02: statusStr = "密码错误"; break;
            case 0x03: statusStr = "房间已满"; break;
            case 0x04: statusStr = "游戏已开始"; break;
            case 0x05: statusStr = "无效CDKey"; break;
            case 0x0A00: statusStr = "载入存档"; break;
            }
            LOG_NET_LIST(QString("  状态码:   0x%1 [%2]")
                         .arg(status, 8, 16, QChar('0'))
                         .arg(statusStr));
        }
        return gameListInfo;
    }

    // === 场景 B: 游戏列表循环 ===
    int offset = 4; // 列表从 Offset 4 开始

    for (quint32 i = 0; i < count; i++) {
        if (offset + 32 > len) {
            LOG_NET_LIST(QString("  [数据截断] 无法读取第 %1 个游戏").arg(i + 1));
            break;
        }

        GameListInfo game;
        const uchar *p = reinterpret_cast<const uchar*>(buf + offset);

        // --- 读取固定头部 (32 Bytes) ---
        game.settings    = qFromLittleEndian<quint32>(p + 0);
        game.languageId  = qFromLittleEndian<quint32>(p + 4);
        quint16 addrFamily = qFromLittleEndian<quint16>(p + 8);

        // 端口转换：从网络大端序转为本地字节序
        quint16 rawPort  = qFromLittleEndian<quint16>(p + 10);
        game.port        = qFromBigEndian<quint16>(rawPort);

        quint32 sinZero1 = qFromLittleEndian<quint32>(p + 16);
        quint32 sinZero2 = qFromLittleEndian<quint32>(p + 20);
        game.status      = qFromLittleEndian<quint32>(p + 24);
        game.elapsedTime = qFromLittleEndian<quint32>(p + 28);

        if (addrFamily != 2 && sinZero1 != 0) {
            LOG_NET_LIST("  [数据异常] 检测到协议错位 (可能是粘包边界)，停止解析。");
            break;
        }

        // 解析状态文本
        QString statusDesc;
        switch (game.status) {
        case 0x04: statusDesc = "公开(OPEN)"; break;
        case 0x06: statusDesc = "已满(FULL)"; break;
        case 0x0E: statusDesc = "已开始(STARTED)"; break;
        case 0x0C: statusDesc = "已结束(DONE)"; break;
        case 0x10: statusDesc = "公开(Public)"; break;
        case 0x11: statusDesc = "私有(Private)"; break;
        default:   statusDesc = QString("未知(0x%1)").arg(game.status, 0, 16); break;
        }
        game.statusDesc = statusDesc.toStdWString();

        // 解析 IP 地址 (直接以 Byte 格式化字符串)
        QString ipStr = QString("%1.%2.%3.%4")
                .arg(p[12]).arg(p[13]).arg(p[14]).arg(p[15]);
        game.ipAddress = ipStr.toStdWString();

        LOG_NET_LIST(QString("  [游戏 %1] 设置:0x%2 | 语言:0x%3 | 协议族:%4 | 端口:%5 | IP:%6 | Zero1:0x%7 | Zero2:0x%8 | 状态:0x%9(%10) | 耗时:%11s")
                     .arg(i + 1)
                     .arg(game.settings, 0, 16)
                     .arg(game.languageId, 0, 16)
                     .arg(addrFamily)
                     .arg(game.port)
                     .arg(ipStr)
                     .arg(sinZero1, 0, 16)
                     .arg(sinZero2, 0, 16)
                     .arg(game.status, 0, 16)
                     .arg(statusDesc)
                     .arg(game.elapsedTime));

        offset += 32;

        // 定义基于 QByteArray 的变长字符串读取 Lambda
        auto checkAndReadString = [&](const QString& label, std::wstring& outStr) -> bool {
            if (offset >= len) {
                LOG_NET_LIST(QString("    %1: [数据截断]").arg(label));
                return false;
            }

            // 利用 QByteArray::fromRawData 进行零拷贝安全检索 \0
            QByteArray rawData = QByteArray::fromRawData(buf + offset, len - offset);
            int nullPos = rawData.indexOf('\0');

            if (nullPos == -1) {
                QString qstr = QString::fromLocal8Bit(rawData);
                outStr = qstr.toStdWString();
                LOG_NET_LIST(QString("    %1: %2 [截断...]").arg(label, qstr));
                return false;
            }

            QString qstr = QString::fromLocal8Bit(rawData.left(nullPos));
            outStr = qstr.toStdWString();
            LOG_NET_LIST(QString("    %1: %2").arg(label, qstr));

            offset += (nullPos + 1);
            return true;
        };

        // --- 读取变长字符串 ---
        if (!checkAndReadString("名称", game.gameName)) break;
        if (!checkAndReadString("密码", game.password)) break;

        // 读取并解析 StatString
        if (offset >= len) break;
        QByteArray statRawData = QByteArray::fromRawData(buf + offset, len - offset);
        int statNullPos = statRawData.indexOf('\0');

        if (statNullPos == -1) {
            LOG_NET_LIST("    StatString: [截断...]");
            break;
        }

        QByteArray statBytes = statRawData.left(statNullPos);
        QString statStr = QString::fromLocal8Bit(statBytes);
        game.statStringRaw = statStr.toStdWString();
        LOG_NET_LIST(QString("    StatString(原始): %1").arg(statStr));

        // 解析 StatString 内容
        if (statBytes.length() >= 9) {
            game.freeSlots = statBytes.at(0);

            // 提取并反转 8 字节 Hex 主机计数
            QByteArray hostCounterHex = statBytes.mid(1, 8);
            std::reverse(hostCounterHex.begin(), hostCounterHex.end());
            game.hostCounter = hostCounterHex.toStdString();

            LOG_NET_LIST(QString("    [数据解析] 空闲槽位: %1, 主机计数: 0x%2")
                         .arg(QChar(game.freeSlots))
                         .arg(QString::fromStdString(game.hostCounter)));
        } else if (!statBytes.isEmpty()) {
            game.freeSlots = statBytes.at(0);
            LOG_NET_LIST(QString("    [数据解析] 空闲槽位: %1 (数据不完整)").arg(QChar(game.freeSlots)));
        }

        offset += (statNullPos + 1);

        // 将当前解析好的游戏存入列表
        gameListInfo.append(game);
    }

    return gameListInfo;
}

// =========================================================
// 9. 房间主机逻辑
// =========================================================

void Client::stopAdv(const QString &context)
{
    LOG_INFO(QString("🛑 [停止广播] 发送 SID_STOPADV (0x02) | 来源: %1").arg(context));
    sendPacket(SID_STOPADV, QByteArray());
}

bool Client::updateRoomSettings(const QString &roomName, const QString &passWord, const QString &gameMode)
{
    if (!isConnected()) {
        LOG_WARNING("│   └─ ❌ [房间热更新] TCP 未连接，拒绝更新");
        return false;
    }
    if (isGameUnderway() || m_gameStarted || m_isLaunching) {
        LOG_WARNING("│   └─ ❌ [房间热更新] 游戏已启动/加载中，拒绝更新");
        return false;
    }

    const QString newRoomName = roomName.trimmed();
    if (newRoomName.isEmpty()) {
        LOG_WARNING("│   └─ ❌ [房间热更新] 房间名为空，拒绝更新");
        return false;
    }

    const QString oldRoomName = m_gameConfig.roomName;
    const QString oldPassWord = m_gameConfig.passWord;
    const QString oldGameMode = m_gameCreateInfo.gameMode;

    m_gameConfig.roomName = newRoomName;
    m_gameConfig.passWord = passWord;
    m_gameCreateInfo.roomName = newRoomName;
    m_gameCreateInfo.passWord = passWord;
    if (!gameMode.trimmed().isEmpty()) {
        m_gameCreateInfo.gameMode = gameMode.trimmed();
        const bool isSolo = m_gameCreateInfo.gameMode.contains(QStringLiteral("solo"), Qt::CaseInsensitive);
        m_gameCreateInfo.isSolo = isSolo;
        setSoloMode(isSolo);
    }

    LOG_CMD_HOST(QString("♻ [房间热更新] %1 -> %2 | 模式: %3 -> %4 | 密码: %5 -> %6")
                     .arg(oldRoomName.isEmpty() ? "<空>" : oldRoomName,
                          newRoomName,
                          oldGameMode.isEmpty() ? "<空>" : oldGameMode,
                          m_gameCreateInfo.gameMode.isEmpty() ? "<空>" : m_gameCreateInfo.gameMode,
                          oldPassWord.isEmpty() ? "无" : "有",
                          passWord.isEmpty() ? "无" : "有"));

    updateAdv();

    MultiLangMsg notice;
    notice.add("zh_CN", QString("房主已更新房间设置: %1").arg(coloredGreenText(newRoomName)))
          .add("en",    QString("Host updated room settings: %1").arg(coloredGreenText(newRoomName)));
    broadcastChatMessage(notice);
    return true;
}

void Client::updateAdv()
{
    // 1. 基础状态检查
    if (!isConnected() || isGameUnderway()) return;

    m_isRefreshingAdv = true;

    LOG_INFO(QString("♻ [Adv热更新] 开始复刻创建逻辑以同步看板 | 房主: %1").arg(m_gameCreator));

    // 2. 地图加载校验
    if (!m_war3Map.isValid() || m_lastLoadedMapPath != m_currentMapPath) {
        LOG_INFO(QString("│   ├─ 🔄 检测到地图状态变更，尝试重新加载: %1").arg(m_currentMapPath));
        if (!m_war3Map.load(m_currentMapPath)) {
            LOG_ERROR("│   └─ ❌ [严重错误] 重新加载地图失败，热更新中止");
            return;
        }
        setMapData(m_war3Map.getMapRawData());
        m_lastLoadedMapPath = m_currentMapPath;
    }

    // 3. 同步地图选项
    if (m_enableObservers) {
        m_war3Map.enableObservers();
    }

    // 4. 获取最新的 StatString
    QString statDisplayName = m_gameCreator.isEmpty() ? m_botDisplayName : m_gameCreator;
    QByteArray encodedData = m_war3Map.getEncodedStatString(statDisplayName);

    QByteArray finalStatString;
    if (m_maxPlayers == 12) {
        finalStatString.append('c'); // 'b' 经过 game.dll + 65DCB0 解析后会变成 13 (0xD)
    } else {
        finalStatString.append('a'); // 'a' 会解析成 11 (0xB)
    }

    QString hexCounter = QString("%1").arg(m_hostCounter, 8, 16, QChar('0'));
    for(int i = hexCounter.length() - 1; i >= 0; i--) {
        finalStatString.append(hexCounter[i].toLatin1());
    }
    finalStatString.append(encodedData);

    // 5. 构建并发送 0x1C 数据包
    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    quint32 state = m_gameConfig.passWord.isEmpty() ? 0x00000010 : 0x00000011;

    out << state << (quint32)0
        << (quint16)m_gameConfig.comboGameType
        << (quint16)m_gameConfig.subGameType
        << (quint32)m_gameConfig.providerVersion
        << (quint32)m_gameConfig.ladderType;

    out.writeRawData(m_gameConfig.roomName.toUtf8().constData(), m_gameConfig.roomName.toUtf8().size()); out << (quint8)0;
    out.writeRawData(m_gameConfig.passWord.toUtf8().constData(), m_gameConfig.passWord.toUtf8().size()); out << (quint8)0;
    out.writeRawData(finalStatString.constData(), finalStatString.size()); out << (quint8)0;

    sendPacket(SID_STARTADVEX3, payload);
}

void Client::resetGame(const QString &stopReason)
{
    LOG_INFO(QString("🧹 [机器人 - %1] 执行内存重置").arg(m_botPid));

    // 1. 停止计时器
    if (m_startLagFinishedTimer)    m_startLagFinishedTimer->stop();
    if (m_gameStartCutdownTimer)    m_gameStartCutdownTimer->stop();
    if (m_protectionTickTimer)      m_protectionTickTimer->stop();
    if (m_disbandTickTimer)         m_disbandTickTimer->stop();
    if (m_pingLoopTimer)            m_pingLoopTimer->stop();
    if (m_gameTickTimer)            m_gameTickTimer->stop();

    stopAdv(stopReason);

    // 0. 持久化当前比赛的玩家全量动作日志 (如果尚未保存)
    if (!m_matchLogsSaved && !m_playerMatchLogs.isEmpty()) {
        saveAllPlayerMatchLogs();
    }

    // 3. 清理玩家连接
    if (!m_playerSockets.isEmpty()) {
        LOG_INFO(QString("│   ├─ 🔌 正在释放 %1 个玩家 Socket").arg(m_playerSockets.size()));
        for (auto socket : qAsConst(m_playerSockets)) {
            if (socket) {
                socket->disconnectFromHost();
                socket->deleteLater();
            }
        }
        m_playerSockets.clear();
    }

    // 4. 清空容器
    m_rejoinCooldowns.clear();
    m_bannedNames.clear();
    m_playerBuffers.clear();
    m_actionQueue.clear();
    m_players.clear();
    m_playerMatchLogs.clear();
    m_matchStartTime = 0;
    m_currentMatchId.clear();
    m_matchLogsSaved = false;
    if (m_acMonitor) {
        m_acMonitor->endMatch();
    }

    m_gameCreator.clear();
    m_gameConfig = GameConfig();
    m_gameCreateInfo = GameCreateInfo();

    // 5. 槽位状态重置
    initSlots();
    LOG_INFO(QString("│   ├─ 🧩 槽位状态已重置 (当前槽位总数: %1)").arg(m_gameSlots.size()));

    // 6. 状态标志位复位
    m_gameStarted = false;
    m_isLaunching = false;
    m_isRefreshingAdv = false;
    m_allPlayersEntered = false;

    m_loadingStartTime = 0;
    m_disbandRemaining = 0;
    m_mapCommandStartTime = 0;
    m_protectionRemaining = 0;
    m_gameStartCutdownValue = 0;

    m_playerWhitelist.clear();
    m_receivedMapCommand.clear();
    m_protectionClientIds.clear();

    m_joinRandomChannelAfterEnterChat = false;

    LOG_INFO(QString("│   └─ ✅ 重置完成"));
}

void Client::cancelGame(const QString &stopReason)
{
    // 1. 防重入/递归检查日志
    if (m_isCanceling) {
        LOG_CMD_CANCEL(QString("🛡 [解散拦截] Bot-%1 正在执行 cancelGame 序列中，忽略重复触发").arg(m_botId));
        return;
    }

    m_isCanceling = true;
    const QStringList clientIds = getClientIdsInRoom();

    LOG_CMD_CANCEL(QString("📡 -------------------- [房间解散开始] Bot-%1 (%2) --------------------")
                 .arg(m_botId).arg(m_botUserName.isEmpty() ? "未命名" : m_botUserName));
    LOG_CMD_CANCEL(QString("│   ├─ 🏠 目标房间: [%1]").arg(m_gameCreateInfo.roomName.isEmpty() ? "未命名房间" : m_gameCreateInfo.roomName));
    LOG_CMD_CANCEL(QString("│   ├─ 🌐 链路状态: %1").arg(isConnected() ? "✅ TCP 已连接" : "❌ TCP 已断开"));

    GameState oldGameState = m_gameState;
    LOG_CMD_CANCEL(QString("│   ├─ 🔄 初始游戏状态: [%1]").arg(Bot::gameStateToString(oldGameState)));

    resetGame(stopReason);
    setGameState(GAME_STATE_IDLE);

    // 4. 释放标志位并向外发射信号
    m_isCanceling = false;
    LOG_CMD_CANCEL("│   └─ 🚀 流程收尾: 正在发射 gameCancelled() 信号...");
    emit gameCancelled(clientIds);

    if (isConnected()) {
        m_joinRandomChannelAfterEnterChat = true;
        LOG_CMD_CANCEL("│   ├─ 🚪 发送 SID_ENTERCHAT，收到服务器确认后再加入随机频道...");
        enterChat();
    } else {
        m_joinRandomChannelAfterEnterChat = false;
        LOG_CMD_CANCEL("│   ├─ ⚠ 链路异常: TCP 已断开，无法返回聊天频道");
    }

    LOG_CMD_CANCEL(QString("🏁 [解散完成] Bot-%1 房间已注销，成功归位大厅待命").arg(m_botId));
}

void Client::createGame(const QString &roomName, const QString &passWord, ProviderVersion providerVersion, ComboGameType comboGameType, SubGameType subGameType, LadderType ladderType, CommandSource commandSource)
{
    // 1. 初始化槽位
    if (m_enableObservers) {
        initSlotsFromMap(12);
    } else {
        initSlotsFromMap(10);
    }

    QString sourceStr = (commandSource == From_Server) ? "服务端" : "客户端";
    LOG_CMD_HOST(QString("🚀 [创建房间] 发起异步请求: [%1]").arg(roomName));
    LOG_CMD_HOST(QString("│   ├─ 🔧 [命令来源] %1").arg(sourceStr));

    // 将参数暂存到成员变量，以便异步回调时使用
    m_gameConfig = { roomName, passWord, providerVersion, comboGameType, subGameType, ladderType };

    // 2. UDP 端口汇报检查
    if (m_udpSocket->state() == QAbstractSocket::BoundState) {
        quint16 localPort = m_udpSocket->localPort();
        QByteArray portPayload;
        QDataStream portOut(&portPayload, QIODevice::WriteOnly);
        portOut.setByteOrder(QDataStream::LittleEndian);
        portOut << (quint16)localPort;
        sendPacket(SID_NETGAMEPORT, portPayload);
        LOG_CMD_HOST(QString("│   ├─ 🔧 [端口汇报] UDP %1 -> SID_NETGAMEPORT").arg(localPort));
    } else {
        LOG_CRITICAL("│   └─ ❌ [严重错误] UDP 未绑定，无法创建游戏");
        return;
    }

    // 3. 检查地图文件是否存在
    if (!QFile::exists(m_currentMapPath)) {
        LOG_CRITICAL(QString("│   └─ ❌ [严重错误] 地图文件不存在: %1").arg(m_currentMapPath));
        emit gameCreateFail(GameCreate_MapNotExists);
        return;
    }

    QString mapPath = m_currentMapPath;
    QString mapName = QFileInfo(mapPath).fileName();

    // 4. 判断是否需要重新加载
    if (!m_war3Map.isValid() || m_lastLoadedMapPath != m_currentMapPath) {
        LOG_CMD_HOST(QString("│   ├─ ⏳ [地图验证] 正在后台计算地图哈希: %1").arg(QFileInfo(m_currentMapPath).fileName()));

        // 创建异步监控器
        QFutureWatcher<bool> *watcher = new QFutureWatcher<bool>(this);

        // 绑定结束后的回调
        connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, mapPath, mapName]() {
            bool result = watcher->result();
            quint32 mapCRC = m_war3Map.getMapCRC();

            LOG_CMD_HOST(QString("│   ✅ [加载完成] CRC: 0x%1")
                         .arg(QString::number(mapCRC, 16).toUpper().rightJustified(8, '0')));

            watcher->deleteLater();
            this->onMapLoad(result, mapPath, mapName, mapCRC);
        });

        // 启动多线程计算
        QFuture<bool> future = QtConcurrent::run([this]() {
            return m_war3Map.load(m_currentMapPath);
        });
        watcher->setFuture(future);

    } else {
        quint32 cachedCRC = m_war3Map.getMapCRC();
        LOG_CMD_HOST(QString("│   ├─ ⚡ [快速模式] 命中内存缓存 (CRC: 0x%1)")
                     .arg(QString::number(cachedCRC, 16).toUpper().rightJustified(8, '0')));
        onMapLoad(true, mapPath, mapName, cachedCRC);
    }
}

void Client::startGame()
{
    if (isStartSequenceLocked()) return;

    setIsLaunching(false);

    LOG_BOT_TIME("🚀 [Client] 游戏倒计时序列启动");

    // 1. 先关大门：停止广播
    stopAdv("Start Game"); // 停止 UDP 广播

    qint64 now = QDateTime::currentMSecsSinceEpoch();

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        it.value().lastResponseTime = now;
    }

    LOG_BOT_TIME("🛡 [状态保护] 已刷新全员活跃时间，防止倒计时期间超时");

    // 2. 发送最后一条大厅消息
    MultiLangMsg msg;
    msg.add("zh_CN", coloredRedText("游戏将于 5 秒后开始..."))
            .add("en", coloredRedText("Game starts in 5 seconds..."));

    broadcastChatMessage(msg);

    // 3. 发送倒计时开始包
    broadcastPacket(createW3GSCountdownStartPacket(), 0);

    // 4. 启动倒计时
    startGameCountdown();

    LOG_BOT_TIME("⏳ [游戏启动] 开始倒计时...");
}

void Client::startGameCountdown()
{
    if (m_gameStartCutdownTimer->isActive()) return;

    m_gameStartCutdownValue = 5;

    LOG_BOT_TIME(QString("📢 游戏即将开始倒计时: %1").arg(m_gameStartCutdownValue));

    m_gameStartCutdownValue--;
    m_gameStartCutdownTimer->start(1000);
}

void Client::abortGame()
{
    if (m_gameStartCutdownTimer->isActive()) {
        m_gameStartCutdownTimer->stop();
        MultiLangMsg msg;
        msg.add("zh_CN", "倒计时已取消。")
                .add("en", "Countdown aborted.");
        broadcastChatMessage(msg);

        // 3. 恢复 Ping 循环
        if (!m_pingLoopTimer->isActive()) {
            m_pingLoopTimer->start();
            LOG_BOT_TIME("✅ [状态恢复] Ping 循环已重启");
        }

        // 恢复广播
        // sendPacket(SID_STARTADVEX3, ...);
    }
}

void Client::startLoadGame()
{
    if (m_gameStarted) return;
    m_loadingStartTime = QDateTime::currentMSecsSinceEpoch();

    // 1. 停止保护房间
    stopProtectionTick("startLoadGame");
    LOG_CMD_START("🚀 [游戏启动] 倒计时结束，切换至 Loading 阶段");

    // 2. 标记游戏开始
    m_gameStarted = true;
    LOG_CMD_START("│   ├─ ⚙ 状态更新: m_gameStarted = true");

    // 3. 发送倒计时结束包
    broadcastPacket(createW3GSCountdownEndPacket(), 0);
    LOG_CMD_START("│   ├─ 📡 广播指令: W3GS_COUNTDOWN_END (0x0B)");

    // 4. 处理机器人隐身
    QTimer::singleShot(300, this, [this](){
        broadcastPacket(createW3GSPlayerLeftPacket(2, LEAVE_LOBBY), 0, false);
        LOG_CMD_START("│   ├─ 👻 [幽灵模式] 已向全员广播机器人(PID:2)离开");
    });

    // 5. 重置剩余玩家的加载状态
    LOG_CMD_START("│   └─ 🔄 初始化玩家加载状态:");

    int waitCount = 0;

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        quint8 pid = it.key();
        QString pName = it.value().name;

        if (pid == m_botPid) {
            it.value().isFinishedLoading = true;
            LOG_CMD_START(QString("│   ├─ 🤖 [Bot] %1 (PID:%2) -> ✅ Auto Ready (无需等待)")
                          .arg(pName).arg(pid));
        } else {
            it.value().isFinishedLoading = false;
            waitCount++;
            LOG_CMD_START(QString("│   ├─ 👤 [Player] %1 (PID:%2) -> ⏳ 等待加载...")
                          .arg(pName).arg(pid));
        }
    }

    LOG_CMD_START(QString("│   └─ 📊 统计: 共需等待 %1 名真实玩家").arg(waitCount));

    setGameState(GAME_STATE_LOADING);
    emit gameStarted(getClientIdsInRoom());
}

void Client::executeStartSequence(quint8 current, quint8 required, const QByteArray &whitelistData)
{
    MultiLangMsg startMsg;
    startMsg.add("zh_CN", coloredGreenText("房主已发起启动指令，正在调起全员魔兽进程..."))
            .add("en",    coloredGreenText("Host started the game. Launching all clients..."));
    broadcastChatMessage(startMsg);
    LOG_CMD_START("⚡ [启动通知] 发送启动信息给玩家...");

    setIsLaunching(true);
    LOG_CMD_START("⚡ [设置状态] 设置状态为正在启动...");

    const QHash<quint8, PlayerData> &players = getPlayers();

    m_protectionClientIds.clear();

    for (auto it = players.begin(); it != players.end(); ++it) {
        const PlayerData &playerData = it.value();
        if (playerData.pid != getBotPid() && !playerData.clientId.isEmpty()) {
            m_protectionClientIds.insert(playerData.clientId);
        }
    }
    LOG_CMD_START(QString("🛡 [保护机制] 已将 %1 名玩家加入启动保护名单。").arg(m_protectionClientIds.size()));

    // 收集所有在魔兽外等待启动的平台玩家名单
    QStringList waitingPlayers;
    for (auto it = players.begin(); it != players.end(); ++it) {
        if (it.key() == getBotPid()) continue;
        const PlayerData &playerData = it.value();
        if (playerData.joinSource == Launcher && !playerData.isRealConnection) {
            QString pName = playerData.name.isEmpty() ? QString("PID:%1").arg(playerData.pid) : playerData.name;
            waitingPlayers.append(pName);
        }
    }

    bool everyoneIsReadyInGame = waitingPlayers.isEmpty();

    if (everyoneIsReadyInGame) {
        LOG_CMD_START("⚡ [状态检查] 检测到所有玩家已在魔兽内准备，直接开局！");
        m_allPlayersEntered = true;
        startGame();
    }
    else {
        // 在此处明确打印出到底是哪些玩家在魔兽外待命
        LOG_CMD_START(QString("🚀 [状态检查] 检测到 %1 位玩家在魔兽外等待启动: [%2]，正在通过网络进程唤起待命玩家...")
                      .arg(waitingPlayers.size())
                      .arg(waitingPlayers.join(", ")));

        for (auto it = players.begin(); it != players.end(); ++it) {
            const PlayerData &playerData = it.value();
            if (playerData.pid == getBotPid() || playerData.clientId.isEmpty()) continue;

            QString playerName = playerData.name.isEmpty() ? "空" : playerData.name;

            if (playerData.joinSource == Launcher) {
                // 标记该玩家当前是否尚未进入魔兽
                QString statusTag = (!playerData.isRealConnection) ? " [待拉起 ⏳]" : " [已在魔兽内 ✅]";
                LOG_CMD_START(QString("│   ├─ 🚀 [下发启动] 来源: 平台客户端%1 | 模式: 1 (需拉起魔兽) | 玩家名称: %2 | 客户端: %3")
                              .arg(statusTag, playerName, playerData.clientId));
                emit sendStartWar3(playerData.clientId, 1, ERR_OK, current, required, whitelistData);
            } else {
                LOG_CMD_START(QString("│   ├─ ⚡ [下发就绪] 来源: 魔兽客户端 | 模式: 2 (直接放行)   | 玩家名称: %1 | 客户端: %2")
                              .arg(playerName, playerData.clientId));
                emit sendStartWar3(playerData.clientId, 2, ERR_OK, current, required, whitelistData);
            }
        }

        setGameState(GAME_STATE_STARTING);
        emit gameStarting(getClientIdsInRoom());
    }
}

bool Client::isLaunching() const
{
    return m_isLaunching;
}

void Client::setIsLaunching(bool launching)
{
    if (m_isLaunching == launching) return;

    m_isLaunching = launching;

    LOG_CMD_START(QString("🚀 [设置状态] 是否正在启动: %1")
                  .arg(launching ? "是" : "不是"));

    if (launching) {
        startProtectionTick("setIsLaunching");
    } else {
        stopProtectionTick("setIsLaunching");
    }
}

void Client::setIsLocal(bool isLocal)
{
    m_isLocal = isLocal;
}

void Client::startProtectionTick(const QString &startFrom)
{
    if (m_protectionTickTimer && m_protectionTickTimer->isActive()) {
        LOG_BOT_TIME(QString("ℹ 保护计时器已在运行中 (剩余: %2s)，跳过重复启动 | 来源: %3")
                     .arg(m_protectionRemaining).arg(startFrom));
        return;
    }

    m_protectionRemaining = m_configProtectionTime;

    if (!m_protectionTickTimer) {
        m_protectionTickTimer = new QTimer(this);
        bool ok = connect(m_protectionTickTimer, &QTimer::timeout, this, &Client::onProtectionTick);
        LOG_CMD_START(QString("🔗 [启动保护] 信号连接状态: %1").arg(ok ? "✅ 成功" : "❌ 失败"));
    }

    LOG_BOT_TIME(QString("🛡 [启动保护] 开启倒计时 | 来源: %1").arg(startFrom));
    LOG_BOT_TIME(QString("│   ├─ ⏱ 保护时长: %1 秒").arg(m_configProtectionTime));

    m_protectionTickTimer->start(1000);
}

void Client::stopProtectionTick(const QString &stopFrom)
{
    if (m_protectionTickTimer && m_protectionTickTimer->isActive()) {
        m_protectionTickTimer->stop();
        LOG_BOT_TIME(QString("🛑 [停止保护] 倒计时已主动停止 | 来源: %1").arg(stopFrom));
    }

    m_protectionRemaining = 0;
}

quint8 Client::getProtectionRemaining() const
{
    QString logMsg = QString("🔍 [启动保护] 机器人: %1 | 剩余: %2s | 保护名单 (%3 人):")
            .arg(m_protectionRemaining).arg(m_protectionClientIds.size());

    if (m_protectionClientIds.isEmpty()) {
        logMsg += "\n│   └─ (无)";
    } else {
        int index = 0;
        int total = m_protectionClientIds.size();
        for (const QString &clientId : m_protectionClientIds) {
            index++;
            bool isLast = (index == total);
            logMsg += QString("\n   %1 %2")
                    .arg(isLast ? "└─" : "├─", clientId);
        }
    }

    LOG_BOT_TIME(logMsg);

    return m_protectionRemaining;
}

void Client::setBotDisplayName(const QString &name)
{
    m_botDisplayName = name;
}

void Client::setBotFlag(bool isBot)
{
    m_isBot = isBot;
}

void Client::setSoloMode(bool enable)
{
    m_isSoloMode = enable;
    LOG_INFO(QString("⚙ [Client] 已切换至 %1 逻辑").arg(enable ? "SOLO 阵营分配" : "普通顺序分配"));
}

void Client::setGameCreator(QString gameCreator)
{
    m_gameCreator = gameCreator;
}

void Client::setGameState(const GameState gameState, const QString &clientId)
{
    QString oldStateStr = Bot::gameStateToString(m_gameState);
    QString newStateStr = Bot::gameStateToString(gameState);

    LOG_GAME_STATE("┌────────────────────────────────────────────────────────");
    LOG_GAME_STATE(QString("⚡ [游戏状态] 房间: [%1]").arg(m_gameCreateInfo.roomName.isEmpty() ? "未命名房间" : m_gameCreateInfo.roomName));
    LOG_GAME_STATE(QString("│   ├─ 🔄 状态流转 : %1  ➡  %2").arg(oldStateStr, newStateStr));
    LOG_GAME_STATE(QString("│   └─ 👤 触发来源 : ClientId [%1]").arg(clientId.isEmpty() ? "系统/环境触发" : clientId));
    LOG_GAME_STATE("└────────────────────────────────────────────────────────");

    m_gameState = gameState;

    QStringList clientIds = getClientIdsInRoom();
    QString roomName = m_gameCreateInfo.roomName;
    QString hostName = m_gameCreateInfo.hostName;

    emit gameStateChanged(gameState, clientIds, clientId, roomName, hostName);
}

void Client::changeGameCreateInfo(Client *targetClient, const GameCreateInfo &gameCreateInfo)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    // 2. 同步游戏信息
    m_gameCreateInfo = gameCreateInfo;
}
// =========================================================
// 10. 地图数据处理
// =========================================================

void Client::onMapLoad(const bool success, const QString &mapPath, const QString &mapName, const quint32 mapCRC)
{
    LOG_CMD_HOST("---------- 创建游戏核心 ----------");

    if (!success) {
        LOG_CRITICAL(QString("❌ [严重错误] 地图加载或哈希计算失败: %1").arg(m_currentMapPath));
        emit gameCreateFail(GameCreate_Error);
        return;
    }

    emit mapLoadSuccess(mapPath, mapName, mapCRC);
    // 1. 同步数据状态
    setMapData(m_war3Map.getMapRawData());
    m_lastLoadedMapPath = m_currentMapPath;

    // 2. 设置裁判/观察者
    if (m_enableObservers) {
        m_war3Map.enableObservers();
    }

    // 3. 生成 StatString (包含已算好的 CRC, SHA1 等)
    QString statDisplayName = m_gameCreator.isEmpty() ? m_botDisplayName : m_gameCreator;
    QByteArray encodedData = m_war3Map.getEncodedStatString(statDisplayName);

    if (encodedData.isEmpty()) {
        LOG_CRITICAL("❌ [严重错误] StatString 编码生成为空，取消建房");
        emit gameCreateFail(GameCreate_Error);
        return;
    }

    LOG_CMD_HOST(QString("├─ 🗺 [地图就绪] 文件名: %1").arg(mapName));
    LOG_CMD_HOST(QString("├─ 📂 [地图路径] %1").arg(m_lastLoadedMapPath));
    LOG_CMD_HOST(QString("├─ 👤 [视觉房主] %1").arg(statDisplayName));
    LOG_CMD_HOST(QString("├─ 🔑 [地图校验] 0x%1").arg(m_war3Map.getMapCRC(), 8, 16, QChar('0')));

    // 4. 参数构建与 StatString 拼装
    m_hostCounter++;
    m_randomSeed = (quint32)QRandomGenerator::global()->generate();

    QByteArray finalStatString;
    // 根据最大人数决定前缀 ('c'=13人, 'a'=11人)
    char prefix = (m_maxPlayers == 12 ? 'c' : 'a');
    finalStatString.append(prefix);

    QString hexCounter = QString("%1").arg(m_hostCounter, 8, 16, QChar('0'));
    for (int i = hexCounter.length() - 1; i >= 0; i--) {
        finalStatString.append(hexCounter[i].toLatin1());
    }
    finalStatString.append(encodedData);

    // 打印 StatString 诊断信息
    LOG_CMD_HOST(QString("├─ 🧪 [关键数据]"));
    LOG_CMD_HOST(QString("│  ├─ 前缀标记: '%1' | 自增计数: %2 -> %3")
                 .arg(prefix).arg(m_hostCounter).arg(hexCounter));
    LOG_CMD_HOST(QString("│  ├─ 编码数据长度: %1 字节").arg(encodedData.size()));
    LOG_CMD_HOST(QString("│  ├─ 最终 StatString 长度: %1 字节").arg(finalStatString.size()));
    LOG_CMD_HOST(QString("│  └─ HEX Dump: %1").arg(QString(finalStatString.toHex(' ')).left(60) + "..."));

    // 5. 构造 0x1C (SID_STARTADVEX3) 数据包
    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    quint32 state = m_gameConfig.passWord.isEmpty() ? 0x00000010 : 0x00000011;

    out << state
        << (quint32)0
        << (quint16)m_gameConfig.comboGameType
        << (quint16)m_gameConfig.subGameType
        << (quint32)m_gameConfig.providerVersion
        << (quint32)m_gameConfig.ladderType;

    out.writeRawData(m_gameConfig.roomName.toUtf8().constData(), m_gameConfig.roomName.toUtf8().size());
    out << (quint8)0;
    out.writeRawData(m_gameConfig.passWord.toUtf8().constData(), m_gameConfig.passWord.toUtf8().size());
    out << (quint8)0;
    out.writeRawData(finalStatString.constData(), finalStatString.size());
    out << (quint8)0;

    LOG_CMD_HOST(QString("├─ 📦 [数据封包]"));
    LOG_CMD_HOST(QString("│  ├─ 房间: %1").arg(m_gameConfig.roomName));
    LOG_CMD_HOST(QString("│  ├─ 密码: %1").arg(m_gameConfig.passWord.isEmpty() ? "空" : m_gameConfig.passWord));
    LOG_CMD_HOST(QString("│  ├─ 标志: 0x%1 | 校验码: 0x%2 | 版本: 0x%3")
                 .arg(state, 8, 16, QChar('0'))
                 .arg(QString::number(mapCRC, 16).toUpper().rightJustified(8, '0'))
                 .arg(m_gameConfig.providerVersion, 8, 16, QChar('0')));
    LOG_CMD_HOST(QString("│  └─ 数据包总长度: %1 字节").arg(payload.size()));

    // 6. 执行发送
    sendPacket(SID_STARTADVEX3, payload);

    // 7. 启动 Ping 循环
    if (!m_pingLoopTimer->isActive()) {
        m_pingLoopTimer->start(1000);
        LOG_CMD_HOST("├─ ⏱ [心跳检测] 房间定时器已开启，检测频率为 1 次/秒");
    }

    LOG_CMD_HOST("└─ 🚀 [完成] 0x1C 房间创建请求发送完毕！。");
}

void Client::setMapData(const QByteArray &data)
{
    m_mapData = data; // 浅拷贝
    m_mapSize = (quint32)m_mapData.size();

    // 可选：打印日志
    if (m_mapSize > 0) {
        LOG_INFO(QString("🗺 [Client] 地图数据初始化完成，大小: %1").arg(m_mapSize));
    }
}

void Client::setCurrentMap(const QString &filePath)
{
    if (filePath.isEmpty()) {
        m_currentMapPath = m_dota683dPath;
        LOG_INFO(QString("🗺 [设置地图] 恢复默认地图: %1").arg(QFileInfo(m_currentMapPath).fileName()));
    } else {
        m_currentMapPath = filePath;
        LOG_INFO(QString("🗺 [设置地图] 切换为: %1").arg(QFileInfo(m_currentMapPath).fileName()));
    }
}

void Client::setMaxDownloadSpeed(quint32 kbps)
{
    m_maxDownloadSpeed = kbps;
}

// =========================================================
// 11. 游戏数据处理
// =========================================================

QByteArray Client::createW3GSPingFromHostPacket(quint32 *sentTick)
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // 1. Header (F7 01 08 00)
    // ID: 0x01 (W3GS_PING_FROM_HOST)
    // Length: 8 bytes
    out << (quint8)0xF7 << (quint8)0x01 << (quint16)8;

    // 2. Payload (4 bytes)
    // 通常使用当前系统运行时间 (毫秒)
    // 客户端收到后会在 0x46 (Pong) 包里原样发回来，用于计算延迟
    quint32 currentTick = static_cast<quint32>(QDateTime::currentMSecsSinceEpoch() & 0xFFFFFFFF);
    if (sentTick) {
        *sentTick = currentTick;
    }
    out << currentTick;

    return packet;
}

QByteArray Client::createW3GSSlotInfoJoinPacket(quint8 playerID, const QHostAddress& externalIp, quint16 localPort)
{
    // 这个包很重要，保留详细日志
    LOG_CMD_JOIN("📦 [构建包] W3GS_SLOTINFOJOIN (0x04)");

    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    QByteArray slotData = serializeSlotData();
    quint16 slotBlockSize = (quint16)slotData.size() + 6;

    out << (quint8)0xF7 << (quint8)0x04 << (quint16)0; // Header
    out << slotBlockSize;
    out.writeRawData(slotData.data(), slotData.size());
    out << (quint32)m_randomSeed << (quint8)m_layoutStyle << (quint8)m_gameSlots.size();

    out << (quint8)playerID;
    out << (quint16)2 << (quint16)qToBigEndian(localPort);
    writeIpToStreamWithLog(out, externalIp);
    out << (quint32)0 << (quint32)0;

    quint16 totalSize = (quint16)packet.size();
    QDataStream lenStream(&packet, QIODevice::ReadWrite);
    lenStream.setByteOrder(QDataStream::LittleEndian);
    lenStream.skipRawData(2);
    lenStream << totalSize;

    LOG_CMD_JOIN(QString("│   ├─ 📏 尺寸: 总长 %1 / 块长 %2").arg(totalSize).arg(slotBlockSize));
    LOG_CMD_JOIN(QString("│   └─ 👤 专属: PID %1 (IP: %2)").arg(playerID).arg(externalIp.toString()));

    // 校验逻辑保持不变，但换成 tree log
    if (packet.size() > 6 + slotBlockSize) {
        int pidOffset = 6 + slotBlockSize;
        quint8 pidInPacket = (quint8)packet.at(pidOffset);
        if (pidInPacket != playerID) {
            LOG_CRITICAL(QString("│   └─ ❌ [严重警告] PID 偏移校验失败! (读到: %1)").arg(pidInPacket));
        }
    }

    return packet;
}

QByteArray Client::createW3GSRejectJoinPacket(RejectReason reason)
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // Header: F7 05 [Length]
    out << (quint8)0xF7 << (quint8)0x05 << (quint16)0;

    out << (quint32)reason;

    // 回填长度
    QDataStream lenStream(&packet, QIODevice::ReadWrite);
    lenStream.setByteOrder(QDataStream::LittleEndian);
    lenStream.skipRawData(2);
    lenStream << (quint16)packet.size();

    return packet;
}

QByteArray Client::createPlayerInfoPacket(quint8 pid, const QString& name,
                                          const QHostAddress& externalIp, quint16 externalPort,
                                          const QHostAddress& internalIp, quint16 internalPort)
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // 1. 写入 Header (长度稍后回填)
    out << (quint8)0xF7 << (quint8)0x06 << (quint16)0;

    // 2. 写入 Id
    out << (quint32)2;  // Internal ID / P2P Key
    out << (quint8)pid;

    // 3. 写入玩家名字
    QByteArray nameBytes = name.toUtf8();
    out.writeRawData(nameBytes.data(), nameBytes.length());
    out << (quint8)0;   // Null terminator

    out << (quint16)1;  // Unknown

    // 4. 写入网络配置
    out << (quint16)2;
    out << (quint16)qToBigEndian(externalPort);
    writeIpToStreamWithLog(out, externalIp);
    out << (quint32)0 << (quint32)0;

    out << (quint16)2;
    out << (quint16)qToBigEndian(internalPort);
    writeIpToStreamWithLog(out, internalIp);
    out << (quint32)0 << (quint32)0;

    // 5. 回填包总长度
    QDataStream lenStream(&packet, QIODevice::ReadWrite);
    lenStream.setByteOrder(QDataStream::LittleEndian);
    lenStream.skipRawData(2);
    lenStream << (quint16)packet.size();

    return packet;
}

QByteArray Client::createW3GSPlayerLeftPacket(quint8 pid, LeaveReason reason)
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // Header: F7 07 [Length]
    out << (quint8)0xF7 << (quint8)0x07 << (quint16)0;

    // Player ID (1 byte)
    out << (quint8)pid;

    // Reason (4 bytes)
    // 0x01 = Remote Connection Closed (掉线)
    // 0x08 = Left the game (主动离开)
    // 0x0C = Kicked (被踢)
    out << (quint32)reason;

    // 回填长度
    QDataStream lenStream(&packet, QIODevice::ReadWrite);
    lenStream.setByteOrder(QDataStream::LittleEndian);
    lenStream.skipRawData(2);
    lenStream << (quint16)packet.size();

    return packet;
}

QByteArray Client::createW3GSSlotInfoPacket()
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // 1. 写入 Header (长度稍后回填)
    out << (quint8)0xF7 << (quint8)0x09 << (quint16)0;

    // 2. 获取槽位数据 (包含 numSlots 和所有 slot 的 9字节数据)
    // 注意：serializeSlotData 应该返回 [NumSlots(1)][Slot1(9)]...[SlotN(9)]
    QByteArray slotData = serializeSlotData();

    // 长度 = slotData.size() + 4(Seed) + 1(Layout) + 1(NumPlayers)
    quint16 internalDataLen = (quint16)slotData.size() + 6;

    // 3. 写入内部数据长度
    out << internalDataLen;

    // 4. 写入槽位数据
    out.writeRawData(slotData.data(), slotData.size());

    // 5. 写入随机种子、布局样式、槽位总数
    out << (quint32)m_randomSeed;                           // 随机种子
    out << (quint8)m_layoutStyle;                           // 布局样式
    out << (quint8)m_gameSlots.size();                      // 槽位总数

    // 6. 回填包总长度
    QDataStream lenStream(&packet, QIODevice::ReadWrite);
    lenStream.setByteOrder(QDataStream::LittleEndian);
    lenStream.skipRawData(2);
    lenStream << (quint16)packet.size();

    return packet;
}

QByteArray Client::createW3GSPlayerLoadedPacket(quint8 pid)
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    // Header: F7 08 05 00
    out << (quint8)0xF7 << (quint8)0x08 << (quint16)5;
    // Payload: PID (1 byte)
    out << (quint8)pid;
    return packet;
}

QByteArray Client::createW3GSCountdownStartPacket()
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    // Header: F7 0A 04 00 (长度固定为4)
    out << (quint8)0xF7 << (quint8)0x0A << (quint16)4;
    return packet;
}

QByteArray Client::createW3GSCountdownEndPacket()
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    // Header: F7 0B 04 00
    out << (quint8)0xF7 << (quint8)0x0B << (quint16)4;
    return packet;
}

QByteArray Client::createW3GSIncomingActionPacket(quint16 sendInterval)
{
    // 1. 处理空包 (严格 6 字节)
    if (m_actionQueue.isEmpty()) {
        QByteArray packet;
        QDataStream out(&packet, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::LittleEndian);
        out << (quint8)0xF7 << (quint8)0x0C << (quint16)6 << (quint16)sendInterval;
        return packet;
    }

    // 2. 准备 Payload (动作块集合)
    // 所有的 PID, Length, Data 必须连续写入，且不能发生指针覆盖
    QByteArray payload;
    QDataStream ds(&payload, QIODevice::WriteOnly);
    ds.setByteOrder(QDataStream::LittleEndian);

    // 备份并清空队列
    auto currentActions = m_actionQueue;
    m_actionQueue.clear();

    for (const auto &act : currentActions) {
        ds << (quint8)act.pid;
        ds << (quint16)act.data.size();
        // 关键：必须使用流写入数据，确保 ds 的指针向后移动
        ds.writeRawData(act.data.constData(), act.data.size());
    }

    // 3. 计算 CRC (范围：仅针对上面生成的全部 Payload)
    quint16 crcVal = calculateCRC32Lower16(payload);

    // 4. 组装最终发出的 TCP 包
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    out << (quint8)0xF7 << (quint8)0x0C;                    // 2 bytes
    out << (quint16)(8 + payload.size());                   // 2 bytes (Total Length)
    out << (quint16)sendInterval;                           // 2 bytes
    out << (quint16)crcVal;                                 // 2 bytes
    out.writeRawData(payload.constData(), payload.size());  // N bytes (Actions)

    return packet;
}

QByteArray Client::createW3GSChatFromHostPacket(const QByteArray &rawBytes, quint8 senderPid, quint8 toPid, ChatFlag flag, quint32 extraData)
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // 1. Header
    out << (quint8)0xF7 << (quint8)0x0F << (quint16)0;

    // 2. Body
    out << (quint8)1;
    out << (quint8)toPid;
    out << (quint8)senderPid;
    out << (quint8)flag;

    switch (flag) {
    case TeamChange:
    case ColorChange:
    case RaceChange:
    case HandicapChange:
        out << (quint8)(extraData & 0xFF);
        break;
    case Scope:
        out << (quint32)extraData;
        break;
    default: break; // Message has no extra
    }

    out.writeRawData(rawBytes.data(), rawBytes.length());
    out << (quint8)0;

    // 3. Length
    quint16 totalSize = (quint16)packet.size();
    QDataStream lenStream(&packet, QIODevice::ReadWrite);
    lenStream.setByteOrder(QDataStream::LittleEndian);
    lenStream.skipRawData(2);
    lenStream << totalSize;

    // 格式化 Hex 用于日志
    QString hexPreview = QString(rawBytes.toHex().toUpper());

    LOG_INFO(QString("📦 [构建包] 聊天/控制 (0x0F)"));
    LOG_INFO(QString("│   ├─ 🎯 目标: %1 -> %2").arg(senderPid).arg(toPid));
    LOG_INFO(QString("│   ├─ 🚩 类型: 0x%1 (Extra: %2)").arg(QString::number((int)flag, 16)).arg(extraData));
    LOG_INFO(QString("│   └─ 📝 数据: %1").arg(hexPreview));

    return packet;
}

QByteArray Client::createW3GSMapCheckPacket()
{
    LOG_INFO("📦 [构建包] W3GS_MAPCHECK (0x3D)");

    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    out << (quint8)0xF7 << (quint8)0x3D << (quint16)0;
    out << (quint32)1; // Unknown

    QString mapPath = "Maps\\Download\\" + m_war3Map.getMapName();
    out.writeRawData(mapPath.toLocal8Bit().data(), mapPath.toLocal8Bit().length());
    out << (quint8)0;

    quint32 fileSize = m_war3Map.getMapSize();
    quint32 fileInfo = m_war3Map.getMapInfo();
    quint32 fileCRC  = m_war3Map.getMapCRC();
    QByteArray sha1 = m_war3Map.getMapSHA1Bytes();

    out << fileSize << fileInfo << fileCRC;

    if (sha1.size() != 20) {
        LOG_INFO(QString("│   ├─ ⚠ SHA1 长度异常 (%1) -> 补零").arg(sha1.size()));
        sha1.resize(20);
    }
    out.writeRawData(sha1.data(), 20);

    quint16 totalSize = (quint16)packet.size();
    QDataStream lenStream(&packet, QIODevice::ReadWrite);
    lenStream.setByteOrder(QDataStream::LittleEndian);
    lenStream.skipRawData(2);
    lenStream << totalSize;

    QString sha1Hex = sha1.toHex().toUpper();
    LOG_INFO(QString("│   ├─ 📊 参数: Size=%1 | CRC=0x%2").arg(fileSize).arg(QString::number(fileCRC, 16).toUpper()));
    LOG_INFO(QString("│   └─ 🔐 SHA1: %1...").arg(sha1Hex));

    return packet;
}

QByteArray Client::createW3GSStartDownloadPacket(quint8 fromPid)
{
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // Header: F7 3F [Len]
    out << (quint8)0xF7 << (quint8)0x3F << (quint16)0;
    // (UINT32) Unknown
    out << (quint32)1;

    // (UINT8) Player number
    out << (quint8)fromPid;

    QDataStream lenStream(&packet, QIODevice::ReadWrite);
    lenStream.setByteOrder(QDataStream::LittleEndian);
    lenStream.skipRawData(2);
    lenStream << (quint16)packet.size();

    return packet;
}

QByteArray Client::createW3GSMapPartPacket(quint8 toPid, quint8 fromPid, quint32 offset, const QByteArray &chunkData)
{
    // 1. 使用工业标准 zlib 计算 CRC32
    uLong zCrc = crc32(0L, Z_NULL, 0);
    zCrc = crc32(zCrc, reinterpret_cast<const Bytef*>(chunkData.constData()), chunkData.size());
    quint32 finalCrc = static_cast<quint32>(zCrc);

    // 2. 构建数据包
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // 包头 (Header)
    out << (quint8)0xF7 << (quint8)0x43 << (quint16)0;

    // 协议字段 (Fields)
    out << (quint8)toPid;      // 目标 PID
    out << (quint8)fromPid;    // 来源 PID (主机)
    out << (quint32)1;         // Unknown (固定为 1)
    out << (quint32)offset;    // 当前分片的偏移量
    out << (quint32)finalCrc;  // 数据内容的 CRC32

    if (chunkData.size() > 0) {
        out.writeRawData(chunkData.constData(), chunkData.size());
    }

    // 3. 回填包长度
    out.device()->seek(2);
    out << (quint16)packet.size();

    // 调试输出
    if (offset == 1442) {
        LOG_INFO(QString("Sending Chunk 1442. Size: %1 CRC: %2")
                 .arg(QString::number(chunkData.size()), QString::number(finalCrc, 16)));
    }

    return packet;
}

QByteArray Client::createChatCommandPacket(const QString &user, const QString &text)
{
    if (user.isEmpty() || text.isEmpty()) return QByteArray();

    // 1. 构造标准私聊指令字符串: "/w 用户名 内容"
    QString fullCmd = QString("/w %1 %2").arg(user, text);

    // 2. 转换为字节数组并包含 Null 终止符 (\0)
    QByteArray payload = fullCmd.toUtf8();
    payload.append('\0');

    return payload;
}

void Client::sendChatCommand(const QString &user, const QString &text)
{
    if (!isConnected()) {
        LOG_ERROR("❌ [发送指令失败] 战网未连接");
        return;
    }

    // 1. 调用造包函数
    QByteArray payload = createChatCommandPacket(user, text);

    if (!payload.isEmpty()) {
        // 2. 打印业务日志
        LOG_INFO(QString("💬 [战网指令] 发送私聊至 %1: %2").arg(user, text));

        // 3. 执行最终发送 (SID_CHATCOMMAND = 0x0E)
        sendPacket(SID_CHATCOMMAND, payload);
    }
}

void Client::sendChatMessage(const MultiLangMsg &msg, quint8 targetPid, quint8 fromPid, quint32 scop)
{
    if (!m_players.contains(targetPid)) return;

    if (fromPid == 0) {
        fromPid = m_botPid;
    }

    PlayerData &playerData = m_players[targetPid];
    if (!playerData.socket || playerData.socket->state() != QAbstractSocket::ConnectedState) return;
    // 1. 获取该玩家对应语言的文本
    QString text = msg.get(playerData.language);

    // 2. 转码
    QByteArray finalBytes = playerData.codec->fromUnicode(text);
    ChatFlag flag = (m_gameStarted || m_gameStartCutdownTimer->isActive()) ? ChatFlag::Scope : ChatFlag::Message;

    // 3. 构造聊天包 (0x0F)
    // 参数：内容, 发送者PID(机器人), 接收者PID, 类型
    QByteArray chatPacket = createW3GSChatFromHostPacket(
                finalBytes,
                fromPid,
                targetPid,
                flag,
                scop);

    playerData.socket->write(chatPacket);
    playerData.socket->flush();
}

void Client::sendPrivateMessageToSelf(const MultiLangMsg &msg, quint8 slefPid)
{
    sendChatMessage(msg, slefPid, slefPid, SCOPE_DIRECTED);
}

void Client::sendAccessDeniedMessage(quint8 targetPid, const QString &command)
{
    if (targetPid == 0) return;

    if (!m_players.contains(targetPid)) {
        LOG_DEBUG(QString("│   └─ ⚠ [发送中止] 目标 PID %1 已不存在，无法发送指令 [%2] 的拒绝通知")
                  .arg(targetPid).arg(command));
        return;
    }

    PlayerData &playerData = m_players[targetPid];
    LOG_INFO(QString("│   └─ 💬 [大厅私信] 权限拦截 -> 玩家: %1 (PID: %2) | 命令: %3")
             .arg(playerData.name).arg(targetPid).arg(command));

    MultiLangMsg msg;
    QString formattedCmd = command.startsWith('/') ? command : ("/" + command);

    // 中文消息
    msg.add("zh_CN", QString("%1[权限拒绝]%2 您没有权限执行 %3%4%5 指令。")
            .arg(COLOR_RED, COLOR_END, COLOR_GREEN, formattedCmd, COLOR_END));

    // 英文消息
    msg.add("en",    QString("%1[Access Denied]%2 You don't have permission to execute %3%4%5.")
            .arg(COLOR_RED, COLOR_END, COLOR_GREEN, formattedCmd, COLOR_END));

    sendChatMessage(msg, targetPid);
}

void Client::sendStartConditionFailedMessage(quint8 targetPid, int current, int required)
{
    MultiLangMsg msg;
    QString tagCN = coloredRedText("[启动失败]");
    QString tagEN = coloredRedText("[Start Failed]");

    if (current < required) {
        // 原因 A: 人数不足
        QString curStr = coloredRedText(QString::number(current));
        QString reqStr = coloredGreenText(QString::number(required));

        msg.add("zh_CN", QString("%1 当前人数不足，无法开始游戏 (%2/%3)。").arg(tagCN, curStr, reqStr))
                .add("en",    QString("%1 Not enough players (%2/%3).").arg(tagEN, curStr, reqStr));

        LOG_INFO(QString("🛑 [准入拦截] 人数不足: 当前 %1, 所需 %2").arg(current).arg(required));
    }
    else {
        // 原因 B: 有人没点准备
        QStringList unreadyNames;

        for (auto it = m_players.begin(); it != m_players.end(); ++it) {
            if (it.key() != m_botPid && !it.value().isReady) {
                unreadyNames << getColoredTextByState(it.key(), it.value().name, true);
            }
        }

        if (!unreadyNames.isEmpty()) {
            QString namesText = unreadyNames.join(", ");
            msg.add("zh_CN", QString("%1 尚有玩家未准备就绪：%2").arg(tagCN, namesText))
                    .add("en",    QString("%1 Waiting for players to ready up: %2").arg(tagEN, namesText));

            LOG_INFO(QString("🛑 [准入拦截] 尚有玩家未就绪: %1").arg(namesText));
        } else {
            msg.add("zh_CN", QString("%1 服务器校验未通过，请重试。").arg(tagCN))
                    .add("en",    QString("%1 Server validation failed, please try again.").arg(tagEN));
        }
    }

    if (targetPid == 0) {
        broadcastChatMessage(msg);
    }
    else if (m_players.contains(targetPid)) {
        sendChatMessage(msg, targetPid);
    }
}

void Client::relayPlayerMessage(quint8 senderPid, const QString &text, const QList<quint8> &targetPids, quint32 extraScope, bool isTranslate)
{
    ChatFlag currentFlag = (m_gameStarted || m_gameStartCutdownTimer->isActive()) ? ChatFlag::Scope : ChatFlag::Message;
    bool isToAll = targetPids.isEmpty();

    QString scopeStr = isToAll ? "所有人 (All)" : QString("指定玩家 (%1人)").arg(targetPids.size());
    QString modeStr = (currentFlag == ChatFlag::Scope) ? "游戏内 (Scope/0x20)" : "大厅 (Message/0x10)";

    LOG_INFO(QString("🔀 [聊天中继] 启动原生协议转发序列"));
    LOG_INFO(QString("│   ├─ 👤 发送者: PID %1").arg(senderPid));
    LOG_INFO(QString("│   ├─ 🎯 范围: %1").arg(scopeStr));
    LOG_INFO(QString("│   ├─ ⏱ 阶段: %1").arg(modeStr));

    int forwardCount = 0;

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        quint8 receiverPid = it.key();

        if (receiverPid == senderPid || receiverPid == m_botPid) continue;
        if (!isToAll && !targetPids.contains(receiverPid)) continue;

        PlayerData &playerData = it.value();
        if (!playerData.socket || playerData.socket->state() != QAbstractSocket::ConnectedState) continue;

        QByteArray finalBytes;
        if (isTranslate) {
            finalBytes = text.toUtf8();

        } else {
            finalBytes = playerData.codec->fromUnicode(text);
        }

        QByteArray chatPacket = createW3GSChatFromHostPacket(
                    finalBytes,
                    senderPid,
                    receiverPid,
                    currentFlag,
                    extraScope
                    );

        playerData.socket->write(chatPacket);
        playerData.socket->flush();
        forwardCount++;

        LOG_INFO(QString("│   ├─ ➡ 成功投递至: %1 (PID: %2)")
                 .arg(playerData.name)
                 .arg(receiverPid));
    }

    LOG_INFO(QString("│   └─ ✅ 转发序列结束，共成功投递给 %1 名玩家").arg(forwardCount));
}

quint8 Client::livingChatSenderPid() const
{
    auto alive = [this](quint8 pid) {
        if (pid == 0 || pid == m_botPid) return false;
        const auto it = m_players.constFind(pid);
        if (it == m_players.constEnd()) return false;
        const QTcpSocket *socket = it->socket;
        return socket && socket->state() == QAbstractSocket::ConnectedState;
    };

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.value().isVisualHost && alive(it.key())) return it.key();
    }
    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (alive(it.key())) return it.key();
    }
    return m_botPid;
}

void Client::broadcastChatMessage(const MultiLangMsg &msg, quint8 fromPid, quint8 scop)
{
    if (fromPid == 0) {
        fromPid = m_botPid;
    }

    const bool inGame = m_gameStarted || (m_gameStartCutdownTimer && m_gameStartCutdownTimer->isActive());
    if (inGame && fromPid == m_botPid) {
        const quint8 speaker = livingChatSenderPid();
        if (speaker != m_botPid) {
            LOG_INFO(QString("💬 [游戏内聊天] 机器人 PID %1 已离场，改用在局玩家 PID %2 发送").arg(m_botPid).arg(speaker));
            fromPid = speaker;
        }
    }

    ChatFlag flag = inGame ? ChatFlag::Scope : ChatFlag::Message;

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        quint8 targetPid = it.key();

        if (targetPid == m_botPid) continue;

        PlayerData &playerData = it.value();
        QTcpSocket *socket = playerData.socket;

        if (!socket || socket->state() != QAbstractSocket::ConnectedState) continue;

        QString textToSend = msg.get(playerData.language);

        QByteArray finalBytes = playerData.codec->fromUnicode(textToSend);
        QByteArray chatPacket = createW3GSChatFromHostPacket(
                    finalBytes,
                    fromPid,
                    targetPid,
                    flag,
                    scop);

        socket->write(chatPacket);
        socket->flush();
    }
}

void Client::broadcastWelcomeMessage(bool isCustomMessage)
{
    if (m_players.isEmpty()) {
        LOG_ERROR("❌ [欢迎消息] 广播失败: 房间内没有玩家");
        return;
    }

    const QString zhText = "欢迎来到 CC 对战平台 — 祝您征途愉快，旗开得胜！";
    const QString enText = "Welcome to CC Battle Platform — Good luck and have fun!";

    LOG_INFO(QString("📢 [系统消息] 下发全员欢迎辞 (%1)").arg(isCustomMessage ? "自定义UI" : "传统私聊"));

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        quint8 pid = it.key();
        const PlayerData &pd = it.value();
        if (pid == m_botPid) continue;

        if (isCustomMessage) {
            if (pd.clientId.isEmpty()) continue;
            QString welcomeUI = (pd.language == "zh_CN") ? "✦ " + zhText : "✦ " + enText;

            emit sendCustomUIMessage(pd.clientId, "WELCOME", welcomeUI,
                                     0xFFE2C215, 12000, EF_FADEIN | EF_FADEOUT, FONT_SIZE);
        }
        else {
            MultiLangMsg tradMsg;
            tradMsg.add("zh_CN", coloredGreenText(zhText));
            tradMsg.add("en",    coloredGreenText(enText));
            sendPrivateMessageToSelf(tradMsg, pid);
        }
    }
}

void Client::broadcastLoadingTimes(bool isCustomMessage)
{
    if (m_players.isEmpty()) {
        LOG_ERROR("❌ [加载时间] 广播失败: 房间内没有玩家");
        return;
    }

    // 1. 计算全场最值
    QString longestName, shortestName;
    double maxTime = -1.0, minTime = 999999.0;

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it.key() == m_botPid) continue;
        double seconds = it.value().loadDurationMs / 1000.0;
        if (seconds > maxTime) { maxTime = seconds; longestName = it.value().name; }
        if (seconds < minTime) { minTime = seconds; shortestName = it.value().name; }
    }

    if (longestName.isEmpty()) return;

    const QString fastT_zh = QString("载入最快为 %1 (%2s)").arg(shortestName).arg(minTime, 0, 'f', 1);
    const QString fastT_en = QString("Fastest loader is %1 (%2s)").arg(shortestName).arg(minTime, 0, 'f', 1);
    const QString slowT_zh = QString("载入最慢为 %1 (%2s)").arg(longestName).arg(maxTime, 0, 'f', 1);
    const QString slowT_en = QString("Slowest loader is %1 (%2s)").arg(longestName).arg(maxTime, 0, 'f', 1);

    LOG_INFO(QString("📊 [广播加载] 下发加载报表 (%1)").arg(isCustomMessage ? "自定义UI" : "传统私聊"));

    // 2. 循环下发消息
    for (auto itTarget = m_players.begin(); itTarget != m_players.end(); ++itTarget) {
        quint8 targetPid = itTarget.key();
        const PlayerData &targetData = itTarget.value();
        if (targetPid == m_botPid) continue;

        double mySec = targetData.loadDurationMs / 1000.0;
        QString lang = targetData.language;

        QString selfT_zh = QString("您的载入耗时为 %1s").arg(mySec, 0, 'f', 1);
        QString selfT_en = QString("Your loading time is %1s").arg(mySec, 0, 'f', 1);

        if (isCustomMessage) {
            if (targetData.clientId.isEmpty()) continue;

            QString uiSelf = (lang == "zh_CN") ? "⏰ " + selfT_zh : "⏰ " + selfT_en;
            QString uiFast = (lang == "zh_CN") ? "⏰ " + fastT_zh : "⏰ " + fastT_en;
            QString uiSlow = (lang == "zh_CN") ? "⏰ " + slowT_zh : "⏰ " + slowT_en;

            emit sendCustomUIMessage(targetData.clientId, "LOAD_SELF", uiSelf, 0xFFFFFFFF, 10000, EF_FADEIN | EF_FADEOUT, FONT_SIZE);
            emit sendCustomUIMessage(targetData.clientId, "LOAD_FAST", uiFast, 0xFF00FF00, 10000, EF_FADEIN | EF_FADEOUT, FONT_SIZE);
            emit sendCustomUIMessage(targetData.clientId, "LOAD_SLOW", uiSlow, 0xFFFF3333, 10000, EF_BLINK | EF_FADEIN | EF_FADEOUT, FONT_SIZE);
        }
        else {
            QString pT = (lang == "zh_CN") ? "|cffffffff" + selfT_zh : "|cffffffff" + selfT_en;
            QString sT = (lang == "zh_CN") ? "|cff00ff00" + fastT_zh : "|cff00ff00" + fastT_en;
            QString lT = (lang == "zh_CN") ? "|cffff3333" + slowT_zh : "|cffff3333" + slowT_en;

            MultiLangMsg pM; pM.add("zh_CN", pT).add("en", pT);
            MultiLangMsg sM; sM.add("zh_CN", sT).add("en", sT);
            MultiLangMsg lM; lM.add("zh_CN", lT).add("en", lT);

            sendPrivateMessageToSelf(pM, targetPid);
            sendPrivateMessageToSelf(sM, targetPid);
            sendPrivateMessageToSelf(lM, targetPid);
        }
    }
}

void Client::broadcastPacket(const QByteArray &packet, quint8 pid, bool includeOnly)
{
    if (packet.isEmpty()) {
        LOG_ERROR("❌ [数据验证] 广播失败: 数据包为空");
        return;
    }

    QList<QTcpSocket*> targetSockets;

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        const PlayerData &playerData = it.value();

        bool shouldSend = false;
        if (includeOnly) {
            if (playerData.pid == pid) shouldSend = true;
        } else {
            if (pid == 0 || playerData.pid != pid) shouldSend = true;
        }

        if (!shouldSend) continue;

        if (playerData.socket && playerData.socket->state() == QAbstractSocket::ConnectedState) {
            targetSockets.append(playerData.socket);
        }
    }

    for (QTcpSocket *socket : targetSockets) {
        socket->write(packet);
        socket->flush();
    }
}

void Client::sendJoinRoomMessage(const QString &playerName)
{
    LOG_CMD_JOIN(QString("📢 [进房播报] 开始处理玩家进房消息: %1").arg(playerName));

    int realPlayerCount = 0;

    for(auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it.key() != m_botPid) realPlayerCount++;
    }

    LOG_CMD_JOIN(QString("│   ├─ 📊 人数统计: 真实玩家 %1 / 总槽位 %2")
                 .arg(realPlayerCount).arg(getTotalSlots()));

    QString suffix = "th";
    if (realPlayerCount % 100 < 11 || realPlayerCount % 100 > 13) {
        switch (realPlayerCount % 10) {
        case 1: suffix = "st"; break;
        case 2: suffix = "nd"; break;
        case 3: suffix = "rd"; break;
        default: suffix = "th"; break;
        }
    }

    QString cName = coloredGreenText(playerName);

    MultiLangMsg broadcastMsg;
    broadcastMsg.add("zh_CN", QString("玩家 [%1] 已加入房间 (%2/%3)。").arg(cName).arg(realPlayerCount).arg(getTotalSlots()))
            .add("en",    QString("Player [%1] joined (%2/%3).").arg(cName).arg(realPlayerCount).arg(getTotalSlots()));

    broadcastChatMessage(broadcastMsg);
    LOG_CMD_JOIN("│   ├─ 📤 进房广播发送完成 (全体可见)");

    quint8 pid = getPidByUserName(playerName);
    if (pid != 0) {
        LOG_CMD_JOIN(QString("│   ├─ 🎯 寻址成功: 目标 PID 为 %1，准备下发指令提示").arg(pid));
        QString readyCmd = coloredReady();
        QString unreadyCmd = coloredUnready();

        MultiLangMsg privateMsg;
        if (BotManager::instance()->isRunningDebugMode()) {
            // 调试模式下非房主玩家自动准备（updateCountdowns），不提示 10 秒内 /ready
            privateMsg.add("zh_CN", QString("提示：调试模式，已自动为你准备，不需要输入 %1，等待房主开局即可。").arg(readyCmd))
                    .add("en",    QString("Hint: debug mode - you are ready automatically, no need to type %1. Waiting for the host to start.").arg(readyCmd));
        } else {
            privateMsg.add("zh_CN", QString("提示：请输入 %1 进行准备，输入 %2 取消。请在 10 秒内完成。").arg(readyCmd, unreadyCmd))
                    .add("en",    QString("Hint: Type %1 to ready up, %2 to cancel. 10s remaining.").arg(readyCmd, unreadyCmd));
        }

        sendChatMessage(privateMsg, pid);
        LOG_CMD_JOIN("│   └─ ✉ 私聊指令提示 (准备/取消) 发送完成");
    } else {
        LOG_CMD_JOIN(QString("│   └─ ⚠ 异常: 无法通过名字 [%1] 获取 PID，跳过下发私聊指令提示").arg(playerName));
    }
}

void Client::sendLeaveRoomMessage(const QString &playerName, const QString &newHostName)
{
    int realPlayerCount = 0;

    for(auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it.key() != m_botPid) realPlayerCount++;
    }

    // 第一条广播：离开
    MultiLangMsg msg1;
    msg1.add("zh_CN", QString("玩家 [%1] 离开了房间。").arg(coloredRedText(playerName)))
            .add("en", QString("Player [%1] has left the game.").arg(coloredRedText(playerName)));
    broadcastChatMessage(msg1);

    // 第二条广播：更替房主
    if (!newHostName.isEmpty()) {
        MultiLangMsg msg2;
        msg2.add("zh_CN", QString("房主已更换为 [%1]。").arg(coloredRedText(newHostName)))
                .add("en", QString("Host left. [%1] is the new host.").arg(coloredRedText(newHostName)));
        broadcastChatMessage(msg2);
    }

    // 第三条广播：人数
    MultiLangMsg msg3;
    msg3.add("zh_CN", QString("当前剩余 %1 个玩家。").arg(realPlayerCount))
            .add("en", QString("Remaining players: %1.").arg(realPlayerCount));
    broadcastChatMessage(msg3);
}

void Client::sendHandshakeSequence(quint8 targetPid, QTcpSocket *socket)
{
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) return;

    QByteArray finalPacket;
    QHostAddress hostIp = socket->peerAddress();
    quint16 hostPort = m_udpSocket->localPort();

    finalPacket.append(createW3GSSlotInfoJoinPacket(targetPid, hostIp, hostPort));
    finalPacket.append(createPlayerInfoPacket(m_botPid, m_botDisplayName, QHostAddress("0.0.0.0"), 0, QHostAddress("0.0.0.0"), 0));

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        const PlayerData &playerData = it.value();
        if (playerData.pid == targetPid || playerData.pid == m_botPid) continue;
        finalPacket.append(createPlayerInfoPacket(playerData.pid, playerData.name, playerData.extIp, playerData.extPort, playerData.intIp, playerData.intPort));
    }

    finalPacket.append(createW3GSMapCheckPacket());
    finalPacket.append(createW3GSSlotInfoPacket());

    socket->write(finalPacket);
    socket->flush();
}

void Client::broadcastSlotInfo(quint8 excludePid)
{
    QByteArray slotPacket = createW3GSSlotInfoPacket();

    // 调用 broadcastPacket
    broadcastPacket(slotPacket, excludePid);

    QString excludeStr = (excludePid != 0) ? QString(" (排除 PID: %1)").arg(excludePid) : "";
    LOG_CMD_JOIN(QString("📢 [广播状态] 槽位更新 (0x09)%1").arg(excludeStr));
}

// =========================================================
// 12. 槽位辅助函数
// =========================================================

void Client::initSlots(quint8 maxPlayers)
{
    LOG_SLOT_INFO(QString("┌─ 🧹 [槽位重置] 物理空间初始化: %1 槽位").arg(maxPlayers));

    m_gameSlots.clear();
    m_gameSlots.resize(maxPlayers);
    m_players.clear();
    m_maxPlayers = maxPlayers;

    for (auto socket : qAsConst(m_playerSockets)) {
        if (socket->state() == QAbstractSocket::ConnectedState) socket->disconnectFromHost();
        socket->deleteLater();
    }
    m_playerSockets.clear();
    m_playerBuffers.clear();

    static const quint8 DOTA_COLORS[] = { 1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 0, 6 };

    for (quint8 i = 0; i < maxPlayers; ++i) {
        GameSlot &slot = m_gameSlots[i];
        slot = GameSlot();
        slot.pid = 0;
        slot.slotStatus = Open;
        slot.computer = Human;
        slot.downloadStatus = NotStarted;
        slot.color = (i < sizeof(DOTA_COLORS)) ? DOTA_COLORS[i] : 0;
        slot.handicap = 100;

        // 默认队伍划分
        if (i < 5) {
            slot.team = (quint8)SlotTeam::Sentinel;
            slot.race = (quint8)SlotRace::NightElf;
        } else if (i < 10) {
            slot.team = (quint8)SlotTeam::Scourge;
            slot.race = (quint8)SlotRace::Undead;
        } else {
            slot.team = (quint8)SlotTeam::Observer;
            slot.race = (quint8)SlotRace::Observer;
        }

        LOG_SLOT_INFO(QString("│   ├─ 🎰 Slot %1: Color=%2 | Team=%3 | Race=%4")
                      .arg(i + 1, 2)
                      .arg(slot.color, 2)
                      .arg(slot.team == 12 ? "OBS(12)" : QString::number(slot.team))
                      .arg(slot.race, 2));
    }

    initBotPlayerData();
    LOG_SLOT_INFO("└─ ✅ 物理槽位重置完成 (含机器人 PID:2 注入)");
}

void Client::initSlotsFromMap(quint8 maxPlayers)
{
    if (!m_war3Map.isValid()) {
        LOG_ERROR("❌ [地图槽位] 初始化失败: 地图对象无效");
        return;
    }

    auto players = m_war3Map.getPlayers();
    auto forces = m_war3Map.getForces();
    int mapSlotCount = players.size();
    if (mapSlotCount == 0) {
        LOG_ERROR("⚠ [严重警告] 地图元数据解析出 0 个玩家位，请检查地图文件或解析算法！");
        mapSlotCount = 10;
    }
    int finalSlotCount = (maxPlayers > mapSlotCount) ? maxPlayers : mapSlotCount;

    LOG_SLOT_INFO("┌─ 🗺 [地图逻辑载入] 开始解析 w3i 元数据");
    LOG_SLOT_INFO(QString("│   ├─ 📂 地图定义人数: %1 | 🎯 最终配置人数: %2").arg(mapSlotCount).arg(finalSlotCount));
    LOG_SLOT_INFO(QString("│   ├─ 🕹 运行模式: %1 | 👓 裁判支持: %2")
                  .arg(m_isSoloMode ? "SOLO (1v1)" : "NORMAL", m_enableObservers ? "开启 (Slot 11-12)" : "关闭"));

    initSlots(finalSlotCount);
    quint8 nextComputerPid = 4;

    for (int i = 0; i < mapSlotCount; ++i) {
        const W3iPlayer &w3iPlayer = players[i];
        int teamId = 0;
        for (int f = 0; f < forces.size(); ++f) {
            if (forces[f].playerMasks & (1 << w3iPlayer.id)) {
                teamId = f;
                break;
            }
        }

        GameSlot &gameSlot = m_gameSlots[i];
        QString typeLog, raceLog;

        if (m_isSoloMode) {
            // 单挑模式
            if (i == 0 || i == 5) {
                gameSlot.slotStatus     = Open;
                gameSlot.computer       = Human;
                gameSlot.pid            = 0;
                gameSlot.downloadStatus = NotStarted;
                typeLog                 = "OPEN (Solo)";
            } else if (i < 10) {
                gameSlot.slotStatus     = Occupied;
                gameSlot.computer       = Computer;
                gameSlot.computerType   = Easy;
                gameSlot.pid            = 0;
                gameSlot.downloadStatus = NotStarted;
                typeLog                 = "AI-COMPUTER";
            } else {
                gameSlot.slotStatus     = Close;
                gameSlot.computer       = Human;
                gameSlot.pid            = 0;
                gameSlot.downloadStatus = NotStarted;
                typeLog                 = "CLOSED (Solo)";
            }
        } else {
            // 普通模式
            if (w3iPlayer.type == 1) {
                gameSlot.slotStatus     = Open;
                gameSlot.pid            = 0;
                typeLog                 = "HUMAN";
            } else if (w3iPlayer.type == 2) {
                if (nextComputerPid == m_botPid) nextComputerPid++;
                quint8 compPid = nextComputerPid++;

                gameSlot.slotStatus     = Occupied;
                gameSlot.computer       = Computer;
                gameSlot.computerType   = Normal;
                gameSlot.pid            = compPid;
                gameSlot.downloadStatus = Completed;
                typeLog                 = "AI-NORMAL";

                PlayerData compData;
                compData.pid               = compPid;
                compData.name              = "Computer";
                compData.socket            = nullptr;
                compData.isFinishedLoading = true;
                compData.isReady           = true;
                compData.isRealConnection  = true;
                compData.extIp             = QHostAddress("0.0.0.0");
                compData.intIp             = QHostAddress("0.0.0.0");
                m_players.insert(compPid, compData);
            } else {
                gameSlot.slotStatus     = Close;
                gameSlot.pid            = 0;
                typeLog                 = "MAP-CLOSED";
            }
        }

        // 种族映射
        if (w3iPlayer.race == 1)      { gameSlot.race = 1; raceLog = "Human"; }
        else if (w3iPlayer.race == 2) { gameSlot.race = 2; raceLog = "Orc"; }
        else if (w3iPlayer.race == 3) { gameSlot.race = 8; raceLog = "Undead"; }
        else if (w3iPlayer.race == 4) { gameSlot.race = 4; raceLog = "NightElf"; }
        else                          { gameSlot.race = 32; raceLog = "Random"; }

        gameSlot.team = teamId;

        LOG_SLOT_INFO(QString("│   ├─ 🎰 Slot %1: [%2] Team=%3 | Race=%4")
                      .arg(i + 1, 2).arg(typeLog, -16).arg(teamId).arg(raceLog));
    }

    // 处理超出 w3i 定义的扩展位 (Slot 11-12 裁判位)
    if (finalSlotCount > mapSlotCount) {
        LOG_SLOT_INFO(QString("│   ├─ 👓 裁判席处理: Slot %1 - %2").arg(mapSlotCount + 1).arg(finalSlotCount));
        for (int i = mapSlotCount; i < finalSlotCount; ++i) {
            GameSlot &gs = m_gameSlots[i];
            gs.pid = 0;
            // 依据 m_enableObservers 决定是 Open 还是 Close！
            gs.slotStatus = m_enableObservers ? Open : Close;
            gs.computer   = Human;
            gs.team       = 12;     // Observer Team
            gs.race       = 1 << 6; // Observer Race

            LOG_SLOT_INFO(QString("│   │  └─ Slot %1: [%2] Team=12")
                          .arg(i + 1)
                          .arg(gs.slotStatus == Open ? "OBSERVER-OPEN" : "OBSERVER-CLOSED"));
        }
    }

    // 统计总结
    int h = 0, c = 0, o = 0;
    for (const auto &s : qAsConst(m_gameSlots)) {
        if (s.slotStatus == Open) {
            if (s.team == 12) o++;
            else h++;
        } else if (s.slotStatus == Occupied && s.computer == Computer) {
            c++;
        }
    }
    LOG_SLOT_INFO(QString("└─ ✅ 解析完成: 真人位:%1 | 电脑位:%2 | 裁判位:%3").arg(h).arg(c).arg(o));
}

QByteArray Client::serializeSlotData() {
    QByteArray data;
    QDataStream ds(&data, QIODevice::WriteOnly);
    ds.setByteOrder(QDataStream::LittleEndian);

    ds << (quint8)m_gameSlots.size();

    LOG_SLOT_INFO(QString("📤 [数据构建] 正在构建 SlotInfo (共 %1 槽位)").arg(m_gameSlots.size()));

    for (int i = 0; i < m_gameSlots.size(); ++i) {
        const auto &slot = m_gameSlots[i];
        ds << slot.pid;
        ds << slot.downloadStatus;
        ds << slot.slotStatus;
        ds << slot.computer;
        ds << slot.team;
        ds << slot.color;
        ds << slot.race;
        ds << slot.computerType;
        ds << slot.handicap;

        if (slot.slotStatus == Occupied || slot.pid != 0) {
            LOG_SLOT_INFO(QString("│   ➔ Pack Slot %1: PID=%2 | Team=%3 | Status=%4")
                          .arg(i + 1, 2)
                          .arg(slot.pid)
                          .arg(slot.team)
                          .arg(slot.slotStatus == 2 ? "OCCUPIED" : "RESERVED"));
        }
    }
    return data;
}

quint8 Client::getTotalSlots() const
{
    if (m_gameSlots.isEmpty()) {
        LOG_SLOT_INFO("ℹ [槽位总数] 槽位列表为空，返回默认值: 10");
        return 10;
    }

    quint8 total = (quint8)m_gameSlots.size();
    LOG_SLOT_INFO(QString("📊 [槽位总数] 查询总槽位数: %1").arg(total));
    return total;
}

quint8 Client::getMaxPlayers() const
{
    LOG_SLOT_INFO(QString("🚫 [槽位限制] 当前房间最大玩家限制: %1").arg(m_maxPlayers));
    return m_maxPlayers;
}

QVector<GameSlot> Client::getGameSlots() const
{
    LOG_SLOT_INFO(QString("📂 [槽位信息] 获取槽位信息，当前数量: %1").arg(m_gameSlots.size()));
    return m_gameSlots;
}

quint8 Client::getOccupiedSlots() const
{
    if (m_gameSlots.isEmpty()) {
        LOG_SLOT_INFO("⚠ [槽位占用] 警告: 尝试计算占用槽位，但槽位列表为空 (返回 0)");
        return 0;
    }

    quint8 count = 0;
    for (const auto &slot : m_gameSlots) {
        if (slot.slotStatus == Occupied && slot.pid != 0 && slot.pid != m_botPid) {
            count++;
        }
    }

    LOG_SLOT_INFO(QString("👥 [槽位占用] 当前真人占用槽位: %1 / 总计: %2 (Max: %3 | 已跳过Bot PID: %4)")
                  .arg(count)
                  .arg(m_gameSlots.size())
                  .arg(m_maxPlayers)
                  .arg(m_botPid));

    return count;
}

void Client::swapSlots(int slot1, int slot2)
{
    // 1. 基础校验
    if (!isConnected() || isGameUnderway()) return;

    int maxSlots = m_gameSlots.size();

    // 2. 转换索引 (用户输入 1-12 -> 数组索引 0-11)
    int idx1 = slot1 - 1;
    int idx2 = slot2 - 1;

    // 3. 越界检查
    if (idx1 < 0 || idx1 >= maxSlots || idx2 < 0 || idx2 >= maxSlots) {
        LOG_SLOT_INFO(QString("⚠ [Swap] 索引越界: %1 <-> %2 (Max: %3)").arg(slot1).arg(slot2).arg(maxSlots));
        return;
    }

    // 4. 保护检查 (防止交换 HostBot，PID 2)
    if (m_gameSlots[idx1].pid == m_botPid || m_gameSlots[idx2].pid == m_botPid) {
        return;
    }

    // 5. 获取引用
    GameSlot &s1 = m_gameSlots[idx1];
    GameSlot &s2 = m_gameSlots[idx2];

    // [A] 交换玩家身份与状态 (PID, 下载状态, 槽位开关, 电脑设置)
    std::swap(s1.pid,            s2.pid);            // 交换 PID
    std::swap(s1.downloadStatus, s2.downloadStatus); // 交换下载进度
    std::swap(s1.slotStatus,     s2.slotStatus);     // 交换开/关/占用状态
    std::swap(s1.computer,       s2.computer);       // 交换电脑标志
    std::swap(s1.computerType,   s2.computerType);   // 交换电脑难度
    std::swap(s1.handicap,       s2.handicap);       // 交换生命值设定

    // [B] 以下属性不要交换，保留在原槽位上：
    // s1.team  vs s2.team   (队伍必须固定在槽位上)
    // s1.color vs s2.color  (颜色通常固定在槽位上)
    // s1.race  vs s2.race   (DotA中 1-5是暗夜, 6-10是不死，必须固定)

    // 6. 打印日志
    // s1.team 是 quint8，直接 arg() 会变成不可见字符或导致崩溃
    LOG_SLOT_INFO(QString("🔄 [Slot] 交换完成: %1 (Team %2) <-> %3 (Team %4)")
                  .arg(slot1)
                  .arg((int)s1.team)
                  .arg(slot2)
                  .arg((int)s2.team));

    // 7. 广播准备状态
    syncPlayerReadyStates();

    // 8. 广播槽位信息
    broadcastSlotInfo();
}

int Client::getSlotIndexByPid(quint8 pid) const
{
    if (pid == 0) {
        LOG_ROOM_FIND("🔍 [槽位查找] 传入的 PID 为 0 (非法 ID)");
        return -1;
    }

    for (int i = 0; i < m_gameSlots.size(); ++i) {
        if (m_gameSlots[i].pid == pid) {
            return i;
        }
    }

    LOG_ROOM_FIND(QString("🔍 [槽位查找] 未在物理槽位中找到 PID 为 %1 的槽位 (当前槽位总数: %2)")
                      .arg(pid).arg(m_gameSlots.size()));
    return -1;
}

quint8 Client::getHumanCount() const
{
    int count = 0;
    for (const auto &slot : qAsConst(m_gameSlots)) {
        if (slot.slotStatus == Occupied &&
            slot.computer == Human &&
            slot.pid != 0 &&
            slot.pid != m_botPid)
        {
            count++;
        }
    }

    if (count == 0) {
        LOG_ROOM_FIND("🔍 [真人统计] 当前房间真人玩家数量为 0");
    }
    return count;
}

quint8 Client::findFreePid() const
{
    for (quint8 pid = 1; pid <= m_maxPlayers + 1; ++pid) {
        if (pid == m_botPid) continue;
        if (m_players.contains(pid)) continue;
        bool usedInSlot = false;
        for (const auto &slot : m_gameSlots) {
            if (slot.pid == pid) {
                usedInSlot = true;
                break;
            }
        }

        if (!usedInSlot) {
            return pid;
        }
    }

    LOG_ROOM_FIND(QString("🔍 [分配失败] 可用 PID 池已耗尽 (MaxPlayers: %1, 当前玩家数: %2)")
                      .arg(m_maxPlayers).arg(m_players.size()));
    return 0;
}

quint8 Client::getPidBySocket(QTcpSocket *socket) const
{
    if (!socket) {
        LOG_ROOM_FIND("🔍 [查找失败] 传入的 Socket 为空指针");
        return 0;
    }

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.value().socket == socket) {
            return it.key();
        }
    }

    LOG_ROOM_FIND(QString("🔍 [查找失败] 未在房间内找到对应 Socket (0x%1) 的玩家，来源: %2:%3")
                      .arg(reinterpret_cast<quintptr>(socket), 0, 16)
                      .arg(socket->peerAddress().toString())
                      .arg(socket->peerPort()));
    return 0;
}

quint8 Client::getPidByClientId(const QString &clientId) const
{
    if (clientId.isEmpty()) {
        LOG_ROOM_FIND("🔍 [查找失败] 传入的 ClientId 为空");
        return 0;
    }

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.value().clientId == clientId) {
            return it.key();
        }
    }

    LOG_ROOM_FIND(QString("🔍 [查找失败] 房间 [%1] 内未找到 ClientId 为 [%2] 的玩家 (当前玩家数: %3)")
                      .arg(m_gameCreateInfo.roomName, clientId).arg(m_players.size()));
    return 0;
}

quint8 Client::getPidByUserName(const QString &userName) const
{
    if (userName.isEmpty()) {
        LOG_ROOM_FIND("🔍 [查找失败] 传入的 UserName 为空");
        return 0;
    }

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.value().name.compare(userName, Qt::CaseInsensitive) == 0) {
            return it.key();
        }
    }

    LOG_ROOM_FIND(QString("🔍 [查找失败] 房间 [%1] 内未找到用户名为 [%2] 的玩家")
                      .arg(m_gameCreateInfo.roomName, userName));
    return 0;
}

quint8 Client::getPidByClientIdAndUserName(const QString &clientId, const QString &userName) const
{
    if (clientId.isEmpty() && userName.isEmpty()) {
        LOG_ROOM_FIND("🔍 [查找失败] 双条件检索参数均为空");
        return 0;
    }

    // 1. 优先尝试双条件完全一致
    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        const PlayerData &player = it.value();
        if (!clientId.isEmpty() && !userName.isEmpty()) {
            if (player.clientId == clientId && player.name.compare(userName, Qt::CaseInsensitive) == 0) {
                return it.key();
            }
        }
    }

    // 2. 如果房间内某玩家的 ClientId 为空，但用户名完全匹配，依然视为同一人！
    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        const PlayerData &player = it.value();
        if (!userName.isEmpty() && player.name.compare(userName, Qt::CaseInsensitive) == 0) {
            LOG_ROOM_FIND(QString("🔍 [降级匹配成功] 通过用户名锁定玩家: %1 (PID: %2)").arg(userName).arg(it.key()));
            return it.key();
        }
    }

    // 3. 再次降级：通过 ClientId 匹配
    if (!clientId.isEmpty()) {
        for (auto it = m_players.begin(); it != m_players.end(); ++it) {
            if (it.value().clientId == clientId) {
                return it.key();
            }
        }
    }

    return 0;
}

QStringList Client::getClientIdsInRoom() const
{
    LOG_INFO(QString("🔍 [成员查找] 目标房间: [%1]").arg(m_gameCreateInfo.roomName));
    QSet<QString> clientIds;

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.key() == m_botPid) continue; // 跳过机器人自身
        const PlayerData &pd = it.value();
        if (!pd.clientId.isEmpty()) {
            clientIds.insert(pd.clientId);
        }
    }

    QStringList result = clientIds.values();
    if (result.isEmpty()) {
        LOG_ROOM_FIND(QString("🔍 [成员查找] 房间 [%1] 内无任何在线有效 ClientId (当前玩家数: %2)")
                          .arg(m_gameCreateInfo.roomName).arg(m_players.size()));
    } else {
        LOG_ROOM_FIND(QString("│   └─ ✅ 检索完成: 汇总 %1 个有效推送目标 -> [%2]")
                     .arg(result.size()).arg(result.join(", ")));
    }

    return result;
}

QString Client::getUserNameBySocket(QTcpSocket *socket) const
{
    if (!socket) {
        LOG_ROOM_FIND("🔍 [查找失败] 传入的 Socket 为空指针");
        return QString();
    }

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.value().socket == socket) {
            return it.value().name;
        }
    }

    LOG_ROOM_FIND(QString("🔍 [查找失败] 未找到 Socket (0x%1) 对应的用户名 (来源: %2:%3)")
                      .arg(reinterpret_cast<quintptr>(socket), 0, 16)
                      .arg(socket->peerAddress().toString())
                      .arg(socket->peerPort()));
    return QString();
}

QString Client::getPlayerNameByPid(quint8 pid) const
{
    if (pid == 0) {
        LOG_ROOM_FIND("🔍 [查找失败] 传入的 PID 为 0");
        return QString("");
    }

    auto it = m_players.constFind(pid);
    if (it != m_players.constEnd()) {
        return it.value().name;
    }

    LOG_ROOM_FIND(QString("🔍 [查找失败] 房间 [%1] 内未找到 PID 为 %2 的玩家")
                      .arg(m_gameCreateInfo.roomName).arg(pid));
    return QString("");
}

QMap<int, QString> Client::getDotaPlayerNameMap() const
{
    QMap<int, QString> map;
    for (const auto &slot : m_gameSlots) {
        if (slot.pid == 0 || slot.pid == m_botPid) continue;
        auto it = m_players.constFind(slot.pid);
        if (it == m_players.constEnd()) continue;
        const QString &pName = it.value().name;
        if (pName.isEmpty() || pName.compare(QLatin1String("Computer"), Qt::CaseInsensitive) == 0) continue;
        if (slot.color > 0) {
            map.insert(static_cast<int>(slot.color), pName);
        }
        map.insert(static_cast<int>(slot.pid), pName);
    }
    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.key() == m_botPid) continue;
        const QString &pName = it.value().name;
        if (pName.isEmpty() || pName.compare(QLatin1String("Computer"), Qt::CaseInsensitive) == 0) continue;
        if (!map.contains(static_cast<int>(it.key()))) {
            map.insert(static_cast<int>(it.key()), pName);
        }
    }
    return map;
}

QTextCodec* Client::getCodecBySocket(QTcpSocket *socket) const
{
    QTextCodec *defaultCodec = QTextCodec::codecForName("Windows-1252");

    if (!socket) {
        LOG_ROOM_FIND("🔍 [查找失败] 传入的 Socket 为空指针，返回默认 Windows-1252");
        return defaultCodec;
    }

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.value().socket == socket) {
            return it.value().codec ? it.value().codec : defaultCodec;
        }
    }

    LOG_ROOM_FIND(QString("🔍 [查找失败] 未找到 Socket (0x%1) 对应的编解码器，回退至 Windows-1252")
                      .arg(reinterpret_cast<quintptr>(socket), 0, 16));
    return defaultCodec;
}

QString Client::getClientIdByPid(quint8 pid) const
{
    if (pid == 0) {
        LOG_ROOM_FIND("🔍 [查找失败] 传入的 PID 为 0");
        return QString();
    }

    auto it = m_players.constFind(pid);
    if (it != m_players.constEnd()) {
        return it.value().clientId;
    }

    LOG_ROOM_FIND(QString("🔍 [查找失败] 房间 [%1] 内未找到 PID 为 %2 的玩家客户端")
                      .arg(m_gameCreateInfo.roomName).arg(pid));
    return QString();
}

QTextCodec* Client::getCodecByPid(quint8 pid) const
{
    QTextCodec *defaultCodec = QTextCodec::codecForName("Windows-1252");

    if (m_players.contains(pid)) {
        QTextCodec *pCodec = m_players.value(pid).codec;
        return pCodec ? pCodec : defaultCodec;
    }

    LOG_ROOM_FIND(QString("🔍 [查找失败] 未找到 PID %1 的编解码器，回退至 Windows-1252").arg(pid));
    return defaultCodec;
}

quint8 Client::getHostPid() const
{
    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it.value().isVisualHost) return it.key();
    }

    LOG_ROOM_FIND(QString("🔍 [查找失败] 房间 [%1] 当前没有标记为 isVisualHost 的玩家")
                      .arg(m_gameCreateInfo.roomName));
    return 0;
}

bool Client::isSlotOccupied(int slotIndex) const {
    int idx = slotIndex - 1;
    if (idx < 0 || idx >= m_gameSlots.size()) return false;
    return m_gameSlots[idx].slotStatus == Occupied;
}

QString Client::getSlotInfoString() const
{
    // 格式化为 (占用/总数)
    return QString("(%1/%2)").arg(getOccupiedSlots()).arg(getTotalSlots());
}

QHash<quint8, PlayerData> Client::getPlayers() const
{
    return m_players;
}

quint8 Client::getBotPid() const
{
    return m_botPid;
}

QString Client::getHostName() const
{
    return m_gameCreator;
}

// =========================================================
// 13. 玩家辅助函数
// =========================================================

bool Client::isSoloMode() const
{
    return m_isSoloMode;
}

bool Client::isGameUnderway() const
{
    return m_gameStarted || (m_gameStartCutdownTimer && m_gameStartCutdownTimer->isActive());
}

bool Client::isEveryoneReadyInGame() const
{
    const QHash<quint8, PlayerData> &players = getPlayers();
    bool everyoneIsReadyInGame = true;

    LOG_CMD_START("--------------------------------------------------");
    LOG_CMD_START(QString("🔍 [就绪检查] 开始核对房间玩家的真实连接状态 (总人数: %1)...").arg(players.size()));

    int index = 0;
    int total = players.size();

    for (auto it = players.constBegin(); it != players.constEnd(); ++it) {
        index++;
        bool isLast = (index == total);
        QString prefix = isLast ? " └─ " : " ├─ ";

        quint8 pid = it.key();
        const PlayerData &player = it.value();
        QString playerName = player.name.isEmpty() ? "空" : player.name;

        // 1. 跳过 Bot 自身
        if (pid == getBotPid()) {
            LOG_CMD_START(QString("%1👤 [PID: %2] %3 - (机器人本体, 跳过核对)")
                          .arg(prefix).arg(pid).arg(playerName));
            continue;
        }

        // 2. 检查玩家状态
        bool isPlayerReady = true;
        QString statusDetail = "已就绪";

        if (player.joinSource == Launcher) {
            if (!player.isRealConnection) {
                isPlayerReady = false;
                everyoneIsReadyInGame = false;
                statusDetail = "未建立真实连接";
            } else {
                statusDetail = "已建立真实连接";
            }
        } else {
            statusDetail = QString("来源不是启动器 (%1), 默认放行").arg(joinSourceToString(player.joinSource));
        }

        // 3. 打印当前玩家节点
        QString statusIcon = isPlayerReady ? "✅" : "❌";
        LOG_CMD_START(QString("%1👤 [PID: %2] %3 - %4 %5")
                      .arg(prefix).arg(pid).arg(playerName, statusIcon, statusDetail));
    }

    // 4. 打印最终结论
    if (everyoneIsReadyInGame) {
        LOG_CMD_START(" 📊 [检查结论] ✅ 所有玩家均已准备完毕，符合启动条件！");
    } else {
        LOG_CMD_START(" 📊 [检查结论] ❌ 存在未建立真实连接的玩家，拦截启动！");
    }
    LOG_CMD_START("--------------------------------------------------");

    return everyoneIsReadyInGame;
}

bool Client::isStartSequenceLocked() const
{
    return !m_isLaunching || isGameUnderway();
}

bool Client::isLocal() const
{
    return m_isLocal;
}

bool Client::isHostJoined() const
{
    if (m_gameCreator.isEmpty()) {
        return false;
    }

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.value().name.compare(m_gameCreator, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

bool Client::isVisualHostSend(quint8 pid) const
{
    if (m_players.contains(pid)) {
        return m_players[pid].isVisualHost;
    }
    return false;
}

bool Client::isMapCommand(const QString &message) const
{
    static const QStringList validCommands = {
        "-ap", "-cm", "-rd", "-sd", "-ar", "-xl", "-apomnpdu", "-solo"
    };

    QString cmdLower = message.trimmed().toLower();

    for (const QString &validCmd : validCommands) {
        if (cmdLower.startsWith(validCmd)) {
            LOG_CMD_MAP(QString("🔍 [指令校验] 匹配成功: [%1] | 规则: %2").arg(cmdLower, validCmd));
            return true;
        }
    }

    LOG_CMD_MAP(QString("🔍 [指令校验] 非地图指令/跳过匹配: [%1]").arg(cmdLower));
    return false;
}

bool Client::isOwner(const QString &senderClientId) const
{
    bool isMatched = !m_gameCreateInfo.clientId.isEmpty() && (m_gameCreateInfo.clientId == senderClientId);

    if (isMatched) {
        LOG_INFO(QString("🛡 [鉴权成功] 确认 ClientId: [%1] 为 Bot-%2 的合法拥有者").arg(senderClientId).arg(m_gameCreateInfo.botId));
    } else {
        if (!m_gameCreateInfo.clientId.isEmpty()) {
            LOG_WARNING(QString("🛡 [鉴权拒绝] 身份核对不一致 (Bot-%1)").arg(m_gameCreateInfo.botId));
            LOG_INFO(QString("│   ├─ 🏠 所在房间: [%1]").arg(m_gameCreateInfo.roomName));
            LOG_INFO(QString("│   ├─ 👑 记录主人: %1 (ClientId: %2)").arg(m_gameCreateInfo.hostName, m_gameCreateInfo.clientId));
            LOG_INFO(QString("│   └─ 🚫 请求来源: %1").arg(senderClientId));
        } else {
            LOG_INFO(QString("🛡 [鉴权跳过] 房间当前暂无绑定的所有者 ClientId (Bot-%1)").arg(m_gameCreateInfo.botId));
        }
    }

    return isMatched;
}

void Client::setMatchRoster(QStringList clientIds, QStringList userNames, QList<int> slotIndexes)
{
    m_matchRoster.clear();
    const int count = qMin(clientIds.size(), slotIndexes.size());
    for (int i = 0; i < count; ++i) {
        MatchRosterLock lock;
        lock.clientId = clientIds.at(i);
        lock.userName = userNames.value(i);
        lock.slot = slotIndexes.at(i);
        m_matchRoster.append(lock);
    }
    m_matchRosterActive = !m_matchRoster.isEmpty();
    LOG_CMD_JOIN(QString("匹配名单已锁定，共 %1 人").arg(m_matchRoster.size()));
}

void Client::clearMatchRoster()
{
    m_matchRoster.clear();
    m_matchRosterActive = false;
}

int Client::matchSlotIndexFor(const QString &clientId, const QString &userName) const
{
    for (const MatchRosterLock &lock : m_matchRoster) {
        if (!clientId.isEmpty() && lock.clientId.compare(clientId, Qt::CaseInsensitive) == 0) {
            return lock.slot;
        }
    }
    for (const MatchRosterLock &lock : m_matchRoster) {
        if (!userName.isEmpty() && lock.userName.compare(userName, Qt::CaseInsensitive) == 0) {
            return lock.slot;
        }
    }
    return -1;
}

void Client::initBotPlayerData()
{
    PlayerData bot;
    bot.pid                 = m_botPid;
    bot.name                = m_botDisplayName;
    bot.socket              = nullptr;
    bot.isFinishedLoading   = true;
    bot.isDownloadStart     = false;
    bot.isReady             = true;
    bot.language            = "en";
    bot.extIp               = QHostAddress("0.0.0.0");
    bot.intIp               = QHostAddress("0.0.0.0");

    m_players.insert(bot.pid, bot);

    LOG_INFO(QString("🤖 Host Bot 注册完成 (PID: 2) | 状态: 自动就绪 | 显示名: %1").arg(m_botDisplayName));
}

void Client::checkAllPlayersLoaded()
{
    if (m_gameTickTimer->isActive() || m_startLagFinishedTimer->isActive()) return;

    bool allReady = true;

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it.key() == m_botPid) continue;
        if (!it.value().isFinishedLoading) {
            allReady = false;
            break;
        }
    }

    if (allReady && m_players.size() > 1)
    {
        LOG_CMD_START("🏁 [全员就绪] 触发一次性同步广播...");

        QList<quint8> targetPids;

        for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
            quint8 pid = it.key();
            if (pid != m_botPid) {
                targetPids.append(pid);
            }
        }

        for (quint8 pid : targetPids) {
            QByteArray playerLoadedPacket = createW3GSPlayerLoadedPacket(pid);
            broadcastPacket(playerLoadedPacket, 0);
        }
        m_gameStarted = true;
        m_startLagFinishedTimer->start(m_gameStartLag);
        LOG_CMD_START(QString("│   └─ ⏳ 动作: 启动 StartLag 缓冲计时器 (%1 ms)...").arg(m_gameStartLag));
    }
}

ErrorCode Client::checkStartCondition(quint8 &current, quint8 &required, const QString &clientId, bool isRunningDebugMode)
{
    // 1. 状态检查
    LOG_CMD_START("│   ├─ 🔍 检查游戏状态...");
    if (m_gameStarted) {
        LOG_CMD_START("│   └─ ❌ [条件检查-拦截] 游戏已经开始，忽略启动请求");
        return ERR_UNKNOWN;
    }

    // 2. 权限检查
    LOG_CMD_START(QString("│   ├─ 🛡 校验操作权限 (请求者: %1)...").arg(clientId));
    if (!isOwner(clientId)) {
        LOG_CMD_START("│   └─ ❌ [条件检查-拦截] 非房主操作，拒绝启动");
        return ERR_PERMISSION_DENIED;
    }

    // 3. 统计玩家槽位
    LOG_CMD_START("│   ├─ 👥 正在统计玩家槽位分布与准备状态...");
    int sentinelHumans = 0;
    int scourgeHumans = 0;
    bool allReady = true;
    QStringList unreadyNames;

    const QVector<GameSlot> &gameSlots = getGameSlots();
    const QHash<quint8, PlayerData> &playerDataMap = getPlayers();

    for (const GameSlot &slot : gameSlots) {
        if (slot.slotStatus == Occupied && slot.computer == Human && slot.pid != 0 && slot.pid != getBotPid()) {
            if (slot.team == 0) sentinelHumans++;
            else if (slot.team == 1) scourgeHumans++;

            if (playerDataMap.contains(slot.pid)) {
                if (!playerDataMap[slot.pid].isReady) {
                    allReady = false;
                    unreadyNames << getColoredTextByState(slot.pid, playerDataMap[slot.pid].name, true);
                }
            }
        }
    }

    current = sentinelHumans + scourgeHumans;

    if (isRunningDebugMode) {
        required = current;
        LOG_CMD_START("⚠ [条件检查] 调试模式：跳过启动条件检查");
        return ERR_OK;
    }

    QString mode = m_gameCreateInfo.gameMode.toLower();
    LOG_CMD_START(QString("│   ├─ 📊 统计结果: 模式[%1], 近卫[%2]人, 天灾[%3]人, 总有效玩家[%4]人")
                  .arg(mode).arg(sentinelHumans).arg(scourgeHumans).arg(current));

    // 4. 人数判定
    LOG_CMD_START("│   ├─ ⚖ 校验模式与人数要求...");
    if (mode.contains("solo")) {
        required = 2;
        if (sentinelHumans < 1 || scourgeHumans < 1) {
            LOG_CMD_START("│   └─ ❌ [条件检查-拦截] Solo模式需要对阵双方至少各有一人");
            MultiLangMsg msg;
            msg.add("zh_CN", "无法开始游戏。Solo模式需要对阵双方各就各位。")
                    .add("en", "Cannot start. Solo mode requires one player on each side.");
            broadcastChatMessage(msg);
            return ERR_NOT_ENOUGH_PLAYERS;
        }
    } else {
        required = getMaxPlayers();
        if (current < required) {
            LOG_CMD_START(QString("│   └─ ❌ [条件检查-拦截] 人数不足 (当前: %1, 所需: %2)").arg(current).arg(required));
            MultiLangMsg msg;
            msg.add("zh_CN", QString("无法开始。人数不足 (当前: %1, 所需: %2)").arg(current).arg(required))
                    .add("en", QString("Cannot start. Not enough players (Current: %1, Req: %2)").arg(current).arg(required));
            broadcastChatMessage(msg);
            return ERR_NOT_ENOUGH_PLAYERS;
        }
    }

    // 5. 准备状态判定
    LOG_CMD_START("│   ✅ 人数条件达成，正在核实全员准备状态...");
    if (!allReady) {
        LOG_CMD_START(QString("│   └─ ❌ [条件检查-拦截] 存在未准备玩家: %1").arg(unreadyNames.join(", ")));
        MultiLangMsg msg;
        QString namesText = unreadyNames.join(", ");
        msg.add("zh_CN", "无法开始，请等待以下玩家准备: " + namesText)
                .add("en", "Cannot start. Waiting for: " + namesText);
        broadcastChatMessage(msg);
        return ERR_PLAYERS_NOT_READY;
    }

    LOG_CMD_START("│   └─ 🎉 [条件检查-通过] 所有前置条件校验完毕，允许启动");
    return ERR_OK;
}

QByteArray Client::generatePlayerWhitelist()
{
    QStringList whitelistNames;
    const auto &players = getPlayers();
    for (auto it = players.constBegin(); it != players.constEnd(); ++it) {
        if (it.key() != getBotPid() && !it.value().name.isEmpty()) {
            whitelistNames << it.value().name;
        }
    }

    m_playerWhitelist = whitelistNames;

    QByteArray whitelistData = QJsonDocument(QJsonArray::fromStringList(whitelistNames)).toJson(QJsonDocument::Compact);

    LOG_CMD_START(QString("│   ├─ 📋 步骤 2.2:共提取 %1 名玩家数据 | JSON: %2")
                  .arg(whitelistNames.size())
                  .arg(QString::fromUtf8(whitelistData)));

    return whitelistData;
}

QHash<QString, QString> Client::captureLaunchSnapshot()
{
    QHash<QString, QString> userToClientIdMap;
    const auto &players = getPlayers();
    for (auto it = players.constBegin(); it != players.constEnd(); ++it) {
        if (it.key() == getBotPid()) continue;
        const PlayerData &playerData = it.value();
        if (!playerData.name.isEmpty() && !playerData.clientId.isEmpty()) {
            userToClientIdMap.insert(playerData.name.toLower(), playerData.clientId);
        }
    }
    return userToClientIdMap;
}

// =========================================================
// 14. 游戏内部数据
// =========================================================

void Client::setGameTickInterval(quint16 interval)
{
    if (interval < 10) interval = 10;
    if (interval > 100) interval = 100;

    if (m_gameTickInterval != interval) {
        m_gameTickInterval = interval;

        if (m_gameTickTimer) {
            m_gameTickTimer->setInterval(m_gameTickInterval);
        }

        LOG_CMD_LAT(QString("⚙ [设置时间] 游戏心跳间隔调整为: %1 ms").arg(m_gameTickInterval));
    }
}

quint16 Client::getGameTickInterval() const
{
    return m_gameTickInterval;
}

// =========================================================
// 15. 辅助工具函数
// =========================================================

bool Client::commandNeedInRoom(const QString &command)
{
    if (command.trimmed().isEmpty()) {
        return false;
    }

    // 1. 规整化指令：去前后空格、转小写，提取空格前的命令主体
    QString cmd = command.trimmed().toLower().section(' ', 0, 0);
    if (!cmd.startsWith('/')) {
        cmd.prepend('/');
    }

    // 2. 静态哈希表记录所有必须在房间内执行的指令
    static const QSet<QString> s_roomRequiredCommands = {
        "/unhost",       // 解散房间
        "/leave",        // 离开房间
        "/ready",        // 玩家准备
        "/unready",      // 取消准备
        "/swap",         // 交换槽位
        "/swapself",     // 槽位自刷新
        "/kick",         // 踢人
        "/rkick",        // 踢人
        "/ban",          // 封禁
        "/rban",         // 封禁
        "/close",        // 关闭槽位
        "/open",         // 打开槽位
        "/hold",         // 保留槽位
        "/comp",         // 添加电脑（仅调试模式）
        "/start",        // 开始游戏
        "/latency",      // 设置游戏延迟
        "/lat",          // 设置游戏延迟简写
        "/l",            // 设置游戏延迟简写
        "/mute",         // 房间全局/单人禁言
        "/unmute",       // 解除禁言
        "/swapall",      // 阵营一键互换/全员换位
        "/roomset"       // 房主热更新房间设置
    };

    return s_roomRequiredCommands.contains(cmd);
}

bool Client::commandNeedIsHost(const QString &command)
{
    if (command.trimmed().isEmpty()) {
        return false;
    }

    // 1. 规整化指令：去首尾空格、转小写，提取第一个空格前的命令主体
    QString cmd = command.trimmed().toLower().section(' ', 0, 0);
    if (!cmd.startsWith('/')) {
        cmd.prepend('/');
    }

    // 2. 静态哈希表记录所有必须拥有房主（Host）权限才能执行的指令
    static const QSet<QString> s_hostOnlyCommands = {
        "/unhost",       // 解散/撤销房间
        "/start",        // 开始游戏
        "/kick",         // 踢出玩家
        "/rkick",        // 踢出玩家
        "/ban",          // 封禁玩家
        "/rban",         // 封禁玩家
        "/close",        // 关闭槽位
        "/open",         // 开放槽位
        "/hold",         // 保留/锁槽位
        "/comp",         // 添加电脑（仅调试模式）
        "/latency",      // 设置游戏延迟
        "/lat",          // 设置游戏延迟简写
        "/l",            // 设置游戏延迟简写
        "/mute",         // 房间全局/单人禁言
        "/unmute",       // 解除禁言
        "/swapall",      // 阵营一键互换/全员换位
        "/roomset"       // 房主热更新房间设置
    };

    return s_hostOnlyCommands.contains(cmd);
}

QString Client::formatTime(qint64 msSinceEpoch)
{
    if (msSinceEpoch <= 0) {
        return "N/A";
    }
    return QDateTime::fromMSecsSinceEpoch(msSinceEpoch).toString("HH:mm:ss");
}

QString Client::joinSourceToString(JoinSource joinSource)
{
    switch (joinSource) {
    case Unknown:
        return "未知";
    case Launcher:
        return "启动器";
    case War3Client:
        return "魔兽争霸客户端";
    default:
        return QString("未知来源(0x%1)")
                .arg(QString::number(static_cast<int>(joinSource), 16).toUpper().rightJustified(2, '0'));
    }
}

QString Client::leaveReasonToString(LeaveReason leaveReason)
{
    switch (leaveReason) {
    case LEAVE_DISCONNECT:
        return "掉线(0x01)";
    case LEAVE_NORMAL:
        return "主动离开(0x08)";
    case LEAVE_KICKED:
        return "被踢出(0x0C)";
    case LEAVE_LOBBY:
        return "离开大厅(0x0D)";
    default:
        return QString("未知原因(0x%1)")
                .arg(QString::number(static_cast<int>(leaveReason), 16).toUpper().rightJustified(2, '0'));
    }
}

void Client::dumpPacket(const QByteArray &bytes)
{
    QString hex;
    QString ascii;
    for (int i = 0; i < bytes.size(); ++i) {
        uchar c = static_cast<uchar>(bytes.at(i));
        hex += QString("%1 ").arg(c, 2, 16, QChar('0')).toUpper();
        ascii += (c >= 32 && c <= 126) ? QChar(c) : QChar('.');
        if ((i + 1) % 16 == 0 || i == bytes.size() - 1) {
            int padding = (15 - (i % 16)) * 3;
            LOG_INFO(QString("      %1 %2 %3").arg(hex.leftJustified(hex.size() + padding), "|", ascii));
            hex.clear(); ascii.clear();
        }
    }
}

void Client::dumpPlayer(const PlayerData &playerData, Logger::LogLevel logLevel) const
{
    // 基础缩进
    QString cPrefix = "   ";

    // 1. 打印主节点
    Logger::logByLevel(logLevel, QString(" 👤 [PID: %1] %2 (Socket: %3)")
                       .arg(playerData.pid).arg(playerData.name.isEmpty() ? "空" : playerData.name,playerData.socket ? QString("0x%1").arg(reinterpret_cast<quintptr>(playerData.socket), 0, 16) : "NULL"));

    // 2. 基础身份与偏好
    Logger::logByLevel(logLevel, QString("%1├── 🆔 基础信息      : ClientId: %2 | 来源: %3 | 语言: %4")
                       .arg(cPrefix, playerData.clientId.isEmpty() ? "MISSING" : playerData.clientId, joinSourceToString(playerData.joinSource), playerData.language.isEmpty() ? "N/A" : playerData.language));

    // 3. 网络与端点信息
    Logger::logByLevel(logLevel, QString("%1├── 🌐 网络节点      : 外网: %2:%3 | 内网: %4:%5")
                       .arg(cPrefix, playerData.extIp.toString()).arg(playerData.extPort).arg(playerData.intIp.toString()).arg(playerData.intPort));

    // 4. 实时网络指标与吞吐
    Logger::logByLevel(logLevel, QString("%1├── 📊 吞吐与延迟    : 速度: %2 KB/s | 延迟: %3 ms | 窗口发送: %4 B | 本秒发送: %5 B")
                       .arg(cPrefix).arg(playerData.currentSpeedKBps, 0, 'f', 2).arg(playerData.currentLatency).arg(playerData.bytesSentInWindow).arg(playerData.bytesSentThisSecond));

    // 5. 地图/数据下载进度
    Logger::logByLevel(logLevel, QString("%1├── 💾 下载进度      : 偏移量(当前: %2 / 上次: %3) | 开始时间: %4 | 最后更新: %5")
                       .arg(cPrefix).arg(playerData.currentDownloadOffset).arg(playerData.lastDownloadOffset).arg(formatTime(playerData.downloadStartTime), formatTime(playerData.lastDownloadTime)));

    // 6. 状态标识集中展示
    Logger::logByLevel(logLevel, QString("%1├── 🚩 状态标识      : 主机:%2 | 准备:%3 | 真实连接:%4 | 下载中:%5 | 加载完毕:%6")
                       .arg(cPrefix, playerData.isVisualHost ? "是" : "否", playerData.isReady ? "是" : "否", playerData.isRealConnection ? "是" : "否", playerData.isDownloadStart ? "是" : "否", playerData.isFinishedLoading ? "是" : "否"));

    // 7. 时间戳与倒计时
    Logger::logByLevel(logLevel, QString("%1└── ⏱ 时间记录      : 准备倒计时: %2s (心跳: %3) | 加入时间: %4 | 读盘耗时: %5ms")
                       .arg(cPrefix).arg(playerData.readyCountdown).arg(formatTime(playerData.lastCountdownTick), formatTime(playerData.joinedTime)).arg(playerData.loadDurationMs));
}

void Client::dumpPlayers(Logger::LogLevel logLevel) const
{
    Logger::logByLevel(logLevel, "--------------------------------------------------");
    Logger::logByLevel(logLevel, QString("🌳 [玩家房间数据] 当前房间玩家数量: %1").arg(m_players.size()));

    if (m_players.isEmpty()) {
        LOG_ERROR(" └─ ⚠ 当前 m_players 容器为空，没有任何玩家数据！");
        Logger::logByLevel(logLevel, "--------------------------------------------------");
        return;
    }

    int index = 0;
    int total = m_players.size();

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        index++;
        bool isLastPlayer = (index == total);

        QString pPrefix = isLastPlayer ? " └─ " : " ├─ ";
        QString cPrefix = isLastPlayer ? "     " : " │   ";

        quint8 pid = it.key();
        const PlayerData &player = it.value();

        // 1. 打印主节点
        Logger::logByLevel(logLevel, QString("%1👤 [PID: %2] %3 (Socket: %4)")
                           .arg(pPrefix).arg(pid).arg(player.name.isEmpty() ? "空" : player.name, player.socket ? QString("0x%1").arg(reinterpret_cast<quintptr>(player.socket), 0, 16) : "NULL"));

        // 2. 基础身份与偏好
        Logger::logByLevel(logLevel, QString("%1├── 🆔 基础信息      : ClientId: %2 | 来源: %3 | 语言: %4")
                           .arg(cPrefix, player.clientId.isEmpty() ? "MISSING" : player.clientId, joinSourceToString(player.joinSource), player.language.isEmpty() ? "N/A" : player.language));

        // 3. 网络与端点信息
        Logger::logByLevel(logLevel, QString("%1├── 🌐 网络节点      : 外网: %2:%3 | 内网: %4:%5")
                           .arg(cPrefix, player.extIp.toString()).arg(player.extPort).arg(player.intIp.toString()).arg(player.intPort));

        // 4. 实时网络指标与吞吐
        Logger::logByLevel(logLevel, QString("%1├── 📊 吞吐与延迟    : 速度: %2 KB/s | 延迟: %3 ms | 窗口发送: %4 B | 本秒发送: %5 B")
                           .arg(cPrefix).arg(player.currentSpeedKBps, 0, 'f', 2).arg(player.currentLatency).arg(player.bytesSentInWindow).arg(player.bytesSentThisSecond));

        // 5. 地图/数据下载进度
        Logger::logByLevel(logLevel, QString("%1├── 💾 下载进度      : 偏移量(当前: %2 / 上次: %3) | 开始时间: %4 | 最后更新: %5")
                           .arg(cPrefix).arg(player.currentDownloadOffset).arg(player.lastDownloadOffset).arg(formatTime(player.downloadStartTime), formatTime(player.lastDownloadTime)));

        // 6. 状态标识集中展示
        Logger::logByLevel(logLevel, QString("%1├── 🚩 状态标识      : 主机:%2 | 准备:%3 | 真实连接:%4 | 下载中:%5 | 加载完毕:%6")
                           .arg(cPrefix, player.isVisualHost ? "是" : "否", player.isReady ? "是" : "否", player.isRealConnection ? "是" : "否", player.isDownloadStart ? "是" : "否", player.isFinishedLoading ? "是" : "否"));

        // 7. 时间戳与倒计时
        Logger::logByLevel(logLevel, QString("%1└── ⏱ 时间记录      : 准备倒计时: %2s (心跳: %3) | 加入时间: %4 | 读盘耗时: %5ms")
                           .arg(cPrefix).arg(player.readyCountdown).arg(formatTime(player.lastCountdownTick), formatTime(player.joinedTime)).arg(player.loadDurationMs));
    }
    Logger::logByLevel(logLevel, "--------------------------------------------------");
}

bool Client::bindToRandomPort()
{
    // 如果已经处于正常绑定状态，直接复用，防止端口发生漂移
    if (m_udpSocket && m_udpSocket->state() == QAbstractSocket::BoundState &&
        m_tcpServer && m_tcpServer->isListening() &&
        m_listenPort > 0)
    {
        return true;
    }

    if (m_udpSocket->state() != QAbstractSocket::UnconnectedState) m_udpSocket->close();
    if (m_tcpServer->isListening()) m_tcpServer->close();

    // 1. 设置默认随机范围
    quint16 portStart = 6113;
    quint16 portEnd = 7113;
    QString source = "默认列表";

    // 2. 尝试从配置文件读取自定义范围
    QString configPath = QCoreApplication::applicationDirPath() + "/config/war3bot.ini";
    if (QFile::exists(configPath)) {
        QSettings settings(configPath, QSettings::IniFormat);

        // 使用临时变量读取
        quint16 cfgStart = settings.value("bots/port_start", 6113).value<quint16>();
        quint16 cfgEnd = settings.value("bots/port_end", 7113).value<quint16>();

        // 基础逻辑校验：如果配置合法，才去覆盖默认的 portStart 和 portEnd
        if (cfgStart > 0 && cfgEnd > cfgStart) {
            portStart = cfgStart;
            portEnd = cfgEnd;
            source = "配置文件";
        } else {
            LOG_NET_PORT("│   ├─ ⚠ 配置文件中端口范围无效或缺失，回退使用默认范围");
        }
    }

    LOG_NET_PORT(QString("📡 [端口绑定] Bot-%1 准备随机监听...").arg(m_botUserName));
    LOG_NET_PORT(QString("│   ├─ 📚 范围来源: %1").arg(source));
    LOG_NET_PORT(QString("│   ├─ 📊 端口范围: %1 - %2").arg(portStart).arg(portEnd));
    if (m_controlPort > 0) {
        LOG_NET_PORT(QString("│   ├─ 🛡 规避端口: %1 (控制端口)").arg(m_controlPort));
    } else {
        LOG_NET_PORT("│   ├─ 🛡 规避端口: 无特定规避");
    }

    // 尝试绑定辅助函数 (带上尝试轮次日志)
    auto tryBind = [&](quint16 port, int attempts) -> bool {
        // 1. 绑定 UDP
        if (!m_udpSocket->bind(QHostAddress::AnyIPv4, port)) return false;

        // 2. 绑定 TCP
        if (!m_tcpServer->listen(QHostAddress::AnyIPv4, port)) {
            m_udpSocket->close();
            return false;
        }

        LOG_NET_PORT(QString("│   ✅ 协议绑定成功: UDP & TCP Port: %1 (第 %2 次尝试)").arg(port).arg(attempts));
        return true;
    };

    // 3. 在指定范围内尝试随机绑定
    for (int i = 0; i < 200; ++i) {
        quint16 port = QRandomGenerator::global()->bounded(portStart, portEnd + 1);

        if (m_controlPort > 0 && port == m_controlPort) {
            continue;
        }

        if (port == 6112) {
            continue;
        }

        if (isBlackListedPort(port)) continue;

        if (tryBind(port, i + 1)) {
            LOG_NET_PORT(QString("│   └─ 🚀 [端口就绪] 机器人端口已确认: %1").arg(port));
            m_listenPort = port;
            return true;
        }
    }

    LOG_ERROR(QString("│   └─ ❌ [绑定错误] 在范围 %1-%2 内尝试 200 次后均绑定失败").arg(portStart).arg(portEnd));
    return false;
}

QString Client::listenAddr() const
{
    return m_listenAddr;
}

void Client::getListenAddr(bool needLog)
{
    QString iniPath = getIniPath();
    bool isLocal = false;
    QString configuredAddr = "";

    // 1. 读取配置文件 [server] 节点
    if (QFile::exists(iniPath)) {
        QSettings settings(iniPath, QSettings::IniFormat);
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
        settings.setIniCodec("UTF-8");
#endif
        m_isLocal = settings.value("server/is_local", false).toBool();
        QString configuredAddr = settings.value("server/control_addr", "").toString().trimmed();
        if (!configuredAddr.isEmpty()) {
            m_controlAddr = configuredAddr;
            m_listenAddr = configuredAddr;
        }
        isLocal = settings.value("server/is_local", false).toBool();
        configuredAddr = settings.value("server/control_addr", "").toString().trimmed();
    }

    // 分支 A: 处于局域网测试模式 (is_local == true)
    if (isLocal) {
        // 已配置非回环地址时优先沿用；否则自动探测本机 IPv4
        QString localIp;
        if (!configuredAddr.isEmpty()
            && configuredAddr != QStringLiteral("127.0.0.1")
            && !configuredAddr.startsWith(QStringLiteral("127."))) {
            localIp = configuredAddr;
            if (needLog) {
                LOG_NET_DATA(QString("🏠 [本地模式] 沿用配置 control_addr: %1").arg(localIp));
            }
        } else {
            localIp = getLocalPrimaryIPv4();
            if (localIp.isEmpty()) {
                localIp = "127.0.0.1";
                if (needLog) {
                    LOG_WARNING("⚠ [本地模式] 未能检测到有效物理网卡，回退至 127.0.0.1");
                }
            }
            if (QFile::exists(iniPath) && configuredAddr != localIp) {
                QSettings settings(iniPath, QSettings::IniFormat);
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
                settings.setIniCodec("UTF-8");
#endif
                settings.setValue("server/control_addr", localIp);
                settings.sync();
                if (needLog) {
                    LOG_NET_DATA(QString("📝 [本地模式] control_addr 已自动修正并持久化写回: %1").arg(localIp));
                }
            }
        }

        m_listenAddr = localIp;
        m_controlAddr = localIp;

        if (needLog) {
            LOG_NET_DATA(QString("🏠 [本地模式] 局域网服务地址已锁定: %1").arg(m_listenAddr));
        }

        // 告知外界这是本地局域网地址
        emit addressChanged(true);
        return;
    }

    // 分支 B: 处于公网模式 (is_local == false)
    // 如果 INI 中已经明确配置了且非私有/回环 IP，直接使用
    if (!m_listenAddr.isEmpty() && !isPrivateOrLocalIp(m_listenAddr)) {
        emit addressChanged(false);
        return;
    }

    if (needLog) {
        LOG_NET_DATA("🌐 [外网探测] 开始异步获取公网 IP (多线路并发探测)...");
    }

    QNetworkAccessManager *manager = new QNetworkAccessManager(this);
    manager->setProxy(QNetworkProxy::NoProxy);

    QStringList apiUrls = {
        "http://ip.3322.net",
        "http://whatismyip.akamai.com",
        "http://ident.me",
        "https://api.ip.sb/ip"
    };

    auto pendingCount = QSharedPointer<int>::create(apiUrls.size());
    auto hasFinished = QSharedPointer<bool>::create(false);

    QTimer *timeoutTimer = new QTimer(manager);
    timeoutTimer->setSingleShot(true);
    timeoutTimer->start(5000);

    // 超时兜底回退
    connect(timeoutTimer, &QTimer::timeout, manager, [this, needLog, manager, hasFinished]() {
        if (*hasFinished) return;
        *hasFinished = true;

        if (needLog) LOG_WARNING("❌ [外网探测] 所有线路请求超时");

        QString finalIp = getLocalPrimaryIPv4();
        if (finalIp.isEmpty()) {
            finalIp = "127.0.0.1";
        }

        m_listenAddr = finalIp;
        emit addressChanged(true);
        manager->deleteLater();
    });

    // 并发请求各探测源
    for (const QString &url : apiUrls) {
        QNetworkRequest request((QUrl(url)));
        request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64)");
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

        QNetworkReply *reply = manager->get(request);

        connect(reply, &QNetworkReply::finished, manager, [this, reply, manager, pendingCount, hasFinished, needLog, url, iniPath]() {
            reply->deleteLater();

            if (*hasFinished) return;

            (*pendingCount)--;

            if (reply->error() == QNetworkReply::NoError) {
                QString out = QString::fromUtf8(reply->readAll()).trimmed();
                QHostAddress testAddr(out);

                if (!testAddr.isNull() && testAddr.protocol() == QAbstractSocket::IPv4Protocol) {
                    *hasFinished = true;

                    if (needLog) {
                        LOG_NET_DATA(QString("✅ [外网探测] 成功捕获公网 IP: %1 (最速响应: %2)").arg(out, url));
                    }

                    // 写入 INI 配置文件
                    QSettings settings(iniPath, QSettings::IniFormat);
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
                    settings.setIniCodec("UTF-8");
#endif
                    settings.setValue("server/control_addr", out);
                    settings.sync();

                    m_listenAddr = out;
                    m_controlAddr = out;
                    emit addressChanged(false);

                    manager->deleteLater();
                    return;
                }
            }

            if (*pendingCount == 0 && !(*hasFinished)) {
                *hasFinished = true;
                if (needLog) LOG_WARNING("❌ [外网探测] 所有探测线路均失败，回退至局域网");

                QString finalIp = getLocalPrimaryIPv4();
                if (finalIp.isEmpty()) finalIp = "127.0.0.1";

                m_listenAddr = finalIp;
                emit addressChanged(true);
                manager->deleteLater();
            }
        });
    }

    // 兜底保护
    if (m_listenAddr.isEmpty()) {
        m_listenAddr = m_isLocal ? getLocalPrimaryIPv4() : "127.0.0.1";
        if (m_listenAddr.isEmpty()) m_listenAddr = "127.0.0.1";
    }

    if (needLog) {
        LOG_NET_DATA(QString("📡 [Client 端点同步] 模式: %1 | 物理地址: %2 | 端口: %3")
                     .arg(m_isLocal ? "本地测试 (is_local=true)" : "公网运营 (is_local=false)", m_listenAddr)
                     .arg(m_listenPort));
    }

    // 瞬间发射信号，通知上层 Bot 与 Launcher 端点已就绪
    emit addressChanged(m_isLocal);
}

quint16 Client::listenPort() const
{
    return m_listenPort;
}

quint16 Client::getListenPort(bool needLog)
{
    if (!m_udpSocket || m_udpSocket->state() != QAbstractSocket::BoundState) {
        return 0;
    }

    if (needLog) {
        LOG_INFO("------------------------------------------");
        LOG_INFO("[端口探针] 正在为 Client 指令检索核心通信端口...");
    }

    // 1. 优先检索 UDP 套接字
    if (m_udpSocket && m_udpSocket->state() == QAbstractSocket::BoundState) {
        quint16 udpP = m_udpSocket->localPort();
        if (needLog) {
            LOG_INFO("├─ 📡 [命中] UDP 广播套接字处于 BoundState");
            LOG_INFO(QString("│  ├─ 通信协议: War3/UDP (用于游戏握手和同步)"));
            LOG_INFO(QString("│  └─ 本地端口: %1 (核心游戏端口)").arg(udpP));
            LOG_INFO(QString("└─ ✅ [选用] 返回机器人动态 UDP 端口: %1").arg(udpP));
        }
        return udpP;
    }

    // 2. 检索 TCP 会话套接字
    if (m_tcpSocket && m_tcpSocket->state() == QAbstractSocket::ConnectedState) {
        quint16 tcpP = m_tcpSocket->localPort();
        if (needLog) {
            LOG_INFO("├─ 📞 [命中] TCP 套接字处于 ConnectedState");
            LOG_INFO(QString("│  ├─ 通信协议: War3/TCP (用于 Session 数据流)"));
            LOG_INFO(QString("│  └─ 本地映射端口: %1").arg(tcpP));
            LOG_INFO(QString("└─ ⚠ [选用] UDP 无效，返回 TCP 本地分配端口: %1").arg(tcpP));
        }
        return tcpP;
    }

    // 3. 检测 TCP Server 端口
    if (m_tcpServer && m_tcpServer->isListening()) {
        quint16 serverP = m_tcpServer->serverPort();
        if (needLog) {
            LOG_INFO("├─ 🏢 [诊断] 监控到活跃的 TCP 管理服务端(Server)");
            LOG_INFO(QString("│  └─ 服务侦听端口: %1 (注意: 此为固定监听端口)").arg(serverP));
            LOG_INFO("│      ❗ 策略过滤: 已阻止返回该端口。魔兽客户端连接 6116 将会被防火墙拦截。");
        }
    }

    // 4. 全部失败
    if (needLog) {
        LOG_INFO("└─ ❌ [失败] 未能在 Client 中捕获任何有效的业务数据套接字");
    }
    return 0;
}

bool Client::isPrivateOrLocalIp(const QString &ipString)
{
    QHostAddress hostAddress(ipString);

    // 1. 过滤无效 IP
    if (hostAddress.isNull()) {
        return false;
    }

    // 2. 检查是否为回环地址 (127.0.0.1 或 IPv6 的 ::1)
    if (hostAddress.isLoopback()) {
        return true;
    }

    // 3. 提取 IPv4 地址数值进行位运算匹配
    if (hostAddress.protocol() == QAbstractSocket::IPv4Protocol)
    {
        quint32 ip = hostAddress.toIPv4Address();

        // 匹配 10.0.0.0 ~ 10.255.255.255 (A类局域网: 10.0.0.0/8)
        if ((ip & 0xFF000000) == 0x0A000000) {
            return true;
        }

        // 匹配 172.16.0.0 ~ 172.31.255.255 (B类局域网: 172.16.0.0/12)
        if ((ip & 0xFFF00000) == 0xAC100000) {
            return true;
        }

        // 匹配 192.168.0.0 ~ 192.168.255.255 (C类局域网: 192.168.0.0/16)
        if ((ip & 0xFFFF0000) == 0xC0A80000) {
            return true;
        }

        // 匹配 169.254.0.0 ~ 169.254.255.255 (APIPA 本地链路地址: 169.254.0.0/16)
        // 这是系统在 DHCP 失败时自动分配的地址，也属于无法路由到公网的私有地址
        if ((ip & 0xFFFF0000) == 0xA9FE0000) {
            return true;
        }
    }
    else if (hostAddress.protocol() == QAbstractSocket::IPv6Protocol)
    {
        QString ipv6Str = hostAddress.toString().toLower();
        // IPv6 唯一本地地址 (fc00::/7) 和 本地链路地址 (fe80::/10)
        if (ipv6Str.startsWith("fc") || ipv6Str.startsWith("fd") ||
                ipv6Str.startsWith("fe8") || ipv6Str.startsWith("fe9") ||
                ipv6Str.startsWith("fea") || ipv6Str.startsWith("feb")) {
            return true;
        }
    }

    // 如果以上都不满足，说明是公网 IP
    return false;
}

bool Client::isBlackListedPort(quint16 port)
{
    static const QSet<quint16> blacklist = {
        22, 53, 3478, 53820, 57289, 57290, 80, 443, 8080, 8443, 3389, 5900, 3306, 5432, 6379, 27017,
        6112 // 魔兽争霸 3 默认通信与监听端口，Bot 严禁占用以防本地冲突
    };
    return blacklist.contains(port);
}

quint32 Client::getMapCRC() const
{
    if (!m_war3Map.isValid()) {
        return 0;
    }

    return m_war3Map.getMapCRC();
}

void Client::syncPingsToLauncher()
{
    QHash<quint8, quint32> pingMap;
    const qint64 nowMonotonic = monotonicMilliseconds();

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it.key() == m_botPid) continue;
        const PlayerData &playerData = it.value();
        const qint64 pingAge = nowMonotonic - playerData.lastPingUpdateTime;
        const bool isFresh = playerData.lastPingUpdateTime > 0
                && pingAge >= 0
                && pingAge <= GAME_PING_STALE_TIMEOUT_MS;
        pingMap.insert(it.key(), isFresh ? playerData.currentLatency : 0);
    }

    qint64 now = QDateTime::currentMSecsSinceEpoch();
    static qint64 s_lastPingLogTime = 0;

    if (now - s_lastPingLogTime >= 5000) {
        s_lastPingLogTime = now;

        if (pingMap.isEmpty()) {
            LOG_SLOT_INFO("📡 [延迟同步] 房间内当前无真人玩家延迟记录");
        } else {
            LOG_SLOT_INFO(QString("┌─ 📡 [延迟同步] 同步全员延迟 (共 %1 名玩家):").arg(pingMap.size()));

            int idx = 0;
            int total = pingMap.size();

            for (auto it = pingMap.constBegin(); it != pingMap.constEnd(); ++it) {
                idx++;
                bool isLast = (idx == total);
                QString branch = isLast ? "└─ " : "├─ ";

                quint8 pid = it.key();
                quint32 ping = it.value();
                QString playerName = getPlayerNameByPid(pid);

                const bool hasFreshPing = ping > 0;
                LOG_SLOT_INFO(QString("│   %1👤 PID %2: %3 | ⚡ %4")
                                  .arg(branch)
                                  .arg(pid, -2)
                                  .arg(playerName.isEmpty() ? "未知玩家" : playerName, -12)
                                  .arg(hasFreshPing ? QString("%1 ms").arg(ping) : QStringLiteral("未知")));
            }
        }
    }

    emit gamePingsUpdated(pingMap);
}

void Client::updateCountdowns()
{
    if (isGameUnderway()) return;

    bool needSync = false;
    QList<quint8> pidsToKick;

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        PlayerData &playerData = it.value();

        if (it.key() == m_botPid || playerData.isVisualHost) continue;

        // 2026-11-24：调试模式（war3bot.ini [bots] debug_mode=true，本地联调）下，没有 ClientId 的玩家
        // （直接用魔兽客户端登录本地 bnetd 进房，没经过 Launcher 报备）收不到准备状态同步，
        // 10 秒内来不及在聊天框打 /ready 就会被误踢——这类玩家自动视为已准备，不倒计时、不踢。
        // 实测：TestUser02 这类账号在 Bot 的账号表里也登记成了机器人，会带 ClientId（「真实连接: 是」），
        // 只按「没有 ClientId」判断仍会被踢 → 调试模式下所有非房主玩家都自动视为已准备。
        if (!playerData.isReady && BotManager::instance()->isRunningDebugMode()) {
            playerData.isReady = true;
            needSync = true;
            LOG_CMD_READY(QString("✅ [调试模式] 玩家 [%1] (PID: %2, ClientId: %3)：自动视为已准备，不做 10 秒未准备踢出")
                          .arg(playerData.name).arg(playerData.pid)
                          .arg(playerData.clientId.isEmpty() ? QStringLiteral("无") : playerData.clientId));
            continue;
        }

        if (!playerData.isReady) {
            if (playerData.readyCountdown > 0) {
                playerData.readyCountdown--;
                needSync = true;
                if (playerData.readyCountdown == 4) {
                    MultiLangMsg msg;
                    QString cReady = coloredReady();
                    msg.add("zh_CN", QString("最后警告：请在 5 秒内输入 %1 准备，否则将被移除。").arg(cReady))
                            .add("en",    QString("Last warning: Please type %1 within 5s or you will be kicked.").arg(cReady));
                    sendChatMessage(msg, playerData.pid);
                }
            } else {
                pidsToKick.append(it.key());
            }
        }
    }

    if (needSync) {
        syncPlayerReadyStates();
    }

    // 踢出逻辑
    for (quint8 pid : pidsToKick) {
        if (m_players.contains(pid)) {
            PlayerData &playerData = m_players[pid];
            QString cName = coloredBlueText(playerData.name);

            MultiLangMsg kickMsg;
            kickMsg.add("zh_CN", QString("玩家 [%1] 因超时未准备，已被系统移除。").arg(cName))
                    .add("en", QString("Player [%1] was kicked for being idle (not ready).").arg(cName));

            // 广播给所有人，宣告位置空出
            broadcastChatMessage(kickMsg);

            if (playerData.socket) {
                playerData.socket->disconnectFromHost();
            }
        }
    }
}

void Client::syncPlayerReadyStates()
{
    if (m_gameStarted || (m_gameStartCutdownTimer && m_gameStartCutdownTimer->isActive())) {
        return;
    }

    QVariantMap syncMap;
    QList<PlayerData> playersToSync;
    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.key() != m_botPid) {
            playersToSync.append(it.value());
        }
    }

    QString modeTag = m_isLaunching ? " [启动模式-强制就绪]" : "";
    LOG_CMD_READY(QString("📡 [状态同步]%1 正在构建准备状态表 (玩家数: %2)...")
                  .arg(modeTag)
                  .arg(playersToSync.size()));

    int count = playersToSync.size();
    for (int i = 0; i < count; ++i) {
        const PlayerData &playerData = playersToSync[i];
        bool isLast = (i == count - 1);
        QString prefix = isLast ? "│   └─ " : "│   ├─ ";
        QString indent = isLast ? "       " : "│   │   ";

        QVariantMap pInfo;

        bool finalReady = m_isLaunching ? true : playerData.isReady;
        int finalCountdown = m_isLaunching ? 10 : playerData.readyCountdown;

        pInfo["r"] = finalReady;
        pInfo["c"] = finalCountdown;
        pInfo["pid"] = playerData.pid;
        pInfo["name"] = playerData.name;

        QString statusDesc;
        if (m_isLaunching) {
            statusDesc = playerData.socket == nullptr ? "🚀 转换中(待接管)" : "🚀 启动中(强制就绪)";
        } else {
            statusDesc = playerData.isReady ? "✅ 已就绪" : QString("⏳ 未准备 (%1s)").arg(playerData.readyCountdown);
        }

        LOG_CMD_READY(QString("%1[PID: %2] 状态: %3").arg(prefix).arg(playerData.pid, -2).arg(statusDesc));

        if (playerData.name.isEmpty()) {
            LOG_WARNING(QString("%1⚠  [警告] 玩家 PID %2 的名字为空！").arg(indent).arg(playerData.pid));
        } else {
            syncMap.insert(playerData.name, pInfo);
        }

        syncMap.insert(QString::number(playerData.pid), pInfo);
    }

    emit readyStateChanged(syncMap);
    LOG_CMD_READY(QString("   ✅ 同步完成。构建键值对: %1").arg(syncMap.size()));
}

void Client::checkRealConnection()
{
    if (isStartSequenceLocked()) return;

    bool allReady = true;
    QStringList waitingFor;

    // 1. 遍历所有非机器人的玩家
    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.key() == m_botPid) continue;

        const PlayerData &playerData = it.value();

        if (!playerData.isRealConnection) {
            allReady = false;
            waitingFor << playerData.name;
        }
    }

    // 2. 判定结果
    if (allReady) {
        LOG_CMD_JOIN("✅ [启动模式闭环] 房间内所有玩家魔兽进程已全部连入");
        LOG_CMD_JOIN("│   └─ 🚀 动作：立即关闭保护大门并下发游戏开始指令");
        m_allPlayersEntered = true;
        startGame();
    } else {
        LOG_CMD_JOIN(QString("⏳ [启动转换中] 仍有 %1 名玩家正在调起魔兽: %2")
                     .arg(waitingFor.size())
                     .arg(waitingFor.join(", ")));
    }
}

bool Client::hasPlayerByClientId(const QString &clientId) const {
    if (clientId.isEmpty()) return false;

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it.value().clientId == clientId) {
            // 如果 socket 是空，且游戏没开始，说明是正在启动魔兽的正常状态，不算残留
            if (it.value().socket == nullptr && !m_gameStarted) {
                continue;
            }
            return true;
        }
    }
    return false;
}

bool Client::hasPlayerByUserName(const QString &userName) const
{
    if (userName.isEmpty()) return false;

    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        if (it.value().name.compare(userName, Qt::CaseInsensitive) == 0) {
            // 如果 socket 是空，且游戏没开始，说明是正在启动魔兽的正常状态，不算残留
            if (it.value().socket == nullptr && !m_gameStarted) {
                continue;
            }
            return true;
        }
    }
    return false;
}

void Client::checkPlayerTimeout()
{
    // 1. 处于启动保护阶段时跳过
    if (m_isLaunching) {
        LOG_BOT_TIME("🛡 [超时监控] 当前处于启动保护期 (m_isLaunching == true)，跳过检测");
        return;
    }

    // 2. 倒计时进行中或游戏已开始跳过
    if (m_gameStartCutdownTimer->isActive() || m_gameStarted) {
        LOG_BOT_TIME(QString("🛡 [超时监控] 启动中/游戏中 -> 跳过检测 (倒计时运行: %1 | 游戏已开始: %2)")
                     .arg(m_gameStartCutdownTimer->isActive() ? "是" : "否", m_gameStarted ? "是" : "否"));
        return;
    }

    qint64 now = QDateTime::currentMSecsSinceEpoch();

    const double MIN_DOWNLOAD_SPEED     = 20.0;
    const qint64 GRACE_PERIOD           = 10000;
    const qint64 TIMEOUT_DOWNLOADING    = 60000; // 60秒
    const qint64 TIMEOUT_LOBBY_IDLE     = 10000; // 10秒

    QList<quint8> pidsToKick;

    // 房间内无玩家则直接返回
    if (m_players.isEmpty()) {
        return;
    }

    LOG_BOT_TIME(QString("┌─ ⏱ [超时监控巡检] 当前时间戳: %1 | 房间人数: %2 (大厅阈值: %3ms | 下载阈值: %4ms)")
                 .arg(now).arg(m_players.size()).arg(TIMEOUT_LOBBY_IDLE).arg(TIMEOUT_DOWNLOADING));

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        quint8 pid = it.key();
        PlayerData &playerData = it.value();

        // 排除 Bot 本身和视觉房主
        if (pid == m_botPid) {
            LOG_BOT_TIME(QString("│   ├─ 🤖 [PID: %1] %2 (机器人本体，跳过检查)").arg(pid).arg(playerData.name));
            continue;
        }
        if (playerData.isVisualHost) {
            LOG_BOT_TIME(QString("│   ├─ 👑 [PID: %1] %2 (房主特权，豁免超时)").arg(pid).arg(playerData.name));
            continue;
        }

        bool kick = false;
        QString reasonCategory = "";

        qint64 timeSinceLastResponse = now - playerData.lastResponseTime;
        qint64 timeSinceLastDownload = now - playerData.lastDownloadTime;

        // 详细记录该玩家的实时监控指标
        LOG_BOT_TIME(QString("│   ├─ 👤 [PID: %1] %2 | 准备状态: %3 | 真实连接: %4 | 下载中: %5")
                     .arg(pid)
                     .arg(playerData.name, playerData.isReady ? "✅ 已就绪" : "⏳ 未准备", playerData.isRealConnection ? "是" : "否", playerData.isDownloadStart ? "是" : "否"));

        LOG_BOT_TIME(QString("│   │   ├─ ⏱ 距上次响应: %1 ms (阈值: %2 ms) | 上次响应时间戳: %3")
                     .arg(timeSinceLastResponse)
                     .arg(TIMEOUT_LOBBY_IDLE)
                     .arg(playerData.lastResponseTime));

        // 分支 A: 正在下载地图
        if (playerData.isDownloadStart) {
            qint64 downloadDuration = now - playerData.downloadStartTime;
            LOG_BOT_TIME(QString("│   │   ├─ 💾 下载进度: %1/%2 B | 耗时: %3 ms | 当前速度: %4 KB/s")
                         .arg(playerData.currentDownloadOffset).arg(m_mapSize)
                         .arg(downloadDuration).arg(playerData.currentSpeedKBps, 0, 'f', 1));

            if (timeSinceLastDownload > TIMEOUT_DOWNLOADING) {
                kick = true;
                reasonCategory = QString("下载卡死 (距离上次分块接收: %1 ms > %2 ms)")
                                 .arg(timeSinceLastDownload).arg(TIMEOUT_DOWNLOADING);
            }

            // 宽限期过后检查下载速度
            if (downloadDuration > GRACE_PERIOD) {
                if (playerData.currentSpeedKBps < MIN_DOWNLOAD_SPEED) {
                    kick = true;
                    reasonCategory = QString("下载速度过慢 (当前: %1 KB/s < 最低限制: %2 KB/s)")
                                     .arg(playerData.currentSpeedKBps, 0, 'f', 1).arg(MIN_DOWNLOAD_SPEED);
                }
            }
        }
        // 分支 B: 大厅空闲/就绪等待
        else {
            // 如果玩家已经准备就绪，绝不能踢出！
            if (playerData.isReady) {
                // 已经准备，直接安全放行
                kick = false;
            } else {
                // 未准备玩家由 updateCountdowns() 中的 readyCountdown 统一倒计时处理
                // 这里的网络静默阈值至少应为 5 分钟以上，防止挂机
                const qint64 TIMEOUT_REAL_AFK = 300000;
                if (timeSinceLastResponse > TIMEOUT_REAL_AFK) {
                    kick = true;
                    reasonCategory = QString("房间大厅长时间挂机无响应 (距上次数据包: %1 ms)")
                            .arg(timeSinceLastResponse);
                }
            }
        }

        // 判定结果输出
        if (kick) {
            LOG_BOT_TIME(QString("│   │   └─ ❌ [判定踢出] 归因: %1").arg(reasonCategory));
            pidsToKick.append(pid);
        } else {
            LOG_BOT_TIME("│   │   └─ ✅ [状态安全] 本轮巡检通过");
        }
    }

    LOG_BOT_TIME(QString("└─ 🏁 [巡检结束] 本轮共标记待移除玩家: %1 人").arg(pidsToKick.size()));

    // 执行物理断开
    for (quint8 pid : pidsToKick) {
        if (m_players.contains(pid)) {
            PlayerData &playerData = m_players[pid];
            LOG_BOT_TIME(QString("🔌 [物理断开执行] 正在断开 PID %1 (%2) 的 Socket 连接 (Socket地址: 0x%3)")
                         .arg(pid).arg(playerData.name)
                         .arg(reinterpret_cast<quintptr>(playerData.socket), 0, 16));

            if (playerData.socket && playerData.pid != m_botPid) {
                playerData.socket->disconnectFromHost();
            }
        }
    }
}

void Client::writeIpToStreamWithLog(QDataStream &out, const QHostAddress &ip)
{
    // 1. 获取主机序的整数
    quint32 ipVal = ip.toIPv4Address();

    // 2. 转换为网络大端序
    quint32 networkOrderIp = qToBigEndian(ipVal);

    // 3. 使用 writeRawData 直接写入内存数据
    out.writeRawData(reinterpret_cast<const char*>(&networkOrderIp), 4);

    const quint8 *bytes = reinterpret_cast<const quint8*>(&networkOrderIp);
    LOG_INFO(QString("🔧 IP (HEX): %1 %2 %3 %4")
             .arg(bytes[0], 2, 16, QChar('0'))
             .arg(bytes[1], 2, 16, QChar('0'))
             .arg(bytes[2], 2, 16, QChar('0'))
             .arg(bytes[3], 2, 16, QChar('0')).toUpper());
}

QStringList Client::availableLocalIps() const
{
    QStringList physicalIps;
    QStringList virtualIps;

    foreach (const QNetworkInterface &interface, QNetworkInterface::allInterfaces()) {
        if (!(interface.flags() & QNetworkInterface::IsUp) ||
            !(interface.flags() & QNetworkInterface::IsRunning) ||
            (interface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }

        QString name = interface.humanReadableName().toLower();
        const bool isVirtual = (name.contains("vmware") || name.contains("virtual") ||
                          name.contains("vbox") || name.contains("vethernet") ||
                          name.contains("hyper-v") || name.contains("docker") ||
                          name.contains("wsl") || name.contains("veth") ||
                          name.contains("br-") || name.contains("tun") ||
                          name.contains("tap") || name.contains("singbox") ||
                          name.contains("clash") || name.contains("wireguard") ||
                          name.contains("wintun"));

        foreach (const QNetworkAddressEntry &entry, interface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                QString ip = entry.ip().toString();
                if (!ip.startsWith("127.") && !ip.startsWith("169.254.")) {
                    const bool entryVirtual = isVirtual
                        || ip.startsWith("172.17.")
                        || ip.startsWith("172.18.")
                        || ip.startsWith("172.19.");
                    if (entryVirtual) {
                        virtualIps << ip;
                    } else {
                        physicalIps << ip;
                    }
                }
            }
        }
    }

    auto sortFunc = [](const QString &a, const QString &b) {
        auto score = [](const QString &ip) -> int {
            if (ip.startsWith("192.168.")) return 100; // 最优先：常见局域网
            if (ip.startsWith("10."))      return 80;  // 物理网卡常见段（优先于代理 TUN）
            if (ip.startsWith("172.17.") || ip.startsWith("172.18.") || ip.startsWith("172.19."))
                return 10;                            // Docker / sing-box TUN 等
            if (ip.startsWith("172."))     return 40;
            return 30;
        };
        return score(a) > score(b);
    };

    std::sort(physicalIps.begin(), physicalIps.end(), sortFunc);
    std::sort(virtualIps.begin(), virtualIps.end(), sortFunc);

    QStringList result = physicalIps;
    result.append(virtualIps);
    return result;
}

QString Client::getLocalPrimaryIPv4() const
{
    QStringList candidates = availableLocalIps();
    if (!candidates.isEmpty()) {
        return candidates.first(); // 经过优先级排序后，第一个必定是 192.168 或最佳 IP！
    }
    return "127.0.0.1";
}

QUdpSocket *Client::getUdpSocket() const
{
    return m_udpSocket;
}

QString Client::getActivedMapCommand() const {
    return m_receivedMapCommand;
}

QString Client::getBnetPacketName(BNCSPacketID id)
{
    switch (id) {
    case SID_NULL:                   return "SID_NULL (空包)";
    case SID_STOPADV:                return "SID_STOPADV (停止广播)";
    case SID_GETADVLISTEX:           return "SID_GETADVLISTEX (房间列表响应)";
    case SID_ENTERCHAT:              return "SID_ENTERCHAT (进入聊天)";
    case SID_GETCHANNELLIST:         return "SID_GETCHANNELLIST (获取频道)";
    case SID_JOINCHANNEL:            return "SID_JOINCHANNEL (加入频道)";
    case SID_CHATCOMMAND:            return "SID_CHATCOMMAND (聊天命令)";
    case SID_CHATEVENT:              return "SID_CHATEVENT (聊天事件)";
    case SID_STARTADVEX3:            return "SID_STARTADVEX3 (创建房间)";
    case SID_PING:                   return "SID_PING (心跳)";
    case SID_LOGONRESPONSE:          return "SID_LOGONRESPONSE (登录响应-旧)";
    case SID_LOGONRESPONSE2:         return "SID_LOGONRESPONSE2 (登录响应-中)";
    case SID_NETGAMEPORT:            return "SID_NETGAMEPORT (游戏端口)";
    case SID_AUTH_INFO:              return "SID_AUTH_INFO (认证信息)";
    case SID_AUTH_CHECK:             return "SID_AUTH_CHECK (版本检查)";
    case SID_AUTH_ACCOUNTCREATE:     return "SID_AUTH_ACCOUNTCREATE (账号创建)";
    case SID_AUTH_ACCOUNTLOGON:      return "SID_AUTH_ACCOUNTLOGON (SRP登录请求)";
    case SID_AUTH_ACCOUNTLOGONPROOF: return "SID_AUTH_ACCOUNTLOGONPROOF (SRP登录验证)";
    default:                         return QString("UNKNOWN (0x%1)").arg(QString::number((int)id, 16).toUpper());
    }
}

QString Client::getCodecNameByLanguage(const QString &lang)
{
    // 简体中文
    if (lang == "zh_CN") return "GBK";

    // 繁体中文
    if (lang == "zh_TW") return "Big5";

    // 俄语、乌克兰语、保加利亚语 (西里尔字母)
    if (lang == "ru" || lang == "uk" || lang == "bg") return "Windows-1251";

    // 日语
    if (lang == "ja") return "Shift-JIS";

    // 韩语
    if (lang == "ko") return "CP949";

    // 中欧语言 (波兰、捷克、匈牙利、斯洛伐克)
    if (lang == "pl" || lang == "cs" || lang == "hu" || lang == "sk") return "Windows-1250";

    // 土耳其语
    if (lang == "tr") return "Windows-1254";

    // 阿拉伯语
    if (lang == "ar") return "Windows-1256";

    // 希伯来语
    if (lang == "he") return "Windows-1255";

    // 波罗的海语言 (拉脱维亚)
    if (lang == "lv") return "Windows-1257";

    // 西欧语言 (英语、西班牙、德语、法语、意大利、葡萄牙、丹麦、芬兰等)
    // 这是魔兽默认的 Latin-1 编码
    return "Windows-1252";
}

quint64 Client::calculateRamUsage(bool needLog) const
{
    // 1. 固定基准开销
    quint64 staticBytes = sizeof(Client);

    // 2. 底层网络通信套接字开销
    quint64 socketBytes = 0;
    if (m_tcpSocket) {
        socketBytes += sizeof(QTcpSocket) + MemoryMeasurer::measureHeap(m_tcpSocket);
    }
    if (m_udpSocket) {
        socketBytes += sizeof(QUdpSocket) + MemoryMeasurer::measureHeap(m_udpSocket);
    }
    if (m_tcpServer) {
        socketBytes += sizeof(QTcpServer);
    }

    quint64 playerSocketsBytes = MemoryMeasurer::measureHeap(m_playerSockets);
    for (QTcpSocket *pSocket : qAsConst(m_playerSockets)) {
        if (pSocket) {
            playerSocketsBytes += sizeof(QTcpSocket) + MemoryMeasurer::measureHeap(pSocket);
        }
    }

    quint64 playerBuffersBytes = MemoryMeasurer::measureHeap(m_playerBuffers);
    for (auto it = m_playerBuffers.constBegin(); it != m_playerBuffers.constEnd(); ++it) {
        playerBuffersBytes += MemoryMeasurer::measureHeap(it.value());
    }

    // 3. 大型资源块（含地图原始字节缓存；Client 新增大块成员必须在此登记）
    quint64 war3MapBytes = m_war3Map.calculateRamUsage();
    quint64 mapDataBytes = MemoryMeasurer::measureHeap(m_mapData);

    // 4. 动态容器与队列开销
    quint64 containerBytes = 0;
    containerBytes += MemoryMeasurer::measureHeap(m_gameSlots);
    containerBytes += MemoryMeasurer::measureHeap(m_actionQueue);
    for (const PlayerAction &action : qAsConst(m_actionQueue)) {
        containerBytes += MemoryMeasurer::measureHeap(action.data);
    }

    containerBytes += MemoryMeasurer::measureHeap(m_channelList);
    containerBytes += MemoryMeasurer::measureHeap(m_playerWhitelist);
    containerBytes += MemoryMeasurer::measureHeap(m_protectionClientIds);
    containerBytes += MemoryMeasurer::measureHeap(m_rejoinCooldowns);
    containerBytes += MemoryMeasurer::measureHeap(m_commandCooldowns);
    containerBytes += MemoryMeasurer::measureHeap(m_cooldownRules);
    containerBytes += MemoryMeasurer::measureHeap(m_actionConfirmMap);

    for (auto it = m_rejoinCooldowns.constBegin(); it != m_rejoinCooldowns.constEnd(); ++it) {
        containerBytes += MemoryMeasurer::measureHeap(it.key());
    }
    for (auto it = m_commandCooldowns.constBegin(); it != m_commandCooldowns.constEnd(); ++it) {
        containerBytes += MemoryMeasurer::measureHeap(it.key()) + MemoryMeasurer::measureHeap(it.value());
        for (auto jt = it.value().constBegin(); jt != it.value().constEnd(); ++jt) {
            containerBytes += MemoryMeasurer::measureHeap(jt.key());
        }
    }
    for (auto it = m_cooldownRules.constBegin(); it != m_cooldownRules.constEnd(); ++it) {
        containerBytes += MemoryMeasurer::measureHeap(it.key());
    }
    for (auto it = m_actionConfirmMap.constBegin(); it != m_actionConfirmMap.constEnd(); ++it) {
        containerBytes += MemoryMeasurer::measureHeap(it.key()) + MemoryMeasurer::measureHeap(it.value());
        for (const QString &s : it.value()) {
            containerBytes += MemoryMeasurer::measureHeap(s);
        }
    }
    for (const QString &s : m_protectionClientIds) {
        containerBytes += MemoryMeasurer::measureHeap(s);
    }
    containerBytes += MemoryMeasurer::measureHeap(m_matchRoster);
    for (const MatchRosterLock &lock : m_matchRoster) {
        containerBytes += MemoryMeasurer::measureHeap(lock.clientId) + MemoryMeasurer::measureHeap(lock.userName);
    }

    {
        QReadLocker locker(&m_preJoinLock);
        containerBytes += MemoryMeasurer::measureHeap(m_preJoinData);
        for (auto it = m_preJoinData.constBegin(); it != m_preJoinData.constEnd(); ++it) {
            const PreJoinData &pj = it.value();
            containerBytes += MemoryMeasurer::measureHeap(it.key())
                              + MemoryMeasurer::measureHeap(pj.hostName)
                              + MemoryMeasurer::measureHeap(pj.userName)
                              + MemoryMeasurer::measureHeap(pj.clientId);
        }
    }

    // 跨对象映射表 (仅统计哈希表自身与键字符串，值为外部对象指针)
    {
        QReadLocker locker(&m_botMapLock);
        containerBytes += MemoryMeasurer::measureHeap(m_ownerClientIdToBot)
                          + MemoryMeasurer::measureHeap(m_ownerHostNameToBot)
                          + MemoryMeasurer::measureHeap(m_memberClientIdToBot)
                          + MemoryMeasurer::measureHeap(m_memberUserNameToBot);
        for (auto it = m_ownerClientIdToBot.constBegin(); it != m_ownerClientIdToBot.constEnd(); ++it) containerBytes += MemoryMeasurer::measureHeap(it.key());
        for (auto it = m_ownerHostNameToBot.constBegin(); it != m_ownerHostNameToBot.constEnd(); ++it) containerBytes += MemoryMeasurer::measureHeap(it.key());
        for (auto it = m_memberClientIdToBot.constBegin(); it != m_memberClientIdToBot.constEnd(); ++it) containerBytes += MemoryMeasurer::measureHeap(it.key());
        for (auto it = m_memberUserNameToBot.constBegin(); it != m_memberUserNameToBot.constEnd(); ++it) containerBytes += MemoryMeasurer::measureHeap(it.key());
    }
    {
        QReadLocker locker(&m_ownerClientMapLock);
        containerBytes += MemoryMeasurer::measureHeap(m_ownerClientIdToClient)
                          + MemoryMeasurer::measureHeap(m_ownerHostNameToClient)
                          + MemoryMeasurer::measureHeap(m_ownerRoomNameToClient);
        for (auto it = m_ownerClientIdToClient.constBegin(); it != m_ownerClientIdToClient.constEnd(); ++it) containerBytes += MemoryMeasurer::measureHeap(it.key());
        for (auto it = m_ownerHostNameToClient.constBegin(); it != m_ownerHostNameToClient.constEnd(); ++it) containerBytes += MemoryMeasurer::measureHeap(it.key());
        for (auto it = m_ownerRoomNameToClient.constBegin(); it != m_ownerRoomNameToClient.constEnd(); ++it) containerBytes += MemoryMeasurer::measureHeap(it.key());
    }

    // 局内全量动作归档 (整场动作序列，随比赛时长持续增长)
    quint64 matchLogBytes = MemoryMeasurer::measureHeap(m_playerMatchLogs) + MemoryMeasurer::measureHeap(m_currentMatchId);
    for (auto it = m_playerMatchLogs.constBegin(); it != m_playerMatchLogs.constEnd(); ++it) {
        const PlayerMatchActionLog &ml = it.value();
        matchLogBytes += MemoryMeasurer::measureHeap(ml.matchId)
                         + MemoryMeasurer::measureHeap(ml.playerName)
                         + MemoryMeasurer::measureHeap(ml.clientId)
                         + MemoryMeasurer::measureHeap(ml.records);
        for (const ActionRecord &rec : ml.records) {
            matchLogBytes += MemoryMeasurer::measureHeap(rec.extra);
        }
    }
    containerBytes += matchLogBytes;

    // 5. 玩家列表动态开销
    quint64 playerMapBytes = MemoryMeasurer::measureHeap(m_players);
    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        const PlayerData &pd = it.value();
        playerMapBytes += MemoryMeasurer::measureHeap(pd.name);
        playerMapBytes += MemoryMeasurer::measureHeap(pd.clientId);
        playerMapBytes += MemoryMeasurer::measureHeap(pd.language);
        playerMapBytes += MemoryMeasurer::measureHeap(pd.pendingGamePingProbes);
    }

    // 6. 成员动态字符串
    quint64 strBytes = 0;
    strBytes += MemoryMeasurer::measureHeap(m_botDisplayName);
    strBytes += MemoryMeasurer::measureHeap(m_receivedMapCommand);
    strBytes += MemoryMeasurer::measureHeap(m_gameCreator);
    strBytes += MemoryMeasurer::measureHeap(m_war3ExePath);
    strBytes += MemoryMeasurer::measureHeap(m_stormDllPath);
    strBytes += MemoryMeasurer::measureHeap(m_gameDllPath);
    strBytes += MemoryMeasurer::measureHeap(m_dota683dPath);
    strBytes += MemoryMeasurer::measureHeap(m_currentMapPath);
    strBytes += MemoryMeasurer::measureHeap(m_lastLoadedMapPath);
    strBytes += MemoryMeasurer::measureHeap(m_serverAddr);
    strBytes += MemoryMeasurer::measureHeap(m_controlAddr);
    strBytes += MemoryMeasurer::measureHeap(m_listenAddr);
    strBytes += MemoryMeasurer::measureHeap(m_botUserName);
    strBytes += MemoryMeasurer::measureHeap(m_botPassWord);
    strBytes += MemoryMeasurer::measureHeap(m_gameConfig.roomName);
    strBytes += MemoryMeasurer::measureHeap(m_gameConfig.passWord);
    strBytes += MemoryMeasurer::measureHeap(m_gameCreateInfo.clientId);
    strBytes += MemoryMeasurer::measureHeap(m_gameCreateInfo.hostName);
    strBytes += MemoryMeasurer::measureHeap(m_gameCreateInfo.roomName);
    strBytes += MemoryMeasurer::measureHeap(m_gameCreateInfo.passWord);
    strBytes += MemoryMeasurer::measureHeap(m_gameCreateInfo.gameMode);
    strBytes += MemoryMeasurer::measureHeap(m_gameCreateInfo.mapName);
    strBytes += MemoryMeasurer::measureHeap(m_gameCreateInfo.mapPath);

    quint64 totalBytes = staticBytes + socketBytes + playerSocketsBytes + playerBuffersBytes
                         + war3MapBytes + mapDataBytes + containerBytes + playerMapBytes + strBytes;

    if (needLog) {
        auto logDetailTree = [&]() {
            LOG_APP_MEMORY(QString("│   ├── 📡 [Client 细分负载] 账号: %1 | 房间: [%2]")
                               .arg(m_botUserName.isEmpty() ? "未登录" : m_botUserName,
                                    m_gameCreateInfo.roomName.isEmpty() ? "大厅" : m_gameCreateInfo.roomName));
            LOG_APP_MEMORY(QString("│   │   ├─ 🧱 固有骨架: %1 B").arg(staticBytes));
            LOG_APP_MEMORY(QString("│   │   ├─ 🔌 自身链路: %1 B").arg(socketBytes));
            LOG_APP_MEMORY(QString("│   │   ├─ 👥 玩家套接字: %1 B").arg(playerSocketsBytes + playerBuffersBytes));
            LOG_APP_MEMORY(QString("│   │   ├─ 🗺 地图缓存: %1 B (War3Map=%2 + mapData=%3)")
                               .arg(war3MapBytes + mapDataBytes).arg(war3MapBytes).arg(mapDataBytes));
            LOG_APP_MEMORY(QString("│   │   ├─ 👤 玩家字典: %1 B").arg(playerMapBytes));
            LOG_APP_MEMORY(QString("│   │   ├─ 🎞 动作归档: %1 B").arg(matchLogBytes));
            LOG_APP_MEMORY(QString("│   │   └─ 📦 队列字符: %1 B").arg(containerBytes + strBytes - matchLogBytes));
        };
        logDetailTree();
    }

    return totalBytes;
}

QString Client::getRamUsageString(bool needLog) const
{
    quint64 ram = calculateRamUsage(needLog);
    return Bot::ramUsageToString(ram);
}

PreJoinData Client::getClientIdByPreJoinName(const QString &userName)
{
    PreJoinData preJoinData;
    if (userName.isEmpty()) {
        LOG_CMD_JOIN("⚠ [预报备加入] 失败：传入的玩家名称为空");
        return preJoinData;
    }

    QString lowerName = userName.toLower();
    QWriteLocker locker(&m_preJoinLock);

    if (m_preJoinData.contains(lowerName)) {
        preJoinData = m_preJoinData.take(lowerName);
        LOG_CMD_JOIN(QString("🎯 [预报备加入] 成功！玩家: %1 | 客户端: %2 | 来源: %3")
                     .arg(userName, preJoinData.clientId, joinSourceToString(preJoinData.joinSource)));
    } else {
        LOG_CMD_JOIN(QString("❌ [预报备加入] 失败：未找到玩家 '%1' 的预报备数据").arg(userName));
    }

    return preJoinData;
}

QString Client::getColoredText(const QString &text, const QString &colorHex)
{
    if (text.isEmpty()) return text;

    // 剥离可能已经存在的旧颜色标签，防止 |c...|r 嵌套导致颜色栈下溢出 r
    QString cleanText = text;
    cleanText.remove(QRegularExpression("\\|c[0-9a-fA-F]{8}", QRegularExpression::CaseInsensitiveOption));
    cleanText.remove(QRegularExpression("\\|r", QRegularExpression::CaseInsensitiveOption));
    return QString("|cff%1%2|r").arg(colorHex, cleanText);
}

QString Client::getColoredTextBySystem(const QString &text)
{
    return getColoredText(text, "00ff00");
}

QString Client::getColoredTextByState(const PlayerData &p, const QString &text, bool isPlayerName)
{
    if (isPlayerName && text.length() >= 15) return text;

    // 状态判定逻辑
    QString color = (p.isVisualHost || p.isReady) ? "00ff00" : "ff0000"; // 绿 或 红
    return getColoredText(text, color);
}

QString Client::getColoredTextByState(quint8 pid, const QString &text, bool isPlayerName)
{
    if (m_players.contains(pid)) {
        return getColoredTextByState(m_players[pid], text, isPlayerName);
    }
    return text;
}

QString Client::coloredGreenText(const QString &name) { return getColoredText(name, "00ff00"); }
QString Client::coloredBlueText(const QString &name) { return getColoredText(name, "0000ff"); }
QString Client::coloredRedText(const QString &name) { return getColoredText(name, "ff0000"); }
QString Client::coloredReady() { return getColoredText("/ready", "00ff00"); }
QString Client::coloredUnready() { return getColoredText("/unready", "ff0000"); }

QString Client::stripColorCode(const QString &text)
{
    if (text.isEmpty()) return text;

    // 正则表达式说明：
    // \\|c[0-9a-fA-F]{8} : 匹配 |c 及其后 8 位十六进制颜色码 (例如 |cff00ff00)
    // |                  : 或者
    // \\|r               : 匹配结束符 |r
    static QRegularExpression colorRegex("\\|c[0-9a-fA-F]{8}|\\|r", QRegularExpression::CaseInsensitiveOption);

    return QString(text).remove(colorRegex);
}

QString Client::extractCommand(const QString &command)
{
    if (command.isEmpty()) return "";

    QString name = command;

    if (name.startsWith('/')) {
        name = name.mid(1);
    }

    int spaceIdx = name.indexOf(' ');
    if (spaceIdx != -1) {
        name = name.left(spaceIdx);
    }

    return name.left(7).toLower().trimmed();
}

QString Client::socketErrorToString(QAbstractSocket::SocketError error, const QString &errorString) {
    switch (error) {
    case QAbstractSocket::RemoteHostClosedError:
        return "玩家客户端主动关闭了连接 (正常退出或者 Alt+F4)";
    case QAbstractSocket::NetworkError:
        return "底层网络错误";
    case QAbstractSocket::SocketTimeoutError:
        return "连接超时";
    case QAbstractSocket::ConnectionRefusedError:
        return "连接被拒绝";
    case QAbstractSocket::SocketResourceError:
        return "本地资源不足";
    case QAbstractSocket::SocketAccessError:
        return "访问权限不足";
    case QAbstractSocket::DatagramTooLargeError:
        return "数据包过大";
    case QAbstractSocket::AddressInUseError:
        return "地址已被占用";
    case QAbstractSocket::HostNotFoundError:
        return "未找到主机";
    case QAbstractSocket::UnsupportedSocketOperationError:
        return "不支持的操作";
    case QAbstractSocket::ProxyAuthenticationRequiredError:
        return "代理需要认证";
    case QAbstractSocket::SslHandshakeFailedError:
        return "SSL握手失败";
    case QAbstractSocket::UnfinishedSocketOperationError:
        return "操作未完成";
    case QAbstractSocket::ProxyConnectionRefusedError:
        return "代理拒绝连接";
    case QAbstractSocket::ProxyConnectionClosedError:
        return "代理连接关闭";
    case QAbstractSocket::ProxyConnectionTimeoutError:
        return "代理连接超时";
    case QAbstractSocket::ProxyNotFoundError:
        return "未找到代理";
    case QAbstractSocket::ProxyProtocolError:
        return "代理协议错误";
    case QAbstractSocket::OperationError:
        return "操作错误 (可能是 Socket 已被强制销毁)";
    case QAbstractSocket::SslInternalError:
        return "SSL内部错误";
    case QAbstractSocket::SslInvalidUserDataError:
        return "SSL无效用户数据";
    case QAbstractSocket::TemporaryError:
        return "临时性错误";
    case QAbstractSocket::UnknownSocketError:
    default:
        if (errorString.contains("Unknown error", Qt::CaseInsensitive) || errorString.isEmpty()) {
            return "正常断开 / 服务器主动断开";
        }
        return QString("其他错误 (Code: %1): %2").arg(error).arg(errorString);
    }
}

quint32 Client::ipToUint32(const QHostAddress &address) { return address.toIPv4Address(); }
quint32 Client::ipToUint32(const QString &ipAddress) { return QHostAddress(ipAddress).toIPv4Address(); }

// =========================================================
// 16. 主线程信号槽连接
// =========================================================

void Client::onClientSwapSlots(const Client *targetClient, const QString &clientId, const QString &userName, const int s1, const int s2)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    // 2. 鉴权：房间房主是不是自己
    bool owner = isOwner(clientId);

    // 3. 槽位运算
    quint8 myPid = getPidByUserName(userName);
    int myUserFriendlySlot = getSlotIndexByPid(myPid) + 1;

    bool involvesMe = (s1 == myUserFriendlySlot || s2 == myUserFriendlySlot);
    bool targetOccupied = (s1 == myUserFriendlySlot) ? isSlotOccupied(s2) : isSlotOccupied(s1);

    LOG_CMD_SWAP(QString("│   ├─ 槽位分析: 目标[%1 <-> %2], 玩家当前槽位[%3]").arg(s1).arg(s2).arg(myUserFriendlySlot));
    LOG_CMD_SWAP(QString("│   ├─ 权限校验: 房主=%1, 涉及自身=%2, 目标被占用=%3")
                 .arg(owner ? "是" : "否", involvesMe ? "是" : "否", targetOccupied ? "是" : "否"));

    bool permissionAllowed = owner || (involvesMe && !targetOccupied);

    // 4. 执行或拦截
    if (permissionAllowed) {
        swapSlots(s1, s2);
        LOG_CMD_SWAP(QString("│   └─ ✅ 执行成功: 槽位对调完成 (%1 <-> %2)").arg(s1).arg(s2));
    } else {
        QString reason = !involvesMe ? "只能交换自己" : "目标槽位已被占用";
        LOG_WARNING(QString("│   └─ 🚫 权限拒绝: 玩家 %1 %2").arg(userName, reason));

        LOG_INFO(QString("🚫 [指令拒绝序列] 捕捉到非法操作: /swap"));
        if (myPid != 0) {
            LOG_INFO(QString("│   ├─ 👤 目标确认: %1 (PID: %2)").arg(userName).arg(myPid));
            sendAccessDeniedMessage(myPid, "/swap");
        } else {
            LOG_INFO(QString("│   ├─ 👤 目标定位失败: ClientId [%1] 当前不在房间中").arg(clientId));
        }

        emit sendMessageToClient(clientId, S_C_ERROR, ERR_PERMISSION_DENIED);
        LOG_CMD_SWAP(QString("│   └─ 📡 平台同步: 已向客户端 %1 发送权限拒绝码").arg(clientId));
    }
}

void Client::onClientStartGame(const Client *targetClient, const QString &clientId, const QString &userName, const QString &roomName, const bool isRunningDebugMode)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    LOG_CMD_START(QString("🔍 [启动预检] Bot-%1 正在确认环境...").arg(m_gameCreateInfo.botId));

    // 2. 拦截：验证 userName 是否存在于玩家列表中
    const PlayerData *playerData = nullptr;
    const QHash<quint8, PlayerData> &playersMap = getPlayers();

    for (auto it = playersMap.constBegin(); it != playersMap.constEnd(); ++it) {
        if (it.value().name == userName) {
            playerData = &it.value();
            break;
        }
    }

    if (!playerData) {
        LOG_WARNING(QString("│   └─ ❌ 启动失败: 请求发起者 %1 不在当前房间玩家列表中").arg(userName));
        emit sendStartWar3(clientId, 0, ERR_NOT_IN_ROOM, 0, 0, QByteArray());
        dumpPlayers(Logger::LOG_CMD_START);
        return;
    }

    LOG_CMD_START(QString("│   ✅ 验证通过: 找到发起者 %1，当前状态如下:").arg(userName));
    dumpPlayer(*playerData, Logger::LOG_CMD_START);

    // 房间名不区分大小写
    if (m_gameCreateInfo.roomName.compare(roomName, Qt::CaseInsensitive) != 0) {
        LOG_WARNING(QString("│   └─ ❌ 启动失败: 房间名称不匹配 (本地记录: '%1' | 请求要求: '%2')")
                    .arg(m_gameCreateInfo.roomName, roomName));
        emit sendStartWar3(clientId, 0, ERR_NOT_IN_ROOM, 0, 0, QByteArray());
        return;
    }

    quint8 current = 0, required = 0;

    // 3. 检查启动条件
    LOG_CMD_START("│   ├─ 🛡 步骤 1: 执行 checkStartCondition...");
    ErrorCode errorCode = checkStartCondition(current, required, clientId, isRunningDebugMode);
    LOG_CMD_START(QString("│   ├─ 🛡 步骤 1: 完成，结果代码: %1").arg(errorCode));

    // 3.1 检查不通过
    if (errorCode != ERR_OK) {
        LOG_CMD_START("│   ├─ ⚠条件未满足: 发送失败回执并重置客户端按钮...");

        LOG_CMD_START(QString("│   ├─ 👥 获取到 %1 名玩家数据").arg(m_players.size()));

        for (auto it = m_players.begin(); it != m_players.end(); ++it) {
            const PlayerData &playerData = it.value();
            if (playerData.pid != getBotPid() && !playerData.clientId.isEmpty()) {
                LOG_CMD_START(QString("│   └─ 📤 通知用户重置: %1").arg(playerData.name));
                emit sendStartWar3(playerData.clientId, 0, errorCode, current, required, QByteArray());
            }
        }

        sendStartConditionFailedMessage(0, current, required);
        LOG_CMD_START("│   └─ 🏁 [启动预检-结束] 条件不通过，流程终止");
        return;
    }

    // 4. 生成白名单
    LOG_CMD_START("│   ├─ 📝 步骤 2.1: 正在生成玩家白名单...");
    QByteArray whitelist = generatePlayerWhitelist();

    // 5. 抓取快照
    LOG_CMD_START("│   ├─ 📸 步骤 3: 正在抓取启动快照...");
    QHash<QString, QString> userToClientIdMap = captureLaunchSnapshot();
    LOG_CMD_START(QString("│   ├─ 📸 步骤 3: 完成，快照包含 %1 名成员").arg(userToClientIdMap.size()));

    // 6. 同步快照给 Manager
    LOG_CMD_START("│   ├─ 📡 步骤 4: 发射抓取启动快照已完成信号...");
    emit launchSnapshotCaptured(m_gameCreateInfo.roomName, userToClientIdMap);
    LOG_CMD_START("│   ├─ 📡 步骤 4: 信号已发出");

    // 7. 执行启动
    LOG_CMD_START("│   └─ 🚀 步骤 5: 执行启动序列...");
    executeStartSequence(current, required, whitelist);
}

void Client::onClientRoomSlotCommand(const Client *targetClient, const QString &clientId, const QString &userName, const QString &command, const QString &text)
{
    if (targetClient && this != targetClient) return;
    // 注意：isStartSequenceLocked() 是「不在启动窗口里」（给替补用），这里要的是「正在启动 / 已开局」
    if (m_isLaunching || isGameUnderway()) {
        LOG_WARNING(QString("🛡 [槽位管理] 游戏已开始启动，忽略 %1 %2").arg(command, text));
        return;
    }
    const QStringList parts = text.split(' ', Qt::SkipEmptyParts);
    if (parts.isEmpty()) return;

    // /rban <槽位号|玩家名>：踢出并在本房间封禁（再加入直接拒绝）
    if (command == "/rban") {
        bool isNum = false;
        const int n = parts[0].toInt(&isNum);
        QString name = isNum ? QString() : parts.join(' ');
        if (isNum && n >= 1 && n <= m_gameSlots.size()) name = getPlayerNameByPid(m_gameSlots[n - 1].pid);
        const quint8 pid = getPidByUserName(name);
        if (name.isEmpty() || pid == 0 || pid == m_botPid || pid == getPidByClientId(clientId)) {
            LOG_WARNING(QString("⚠ [封禁失败] 目标无效: %1").arg(text));
            return;
        }
        m_bannedNames.insert(name.toLower());
        LOG_INFO(QString("🚫 [封禁] 房主 %1 封禁玩家 %2（本房间内不能再加入）").arg(userName, name));
        onClientKickPlayer(targetClient, clientId, userName, name);
        return;
    }

    bool ok = false;
    const int idx = parts[0].toInt(&ok) - 1;
    if (!ok || idx < 0 || idx >= m_gameSlots.size()) {
        LOG_WARNING(QString("⚠ [槽位管理] 槽位号无效: %1 %2").arg(command, text));
        return;
    }
    GameSlot &slot = m_gameSlots[idx];
    if (slot.slotStatus == Occupied && slot.computer == Human) {
        LOG_WARNING(QString("⚠ [槽位管理] 槽位 %1 有真人玩家，先踢出再 %2").arg(idx + 1).arg(command));
        return;
    }
    if (command == "/open") {
        slot.slotStatus = Open;
        slot.computer = Human;
        slot.computerType = Normal;
    } else if (command == "/close" || command == "/hold") {
        // 保留位置 = 先关上，不让陌生人进；要放人时再「打开槽位」
        slot.slotStatus = Close;
        slot.computer = Human;
        slot.computerType = Normal;
    } else if (command == "/comp") {
        if (slot.team == static_cast<quint8>(SlotTeam::Observer)) {
            LOG_WARNING(QString("⚠ [添加电脑] 槽位 %1 是裁判位，不能放电脑").arg(idx + 1));
            return;
        }
        // 难度：easy/0/简单、normal/1/中等（默认）、insane/hard/2/疯狂
        quint8 level = Normal;
        const QString lv = parts.value(1).toLower();
        if (lv == "easy" || lv == "0" || lv == QStringLiteral("简单")) level = Easy;
        else if (lv == "insane" || lv == "hard" || lv == "2" || lv == QStringLiteral("疯狂")) level = Insane;
        slot.slotStatus = Occupied;
        slot.computer = Computer;
        slot.computerType = level;
        slot.handicap = 100;
    } else {
        return;
    }
    slot.pid = 0;
    slot.downloadStatus = (slot.computer == Computer) ? Completed : NotStarted;
    LOG_INFO(QString("🚪 [槽位管理] 房主 %1: %2 槽位 %3%4").arg(userName, command).arg(idx + 1)
             .arg(command == "/comp" ? QString("（电脑难度 %1）").arg(slot.computerType) : QString()));
    broadcastSlotInfo();
}

void Client::onClientKickPlayer(const Client *targetClient, const QString &clientId, const QString &userName, const QString &text)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    QString target = text.trimmed();
    quint8 targetPid = 0;
    QString kickedOrLeftPlayerName;

    // 2. 尝试判断输入的是否是数字（槽位号 1-12）
    bool isSlotNum;
    int slotNum = target.toInt(&isSlotNum);

    if (isSlotNum) {
        // A. 按槽位号踢人
        int idx = slotNum - 1;
        const QVector<GameSlot> &gameSlots = getGameSlots();

        if (idx >= 0 && idx < gameSlots.size()) {
            targetPid = gameSlots[idx].pid;
            kickedOrLeftPlayerName = getPlayerNameByPid(targetPid);
        }
    } else {
        // B. 按名字踢人
        targetPid = getPidByUserName(target);
        kickedOrLeftPlayerName = target;
    }

    // 3. 执行踢出前的安全检查
    if (targetPid == 0) {
        LOG_WARNING(QString("⚠ [踢出失败] 找不到目标: %1").arg(target));
        return;
    }

    if (targetPid == m_botPid) {
        LOG_WARNING("🛡 [保护] 拦截到踢出机器人的操作");
        return;
    }

    // 防止房主踢出自己（可选）
    if (getPidByClientId(clientId) == targetPid) {
        LOG_WARNING("🛡 [保护] 房主尝试踢出自己，已忽略");
        return;
    }

    // 4. 执行物理断开
    onClientDisconnectPlayer(targetClient, clientId, targetPid, userName, Flag_UserKicked);
}

void Client::onClientReplaceSlot(const Client *targetClient, const QString &clientId, const QString &userName)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    // 2. 状态检查：如果不是正在启动过程中，不允许替换
    if (isStartSequenceLocked()) {
        LOG_DEBUG("🛡 [替换拦截] 启动游戏已锁定，忽略替换请求");
        return;
    }

    quint8 matchedPid = getPidByClientIdAndUserName(clientId, userName);

    if (matchedPid != 0) {
        PlayerData &playerData = m_players[matchedPid];
        playerData.isRealConnection = true;
        playerData.isReady = true;

        LOG_INFO(QString("   ✅ [匹配成功] 玩家(%1) 已通过双重 (名称: %2 | 客户端: %3) 验证")
                 .arg(matchedPid).arg(userName, clientId));
        // 统计当前房间接管进度
        int joinedCount = 0;
        int totalHumans = 0;

        for (const auto &player : qAsConst(m_players)) {
            if (player.pid == m_botPid) continue;

            totalHumans++;
            // 统计已经建立了魔兽连接的真人
            if (player.isRealConnection && (player.joinSource == War3Client || player.joinSource == Launcher)) {
                joinedCount++;
            }
        }

        // 构造并发送大厅广播消息
        QString coloredName = coloredGreenText(playerData.name);
        QString statsStr = QString("(%1/%2)").arg(joinedCount).arg(totalHumans);

        MultiLangMsg msg;
        msg.add("zh_CN", QString("玩家 [%1] 已成功载入魔兽进程 %2。").arg(coloredName, statsStr))
                .add("en",    QString("Player [%1] successfully linked War3 %2.").arg(coloredName, statsStr));

        // 向房间内所有人广播
        broadcastChatMessage(msg);

        // 同步 UI 状态和槽位
        syncPlayerReadyStates();
        broadcastSlotInfo();

        // 检查是否全员到齐
        checkRealConnection();
    } else {
        LOG_WARNING(QString("   ⚠ [接管失败] 房间 [%1] 内找不到同时匹配 客户端[%2] 和 名字[%3] 的记录")
                    .arg(m_gameCreateInfo.roomName, clientId, userName));
    }
}

void Client::onClientSwapSelfSlot(const Client *targetClient, const QString &clientId, const QString &userName)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    // 2. 记录指令触发
    LOG_CMD_SWAP(QString("[交换命令] 玩家 %1 请求刷新自身状态 (/swapself)").arg(userName));

    // 3. 安全地在当前子线程读取 m_players
    quint8 myPid = getPidByClientId(clientId);
    if (myPid == 0) myPid = getPidByUserName(userName);

    if (myPid != 0) {
        // 4. 安全地在当前子线程读取 m_gameSlots
        int mySlotIndex = getSlotIndexByPid(myPid);
        if (mySlotIndex != -1) {
            // 执行交换
            swapSlots(mySlotIndex + 1, mySlotIndex + 1);
            LOG_CMD_SWAP(QString("│   └─ ✅ 执行成功: 玩家 %1 状态已刷新").arg(userName));
        } else {
            LOG_WARNING(QString("│   └─ ⚠ 状态异常: 无法获取玩家 %1 的槽位索引").arg(userName));
        }
    } else {
        LOG_WARNING(QString("│   └─ ⚠ 匹配失败: 无法获取玩家 %1 的 PID").arg(userName));
    }
}

void Client::onClientCheckCooldown(const Client *targetClient, const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, quint8 flag)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    QString returnTag = extractCommand(command);
    qint64 now = QDateTime::currentMSecsSinceEpoch();

    QString finalRoomName = roomName.isEmpty() ? m_gameConfig.roomName : roomName;

    LOG_CMD_TIME(QString("🚩 [检查开始] 房间: %1 | 玩家: %2 | 指令: %3")
                 .arg(finalRoomName, userName, command));

    // 2. 如果该指令属于必须在房间内执行的指令
    if (commandNeedInRoom(command)) {
        quint8 matchedPid = getPidByClientIdAndUserName(clientId, userName);

        // A. 基础检查：当前玩家不在该房间内
        if (matchedPid == 0) {
            if (returnTag == "leave" || returnTag == "unhost") {
                LOG_CMD_TIME(QString("ℹ [离线退房放行] 玩家 %1 请求离开，但在房间内已无残留槽位，直接回复离开确认")
                             .arg(userName));
                emit sendMessageToClient(clientId, S_C_MESSAGE, MSG_PLAYER_LEAVE_GAME, now, returnTag);
                return;
            }

            LOG_CMD_TIME(QString("❌ [检查中断] 指令 [%1] 需要在房间内执行，但房间内未匹配到该玩家 (客户端: %2, 玩家名: %3)")
                         .arg(command, clientId, userName));

            emit sendMessageToClient(clientId, S_C_ERROR, ERR_NOT_IN_ROOM, now, returnTag);
            dumpPlayers(Logger::LOG_CMD_TIME);
            return;
        }

        // B. 权限检查：是否属于只有房主才能执行的指令
        if (commandNeedIsHost(command)) {
            if (!isOwner(clientId)) {
                LOG_CMD_TIME(QString("🚫 [权限拦截] 玩家 %1 不是房主，无法执行管理指令 [%2]")
                             .arg(userName, command));

                // 1. 下发统一的非房主错误码给平台客户端
                emit sendMessageToClient(clientId, S_C_ERROR, ERR_NOT_ROOM_HOST, now, returnTag);

                // 2. 构建魔兽争霸房间内多语言广播包，向所有人广播拦截提示
                QString cName = coloredRedText(userName);
                QString cCmd = coloredGreenText(command.startsWith('/') ? command : ("/" + command));

                MultiLangMsg hostDeniedMsg;
                hostDeniedMsg.add("zh_CN", QString("玩家 %1 尝试执行 %2，但该指令仅房主有权使用。").arg(cName, cCmd))
                             .add("en",    QString("Player %1 attempted to run %2, but only the host can use this command.").arg(cName, cCmd));

                // 广播给房间所有人
                broadcastChatMessage(hostDeniedMsg);

                return;
            }
        }
    }

    bool result = true;

    // 启动过程不拦截
    if (isLaunching()) {
        LOG_CMD_TIME("✅ [检查跳过] 房间处于 Launching 状态，放行所有指令");
        result = true;
    }
    else {
        qint64 requiredWait = m_cooldownRules.value(command, DEFAULT_COOLDOWN);
        LOG_CMD_TIME(QString("🔍 [冷却计算] 指令: %1 | 标准冷却: %2ms").arg(command).arg(requiredWait));

        // 3. 检查冷却记录
        if (m_commandCooldowns.contains(clientId)) {
            qint64 lastExec = m_commandCooldowns[clientId].value(command, 0);
            qint64 diff = now - lastExec;

            if (diff < requiredWait) {
                quint64 remaining = requiredWait - diff;
                emit sendMessageToClient(clientId, S_C_ERROR, ERR_COOLDOWN, remaining, returnTag, false);
                LOG_CMD_TIME(QString("⏳ [拦截命令] 冷却中！剩余: %1ms | 上次执行: %2").arg(remaining).arg(lastExec));

                quint8 pid = getPidByClientId(clientId);
                if (pid != 0) {
                    double seconds = remaining / 1000.0;
                    QString timeStr = QString::number(seconds, 'f', 1);

                    MultiLangMsg cdMsg;
                    cdMsg.add("zh_CN", coloredRedText(QString("指令 [%1] 冷却中，请等待 %2 秒。").arg(command, timeStr)))
                         .add("en",    coloredRedText(QString("Command [%1] is on cooldown, please wait %2s.").arg(command, timeStr)));

                    // 发送给所有人
                    broadcastChatMessage(cdMsg);
                }

                LOG_CMD_TIME(QString("⏳ [频率限制] 客户端: %1 | 指令: %2 | 命令: %3 | 剩余: %4ms")
                             .arg(clientId, command, returnTag).arg(remaining));
                result = false;
            } else {
                LOG_CMD_TIME(QString("✅ [通过] 冷却已过 (距离上次: %1ms)").arg(diff));
            }
        }
    }

    // 4. 更新时间戳并放行
    if (result) {
        m_commandCooldowns[clientId][command] = now;
    }

    LOG_CMD_TIME(QString("🚀 [检查结束] 最终结果: %1").arg(result ? "不拦截" : "拦截"));

    emit cooldownCheckCompleted(clientId, userName, finalRoomName, command, text, flag, result);
}

void Client::onClientSetReadyState(const Client *targetClient, const QString &clientId, const QString &name, bool isReady)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    if (isGameUnderway()) return;

    bool found = false;
    QString matchType = "None";
    quint8 matchedPid = 0;

    // 2. 入口日志：记录收到的原始指令参数
    LOG_CMD_READY(QString("⚙ [准备状态变更] 收到指令请求:"));
    LOG_CMD_READY(QString("│   ├─ 👤 玩家名字: %1").arg(name.isEmpty() ? "空" : name));
    LOG_CMD_READY(QString("│   ├─ 🆔  客户端: %1").arg(clientId.isEmpty() ? "空" : clientId));
    LOG_CMD_READY(QString("│   └─ 🚩 当前动作: %1").arg(isReady ? "✅ READY" : "⏳ UNREADY"));

    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        PlayerData &playerData = it.value();

        // 执行判定
        bool clientIdMatch = (!clientId.isEmpty() && playerData.clientId == clientId);
        bool nameMatch = (!name.isEmpty() && playerData.name.compare(name, Qt::CaseInsensitive) == 0);

        if (clientIdMatch || nameMatch) {
            found = true;
            matchedPid = it.key() ;
            matchType = clientIdMatch ? "客户端匹配成功！" : "名字匹配成功！";

            // 3. 命中日志
            LOG_CMD_READY(QString("│   ✅ 命中玩家: %1 (PID: %2)").arg(playerData.name).arg(matchedPid));
            LOG_CMD_READY(QString("│   ├─ 🔍 匹配结果: %1").arg(matchType));

            // 更新状态
            playerData.isReady = isReady;
            if (!isReady) {
                playerData.readyCountdown = 10;
            }

            break;
        }
    }

    // 4. 结果分支处理
    if (found) {
        LOG_CMD_READY(QString("│   └─ 🚀 处理完成: 正在触发全房数据同步广播"));
        syncPlayerReadyStates();
    } else {
        // 5. 失败详细分析日志
        LOG_ERROR(QString("│   └─ ❌ [准备失败] 房间内找不到该玩家！当前房间数据快照:"));
        dumpPlayers(Logger::LOG_CMD_READY);
    }
}

void Client::onClientAlreadyInGame(const Client *targetClient, const QString &clientId, const QString &userName)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    // 2. 记录请求参数
    LOG_CMD_READY(QString("⚙ [重复加入游戏拦截] 收到状态通知:"));
    LOG_CMD_READY(QString("│   ├─ 👤 玩家名字: %1").arg(userName.isEmpty() ? "空" : userName));
    LOG_CMD_READY(QString("│   └─ 🆔 客户端: %1").arg(clientId.isEmpty() ? "空" : clientId));

    MultiLangMsg warnMsg;
    warnMsg.add("zh_CN", coloredRedText("提示：您当前已在房间中，无法重复创建游戏！如需解散请使用 /unhost。"))
           .add("en",    coloredRedText("Hint: You are already in a room. Use /unhost first."));

    quint8 pid = getPidByClientId(clientId);
    if (pid != 0) {
        // 3. 命中处理日志
        LOG_CMD_READY(QString("│   └─ 🚀 拦截处理: 成功匹配 PID [%1]，正在发送私聊拦截警告信息...").arg(pid));
        sendChatMessage(warnMsg, pid);
    } else {
        // 4. 异常边界日志
        LOG_ERROR(QString("│   └─ ❌ [拦截失败] 虽然触发了重复进游戏逻辑，但在房间内没捞到对应的 PID！"));
    }
}

void Client::onClientDisconnectPlayer(const Client *targetClient, const QString &clientId, quint8 pid, const QString &userName, const DisconnectFlag disconnectFlag)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    quint8 currentHostPid = getHostPid();
    QString currentVisualHostName = (currentHostPid != 0 && m_players.contains(currentHostPid))
                                    ? m_players[currentHostPid].name : "无(尚未在房间内)";
    QString currentHostClientId = (currentHostPid != 0 && m_players.contains(currentHostPid))
                                  ? m_players[currentHostPid].clientId : "无";

    LOG_CMD_LEAVE("┌────────────────────────────────────────────────────────");
    LOG_CMD_LEAVE(QString("🚪 [收到断开请求] 触发操作人: [%1] (ClientId: %2)")
                  .arg(userName.isEmpty() ? "空" : userName, clientId.isEmpty() ? "空" : clientId));
    LOG_CMD_LEAVE(QString("│   ├─ 👑 【当前房间房主信息核对】"));
    LOG_CMD_LEAVE(QString("│   │   ├─ 内存视觉房主 : %1 (PID: %2 | ClientId: %3)")
                  .arg(currentVisualHostName).arg(currentHostPid).arg(currentHostClientId));
    LOG_CMD_LEAVE(QString("│   │   ├─ 客户端预设创作者 : [%1]")
                  .arg(m_gameCreator.isEmpty() ? "未指定" : m_gameCreator));
    LOG_CMD_LEAVE(QString("│   │   └─ 平台报备房主名   : [%1] (报备CID: %2)")
                  .arg(m_gameCreateInfo.hostName.isEmpty() ? "未指派" : m_gameCreateInfo.hostName,
                       m_gameCreateInfo.clientId.isEmpty() ? "未指派" : m_gameCreateInfo.clientId));
    LOG_CMD_LEAVE(QString("│   ├─ 🎯 待断开目标参数 -> 目标PID: %1 | 目标ClientId: [%2] | 目标名称: [%3]")
                  .arg(pid).arg(clientId.isEmpty() ? "空" : clientId, userName.isEmpty() ? "空" : userName));

    bool success = false;
    quint8 targetPid = 0;
    QString kickedOrLeftPlayerName;

    // 2. 尝试通过 PID 匹配
    if (pid != 0 && m_players.contains(pid)) {
        targetPid = pid;
        LOG_CMD_LEAVE(QString("│   ├─ 🎯 [PID直接匹配成功] PID: %1 -> 目标玩家: %2 (是否为房主: %3)")
                      .arg(targetPid).arg(m_players[targetPid].name, m_players[targetPid].isVisualHost ? "👑 是房主" : "否"));
    }
    // 3. 降级：尝试通过 ClientId 匹配
    else if (!clientId.isEmpty()) {
        quint8 tempPid = getPidByClientId(clientId);
        if (tempPid != 0 && m_players.contains(tempPid)) {
            targetPid = tempPid;
            LOG_CMD_LEAVE(QString("│   ├─ 🔍 [ClientId降级匹配成功] ClientId: [%1] -> PID: %2 (目标玩家: %3 | 是否为房主: %4)")
                          .arg(clientId).arg(targetPid).arg(m_players[targetPid].name, m_players[targetPid].isVisualHost ? "👑 是房主" : "否"));
        } else {
            LOG_CMD_LEAVE(QString("│   ├─ 🔍 [ClientId降级匹配失败] ClientId: [%1] 无法映射到有效 PID").arg(clientId));
        }
    }
    // 4. 再次降级：尝试通过 UserName 匹配
    else if (!userName.isEmpty()) {
        quint8 tempPid = getPidByUserName(userName);
        if (tempPid != 0 && m_players.contains(tempPid)) {
            targetPid = tempPid;
            LOG_CMD_LEAVE(QString("│   ├─ 🔍 [UserName降级匹配成功] 玩家名: [%1] -> PID: %2 (目标玩家: %3 | 是否为房主: %4)")
                          .arg(userName).arg(targetPid).arg(m_players[targetPid].name, m_players[targetPid].isVisualHost ? "👑 是房主" : "否"));
        } else {
            LOG_CMD_LEAVE(QString("│   ├─ 🔍 [UserName降级匹配失败] 玩家名: [%1] 无法映射到有效 PID").arg(userName));
        }
    } else {
        LOG_CMD_LEAVE(QString("│   ├─ ⚠ [匹配跳过] 传入的 PID、ClientId、UserName 均为空或无效"));
    }

    if (targetPid != 0 && m_players.contains(targetPid)) {
        bool isTargetHost = (targetPid == currentHostPid) || m_players[targetPid].isVisualHost;
        if (isTargetHost) {
            LOG_CMD_LEAVE(QString("│   ├─ 🚨 高风险操作警报，当前正准备断开房间房主本人: %1 (PID: %2)！").arg(m_players[targetPid].name).arg(targetPid));
            LOG_CMD_LEAVE(QString("│   │   └─ 注意：房主一旦断开，handlePlayerLeave 可能会触发自动寻找继承人！"));
        }
    }

    // 执行最终的断开逻辑
    if (targetPid != 0) {
        kickedOrLeftPlayerName = m_players[targetPid].name;
        QTcpSocket *socket = m_players[targetPid].socket;
        if (socket && socket->state() == QAbstractSocket::ConnectedState) {
            LOG_CMD_LEAVE(QString("│   ├─ 🔌 [主动断开] 玩家: %1 (PID: %2), 准备关闭 Socket 连接").arg(kickedOrLeftPlayerName).arg(targetPid));
            socket->disconnectFromHost();
            success = true;
        } else {
            LOG_WARNING(QString("│   ├─ ⚠ [断开失败] 玩家 %1 (PID: %2) 的 Socket 已失效或不在线").arg(kickedOrLeftPlayerName).arg(targetPid));
            LOG_CMD_LEAVE(QString("│   ├─ 🧹 [本地清理] 准备执行 handlePlayerLeave 清理玩家: %1 (PID: %2)").arg(kickedOrLeftPlayerName).arg(targetPid));
            handlePlayerLeave(targetPid, LEAVE_LOBBY);
        }
    } else {
        LOG_WARNING(QString("│   ├─ ⚠ [断开失败] 无法匹配到任何有效玩家 (PID:%1, ClientId:%2, UserName:%3)")
                    .arg(pid).arg(clientId, userName));
    }

    LOG_CMD_LEAVE(QString("│   └─ %1 执行结果: %2")
                  .arg(success ? "✅" : "❌", success ? "已触发断开指令" : "未找到匹配玩家/已失效"));
    LOG_CMD_LEAVE("└────────────────────────────────────────────────────────");

    // 获取当前 64 位毫秒级时间戳
    quint64 leaveTimestamp = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());

    // 打包数据：将时间戳左移 8 位，低 8 位放入 disconnectFlag
    // 客户端解析时：时间戳 = data >> 8; 断开原因 = static_cast<DisconnectFlag>(data & 0xFF);
    quint64 packedData = (leaveTimestamp << 8) | static_cast<quint8>(disconnectFlag);

    // 发送打包后的 64 位数据
    emit sendMessageToClient(clientId, S_C_MESSAGE, MSG_PLAYER_LEAVE_GAME, packedData);

    if (success) {
        LOG_CMD_ALL(QString("👞 [踢出/离线生效] 执行操作人: %1 | 被断开目标: %2 (PID: %3) | 房间当前房主: %4")
                    .arg(userName, kickedOrLeftPlayerName).arg(targetPid).arg(currentVisualHostName));

        // 发送魔兽内多语言广播
        MultiLangMsg msg;
        QString coloredName = coloredRedText(kickedOrLeftPlayerName);
        if (disconnectFlag == Flag_UserLeft) {
            msg.add("zh_CN", QString("玩家 [%1] 离开了房间。").arg(coloredName))
                    .add("en",    QString("Player [%1] left the room.").arg(coloredName));
        } else if (disconnectFlag == Flag_UserKicked) {
            msg.add("zh_CN", QString("玩家 [%1] 被房主踢出了房间。").arg(coloredName))
                    .add("en",    QString("Player [%1] was kicked by the host.").arg(coloredName));
        }
        broadcastChatMessage(msg);
    } else {
        LOG_WARNING("👞 [执行踢出] 断开流程失败，未找到玩家或连接已断开，已放弃魔兽内广播");
    }
}

void Client::onClientDesignatedAction(const Client *targetClient, const QString &clientId, const QString &userName, const quint8 actionId, const QString &data, const quint32 dataSize)
{
    if (targetClient && this != targetClient) return;

    QString roomName = m_gameCreateInfo.roomName;

    if (actionId == 0x60) {
        QString expectedCmd = getActivedMapCommand();

        LOG_CMD_MAP("┌────────────────────────────────────────────────────────");
        LOG_CMD_MAP(QString("📥 [全员上报] 房间: %1").arg(roomName));
        LOG_CMD_MAP(QString("│   ├─ 👤 上报玩家: %1 | 客户端: %2").arg(userName, clientId));
        LOG_CMD_MAP(QString("│   ├─ 📄 上报文本: [%1] (长度: %2 字节)").arg(data).arg(dataSize));
        LOG_CMD_MAP(QString("│   ├─ 🎯 预期指令: [%1]").arg(expectedCmd.isEmpty() ? "(当前未激活)" : expectedCmd));

        if (expectedCmd.isEmpty()) {
            LOG_CMD_MAP("│   └─ ⚠ 当前未激活任何地图指令，忽略上报");
            LOG_CMD_MAP("└────────────────────────────────────────────────────────");
            return;
        }

        bool isMatched = (data.compare(expectedCmd, Qt::CaseInsensitive) == 0);
        if (!isMatched) {
            LOG_CMD_MAP(QString("│   └─ ❌ [内容错报] 上报 [%1] != 预期 [%2]，忽略！").arg(data, expectedCmd));
            LOG_CMD_MAP("└────────────────────────────────────────────────────────");
            return;
        }

        QString syncKey = roomName + "_" + expectedCmd;
        m_actionConfirmMap[syncKey].insert(clientId);

        QStringList confirmedList = m_actionConfirmMap[syncKey].values();
        int confirmedCount = confirmedList.size();
        int totalRequired  = getHumanCount();

        LOG_CMD_MAP(QString("│   ├─ 📊 对齐进度: %1 / %2 (已到齐名单: [%3])")
                    .arg(confirmedCount).arg(totalRequired).arg(confirmedList.join(", ")));

        if (confirmedCount >= totalRequired) {
            LOG_CMD_MAP(QString("│   ├─ 🎉 [全员对齐] 指令 [%1] 安全窗口开启！").arg(expectedCmd));

            QString hostClientId = m_gameCreateInfo.clientId;
            if (!hostClientId.isEmpty()) {
                LOG_CMD_MAP(QString("│   └─ 🚀 触发 sendReceivedMapCommand 通知房主 [%1] 补发 0x6B").arg(hostClientId));
                emit sendReceivedMapCommand(hostClientId, expectedCmd);
            } else {
                LOG_CMD_MAP("│   └─ ❌ 错误: 未找到房主 ClientId，无法下发补发通知");
            }
            m_actionConfirmMap.remove(syncKey);
        } else {
            LOG_CMD_MAP("│   └─ ⏳ 正在等待剩余玩家上报对齐...");
        }
        LOG_CMD_MAP("└────────────────────────────────────────────────────────");
    }
    else if (actionId == 0x6B) {
        LOG_CMD_MAP(QString("📢 [物理同步] 房间: %1 | 房主: %2 | 补发已成功执行！").arg(roomName, userName));
    }
}

void Client::onClientCheckPlayerInRoom(const Client *targetClient, const QString &clientId, const QString &userName, const QString &text, quint8 flag)
{
    // 1. 过滤：判断是不是发给自己的
    if (targetClient && this != targetClient) {
        return;
    }

    // 2. 在 Client 专属的工作线程中安全读取 m_players
    bool inRoom = hasPlayerByClientId(clientId) || hasPlayerByUserName(userName);
    QString roomName = m_gameCreateInfo.roomName;

    LOG_ROOM_FIND(QString("🔍 [玩家查询] Bot-%1 正在专属工作线程核对玩家在房状态 | 玩家: %2 | 客户端: %3 | 结果: %4 | 房间: %5")
                  .arg(m_botId).arg(userName, clientId, inRoom ? "真实在房" : "不在槽位中", roomName));

    // 3. 将结果原样发回给 BotManager
    emit playerInRoomCheckCompleted(clientId, userName, text, flag, inRoom, roomName);
}

void Client::onClientGetGameCreateInfo(const Client *targetClient)
{
    // 1. 过滤：判断是不是请求发给自己的
    if (targetClient && this != targetClient) {
        return;
    }

    QVariantMap info;
    info["botId"] = m_botId;
    info["userName"] = m_botUserName;
    info["isBusy"] = isGameUnderway();

    QString rName = m_gameCreateInfo.roomName.trimmed();
    QString cId   = m_gameCreateInfo.clientId.trimmed();
    QString hName = m_gameCreateInfo.hostName.trimmed();

    info["roomName"] = rName.isEmpty() ? "无" : rName;
    info["hostName"] = hName.isEmpty() ? "无" : hName;

    // 获取当前真人占用槽位数
    quint8 current = getOccupiedSlots();
    quint8 max = 0;

    // 真人人数为0、房间名为空、ClientId为空、房主名为空，任一为空则 maxPlayers 置 0
    bool isRoomInvalid = (current == 0) || rName.isEmpty() || cId.isEmpty() || hName.isEmpty();

    if (isRoomInvalid) {
        max = 0;
    } else {
        max = (m_maxPlayers > 0) ? m_maxPlayers : 10;
    }

    info["currentPlayers"] = current;
    info["maxPlayers"] = max;
    info["gameState"] = Bot::gameStateToString(m_gameState);

    // 2. 将组装好的深拷贝数据通过信号回发
    emit gameCreateInfoReady(m_botUserName, info);
}

void Client::onClientSendBnetKeepAlive(const Client *targetClient)
{
    // 1. 过滤：是不是发给自己的
    if (targetClient && this != targetClient) {
        return;
    }

    // 2. 只有连接活着才发
    if (isConnected()) {
        sendPacket(SID_NULL, QByteArray());
        LOG_DEBUG(QString("💓 [战网保活] Bot-%1 成功发送 SID_NULL (0x00) 保活包").arg(m_botId));
    }
}

void Client::onClientControlPortChanged(const quint16 port)
{
    m_controlPort = port;
}

void Client::publishGameTickInterval(quint16 interval)
{
    const quint16 before = m_gameTickInterval;
    setGameTickInterval(interval);

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (before == m_gameTickInterval && now - m_lastLatencyNoticeMs < 1500) {
        LOG_CMD_LAT(QString("💬 [延迟通知] 间隔已是 %1 ms，跳过重复广播").arg(m_gameTickInterval));
        return;
    }
    m_lastLatencyNoticeMs = now;

    const QString shown = coloredGreenText(QString::number(m_gameTickInterval));
    MultiLangMsg msg;
    msg.add("zh_CN", QString("房主已将游戏延迟调整为 %1 ms").arg(shown))
            .add("en", QString("Host set game latency to %1 ms").arg(shown));
    LOG_CMD_LAT(QString("💬 [延迟通知] 已向房间内玩家广播游戏延迟: %1 ms").arg(m_gameTickInterval));
    broadcastChatMessage(msg);
}

void Client::announceCurrentGameTickInterval()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastLatencyNoticeMs < 1500) {
        LOG_CMD_LAT(QString("💬 [延迟通知] 刚刚已广播过 %1 ms，跳过重复查询").arg(m_gameTickInterval));
        return;
    }
    m_lastLatencyNoticeMs = now;

    const QString shown = coloredGreenText(QString::number(m_gameTickInterval));
    MultiLangMsg msg;
    msg.add("zh_CN", QString("当前游戏延迟为 %1 ms").arg(shown))
            .add("en", QString("Current game latency is %1 ms").arg(shown));
    LOG_CMD_LAT(QString("💬 [延迟通知] 已向房间内玩家广播当前游戏延迟: %1 ms").arg(m_gameTickInterval));
    broadcastChatMessage(msg);
}

void Client::onClientSetGameTickInterval(const Client *targetClient, const quint16 value)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    publishGameTickInterval(value);
}

void Client::onClientUpdateRoomSettings(const Client *targetClient, const QString &roomName, const QString &passWord, const QString &gameMode)
{
    if (targetClient && this != targetClient) {
        return;
    }

    updateRoomSettings(roomName, passWord, gameMode);
}

void Client::onClientQueryGameTickInterval(const Client *targetClient)
{
    if (targetClient && this != targetClient) {
        return;
    }

    announceCurrentGameTickInterval();
}

void Client::onClientRejectCommandWithNotice(const Client *targetClient, const QString &clientId, const QString &command)
{
    // 1. 过滤：判断是不是发给当前 Client 实例
    if (targetClient && this != targetClient) {
        return;
    }

    LOG_CMD_INJECT(QString("🚫 [权限拦截] 触发非房主指令拒绝流程 | 命令: [%1] | 客户端: %2").arg(command, clientId));

    // 2. 魔兽游戏大厅内：通过 ClientId 定位玩家的 PID，复用已有的多语言红字提示
    quint8 targetPid = getPidByClientId(clientId);
    if (targetPid != 0) {
        sendAccessDeniedMessage(targetPid, command);
    } else {
        LOG_CMD_INJECT(QString("│   └─ ℹ [跳过通知] 未在当前槽位中找到 ClientId [%1] 的魔兽玩家").arg(clientId));
    }

    // 3. 平台启动器端：向客户端下发 ERR_PERMISSION_DENIED 错误码
    if (!clientId.isEmpty()) {
        emit sendMessageToClient(clientId, S_C_ERROR, ERR_PERMISSION_DENIED);
        LOG_CMD_INJECT(QString("│   └─ 📡 [平台反馈] 已向客户端 %1 下发错误码: ERR_PERMISSION_DENIED (Code: %2)")
                 .arg(clientId).arg(static_cast<quint8>(ERR_PERMISSION_DENIED)));
    }
}

void Client::onClientRejectUnhostWithNotice(const Client *targetClient, const QString &clientId, const QString &userName)
{
    // 1. 过滤：判断是不是发给当前 Client 实例
    if (targetClient && this != targetClient) {
        return;
    }

    LOG_CMD_INJECT(QString("🚫 [解散拦截] 收到通知：玩家 %1 | 客户端: %2 | 决策: 试图在游戏进行中解散房间，正在下发提示...")
             .arg(userName, clientId));

    // 2. 在 Client 专属的工作线程中查找房主 PID
    quint8 hostPid = getHostPid();
    if (hostPid == 0) {
        hostPid = getPidByClientId(clientId);
    }

    if (hostPid != 0) {
        MultiLangMsg warnMsg;
        warnMsg.add("zh_CN", coloredRedText("提示：游戏已在启动或进行中，无法解散房间！"))
               .add("en",    coloredRedText("Notice: Game is in progress, cannot unhost room."));

        if (m_gameStarted || (m_gameStartCutdownTimer && m_gameStartCutdownTimer->isActive())) {
            sendPrivateMessageToSelf(warnMsg, hostPid);
        } else {
            sendChatMessage(warnMsg, hostPid);
        }

        if (!clientId.isEmpty()) {
            QString uiNotice = "⚠ 提示：游戏已在启动或进行中，无法解散房间！";
            emit sendCustomUIMessage(clientId, "UNHOST_DENIED", uiNotice,
                                     0xFFFF3333, 5000, EF_BLINK | EF_FADEIN | EF_FADEOUT, 22);
        }
    } else {
        LOG_CMD_INJECT("│   └─ ⚠ 未能在房间槽位中定位房主 PID，跳过游戏内文字提示");
    }
}

void Client::onClientMemberClientIdMapChanged(const Client *targetClient, const QHash<QString, QPointer<Bot>> &map, const QString &where)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    // 2. 线程安全地覆盖本地镜像
    {
        QWriteLocker locker(&m_botMapLock);
        m_memberClientIdToBot = map;
    }

    LOG_BOT_FIND(QString("🗺 [映射同步] Client-%1 同步 MemberClientId 完成 (共 %2 条记录) | 来源: %3")
                 .arg(m_botId).arg(map.size()).arg(where));
}

void Client::onClientMemberUserNameMapChanged(const Client *targetClient, const QHash<QString, QPointer<Bot>> &map, const QString &where)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    {
        QWriteLocker locker(&m_botMapLock);
        m_memberUserNameToBot = map;
    }

    LOG_BOT_FIND(QString("🗺 [映射同步] Client-%1 同步 MemberUserName 完成 (共 %2 条记录) | 来源: %3")
                 .arg(m_botId).arg(map.size()).arg(where));
}

void Client::onClientOwnerClientIdMapChanged(const Client *targetClient, const QHash<QString, QPointer<Bot>> &map, const QString &where)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    {
        QWriteLocker locker(&m_botMapLock);
        m_ownerClientIdToBot = map;
    }

    LOG_BOT_FIND(QString("🗺 [映射同步] Client-%1 同步 OwnerClientId 完成 (共 %2 条记录) | 来源: %3")
                 .arg(m_botId).arg(map.size()).arg(where));
}

void Client::onClientOwnerHostNameMapChanged(const Client *targetClient, const QHash<QString, QPointer<Bot>> &map, const QString &where)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    {
        QWriteLocker locker(&m_botMapLock);
        m_ownerHostNameToBot = map;
    }

    LOG_BOT_FIND(QString("🗺 [映射同步] Client-%1 同步 OwnerHostName 完成 (共 %2 条记录) | 来源: %3")
                 .arg(m_botId).arg(map.size()).arg(where));
}

void Client::onClientPreJoinDataReceived(const Client *targetClient, const QString &userName, const PreJoinData &preJoinData)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    QWriteLocker locker(&m_preJoinLock);
    QString lowerName = userName.toLower();

    // 保存完整的数据
    m_preJoinData.insert(lowerName, preJoinData);

    LOG_CMD_JOIN(QString("📥 [加入预报信息] 玩家: %1 | 客户端: %2 | Client 对象: 0x%3 | 来源: %4")
                 .arg(userName, preJoinData.clientId, QString::number(reinterpret_cast<quintptr>(preJoinData.targetClient), 16).toUpper(), joinSourceToString(preJoinData.joinSource)));

    if (preJoinData.socket && preJoinData.socket->isOpen()) {
        SCPreJoinRoomPacket responsePacket;
        memset(&responsePacket, 0, sizeof(responsePacket));

        qstrncpy(responsePacket.userName, userName.toUtf8().constData(), sizeof(responsePacket.userName));
        qstrncpy(responsePacket.hostName, m_gameCreateInfo.hostName.toUtf8().constData(), sizeof(responsePacket.hostName));

        responsePacket.status = 1;
        responsePacket.errorCode = ERR_OK;
        quint32 mapCRC = m_gameCreateInfo.mapCRC;
        if (mapCRC == 0) {
            mapCRC = m_war3Map.getMapCRC();
        }
        responsePacket.mapCRC = mapCRC;

        QByteArray payloadData(reinterpret_cast<const char*>(&responsePacket), sizeof(responsePacket));
        emit sendTcpPacket(preJoinData.socket, S_C_PREJOINROOM, payloadData);
        LOG_CMD_JOIN(QString(" │   └─ ✅ 加入意向申报成功！"));
    }
}

void Client::onClientUpdateProgressResponse(const Client *targetClient, const CSUpdateProgressPacket &packet, const QHash<QString, QPointer<QTcpSocket>> &tcpClients)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    QString userName = QString::fromUtf8(packet.userName, strnlen(packet.userName, sizeof(packet.userName))).trimmed();

    // 2. 查找上下文
    quint8 currentCD = getProtectionRemaining();
    const QString roomName = m_gameCreateInfo.roomName;
    const QStringList targetIds = getClientIdsInRoom();
    LOG_PROGRESS(QString("📨 [进度转发入口] 接收玩家=%1 | 房间=%2 | Client实例=0x%3 | 广播成员数=%4 | 成员ClientId=[%5]")
                 .arg(userName.isEmpty() ? "(空)" : userName,
                      roomName.isEmpty() ? "(空)" : roomName,
                      QString::number(reinterpret_cast<quintptr>(this), 16).toUpper())
                 .arg(targetIds.size())
                 .arg(targetIds.join(", ")));

    // 3. 构造广播数据包
    SCUpdateProgressPacket responsePacket;
    memset(&responsePacket, 0, sizeof(responsePacket));

    qstrncpy(responsePacket.userName, userName.toUtf8().constData(), sizeof(responsePacket.userName));
    qstrncpy(responsePacket.roomName, roomName.toUtf8().constData(), sizeof(responsePacket.roomName));
    responsePacket.progress = packet.progress;
    responsePacket.stateCode = packet.stateCode;
    responsePacket.isError = packet.isError;
    responsePacket.protectionCountdown = currentCD;

    // 4. 分阶段日志监控
    bool isMapLoading = (packet.stateCode == 500);
    bool isSpecialValue = (packet.progress == 255);
    bool isNormalLogPoint = (packet.progress == 100 || packet.progress == 0 || (packet.progress % 20 == 0));

    if (packet.isError) {
        LOG_ERROR(QString("🚨 [%1报错] 玩家: %2 | 房间: [%3] | 状态码: %4")
                  .arg(isMapLoading ? "地图加载" : "游戏启动", userName, roomName).arg(packet.stateCode));
    }
    else if (isMapLoading) {
        if (isNormalLogPoint) {
            LOG_PROGRESS(QString("🗺 [地图加载进度] 玩家: %1 | 房间: [%2] | 进度: %3%")
                         .arg(userName, roomName).arg(packet.progress));
        }
    }
    else {
        if (isSpecialValue) {
            LOG_PROGRESS(QString("👑 [启动关键信号] 玩家: %1 | 进度: %2 (物理替换完成)")
                         .arg(userName).arg(packet.progress));
        }
        else if (isNormalLogPoint) {
            LOG_PROGRESS(QString("📈 [游戏启动进度] 玩家: %1 | 状态: %2 | 进度: %3%")
                         .arg(userName).arg(packet.stateCode).arg(packet.progress));
        }
    }

    // 5. 确定转发目标
    // 6. 执行广播
    int broadcastCount = 0;
    for (const QString &targetId : qAsConst(targetIds)) {
        if (tcpClients.contains(targetId)) {
            QTcpSocket *targetSocket = tcpClients.value(targetId);
            if (targetSocket && targetSocket->state() == QAbstractSocket::ConnectedState) {
                SCUpdateProgressPacket recipientPacket = responsePacket;
                qstrncpy(recipientPacket.clientId, targetId.toUtf8().constData(), sizeof(recipientPacket.clientId));
                QByteArray payloadData(reinterpret_cast<const char*>(&recipientPacket), sizeof(recipientPacket));
                broadcastCount++;
                emit sendTcpPacket(targetSocket, S_C_UPDATE_PROGRESS, payloadData);
            }
        }
    }

    // 7. 调试输出
    if (broadcastCount == 0 || targetIds.isEmpty()) {
        LOG_PROGRESS(QString("❌ [进度转发结果] 玩家=%1 | 房间=%2 | 成功发送=%3/%4，检查成员列表、TCP连接及目标房间路由")
                     .arg(userName.isEmpty() ? "(空)" : userName,
                          roomName.isEmpty() ? "(空)" : roomName)
                     .arg(broadcastCount)
                     .arg(targetIds.size()));
    }

    if (broadcastCount > 0 && targetIds.size() > 0) {
        if (isNormalLogPoint || isSpecialValue) {
            LOG_PROGRESS(QString("│   └─ 🛰 [%1] 转发完成: 成功发送至 %2/%3 个成员")
                         .arg(isMapLoading ? "地图加载" : "启动")
                         .arg(broadcastCount).arg(targetIds.size()));
        }
    }
}


void Client::onClientUpdateGameList(const Client *targetClient)
{
    // 1. 过滤：判断是不是发给自己
    if (targetClient && this != targetClient) {
        return;
    }

    /*
    if (m_gameStarted) {
        return;
    }
    */

    LOG_NET_LIST("📜 [房间列表] 发起查询请求 (0x09)");
    LOG_NET_LIST(QString("│   └─ 🚀 动作: 请求最多 %1 个房间并等待服务器返回列表...")
                     .arg(m_gameListRequestLimit));

    // 检查 TCP 连接状态
    if (!m_tcpSocket || m_tcpSocket->state() != QAbstractSocket::ConnectedState) {
        LOG_ERROR("│   └─ ❌ 请求失败: TCP 未连接");
        return;
    }

    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // 1. 映射原生字节: 00 E0 7F 00
    out << (quint16)0xE000;             // (UINT16) Game Type (如 0xE000 通常指 TFT)
    out << (quint16)0x007F;             // (UINT16) Sub Game Type

    // 2. 映射原生字节: 00 00 00 00 ...
    out << (quint32)0x00000000;         // (UINT32) Viewing Filter
    out << (quint32)0x00000000;         // (UINT32) Reserved

    // 3. 写入当前动态列表上限
    out << m_gameListRequestLimit;      // (UINT32) Number of Games

    // 4. 三个空字符串结尾 (\0)
    out.writeRawData("\0", 1);          // Game Name (空表示不按名字过滤)
    out.writeRawData("\0", 1);          // Game Password
    out.writeRawData("\0", 1);          // Game Statstring

    m_pendingGameListRequestLimit = m_gameListRequestLimit;
    // 发送包头 ID 为 0x09 (SID_GETADVLISTEX) 的包
    sendPacket(SID_GETADVLISTEX, payload);
}

void Client::onClientEnableGameTickLogChanged(const bool enableGameTickLog)
{
    if (m_enableGameTickLog != enableGameTickLog) {
        LOG_PLAYER_ACTION(QString("[收到信号] 允许记录游戏动作: %1 -> %2")
                       .arg(m_enableGameTickLog ? "开启" : "关闭", enableGameTickLog ? "开启" : "关闭"));
        m_enableGameTickLog = enableGameTickLog;
    }
}

void Client::onClientGameTickLogFrequencyChanged(const int gameTickLogFrequency)
{
    if (m_gameTickLogFrequency != gameTickLogFrequency) {
        LOG_PLAYER_ACTION(QString("[收到信号] 记录游戏动作频率: %1 -> %2")
                       .arg(m_gameTickLogFrequency)
                       .arg(gameTickLogFrequency));
        m_gameTickLogFrequency = gameTickLogFrequency;
    }
}

void Client::onClientGameTickLogSpecificActionOnlyChanged(const bool gameTickLogSpecificActionOnly)
{
    if (m_gameTickLogSpecificActionOnly != gameTickLogSpecificActionOnly) {
        LOG_PLAYER_ACTION(QString("[收到信号] 只允许记录指定游戏动作: %1 -> %2")
                       .arg(m_gameTickLogSpecificActionOnly ? "开启" : "关闭", gameTickLogSpecificActionOnly ? "开启" : "关闭"));
        m_gameTickLogSpecificActionOnly = gameTickLogSpecificActionOnly;
    }
}

void Client::onClientEnableEmptyActionLogChanged(const bool enableEmptyActionLog)
{
    if (m_enableEmptyActionLog != enableEmptyActionLog) {
        LOG_PLAYER_ACTION(QString("[收到信号] 允许记录空动作: %1 -> %2")
                       .arg(m_enableEmptyActionLog ? "开启" : "关闭", enableEmptyActionLog ? "开启" : "关闭"));
        m_enableEmptyActionLog = enableEmptyActionLog;
    }
}

void Client::onClientEnableKeepAliveLogChanged(const bool enableKeepAliveLog)
{
    if (m_enableKeepAliveLog != enableKeepAliveLog) {
        LOG_PLAYER_ACTION(QString("[收到信号] 允许记录心跳包(0x27): %1 -> %2")
                       .arg(m_enableKeepAliveLog ? "开启" : "关闭", enableKeepAliveLog ? "开启" : "关闭"));
        m_enableKeepAliveLog = enableKeepAliveLog;
    }
}

// =========================================================================
// 玩家动作流解析与分类 (AI 反作弊 / Three.js 3D 轨迹 / DotA 战绩总入口)
// =========================================================================

int Client::getActionPayloadLength(const QByteArray &data, int offset) const
{
    if (offset >= data.size()) return -1;
    quint8 actionId = static_cast<quint8>(data[offset]);
    int remaining = data.size() - offset - 1;

    switch (actionId) {
    // -------- 0 字节附加参数 --------
    case 0x01: // Pause
    case 0x02: // Resume
    case 0x04: // Increase game speed
    case 0x05: // Decrease game speed
    case 0x1A: // PreSubselection（无附加字节；旧实现误写为 1 会导致吃掉后续 0x19）
    case 0x20: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: // SP cheats (no args)
    case 0x29: case 0x2A: case 0x2B: case 0x2C: // SP cheats (no args)
    case 0x2F: case 0x30: case 0x31: case 0x32: // SP cheats (no args)
    case 0x61: // ESC
    case 0x66: // Enter choose hero skill submenu（不是 GameCache）
    case 0x67: // Enter choose building submenu
        return 0;

    // -------- 固定长度 --------
    case 0x03: return 1;   // Set game speed
    case 0x75: return 1;   // Arrow key event
    case 0x18: return 2;   // Select group hotkey
    case 0x07: return 4;   // Save game finished
    case 0x2E: return 4;   // Cheat: set time of day (float)
    case 0x27: case 0x28: case 0x2D: return 5; // Cheat: gold/lumber/both
    case 0x1E: case 0x1F: return 5; // Remove unit from building queue
    case 0x50: return 5;   // Change ally options
    case 0x21: return 8;   // Rare unknown (patch <=1.05 style)
    case 0x1D: return 8;   // Cancel hero revival
    case 0x63: case 0x64: case 0x65: return 8; // TriggerSyncReady / Trackable hit/track
    case 0x1B: return 9;   // Select unit (mode + ObjectID×2)
    case 0x1C: return 9;   // Select ground item
    case 0x51: return 9;   // Transfer resources
    case 0x76: return 10;  // Mouse (Reforged+)
    case 0x19: return 12;  // Select subgroup (ItemID + ObjectID×2)
    case 0x62: return 12;  // Scenario / TriggerSleep sync
    case 0x68: return 12;  // Minimap ping
    case 0x10: return 14;  // Unit ability (no target)
    case 0x69: case 0x6A: return 16; // Dialog button / continue-game blocks (同长度)
    case 0x11: return 22;  // Unit ability (point)
    case 0x12: return 30;  // Unit ability (target object)
    case 0x13: return 38;  // Give / drop item
    case 0x14: return 43;  // Ability with two target positions (含 owner 1B)
    case 0x15: return 51;  // Ability two targets + object

    // -------- 变长：选择 / 编队 --------
    case 0x16:
    case 0x17: {
        if (remaining < 3) return -1;
        quint16 count = static_cast<quint8>(data[offset + 2]) |
                       (static_cast<quint8>(data[offset + 3]) << 8);
        int totalLen = 3 + count * 8; // Mode/Group(1) + Count(2) + Count*8
        return (remaining >= totalLen) ? totalLen : -1;
    }

    // -------- 变长：存盘名 / 聊天 --------
    case 0x06: { // Save game (null-terminated name)
        int nullIdx = data.indexOf('\0', offset + 1);
        if (nullIdx == -1) return -1;
        return nullIdx - offset; // 含 '\0'
    }
    case 0x60: { // Trigger chat: Trigger(4)+Event(4)+text\0
        int nullIdx = data.indexOf('\0', offset + 1 + 8);
        if (nullIdx == -1) return -1;
        return nullIdx - offset; // 含 '\0'
    }

    // -------- 变长：GameCache Sync（DotA 战绩走 0x6B）--------
    case 0x6B: // SyncStoredInteger
    case 0x6C: // SyncStoredReal
    case 0x6D: { // SyncStoredBoolean（按 4 字节值对齐，与 Integer/Real 同布局）
        int cur = offset + 1;
        for (int i = 0; i < 3; ++i) {
            int nextNull = data.indexOf('\0', cur);
            if (nextNull == -1) return -1;
            cur = nextNull + 1;
        }
        cur += 4;
        int totalLen = cur - (offset + 1);
        return (remaining >= totalLen) ? totalLen : -1;
    }
    case 0x70: // Sync empty integer
    case 0x71: // Sync empty real
    case 0x72: // Sync empty boolean
    case 0x73: // Sync empty unit
    case 0x74: { // Sync empty string
        int cur = offset + 1;
        for (int i = 0; i < 3; ++i) {
            int nextNull = data.indexOf('\0', cur);
            if (nextNull == -1) return -1;
            cur = nextNull + 1;
        }
        int totalLen = cur - (offset + 1);
        return (remaining >= totalLen) ? totalLen : -1;
    }
    case 0x78: { // BlzSync: id\0 + value\0 + u32
        int cur = offset + 1;
        for (int i = 0; i < 2; ++i) {
            int nextNull = data.indexOf('\0', cur);
            if (nextNull == -1) return -1;
            cur = nextNull + 1;
        }
        cur += 4;
        int totalLen = cur - (offset + 1);
        return (remaining >= totalLen) ? totalLen : -1;
    }

    default:
        // 未知动作：返回 -1，由调用方中止本包解析，避免吞掉整段动作流
        return -1;
    }
}

PlayerActionCategory Client::categorizeAction(quint8 actionId) const
{
    switch (actionId) {
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07:
    case 0x50: case 0x51:
        return PlayerActionCategory::GameControl;

    case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15:
        return PlayerActionCategory::UnitOrder;

    case 0x16: case 0x17: case 0x18: case 0x19: case 0x1A: case 0x1B:
        return PlayerActionCategory::Selection;

    case 0x1C: case 0x1D: case 0x1E: case 0x1F:
    case 0x61: case 0x66: case 0x67: case 0x68: case 0x69: case 0x6A:
        return PlayerActionCategory::ItemAndUI;

    case 0x60:
        return PlayerActionCategory::Chat;

    case 0x6B: case 0x6C: case 0x6D: case 0x6E:
    case 0x70: case 0x71: case 0x72: case 0x73: case 0x74:
    case 0x78:
        return PlayerActionCategory::SyncData;

    case 0x62: case 0x63: case 0x64: case 0x65: case 0x75:
        return PlayerActionCategory::Trigger;

    default:
        return PlayerActionCategory::Unknown;
    }
}

QString Client::getActionName(quint8 actionId) const
{
    switch (actionId) {
    case 0x01: return QString("暂停游戏 (0x01)");
    case 0x02: return QString("继续游戏 (0x02)");
    case 0x03: return QString("设置游戏速度 (0x03)");
    case 0x04: return QString("加快游戏速度 (0x04)");
    case 0x05: return QString("减慢游戏速度 (0x05)");
    case 0x06: return QString("存盘请求 (0x06)");
    case 0x07: return QString("存盘完成 (0x07)");
    case 0x10: return QString("无目标指令/停止 (0x10)");
    case 0x11: return QString("点目标移动/A地 (0x11)");
    case 0x12: return QString("目标单位施法/攻击 (0x12)");
    case 0x13: return QString("物品转移/丢弃 (0x13)");
    case 0x14: return QString("双点目标/迷雾目标 (0x14)");
    case 0x15: return QString("双目标+物品 (0x15)");
    case 0x16: return QString("框选/加减选 (0x16)");
    case 0x17: return QString("编队设置 (0x17)");
    case 0x18: return QString("切换编队 (0x18)");
    case 0x19: return QString("子编队轮换 (0x19)");
    case 0x1A: return QString("预选择 (0x1A)");
    case 0x1B: return QString("选择单位 (0x1B)");
    case 0x1C: return QString("选择地面物品 (0x1C)");
    case 0x1D: return QString("取消英雄复活 (0x1D)");
    case 0x1E: return QString("取消训练/研发队列 (0x1E)");
    case 0x1F: return QString("取消建筑建造 (0x1F)");
    case 0x50: return QString("修改同盟选项 (0x50)");
    case 0x51: return QString("转交资源 (0x51)");
    case 0x60: return QString("游戏聊天/命令 (0x60)");
    case 0x61: return QString("按ESC键 (0x61)");
    case 0x62: return QString("场景/触发器同步 (0x62)");
    case 0x63: return QString("TriggerSyncReady (0x63)");
    case 0x64: return QString("Trackable点击 (0x64)");
    case 0x65: return QString("Trackable悬停 (0x65)");
    case 0x66: return QString("英雄技能加点菜单 (0x66)");
    case 0x67: return QString("建造子菜单 (0x67)");
    case 0x68: return QString("小地图信号 (0x68)");
    case 0x69: return QString("对话框按钮点击 (0x69)");
    case 0x6A: return QString("对话框任意按钮 (0x6A)");
    case 0x6B: return QString("DotA战绩/GameCache同步 (0x6B)");
    case 0x6C: return QString("GameCache同步Real (0x6C)");
    case 0x6D: return QString("GameCache同步Boolean (0x6D)");
    case 0x6E: return QString("GameCache同步Unit (0x6E)");
    case 0x70: return QString("GameCache清空Integer (0x70)");
    case 0x71: return QString("GameCache清空Real (0x71)");
    case 0x72: return QString("GameCache清空Boolean (0x72)");
    case 0x73: return QString("GameCache清空Unit (0x73)");
    case 0x74: return QString("GameCache清空String (0x74)");
    case 0x75: return QString("方向键事件 (0x75)");
    case 0x78: return QString("BlzSync同步数据 (0x78)");
    default:   return QString("未知动作 (0x%1)").arg(QString::number(actionId, 16).toUpper().rightJustified(2, '0'));
    }
}

void Client::processPlayerActions(quint8 pid, const QString &playerName, const QByteArray &actionData)
{
    if (actionData.isEmpty()) return;

    int offset = 0;
    int dataSize = actionData.size();

    while (offset < dataSize) {
        quint8 actionId = static_cast<quint8>(actionData[offset]);
        int paramLen = getActionPayloadLength(actionData, offset);

        if (paramLen < 0 || offset + 1 + paramLen > dataSize) {
            // 数据包截断或解析越界，记录畸形动作包审计并退出保护
            if (m_acMonitor) {
                m_acMonitor->onMalformedAction(pid, actionId, offset, dataSize - offset);
            }
            break;
        }

        if (m_acMonitor) {
            m_acMonitor->onPlayerAction(pid, actionId);
        }

        ParsedPlayerAction action;
        action.actionId = actionId;
        action.category = categorizeAction(actionId);
        action.actionName = getActionName(actionId);
        action.payloadLength = paramLen;
        action.payload = actionData.mid(offset + 1, paramLen);

        // 提取指令/技能 ID (Flags(2) 之后的 4 字节)，用于识别回城(TP)等物品技能
        if (actionId >= 0x10 && actionId <= 0x15 && paramLen >= 6) {
            action.orderId = *reinterpret_cast<const quint32*>(action.payload.constData() + 2);
        }

        // 提取核心业务数据 (坐标、目标、聊天、同步)
        if (actionId == 0x11 && paramLen >= 22) {
            // 点目标移动 / A地: Flags(2) + AbilityId(4) + Order(8) + X(4 float) + Y(4 float)
            const char *raw = action.payload.constData();
            action.targetX = *reinterpret_cast<const float*>(raw + 14);
            action.targetY = *reinterpret_cast<const float*>(raw + 18);
            action.hasTargetPos = true;
        } else if (actionId == 0x12 && paramLen >= 30) {
            // 单位目标 / 攻击 / 施法: ... + X(4) + Y(4) + TargetUnitId1(4) + TargetUnitId2(4)
            const char *raw = action.payload.constData();
            action.targetX = *reinterpret_cast<const float*>(raw + 14);
            action.targetY = *reinterpret_cast<const float*>(raw + 18);
            action.hasTargetPos = true;
            action.targetUnitId1 = *reinterpret_cast<const quint32*>(raw + 22);
            action.targetUnitId2 = *reinterpret_cast<const quint32*>(raw + 26);
        } else if (actionId == 0x60 && paramLen >= 9) {
            // 聊天文本: TriggerHandle(4) + EventHandle(4) + text\0
            action.chatText = QString::fromLocal8Bit(action.payload.mid(8).constData()).trimmed();
        } else if ((actionId == 0x6B || actionId == 0x6C || actionId == 0x6D) && paramLen >= 7) {
            // DotA / GameCache 同步: CacheName\0 + MissionKey\0 + Key\0 + Value(4B)
            // 注意：0x66 是英雄技能菜单（0 字节），绝不是 GameCache
            int cur = 0;
            int n1 = action.payload.indexOf('\0', cur);
            if (n1 != -1) {
                action.syncCacheName = QString::fromLatin1(action.payload.mid(cur, n1 - cur));
                cur = n1 + 1;
                int n2 = action.payload.indexOf('\0', cur);
                if (n2 != -1) {
                    action.syncMissionKey = QString::fromLatin1(action.payload.mid(cur, n2 - cur));
                    cur = n2 + 1;
                    int n3 = action.payload.indexOf('\0', cur);
                    if (n3 != -1 && cur + (n3 - cur) + 1 + 4 <= action.payload.size()) {
                        action.syncKey = QString::fromLatin1(action.payload.mid(cur, n3 - cur));
                        cur = n3 + 1;
                        action.syncValue = *reinterpret_cast<const quint32*>(action.payload.constData() + cur);
                        action.hasSyncData = true;
                    }
                }
            }
        }

        // 输出统一结构化日志
        logParsedPlayerAction(pid, playerName, action);

        // 记录单条动作到该玩家当局历史容器中 (用于赛后 3D 轨迹与 AI 分析)
        recordPlayerAction(pid, action);

        if (action.hasSyncData) {
            updateDotaLiveSyncData(action.syncMissionKey, action.syncKey, action.syncValue);
        }

        // 检查是否收到 DotA 胜负结算信号 Global/Winner，交由 AntiCheatMonitor 多端投票确认后触发归档与结算
        if (action.hasSyncData
            && action.syncKey == QLatin1String("Winner")
            && action.syncMissionKey.compare(QLatin1String("Global"), Qt::CaseInsensitive) == 0) {
            if (m_acMonitor) {
                LOG_PLAYER_ACTION(QString("🗳 [DotA 胜负投票] 收到玩家 %1 (PID %2) Global/Winner = %3")
                                      .arg(playerName).arg(pid).arg(action.syncValue));
                m_acMonitor->submitWinnerVote(pid, action.syncValue);
            } else {
                LOG_PLAYER_ACTION(QString("🏆 [DotA 胜负已定] 收到 Global/Winner = %1 结算信号，立即持久化全员动作流并执行天梯结算").arg(action.syncValue));
                saveAllPlayerMatchLogs();
                settleMatchResult(static_cast<quint8>(action.syncValue));
            }
        }

        offset += (1 + paramLen);
    }
}

void Client::logParsedPlayerAction(quint8 pid, const QString &playerName, const ParsedPlayerAction &action) const
{
    // 根据主开关、采样频率以及特定动作筛选决定是否打印日志
    bool shouldLog = false;
    if (m_enableGameTickLog) {
        if (m_gameTickLogSpecificActionOnly) {
            // 仅记录特定关键动作（聊天 0x60、GameCache 0x6B、目标施法 0x12、物品 0x13、编队 0x17 等）
            if (action.actionId == 0x60 || action.actionId == 0x6B ||
                action.actionId == 0x12 || action.actionId == 0x13 || action.actionId == 0x17 ||
                action.category == PlayerActionCategory::Chat || action.category == PlayerActionCategory::SyncData) {
                shouldLog = true;
            }
        } else {
            // 关键数据同步与聊天依然保底记录，普通高频动作（如 0x11 移动）按频率采样
            if (action.hasSyncData || !action.chatText.isEmpty()) {
                shouldLog = true;
            } else {
                shouldLog = (m_gameTickLogFrequency <= 1) || (m_actionLogCount % m_gameTickLogFrequency == 0);
            }
        }
    }

    if (!shouldLog) return;

    QString categoryStr;
    switch (action.category) {
    case PlayerActionCategory::GameControl: categoryStr = "🎮 游戏控制"; break;
    case PlayerActionCategory::UnitOrder:   categoryStr = "🎯 单位指令"; break;
    case PlayerActionCategory::Selection:   categoryStr = "🖱 选择编队"; break;
    case PlayerActionCategory::ItemAndUI:   categoryStr = "📦 物品界面"; break;
    case PlayerActionCategory::Chat:        categoryStr = "💬 玩家聊天"; break;
    case PlayerActionCategory::SyncData:    categoryStr = "🔄 数据同步"; break;
    case PlayerActionCategory::Trigger:     categoryStr = "⚙ 触发器"; break;
    default:                                categoryStr = "❓ 未知类别"; break;
    }

    QString extra;
    if (action.hasTargetPos) {
        extra = QString("目标坐标: (%1, %2)").arg(QString::number(action.targetX, 'f', 1), QString::number(action.targetY, 'f', 1));
        if (action.targetUnitId1 != 0 || action.targetUnitId2 != 0) {
            extra += QString(" | 目标单位: 0x%1-0x%2")
                     .arg(QString::number(action.targetUnitId1, 16).toUpper())
                     .arg(QString::number(action.targetUnitId2, 16).toUpper());
        }
    } else if (!action.chatText.isEmpty()) {
        extra = QString("文本: [%1]").arg(action.chatText);
    } else if (action.hasSyncData) {
        extra = QString("GameCache: [%1] 作用域: [%2] 键: [%3] = %4")
                .arg(action.syncCacheName, action.syncMissionKey, action.syncKey)
                .arg(action.syncValue);
    }

    LOG_PLAYER_ACTION(QString("📥 [动作拦截] 玩家: %1 (PID: %2) | %3 | %4 %5")
                   .arg(playerName).arg(pid)
                   .arg(categoryStr)
                   .arg(action.actionName)
                   .arg(extra.isEmpty() ? "" : QString("| %1").arg(extra)));
}

// =========================================================================
// 玩家全场动作历史归档与管理 (用于 Three.js 3D 轨迹还原与 AI 反作弊离线分析)
// =========================================================================

void Client::initPlayerMatchLogs()
{
    m_playerMatchLogs.clear();
    m_matchStartTime = QDateTime::currentMSecsSinceEpoch();
    m_matchLogsSaved = false;
    m_matchSettled = false;
    m_dotaLiveStats.clear();
    m_initialMatchSlots.clear();
    m_dotaEventDedupMap.clear();
    m_dotaWinnerMinutes = 0;
    m_dotaWinnerSeconds = 0;

    // 启动本局反作弊监控（从 war3bot.ini [anticheat] 读取可覆盖参数）
    if (m_acMonitor) {
        QSettings acCfg(getIniPath(), QSettings::IniFormat);
        acCfg.beginGroup(QStringLiteral("anticheat"));
        AntiCheatMonitor::Config cfg;
        cfg.enabled             = acCfg.value(QStringLiteral("enabled"), true).toBool();
        cfg.enforceWinnerVote   = acCfg.value(QStringLiteral("enforce_winner_vote"), true).toBool();
        cfg.winnerVoteTimeoutMs = acCfg.value(QStringLiteral("winner_vote_timeout_ms"), 8000).toInt();
        cfg.winnerMinVotes      = acCfg.value(QStringLiteral("winner_min_votes"), 2).toInt();
        cfg.orderApmLimit       = acCfg.value(QStringLiteral("order_apm_limit"), 600).toInt();
        acCfg.endGroup();
        m_acMonitor->setConfig(cfg);

        QHash<quint8, QString> humans;
        for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
            if (it.key() != m_botPid) {
                humans.insert(it.key(), it.value().name);
            }
        }
        m_acMonitor->beginMatch(humans, m_matchStartTime);
    }

    static const quint8 DOTA_COMBAT_COLORS[10] = { 1, 2, 3, 4, 5, 7, 8, 9, 10, 11 };
    for (int i = 0; i < m_gameSlots.size() && i < 10; ++i) {
        const GameSlot &gs = m_gameSlots[i];
        if (gs.pid == 0 || gs.pid == m_botPid || gs.computer == Computer) {
            continue;
        }
        auto pit = m_players.constFind(gs.pid);
        if (pit == m_players.constEnd()) {
            continue;
        }
        const QString &pName = pit.value().name;
        if (pName.isEmpty() || pName.compare(QLatin1String("Computer"), Qt::CaseInsensitive) == 0) {
            continue;
        }
        InitialMatchSlot ims;
        ims.slot = static_cast<quint8>(i);
        ims.color = (gs.color > 0) ? gs.color : DOTA_COMBAT_COLORS[i];
        ims.pid = gs.pid;
        ims.team = (i < 5) ? 1 : 2;
        ims.userName = pName;
        ims.clientId = pit.value().clientId;
        m_initialMatchSlots.append(ims);
    }

    QString room = m_gameCreateInfo.roomName.isEmpty() ? "DotaMatch" : m_gameCreateInfo.roomName;
    room.replace(QRegularExpression("[^a-zA-Z0-9_\\-\\.]"), "_");
    m_currentMatchId = QString("%1_%2")
                           .arg(QDateTime::fromMSecsSinceEpoch(m_matchStartTime).toString("yyyyMMdd_hhmmss"))
                           .arg(room);

    const QMap<int, QString> initialPlayerMap = getDotaPlayerNameMap();
    int sentinelCpuCount = 0;
    int scourgeCpuCount = 0;
    for (int i = 0; i < m_gameSlots.size() && i < 10; ++i) {
        const GameSlot &slot = m_gameSlots[i];
        if (slot.slotStatus == Occupied && slot.computer == Computer) {
            if (i < 5) sentinelCpuCount++;
            else scourgeCpuCount++;
        }
    }
    
    for (auto it = m_players.constBegin(); it != m_players.constEnd(); ++it) {
        quint8 pid = it.key();
        if (pid == m_botPid) continue;

        PlayerMatchActionLog matchLog;
        matchLog.matchId = m_currentMatchId;
        matchLog.playerName = it.value().name;
        matchLog.clientId = it.value().clientId;
        matchLog.pid = pid;
        matchLog.gameStartMs = m_matchStartTime;
        matchLog.sentinelComputers = sentinelCpuCount;
        matchLog.scourgeComputers = scourgeCpuCount;
        matchLog.roomPlayers = initialPlayerMap;
        if (!matchLog.playerName.isEmpty() && matchLog.playerName.compare(QLatin1String("Computer"), Qt::CaseInsensitive) != 0) {
            matchLog.roomPlayers.insert(static_cast<int>(pid), matchLog.playerName);
            const int slotIdx = getSlotIndexByPid(pid);
            if (slotIdx >= 0 && slotIdx < m_gameSlots.size() && m_gameSlots[slotIdx].color > 0) {
                matchLog.roomPlayers.insert(static_cast<int>(m_gameSlots[slotIdx].color), matchLog.playerName);
            }
        }
        matchLog.records.reserve(4500); // 预分配 4500 条动作内存，避免中途反复扩容

        m_playerMatchLogs[pid] = matchLog;
    }

    LOG_PLAYER_ACTION(QString("🎮 [全场归档初始化] 比赛ID: %1 | 登记玩家数: %2")
                          .arg(m_currentMatchId)
                          .arg(m_playerMatchLogs.size()));
}

void Client::recordPlayerAction(quint8 pid, const ParsedPlayerAction &action)
{
    if (!m_playerMatchLogs.contains(pid)) return;

    qint64 now = QDateTime::currentMSecsSinceEpoch();
    quint32 offsetMs = static_cast<quint32>(m_matchStartTime > 0 ? qMax<qint64>(0, now - m_matchStartTime) : 0);

    ActionRecord rec;
    rec.timeOffsetMs = offsetMs;
    rec.actionId     = action.actionId;
    rec.x            = action.hasTargetPos ? action.targetX : 0.0f;
    rec.y            = action.hasTargetPos ? action.targetY : 0.0f;
    rec.targetId     = action.targetUnitId1;
    rec.orderId      = action.orderId;

    if (!action.chatText.isEmpty()) {
        rec.extra = action.chatText;
    } else if (action.hasSyncData) {
        rec.extra = QString("%1:%2=%3").arg(action.syncMissionKey, action.syncKey).arg(action.syncValue);
        // 如果同步了英雄选择信息 (Key="9")
        if (action.syncKey == "9") {
            m_playerMatchLogs[pid].heroId = action.syncValue;
        }
    }

    m_playerMatchLogs[pid].records.append(rec);
}

void Client::saveAllPlayerMatchLogs()
{
    if (m_matchLogsSaved) return;
    if (m_playerMatchLogs.isEmpty()) return;

    qint64 endMs = QDateTime::currentMSecsSinceEpoch();
    m_matchLogsSaved = true;

    LOG_PLAYER_ACTION(QString("💾 [全场动作归档] 正在将比赛 %1 的玩家全量动作压缩持久化...")
                          .arg(m_currentMatchId));

    for (auto it = m_playerMatchLogs.begin(); it != m_playerMatchLogs.end(); ++it) {
        it.value().gameEndMs = endMs;
        // 过滤掉没有任何动作的空记录
        if (it.value().records.isEmpty()) continue;
        savePlayerMatchLog(it.value());
    }
}

void Client::savePlayerMatchLog(const PlayerMatchActionLog &matchLog)
{
    QJsonObject root;
    root["matchId"]      = matchLog.matchId;
    root["player"]       = matchLog.playerName;
    root["clientId"]     = matchLog.clientId;
    root["pid"]          = matchLog.pid;
    root["heroId"]       = QString::number(matchLog.heroId, 16).toUpper();
    root["gameStartMs"]  = matchLog.gameStartMs;
    root["gameEndMs"]    = matchLog.gameEndMs;
    root["durationMs"]   = static_cast<qint64>(matchLog.gameEndMs - matchLog.gameStartMs);
    root["totalActions"] = matchLog.records.size();

    // 写入实时反作弊监控快照（供数据统计页与离线审计复盘合并展示）
    if (m_acMonitor && m_acMonitor->isActive()) {
        QJsonObject acObj;
        acObj["acStatus"]       = m_acMonitor->matchStatus();
        acObj["playerFrozen"]   = m_acMonitor->isPlayerFrozen(matchLog.playerName);
        acObj["comparedFrames"] = static_cast<qint64>(m_acMonitor->comparedFrames());

        QJsonArray playerDets;
        const QJsonArray allDets = m_acMonitor->detectionsToJson();
        for (const QJsonValue &v : allDets) {
            const QJsonObject d = v.toObject();
            if (d.value("userName").toString().compare(matchLog.playerName, Qt::CaseInsensitive) == 0) {
                playerDets.append(d);
            }
        }
        acObj["detections"] = playerDets;
        root["acReport"] = acObj;
    }

    // 格式约定说明: [timeOffsetMs, actionId, x, y, targetId, extra, orderId]
    root["format"]       = "t,a,x,y,target,ext,order";

    QJsonObject playersObj;
    QMap<int, QString> mergedPlayers = matchLog.roomPlayers;
    const QMap<int, QString> liveMap = getDotaPlayerNameMap();
    for (auto pit = liveMap.constBegin(); pit != liveMap.constEnd(); ++pit) {
        mergedPlayers.insert(pit.key(), pit.value());
    }
    for (auto pit = mergedPlayers.constBegin(); pit != mergedPlayers.constEnd(); ++pit) {
        playersObj.insert(QString::number(pit.key()), pit.value());
    }
    if (!playersObj.isEmpty()) {
        root["players"] = playersObj;
    }
    root["sentinelComputers"] = matchLog.sentinelComputers;
    root["scourgeComputers"]  = matchLog.scourgeComputers;
    
    QJsonArray actionMatrix;
    for (const auto &rec : matchLog.records) {
        QJsonArray row;
        row.append(static_cast<qint64>(rec.timeOffsetMs));
        row.append(rec.actionId);
        row.append(static_cast<double>(rec.x));
        row.append(static_cast<double>(rec.y));
        row.append(static_cast<qint64>(rec.targetId));
        if (!rec.extra.isEmpty() || rec.orderId != 0) {
            row.append(rec.extra);
        }
        if (rec.orderId != 0) {
            row.append(static_cast<qint64>(rec.orderId));
        }
        actionMatrix.append(row);
    }
    root["actions"] = actionMatrix;

    // 转换为 Compact JSON 并采用 Zlib 压缩
    QByteArray rawJson = QJsonDocument(root).toJson(QJsonDocument::Compact);
    QByteArray compressedData = qCompress(rawJson, 9); // 最高压缩级别

    // 安全用户名目录
    QString safeName = matchLog.playerName;
    safeName.replace(QRegularExpression("[^a-zA-Z0-9_\\-\\.]"), "_");
    QString baseDir = QString("data/player_actions/%1").arg(safeName);
    QDir dir(baseDir);
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    QString fileName = QString("match_%1_%2.dat")
                           .arg(QDateTime::fromMSecsSinceEpoch(matchLog.gameStartMs).toString("yyyyMMdd_hhmmss"))
                           .arg(matchLog.matchId);
    QString fullPath = dir.filePath(fileName);

    QFile file(fullPath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(compressedData);
        file.close();
        LOG_PLAYER_ACTION(QString("💾 [动作日志已保存] 玩家: %1 | 文件: %2 | 动作数: %3 | 原体积: %4 KB -> 压缩后: %5 KB")
                              .arg(matchLog.playerName)
                              .arg(fileName)
                              .arg(matchLog.records.size())
                              .arg(rawJson.size() / 1024.0, 0, 'f', 1)
                              .arg(compressedData.size() / 1024.0, 0, 'f', 1));
    } else {
        LOG_ERROR(QString("❌ [动作日志保存失败] 无法创建文件: %1").arg(fullPath));
    }

    // 自动清理，保持最近 100 场比赛动作数据
    cleanupOldMatchLogs(baseDir, 100);
}

void Client::cleanupOldMatchLogs(const QString &playerDir, int maxKeepCount)
{
    QDir dir(playerDir);
    if (!dir.exists()) return;

    QStringList filters;
    filters << "match_*.dat";
    QFileInfoList fileList = dir.entryInfoList(filters, QDir::Files, QDir::Name | QDir::Reversed);

    if (fileList.size() > maxKeepCount) {
        for (int i = maxKeepCount; i < fileList.size(); ++i) {
            QString path = fileList.at(i).absoluteFilePath();
            if (QFile::remove(path)) {
                LOG_PLAYER_ACTION(QString("🧹 [历史淘汰] 玩家动作历史超过 %1 场，删除旧档案: %2")
                                      .arg(maxKeepCount)
                                      .arg(fileList.at(i).fileName()));
            }
        }
    }
}

bool Client::isLiveMatchActive() const
{
    return m_matchStartTime > 0 && !m_matchLogsSaved && !m_playerMatchLogs.isEmpty();
}

QString Client::currentMatchId() const
{
    return m_currentMatchId;
}

QString Client::currentRoomName() const
{
    return m_gameCreateInfo.roomName.isEmpty() ? QStringLiteral("DotaMatch") : m_gameCreateInfo.roomName;
}

qint64 Client::matchStartTime() const
{
    return m_matchStartTime;
}

QList<quint8> Client::liveMatchPlayerPids() const
{
    return m_playerMatchLogs.keys();
}

QJsonObject Client::buildLiveMatchJsonObject(quint8 pid, bool includeActions) const
{
    QJsonObject root;
    if (!m_playerMatchLogs.contains(pid)) return root;

    const PlayerMatchActionLog &matchLog = m_playerMatchLogs.value(pid);
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

    root["matchId"]      = matchLog.matchId;
    root["player"]       = matchLog.playerName;
    root["clientId"]     = matchLog.clientId;
    root["pid"]          = matchLog.pid;
    root["heroId"]       = QString::number(matchLog.heroId, 16).toUpper();
    root["gameStartMs"]  = matchLog.gameStartMs;
    root["gameEndMs"]    = nowMs;
    root["durationMs"]   = static_cast<qint64>(qMax<qint64>(0, nowMs - matchLog.gameStartMs));
    root["totalActions"] = matchLog.records.size();
    root["format"]       = "t,a,x,y,target,ext,order";
    root["isLive"]       = true;
    root["sentinelComputers"] = matchLog.sentinelComputers;
    root["scourgeComputers"]  = matchLog.scourgeComputers;

    if (!includeActions) {
        return root;
    }

    QJsonObject playersObj;
    QMap<int, QString> mergedPlayers = matchLog.roomPlayers;
    const QMap<int, QString> liveMap = getDotaPlayerNameMap();
    for (auto pit = liveMap.constBegin(); pit != liveMap.constEnd(); ++pit) {
        mergedPlayers.insert(pit.key(), pit.value());
    }
    for (auto pit = mergedPlayers.constBegin(); pit != mergedPlayers.constEnd(); ++pit) {
        playersObj.insert(QString::number(pit.key()), pit.value());
    }
    if (!playersObj.isEmpty()) {
        root["players"] = playersObj;
    }
    
    QJsonArray actionMatrix;
    for (const auto &rec : matchLog.records) {
        QJsonArray row;
        row.append(static_cast<qint64>(rec.timeOffsetMs));
        row.append(rec.actionId);
        row.append(static_cast<double>(rec.x));
        row.append(static_cast<double>(rec.y));
        row.append(static_cast<qint64>(rec.targetId));
        if (!rec.extra.isEmpty() || rec.orderId != 0) {
            row.append(rec.extra);
        }
        if (rec.orderId != 0) {
            row.append(static_cast<qint64>(rec.orderId));
        }
        actionMatrix.append(row);
    }
    root["actions"] = actionMatrix;
    return root;
}

void Client::updateDotaLiveSyncData(const QString &missionKey, const QString &key, quint32 value)
{
    auto isHumanDotaColor = [](int colorId) -> bool {
        return (colorId >= 1 && colorId <= 5) || (colorId >= 7 && colorId <= 11);
    };
    auto teamOfColor = [](int colorId) -> int {
        if (colorId >= 1 && colorId <= 5) return 1;
        if (colorId >= 7 && colorId <= 11) return 2;
        return 0;
    };
    auto checkEventDuplicate = [this](const QString &eventKey, quint32 eventVal) -> bool {
        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        const QString dedupKey = QString("%1=%2").arg(eventKey).arg(eventVal);
        const qint64 prevMs = m_dotaEventDedupMap.value(dedupKey, 0);
        if (prevMs > 0 && (nowMs - prevMs) < 1500) {
            return true;
        }
        m_dotaEventDedupMap.insert(dedupKey, nowMs);
        return false;
    };

    if (missionKey.compare(QLatin1String("Global"), Qt::CaseInsensitive) == 0) {
        if (key == QLatin1String("m")) {
            m_dotaWinnerMinutes = static_cast<int>(value);
        } else if (key == QLatin1String("s")) {
            m_dotaWinnerSeconds = static_cast<int>(value);
        }
        return;
    }

    if (missionKey.compare(QLatin1String("Data"), Qt::CaseInsensitive) == 0) {
        // 1. SWO 周期性正/反补/打野同步 (每 210 游戏秒约 262.5 现实秒触发一次)
        if (key.startsWith(QLatin1String("CSK"))) {
            bool okColor = false;
            int colorId = key.mid(3).toInt(&okColor);
            if (okColor && isHumanDotaColor(colorId)) {
                m_dotaLiveStats[colorId].lastHits = static_cast<int>(value);
            }
            return;
        }
        if (key.startsWith(QLatin1String("CSD"))) {
            bool okColor = false;
            int colorId = key.mid(3).toInt(&okColor);
            if (okColor && isHumanDotaColor(colorId)) {
                m_dotaLiveStats[colorId].denies = static_cast<int>(value);
            }
            return;
        }
        if (key.startsWith(QLatin1String("NK"))) {
            bool okColor = false;
            int colorId = key.mid(2).toInt(&okColor);
            if (okColor && isHumanDotaColor(colorId)) {
                m_dotaLiveStats[colorId].neutralKills = static_cast<int>(value);
            }
            return;
        }
        // 2. 英雄升级实时广播 Level<等级> = <玩家颜色编号>
        if (key.startsWith(QLatin1String("Level"))) {
            bool okLvl = false;
            int lvl = key.mid(5).toInt(&okLvl);
            int colorId = static_cast<int>(value);
            if (okLvl && lvl > 0 && isHumanDotaColor(colorId)) {
                m_dotaLiveStats[colorId].level = qMax(m_dotaLiveStats[colorId].level, lvl);
            }
            return;
        }
        // 3. 强退瞬间补刀/野怪快照 CK<a>D<b>N<c> = <玩家颜色编号>
        if (key.startsWith(QLatin1String("CK"))) {
            static const QRegularExpression ckRe(QStringLiteral("^CK(\\d+)D(\\d+)N(\\d+)$"));
            const QRegularExpressionMatch m = ckRe.match(key);
            if (m.hasMatch()) {
                int colorId = static_cast<int>(value);
                if (isHumanDotaColor(colorId)) {
                    DotaLivePlayerStat &st = m_dotaLiveStats[colorId];
                    st.lastHits = m.captured(1).toInt();
                    st.denies = m.captured(2).toInt();
                    st.neutralKills = m.captured(3).toInt();
                }
            }
            return;
        }
        // 4. 实时击杀/死亡广播 Hero<受害者颜色ID> = <击杀者颜色ID> (1500ms 窗口去重，终局 1..7 权威覆盖)
        if (key.startsWith(QLatin1String("Hero"))) {
            bool okVictim = false;
            int victimColor = key.mid(4).toInt(&okVictim);
            int killerColor = static_cast<int>(value);
            if (okVictim && isHumanDotaColor(victimColor) && !checkEventDuplicate(key, value)) {
                m_dotaLiveStats[victimColor].deaths += 1;
                if (isHumanDotaColor(killerColor) && teamOfColor(killerColor) != teamOfColor(victimColor)) {
                    m_dotaLiveStats[killerColor].kills += 1;
                }
            }
            return;
        }
        // 5. 实时助攻广播 Assist<助攻者颜色ID> = <受害者颜色ID>
        if (key.startsWith(QLatin1String("Assist"))) {
            bool okAssist = false;
            int assistColor = key.mid(6).toInt(&okAssist);
            if (okAssist && isHumanDotaColor(assistColor) && !checkEventDuplicate(key, value)) {
                m_dotaLiveStats[assistColor].assists += 1;
            }
            return;
        }
        // 6. 实时拆塔与破兵营事件 Tower* / Rax*
        if (key.startsWith(QLatin1String("Tower"))) {
            int killerColor = static_cast<int>(value);
            if (isHumanDotaColor(killerColor) && !checkEventDuplicate(key, value)) {
                m_dotaLiveStats[killerColor].towers += 1;
            }
            return;
        }
        if (key.startsWith(QLatin1String("Rax"))) {
            int killerColor = static_cast<int>(value);
            if (isHumanDotaColor(killerColor) && !checkEventDuplicate(key, value)) {
                m_dotaLiveStats[killerColor].rax += 1;
            }
            return;
        }
        return;
    }

    bool ok = false;
    int slot = missionKey.toInt(&ok);
    if (!ok || slot < 0 || slot >= 12) {
        return;
    }

    if (key == QLatin1String("1")) {
        m_dotaLiveStats[slot].kills = static_cast<int>(value);
    } else if (key == QLatin1String("2")) {
        m_dotaLiveStats[slot].deaths = static_cast<int>(value);
    } else if (key == QLatin1String("3")) {
        m_dotaLiveStats[slot].lastHits = static_cast<int>(value);
    } else if (key == QLatin1String("4")) {
        m_dotaLiveStats[slot].denies = static_cast<int>(value);
    } else if (key == QLatin1String("5")) {
        m_dotaLiveStats[slot].assists = static_cast<int>(value);
    } else if (key == QLatin1String("6")) {
        m_dotaLiveStats[slot].gold = static_cast<int>(value);
    } else if (key == QLatin1String("7")) {
        m_dotaLiveStats[slot].neutralKills = static_cast<int>(value);
    } else if (key.startsWith(QLatin1String("8_"))) {
        bool okIdx = false;
        int itemIdx = key.mid(2).toInt(&okIdx);
        if (okIdx && itemIdx >= 0 && itemIdx < 6) {
            m_dotaLiveStats[slot].items[itemIdx] = value;
        }
    } else if (key == QLatin1String("9")) {
        if (value != 0) {
            m_dotaLiveStats[slot].heroId = value;
        }
    }
}

namespace {

QString normalizeLadderMode(QString raw)
{
    raw = raw.trimmed().toLower();
    while (raw.startsWith(QLatin1Char('-')) || raw.startsWith(QLatin1Char('#'))) {
        raw.remove(0, 1);
    }
    return raw.trimmed();
}

/** 仅 5v5 标准模式（含 83/TB）或 SOLO 1v1 允许写入天梯 */
bool isEligibleLadderMode(const QString &rawMode)
{
    const QString mode = normalizeLadderMode(rawMode);
    if (mode.isEmpty()) {
        return false;
    }
    static const QRegularExpression re(
        QStringLiteral("^(ap|cm|rd|sd|ar|xl)(83)?(tb)?$|^solo(83)?$"),
        QRegularExpression::CaseInsensitiveOption);
    return re.match(mode).hasMatch();
}

} // namespace

void Client::settleMatchResult(quint8 winnerTeam)
{
    if (m_matchSettled) {
        return;
    }
    m_matchSettled = true;

    const QString rawMode = m_gameCreateInfo.gameMode.isEmpty()
            ? QStringLiteral("ap")
            : m_gameCreateInfo.gameMode;
    const QString ladderMode = normalizeLadderMode(rawMode);
    const bool debugMode = BotManager::instance()->isRunningDebugMode();

    if (!isEligibleLadderMode(ladderMode)) {
        LOG_PLAYER_ACTION(QStringLiteral("⛔ [天梯结算] 非正规模式 [%1] 禁止写入数据库（仅 5v5 / SOLO 1v1；debug=%2）")
                              .arg(rawMode, debugMode ? QStringLiteral("on") : QStringLiteral("off")));
        return;
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    int durationSec = static_cast<int>(qMax(qint64(60), (nowMs - m_matchStartTime) / 1000));
    if (m_dotaWinnerMinutes > 0 || m_dotaWinnerSeconds > 0) {
        durationSec = qMax(60, m_dotaWinnerMinutes * 60 + m_dotaWinnerSeconds);
    }
    static const quint8 DOTA_COMBAT_COLORS[10] = { 1, 2, 3, 4, 5, 7, 8, 9, 10, 11 };
    QHash<int, InitialMatchSlot> initialBySlot;
    for (const auto &ims : qAsConst(m_initialMatchSlots)) {
        initialBySlot.insert(ims.slot, ims);
    }
    quint32 numMatchId = static_cast<quint32>(qHash(m_currentMatchId) & 0x7FFFFFFF);

    QVector<PlayerMatchStats> playerStatsList;
    const QMap<int, QString> playerNames = getDotaPlayerNameMap();

    // 针对 DotA 的 10 个战斗槽位 (0~4 近卫，5~9 天灾)
    for (int i = 0; i < m_gameSlots.size() && i < 10; ++i) {
        const GameSlot &slot = m_gameSlots[i];
        const bool hasInitial = initialBySlot.contains(i);
        const InitialMatchSlot initSlot = hasInitial ? initialBySlot.value(i) : InitialMatchSlot();
        const int statKeyColor = (slot.color > 0) ? static_cast<int>(slot.color)
                                                  : (hasInitial && initSlot.color > 0 ? static_cast<int>(initSlot.color) : static_cast<int>(DOTA_COMBAT_COLORS[i]));

        if (slot.slotStatus != 2 && slot.slotStatus != 1 && !hasInitial) { // 2 为 Occupied，1 为 Closed
            // 如果该槽位没有分配有效玩家且未映射名字，则跳过
            if (!playerNames.contains(slot.pid) && !playerNames.contains(slot.color)) {
                continue;
            }
        }

        PlayerMatchStats p;
        p.slot = static_cast<quint8>(i);
        p.team = (i < 5) ? 1 : 2; // 0..4 为近卫(Team 1)，5..9 为天灾(Team 2)

        bool playerOnline = false;
        if (slot.pid != 0 && m_players.contains(slot.pid)) {
            p.userName = m_players[slot.pid].name;
            p.clientId = m_players[slot.pid].clientId;
            playerOnline = true;
        } else if (hasInitial) {
            // 若玩家中途离线导致 handlePlayerLeave 清空当前槽位，使用开局快照保留结算并标记为逃跑
            p.userName = initSlot.userName;
            p.clientId = initSlot.clientId;
            if (initSlot.pid != 0 && m_players.contains(initSlot.pid)) {
                playerOnline = true;
            }
        } else {
            p.userName = playerNames.value(statKeyColor, playerNames.value(slot.pid, ""));
            if (m_playerMatchLogs.contains(slot.pid)) {
                p.clientId = m_playerMatchLogs[slot.pid].clientId;
            }
        }

        if (p.userName.isEmpty() || p.userName.compare(QLatin1String("Computer"), Qt::CaseInsensitive) == 0) {
            continue;
        }

        const int lookupKey = m_dotaLiveStats.contains(statKeyColor) ? statKeyColor : (m_dotaLiveStats.contains(i) ? i : -1);
        if (lookupKey >= 0) {
            const DotaLivePlayerStat &live = m_dotaLiveStats[lookupKey];
            p.kills     = live.kills;
            p.deaths    = live.deaths;
            p.assists   = live.assists;
            p.lastHits  = live.lastHits;
            p.denies    = live.denies;
            p.gold      = live.gold;
            p.heroLevel = qBound(1, live.level, 25);
            if (live.heroId != 0) {
                p.heroCode = QString::number(live.heroId, 16).toUpper();
            }
        }

        if (!playerOnline) {
            p.isAbandon = true;
        }

        // 从数据库读取当前真实天梯分
        p.oldScore = DbManager::instance().ladderScore(p.userName);
        playerStatsList.append(p);
    }

    if (playerStatsList.isEmpty()) {
        LOG_PLAYER_ACTION("⚠ [天梯结算] 未检测到当局有效玩家，跳过天梯结算");
        return;
    }

    // 1. 调用天梯积分引擎计算（写入真实模式，供本地 MySQL / API 对齐）
    MatchSettlementResult settlement = LadderScoreEngine::calculate(
        numMatchId, winnerTeam, durationSec, ladderMode, playerStatsList);

    LOG_GAME_MATCH(QStringLiteral("📊 [天梯结算] mode=%1 players=%2 debug=%3 → 本地库+API")
                       .arg(ladderMode)
                       .arg(playerStatsList.size())
                       .arg(debugMode ? QStringLiteral("on") : QStringLiteral("off")));

    // 2. 反作弊状态检查：若本局命中强证据，则冻结本地加减分，等待人工/离线审计裁决
    const bool acFrozen = (m_acMonitor && m_acMonitor->isMatchFrozen());
    if (acFrozen) {
        LOG_WARNING(QString("🛡 [反作弊] 比赛 #%1 命中强证据，已冻结本地天梯积分结算，交由 War3Angular 标记为 FROZEN 待审")
                        .arg(numMatchId));
    } else {
        DbManager::instance().applyMatchSettlement(settlement);
    }

    // 3. 构建并广播结算协议包 S_C_MATCH_RESULT
    SCMatchResultPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.matchId = settlement.matchId;
    pkt.winnerTeam = settlement.winnerTeam;
    pkt.durationSec = static_cast<quint16>(qBound(0, settlement.durationSeconds, 65535));
    pkt.playerCount = static_cast<quint8>(qMin(settlement.players.size(), 10));

    for (int i = 0; i < pkt.playerCount; ++i) {
        const PlayerMatchStats &p = settlement.players.at(i);
        MatchPlayerResultWire &wire = pkt.players[i];
        memset(&wire, 0, sizeof(wire));

        const QByteArray userUtf8 = p.userName.toUtf8();
        memcpy(wire.userName, userUtf8.constData(), qMin(userUtf8.size(), int(sizeof(wire.userName) - 1)));

        const QByteArray clientUtf8 = p.clientId.toUtf8();
        memcpy(wire.clientId, clientUtf8.constData(), qMin(clientUtf8.size(), int(sizeof(wire.clientId) - 1)));

        const QByteArray heroUtf8 = p.heroCode.toUtf8();
        memcpy(wire.heroCode, heroUtf8.constData(), qMin(heroUtf8.size(), int(sizeof(wire.heroCode) - 1)));

        wire.oldScore   = static_cast<quint16>(qBound(0, p.oldScore, 65535));
        wire.deltaScore = static_cast<qint16>(p.deltaScore);
        wire.newScore   = static_cast<quint16>(qBound(0, p.newScore, 65535));
        wire.team       = p.team;
        wire.slot       = p.slot;
        wire.kills      = static_cast<quint16>(p.kills);
        wire.deaths     = static_cast<quint16>(p.deaths);
        wire.assists    = static_cast<quint16>(p.assists);
        wire.lastHits   = static_cast<quint16>(p.lastHits);
        wire.denies     = static_cast<quint16>(p.denies);
        wire.isWinner   = p.isWinner ? 1 : 0;
        wire.isMvp      = p.isMvp ? 1 : 0;
        wire.isAbandon  = p.isAbandon ? 1 : 0;
        wire.isSvp      = p.isSvp ? 1 : 0;
    }

    // 广播给房间内的所有启动器客户端
    if (NetManager::instance()) {
        for (const auto &p : settlement.players) {
            if (!p.clientId.isEmpty()) {
                NetManager::instance()->sendTcpPayload(p.clientId, S_C_MATCH_RESULT, &pkt, sizeof(pkt));
            }
        }
    }

    // 4. 打印终局精美战报日志
    LOG_GAME_MATCH("┌────────────────────────────────────────────────────────");
    LOG_GAME_MATCH(QString("🏆 [DotA 天梯战报] 比赛 #%1 | 胜利方: %2 | 时长: %3 分钟")
                   .arg(numMatchId)
                   .arg(winnerTeam == 1 ? "近卫军团" : "天灾军团")
                   .arg(durationSec / 60));
    for (const auto &p : settlement.players) {
        LOG_GAME_MATCH(QString("│ %1 [%2] %3 | 英雄: %4 | K/D/A: %5/%6/%7 | 补刀: %8/%9 | 评分: %10 | 天梯分: %11 (%12%13) %14")
                       .arg(p.team == 1 ? "近卫" : "天灾")
                       .arg(p.slot)
                       .arg(p.userName, -12)
                       .arg(p.heroCode.isEmpty() ? "----" : p.heroCode)
                       .arg(p.kills).arg(p.deaths).arg(p.assists)
                       .arg(p.lastHits).arg(p.denies)
                       .arg(p.performanceScore, 0, 'f', 1)
                       .arg(p.newScore)
                       .arg(p.deltaScore >= 0 ? "+" : "")
                       .arg(p.deltaScore)
                       .arg(p.isMvp ? "👑 [MVP]" : (p.isSvp ? "🛡️ [SVP]" : (p.isAbandon ? "🏃 [逃跑]" : ""))));
    }
    LOG_GAME_MATCH("└────────────────────────────────────────────────────────");

    // 5. 异步特权安全上报至 War3Angular Web API (带 HMAC-SHA256 签名体系)
    QJsonObject apiPayload;
    apiPayload["matchId"] = static_cast<qint64>(numMatchId);
    apiPayload["mode"] = ladderMode;
    apiPayload["winnerTeam"] = winnerTeam;
    apiPayload["durationSeconds"] = durationSec;
    apiPayload["debugMode"] = debugMode;
    QSettings localCfg(getIniPath(), QSettings::IniFormat);
    localCfg.beginGroup(QStringLiteral("server"));
    const bool isLocalServer = localCfg.value(QStringLiteral("is_local"), false).toBool();
    localCfg.endGroup();
    apiPayload["localMode"] = isLocalServer || debugMode;
    if (m_acMonitor) {
        apiPayload["acStatus"] = m_acMonitor->matchStatus();
        const QJsonArray acDets = m_acMonitor->detectionsToJson();
        if (!acDets.isEmpty()) {
            apiPayload["acDetections"] = acDets;
        }
    }

    QJsonArray playerArr;
    for (const auto &p : settlement.players) {
        QJsonObject pObj;
        pObj["userName"] = p.userName;
        pObj["team"] = p.team;
        pObj["slot"] = p.slot;
        pObj["heroCode"] = p.heroCode;
        pObj["heroName"] = p.heroName;
        pObj["kills"] = p.kills;
        pObj["deaths"] = p.deaths;
        pObj["assists"] = p.assists;
        pObj["lastHits"] = p.lastHits;
        pObj["denies"] = p.denies;
        pObj["gold"] = p.gold;
        pObj["isAbandon"] = p.isAbandon;
        playerArr.append(pObj);
    }
    apiPayload["players"] = playerArr;

    const QByteArray rawBody = QJsonDocument(apiPayload).toJson(QJsonDocument::Compact);
    const qint64 reqTimestamp = QDateTime::currentSecsSinceEpoch();
    const QString nonce = QUuid::createUuid().toString(QUuid::WithoutBraces);

    // 与 Launcher GlobalConfig.bnetApiAddress 对齐：http://{bnet.server}/api
    // 优先级：LADDER_API_BASE > war3bot.ini [ladder] api_base > [bnet] server 推导 > 现网默认
    QSettings ladderCfg(getIniPath(), QSettings::IniFormat);
    ladderCfg.beginGroup(QStringLiteral("ladder"));
    QString apiBase = ladderCfg.value(QStringLiteral("api_base")).toString().trimmed();
    const QString iniSecret = ladderCfg.value(QStringLiteral("bot_secret_key")).toString().trimmed();
    ladderCfg.endGroup();

    const QByteArray envApiBase = qgetenv("LADDER_API_BASE");
    if (!envApiBase.isEmpty()) {
        apiBase = QString::fromUtf8(envApiBase).trimmed();
    } else if (apiBase.isEmpty()) {
        ladderCfg.beginGroup(QStringLiteral("bnet"));
        const QString bnetHost = ladderCfg.value(QStringLiteral("server"),
                                                 QStringLiteral("139.155.155.166")).toString().trimmed();
        ladderCfg.endGroup();
        apiBase = bnetHost.isEmpty()
                ? QStringLiteral("http://139.155.155.166/api")
                : QStringLiteral("http://%1/api").arg(bnetHost);
    }
    while (apiBase.endsWith(QLatin1Char('/'))) {
        apiBase.chop(1);
    }

    const QByteArray envSecret = qgetenv("BOT_SECRET_KEY");
    const QString SECRET_KEY = !envSecret.isEmpty()
            ? QString::fromUtf8(envSecret)
            : (!iniSecret.isEmpty() ? iniSecret
                                    : QStringLiteral("War3_Bot_Ladder_Secret_Token_2026"));

    const QByteArray signBase = QString("%1.%2.%3.%4")
                                    .arg(reqTimestamp)
                                    .arg(nonce)
                                    .arg(numMatchId)
                                    .arg(QString::fromUtf8(rawBody))
                                    .toUtf8();
    const QByteArray signature = QMessageAuthenticationCode::hash(
        signBase, SECRET_KEY.toUtf8(), QCryptographicHash::Sha256).toHex();

    // 基址已含 /api（与 bnetApiAddress 同），路径为 /ladder/settle
    QString settlePath = apiBase;
    if (settlePath.endsWith(QStringLiteral("/api"))) {
        settlePath += QStringLiteral("/ladder/settle");
    } else if (!settlePath.contains(QStringLiteral("/ladder/settle"))) {
        settlePath += QStringLiteral("/api/ladder/settle");
    }
    const QUrl settleUrl(settlePath);
    QNetworkRequest apiReq(settleUrl);
    apiReq.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    apiReq.setRawHeader("X-Bot-Timestamp", QByteArray::number(reqTimestamp));
    apiReq.setRawHeader("X-Bot-Nonce", nonce.toUtf8());
    apiReq.setRawHeader("X-Bot-Signature", signature);

    LOG_GAME_MATCH(QString("🌐 [天梯上报] POST %1").arg(settleUrl.toString()));

    QNetworkAccessManager *nam = new QNetworkAccessManager(this);
    connect(nam, &QNetworkAccessManager::finished, this, [nam, settleUrl](QNetworkReply *reply) {
        if (reply->error() == QNetworkReply::NoError) {
            LOG_GAME_MATCH(QString("🌐 [API 上报成功] 天梯战报已同步: %1").arg(settleUrl.toString()));
        } else {
            LOG_GAME_MATCH(QString("⚠ [API 上报告警] %1 → %2")
                           .arg(settleUrl.toString(), reply->errorString()));
        }
        reply->deleteLater();
        nam->deleteLater();
    });
    nam->post(apiReq, rawBody);
}
