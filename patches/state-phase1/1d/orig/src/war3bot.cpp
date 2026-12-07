#include "war3bot.h"
#include "bot.h"
#include "logger.h"
#include "netmanager.h"
#include "botmanager.h"
#include "monitorworker.h"

#include <QNetworkAccessManager>
#include <QNetworkInterface>
#include <QCoreApplication>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkProxy>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QJsonObject>
#include <QUdpSocket>
#include <QJsonArray>
#include <QFileInfo>
#include <QProcess>
#include <QtGlobal>
#include <QDir>

War3Bot *War3Bot::instance()
{
    static War3Bot s_instance;
    return &s_instance;
}

War3Bot::War3Bot(QObject *parent)
    : QObject(parent)
    , m_botListModel(new BotListModel(this))
    , m_botPortModel(new PortListModel(this))
    , m_systemPortModel(new PortListModel(this))
{
    m_configPath = "config/war3bot.ini";
    loadSettings();

    // 初始化后台监控工作线程
    m_worker = new MonitorWorker();
    m_worker->moveToThread(&m_workerThread);

    connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &War3Bot::requestPortScan, m_worker, &MonitorWorker::scanPorts);
    connect(this, &War3Bot::requestMetrics, m_worker, &MonitorWorker::collectMetrics);
    connect(this, &War3Bot::requestLoadJson, m_worker, &MonitorWorker::loadJsonFile);

    // 接收 Worker 异步扫描的系统端口列表
    connect(m_worker, &MonitorWorker::portsScanned, this, [this](const QList<PortData> &ports) {
        if (m_systemPortModel) {
            m_systemPortModel->setPorts(ports);
        }
        emit dataChanged();
    });

    // 接收 Worker 异步采集的指标
    connect(m_worker, &MonitorWorker::metricsCollected, this,
            [this](const QString &sysCpu, const QString &sysRam, const QList<BotMetricResult> &botMetrics) {
                m_cpuUsage = sysCpu;
                m_totalMemory = sysRam;

                if (m_botListModel && BotManager::instance()) {

                    for (const auto &item : botMetrics) {
                        m_lastCpuUsage[item.userName] = item.cpuStr;

                        auto bot = BotManager::instance()->getBotByBotUserName(item.userName, false);
                        QString botRamStr = bot ? bot->getRamUsageString() : "0.0 MB";
                        m_lastRamUsage[item.userName] = botRamStr;
                        if (bot) {
                            m_botListModel->updateBot(Bot::botStateToString(bot->state),
                                                      item.userName,
                                                      bot->assignedThreadName,
                                                      bot->assignedThreadCode,
                                                      bot->client ? bot->client->getListenPort(false) : 0,
                                                      item.cpuStr,
                                                      botRamStr);
                        }
                    }
                }
                emit dataChanged();
            });

    // 接收 Worker 异步载入的 JSON 数据
    connect(m_worker, &MonitorWorker::jsonLoaded, this, [this](const QJsonArray &data, const QString &path) {
        if (!data.isEmpty()) {
            m_botListModel->loadBots(data);
            LOG_BOT_INFO(QString("✅ [异步加载] JSON 账号库解析完毕: %1").arg(path));
            // 载入完成后，立刻将当前活跃的 Bot 状态刷回 Model，防止被初始数据覆盖
            syncActiveBotsToModel();
        }
    });

    m_workerThread.start();

    // 配置文件变更监听
    m_fileWatcher = new QFileSystemWatcher(this);
    m_fileWatcher->addPath(getCurrentJsonPath());
    connect(m_fileWatcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
        emit requestLoadJson(path);
    });

    // Bot 状态变动：保留已有的 CPU/RAM 缓存，绝不抹除为 ""
    connect(BotManager::instance(), &BotManager::botStateChanged, this, [this](const BotState botState,
                                                                               const QString &username,
                                                                               const QString &threadName,
                                                                               const QString &threadCode,
                                                                               const quint16 port) {
        if (m_botListModel) {
            QString cpu = m_lastCpuUsage.value(username, "0.0%");
            QString ram = m_lastRamUsage.value(username, "0.0 MB");
            m_botListModel->updateBot(Bot::botStateToString(botState), username, threadName, threadCode, port, cpu, ram);
        }
        refreshBotPorts();
    });

    // Bot 端口变动
    connect(BotManager::instance(), &BotManager::botPortChanged, this, [this](const BotState botState,
                                                                              const QString &username,
                                                                              const QString &threadName,
                                                                              const QString &threadCode,
                                                                              const quint16 port) {
        if (m_botListModel) {
            QString cpu = m_lastCpuUsage.value(username, "0.0%");
            QString ram = m_lastRamUsage.value(username, "0.0 MB");
            m_botListModel->updateBot(Bot::botStateToString(botState), username, threadName, threadCode, port, cpu, ram);
        }
        refreshBotPorts();
        rebuildGameList();
    });


    connect(BotManager::instance(), &BotManager::showInformation, this, &War3Bot::showInformation, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::threadAssigned, this, &War3Bot::onBotThreadAssigned, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::massDisconnectDetected, this, &War3Bot::massDisconnectDetected, Qt::QueuedConnection);
    connect(BotManager::instance(), &BotManager::gameListUpdated, this, &War3Bot::onGameListUpdated, Qt::QueuedConnection);

    // 连接网络管理器业务信号
    connect(NetManager::instance(), &NetManager::clientExpired, BotManager::instance(), &BotManager::onBotClientExpired);
    connect(NetManager::instance(), &NetManager::commandReceived, BotManager::instance(), &BotManager::onBotCommandReceived);

    // 异步获取地址
    connect(this, &War3Bot::serverAddressResolved, this, &War3Bot::onServerAddressResolved);

    // 启动数据自动刷新定时器（1 秒一次）
    m_refreshTimer = new QTimer(this);
    connect(m_refreshTimer, &QTimer::timeout, this, &War3Bot::updateData);
    m_refreshTimer->start(1000);

    // 停止服务倒计时定时器
    m_stopTimer = new QTimer(this);
    connect(m_stopTimer, &QTimer::timeout, this, &War3Bot::onStopTick);

    // 初始化时立即执行一次系统端口扫描与模型刷新
    refreshBotModel(true);
    refreshSystemPorts();
}

War3Bot::~War3Bot()
{
    stopServer();
    m_workerThread.quit();
    m_workerThread.wait();
}

