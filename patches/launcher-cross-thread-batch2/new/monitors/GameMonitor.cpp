#include "../managers/SettingsManager.h"
#include "../PerformanceProbe.h"
#include "../managers/ThreadManager.h"
#include "../managers/ClientManager.h"
#include "../helpers/ProcessHelper.h"
#include "../monitors/GameMonitor.h"
#include "../managers/RoomManager.h"
#include "../managers/HookManager.h"
#include "../managers/IpcManager.h"
#include "../helpers/DebugHelper.h"
#include "../GlobalConfig.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QSettings>
#include <QFileInfo>
#include <QThread>
#include <QDir>

static const QString LOG_TAG = "game_monitor";

GameMonitor &GameMonitor::instance()
{
    static GameMonitor instance;
    return instance;
}

GameMonitor::GameMonitor(QObject *parent)
    : QObject(parent), m_lastGameRunning(false), m_isInjecting(false), m_currentStep(InitIPC)
{
    m_monitorInterval = 500;
    m_injectionDelay = 500;

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &GameMonitor::onTimerTimeout);

    m_setupTimer = new QTimer(this);
    m_setupTimer->setInterval(500);
    connect(m_setupTimer, &QTimer::timeout, this, &GameMonitor::onSetupTimeout);

    m_dllCheckTimer = new QTimer(this);
    m_dllCheckTimer->setInterval(500);
    connect(m_dllCheckTimer, &QTimer::timeout, this, &GameMonitor::onDllCheckTimeout);

    m_gameStatusTimer = new QTimer(this);
    m_gameStatusTimer->setInterval(500);
    connect(m_gameStatusTimer, &QTimer::timeout, this, &GameMonitor::checkGameStatus);
    m_gameStatusTimer->start();

    // 在主线程构造期先按值缓存游戏路径，并监听后续变更（moveToThread 后自动走 QueuedConnection）
    m_gamePath = SettingsManager::instance().getGamePath();
    connect(&SettingsManager::instance(), &SettingsManager::gamePathChanged,
            this, &GameMonitor::onGamePathChanged, Qt::QueuedConnection);

    initGameMonitor();
    setObjectName("GameMonitor");
    ThreadManager::instance().registerInstance(this, "GameMonitor");
}

void GameMonitor::onGamePathChanged(const QString &newPath)
{
    const QString nativePath = newPath.isEmpty() ? QString() : QDir::toNativeSeparators(newPath);
    if (m_gamePath == nativePath) {
        return;
    }
    m_gamePath = nativePath;
    if (m_enableMonitor && !m_gamePath.isEmpty()) {
        startMonitoring(m_gamePath);
    }
}

GameMonitor::~GameMonitor()
{
    cleanup();
}

void GameMonitor::cleanup()
{
    PERF_FUNCTION();
    DebugHelper::recordTreeLog(LOG_TAG, "🛑 [GameMonitor] 停止所有监视任务...", 0, true);

    if (m_wmiWorker) m_wmiWorker->stop();
    if (m_wmiThread) {
        m_wmiThread->quit();
        m_wmiThread->wait();
    }

    if (m_timer) m_timer->stop();
    if (m_setupTimer) m_setupTimer->stop();
    if (m_gameStatusTimer) m_gameStatusTimer->stop();
    if (m_dllCheckTimer) m_dllCheckTimer->stop();

    if (m_hProcess) { CloseHandle(m_hProcess); m_hProcess = nullptr; }
    this->disconnect();
}

