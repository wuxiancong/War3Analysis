#include "logger.h"
#include "client.h"
#include "war3bot.h"
#include "dbadminprovider.h"
#include "command.h"
#include "botmanager.h"
#include "imagemanager.h"
#include "monitorworker.h"
#include "singleapplication.h"
#include "aicontrolmanager.h"
#include "matchstatsprovider.h"

#include <QDir>
#include <QMap>
#include <QTimer>
#include <QThread>
#include <QProcess>
#include <QCalendar>
#include <QMetaType>
#include <QSettings>
#include <QUdpSocket>
#include <QTextCodec>
#include <QSslSocket>
#include <QEventLoop>
#include <QLocalServer>
#include <QLocalSocket>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QScopedPointer>
#include <QNetworkRequest>
#include <QCoreApplication>
#include <QNetworkInterface>
#include <QCommandLineParser>
#include <QRegularExpression>
#include <QFileSystemWatcher>
#include <QNetworkAccessManager>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif
#ifdef Q_OS_LINUX
#include <iostream>
#include <unistd.h>
#endif

// === 定义IPC名称，兼容 Windows 管道 和 Linux Unix Socket ===
#ifdef Q_OS_WIN
const QString IPC_SERVER_NAME = "war3bot_ipc"; // Win下会自动生成 \\.\pipe\war3bot_ipc
#else
const QString IPC_SERVER_NAME = "/tmp/war3bot.ipc";
#endif

// === 端口检查函数 ===
bool isPortInUse(quint16 port) {
    QUdpSocket testSocket;
    bool bound = testSocket.bind(QHostAddress::AnyIPv4, port, QUdpSocket::ShareAddress);
    if (bound) {
        testSocket.close();
        return false; // 端口可用
    }
    return true; // 端口被占用
}

// === F-1：将 Qt 自身发出的 qWarning / qCritical（如跨线程信号元类型未注册）接入 War3Bot 日志 ===
static QtMessageHandler s_prevQtMessageHandler = nullptr;

static void qtMessageToLogger(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    static thread_local bool s_inHandler = false;
    if (!s_inHandler) {
        s_inHandler = true;
        if (type == QtWarningMsg) {
            LOG_WARNING(QString("[QtWarning] %1").arg(msg));
        } else if (type == QtCriticalMsg || type == QtFatalMsg) {
            LOG_CRITICAL(QString("[QtCritical] %1").arg(msg));
        }
        s_inHandler = false;
    }
    if (s_prevQtMessageHandler) {
        s_prevQtMessageHandler(type, context, msg);
    }
}

// === 判断是否为私有/局域网/回环 IP ===
bool isPrivateOrLocalIpAddress(const QString &ipString) {
    QHostAddress addr(ipString);
    if (addr.isNull() || addr.isLoopback()) return true;
    if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
        quint32 ip = addr.toIPv4Address();
        if ((ip & 0xFF000000) == 0x0A000000) return true; // 10.0.0.0/8
        if ((ip & 0xFFF00000) == 0xAC100000) return true; // 172.16.0.0/12
        if ((ip & 0xFFFF0000) == 0xC0A80000) return true; // 192.168.0.0/16
        if ((ip & 0xFFFF0000) == 0xA9FE0000) return true; // 169.254.0.0/16
    }
    return false;
}

// === 获取物理网卡局域网 IPv4 (支持物理网卡优先及虚拟机网卡适配) ===
QString getPrimaryLocalIPv4() {
    QStringList physicalCandidates;
    QStringList virtualCandidates;

    foreach(const QNetworkInterface &interface, QNetworkInterface::allInterfaces()) {
        if (!(interface.flags() & QNetworkInterface::IsUp) ||
            !(interface.flags() & QNetworkInterface::IsRunning) ||
            (interface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        QString name = interface.humanReadableName().toLower();
        bool isVirtual = (name.contains("vmware") || name.contains("virtual") ||
                          name.contains("vbox") || name.contains("vethernet") ||
                          name.contains("hyper-v") || name.contains("docker") ||
                          name.contains("wsl") || name.contains("veth") ||
                          name.contains("br-") || name.contains("tun") ||
                          name.contains("tap") || name.contains("singbox") ||
                          name.contains("clash") || name.contains("wireguard") ||
                          name.contains("wintun") || name.contains("loopback"));

        foreach(const QNetworkAddressEntry &entry, interface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                QString ip = entry.ip().toString();
                if (ip.startsWith("169.254.") || ip.startsWith("127."))
                    continue;
                // Docker/代理 TUN 常见段视为虚拟
                const bool entryVirtual = isVirtual
                    || ip.startsWith("172.17.")
                    || ip.startsWith("172.18.")
                    || ip.startsWith("172.19.");
                if (entryVirtual) {
                    virtualCandidates << ip;
                } else {
                    physicalCandidates << ip;
                }
            }
        }
    }

    auto sortIps = [](QStringList &list) {
        std::sort(list.begin(), list.end(), [](const QString &a, const QString &b) {
            auto score = [](const QString &ip) -> int {
                if (ip.startsWith("192.168.")) return 100;
                if (ip.startsWith("10."))      return 80;
                if (ip.startsWith("172."))     return 50;
                return 30;
            };
            return score(a) > score(b);
        });
    };

    if (!physicalCandidates.isEmpty()) {
        sortIps(physicalCandidates);
        return physicalCandidates.first();
    }
    if (!virtualCandidates.isEmpty()) {
        sortIps(virtualCandidates);
        return virtualCandidates.first();
    }
    return QString();
}

void resolveAndSyncControlAddr(const QString &iniPath) {
    if (!QFile::exists(iniPath)) return;

    QSettings settings(iniPath, QSettings::IniFormat);
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
    settings.setIniCodec("UTF-8");
#endif

    bool isLocal = settings.value("server/is_local", false).toBool();
    QString configuredAddr = settings.value("server/control_addr", "").toString().trimmed();

    LOG_APP_RUN("┌─ 🌐 [网络地址预决议] 正在预先解析服务器物理通信端点...");

    // -------------------------------------------------------------
    // 情况 1: 本地局域网测试模式 (is_local == true)
    // -------------------------------------------------------------
    if (isLocal || (configuredAddr == "127.0.0.1" && settings.contains("server/is_local") && isLocal)) {
        QString localIp = getPrimaryLocalIPv4();
        if (localIp.isEmpty()) localIp = "127.0.0.1";

        // 已配置非回环地址时优先沿用；但 TUN/Docker 虚拟段（172.17-19）若探测到更优物理网卡则纠正
        const bool configuredIsTunLike = configuredAddr.startsWith(QStringLiteral("172.17."))
            || configuredAddr.startsWith(QStringLiteral("172.18."))
            || configuredAddr.startsWith(QStringLiteral("172.19."));
        const bool preferDetectedPhysical = configuredIsTunLike
            && !localIp.isEmpty()
            && localIp != QStringLiteral("127.0.0.1")
            && !localIp.startsWith(QStringLiteral("172.17."))
            && !localIp.startsWith(QStringLiteral("172.18."))
            && !localIp.startsWith(QStringLiteral("172.19."));

        if (!configuredAddr.isEmpty()
            && configuredAddr != QStringLiteral("127.0.0.1")
            && !configuredAddr.startsWith(QStringLiteral("127."))
            && isPrivateOrLocalIpAddress(configuredAddr)
            && !preferDetectedPhysical) {
            LOG_APP_RUN("│   ├─ 🏠 运行模式: 本地测试 (is_local = true)");
            LOG_APP_RUN(QString("│   └─ ✅ 沿用已配置 control_addr: %1").arg(configuredAddr));
            return;
        }

        LOG_APP_RUN("│   ├─ 🏠 运行模式: 本地测试 (is_local = true)");
        LOG_APP_RUN(QString("│   ├─ 📡 物理网卡: %1").arg(localIp));
        if (preferDetectedPhysical) {
            LOG_APP_RUN(QString("│   ├─ ⚠ 原 control_addr=%1 为 TUN/虚拟段，改用物理网卡").arg(configuredAddr));
        }

        if (configuredAddr != localIp) {
            settings.setValue("server/control_addr", localIp);
            settings.sync();
            LOG_APP_RUN(QString("│   └─ 📝 配置更新: control_addr 已同步写回 -> %1").arg(localIp));
        } else {
            LOG_APP_RUN("│   └─ ✅ 配置确认: control_addr 保持一致");
        }
        return;
    }

    // -------------------------------------------------------------
    // 情况 2: 已配置好有效的公网 IP (非 127.0.0.1 / 非局域网 IP)
    // -------------------------------------------------------------
    if (!configuredAddr.isEmpty() && !isPrivateOrLocalIpAddress(configuredAddr)) {
        LOG_APP_RUN("│   ├─ 🌐 运行模式: 公网运营 (is_local = false)");
        LOG_APP_RUN(QString("│   └─ ✅ 命中既有公网配置: %1 (跳过外网探测)").arg(configuredAddr));
        return;
    }

    // -------------------------------------------------------------
    // 情况 3: 公网模式但缺少公网 IP (并发异步探测 + 局部事件循环阻塞等待)
    // -------------------------------------------------------------
    LOG_APP_RUN("│   ├─ 🌐 运行模式: 公网运营 (并发探测出口公网 IP)...");

    QNetworkAccessManager manager;
    manager.setProxy(QNetworkProxy::NoProxy);

    QStringList apiUrls = {
        "http://ip.3322.net",
        "http://whatismyip.akamai.com",
        "http://ident.me",
        "https://api.ip.sb/ip"
    };

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);

    QString resolvedIp = "";
    int pendingCount = apiUrls.size();

    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(3500); // 整体超时限制：最多等待 3.5 秒

    for (const QString &url : apiUrls) {
        QNetworkRequest request((QUrl(url)));
        request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) War3Bot/3.1");
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

        QNetworkReply *reply = manager.get(request);

        QObject::connect(reply, &QNetworkReply::finished, [&, reply, url]() {
            reply->deleteLater();
            pendingCount--;

            if (reply->error() == QNetworkReply::NoError && resolvedIp.isEmpty()) {
                QString out = QString::fromUtf8(reply->readAll()).trimmed();
                QHostAddress testAddr(out);
                if (!testAddr.isNull() && testAddr.protocol() == QAbstractSocket::IPv4Protocol) {
                    resolvedIp = out;
                    LOG_APP_RUN(QString("│   ├─ ✅ 探测命中: %1 (响应源: %2)").arg(resolvedIp, url));
                    loop.quit();
                    return;
                }
            }

            if (pendingCount <= 0 && resolvedIp.isEmpty()) {
                loop.quit();
            }
        });
    }

    // 运行局部事件循环，阻塞等待请求完成或超时
    loop.exec();
    timer.stop();

    if (resolvedIp.isEmpty()) {
        LOG_WARNING("│   ├─ ⚠ 公网探测未在时限内返回有效结果，回退局域网 IP");
        resolvedIp = getPrimaryLocalIPv4();
        if (resolvedIp.isEmpty()) resolvedIp = "127.0.0.1";
    }

    settings.setValue("server/control_addr", resolvedIp);
    settings.sync();
    LOG_APP_RUN(QString("│   └─ 📝 最终确定: control_addr 已写入 -> %1").arg(resolvedIp));
}