void War3Bot::loadSettings() {
    QSettings settings(m_configPath, QSettings::IniFormat);
    settings.setIniCodec("UTF-8");

    // [server]
    m_isLocal = settings.value("server/is_local", false).toBool();
    m_controlAddr = settings.value("server/control_addr", "127.0.0.1").toString();
    m_controlPort = settings.value("server/control_port", 6116).value<quint16>();
    m_broadcastPort = settings.value("server/broadcast_port", 6112).value<quint16>();
    m_enableBroadcast = settings.value("server/enable_broadcast", false).value<bool>();
    m_serverName = settings.value("server/server_name", "Custom").toString().trimmed();
    emit serverNameChanged();

    // [bnet]
    m_bnetServer = settings.value("bnet/server", "127.0.0.1").toString();
    m_bnetPort = settings.value("bnet/port", 6112).value<quint16>();

    // [log]
    m_logLevel = settings.value("log/level", "info").toString();
    m_logEnableConsole = settings.value("log/enable_console", true).toBool();
    m_logFile = settings.value("log/log_file", "war3bot.log").toString();
    m_logMaxSize = settings.value("log/max_size", 5000000).toLongLong();
    m_logBackupCount = settings.value("log/backup_count", 5).toInt();
    m_enableGameTickLog = settings.value("log/enable_game_tick", true).toBool();
    m_gameTickLogFrequency = settings.value("log/game_tick_frequency", 1).toInt();
    m_gameTickLogSpecificActionOnly = settings.value("log/game_tick_specific_action", false).toBool();
    m_enableEmptyActionLog = settings.value("log/enable_empty_action", false).toBool();
    m_enableKeepAliveLog = settings.value("log/enable_keep_alive", false).toBool();

    // [bots]
    m_listNumber = settings.value("bots/list_number", 1).value<quint16>();
    m_initCount = settings.value("bots/init_count", 10).value<quint16>();
    m_botDisplayName = settings.value("bots/display_name", "CC.Dota.XXX").value<QString>();
    m_autoGenerate = settings.value("bots/auto_generate", false).value<bool>();
    m_portStart = settings.value("bots/port_start", 6113).value<quint16>();
    m_portEnd = settings.value("bots/port_end", 7113).value<quint16>();

    // [mysql]
    m_dbHost = settings.value("mysql/host", "127.0.0.1").value<QString>();
    m_dbPort = settings.value("mysql/port", 3306).value<quint16>();
    m_dbUser = settings.value("mysql/user", "root").value<QString>();
    m_dbPass = settings.value("mysql/pass", "").value<QString>();

    emit isLocalChanged();
    emit controlAddrChanged();
    emit botModelChanged();
    emit settingsChanged();
    emit logLevelChanged();
    emit logEnableConsoleChanged();
    emit logFileChanged();
    emit logMaxSizeChanged();
    emit logBackupCountChanged();
    emit enableGameTickLogChanged(m_enableGameTickLog);
    emit gameTickLogFrequencyChanged(m_gameTickLogFrequency);
    emit gameTickLogSpecificActionOnlyChanged(m_gameTickLogSpecificActionOnly);
    emit enableEmptyActionLogChanged(m_enableEmptyActionLog);
    emit enableKeepAliveLogChanged(m_enableKeepAliveLog);
}

void War3Bot::loadSettingsFromFile(const QString &configPath)
{
    if (configPath.isEmpty()) {
        LOG_ERROR("启动配置文件路径为空，无法重新载入设置");
        return;
    }

    m_configPath = configPath;
    loadSettings();
}

bool War3Bot::saveStartupIdentity(const QString &serverName, int listNumber, const QString &displayName)
{
    const QString cleanServerName = serverName.trimmed();
    const QString cleanDisplayName = displayName.trimmed();
    if (cleanServerName.isEmpty() || cleanDisplayName.isEmpty() || listNumber < 0 || listNumber > 65535) {
        LOG_ERROR("启动身份配置无效，服务器名称、显示名称不能为空且机器人库序号必须在 0 到 65535 之间");
        return false;
    }
    if (m_configPath.isEmpty()) {
        LOG_ERROR("启动身份配置保存失败：配置文件路径为空");
        return false;
    }

    QSettings settings(m_configPath, QSettings::IniFormat);
    settings.setIniCodec("UTF-8");
    settings.setValue("server/server_name", cleanServerName);
    settings.setValue("bots/list_number", listNumber);
    settings.setValue("bots/display_name", cleanDisplayName);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        LOG_ERROR(QString("启动身份配置写入失败: %1").arg(m_configPath));
        return false;
    }

    const bool serverNameUpdated = m_serverName != cleanServerName;
    m_serverName = cleanServerName;
    m_listNumber = static_cast<quint16>(listNumber);
    m_botDisplayName = cleanDisplayName;
    if (serverNameUpdated) {
        emit serverNameChanged();
    }
    emit settingsChanged();
    return true;
}

void War3Bot::saveAllSettings() {
    QSettings settings(m_configPath, QSettings::IniFormat);
    settings.setIniCodec("UTF-8");

    settings.setValue("server/control_port", m_controlPort);
    settings.setValue("server/broadcast_port", m_broadcastPort);
    settings.setValue("server/enable_broadcast", m_enableBroadcast);
    settings.setValue("server/server_name", m_serverName);

    settings.setValue("log/level", m_logLevel);
    settings.setValue("log/enable_console", m_logEnableConsole);
    settings.setValue("log/log_file", m_logFile);
    settings.setValue("log/max_size", m_logMaxSize);
    settings.setValue("log/backup_count", m_logBackupCount);
    settings.setValue("log/enable_game_tick", m_enableGameTickLog);
    settings.setValue("log/game_tick_frequency", m_gameTickLogFrequency);
    settings.setValue("log/game_tick_specific_action", m_gameTickLogSpecificActionOnly);
    settings.setValue("log/enable_empty_action", m_enableEmptyActionLog);
    settings.setValue("log/enable_keep_alive", m_enableKeepAliveLog);

    settings.setValue("bnet/server", m_bnetServer);
    settings.setValue("bnet/port", m_bnetPort);

    settings.setValue("bots/list_number", m_listNumber);
    settings.setValue("bots/init_count", m_initCount);
    settings.setValue("bots/display_name", m_botDisplayName);
    settings.setValue("bots/auto_generate", m_autoGenerate);
    settings.setValue("bots/port_start", m_portStart);
    settings.setValue("bots/port_end", m_portEnd);

    settings.setValue("mysql/host", m_dbHost);
    settings.setValue("mysql/port", m_dbPort);
    settings.setValue("mysql/user", m_dbUser);
    settings.setValue("mysql/pass", m_dbPass);

    settings.sync();
}