void GameMonitor::initGameMonitor()
{
    if (m_timer->isActive()) return;

    const QString targetFile = "DebugConfig.ini";

    struct ConfigSource {
        QString path;
        bool isRegistry;
        QString label;
    };

    QList<ConfigSource> sources = {
        { GlobalConfig::instance().getAppDataConfigPath(targetFile), false, "AppData" },
        { GlobalConfig::instance().getConfigFilePath(targetFile),    false, "本地" },
        { GlobalConfig::instance().getRegistryPath(),                true,  "注册表" }
    };

    bool enableMonitor = false;
    bool foundInConfig = false;
    m_monitorMode = ModeWmi;
    m_monitorInterval = 500;
    m_injectionDelay = 500;
    QString usedSourceLabel;
    QString usedSourcePath;

    for (const auto& source : sources) {
        if (source.path.isEmpty()) continue;

        QSettings settings(source.path, source.isRegistry ? QSettings::NativeFormat : QSettings::IniFormat);
        if (!source.isRegistry) {
            settings.setIniCodec("UTF-8");
        }

        // 检查是否存在该分组
        if (settings.childGroups().contains("GameMonitor")) {
            settings.beginGroup("GameMonitor");
            if (settings.contains("enableGameMonitor")) {
                enableMonitor = settings.value("enableGameMonitor", false).toBool();
                m_monitorInterval = settings.value("monitorInterval", 500).toInt();
                m_injectionDelay = settings.value("injectionDelay", 500).toInt();
                QString modeStr = settings.value("monitorMode", "Wmi").toString();
                if (modeStr.toUpper() == "WMI") {
                    m_monitorMode = ModeWmi;
                } else {
                    m_monitorMode = ModeTimer;
                }

                usedSourceLabel = source.label;
                usedSourcePath = source.path;
                foundInConfig = true;
                settings.endGroup();
                break;
            }
            settings.endGroup();
        }
    }

    if (foundInConfig) {
        DebugHelper::recordTreeLog(LOG_TAG, "⚙ [GameMonitor] 配置加载成功", 0, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 📂 配置源: %1 (%2)").arg(usedSourceLabel, usedSourcePath), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🛠 运行模式: %1").arg(m_monitorMode == ModeWmi ? "WMI 高效率事件驱动" : "Timer 定时轮询"), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 状态: %1").arg(enableMonitor ? "已启用" : "已禁用"), 1, true);
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, "❓ [GameMonitor] 未在任何配置源中找到配置，默认不启用", 0, true);
    }

    // 3. 使用主线程预缓存的游戏路径，避免在 GameMonitorBackendThread 跨线程触发 SettingsManager::loadGamePath()
    m_enableMonitor = enableMonitor;
    const QString gamePath = m_gamePath;

    // 4. 执行启动逻辑
    if (enableMonitor) {
        if (gamePath.isEmpty()) {
            DebugHelper::recordTreeLog(LOG_TAG, "⚠ [GameMonitor] 已启用监视，但未能获取到有效的游戏路径！", 0, true);
        } else {
            QString path = QDir::toNativeSeparators(gamePath);

            DebugHelper::recordTreeLog(LOG_TAG, "🚀 [GameMonitor] 启动监视环境配置:", 0, false);
            DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 📂 游戏路径: %1").arg(path), 1, false);
            DebugHelper::recordTreeLog(LOG_TAG, QString("├─ ⏱ 轮询频率: %1 ms").arg(m_monitorInterval), 1, false);
            DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ⏳ 注入延迟: %1 ms").arg(m_injectionDelay), 1, true);

            startMonitoring(path);
        }
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, "ℹ [GameMonitor] 监视器在当前配置中未启用", 0, true);
    }
}

void GameMonitor::startMonitoring(const QString &path)
{
    m_gamePath = path;
    m_targetExeName = QFileInfo(path).fileName();

    DebugHelper::recordTreeLog(LOG_TAG, QString("▶ [GameMonitor] 开始监视目标: %1 | 模式: %2")
                                            .arg(m_targetExeName, m_monitorMode == ModeWmi ? "WMI 内核事件" : "Timer 轮询"), 0, true);

    if (m_monitorMode == ModeTimer) {
        if (m_timer->isActive()) return;
        if (m_monitorInterval <= 0) m_monitorInterval = 500;
        m_timer->setInterval(m_monitorInterval);
        m_timer->start();
    } else {
        if (m_wmiThread) return;
        m_wmiThread = new QThread(this);
        m_wmiWorker = new WmiWorker(m_targetExeName);
        m_wmiWorker->moveToThread(m_wmiThread);
        connect(m_wmiThread, &QThread::started, m_wmiWorker, &WmiWorker::processWatchLoop);
        connect(m_wmiWorker, &WmiWorker::processStarted, this, &GameMonitor::onWmiProcessStarted);
        m_wmiThread->start();

        if (ProcessHelper::instance().isProcessRunning(m_targetExeName)) {
            unsigned long pid = ProcessHelper::instance().getProcessIdByName(m_targetExeName);
            DebugHelper::recordTreeLog(LOG_TAG, QString("🔍 [GameMonitor] 启动时检测到进程已在运行, PID: %1").arg(pid), 0, true);
            onWmiProcessStarted(pid);
        }
    }
}