// === 强制释放端口函数 ===
bool killProcessOnPort(quint16 port) {
    LOG_APP_RUN(QString("正在尝试释放端口 %1").arg(port));

#ifdef Q_OS_WIN
    // Windows 方法
    QProcess process;
    process.start("cmd", QStringList() << "/c" << QString("for /f \"tokens=5\" %a in ('netstat -aon ^| findstr :%1') do taskkill /f /pid %a").arg(port));
    process.waitForFinished(5000);
    return true;
#else
    // Linux 方法
    QProcess process;
    // 尝试 fuser (更强力)
    process.start("sh", QStringList() << "-c" << QString("fuser -k -9 %1/udp; fuser -k -9 %1/tcp").arg(port));
    if (!process.waitForFinished(3000)) {
        // 尝试 lsof (备用)
        process.start("sh", QStringList() << "-c" << QString("lsof -t -i:%1 | xargs kill -9").arg(port));
        process.waitForFinished(3000);
    }
    QThread::msleep(500); // 等待系统回收
    return true;
#endif
}

bool forceFreePort(quint16 port) {
    LOG_APP_RUN(QString("正在强制释放端口 %1").arg(port));
    if (killProcessOnPort(port)) {
        QThread::msleep(2000);
        return !isPortInUse(port);
    }
    return true;
}

int runConsoleClient(const QString &logFile) {
    // 1. 尝试连接后台服务
    QLocalSocket socket;
    socket.connectToServer(IPC_SERVER_NAME);
    if (!socket.waitForConnected(1000)) {
        printf("❌ 无法连接到 War3Bot 后台服务。\n");
        printf("请确保服务已启动 (sudo systemctl start war3bot)\n");
        printf("错误信息: %s\n", qPrintable(socket.errorString()));
        return -1;
    }
    printf("✅ 已连接到 War3Bot 服务。您可以输入命令，日志将实时显示。\n");
    printf("👉 输入 'quit' 或按 Ctrl+C 退出控制台 (不会停止后台服务)\n");
    printf("----------------------------------------------------------\n");

    // 2. 启动输入监听线程
    Command cmdThread(nullptr); // Client 指针传 nullptr，因为只用来读 stdin

    QObject::connect(&cmdThread, &Command::inputReceived, [&](QString cmd) {
        if (cmd == "quit" || cmd == "exit") {
            SingleApplication::quit();
            return;
        }
        // 发送命令到后台
        socket.write(cmd.toUtf8());
        socket.flush();
    });
    cmdThread.start();

    // 3. 实时读取日志文件
    QFile file(logFile);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        file.seek(file.size()); // 跳到文件末尾，不打印历史日志

        QTimer *logTimer = new QTimer();
        QObject::connect(logTimer, &QTimer::timeout, [&file]() {
            QByteArray newLines = file.readAll();
            if (!newLines.isEmpty()) {
                printf("%s", newLines.constData());
                fflush(stdout);
            }
        });
        logTimer->start(200); // 每200毫秒检查一次新日志
    } else {
        printf("⚠ 警告: 无法打开日志文件进行监控: %s\n", qPrintable(logFile));
    }

    return SingleApplication::exec();
}

#ifdef Q_OS_WIN
#include <QIcon>
void setupAppIcon(QGuiApplication &app)
{
    qDebug() << "├─ 初始化应用程序图标...";
    if (ImageManager::instance().exportAppIcon("war3bot-app")) {
        qDebug() << "│   ✅ 图标导出路径:" << ImageManager::instance().getImageDirPath();
    }
    QString appDir = QCoreApplication::applicationDirPath();
    QString iconPath = appDir + "/images/war3bot-app.ico";

    if (QFile::exists(iconPath)) {
        app.setWindowIcon(QIcon(iconPath));
        qDebug() << "│   ✅ 加载本地图标:" << iconPath;
    } else {
        app.setWindowIcon(QIcon(ImageManager::instance().createAppIcon()));
        qDebug() << "│   ⚠  本地图标不存在，使用生成图标";
    }
}
#endif