QString War3Bot::mainThreadId() const
{
    auto id = QCoreApplication::instance()->thread()->currentThreadId();
    return "0x" + QString::number(reinterpret_cast<quintptr>(id), 16).toUpper();
}

void War3Bot::selectControlAddr(const QString &ip)
{
    if (ip.isEmpty() || m_controlAddr == ip) return;

    m_controlAddr = ip;
    emit controlAddrChanged();

    // 持久化保存
    QSettings settings(m_configPath, QSettings::IniFormat);
    settings.setValue("server/control_addr", ip);
    settings.sync();

    LOG_APP_RUN(QString("📝 [管理员指定] 对外端点已手动指定为: %1").arg(ip));

    // 同步给所有在线 Bot 客户端
    if (BotManager::instance()) {
        for (const auto &bot : BotManager::instance()->getAllBots()) {
            if (bot && bot->client) {
                bot->client->getListenAddr(false);
            }
        }
    }
}

QStringList War3Bot::availableLocalIps() const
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

QString War3Bot::getLocalPrimaryIPv4() const
{
    QStringList candidates = availableLocalIps();
    if (!candidates.isEmpty()) {
        return candidates.first(); // 经过优先级排序后，第一个必定是 192.168 或最佳 IP！
    }
    return "127.0.0.1";
}

QString War3Bot::getCurrentJsonPath() const
{
    QFileInfo configInfo(m_configPath);
    QString dirPath = configInfo.absolutePath();
    return dirPath + QString("/bots_auto_%1.json").arg(m_listNumber, 2, 10, QChar('0'));
}

bool War3Bot::jsonFileChanged() const
{
    QString currentPath = getCurrentJsonPath();
    QFileInfo fileInfo(currentPath);

    if (!fileInfo.exists()) {
        return false;
    }

    qint64 currentModifiedTime = fileInfo.lastModified().toMSecsSinceEpoch();
    return (m_lastJsonFilePath != currentPath || m_lastJsonModifiedTime != currentModifiedTime);
}

QJsonArray War3Bot::readJsonFromFile()
{
    QString currentPath = getCurrentJsonPath();
    QFile file(currentPath);

    if (!file.open(QIODevice::ReadOnly)) {
        LOG_ERROR(QString("❌ [BotModel] 无法打开账号文件: %1").arg(currentPath));
        return QJsonArray();
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (doc.isNull() || !doc.isArray()) {
        LOG_ERROR(QString("❌ [BotModel] JSON 格式解析失败: %1").arg(currentPath));
        return QJsonArray();
    }

    QFileInfo fileInfo(currentPath);
    m_lastJsonFilePath = currentPath;
    m_lastJsonModifiedTime = fileInfo.lastModified().toMSecsSinceEpoch();

    LOG_INFO(QString("✅ [BotModel] 成功从硬盘加载并解析 JSON 数据: %1").arg(currentPath));
    return doc.array();
}

void War3Bot::resolvePublicAddressAsync()
{
    LOG_APP_RUN("🌐 [公网探测] 正在异步并发获取公网出口 IP...");

    QNetworkAccessManager *manager = new QNetworkAccessManager(this);
    manager->setProxy(QNetworkProxy::NoProxy); // 强制绕过代理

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
    timeoutTimer->start(4000); // 最长等待 4 秒

    // 超时兜底处理
    connect(timeoutTimer, &QTimer::timeout, manager, [this, manager, hasFinished]() {
        if (*hasFinished) return;
        *hasFinished = true;

        LOG_WARNING("❌ [公网探测] 超时，启动局域网兜底");
        QString fallbackIp = getLocalPrimaryIPv4();
        if (fallbackIp.isEmpty()) fallbackIp = "127.0.0.1";

        m_controlAddr = fallbackIp;
        emit controlAddrChanged(); // 🔥 直接刷新 QML 显示

        QSettings settings(m_configPath, QSettings::IniFormat);
        settings.setValue("server/control_addr", fallbackIp);
        settings.sync();

        manager->deleteLater();
    });

    for (const QString &url : apiUrls) {
        QNetworkRequest request((QUrl(url)));
        request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) War3Bot/3.1");
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

        QNetworkReply *reply = manager->get(request);

        connect(reply, &QNetworkReply::finished, manager, [this, reply, manager, pendingCount, hasFinished, url]() {
            reply->deleteLater();
            if (*hasFinished) return;

            (*pendingCount)--;

            if (reply->error() == QNetworkReply::NoError) {
                QString outIp = QString::fromUtf8(reply->readAll()).trimmed();
                QHostAddress testAddr(outIp);

                if (!testAddr.isNull() && testAddr.protocol() == QAbstractSocket::IPv4Protocol) {
                    *hasFinished = true; // 锁定状态

                    LOG_APP_RUN(QString("✅ [公网探测] 成功获取公网 IP: %1 (最速响应源: %2)").arg(outIp, url));

                    // 1. 更新内存并直接触发 QML 界面刷新
                    m_controlAddr = outIp;
                    emit controlAddrChanged();

                    // 2. 写回 INI 配置文件
                    QSettings settings(m_configPath, QSettings::IniFormat);
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
                    settings.setIniCodec("UTF-8");
#endif
                    settings.setValue("server/control_addr", outIp);
                    settings.sync();
                    emit serverAddressResolved(outIp, false);

                    // 3. 通知所有在线机器人更新端点
                    if (BotManager::instance()) {
                        for (const auto &bot : BotManager::instance()->getAllBots()) {
                            if (bot && bot->client) {
                                bot->client->getListenAddr(false);
                            }
                        }
                    }

                    manager->deleteLater();
                    return;
                }
            }

            // 全部失败兜底
            if (*pendingCount == 0 && !(*hasFinished)) {
                *hasFinished = true;
                QString fallbackIp = getLocalPrimaryIPv4();
                if (fallbackIp.isEmpty()) fallbackIp = "127.0.0.1";

                m_controlAddr = fallbackIp;
                emit controlAddrChanged();

                QSettings settings(m_configPath, QSettings::IniFormat);
                settings.setValue("server/control_addr", fallbackIp);
                settings.sync();

                manager->deleteLater();
            }
        });
    }
}

void War3Bot::syncActiveBotsToModel()
{
    if (!BotManager::instance() || !m_botListModel) return;

    for (const QPointer<Bot> &bot : BotManager::instance()->getAllBots()) {
        if (bot) {
            QString user = bot->userName;
            QString cpu  = m_lastCpuUsage.value(user, "0.0%");
            quint16 port = bot->client ? bot->client->getListenPort(false) : 0;
            QString botRamStr = bot->getRamUsageString();

            m_botListModel->updateBot(Bot::botStateToString(bot->state),
                                      user,
                                      bot->assignedThreadName,
                                      bot->assignedThreadCode,
                                      port,
                                      cpu,
                                      botRamStr);
        }
    }
}