bool GameMonitor::checkGameStatus()
{
    QString target = m_targetExeName.isEmpty() ? "war3.exe" : m_targetExeName;
    bool isRunning = ProcessHelper::instance().isProcessRunning(target);

    if (m_monitorMode == ModeWmi) {
        if (m_lastGameRunning && !isRunning) {
            DebugHelper::recordTreeLog(LOG_TAG, "⚠ [保底检查] WMI/句柄信号丢失！物理进程已消失，强制执行清理流程", 0, true);
            onWmiProcessFinished();
        }
    }

    if (isRunning) {
        if (!m_lastGameRunning) {
            DebugHelper::recordTreeLog(LOG_TAG, "📡 [GameMonitor] 检测到启动 -> 发送 gameStateChanged(true, 0)", 0, true);
            m_installRetryCount = 0;
            if (!m_dllCheckTimer->isActive()) m_dllCheckTimer->start();
            emit gameStateChanged(true, 0);
            // 轮询发现启动时也必须挂退出句柄；仅 WMI Start 路径会调 setupExitMonitoring，
            // 否则进程退出信号丢失，局末自动保存不会触发。
            const unsigned long pid = ProcessHelper::instance().getProcessIdByName(target);
            setupExitMonitoring(pid);
        }
    } else {

        if (m_monitorMode == ModeTimer) {
            emit gameStateChanged(false, -1);
        }

        if (!GlobalConfig::instance().isCredentialScreen() &&
            GlobalConfig::instance().isLauncherLoggedIn() &&
            !ClientManager::instance().isConnected()) {

            static qint64 lastRetryTime = 0;
            static quint64 autoReloginAttempt = 0;
            qint64 currentTime = QDateTime::currentMSecsSinceEpoch();

            if (currentTime - lastRetryTime > 5000) {
                lastRetryTime = currentTime;
                const quint64 attempt = ++autoReloginAttempt;
                const QString user = GlobalConfig::instance().userName();
                const QString host = GlobalConfig::instance().bnetLoginHost();
                DebugHelper::recordTreeLog(
                    LOG_TAG,
                    QString("🔄 [AutoRelogin #%1] 自动重登触发 | 游戏运行: 否 | Launcher登录标记: 是 | TCP已连接: 否 | 用户: %2 | 目标: %3:6112")
                        .arg(attempt)
                        .arg(user.isEmpty() ? QStringLiteral("(空)") : user,
                             host.isEmpty() ? QStringLiteral("(空)") : host),
                    0,
                    true);

                RoomManager::instance().beginWar3Exit("GameMonitor auto relogin");
                if (RoomManager::instance().joinSource() == RoomManager::War3Client) {
                    QMetaObject::invokeMethod(&RoomManager::instance(), "cleanup", Qt::QueuedConnection);
                }

                QString pass = GlobalConfig::instance().savedPassword();

                if (!user.isEmpty() && !pass.isEmpty()) {
                    const bool queued = QMetaObject::invokeMethod(
                        &ClientManager::instance(), "login", Qt::QueuedConnection,
                        Q_ARG(QString, user),
                        Q_ARG(QString, pass),
                        Q_ARG(QString, host),
                        Q_ARG(quint16, 6112));
                    DebugHelper::recordTreeLog(
                        LOG_TAG,
                        QString("📨 [AutoRelogin #%1] login 调用已%2")
                            .arg(QString::number(attempt),
                                 queued ? QStringLiteral("排队") : QStringLiteral("拒绝排队")),
                        0,
                        true);
                } else {
                    DebugHelper::recordTreeLog(
                        LOG_TAG,
                        QString("⚠ [AutoRelogin #%1] 未发起登录：账号或已保存密码为空").arg(attempt),
                        0,
                        true);
                }
            }
        }

        if (m_lastGameRunning) {
            DebugHelper::recordTreeLog(LOG_TAG, "📡 [GameMonitor] 状态从运行转为停止，执行 IPC 清理", 0, true);
            if (m_dllCheckTimer->isActive()) m_dllCheckTimer->stop();
            if (m_setupTimer->isActive()) m_setupTimer->stop();

            QMetaObject::invokeMethod(&IpcManager::instance(), "resetIpc", Qt::QueuedConnection);

            if (m_monitorMode == ModeTimer) {
                emit gameStateChanged(false, -1);
            }
        }
    }

    m_lastGameRunning = isRunning;
    return isRunning;
}