int main(int argc, char *argv[])
{
    // 1. 设置编码
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QTextCodec *codec = QTextCodec::codecForName("UTF-8");
    QTextCodec::setCodecForLocale(codec);
#endif
    // 1.5 Qt Quick 渲染后端：默认用软件渲染（只重绘变化区域）。
    // 2026-11-19 实测（无 GPU 的云电脑 ETVLFFTRPWJKTJ4）：默认后端走 D3D11 → WARP 软件光栅化，每条日志刷新都整帧重画，
    // 外加整窗 DropShadow（30 采样模糊），War3Bot 空闲时占 1.4~1.8 个核，4 核机器满载，游戏里一直「等待主机」；
    // 设为 software 后降到约 0.14 个核。代价：DropShadow 等 ShaderEffect 不显示（只是窗口边缘阴影）。
    // 有独立显卡想用硬件渲染：启动前设置环境变量 QT_QUICK_BACKEND（设为空值即用 Qt 默认后端）。
    if (!qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        qputenv("QT_QUICK_BACKEND", "software");
    // 2. 实例化 App
    QScopedPointer<SingleApplication> app(new SingleApplication(argc, argv, "War3Bot"));
    QCoreApplication::setApplicationName("War3Bot");
    QCoreApplication::setApplicationVersion("3.1");
    QCalendar::availableCalendars();

// 3. 注册元类型
#ifdef Q_OS_WIN
    setupAppIcon(*app);
    qmlRegisterUncreatableType<Logger>("War3Bot.Logger", 1, 0, "Logger", "Logger 仅用于枚举，不能实例化");
#endif
    // Bot::socketError 跨线程投递到 BotManager 必须注册，否则 Qt 只打 qWarning 并静默丢弃（onBotSocketError 永不执行）
    qRegisterMetaType<QAbstractSocket::SocketError>("QAbstractSocket::SocketError");
    // F-1：补齐 Bot::gameListUpdated / 跨线程信号用到的元类型注册
    qRegisterMetaType<GameListInfo>("GameListInfo");
    qRegisterMetaType<QVector<GameListInfo>>("QVector<GameListInfo>");
    qRegisterMetaType<QHostAddress>("QHostAddress");
    qRegisterMetaType<PlayerData>("PlayerData");
    qRegisterMetaType<const Client*>("const Client*");
    qRegisterMetaType<QHash<QString, QPointer<QTcpSocket>>>("QHash<QString, QPointer<QTcpSocket>>");
    qRegisterMetaType<QHash<QString, QPointer<Bot>>>("QHash<QString, QPointer<Bot>>");
    qRegisterMetaType<QHash<quint8, PlayerData>>("QHash<quint8, PlayerData>");
    qRegisterMetaType<QHash<QString, quint32>>("QHash<QString, quint32>");
    qRegisterMetaType<QHash<quint16, QString>>("QHash<quint16, QString>");
    qRegisterMetaType<QHash<QString, QString>>("QHash<QString, QString>");
    qRegisterMetaType<QList<BotMetricResult>>("QList<BotMetricResult>");
    qRegisterMetaType<QHash<quint8, quint32>>("QHash<quint8, quint32>");
    qRegisterMetaType<GameCreationStatus>("GameCreationStatus");
    qRegisterMetaType<Logger::LogLevel>("Logger::LogLevel");
    qRegisterMetaType<QList<PortData>>("QList<PortData>");
    qRegisterMetaType<BotMetricResult>("BotMetricResult");
    qRegisterMetaType<DisconnectFlag>("DisconnectFlag");
    qRegisterMetaType<GameCreateInfo>("GameCreateInfo");
    qRegisterMetaType<PingSearchMode>("PingSearchMode");
    qRegisterMetaType<CommandSource>("CommandSource");
    qRegisterMetaType<QSet<QString>>("QSet<QString>");
    qRegisterMetaType<QPointer<Bot>>("QPointer<Bot>");
    qRegisterMetaType<QTcpSocket*>("QTcpSocket*");
    qRegisterMetaType<PreJoinData>("PreJoinData");
    qRegisterMetaType<PortData>("PortData");
    qRegisterMetaType<Client*>("Client*");
    qRegisterMetaType<LogTask>("LogTask");

    qRegisterMetaType<Protocol::CSUpdateProgressPacket>("Protocol::CSUpdateProgressPacket");
    qRegisterMetaType<Protocol::CSUpdateProgressPacket>("CSUpdateProgressPacket");
    qRegisterMetaType<Protocol::PlayerState>("Protocol::PlayerState");
    qRegisterMetaType<Protocol::PacketType>("Protocol::PacketType");
    qRegisterMetaType<Protocol::ErrorCode>("Protocol::ErrorCode");
    qRegisterMetaType<Protocol::GameState>("Protocol::GameState");
    qRegisterMetaType<Protocol::BotState>("Protocol::BotState");
    qRegisterMetaType<Protocol::PlayerState>("PlayerState");
    qRegisterMetaType<Protocol::PacketType>("PacketType");
    qRegisterMetaType<Protocol::GameState>("GameState");
    qRegisterMetaType<Protocol::ErrorCode>("ErrorCode");
    qRegisterMetaType<Protocol::BotState>("BotState");

    qRegisterMetaTypeStreamOperators<PlayerData>();

    // 安装 Qt 消息钩子，避免跨线程信号投递失败等 qWarning 再次被静默吞掉
    s_prevQtMessageHandler = qInstallMessageHandler(qtMessageToLogger);

    // 4. 解析命令行参数
    QCommandLineParser parser;
    parser.setApplicationDescription("魔兽争霸 III P2P 连接机器人");
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption portOption({"p", "port"}, "控制端口 (默认: 6116)", "port", "6116");
    parser.addOption(portOption);

    QCommandLineOption logLevelOption({"l", "log-level"}, "日志级别", "level", "info");
    parser.addOption(logLevelOption);

    QCommandLineOption configOption({"c", "config"}, "配置文件路径", "config", "war3bot.ini");
    parser.addOption(configOption);

    QCommandLineOption killOption({"k", "kill-existing"}, "终止占用端口的现有进程");
    parser.addOption(killOption);

    QCommandLineOption forceOption({"f", "force"}, "强制端口重用");
    parser.addOption(forceOption);

    QCommandLineOption execOption({"x", "exec"}, "发送命令到正在运行的后台服务", "command");
    parser.addOption(execOption);

    QCommandLineOption attachOption({"a", "attach"}, "附着到运行中的服务 (查看日志并发送命令)");
    parser.addOption(attachOption);

    QCommandLineOption silentOption(QStringList() << "s" << "silent", "静默模式：禁用所有日志输出（不占用日志内存）");
    parser.addOption(silentOption);
    
    QCommandLineOption aiAutoStartOption(
        QStringList() << "ai-autostart",
        "仅本次启动启用 AiControl AutoStart（模拟确认启动对话框；不写回 ini）");
    parser.addOption(aiAutoStartOption);

    QCommandLineOption aiLocalOption(
        QStringList() << "ai-local" << "local",
        "开启本地局域网模式（is_local=true，自动选择本机局域网 IPv4，不探测公网 IP）");
    parser.addOption(aiLocalOption);

    parser.process(*app);

    // 5. 处理特殊模式
    if (parser.isSet(execOption)) {
        QString cmdToSend = parser.value(execOption);
        if (cmdToSend.isEmpty()) {
            fprintf(stderr, "错误: 命令不能为空\n");
            return 1;
        }

        QLocalSocket socket;
        socket.connectToServer(IPC_SERVER_NAME);

        if (socket.waitForConnected(1000)) {
            // 发送命令
            QByteArray data = cmdToSend.toUtf8();
            socket.write(data);
            socket.waitForBytesWritten(1000);
            socket.disconnectFromServer();
            printf("✅ 命令已发送: %s\n", qPrintable(cmdToSend));
            return 0; // 发送成功，退出进程
        } else {
            fprintf(stderr, "❌ 连接失败: 无法连接到后台服务 (%s)\n", qPrintable(socket.errorString()));
            fprintf(stderr, "请确认 sudo systemctl status war3bot 是否正在运行。\n");
            return 1;
        }
    }

    // 6. 初始化核心逻辑
    Logger  *logger =  Logger::instance();
    War3Bot *war3bot = War3Bot::instance();

    // === 1. 加载配置与日志初始化 (修改版) ===
    QString configFile = parser.value(configOption);
    bool configFound = false;

    // A. 如果用户在命令行指定了绝对路径，直接检查
    QFileInfo fileInfo(configFile);
    if (fileInfo.isAbsolute() && fileInfo.exists()) {
        configFound = true;
    }
    // B. 否则，在标准搜索路径中查找
    else {
        QStringList searchPaths;

        // 1. 命令行参数 (如果是相对路径，结合当前工作目录)
        searchPaths << configFile;
        searchPaths << "config/" + configFile;

        // 2. 开发/便携模式 (可执行文件所在目录)
        QString exeDir = SingleApplication::applicationDirPath();
        searchPaths << exeDir + "/config/" + configFile;
        searchPaths << exeDir + "/" + configFile;

        // 3. Linux 系统标准安装路径
#ifdef Q_OS_LINUX
        searchPaths << "/etc/War3Bot/config/war3bot.ini";
        searchPaths << "/etc/War3Bot/war3bot.ini";
#endif

        // 遍历查找
        for (const QString &path : qAsConst(searchPaths)) {
            if (QFileInfo::exists(path)) {
                configFile = path;
                configFound = true;
                break;
            }
        }
    }

    // C. 如果到处都找不到，尝试在开发环境下生成默认配置
    if (!configFound) {
        QString writePath = "config/war3bot.ini";
        QFileInfo writeInfo(writePath);
        QDir dir = writeInfo.absoluteDir();
        if (!dir.exists()) dir.mkpath(".");

        QFile defaultConfig(writePath);
        if (defaultConfig.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&defaultConfig);
            // [server] 部分
            out << "[server]\n";
            out << "server_name=Test\n";
            out << "is_local=true\n";
            out << "control_addr=\n";
            out << "control_port=6116\n";
            out << "peer_timeout=60000\n";
            out << "broadcast_port=6112\n";
            out << "cleanup_interval=20000\n";
            out << "enable_broadcast=false\n";
            out << "broadcast_interval=10000\n";
            out << "allow_duplicate_hwid=true\n";

            // [log] 部分
            out << "\n[log]\n";
            out << "level=info\n";
            out << "disable_log=false\n";
            out << "enable_console=true\n";
            out << "log_file=/var/log/War3Bot/war3bot.log\n";
            out << "max_size=5000000\n";
            out << "backup_count=5\n";
            out << "enable_game_tick=false\n";
            out << "game_tick_frequency=60\n";
            out << "game_tick_specific_action=false\n";

            // [bnet] 部分
            out << "\n[bnet]\n";
            out << "server=139.155.155.166\n";
            out << "port=6112\n";

            // [bots] 部分
            out << "\n[bots]\n";
            out << "list_number=0\n";
            out << "init_count=10\n";
            out << "debug_mode=true\n";
            out << "auto_generate=false\n";
            out << "display_name=CC.Dota.Test\n";
            out << "channels=The Void,Frozen Throne,Chat\n";
            out << "port_start=6113\n";
            out << "port_end=7113\n";
            out << "\n[AiControl]\n";
            out << "Enabled=true\n";
            out << "AutoStart=false\n";
            out << "ListNumber=0\n";
            out << "DisplayName=CC.Dota.Test\n";
            out << "ServerName=Test\n";
            out << "IsLocal=true\n";
            out << "ControlAddr=\n";
            out << "ControlPort=6116\n";
            out << "StartupDelayMs=0\n";

            // [mysql] 部分
            out << "\n[mysql]\n";
            out << "host=127.0.0.1\n";
            out << "port=3306\n";
            out << "user=pvpgn\n";
            out << "pass=Wxc@15685243548\n";

            // [time] 部分
            out << "\n[time]\n";
            out << "protection_time=120\n";
            out << "disband_time=120\n";

            defaultConfig.close();
            configFile = writePath;
        }
    }

    QSettings configSettings(configFile, QSettings::IniFormat);
    war3bot->loadSettingsFromFile(configFile);

    // 命令行 --ai-local / --local：强制开启本地局域网模式（优先于 QML 加载，保证界面开关与控制地址同步）
    if (parser.isSet(aiLocalOption)) {
        AiControlManager::instance().enableSessionLocalMode(true);
        war3bot->switchLocalMode(true);
    }

#ifdef Q_OS_LINUX
    if (!parser.isSet(silentOption) && isatty(STDIN_FILENO)) {
        const QString configuredServerName = configSettings.value("server/server_name", "Custom").toString().trimmed();
        const QString configuredListNumber = configSettings.value("bots/list_number", 1).toString();
        const QString configuredDisplayName = configSettings.value("bots/display_name", "CC.Dota.XXX").toString().trimmed();

        std::string input;
        std::cout << "服务器名称 (server_name) [" << configuredServerName.toStdString() << "]: " << std::flush;
        if (!std::getline(std::cin, input)) {
            LOG_ERROR("读取服务器名称失败");
            return 1;
        }
        if (!QString::fromStdString(input).trimmed().isEmpty()) {
            configSettings.setValue("server/server_name", QString::fromStdString(input).trimmed());
        }

        std::cout << "机器人库序号 (list_number) [" << configuredListNumber.toStdString() << "]: " << std::flush;
        if (!std::getline(std::cin, input)) {
            LOG_ERROR("读取机器人库序号失败");
            return 1;
        }
        if (!QString::fromStdString(input).trimmed().isEmpty()) {
            bool ok = false;
            const uint listNumber = QString::fromStdString(input).trimmed().toUInt(&ok);
            if (!ok || listNumber > 65535) {
                LOG_ERROR("机器人库序号必须是 0 到 65535 之间的整数");
                return 1;
            }
            configSettings.setValue("bots/list_number", listNumber);
        }

        std::cout << "机器人显示名称 (display_name) [" << configuredDisplayName.toStdString() << "]: " << std::flush;
        if (!std::getline(std::cin, input)) {
            LOG_ERROR("读取机器人显示名称失败");
            return 1;
        }
        if (!QString::fromStdString(input).trimmed().isEmpty()) {
            configSettings.setValue("bots/display_name", QString::fromStdString(input).trimmed());
        }

        configSettings.sync();
        if (configSettings.status() != QSettings::NoError) {
            LOG_ERROR(QString("保存启动身份配置失败: %1").arg(configFile));
            return 1;
        }
        war3bot->loadSettingsFromFile(configFile);
    }
#endif

    // 初始化日志
    QString configLogLevel = configSettings.value("log/level", "info").toString().toLower();
    bool enableConsole = configSettings.value("log/enable_console", true).toBool();
    QString logFilePath = configSettings.value("log/log_file", "/var/log/war3bot/war3bot.log").toString();
    qint64 maxLogSize = configSettings.value("log/max_size", 5000000).toLongLong();
    int backupCount = configSettings.value("log/backup_count", 5).toInt();
    bool enableGameTickLog = configSettings.value("log/enable_game_tick", false).toBool();
    int gameTickLogFrequency = configSettings.value("log/game_tick_frequency", 60).toInt();
    bool gameTickLogSpecificActionOnly = configSettings.value("log/game_tick_specific_action", false).toBool();
    bool enableEmptyActionLog = configSettings.value("log/enable_empty_action", false).toBool();
    bool enableKeepAliveLog = configSettings.value("log/enable_keep_alive", false).toBool();

    QFileInfo logFileInfo(logFilePath);
    if (!logFileInfo.dir().exists()) logFileInfo.dir().mkpath(".");

    logger->setLogLevel(Logger::logLevelFromString(configLogLevel));
    logger->setLogMaxSize(maxLogSize);
    logger->setLogEnableConsole(enableConsole);
    logger->setLogBackupCount(backupCount);
    logger->setLogFile(logFilePath);
    logger->setEnableGameTickLog(enableGameTickLog);
    logger->setGameTickLogFrequency(gameTickLogFrequency);
    logger->setGameTickLogSpecificActionOnly(gameTickLogSpecificActionOnly);
    logger->setEnableEmptyActionLog(enableEmptyActionLog);
    logger->setEnableKeepAliveLog(enableKeepAliveLog);

    if (parser.isSet(logLevelOption)) {
        logger->setLogLevel(Logger::logLevelFromString(parser.value(logLevelOption).toLower()));
    }

    if (parser.isSet(silentOption)) {
        logger->setDisabled(true);
    }

    // 多开鉴权与客户端模式逻辑
    bool isClientMode = parser.isSet(execOption) || parser.isSet(attachOption);

    // 场景 A：想运行服务端，但服务端已经存在了
    if (app->isRunning() && !isClientMode) {
        LOG_APP_RUN("⚠ War3Bot 后台服务已在运行，请勿重复启动。");
        LOG_APP_RUN("提示: 想要发送命令请使用 -x \"命令\"，附着查看日志请使用 -a。");
        return 0;
    }
    // 场景 B：想用客户端模式发命令，但服务端压根没跑
    if (!app->isRunning() && isClientMode) {
        LOG_APP_RUN(QString("❌ 后台服务未运行，无法执行客户端操作。"));
        return 1;
    }

    // 场景 C：客户端模式，且服务端存活，处理命令并退出
    if (isClientMode) {
        if (parser.isSet(attachOption)) {
            return runConsoleClient(logFilePath);
        }

        if (parser.isSet(execOption)) {
            QString cmdToSend = parser.value(execOption);
            QLocalSocket socket;
            socket.connectToServer(IPC_SERVER_NAME);

            if (socket.waitForConnected(1000)) {
                socket.write(cmdToSend.toUtf8());
                socket.waitForBytesWritten(1000);
                socket.disconnectFromServer();
                LOG_APP_RUN(QString("✅ 命令已发送: %1").arg(cmdToSend));
                return 0;
            } else {
                LOG_APP_RUN(QString("❌ IPC连接失败: (%1)").arg(socket.errorString()));
                return 1;
            }
        }
    }

    // 8. 定义 UI 引擎
#ifdef Q_OS_WIN
    QQmlApplicationEngine engine;
    bool isCliMode = parser.isSet(silentOption);

    if (!isCliMode) {
        engine.rootContext()->setContextProperty("war3bot", war3bot);
        engine.rootContext()->setContextProperty("logger", logger);
        engine.rootContext()->setContextProperty("matchStats", new MatchStatsProvider(&engine));
        engine.rootContext()->setContextProperty("dbAdmin", new DbAdminProvider(&engine));

        const QUrl url(QStringLiteral("qrc:/main.qml"));

        QObject::connect(&engine, &QQmlEngine::warnings, [](const QList<QQmlError> &warnings) {
            for (const auto &w : warnings) {
                fprintf(stderr, "=== QML ERROR: %s ===\n", qPrintable(w.toString()));
                fflush(stderr);
            }
        });

        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated,
                         app.data(), [url](QObject *obj, const QUrl &objUrl) {
                             if (!obj && url == objUrl) QCoreApplication::exit(-1);
                         }, Qt::QueuedConnection);

        engine.load(url);

        if (engine.rootObjects().isEmpty()) {
            LOG_ERROR("❌ 无法加载 QML 界面");
            return -1;
        }
        QObject *rootObject = engine.rootObjects().constFirst();
        // AiControl：仅当 ini AutoStart 或命令行 --ai-autostart 时，模拟点击「确认启动」
        AiControlManager::instance().reloadConfig(configFile);
        if (parser.isSet(aiAutoStartOption))
            AiControlManager::instance().enableSessionAutoStart(true);
        const bool autoConfirmStartup =
            AiControlManager::instance().isEnabled()
            && AiControlManager::instance().isAutoStart();
        if (autoConfirmStartup) {
            QVariant acceptedVar;
            const auto &aiMgr = AiControlManager::instance();
            const bool invoked = QMetaObject::invokeMethod(
                rootObject, "acceptStartupConfigurationFromAi",
                Qt::DirectConnection,
                Q_RETURN_ARG(QVariant, acceptedVar),
                Q_ARG(QVariant, aiMgr.serverName()),
                Q_ARG(QVariant, aiMgr.listNumber()),
                Q_ARG(QVariant, aiMgr.displayName()));
            QCoreApplication::processEvents(QEventLoop::AllEvents, 200);
            const bool accepted = acceptedVar.toBool();
            if (!invoked || !accepted
                || !rootObject->property("startupConfigurationAccepted").toBool()) {
                LOG_CRITICAL("🤖 [AiControl] 自动确认启动配置失败，无法关闭对话框");
                return -1;
            }
            LOG_APP_RUN("🤖 [AiControl] AutoStart=true，已模拟点击「确认启动」并关闭对话框");
        } else {
            QEventLoop startupConfigurationLoop;
            const QMetaObject::Connection confirmedConnection =
                QObject::connect(rootObject, SIGNAL(startupConfigurationConfirmed()),
                                 &startupConfigurationLoop, SLOT(quit()));
            const QMetaObject::Connection cancelledConnection =
                QObject::connect(rootObject, SIGNAL(startupConfigurationCancelled()),
                                 &startupConfigurationLoop, SLOT(quit()));
            if (!confirmedConnection || !cancelledConnection) {
                LOG_ERROR("无法连接启动配置确认事件，取消启动以避免服务绕过确认");
                return -1;
            }
            startupConfigurationLoop.exec();
            if (!rootObject->property("startupConfigurationAccepted").toBool()) {
                LOG_APP_RUN("用户取消启动配置确认，程序退出");
                return 0;
            }
        }
        LOG_APP_RUN("✅ QML 界面已加载");
        LOG_APP_RUN(QString("🔐 OpenSSL 支持状态: %1 (运行版本: %2)")
                        .arg(QSslSocket::supportsSsl() ? "支持" : "不支持")
                        .arg(QSslSocket::sslLibraryVersionString()));
    }