void War3Bot::refreshBotModel(bool force)
{
    if (force || jsonFileChanged()) {
        LOG_BOT_INFO(QString("🔄 [模型刷新] 触发磁盘配置重新载入 (原因: %1)")
                         .arg(force ? "强制刷新" : "JSON文件修改"));

        QJsonArray newArray = readJsonFromFile();
        if (!newArray.isEmpty()) {
            m_botListModel->loadBots(newArray);
            // 关键：载入后把活着机器人的真实状态立即回填，防止全变离线
            syncActiveBotsToModel();
            LOG_BOT_INFO(QString("  └─ 📁 [模型刷新] 成功载入并同步了 %1 个机器人配置").arg(newArray.size()));
        } else {
            LOG_BOT_INFO("  └─ ⚠️ [模型刷新] 读取 JSON 文件为空或解析失败");
        }
    } else {
        // 如果文件没变，仅仅是刷新活体 Bot 状态
        syncActiveBotsToModel();
    }
}

void War3Bot::refreshSystemPorts()
{
    quint16 start = m_portStart > 0 ? m_portStart : 6113;
    quint16 end   = m_portEnd > m_portStart ? m_portEnd : 7113;

    QHash<quint16, QString> botPortMap;
    if (BotManager::instance()) {
        for (const QPointer<Bot> &bot : BotManager::instance()->getAllBots()) {
            // 只要分配了监听端口，无论连接状态为何，都判定为归属该机器人
            if (bot && bot->client) {
                quint16 p = bot->client->getListenPort(false);
                if (p > 0) {
                    botPortMap.insert(p, bot->userName);
                }
            }
        }
    }
    emit requestPortScan(start, end, botPortMap);
}

void War3Bot::refreshBotPorts()
{
    if (!BotManager::instance()) {
        if (m_botPortModel) m_botPortModel->setPorts({});
        return;
    }

    QList<PortData> newSnapshot;
    const auto &bots = BotManager::instance()->getAllBots();

    for (const QPointer<Bot> &bot : bots) {
        if (!bot || !bot->client) continue;

        quint16 p = bot->client->getListenPort(false);
        if (p == 0) continue;

        PortData item;
        item.port = p;
        item.owner = bot->userName;
        item.isMyBot = true;
        item.state = bot->client->isConnected() ? "已连接" : "未连接";
        item.username = bot->userName;
        item.connected = bot->client->isConnected();

        newSnapshot.append(item);
    }

    if (m_botPortModel) {
        m_botPortModel->setPorts(newSnapshot);
    }
}

bool War3Bot::isRunning() const
{
    return NetManager::instance() && NetManager::instance()->isRunning();
}

void War3Bot::initiateStopSequence() {
    if (m_isStopping) return;

    m_isStopping = true;
    m_stopCountdown = 60;
    m_stopTimer->start(1000);

    LOG_INFO("⚠ [System] 停止序列已发起，将在 60 秒后关闭服务。按取消键中止。");
    emit dataChanged();
}

void War3Bot::cancelStopSequence() {
    if (!m_isStopping) return;

    m_isStopping = false;
    m_stopTimer->stop();
    m_stopCountdown = 60;

    LOG_INFO("✅ [System] 停止序列已由用户取消，服务继续运行。");
    emit dataChanged();
}

void War3Bot::onStopTick() {
    m_stopCountdown--;

    if (m_stopCountdown <= 0) {
        m_stopTimer->stop();
        m_isStopping = false;
        executeFinalStop();
    } else {
        emit dataChanged();
    }
}

void War3Bot::executeFinalStop()
{
    LOG_APP_RUN("🛑 [System] 倒计时结束，执行强制安全停止...");

    if (m_refreshTimer) m_refreshTimer->stop();
    if (BotManager::instance()) BotManager::instance()->cleanup();
    if (NetManager::instance()) NetManager::instance()->stopServer();

    m_totalCount    = 0;
    m_onlineCount   = 0;
    m_idleCount     = 0;
    m_gamingCount   = 0;
    m_waitingCount  = 0;
    m_creatingCount = 0;

    m_uptime          = "0s";
    m_serverStartTime = QDateTime();

    if (m_botPortModel) m_botPortModel->setPorts({});

    // 停止服务后，刷新一次系统端口（展示释放后的系统状态）
    refreshSystemPorts();

    // 停止服务时，将端口写回 6116
    if (!m_configPath.isEmpty() && QFile::exists(m_configPath)) {
        QSettings settings(m_configPath, QSettings::IniFormat);
        settings.setValue("server/control_port", 6116);
        settings.sync();
        LOG_APP_RUN("│   ├─ 💾 服务停止，控制端口已重置回 6116 并同步写入配置文件");
    }

    LOG_APP_RUN("✨ [System] 服务已关闭。");
    emit dataChanged();
}

void War3Bot::stopServer() {
    executeFinalStop();
}

void War3Bot::startServer()
{
    quint16 controlPort = 6116;

    if (!m_configPath.isEmpty() && QFile::exists(m_configPath)) {
        QSettings settings(m_configPath, QSettings::IniFormat);
        quint16 configControlPort = settings.value("server/control_port", 0).value<quint16>();
        if (configControlPort == 0) {
            configControlPort = settings.value("server/port", 6116).value<quint16>();
        }

        if (configControlPort > 0) {
            controlPort = configControlPort;
            LOG_APP_RUN(QString("📑 [Config] 从配置文件载入监听端口: %1").arg(controlPort));
        } else {
            controlPort = 6116;
            LOG_APP_RUN(QString("ℹ [Config] 配置文件未设置端口或格式错误，使用默认值: 6116"));
        }
    } else {
        LOG_WARNING(QString("⚠ [Config] 配置文件不可用，使用默认端口: %1").arg(controlPort));
    }

    this->startServer(controlPort, m_configPath);
}