bool GameMonitor::checkHookStatusAndInstall(bool checkImmediately)
{
    // 1. 基础检查：进程是否存在
    if (!ProcessHelper::instance().isProcessRunning(m_targetExeName)) {
        if (m_isFullyInitialized) {
            DebugHelper::recordTreeLog(LOG_TAG, "🔴 [GameMonitor] 进程已消失，重置状态", 0, true);
        }
        m_isFullyInitialized = false;
        m_isInjecting = false;
        return false;
    }

    // 2. 状态检查：如果已经初始化且不是强制立即执行
    if (m_isFullyInitialized && !checkImmediately) {
        DebugHelper::recordTreeLog(LOG_TAG, "ℹ️ [GameMonitor] 游戏已就绪且无需立即检查，维持心跳", 0, true);
        maintainHeartbeat();
        return true;
    }

    // 3. 状态锁：原子交换
    if (m_isInjecting.exchange(true)) {
        DebugHelper::recordTreeLog(LOG_TAG, QString("⚠ [GameMonitor] 拦截：由于注入锁已被占用，跳过本次请求 | 来源: %1")
                                                .arg(checkImmediately ? "立即请求" : "定时器"), 0, true);
        return true;
    }

    bool isDllPresent = HookManager::instance().isDllInjected(m_targetExeName, "hook.dll");
    DebugHelper::recordTreeLog(LOG_TAG, QString("🔍 [GameMonitor] 状态确认 - DLL是否存在: %1 | 目标版本目标: %2")
                                            .arg(isDllPresent ? "是" : "否", m_targetExeName), 0, true);

    if (checkImmediately) {
        DebugHelper::recordTreeLog(LOG_TAG, "🚀 [GameMonitor] 命中黄金路径：接收到立即执行请求", 0, false);
        m_timer->stop();

        if (!isDllPresent) {
            DebugHelper::recordTreeLog(LOG_TAG, "├─ 🧪 [FastPath] 未检测到 DLL，执行强制同步注入", 1, false);
            ProcessHelper::instance().injectHookDll(m_gamePath);
        }

        // 稍微给一点时间让 DLL 初始化
        QTimer::singleShot(20, this, [this]() {
            DebugHelper::recordTreeLog(LOG_TAG, "├─ 🧪 [FastPath] 开始执行初始化(initialize)", 1, false);
            if (HookManager::instance().initialize()) {
                DebugHelper::recordTreeLog(LOG_TAG, "├─ 🧪 [FastPath] 开始执行挂钩(installAllHooks)", 1, false);
                if (HookManager::instance().installAllHooks()) {
                    DebugHelper::recordTreeLog(LOG_TAG, "✅ [FastPath] 钩子抢占安装成功！", 1, false);
                    m_isFullyInitialized = true;
                } else {
                    DebugHelper::recordTreeLog(LOG_TAG, "├─ ❌ [FastPath] installAllHooks 返回失败", 1, false);
                }
            } else {
                DebugHelper::recordTreeLog(LOG_TAG, "├─ ❌ [FastPath] initialize 返回失败", 1, false);
            }
            m_isInjecting = false;
            m_timer->start();
            DebugHelper::recordTreeLog(LOG_TAG, "└─ [FastPath] 序列执行完毕，释放锁并重启定时器", 1, true);
        });
        return true;
    }

    // 4. 标准延迟路径
    if (!isDllPresent) {
        DebugHelper::recordTreeLog(LOG_TAG, "⏳ [GameMonitor] 检测到游戏运行但未注入，开启标准延迟序列...", 0, true);
        m_timer->stop();

        QTimer::singleShot(m_injectionDelay, this, [this]() {
            DebugHelper::recordTreeLog(LOG_TAG, "⏳ [GameMonitor] 延迟注入序列触发...", 0, false);
            if (!ProcessHelper::instance().isProcessRunning(m_targetExeName)) {
                DebugHelper::recordTreeLog(LOG_TAG, "└─ 🛑 [GameMonitor] 延迟期间进程消失，放弃注入", 1, true);
                m_isInjecting = false;
                m_timer->start();
                return;
            }

            if (ProcessHelper::instance().injectHookDll(m_gamePath)) {
                QTimer::singleShot(500, this, [this]() {
                    if (HookManager::instance().initialize()) {
                        QTimer::singleShot(500, this, [this]() {
                            DebugHelper::recordTreeLog(LOG_TAG, "├─ ⏳ [GameMonitor] 延迟序列：尝试安装钩子", 1, false);
                            m_isFullyInitialized = HookManager::instance().installAllHooks();
                            m_isInjecting = false;
                            m_timer->start();
                            DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ✅ [GameMonitor] 延迟序列安装结束，结果: %1")
                                                                    .arg(m_isFullyInitialized ? "成功" : "失败"), 1, true);
                        });
                    } else {
                        m_isInjecting = false;
                        m_timer->start();
                    }
                });
            } else {
                DebugHelper::recordTreeLog(LOG_TAG, "└─ ❌ [GameMonitor] 延迟序列：injectHookDll 失败", 1, true);
                m_isInjecting = false;
                m_timer->start();
            }
        });
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, "ℹ️ [GameMonitor] DLL已在线但未初始化，执行快速补挂流程", 0, true);
        QTimer::singleShot(100, this, [this]() {
            if (HookManager::instance().initialize()) {
                m_isFullyInitialized = HookManager::instance().installAllHooks();
                DebugHelper::recordTreeLog(LOG_TAG, QString("✅ [GameMonitor] 补挂完成，结果: %1").arg(m_isFullyInitialized ? "成功" : "失败"), 0, true);
            }
            m_isInjecting = false;
            m_timer->start();
        });
    }

    return true;
}