#endif

    // === 2. 端口检查与清理 ===
    quint16 port = parser.value(portOption).toUShort();
    if (port == 0) port = 6116;
    int broadcastPort = configSettings.value("server/broadcast_port", 6112).toInt();

    bool killExisting = parser.isSet(killOption);
    bool forceReuse = parser.isSet(forceOption);

    // 仅在明确传入 --kill 时清理控制端口，绝不可强杀 6112 (这是魔兽争霸本地客户端使用的默认端口，且 Bot 仅向其发送广播而非监听)
    if (killExisting) {
        killProcessOnPort(port);
    }

    LOG_APP_RUN("=== War3Bot服务器正在启动 ===");
    LOG_APP_RUN(QString("当前版本: %1").arg(SingleApplication::applicationVersion()));
    LOG_APP_RUN(QString("控制端口: %1").arg(port));
    LOG_APP_RUN(QString("配置文件: %1").arg(configFile));

    if (port != 0) {
        bool portInUse = isPortInUse(port);
        if (portInUse) {
            LOG_WARNING(QString("控制端口 %1 已被占用").arg(port));
            if (killExisting && forceFreePort(port)) {
                LOG_APP_RUN("端口已释放，正在重试...");
                portInUse = isPortInUse(port);
            }
            if (portInUse && !forceReuse) {
                LOG_APP_RUN("正在尝试其他端口...");
                bool foundPort = false;
                for (quint16 altPort = port + 1; altPort <= port + 20; altPort++) {
                    if (!isPortInUse(altPort)) {
                        port = altPort;
                        foundPort = true;
                        LOG_APP_RUN(QString("使用备用端口: %1").arg(port));
                        break;
                    }
                }
                if (!foundPort) {
                    LOG_CRITICAL("未找到可用端口");
                    return -1;
                }
            }
        }
    }

    // AI 控制：写入 list_number/display_name/server_name，并把 control_addr 设为本机 IPv4（禁止回环）
    AiControlManager &aiControl = AiControlManager::instance();
    aiControl.reloadConfig(configFile);
    if (aiControl.isEnabled()) {
        if (!aiControl.prepareEnvironment(configFile)) {
            LOG_CRITICAL("AiControl 环境准备失败，拒绝以 127.0.0.1 启动本地联调");
            return -1;
        }
        // prepareEnvironment 可能改写了 control_port / 身份，重新载入
        war3bot->loadSettingsFromFile(configFile);
        const quint16 aiPort = static_cast<quint16>(
            QSettings(configFile, QSettings::IniFormat).value("server/control_port", port).toUInt());
        if (aiPort > 0)
            port = aiPort;
    }

    // 在启动服务前，预先解析地址并写入配置文件（AiControl 已写本机 IPv4 时保持一致）
    resolveAndSyncControlAddr(configFile);

    // === 3. 启动核心服务 ===

    if (!war3bot->startServer(port, configFile)) {
        LOG_CRITICAL("启动 War3Bot 服务器失败");
        return -1;
    }

    if (aiControl.isEnabled()) {
        LOG_APP_RUN(QString("✅ [AiControl] War3Bot 服务已自动启动 | %1:%2 | list=%3 | %4")
                        .arg(war3bot->controlAddr())
                        .arg(war3bot->controlPort())
                        .arg(war3bot->listNumber())
                        .arg(war3bot->botDisplayName()));
    }

    LOG_APP_RUN("War3Bot 服务器正在运行。按 Ctrl+C 停止。");
    LOG_APP_RUN("=== 服务器启动完成，开始监听 ===");

    auto processCommand = [&](QString cmd) {
        if (!BotManager::instance()) {
            LOG_ERROR("无法获取 BotManager 实例");
            return;
        }
        LOG_APP_RUN(QString("📥 收到指令: %1").arg(cmd));
        QStringList parts;
        QRegularExpression regex("(\"[^\"]*\"|[^\\s\"]+)");
        QRegularExpressionMatchIterator i = regex.globalMatch(cmd);
        while (i.hasNext()) {
            QString arg = i.next().captured(0);
            if (arg.startsWith('"') && arg.endsWith('"') && arg.length() >= 2) {
                arg = arg.mid(1, arg.length() - 2);
            }
            parts.append(arg);
        }

        if (parts.isEmpty()) return;
        QString action = parts[0].toLower();

        // 读取配置以判断模式
        QSettings settings(configFile, QSettings::IniFormat);
        QString configServer = settings.value("bnet/server", "").value<QString>();
        ushort configPort = settings.value("bnet/port", 6112).value<quint16>();

        if (action == "log") {
            QString subOption = (parts.size() > 1) ? parts[1].toLower() : "";

            if (subOption == "off" || subOption == "0") {
                // 关闭控制台输出 (但文件日志依然会记录)
                logger->setLogEnableConsole(false);
                // 这句话只能在日志文件里看到
                LOG_APP_RUN("控制台日志已暂停 (输入 'log on' 恢复)");
                printf("🔇 控制台日志已暂停。现在可以清爽地输入命令了。\n");
            }
            else if (subOption == "on" || subOption == "1") {
                logger->setLogEnableConsole(true);
                printf("🔊 控制台日志已恢复。\n");
                LOG_APP_RUN("控制台日志已恢复");
            }
            else {
                printf("用法: log [on|off]\n");
            }
            return; // 处理完直接返回
        }
        // ---------------------------------------------------------
        // 命令: local [on|off] (切换本地局域网模式，自动选用本机局域网 IPv4)
        // ---------------------------------------------------------
        else if (action == "local" || action == "lan") {
            QString subOption = (parts.size() > 1) ? parts[1].toLower() : "";
            if (subOption == "on" || subOption == "1" || subOption == "true") {
                AiControlManager::instance().enableSessionLocalMode(true);
                war3bot->switchLocalMode(true);
                LOG_APP_RUN(QString("🏠 [本地局域网模式] 已开启 | control_addr=%1").arg(war3bot->controlAddr()));
            } else if (subOption == "off" || subOption == "0" || subOption == "false") {
                AiControlManager::instance().enableSessionLocalMode(false);
                war3bot->switchLocalMode(false);
                LOG_APP_RUN(QString("🌐 [本地局域网模式] 已关闭（公网模式） | control_addr=%1").arg(war3bot->controlAddr()));
            } else if (subOption.isEmpty() || subOption == "status") {
                LOG_APP_RUN(QString("ℹ [本地局域网模式] is_local=%1 | control_addr=%2")
                                .arg(war3bot->isLocal() ? "true" : "false", war3bot->controlAddr()));
            } else {
                LOG_WARNING("用法: local [on|off|status]");
            }
            return;
        }
        // ---------------------------------------------------------
        // 命令: connect [用户名] [密码] [地址] [端口]
        // ---------------------------------------------------------
        else if (action == "connect") {
            QString user   = (parts.size() > 1) ? parts[1] : "";
            QString pass   = (parts.size() > 2) ? parts[2] : "";
            QString server = (parts.size() > 3) ? parts[3] : configServer;
            ushort port    = (parts.size() > 4) ? parts[4].toInt() : configPort;

            // 1. 如果没指定用户，全部上线
            if (user.isEmpty()) {
                LOG_APP_RUN("🤖 执行批量上线 (加载配置数量的机器人)...");
                BotManager::instance()->connectAllBotsToHost();
            }
            // 2. 指定用户上线
            else {
                const auto &bots = BotManager::instance()->getAllBots();
                bool found = false;
                for (const QPointer<Bot> &bot : bots) {
                    if (!bot || !bot->client) continue;
                    // 不区分大小写比较
                    if (bot->userName.compare(user, Qt::CaseInsensitive) == 0) {
                        found = true;
                        if (bot->client->isConnected()) {
                            LOG_WARNING(QString("⚠ 机器人 %1 已经在线 (状态: %2)，请先执行 stop 断开").arg(user).arg((int)bot->state));
                            break;
                        }

                        if (!pass.isEmpty()) {
                            bot->passWord = pass;
                        }

                        LOG_APP_RUN(QString("🤖 [Bot-%1] 正在连接: %2 -> %3:%4")
                                        .arg(bot->id).arg(bot->userName).arg(server, port));

                        QString targetServer = server.isEmpty() ? "127.0.0.1" : server;
                        ushort targetPort = (port == 0) ? 6112 : port;

                        bot->client->setCredentials(bot->userName, bot->passWord, Protocol_SRP_0x53);
                        bot->client->connectToHost(targetServer, targetPort);
                        break;
                    }
                }
                if (!found) {
                    LOG_WARNING(QString("❌ 未找到指定的机器人: %1 (请检查是否已通过 startAllBots 加载)").arg(user));
                }
            }
        }
        // ---------------------------------------------------------
        // 命令: create <游戏模式> <游戏名称> [虚拟房主名]
        // ---------------------------------------------------------
        else if (action == "create") {
            if (parts.size() < 2) {
                LOG_WARNING("用法: create <游戏名称> <游戏名称> [虚拟房主名]");
                return;
            }
            QString gameMode = parts[1];
            QString roomName = parts[2];
            QString hostName = (parts.size() > 2) ? parts[3] : "Admin";
            QString consoleClientId = "CONSOLE_" + QString::number(QDateTime::currentMSecsSinceEpoch());

            // createGame 内部会自动处理寻找空闲Bot或扩容a
            bool isSolo = false;
            bool scheduled = BotManager::instance()->selectBotAndCreateGame(consoleClientId, hostName, roomName, gameMode, From_Client, isSolo);

            if (scheduled) {
                LOG_APP_RUN(QString("✅ 任务已提交: 房主[%1] 房间[%2]").arg(hostName, roomName));
            } else {
                LOG_WARNING("❌ 创建请求被拒绝: 资源耗尽或冷却中");
            }
        }
        // ---------------------------------------------------------
        // 命令: cancel [Bot账号]
        // ---------------------------------------------------------
        else if (action == "cancel") {
            QString targetUser = (parts.size() > 1) ? parts[1] : "";
            const auto &bots = BotManager::instance()->getAllBots();
            int count = 0;

            // 批量/单个 处理逻辑合并
            for (const QPointer<Bot> &bot : bots) {
                if (!bot || !bot->client) continue;

                // 筛选条件：不为空闲 && 不为断开 && (目标为空 OR 名字匹配)
                bool isTarget = targetUser.isEmpty() || (bot->userName.compare(targetUser, Qt::CaseInsensitive) == 0);

                if (isTarget && bot->state != BotState::Idle && bot->state != BotState::Disconnected) {
                    QMetaObject::invokeMethod(bot, [bot]() {
                        if (bot) {
                            bot->resetGame(false, "Cancel Command");
                        }
                    }, Qt::QueuedConnection);
                    count++;
                    LOG_APP_RUN(QString("✅ 已投递重置任务: Bot-%1 (%2) 的房间").arg(bot->id).arg(bot->userName));

                    // 如果指定了单个目标，处理完直接退出循环
                    if (!targetUser.isEmpty()) break;
                }
            }

            if (count == 0) {
                LOG_WARNING(targetUser.isEmpty() ? "没有需要重置的房间。" : QString("未找到正在游戏的机器人: %1").arg(targetUser));
            } else {
                if (targetUser.isEmpty()) LOG_APP_RUN(QString("已批量重置 %1 个房间。").arg(count));
            }
        }
        // ---------------------------------------------------------
        // 命令: stop [Bot账号] (停止广播)
        // ---------------------------------------------------------
        else if (action == "stop") {
            QString targetUser = (parts.size() > 1) ? parts[1] : "";
            const auto &bots = BotManager::instance()->getAllBots();
            int count = 0;

            if (targetUser.isEmpty()) {
                LOG_APP_RUN("🛑 正在停止 [所有] 机器人的广播...");
                for (const QPointer<Bot> &bot : bots) {
                    if (bot && bot->client) {
                        bot->client->cancelGame();
                        count++;
                    }
                }
                LOG_APP_RUN(QString("已停止 %1 个机器人的广播").arg(count));
            } else {
                bool found = false;
                for (const QPointer<Bot> &bot : bots) {
                    if (bot && bot->client && bot->client->isConnected()) {
                        if (bot->userName.compare(targetUser, Qt::CaseInsensitive) == 0) {
                            bot->client->cancelGame();
                            LOG_APP_RUN(QString("✅ 已停止 Bot-%1 (%2) 的广播").arg(bot->id).arg(bot->userName));
                            found = true;
                            break;
                        }
                    }
                }
                if (!found) LOG_WARNING(QString("未找到指定的在线机器人: %1").arg(targetUser));
            }
        }
        // ---------------------------------------------------------
        // 命令: launch <Bot账号> (强制唤起全员魔兽进程，不开始)
        // ---------------------------------------------------------
        else if (action == "launch") {
            QString targetUser = (parts.size() > 1) ? parts[1] : "";
            if (targetUser.isEmpty()) {
                LOG_WARNING("用法: launch <Bot账号>");
                return;
            }

            const auto &bots = BotManager::instance()->getAllBots();
            bool found = false;
            for (const QPointer<Bot> &bot : bots) {
                if (bot && bot->userName.compare(targetUser, Qt::CaseInsensitive) == 0) {
                    found = true;

                    if (bot->state == BotState::Disconnected) {
                        LOG_ERROR(QString("❌ 机器人 %1 处于断开状态").arg(targetUser));
                        break;
                    }

                    LOG_APP_RUN(QString("📬 [指令委派] 正在请求 Bot-%1 处理服务端 Launch 任务").arg(bot->id));

                    // QMetaObject::invokeMethod(bot->client, "startLaunch", Qt::QueuedConnection);
                    break;
                }
            }
            if (!found) LOG_WARNING(QString("❌ 未找到机器人: %1").arg(targetUser));
        }
        // ---------------------------------------------------------
        // 命令: start <Bot账号> (强制执行逻辑开局)
        // ---------------------------------------------------------
        else if (action == "start") {
            QString targetUser = (parts.size() > 1) ? parts[1] : "";
            if (targetUser.isEmpty()) {
                LOG_WARNING("用法: start <Bot账号>");
                return;
            }

            const auto &bots = BotManager::instance()->getAllBots();
            bool found = false;
            for (const QPointer<Bot> &bot : bots) {
                if (bot && bot->userName.compare(targetUser, Qt::CaseInsensitive) == 0) {
                    found = true;
                    if (!bot->client || !bot->client->isConnected()) {
                        LOG_ERROR(QString("❌ 机器人 %1 未连接").arg(targetUser));
                        break;
                    }

                    if (bot->state == BotState::Idle) {
                        LOG_ERROR("❌ 机器人处于空闲状态，请先 create 房间");
                        break;
                    }

                    LOG_APP_RUN(QString("⚔ [服务端指令] 正在向 Bot-%1 (%2) 投递异步强制开局指令...").arg(bot->id).arg(targetUser));

                    // E-20：禁止在控制台线程直接修改 bot->state 或跨线程调用 bot->client->startGame()，
                    // 统一投递回 BotManager 线程经由标准 startGame 信号流执行
                    QMetaObject::invokeMethod(BotManager::instance(), [bot]() {
                        if (!bot || !bot->client || !BotManager::instance()) {
                            return;
                        }
                        emit BotManager::instance()->startGame(
                            bot->client,
                            bot->gameCreateInfo.clientId,
                            bot->gameCreateInfo.hostName,
                            bot->gameCreateInfo.roomName,
                            true);
                    }, Qt::QueuedConnection);
                    break;
                }
            }
            if (!found) LOG_WARNING(QString("❌ 未找到机器人: %1").arg(targetUser));
        }
        else {
            LOG_APP_RUN("未知命令。可用命令: log, local, connect, create, cancel, stop");
        }
    };

    // === 4. 控制台命令处理 ===
    Command *command = nullptr;
    if (enableConsole) {
        command = new Command(app.data());
        QObject::connect(command, &Command::inputReceived, app.data(), processCommand);
        command->start();
        LOG_APP_RUN("✅ 控制台命令监听已启动");
    }

    // === 5. 启动 IPC 本地服务器 ===
    QLocalServer *ipcServer = new QLocalServer(app.data());
    QLocalServer::removeServer(IPC_SERVER_NAME);

    if (ipcServer->listen(IPC_SERVER_NAME)) {
        LOG_APP_RUN(QString("✅ IPC 命令服务已启动，监听: %1").arg(ipcServer->fullServerName()));

#ifndef Q_OS_WIN
        // 直接获取 QLocalServer 监听的真实绝对路径
        QString socketPath = ipcServer->fullServerName();
        QFile ipcFile(socketPath);

        if (ipcFile.exists()) {
            bool permOk = ipcFile.setPermissions(
                QFile::ReadOwner | QFile::WriteOwner |
                QFile::ReadGroup | QFile::WriteGroup |
                QFile::ReadOther | QFile::WriteOther
                );
            if (permOk) {
                LOG_APP_RUN("│   └─ 🔐 权限设置成功: 允许所有用户写入 (0666)");
            } else {
                LOG_WARNING("│   └─ ⚠ 权限设置失败，可能导致其他用户无法发送指令");
            }
        }
#endif

        QObject::connect(ipcServer, &QLocalServer::newConnection, app.data(), [ipcServer, processCommand]() {
            QLocalSocket *clientConnection = ipcServer->nextPendingConnection();
            if (!clientConnection) return;
            QObject::connect(clientConnection, &QLocalSocket::readyRead, [clientConnection, processCommand]() {
                while (clientConnection->canReadLine()) {
                    QByteArray data = clientConnection->readLine();
                    QString cmd = QString::fromUtf8(data).trimmed();
                    if (!cmd.isEmpty()) {
                        processCommand(cmd);
                    }
                }
                if (clientConnection->bytesAvailable() > 0) {
                    QByteArray data = clientConnection->readAll();
                    QString cmd = QString::fromUtf8(data).trimmed();
                    if (!cmd.isEmpty()) processCommand(cmd);
                }
            });
            QObject::connect(clientConnection, &QLocalSocket::disconnected, clientConnection, &QLocalSocket::deleteLater);
        });

    } else {
        LOG_ERROR(QString("❌ IPC 服务启动失败: %1").arg(ipcServer->errorString()));
    }

    // === 6. 定时状态报告 ===
    auto formatDuration = [](qint64 totalSeconds) -> QString {
        if (totalSeconds < 0) return "0s";
        qint64 days = totalSeconds / 86400;
        qint64 hours = (totalSeconds % 86400) / 3600;
        qint64 minutes = (totalSeconds % 3600) / 60;
        qint64 seconds = totalSeconds % 60;

        QString res;
        if (days > 0) res += QString("%1d ").arg(days);
        if (hours > 0) res += QString("%1h ").arg(hours);
        if (minutes > 0) res += QString("%1m ").arg(minutes);
        if (seconds > 0 || res.isEmpty()) res += QString("%1s").arg(seconds);
        return res.trimmed();
    };

    QTimer *statusTimer = new QTimer(app.data());
    QDateTime startTime = QDateTime::currentDateTime();

    QObject::connect(statusTimer, &QTimer::timeout, app.data(), [startTime, war3bot, formatDuration]() {
        if (!BotManager::instance()) return;

        qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

        QMap<BotState, int> stateCounts;
        QStringList anomalies;
        const auto &bots = BotManager::instance()->getAllBots();
        int online = 0;

        for (const QPointer<Bot> &bot : bots) {
            if (!bot) continue;
            bool isOnline = (bot->state != BotState::Disconnected &&
                             bot->state != BotState::Unregistered) ||
                            (bot->client && bot->client->isConnected());
            if (isOnline) {
                online++;
                stateCounts[bot->state]++;
                if (bot->state == BotState::Finishing && (nowMs - bot->finishingStartTime) > 180000)
                    anomalies << QString("[%1] 结算超时").arg(bot->userName);
                if (bot->state == BotState::Creating && (nowMs - bot->gameCreateInfo.createTime) > 60000)
                    anomalies << QString("[%1] 创建超时").arg(bot->userName);
            }
        }

        auto onlinePlayers = NetManager::instance() ? NetManager::instance()->getOnlinePlayers() : QList<RegisterInfo>();
        bool hasPlayers = !onlinePlayers.isEmpty();

        // [根节点]
        LOG_APP_RUN(QString("🔄 [系统状态报告] %1").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss")));

        // [运行时间]
        LOG_APP_RUN(QString("├─ 运行时间: %1").arg(formatDuration(startTime.secsTo(QDateTime::currentDateTime()))));

        // [机器人概览]
        LOG_APP_RUN(QString("├─ 机器人概览 (在线: %1/%2)").arg(online).arg(bots.size()));
        LOG_APP_RUN(QString("│   ├─ 🟢 空闲: %1 | ⚔ 游戏中: %2").arg(stateCounts[BotState::Idle]).arg(stateCounts[BotState::Started]));
        LOG_APP_RUN(QString("│   └─ 🟡 等待/创建: %1").arg(stateCounts[BotState::Waiting] + stateCounts[BotState::Creating]));

        QString anomalyHeader = hasPlayers ? "├─ " : "└─ ";
        QString anomalyPrefix = hasPlayers ? "│   " : "    ";

        if (!anomalies.isEmpty()) {
            LOG_APP_RUN(anomalyHeader + "🚨 异常预警");
            for (int i = 0; i < anomalies.size(); ++i) {
                QString branch = (i == anomalies.size() - 1) ? "└─ " : "├─ ";
                LOG_APP_RUN(anomalyPrefix + branch + anomalies[i]);
            }
        } else {
            LOG_APP_RUN(anomalyHeader + "🚨 异常预警: 无异常");
        }

        if (hasPlayers) {
            LOG_APP_RUN(QString("└─ 活跃玩家 (当前: %1人)").arg(onlinePlayers.size()));

            // 按进入时间排序
            std::sort(onlinePlayers.begin(), onlinePlayers.end(), [](const RegisterInfo& a, const RegisterInfo& b){
                return a.firstSeen < b.firstSeen;
            });

            int countToPrint = qMin(onlinePlayers.size(), 3);
            bool hasMore = onlinePlayers.size() > 3;

            for (int i = 0; i < countToPrint; ++i) {
                bool isLastInList = (i == countToPrint - 1) && !hasMore;
                QString connector = isLastInList ? " │   └─ " : " │   ├─ ";
                qint64 durationSec = (nowMs - onlinePlayers[i].firstSeen) / 1000;

                LOG_APP_RUN(QString("%1%2 (%3)").arg(connector, onlinePlayers[i].userName, formatDuration(durationSec)));
            }

            if (hasMore) {
                LOG_APP_RUN(QString(" │   └─ ...等额外 %1 人").arg(onlinePlayers.size() - 3));
            }
        }
    });

    // 设置间隔为 30 秒 (30000 毫秒)
    statusTimer->start(30000);

    // === 6. 退出清理 ===
    QObject::connect(app.data(), &SingleApplication::aboutToQuit, war3bot, [war3bot]() {
        LOG_APP_RUN("正在关闭 War3Bot 服务器...");
        war3bot->stopServer();
    });

    int result = SingleApplication::exec();
    // N-2：在 Logger 析构前恢复旧 Qt 消息钩子，避免退出期 qWarning 访问已析构对象
    qInstallMessageHandler(s_prevQtMessageHandler);
    Logger::destroyInstance();

#ifdef HAS_GUI_SUPPORT
    if(mainWindow) delete mainWindow;
#endif

    return result;
}