bool War3Bot::startServer(quint16 port, const QString &configFile)
{
    LOG_APP_RUN("🚀 [System] 正在初始化服务核心...");
    m_configPath = configFile;

    if (m_configPath.isEmpty()) {
        QStringList searchPaths;
#ifdef Q_OS_LINUX
        searchPaths << "/etc/War3Bot/config/war3bot.ini";
        searchPaths << "/etc/War3Bot/war3bot.ini";
#endif
        searchPaths << QCoreApplication::applicationDirPath() + "/config/war3bot.ini";
        searchPaths << "config/war3bot.ini";

        for (const QString &path : qAsConst(searchPaths)) {
            if (QFile::exists(path)) {
                m_configPath = path;
                LOG_APP_RUN(QString("│   ✅ 匹配到有效配置: %1").arg(QDir::toNativeSeparators(m_configPath)));
                break;
            }
        }
    }

    // 1. 先启动网络中心 NetManager (开启 UDP/TCP 的 6116 监听)
    if (!NetManager::instance()->startServer(port, m_configPath)) {
        LOG_CRITICAL("❌ 端口绑定失败，核心服务启动中止！");
        return false;
    }

    m_serverStartTime = QDateTime::currentDateTime();
    m_uptime = "0s";

    // 2. 刷新写入 control_port
    QSettings settings(m_configPath, QSettings::IniFormat);
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
    settings.setIniCodec("UTF-8");
#endif
    m_pendingBotCount = settings.value("bots/init_count", 10).value<quint16>();
    settings.setValue("server/control_port", port);
    settings.sync();
    LOG_APP_RUN(QString("│   └─ 💾 control_port %1 已写入配置文件").arg(port));

    setControlPort(port);
    BotManager::instance()->setControlPort(port);

    // 3. 本地模式 vs 公网模式
    bool isLocalMode = settings.value("server/is_local", false).toBool();

    if (isLocalMode) {
        // --- 本地模式：优先沿用已配置的非回环地址；否则自动探测本机 IPv4 ---
        LOG_APP_RUN("├─ 🏠 [本地模式] 激活 (is_local = true)...");

        QString configuredAddr = settings.value("server/control_addr", "").toString().trimmed();
        QString localIp;
        if (!configuredAddr.isEmpty()
            && configuredAddr != QStringLiteral("127.0.0.1")
            && !configuredAddr.startsWith(QStringLiteral("127."))) {
            localIp = configuredAddr;
            LOG_APP_RUN(QString("│   ├─ ✅ 沿用配置 control_addr: %1").arg(localIp));
        } else {
            localIp = getLocalPrimaryIPv4();
            if (localIp.isEmpty()) {
                localIp = "127.0.0.1";
                LOG_WARNING("│   └─ ⚠ 未检测到有效网卡，回退使用 127.0.0.1");
            }
            settings.setValue("server/control_addr", localIp);
            settings.sync();
            LOG_APP_RUN(QString("│   ├─ 📝 局域网地址写入 INI: %1").arg(localIp));
        }

        m_controlAddr = localIp;
        emit controlAddrChanged();
        LOG_APP_RUN(QString("│   └─ 🔌 服务物理通信端点: %1:%2").arg(localIp).arg(port));

        // 本地模式无需等待网络，直接执行机器人集群创建！
        LOG_APP_RUN(QString("└─ 🤖 本地端点已就绪，直接派生机器人集群 (共 %1 个)...").arg(m_pendingBotCount));
        BotManager::instance()->initializeBots(m_pendingBotCount, m_configPath);

        // 异步发射一次信号通知界面或外部观察者
        emit serverAddressResolved(localIp, true);
    }
    else {
        // --- 公网模式：发起网络异步探测，挂起机器人启动 ---
        LOG_APP_RUN("├─ 🌐 [公网模式] 激活 (is_local = false)，挂起 Bot 启动并执行公网解析...");
        LOG_APP_RUN("│   └─ ⏳ 正在等待公网 IP 解析闭环，解析完成后将自动驱动集群初始化");

        resolvePublicAddressAsync();
    }

    if (m_refreshTimer && !m_refreshTimer->isActive()) {
        m_refreshTimer->start(1000);
    }

    emit dataChanged();
    return true;
}

void War3Bot::loadMoreBots(int count)
{
    if (!BotManager::instance()) return;
    LOG_INFO(QString("➕ [Action] 动态扩容: 正在添加 %1 个机器人...").arg(count));
    BotManager::instance()->loadMoreBots(count);
}

void War3Bot::saveConfig(const QString &addr, const QString &port)
{
    if (m_configPath.isEmpty()) m_configPath = "config/war3bot.ini";

    QSettings settings(m_configPath, QSettings::IniFormat);
    settings.setIniCodec("UTF-8");

    settings.setValue("bnet/server", addr);
    settings.setValue("bnet/port", port);
    settings.sync();

    LOG_INFO(QString("📝 [Config] 配置已更新: %1:%2").arg(addr, port));
    emit configChanged();
}

void War3Bot::connectBot(const QString &userName, const QString &passWord)
{
    BotManager *botManager = BotManager::instance();
    if (!botManager) return;

    QString server = m_bnetServer.isEmpty() ? "127.0.0.1" : m_bnetServer;
    quint16 port = (m_bnetPort == 0) ? 6112 : m_bnetPort;

    QPointer<Bot> targetBot = nullptr;
    const auto &bots = botManager->getAllBots();

    for (const QPointer<Bot> &bot : bots) {
        if (bot && bot->userName.compare(userName, Qt::CaseInsensitive) == 0) {
            targetBot = bot;
            break;
        }
    }

    if (!targetBot) {
        LOG_INFO(QString("🆕 未在池中找到机器人 %1，执行动态扩容...").arg(userName));
        botManager->addBot(userName, passWord);
        targetBot = botManager->getAllBots().last();
    }

    if (targetBot->isOccupied() && targetBot->state != BotState::Disconnected) {
        LOG_WARNING(QString("⚠ 机器人 %1 状态为 %2，忽略手动登录请求")
                        .arg(userName, targetBot->botStateToString(targetBot->state)));
        return;
    }

    LOG_INFO(QString("🚀 正在向 Bot-%1 发送登录指令...").arg(targetBot->id));
    emit login(targetBot, userName, passWord, server, port);
}

void War3Bot::disconnectBot(const QString &userName)
{
    BotManager *botManager = BotManager::instance();
    if (!botManager) return;

    for (const QPointer<Bot> &bot : botManager->getAllBots()) {
        if (bot && bot->userName.compare(userName, Qt::CaseInsensitive) == 0) {
            LOG_CMD_CANCEL("🤖 [War3Bot] 用户手动退出执行清理");
            emit resetGame(bot, true, "用户手动退出", true);
            LOG_INFO(QString("👤 [手动操作] 已下发断开指令给 Bot-%1 (%2)").arg(bot->id).arg(userName));
            break;
        }
    }
}

void War3Bot::reconnectAllOfflineBots()
{
    LOG_APP_RUN("🔄 [手动恢复] 管理员在弹窗中点击了 [一键重连所有机器人]");
    if (BotManager::instance()) {
        BotManager::instance()->connectAllBotsToHost();
    }
}