void GameMonitor::maintainHeartbeat()
{
    m_injectionDelay = 500;
    if (m_monitorInterval < 5000) {
        m_monitorInterval += 500;
    } else {
        m_monitorInterval = 2000;
    }
    m_timer->setInterval(m_monitorInterval);
}

void GameMonitor::onDllCheckTimeout()
{
    QString target = m_targetExeName.isEmpty() ? "war3.exe" : m_targetExeName;

    if (!ProcessHelper::instance().isProcessRunning(target)) {
        m_dllCheckTimer->stop();
        return;
    }

    if (HookManager::instance().isDllInjected(target, "hook.dll")) {
        DebugHelper::recordTreeLog(LOG_TAG, "✅ [Step 0] 检测到 hook.dll 已注入，开始分步初始化序列...", 0, true);

        // 停止检测定时器
        m_dllCheckTimer->stop();

        // 启动分步初始化定时器
        m_currentStep = InitIPC;
        m_setupTimer->start();
    }
}

void GameMonitor::onSetupTimeout()
{
    QString target = m_targetExeName.isEmpty() ? "war3.exe" : m_targetExeName;

    if (!ProcessHelper::instance().isProcessRunning(target)) {
        DebugHelper::recordTreeLog(LOG_TAG, "🛑 [Setup] 初始化序列中断：检测到游戏已退出", 0, true);
        m_setupTimer->stop();
        m_installRetryCount = 0;
        QMetaObject::invokeMethod(&IpcManager::instance(), "resetIpc", Qt::QueuedConnection);
        emit gameStateChanged(false, -1);
        return;
    }

    if (m_installRetryCount >= 3) {
        DebugHelper::recordTreeLog(LOG_TAG, QString("❌ [Setup] 严重错误：步骤 %1 尝试 3 次均失败，停止初始化").arg(m_currentStep), 0, true);
        m_setupTimer->stop();
        emit gameStateChanged(true, -1);
        return;
    }

    switch (m_currentStep) {
    case InitIPC: {
        DebugHelper::recordTreeLog(LOG_TAG, "⚙ [Setup] Step 1: 初始化 Qt 端共享内存...", 0, false);
        QString ipcError;
        QMetaObject::invokeMethod(&IpcManager::instance(), "initIpcManager",
                                  Qt::BlockingQueuedConnection,
                                  Q_RETURN_ARG(QString, ipcError));

        if (!ipcError.isEmpty()) {
            DebugHelper::recordTreeLog(LOG_TAG, "└─ ❌ 共享内存失败: " + ipcError, 1, true);
            m_installRetryCount++;
        } else {
            DebugHelper::recordTreeLog(LOG_TAG, "└─ ✅ 共享内存初始化成功", 1, true);
            m_currentStep = CallInit;
            m_installRetryCount = 0;
        }
        break;
    }

    case CallInit: {
        DebugHelper::recordTreeLog(LOG_TAG, "⚙ [Setup] Step 2: 远程调用 DLL initialize...", 0, false);
        if (HookManager::instance().callHookFunction(target, "initialize")) {
            DebugHelper::recordTreeLog(LOG_TAG, "└─ ✅ DLL 初始化指令已送达", 1, true);
            m_currentStep = CallHooks;
            m_installRetryCount = 0;
        } else {
            m_installRetryCount++;
            DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ⚠ 等待 DLL 响应 (第 %1 次重试)...").arg(m_installRetryCount), 1, true);
        }
        break;
    }

    case CallHooks: {
        DebugHelper::recordTreeLog(LOG_TAG, "⚙ [Setup] Step 3: 远程调用 installAllHooks...", 0, false);
        if (HookManager::instance().callHookFunction(target, "installAllHooks")) {
            DebugHelper::recordTreeLog(LOG_TAG, "✅ 挂钩指令执行成功", 1, false);
            m_currentStep = Finished;
            m_installRetryCount = 0;

            DebugHelper::recordTreeLog(LOG_TAG, "└─ 📡 序列圆满完成，通知 UI 进入'运行中'状态", 1, true);
            emit gameStateChanged(true, 1);
        } else {
            m_installRetryCount++;
            DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ⚠ 挂钩失败 (第 %1 次重试)...").arg(m_installRetryCount), 1, true);
        }
        break;
    }

    case Finished: {
        m_setupTimer->stop();
        m_installRetryCount = 0;
        DebugHelper::recordTreeLog(LOG_TAG, "🎉 [Setup] 初始化序列定时器已安全关闭", 0, true);
        break;
    }
    }
}