void War3Bot::updateData()
{
    // A. 统计 Bot 状态数据（仅当 BotManager 存在时）
    int idle = 0, gaming = 0, waiting = 0, creating = 0, online = 0;
    QHash<quint16, QString> botPortMap;

    if (BotManager::instance()) {
        const auto &bots = BotManager::instance()->getAllBots();
        int validCount = 0;

        for (const QPointer<Bot> &bot : bots) {
            if (!bot) continue;
            validCount++;

            if (bot->client) {
                quint16 port = bot->client->getListenPort(false);
                if (port > 0) {
                    botPortMap.insert(port, bot->userName);
                }
            }

            // 判断在线状态：只要处于活跃业务状态，或底层 TCP 处于连接态，均统计为在线
            bool isOnline = (bot->state != BotState::Disconnected &&
                             bot->state != BotState::Unregistered) ||
                            (bot->client && bot->client->isConnected());
            if (isOnline) {
                online++;
            }

            // 完整状态统计（覆盖所有活跃状态，确保分项之和与在线总数自洽）
            switch (bot->state) {
            case BotState::Idle:
            case BotState::Authenticated:
                idle++;
                break;
            case BotState::Starting:
            case BotState::Loading:
            case BotState::Started:
            case BotState::Finishing:
                gaming++;
                break;
            case BotState::Reserved:
            case BotState::Waiting:
            case BotState::Connecting:
            case BotState::Connected:
                waiting++;
                break;
            case BotState::Creating:
                creating++;
                break;
            default:
                break;
            }
        }
        m_totalCount = validCount;
    } else {
        m_totalCount = 0;
    }

    m_onlineCount   = online;
    m_idleCount     = idle;
    m_gamingCount   = gaming;
    m_waitingCount  = waiting;
    m_creatingCount = creating;

    // B. 派发后台性能采集 (CPU / 内存)
    emit requestMetrics(m_userNameToOsThreadId);

    // C. 派发后台端口扫描（每 3 秒周期扫描一次）
    static int portScanCounter = 0;
    if (++portScanCounter >= 3) {
        portScanCounter = 0;
        quint16 start = m_portStart > 0 ? m_portStart : 6113;
        quint16 end   = m_portEnd > m_portStart ? m_portEnd : 7113;
        emit requestPortScan(start, end, botPortMap);
    }

    // D. 服务器运行时间
    if (isRunning() && m_serverStartTime.isValid()) {
        qint64 secs = m_serverStartTime.secsTo(QDateTime::currentDateTime());
        if (secs < 0) secs = 0;

        qint64 days = secs / 86400;
        qint64 hours = (secs % 86400) / 3600;
        qint64 minutes = (secs % 3600) / 60;
        qint64 seconds = secs % 60;

        QStringList parts;

        if (days > 0) {
            parts << tr("%n天", "", static_cast<int>(days));
        }
        if (hours > 0 || days > 0) {
            parts << tr("%n小时", "", static_cast<int>(hours));
        }
        if (minutes > 0 || hours > 0 || days > 0) {
            parts << tr("%n分", "", static_cast<int>(minutes));
        }
        parts << tr("%n秒", "", static_cast<int>(seconds));

        m_uptime = parts.join(" ");
    } else {
        m_uptime = tr("0秒");
    }

    // E. 网络连接数量
    if (NetManager::instance()) {
        m_tcpConnections = NetManager::instance()->getTcpConnectionCount();
        m_udpConnections = NetManager::instance()->getUdpSessionCount();
    }

    emit dataChanged();

    // 计算全局地图缓存大小
    quint64 mapBytes = War3Map::getTotalCacheMemory();
    QString currentMapMemStr = Bot::ramUsageToString(mapBytes);

    if (m_mapMemory != currentMapMemStr) {
        m_mapMemory = currentMapMemStr;
        emit mapMemoryChanged();
    }

    if (m_gamingCount > 0 || m_waitingCount > 0 || !m_cachedBnetGameList.isEmpty()) {
        rebuildGameList();
    }
}

void War3Bot::switchLocalMode(bool isLocal)
{
    setIsLocal(isLocal);

    QSettings settings(m_configPath, QSettings::IniFormat);
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
    settings.setIniCodec("UTF-8");
#endif
    settings.setValue("server/is_local", isLocal);
    settings.sync();

    if (isLocal) {
        // --- 局域网模式：0 秒提取网卡 IP，直接写入并刷新 ---
        QString localIp = getLocalPrimaryIPv4();
        if (localIp.isEmpty()) localIp = "127.0.0.1";

        m_controlAddr = localIp;
        settings.setValue("server/control_addr", localIp);
        settings.sync();

        emit controlAddrChanged();
        LOG_APP_RUN(QString("🏠 [模式切换] 局域网模式激活: %1").arg(localIp));

        // 通知机器人同步端点
        if (BotManager::instance()) {
            for (const auto &bot : BotManager::instance()->getAllBots()) {
                if (bot && bot->client) {
                    bot->client->getListenAddr(false);
                }
            }
        }
    } else {
        // --- 公网模式：异步多线路并发探测 ---
        LOG_APP_RUN("🌐 [模式切换] 公网模式激活，发起异步探测...");
        resolvePublicAddressAsync();
    }
}

QString War3Bot::serverAddress() const
{
    QSettings settings(m_configPath, QSettings::IniFormat);
    return settings.value("bnet/server", "127.0.0.1").value<QString>();
}

QString War3Bot::serverPort() const
{
    QSettings settings(m_configPath, QSettings::IniFormat);
    return settings.value("bnet/port", "6112").value<QString>();
}

void War3Bot::getGameCreateInfo(const QString &userName)
{
    BotManager *bm = BotManager::instance();
    if (!bm) return;

    QPointer<Bot> targetBot = nullptr;
    for (const QPointer<Bot> &bot : bm->getAllBots()) {
        if (bot && bot->userName.compare(userName, Qt::CaseInsensitive) == 0) {
            targetBot = bot;
            break;
        }
    }

    if (targetBot && targetBot->client) {
        emit bm->getGameCreateInfo(targetBot->client);
    } else {
        QVariantMap info;
        info["userName"] = userName;
        info["roomName"] = "无";
        info["currentPlayers"] = 0;
        info["maxPlayers"] = 0;
        info["isBusy"] = false;
        info["gameState"] = "已离线";
        emit gameCreateInfoReady(userName, info);
    }
}

void War3Bot::onBotGameCreateInfoReady(const QString &userName, const QVariantMap &info)
{
    emit gameCreateInfoReady(userName, info);
}

void War3Bot::onBotThreadAssigned(const QString &userName, const quint32 threadId)
{
    m_userNameToOsThreadId[userName] = threadId;
}

void War3Bot::onServerAddressResolved(const QString &address, bool isLocal)
{
    if (isLocal) {
        return;
    }

    LOG_APP_RUN(QString("│ 🚀 [地址确定] 地址 %1 已回写到配置文件").arg(address));
    LOG_APP_RUN(QString("│ └─ 🤖 正在触发挂起的机器人集群创建任务 (共 %1 个)...").arg(m_pendingBotCount));

    BotManager::instance()->initializeBots(m_pendingBotCount, m_configPath);

    emit dataChanged();
}

// --- 状态数据 Setter ---
void War3Bot::setTcpConnections(quint32 v) {
    if (m_tcpConnections != v) { m_tcpConnections = v; emit dataChanged(); }
}
void War3Bot::setUdpConnections(quint32 v) {
    if (m_udpConnections != v) { m_udpConnections = v; emit dataChanged(); }
}

// --- [server] 配置 Setter ---
void War3Bot::setIsLocal(bool v) { if (m_isLocal != v) { m_isLocal = v; emit isLocalChanged(); } }

void War3Bot::setControlPort(quint16 v) {
    if (m_controlPort != v) { m_controlPort = v; emit settingsChanged(); }
}
void War3Bot::setBroadcastPort(quint16 v) {
    if (m_broadcastPort != v) { m_broadcastPort = v; emit settingsChanged(); }
}
void War3Bot::setEnableBroadcast(bool v) {
    if (m_enableBroadcast != v) { m_enableBroadcast = v; emit settingsChanged(); }
}
void War3Bot::setServerName(const QString &v) {
    const QString value = v.trimmed();
    if (m_serverName != value) {
        m_serverName = value;
        emit serverNameChanged();
        emit settingsChanged();
    }
}

// --- [bnet] 配置 Setter ---
void War3Bot::setBnetServer(const QString &v) {
    if (m_bnetServer != v) { m_bnetServer = v; emit settingsChanged(); }
}
void War3Bot::setBnetPort(quint16 v) {
    if (m_bnetPort != v) { m_bnetPort = v; emit settingsChanged(); }
}

// --- [log] 配置 Setter ---
void War3Bot::setLogLevel(const QString &v) {
    if (m_logLevel != v) {
        m_logLevel = v;
        Logger::instance()->setLogLevelString(v);
        emit logLevelChanged();
        emit settingsChanged();
    }
}
void War3Bot::setLogEnableConsole(bool v) {
    if (m_logEnableConsole != v) {
        m_logEnableConsole = v;
        Logger::instance()->setLogEnableConsole(v);
        emit logEnableConsoleChanged();
        emit settingsChanged();
    }
}
void War3Bot::setLogFile(const QString &v) {
    if (m_logFile != v) {
        m_logFile = v;
        Logger::instance()->setLogFile(v);
        emit logFileChanged();
        emit settingsChanged();
    }
}
void War3Bot::setLogMaxSize(qint64 v) {
    if (m_logMaxSize != v) {
        m_logMaxSize = v;
        Logger::instance()->setLogMaxSize(v);
        emit logMaxSizeChanged();
        emit settingsChanged();
    }
}
void War3Bot::setLogBackupCount(int v) {
    if (m_logBackupCount != v) {
        m_logBackupCount = v;
        Logger::instance()->setLogBackupCount(v);
        emit logBackupCountChanged();
        emit settingsChanged();
    }
}
void War3Bot::setEnableGameTickLog(bool v) {
    if (m_enableGameTickLog != v) {
        m_enableGameTickLog = v;
        Logger::instance()->setEnableGameTickLog(v);
        emit enableGameTickLogChanged(v);
        emit settingsChanged();
    }
}
void War3Bot::setGameTickLogFrequency(int v) {
    if (m_gameTickLogFrequency != v) {
        m_gameTickLogFrequency = v;
        Logger::instance()->setGameTickLogFrequency(v);
        emit gameTickLogFrequencyChanged(v);
        emit settingsChanged();
    }
}
void War3Bot::setGameTickLogSpecificActionOnly(bool v) {
    if (m_gameTickLogSpecificActionOnly != v) {
        m_gameTickLogSpecificActionOnly = v;
        Logger::instance()->setGameTickLogSpecificActionOnly(v);
        emit gameTickLogSpecificActionOnlyChanged(v);
        emit settingsChanged();
    }
}
void War3Bot::setEnableEmptyActionLog(bool v) {
    if (m_enableEmptyActionLog != v) {
        m_enableEmptyActionLog = v;
        Logger::instance()->setEnableEmptyActionLog(v);
        emit enableEmptyActionLogChanged(v);
        emit settingsChanged();
    }
}
void War3Bot::setEnableKeepAliveLog(bool v) {
    if (m_enableKeepAliveLog != v) {
        m_enableKeepAliveLog = v;
        Logger::instance()->setEnableKeepAliveLog(v);
        emit enableKeepAliveLogChanged(v);
        emit settingsChanged();
    }
}

// --- [bots] 配置 Setter ---
void War3Bot::setInitCount(quint16 v) {
    if (m_initCount != v) { m_initCount = v; emit settingsChanged(); }
}
void War3Bot::setListNumber(quint16 v) {
    if (m_listNumber != v) { m_listNumber = v; emit settingsChanged(); }
}
void War3Bot::setBotDisplayName(const QString &v) {
    if (m_botDisplayName != v) { m_botDisplayName = v; emit settingsChanged(); }
}
void War3Bot::setAutoGenerate(bool v) {
    if (m_autoGenerate != v) { m_autoGenerate = v; emit settingsChanged(); }
}
void War3Bot::setPortStart(quint16 v) {
    if (m_portStart != v) { m_portStart = v; emit settingsChanged(); }
}
void War3Bot::setPortEnd(quint16 v) {
    if (m_portEnd != v) { m_portEnd = v; emit settingsChanged(); }
}

// --- [mysql] 配置 Setter ---
void War3Bot::setDbHost(const QString &v) {
    if (m_dbHost != v) { m_dbHost = v; emit settingsChanged(); }
}
void War3Bot::setDbPort(const quint16 v) {
    if (m_dbPort != v) { m_dbPort = v; emit settingsChanged(); }
}
void War3Bot::setDbUser(const QString &v) {
    if (m_dbUser != v) { m_dbUser = v; emit settingsChanged(); }
}
void War3Bot::setDbPass(const QString &v) {
    if (m_dbPass != v) { m_dbPass = v; emit settingsChanged(); }
}