void GameMonitor::onWmiProcessStarted(unsigned long pid)
{
    if (m_lastGameRunning) return;
    DebugHelper::recordTreeLog(LOG_TAG, QString("🔔 [WMI/Start] 检测到启动 PID: %1 -> 发送 gameStateChanged(true, 0)").arg(pid), 0, true);

    m_lastGameRunning = true;
    m_installRetryCount = 0;
    if (!m_dllCheckTimer->isActive()) m_dllCheckTimer->start();

    emit gameStateChanged(true, 0);
    setupExitMonitoring(pid);
}

void GameMonitor::setupExitMonitoring(unsigned long pid)
{
    if (m_exitNotifier) { m_exitNotifier->setEnabled(false); m_exitNotifier->deleteLater(); m_exitNotifier = nullptr; }
    if (m_hProcess) { CloseHandle(m_hProcess); m_hProcess = nullptr; }

    if (pid == 0) pid = ProcessHelper::instance().getProcessIdByName(m_targetExeName);
    if (pid == 0) {
        DebugHelper::recordTreeLog(LOG_TAG, "❌ [GameMonitor] 无法获取 PID，退出监控失败", 0, true);
        return;
    }

    m_hProcess = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (m_hProcess) {
        m_exitNotifier = new QWinEventNotifier(m_hProcess, this);
        connect(m_exitNotifier, &QWinEventNotifier::activated, this, &GameMonitor::onWmiProcessFinished);
        DebugHelper::recordTreeLog(LOG_TAG, QString("✅ [GameMonitor] 成功挂载内核句柄监控 (PID: %1)").arg(pid), 0, true);
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, QString("❌ [GameMonitor] OpenProcess 失败 (错误码: %1)").arg(GetLastError()), 0, true);
    }
}

void GameMonitor::onWmiProcessFinished()
{
    DebugHelper::recordTreeLog(LOG_TAG, "🔕 [GameMonitor] 接收到内核信号：进程已退出", 0, false);

    if (m_exitNotifier) {
        m_exitNotifier->setEnabled(false);
        m_exitNotifier->deleteLater();
        m_exitNotifier = nullptr;
    }
    if (m_hProcess) {
        CloseHandle(m_hProcess);
        m_hProcess = nullptr;
    }

    if (m_dllCheckTimer->isActive()) m_dllCheckTimer->stop();
    if (m_setupTimer->isActive()) m_setupTimer->stop();

    DebugHelper::recordTreeLog(LOG_TAG, "├─ 📡 发送 gameStateChanged(false, -1)", 1, false);
    emit gameStateChanged(false, -1);

    m_lastGameRunning = false;
    m_isFullyInitialized = false;

    QMetaObject::invokeMethod(&IpcManager::instance(), "resetIpc", Qt::QueuedConnection);
    DebugHelper::recordTreeLog(LOG_TAG, "└─ 🕵 状态清理完毕，等待下次启动", 1, true);
}