void War3Bot::onGameListUpdated(const QVector<GameListInfo> &gameList)
{
    m_cachedBnetGameList = gameList;
    rebuildGameList();
}

void War3Bot::rebuildGameList()
{
    QVariantList list;
    QSet<QString> hostedRoomNames;

    // 1. 优先提取本地 Bot 主持的所有活跃房间（无论等待中还是进行中均立即上屏）
    if (BotManager::instance()) {
        const auto &bots = BotManager::instance()->getAllBots();
        for (const auto &bot : bots) {
            if (!bot) continue;

            QString selfRoom;
            if (!bot->gameCreateInfo.roomName.trimmed().isEmpty()) {
                selfRoom = bot->gameCreateInfo.roomName.trimmed();
            } else if (bot->client && !bot->client->currentRoomName().trimmed().isEmpty() &&
                       bot->client->currentRoomName() != QStringLiteral("DotaMatch")) {
                selfRoom = bot->client->currentRoomName().trimmed();
            }

            // 判断是否处于建房等待中或游戏中
            bool isHosting = (!selfRoom.isEmpty()) && (
                bot->state == BotState::Reserved ||
                bot->state == BotState::Waiting ||
                bot->state == BotState::Starting ||
                bot->state == BotState::Loading ||
                bot->state == BotState::Started ||
                bot->state == BotState::Finishing ||
                bot->gameState == GAME_STATE_INROOM ||
                bot->gameState == GAME_STATE_STARTING ||
                bot->gameState == GAME_STATE_LOADING ||
                bot->gameState == GAME_STATE_STARTED ||
                (bot->client && bot->client->isLiveMatchActive())
            );

            if (!isHosting) continue;

            hostedRoomNames.insert(selfRoom.toLower());

            QVariantMap item;
            item["gameName"] = selfRoom;
            quint16 p = bot->client ? bot->client->getListenPort(false) : bot->port;
            item["port"] = (p > 0) ? p : 6112;

            QString addr = bot->client ? bot->client->listenAddr() : QString();
            if (addr.isEmpty() || addr == QStringLiteral("0.0.0.0")) {
                addr = m_controlAddr.isEmpty() ? QStringLiteral("127.0.0.1") : m_controlAddr;
            }
            item["ip"] = addr;

            bool isGaming = (bot->state == BotState::Starting ||
                             bot->state == BotState::Loading ||
                             bot->state == BotState::Started ||
                             bot->state == BotState::Finishing ||
                             bot->gameState == GAME_STATE_STARTING ||
                             bot->gameState == GAME_STATE_LOADING ||
                             bot->gameState == GAME_STATE_STARTED ||
                             (bot->client && bot->client->isLiveMatchActive()));
            item["isGaming"] = isGaming;
            item["isSelfRoom"] = true;
            item["botName"] = bot->userName;
            item["isLiveActive"] = (bot->client && bot->client->isLiveMatchActive());

            if (isGaming) {
                item["status"] = 0x0E;
                item["statusDesc"] = QStringLiteral("进行中(LIVE)");
                qint64 elapsedSec = 0;
                if (bot->client && bot->client->matchStartTime() > 0) {
                    elapsedSec = (QDateTime::currentMSecsSinceEpoch() - bot->client->matchStartTime()) / 1000;
                } else if (bot->gameCreateInfo.createTime > 0) {
                    elapsedSec = (QDateTime::currentMSecsSinceEpoch() - bot->gameCreateInfo.createTime) / 1000;
                }
                if (elapsedSec < 0) elapsedSec = 0;
                item["elapsedTime"] = static_cast<int>(elapsedSec);
                item["elapsedTimeText"] = QStringLiteral("%1:%2")
                                              .arg(elapsedSec / 60, 2, 10, QChar('0'))
                                              .arg(elapsedSec % 60, 2, 10, QChar('0'));
                item["freeSlots"] = 0;
            } else {
                item["status"] = 0x01;
                item["statusDesc"] = QStringLiteral("等待中 (OPEN)");
                item["elapsedTime"] = 0;
                item["elapsedTimeText"] = QStringLiteral("00:00");
                
                int humanCount = 0;
                if (bot->client) {
                    humanCount = bot->client->getHumanCount();
                    // 兜底：若槽位状态尚未同步，则遍历 players 列表并排除 Bot 自身 PID
                    if (humanCount == 0) {
                        const auto &players = bot->client->getPlayers();
                        for (auto it = players.constBegin(); it != players.constEnd(); ++it) {
                            if (it.key() != bot->client->getBotPid()) {
                                humanCount++;
                            }
                        }
                    }
                }
                int free = 10 - humanCount;
                if (free < 0) free = 0;
                if (free > 10) free = 10;
                item["freeSlots"] = free;
            }

            list.append(item);
        }
    }

    // 2. 遍历合并战网返回的列表项（若包含本地房间则已在上方置顶优先，跳过重复）
    for (const auto &g : m_cachedBnetGameList) {
        QString gName = QString::fromStdWString(g.gameName).trimmed();
        if (gName.isEmpty()) continue;

        if (hostedRoomNames.contains(gName.toLower())) {
            continue;
        }

        QVariantMap item;
        item["gameName"] = gName;
        item["port"] = g.port;
        item["ip"] = QString::fromStdWString(g.ipAddress);
        item["status"] = static_cast<int>(g.status);
        item["statusDesc"] = QString::fromStdWString(g.statusDesc);
        item["elapsedTime"] = static_cast<int>(g.elapsedTime);
        item["elapsedTimeText"] = QStringLiteral("%1:%2")
                                      .arg(g.elapsedTime / 60, 2, 10, QChar('0'))
                                      .arg(g.elapsedTime % 60, 2, 10, QChar('0'));
        item["freeSlots"] = static_cast<int>(g.freeSlots);
        bool isGaming = (g.status == 0x0E || g.elapsedTime > 0);
        item["isGaming"] = isGaming;
        item["isSelfRoom"] = false;
        item["botName"] = QString();
        item["isLiveActive"] = false;

        list.append(item);
    }

    m_gameList = list;
    emit gameListChanged();
}

void War3Bot::refreshGameList()
{
    // 本地活跃房间立即重构上屏
    rebuildGameList();

    if (!BotManager::instance()) return;
    const auto &bots = BotManager::instance()->getAllBots();
    // 优先选择第一个已建立有效连接的机器人向战网发送 0x09 刷新请求
    for (const auto &bot : bots) {
        if (bot && bot->client && bot->client->isConnected()) {
            bot->client->onClientUpdateGameList(nullptr);
            break;
        }
    }
}