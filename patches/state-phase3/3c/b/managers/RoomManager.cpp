#include "../functions/MainUIFunction.h"
#include "../managers/SettingsManager.h"
#include "../managers/NetworkManager.h"
#include "../managers/VersionManager.h"
#include "../managers/ThreadManager.h"
#include "../managers/ClientManager.h"
#include "../managers/RoomManager.h"
#include "../managers/ChatManager.h"
#include "../monitors/GameMonitor.h"
#include "../helpers/DebugHelper.h"
#include "../managers/MapManager.h"
#include "../managers/MapManager.h"
#include "../managers/IpcManager.h"
#include "../managers/MapManager.h"
#include "../managers/GameManager.h"
#include "../helpers/pinghelper.h"
#include "../PerformanceProbe.h"
#include "../MessageType.h"
#include <QRegularExpression>
#include <QCoreApplication>
#include <QSignalBlocker>
#include <QNetworkProxy>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDataStream>
#include <QJsonArray>
#include <QUrlQuery>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QDateTime>
#include <QSettings>
#include <QFileInfo>
#include <QtEndian>
#include <QDir>
#include <QTimer>

RoomManager &RoomManager::instance() {
    static RoomManager instance;
    return instance;
}

RoomManager::RoomManager(QObject *parent)
    : QObject(parent)
{
    const QString logFile = "room_manager";

    // 1. 定时器与网络资源初始化（必须在 moveToThread 之前创建子对象，否则跨线程设父对象会失败）
    m_mapCheckTimer = new QTimer(this);
    m_mapCheckTimer->setInterval(1000);
    connect(m_mapCheckTimer, &QTimer::timeout, this, &RoomManager::onMapCheckTimeout);

    m_swapSelfTimer = new QTimer(this);
    m_swapSelfTimer->setSingleShot(true);
    connect(m_swapSelfTimer, &QTimer::timeout, this, []() {
        DebugHelper::recordTreeLog("room_manager", "⏳ [RoomManager] 自身槽位防抖结束，触发发送 /swapself 指令同步 UI 颜色", 0, true);

        // 来源：防抖定时器超时触发刷新自身槽位
        NetworkManager::instance().handleChatCommand(
            "/swapself",
            GlobalConfig::instance().userName(),
            "Debounce Timer Expired For Slot Refresh"
            );
    });

    m_vSocket = new QTcpSocket(this);
    m_vSocket->setProxy(QNetworkProxy::NoProxy);
    m_networkMgr = new QNetworkAccessManager(this);

    // 2. 线程安全防护与强制归属迁移（子对象已挂载到 this，随 this 一同迁移到主线程）
    QThread *mainThread = qApp->thread();
    if (QThread::currentThread() != mainThread) {
        DebugHelper::recordTreeLog(logFile, "┌─ ⚠ [严重线程告警] RoomManager 在子线程中被初始化！", 0);
        DebugHelper::recordTreeLog(logFile, QString("├─ 当前执行线程: %1").arg(QString::asprintf("%p", QThread::currentThread())), 1);
        DebugHelper::recordTreeLog(logFile, QString("└─ 目标主线程: %1，正在强制迁移对象属主 (moveToThread)...")
                                                .arg(QString::asprintf("%p", mainThread)), 0, true);

        this->moveToThread(mainThread);
    }

    // 3. 套接字信号绑定
    connect(m_vSocket, &QTcpSocket::connected,          this, &RoomManager::onConnected);
    connect(m_vSocket, &QTcpSocket::readyRead,          this, &RoomManager::onReadyRead);
    connect(m_vSocket, &QTcpSocket::disconnected,       this, &RoomManager::onDisconnected);
    connect(m_vSocket, &QAbstractSocket::errorOccurred, this, &RoomManager::onError);

    // 4. 版本管理模块联动
    connect(&VersionManager::instance(), &VersionManager::switchStarted, this, [this]() {
        setIsVersionSwitching(true, "RoomManager Connect VersionManager [switchFinished] Single");
    });

    connect(&VersionManager::instance(), &VersionManager::switchFinished,
            this, [this](bool success, const QString &versionName, const QString &message, int flags, bool needContinue, bool isCreating) {
                Q_UNUSED(flags);
                setIsVersionSwitching(false, "RoomManager Connect VersionManager [switchFinished] Single");
                if (!needContinue) return;

                if (isCreating) {
                    if (success) {
                        DebugHelper::recordTreeLog("room_manager", QString("✅ [版本切换] 魔兽版本切换成功，恢复建房请求 | 当前版本: %1").arg(versionName), 0, true);
                        sendCreateRoomCommand();
                    } else {
                        DebugHelper::recordTreeLog("room_manager", QString("❌ [版本切换] 魔兽版本切换失败，取消建房请求 | 原因: %1").arg(message), 0, true);
                        emit roomCreatedFailed(message, ERR_VERSION_SWITCH_FAILED);
                    }
                }
            }, Qt::QueuedConnection);

    // 5. 启动与游戏生命周期信号
    connect(&MainUIFunction::instance(), &MainUIFunction::launchProgress,
            this, [this](int percent, const QString &msg, MainUIFunction::LaunchSource source) {
                if (source != MainUIFunction::Room || !isInRoom()) return;

                // 启动失败或进度归零时，彻底恢复按钮的所有初始状态
                if (percent < 0) {
                    setLaunchProgress(0.0, "RoomManager Connect MainUIFunction [launchProgress] Single");
                    if (isLaunching()) {
                        transition(RoomPhase::InRoom, QStringLiteral("RoomManager Connect MainUIFunction [launchProgress] Single"));
                    }
                    setIsGameRunning(false, "RoomManager Connect MainUIFunction [launchProgress] Single");

                    // 恢复按钮初始文本
                    setLaunchStatusText(tr("开始游戏"), "RoomManager Connect MainUIFunction [launchProgress] Single");
                    return;
                }

                // 正常进度更新
                setLaunchProgress(percent / 100.0, "RoomManager Connect MainUIFunction [launchProgress] Single");

                if (!msg.isEmpty()) {
                    setLaunchStatusText(msg, "RoomManager Connect MainUIFunction [launchProgress] Single");
                } else {
                    setLaunchStatusText(tr("启动中 %1%").arg(percent), "RoomManager Connect MainUIFunction [launchProgress] Single");
                }
            }, Qt::QueuedConnection);

    connect(&MainUIFunction::instance(), &MainUIFunction::gameLaunchedSuccessfully,
            this, [this](MainUIFunction::LaunchSource source) {
                if (source != MainUIFunction::Room || !isInRoom()) return;
                setLaunchProgress(1.0, "RoomManager Connect MainUIFunction [gameLaunchedSuccessfully] Single");
                setLaunchStatusText(tr("运行中"), "RoomManager Connect MainUIFunction [gameLaunchedSuccessfully] Single");
                setIsGameRunning(true, "RoomManager Connect MainUIFunction [gameLaunchedSuccessfully] Single");
            }, Qt::QueuedConnection);

    connect(&MainUIFunction::instance(), &MainUIFunction::gameStateChanged,
            this, [this](bool running, int) {
                const bool wasRunning = m_isGameRunning;
                const bool wasLaunching = isLaunching();
                const bool wasInGame = isInGame();
                setIsGameRunning(running, "MainUIFunction::gameStateChanged");

                if (running) {
                    return;
                }

                // 运行->退出边沿，或启动中进程已消失但尚未置 isGameRunning：都要处理。
                // 纯空闲的持续 false 上报（从未启动）不能触发退房，以免关掉创建游戏模态框。
                if (!wasRunning && !wasLaunching && !wasInGame) {
                    return;
                }

                DebugHelper::recordTreeLog(
                    "game_process",
                    "💀 [进程监控] 检测到 War3 进程已退出 (任务管理器结束 / Alt+F4 / 崩溃)",
                    0,
                    true);
                handleWar3ProcessExited(QStringLiteral("MainUIFunction::gameStateChanged"));
            });

    connect(&ClientManager::instance(), &ClientManager::isConnectedChanged,
            this, [this](bool connected) {
                if (connected) {
                    endWar3Exit("ClientManager battle.net reconnected");
                }
            });

    // 6. 网络核心事件信号联动
    connect(&NetworkManager::instance(), &NetworkManager::networkConnectionStateChanged,
            this, [this](bool isConnected) {
                setIsNetworkConnected(isConnected, "RoomManager Connect NetworkManager [networkConnectionStateChanged] Single");
            }, Qt::QueuedConnection);

    connect(&NetworkManager::instance(), &NetworkManager::networkDisconnected,
            this, &RoomManager::onNetworkDisconnected, Qt::QueuedConnection);

    connect(&NetworkManager::instance(), &NetworkManager::roomReadyStatesReceived,
            this, &RoomManager::onRoomReadyStatesReceived, Qt::QueuedConnection);

    connect(&NetworkManager::instance(), &NetworkManager::gamePingsReceived,
            this, &RoomManager::onGamePingsReceived, Qt::QueuedConnection);

    connect(&NetworkManager::instance(), &NetworkManager::hostCommandReceived,
            this, &RoomManager::onHostCommandReceived, Qt::QueuedConnection);

    connect(&NetworkManager::instance(), &NetworkManager::unhostResponseReceived,
            this, &RoomManager::onUnhostResponseReceived, Qt::QueuedConnection);

    connect(&NetworkManager::instance(), &NetworkManager::botChanged,
            this, &RoomManager::onBotChanged, Qt::QueuedConnection);

    connect(&NetworkManager::instance(), &NetworkManager::roomServerSwitchCompleted,
            this, &RoomManager::roomServerSwitchCompleted, Qt::QueuedConnection);

    connect(&NetworkManager::instance(), &NetworkManager::registrationStatus,
            this, &RoomManager::registrationStatusChanged, Qt::QueuedConnection);

    connect(&NetworkManager::instance(), &NetworkManager::matchStatus, this,
            [this](int elapsedSec, int searchRadius, int score) {
                emit matchStatus(elapsedSec, searchRadius, score);
            }, Qt::QueuedConnection);
    connect(&NetworkManager::instance(), &NetworkManager::matchFound, this,
            [this](int matchId, const QString &mode, const QString &playerNames, int acceptSeconds) {
                emit matchFound(matchId, mode, playerNames, acceptSeconds);
            }, Qt::QueuedConnection);
    connect(&NetworkManager::instance(), &NetworkManager::matchAssigned, this,
            [this](const QString &roomName, const QString &password, const QString &hostAddress, int hostPort, const QString &mode) {
                emit matchAssigned(roomName, password, hostAddress, hostPort, mode);
            }, Qt::QueuedConnection);
    connect(&NetworkManager::instance(), &NetworkManager::matchCancelled, this,
            [this](int matchId, int reason) {
                emit matchCancelled(matchId, reason);
            }, Qt::QueuedConnection);
    connect(&NetworkManager::instance(), &NetworkManager::matchResultReceived, this,
            [this](int matchId, int winnerTeam, int durationSec, const QVariantList &players) {
                emit matchResultReceived(matchId, winnerTeam, durationSec, players);
            }, Qt::QueuedConnection);
    connect(&NetworkManager::instance(), &NetworkManager::errorReceived, this,
            [this](int code, const QString &msg) {
                emit serverErrorReceived(code, msg);
            }, Qt::QueuedConnection);

    connect(qApp, &QCoreApplication::aboutToQuit, this, &RoomManager::onAppQuitCleanup);

    setObjectName("RoomManager");
    ThreadManager::instance().registerInstance(this, "RoomManager");

    DebugHelper::recordTreeLog(logFile, "┌─ 🚀 RoomManager 全局实例初始化完成", 0);
    DebugHelper::recordTreeLog(logFile, "├─ 🔌 创建虚拟 TCP Socket 与地图/防抖定时器", 1);
    DebugHelper::recordTreeLog(logFile, "└─ ✅ 核心信号链路全量组装就绪，已注册至 ThreadManager", 0, true);
}

RoomManager::~RoomManager() {
    cleanup(true);
}

bool RoomManager::handleWar3ProcessExited(const QString &source)
{
    if (QThread::currentThread() != this->thread()) {
        bool leftRoom = false;
        QMetaObject::invokeMethod(
            this,
            "handleWar3ProcessExited",
            Qt::BlockingQueuedConnection,
            Q_RETURN_ARG(bool, leftRoom),
            Q_ARG(QString, source));
        return leftRoom;
    }

    const bool wasLaunching = isLaunching();
    const bool wasInGame = isInGame();
    const bool wasInRoom = isInRoom();
    const bool launchProtecting = NetworkManager::instance().isLaunchProtecting();

    setIsGameRunning(false, source);

    if (!wasInRoom && !wasLaunching && !wasInGame) {
        return false;
    }

    // 启动阶段：仍在房间、尚未进入对局，且本地启动中或服务端 120s 启动保护未结束。
    // 任务管理器杀掉残留 war3 后留在房间，允许再次点「重新启动」。
    const bool inLaunchPhase = wasInRoom && !wasInGame && (wasLaunching || launchProtecting);
    if (inLaunchPhase) {
        DebugHelper::recordTreeLog(
            "game_process",
            QString("🔄 [War3Exit] 启动阶段进程退出，保留房间并允许重新启动 | 来源: %1 | launching=%2 | protecting=%3")
                .arg(source,
                     wasLaunching ? QStringLiteral("yes") : QStringLiteral("no"),
                     launchProtecting ? QStringLiteral("yes") : QStringLiteral("no")),
            0,
            true);

        transition(RoomPhase::InRoom, source);
        setIsLaunchFailed(true, source);
        setLaunchProgress(0.0, source);
        setLaunchStatusText(tr("重新启动"), source);
        GameManager::instance().cleanup();
        return false;
    }

    DebugHelper::recordTreeLog(
        "game_process",
        QString("🚪 [War3Exit] 非启动阶段进程退出，退房并清理 | 来源: %1 | inGame=%2 | protecting=%3")
            .arg(source,
                 wasInGame ? QStringLiteral("yes") : QStringLiteral("no"),
                 launchProtecting ? QStringLiteral("yes") : QStringLiteral("no")),
        0,
        true);

    beginWar3Exit(source);

    if (wasInGame || wasLaunching || wasInRoom) {
        const QString exitRoomName = m_roomName;
        QMetaObject::invokeMethod(&ClientManager::instance(), [exitRoomName]() {
            ClientManager::instance().removeRoomFromList(exitRoomName);
        }, Qt::QueuedConnection);

        NetworkManager::instance().handleChatCommand(
            "/leave",
            m_userName,
            "War3 Process Exited Automatically",
            Flag_War3ProcessExit);
    }

    cleanup(true);
    GameManager::instance().cleanup();
    NetworkManager::instance().resetLaunchProtection();
    return true;
}

void RoomManager::beginWar3Exit(const QString &source)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, source]() {
            beginWar3Exit(source);
        }, Qt::QueuedConnection);
        return;
    }

    if (!m_isWar3Exiting) {
        m_isWar3Exiting = true;
        DebugHelper::recordTreeLog(
            "game_process",
            QString("🚩 [War3Exit] 进入退出流程，保留创建游戏模态框 | 来源: %1 | 创建视图: %2")
                .arg(source, isCreating() ? "打开" : "关闭"),
            0,
            true);
        emit isWar3ExitingChanged(true);
    }

    // 战网连接还在时不会走重登，等本轮清理和直接连接的 UI 槽执行完再撤旗。
    // 连接已经断开时，旗标保持到 ClientManager 重登成功。
    if (ClientManager::instance().isConnected()) {
        QTimer::singleShot(0, this, [this]() {
            if (m_isWar3Exiting && ClientManager::instance().isConnected()) {
                endWar3Exit("battle.net already connected");
            }
        });
    }
}

void RoomManager::endWar3Exit(const QString &source)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, source]() {
            endWar3Exit(source);
        }, Qt::QueuedConnection);
        return;
    }

    if (!m_isWar3Exiting) {
        return;
    }

    m_isWar3Exiting = false;
    DebugHelper::recordTreeLog(
        "game_process",
        QString("🏁 [War3Exit] 退出流程结束，创建视图维持现状 | 来源: %1 | 创建视图: %2")
            .arg(source, isCreating() ? "打开" : "关闭"),
        0,
        true);
    emit isWar3ExitingChanged(false);
}

void RoomManager::cleanup(bool force)
{
    // 1. 线程安全优先保障：无论是否 force，跨线程调用统一排队至主线程执行
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, force]() {
            cleanup(force);
        }, Qt::QueuedConnection);
        return;
    }

    // 2. 状态保护拦截：只有非强制模式 (force == false) 才受启动/对局保护
    if (!force && (isLaunching() || isReplacingSlot() || m_launchState.hasGameConnection() || isInGame())) {
        qDebug() << "🛡 [C++保护] 正在启动或游戏中 (Launching/GameConn/InGame)，拦截常规清理！";
        return;
    }

    // 打印清理日志，记录是否为强制清理
    const QString logTag = "room_manager";
    DebugHelper::recordTreeLog(logTag, QString("🧹 [RoomManager::cleanup] 执行房间清理 (模式: %1)")
                                           .arg(force ? "💥 强制重置 (Force)" : "常规清理"), 0, false);
    DebugHelper::recordTreeLog(logTag, QString("├─ 🚀 清理前启动状态: %1").arg(isLaunching() ? "启动中" : "未启动"), 1);
    DebugHelper::recordTreeLog(logTag, QString("├─ ⚔ 清理前游戏状态: %1").arg(isInGame() ? "游戏中" : "不在游戏"), 1);
    DebugHelper::recordTreeLog(logTag, QString("└─ 🏠 清理前房间状态: %1").arg(isInRoom() ? "在房间" : "不在房间"), 1, true);

    // IpcManager::instance().updateGamePingHud(0, false);

    // 3. 强制重置状态机
    const bool wasReplacing = m_launchState.isReplacingSlot();
    m_launchState.reset();

    QString roomToClear = m_roomName.trimmed();
    if (roomToClear.isEmpty()) {
        roomToClear = m_lastRoomName.trimmed();
    }

    // 4. 停止网络连接与定时器
    if (m_vSocket) {
        const QSignalBlocker blocker(m_vSocket);
        m_vSocket->abort();
    }
    if (m_mapCheckTimer) {
        m_mapCheckTimer->stop();
    }

    // 退出 / 战网重登期间，创建游戏模态框和已填写的房间草稿保持打开。
    const bool preserveCreateDialog = m_isWar3Exiting && isCreating();
    const QString preservedSendName = m_sendName;
    const QString preservedSendPassword = m_sendPassword;
    const QString preservedSelectedMap = m_selectedMap;
    const QString preservedSelectedMode = m_selectedMode;
    const QString preservedSelectedServer = m_selectedServer;
    const bool preservedHasMap = m_hasMap;
    if (preserveCreateDialog) {
        DebugHelper::recordTreeLog(logTag, "🛡 [War3Exit] 创建游戏模态框保持打开，跳过 isCreating 复位", 1, true);
    }

    // 5. 核心状态全部归零
    m_isScorePopupVisible = false;
    m_isChatPopupVisible  = false;
    m_isCreateProcessing  = false;
    m_isVersionSwitching  = false;
    m_isEditingSettings   = false;
    m_isLaunchFailed      = false;
    m_isGameRunning       = false;
    m_isMapMissing        = false;
    m_isOnHost            = false;
    m_hasMap              = false;
    m_joinSource          = Unknown;
    m_serverMapCrc        = 0;
    m_myPid               = 0;
    m_launchProgress      = 0.0;
    m_launchStatusText    = tr("开始游戏");

    for (int i = 1; i < MAX_SLOT; ++i) {
        PingHelper::instance().removeGamePing(i);
    }

    if (preserveCreateDialog) {
        m_sendName = preservedSendName;
        m_selectedMap = preservedSelectedMap;
        m_hasMap = preservedHasMap;
    }

    // 6. 清除房间标识信息与槽位（短时持 m_stateLock 写锁，不与 m_playerNamesMutex 嵌套，不持锁发信号）
    {
        QWriteLocker locker(&m_stateLock);
        if (m_currentRoomId != 0) {
            retireRoomIdLocked(m_currentRoomId);
        }
        m_currentRoomId = 0;
        m_runtimeMode.clear();
        if (preserveCreateDialog) {
            m_sendPassword = preservedSendPassword;
            m_selectedMode = preservedSelectedMode;
            m_selectedServer = preservedSelectedServer;
        }
        m_roomName.clear();
        m_hostName.clear();
        m_roomActiveSince = QDateTime();
        m_userName.clear();
        m_gameSlots.clear();
    }
    m_mapName.clear();

    // 7. 清除物理连接参数
    m_currentHost.clear();
    m_currentPort = 0;
    m_pendingHost.clear();
    m_pendingPort = 0;

    // 8. 清空其余数据容器
    {
        QMutexLocker locker(&m_playerNamesMutex);
        m_playerNames.clear();
    }
    m_gamePings.clear();
    m_playerReadyStates.clear();
    m_statsCache.clear();

    // 9. 阶段 3：经由唯一入口 transition() 复位相位并发射所有派生 phase 信号
    transition(preserveCreateDialog ? RoomPhase::Creating : RoomPhase::Lobby, QStringLiteral("cleanup"));

    // 10. 发射其余非相位属性复位信号，驱动 UI 彻底回到大厅
    emit isScorePopupVisibleChanged(m_isScorePopupVisible);
    emit isChatPopupVisibleChanged(m_isChatPopupVisible);
    emit isCreateProcessingChanged(m_isCreateProcessing);
    emit isVersionSwitchingChanged(m_isVersionSwitching);
    emit isEditingSettingsChanged(m_isEditingSettings);
    emit launchStatusTextChanged(m_launchStatusText);
    emit launchProgressChanged(m_launchProgress);
    emit isMapMissingChanged(m_isMapMissing);
    emit joinSourceChanged(m_joinSource);
    emit isOnHostChanged(m_isOnHost);
    emit runtimeModeChanged(m_runtimeMode);
    emit effectiveModeChanged(effectiveMode());
    // N-4：主动通知 NetworkManager 清理已离开房间的 m_roomGameStates 缓存（含 m_lastRoomName 别名），
    // 不再依赖可能被退役 roomId 过滤的离房回执
    emit clearGameState(roomToClear);
    const QString lastRoomToClear = m_lastRoomName.trimmed();
    if (!lastRoomToClear.isEmpty() && lastRoomToClear.compare(roomToClear, Qt::CaseInsensitive) != 0) {
        emit clearGameState(lastRoomToClear);
    }
    emit isLaunchFailedChanged(false);
    if (wasReplacing) {
        emit isReplacingSlotChanged(false);
    }
    emit hasMapChanged(m_hasMap);
    emit serverMapCrcChanged();
    emit roomNameChanged("");
    emit hostNameChanged("");
    emit portChanged(0);
    emit slotUpdated();

    DebugHelper::recordTreeLog(logTag, "✅ [RoomManager] 清理完毕，已发送全部复位信号回到大厅", 0, true);
}

void RoomManager::onMapCheckTimeout()
{
    const QString logFile = "map_check";

    // 正在启动中或游戏中，必须停止任何地图轮询校验
    if (!isInRoom() || m_isVerifyingMap || isLaunching() || isInGame()) {
        return;
    }

    QString targetMap = m_selectedMap.trimmed();
    if (targetMap.isEmpty()) {
        targetMap = m_mapName.trimmed();
    }
    if (targetMap.isEmpty()) {
        return;
    }

    QString fullMapPath = MapManager::instance().getMapPath(targetMap);

    if (fullMapPath.isEmpty()) {
        QString pureFileName = QFileInfo(targetMap).fileName();
        if (pureFileName != targetMap) {
            fullMapPath = MapManager::instance().getMapPath(pureFileName);
        }
    }

    bool exists = !fullMapPath.isEmpty();

    // 1. 地图物理缺失分支
    if (!exists) {
        if (m_hasMap) {
            DebugHelper::recordTreeLog(logFile, QString("🚨 [状态切换] 地图物理丢失 (目标: \"%1\")，触发 mapVerifyFailed 告警")
                                                   .arg(targetMap), 0, true);

            emit mapVerifyFailed(tr("本地地图文件缺失或损坏，请重新下载。"), ERR_MAP_NOT_SUPPORTED);
            setIsMapMissing(true, "On Map Check Timeout Has Map");
            setHasMap(false, "On Map Check Timeout");
        } else {
            if (!m_isMapMissing) {
                setIsMapMissing(true, "On Map Check Timeout Map Missing");
            }
        }
    }
    // 2. 地图物理就绪分支
    else {
        if (m_isMapMissing || !m_hasMap) {
            DebugHelper::recordTreeLog(logFile, QString("🎉 [状态切换] 地图已物理就绪 -> \"%1\"，触发 verifyMapCrc 校验流程")
                                                   .arg(fullMapPath), 0, true);

            if (m_selectedMap.isEmpty()) {
                m_selectedMap = QFileInfo(fullMapPath).fileName();
            }

            verifyMapCrc(m_serverMapCrc);
        }
    }
}

void RoomManager::onAppQuitCleanup()
{
    const QString logFile = "room_manager";

    if (isInRoom() && m_isOnHost) {
        DebugHelper::recordTreeLog(logFile, "┌─ 👋 [ExitHandler] 应用程序准备退出，检测到房主身份，尝试解散残留房间", 0);
        DebugHelper::recordTreeLog(logFile, QString("├─ 👤 房主账号: %1 | 动作: 发起 /unhost 房间解散指令").arg(m_userName), 1);

        // 来源：程序退出时清理房主残留房间
        NetworkManager::instance().handleChatCommand(
            "/unhost",
            m_userName,
            "Application Quit Cleanup As Host"
            );

        if (m_vSocket && m_vSocket->state() == QAbstractSocket::ConnectedState) {
            // 1. 等待未发送的数据写出
            bool written = m_vSocket->bytesToWrite() > 0 ? m_vSocket->waitForBytesWritten(200) : true;

            // 2. 发起断开请求
            m_vSocket->disconnectFromHost();

            // 3. 安全检测断开状态：如果已经是不连接状态，直接视为断开成功；否则才进行等待
            bool disconnected = false;
            if (m_vSocket->state() == QAbstractSocket::UnconnectedState) {
                disconnected = true; // 已经瞬间完成断开
            } else {
                disconnected = m_vSocket->waitForDisconnected(200);
            }

            DebugHelper::recordTreeLog(logFile, QString("└─ 🔌 虚拟套接字注销: 缓冲刷新=[%1] | 断开状态=[%2]")
                                                    .arg(written ? "成功" : "超时", disconnected ? "正常断开" : "强制关闭"), 0, true);
        } else {
            DebugHelper::recordTreeLog(logFile, "└─ ℹ 虚拟套接字处于非连接态，跳过物理注销", 0, true);
        }
    }
}

void RoomManager::requestPreJoin(const QString &host, quint16 port, const QString &userName, const QString &hostName, const QString &roomName, const QString &passWord)
{
    const QString logFile = "request_join";

    if (isLaunching() || isInGame()) {
        DebugHelper::recordTreeLog(logFile, "🛡 [拦截] 当前正在启动或游戏中，忽略进房请求", 0, true);
        return;
    }

    const QString sanitizedPass = QString(passWord).remove(QLatin1Char('|'));
    setSendPassword(sanitizedPass, "Request Pre Join");

    DebugHelper::recordTreeLog(logFile, QString("┌─ 🔌 [RoomManager] 步骤1: 预加入身份申报 (requestPreJoin) | 玩家: %1 | 房间: %2")
                                            .arg(userName, roomName), 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📍 待连接端点: %1:%2 | 房主: %3 | 密码: %4")
                                            .arg(host).arg(port)
                                            .arg(hostName.isEmpty() ? "空" : hostName,
                                                 sanitizedPass.isEmpty() ? "无" : "有"), 1);

    // 1. 暂存参数
    m_pendingPort = port;
    m_pendingHost = host.trimmed();

    // 2. 清理 UI 状态
    if (m_vSocket->state() != QAbstractSocket::UnconnectedState) {
        m_vSocket->abort();
    }
    {
        QWriteLocker locker(&m_stateLock);
        m_gameSlots.clear();
    }
    // R-4：房主自进刚刚建好的房间时保留已由 ENTER_ROOM / MSG_HOST_CREATED_GAME 置位的 roomId；
    // 否则仅清 0、不退役（离房时 cleanup 已退役过），避免 70ms 窗口内误丢目标房间的下行消息
    const bool isHostSelfPreJoin =
        (currentRoomId() != 0 &&
         hostName.compare(userName, Qt::CaseInsensitive) == 0 &&
         (isCreating() || m_isCreateProcessing));
    if (!isHostSelfPreJoin && currentRoomId() != 0) {
        setCurrentRoomId(0, QStringLiteral("RequestPreJoin"), false);
    }
    {
        QMutexLocker locker(&m_playerNamesMutex);
        m_playerNames.clear();
    }
    m_isOnHost = false;
    transition(RoomPhase::Joining, QStringLiteral("Request Pre Join"));

    emit isOnHostChanged(m_isOnHost);
    emit statusChanged(tr("正在向服务器申报身份信息..."));

    // 3. 同步界面上的房间基本信息
    setUserName(userName, "Request Pre Join");
    setHostName(hostName, "Request Pre Join");
    setRoomName(roomName, "Request Pre Join");
    if (m_currentPort != port) { m_currentPort = port; emit portChanged(port); }
    if (m_currentHost != host) { m_currentHost = host.section(QChar('\0'), 0, 0).trimmed(); emit hostChanged(host); }

    // 4. 发送 IPC 消息给 DLL
    if (GameMonitor::instance().checkGameStatus()) {
        QByteArray roomNameBytes = roomName.toUtf8();
        IpcManager::instance().sendIpcBufferMessage(
            MSG_TYPE_CMD_ENTER_ROOM,
            roomNameBytes.constData(),
            roomNameBytes.size()
            );
        DebugHelper::recordTreeLog(logFile, "├─ 🔗 魔兽争霸3已在运行，已发送立即进房 IPC 指令 (Alt+G)", 1);
    } else {
        DebugHelper::recordTreeLog(logFile, "├─ ℹ 魔兽争霸3未运行，跳过立即进房 IPC 指令，等待启动后由 DLL 自动处理", 1);
    }

    // 5. 发送申报指令
    DebugHelper::recordTreeLog(logFile, "└─ 🚀 正在调用 NetworkManager::sendPreJoinRoom 下发申报报文", 0, true);
    NetworkManager::instance().sendPreJoinRoom(userName, roomName, hostName, "", m_joinSource, "RoomManager::requestPreJoin", sanitizedPass);
}

void RoomManager::requestJoin()
{
    const QString logFile = "request_join";
    DebugHelper::recordTreeLog(logFile, "┌─ 🚪 [RoomManager] 开始执行物理进房逻辑 (requestJoin)", 0);

    // 1. 来源判定拦截
    if (m_joinSource == Unknown) {
        DebugHelper::recordTreeLog(logFile, "└─ ❌ 拒绝加入: 来源未知 (Unknown，通常意味着加入前未正确设置 m_joinSource)", 0, true);
        return;
    }

    // 魔兽争霸3游戏内部点击进入判定
    if (m_joinSource == War3Client) {
        DebugHelper::recordTreeLog(logFile, "├─ ⏭ 检测到来源为 War3Client (魔兽争霸3游戏内部点击进入)", 1);
        DebugHelper::recordTreeLog(logFile, "└─ 🛑 Launcher 决定不发起物理 TCP 连接，由魔兽引擎自身完成建连", 0, true);

        m_pendingHost.clear();
        m_pendingPort = 0;

        emit statusChanged(tr("已从游戏内进入房间"));
        return;
    }

    // 2. 指针与基础数据有效性校验
    if (!m_vSocket) {
        DebugHelper::recordTreeLog(logFile, "└─ ❌ 致命错误: m_vSocket 未初始化，无法发起连接", 0, true);
        return;
    }

    if (m_pendingHost.isEmpty() || m_pendingPort == 0) {
        DebugHelper::recordTreeLog(logFile, "└─ ❌ 连接失败: 申报确认虽到，但暂存的连接目标 (Host/Port) 为空", 0, true);
        return;
    }

    // 3. 执行 Launcher 的主动加入逻辑
    if (m_vSocket->state() != QAbstractSocket::UnconnectedState) {
        DebugHelper::recordTreeLog(logFile, QString("├─ 🔄 套接字当前处于连接状态 (%1)，正在 abort 重置...").arg(m_vSocket->state()), 1);
        m_vSocket->abort();
    }

    QString sourceStr = (m_joinSource == JoinSource::Launcher) ? "平台客户端" : "魔兽争霸客户端";

    DebugHelper::recordTreeLog(logFile, "├─ 🚀 身份申报已通过校验，发起物理 TCP 连接", 1);
    DebugHelper::recordTreeLog(logFile, QString("│  ├─ 目标地址: %1:%2").arg(m_pendingHost).arg(m_pendingPort), 2);
    DebugHelper::recordTreeLog(logFile, QString("│  ├─ 加入来源: %1").arg(sourceStr), 2);
    DebugHelper::recordTreeLog(logFile, QString("│  └─ 玩家名称: %1").arg(m_userName), 2);

    emit statusChanged(tr("身份验证成功，正在进入房间..."));

    // 发起连接
    m_vSocket->setProxy(QNetworkProxy::NoProxy);
    m_vSocket->connectToHost(m_pendingHost, m_pendingPort);
    DebugHelper::recordTreeLog(logFile, "└─ ✅ 物理连接指令已发出 (connectToHost)，清理暂存数据", 0, true);

    // 4. 清理暂存数据，防止重复触发
    m_pendingHost.clear();
    m_pendingPort = 0;
}

void RoomManager::requestLeave()
{
    const QString logFile = "room_manager";

    if (isLaunching()) {
        DebugHelper::recordTreeLog(logFile, "🛡 [RoomManager] 启动保护拦截: 当前正在拉起/加载游戏，禁止执行 requestLeave", 0, true);
        return;
    }

    m_lastLeftRoomName = m_roomName;
    m_lastLeaveTime = QDateTime::currentMSecsSinceEpoch();

    DebugHelper::recordTreeLog(logFile, QString("🚪 [RoomManager] 执行离开房间清理流程 (原房间: \"%1\")，触发 cleanup()")
                                            .arg(m_roomName.isEmpty() ? "(无)" : m_roomName), 0, true);

    cleanup();
}

void RoomManager::requestSwapToSlot(int targetSlotIndex)
{
    const QString logFile = "room_manager";

    if (isLaunching() || isInGame()) {
        DebugHelper::recordTreeLog(logFile, "🛡 [RoomManager] 启动/对局中禁止换位操作", 0, true);
        return;
    }

    // 1. 基础合法性校验
    int targetIdx = targetSlotIndex - 1;
    if (targetIdx < 0 || targetIdx >= m_gameSlots.size()) {
        DebugHelper::recordTreeLog(logFile, QString("❌ [Swap失败] 目标槽位索引越界: %1 (有效范围: 1 ~ %2)")
                                                .arg(targetSlotIndex).arg(m_gameSlots.size()), 0, true);
        return;
    }

    // 2. 寻找当前的槽位
    int myCurrentSlotIdx = -1;
    for (int i = 0; i < m_gameSlots.size(); ++i) {
        if (m_gameSlots[i].pid == m_myPid && m_myPid != 0) {
            myCurrentSlotIdx = i;
            break;
        }
    }

    if (myCurrentSlotIdx == -1) {
        DebugHelper::recordTreeLog(logFile, QString("❌ [Swap失败] 无法切换槽位: 列表中未找到本地玩家 PID (%1)").arg(m_myPid), 0, true);
        return;
    }

    // 点击自身当前所在槽位，直接跳过
    if (myCurrentSlotIdx == targetIdx) {
        return;
    }

    // 3. 获取目标槽位的状态 (0=Open, 1=Closed, 2=Occupied)
    bool isTargetOccupied = (m_gameSlots[targetIdx].slotStatus == 2);
    QString targetName = getPlayerName(m_gameSlots[targetIdx].pid);

    DebugHelper::recordTreeLog(logFile, QString("┌─ 🔄 [Swap请求] 玩家发起槽位切换请求 | 操作者: %1").arg(m_userName), 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📍 路径: 槽位 %1 ➔ 目标槽位 %2 (状态: %3)")
                                            .arg(myCurrentSlotIdx + 1).arg(targetSlotIndex)
                                            .arg(isTargetOccupied ? QString("被占用 [%1]").arg(targetName) : "空闲 (Open)"), 1);

    // 4. 权限校验并下发指令
    if (m_isOnHost) {
        DebugHelper::recordTreeLog(logFile, "├─ 👑 权限校验: 房主操作，允许强制对调/换位", 1);
        DebugHelper::recordTreeLog(logFile, QString("└─ 🚀 权限通过，下发指令: /swap %1 %2")
                                                .arg(myCurrentSlotIdx + 1).arg(targetSlotIndex), 0, true);

        QString command = QString("/swap %1 %2").arg(myCurrentSlotIdx + 1).arg(targetSlotIndex);

        // 来源：房主通过权限校验后下发换位
        NetworkManager::instance().handleChatCommand(
            command,
            m_userName,
            "Host Enforced Slot Swap After Auth"
            );
    } else {
        if (isTargetOccupied) {
            DebugHelper::recordTreeLog(logFile, "├─ ❌ 权限拒绝: 普通成员不能换到已被占用的槽位", 1);
            DebugHelper::recordTreeLog(logFile, "└─ 🛑 拦截请求并向用户提示: 权限不足", 0, true);

            emit statusChanged(tr("权限不足：只有房主可以交换有人的槽位"));
        } else {
            DebugHelper::recordTreeLog(logFile, "├─ 👤 权限校验: 普通成员操作，目标为空位，允许移动", 1);
            DebugHelper::recordTreeLog(logFile, QString("└─ 🚀 权限通过，下发指令: /swap %1 %2")
                                                    .arg(myCurrentSlotIdx + 1).arg(targetSlotIndex), 0, true);

            QString command = QString("/swap %1 %2").arg(myCurrentSlotIdx + 1).arg(targetSlotIndex);

            // 来源：普通玩家权限校验通过后移至空位
            NetworkManager::instance().handleChatCommand(
                command,
                m_userName,
                "Player Move To Empty Slot After Auth"
                );
        }
    }
}

bool RoomManager::isRoomInCooldown(const QString &roomName)
{
    if (roomName.isEmpty() || roomName != m_lastLeftRoomName) return false;

    qint64 now = QDateTime::currentMSecsSinceEpoch();
    return (now - m_lastLeaveTime < 500);
}

bool RoomManager::isPlayerInRoom(const QString &playerName) const
{
    for (const QString &name : m_playerNames) {
        if (name.compare(playerName, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

void RoomManager::onConnected()
{
    const QString logFile = "request_join";

    // 1. 树状根节点展开
    DebugHelper::recordTreeLog(logFile, "┌─ ✅ [虚拟套接字] 物理 TCP 链路握手成功 (m_vSocket onConnected)", 0);

    // 2. 边界检查
    if (m_userName.isEmpty()) {
        DebugHelper::recordTreeLog(logFile, "└─ ❌ 加入房间失败: 本地用户名为空，无法构造并下发 W3GS_REQJOIN (0x1E)", 0, true);
        return;
    }

    // 3. 记录请求参数并下发入房报文
    DebugHelper::recordTreeLog(logFile, QString("├─ 👤 入房玩家身份: %1").arg(m_userName), 1);
    DebugHelper::recordTreeLog(logFile, "└─ 📤 下发入房申请报文: W3GS_REQJOIN (0x1E)", 0, true);

    sendW3GSPacket(W3GS_REQJOIN, createJoinPayload(m_userName));
}

void RoomManager::onReadyRead()
{
    while (m_vSocket->bytesAvailable() >= 4) {
        QByteArray header = m_vSocket->peek(4);
        if (static_cast<quint8>(header.at(0)) != 0xF7) {
            m_vSocket->read(1);
            continue;
        }

        quint16 len = static_cast<quint8>(header.at(2)) | (static_cast<quint8>(header.at(3)) << 8);
        // 长度 < 4 的包头非法：不丢字节会死循环、读 packet.at(1) 越界；丢 1 字节重新找同步头
        if (len < 4) {
            m_vSocket->read(1);
            continue;
        }
        if (m_vSocket->bytesAvailable() < len) break;

        QByteArray packet = m_vSocket->read(len);

        W3GSPacketID id = static_cast<W3GSPacketID>(static_cast<quint8>(packet.at(1)));
        QByteArray payload = packet.mid(4);

        processW3GSPacket(id, payload);
    }
}

void RoomManager::processW3GSPacket(W3GSPacketID id, const QByteArray &payload)
{
    switch (id) {
    case W3GS_SLOTINFOJOIN: {
        handleSlotInfoJoin(payload);
        break;
    }

    case W3GS_SLOTINFO:
        handlePlayerSlotInfo(payload);
        break;

    case W3GS_PLAYERINFO:
        parsePlayerInfo(payload);
        break;

    case W3GS_PLAYERLEFT:
        handlePlayerLeft(payload);
        break;

    case W3GS_REJECTJOIN:
        setIsInRoom(false, "W3GS Reject Join");
        setIsJoining(false, "W3GS Reject Join");
        emit roomJoined(false, tr("加入被拒绝：房间已满或已开始"));
        break;

    case W3GS_PING_FROM_HOST: {
        if (payload.size() >= 4) {
            sendW3GSPacket(W3GS_PONG_TO_HOST, payload);
        } else {
            sendW3GSPacket(W3GS_PONG_TO_HOST, QByteArray::fromHex("00000000"));
        }
        break;
    }

    case W3GS_MAPCHECK:
        handleMapCheck(payload);
        break;

    default:
        break;
    }
}

void RoomManager::processForwardedW3GSPacket(W3GSPacketID id, const QByteArray &payload)
{
    const QString logFile = "network_sync";

    // --- A. 状态自动修正 ---
    if (!isInRoom() && (id == W3GS_SLOTINFOJOIN)) {
        DebugHelper::recordTreeLog(logFile, "🛡 [状态自动修正] 捕获魔兽争霸3游戏内进房报文 (W3GS_SLOTINFOJOIN 0x04)，同步开启 Launcher 房间模式 (置为 War3Client 来源)", 0, true);
        setJoinSource(War3Client, "Process Forwarded W3GS Packet");
        transition(RoomPhase::InRoom, QStringLiteral("Process Forwarded W3GS Packet"));
    }

    // --- B. 路由分发 ---
    switch (id) {
    case W3GS_CHAT_FROM_HOST: {
        const RoomChatPacket chat = parseRoomChatPacket(payload);
        if (!chat.isValid) {
            break;
        }

        // 对局中由 TRANSLATE IPC 写入「发送者：正文」；此处只处理进局前房间聊天，避免重复
        if (isInGame() || m_isGameRunning) {
            break;
        }

        // 本人消息已在发送时记为「我：…」，避免主机回显重复
        if (m_myPid != 0 && chat.sender == m_myPid) {
            break;
        }

        QString name = getPlayerName(chat.sender);
        if (name.isEmpty())
            name = QStringLiteral("Player(%1)").arg(chat.sender);

        QMetaObject::invokeMethod(&ChatManager::instance(), "sendMessage", Qt::QueuedConnection,
                                  Q_ARG(QString, chat.text),
                                  Q_ARG(QString, name));
        break;
    }

    case W3GS_SLOTINFOJOIN: // 0x04: 刚进房时的完整槽位包
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到入房完整槽位包 (0x04)，调度进入 handleSlotInfoJoin", 0, true);
        handleSlotInfoJoin(payload);
        break;

    case W3GS_PLAYERINFO:   // 0x06: 玩家名字/信息同步
        parsePlayerInfo(payload);
        break;

    case W3GS_PLAYERLEFT:   // 0x07: 玩家退出/掉线
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到玩家离开通知 (0x07)，调度进入 handlePlayerLeft", 0, true);
        handlePlayerLeft(payload);
        break;

    case W3GS_PLAYERLOADED: // 0x08: 玩家加载完成通知
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到玩家地图加载完成信号 (0x08)，调度进入 handlePlayerLoaded", 0, true);
        handlePlayerLoaded(payload);
        break;

    case W3GS_SLOTINFO:     // 0x09: 房间槽位/准备状态变更
        handlePlayerSlotInfo(payload);
        break;

    case W3GS_COUNTDOWN_START: // 0x0A: 倒计时开始，游戏即将开始
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到倒计时开始信号 (0x0A)，调度进入 handleCountdownStart", 0, true);
        handleCountdownStart(payload);
        break;

    case W3GS_COUNTDOWN_END: // 0x0B: 倒计时结束，正式开始游戏
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到倒计时结束信号 (0x0B)，调度进入 handleCountdownEnd", 0, true);
        handleCountdownEnd(payload);
        break;

    case W3GS_INCOMING_ACTION: // 0x0C: 对局同步动作包
        handleIncomingAction(payload);
        break;

    case W3GS_MAPCHECK:     // 0x3D: 主机发起的地图文件校验
        DebugHelper::recordTreeLog(logFile, "└─ ⚙ [IPC转发同步] 收到房主地图校验报文 (0x3D)，调度进入 handleMapCheck", 0, true);
        handleMapCheck(payload);
        break;

    default:
        break;
    }
}

void RoomManager::handleSlotInfoJoin(const QByteArray &payload)
{
    PERF_FUNCTION();
    PERF_PARAMETER("payloadSizeBytes", QString::number(payload.size()));
    const QString logFile = "room_my_pid";

    // 1. 基础长度校验
    if (payload.size() < 17) {
        DebugHelper::recordTreeLog(logFile, QString("❌ [W3GS] 进房槽位包长度严重不足 (Size: %1 < 17 字节)，终止解析")
                                                .arg(payload.size()), 0, true);
        return;
    }

    setIsInRoom(true, "Handle Slot Info Join");
    setIsJoining(false, "Handle Slot Info Join");
    setIsCreating(false, "Handle Slot Info Join");

    m_myPid = static_cast<quint8>(payload.at(payload.size() - 17));
    if (IpcManager::instance().m_pSharedData) {
        IpcManager::instance().m_pSharedData->my_pid = m_myPid;
    }

    QString effectiveUserName = m_userName.trimmed();
    if (effectiveUserName.isEmpty()) {
        effectiveUserName = GlobalConfig::instance().userName().trimmed();
        setUserName(effectiveUserName, "Handle Slot Info Join");
    }

    {
        QMutexLocker locker(&m_playerNamesMutex);
        m_playerNames.insert(m_myPid, effectiveUserName);
    }

    // 2. 规范树状日志闭环
    DebugHelper::recordTreeLog(logFile, "┌─ 🆔 [进入房间确认] 捕获 W3GS_SLOTINFOJOIN (0x04) 报文", 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📦 报文原始大小: %1 字节").arg(payload.size()), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 👤 本机分配 PID: %1").arg(m_myPid), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 🏷 绑定有效用户名: %1").arg(effectiveUserName), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 👑 本地房主状态: %1").arg(m_isOnHost ? "是 (Host)" : "否 (Member)"), 1);
    DebugHelper::recordTreeLog(logFile, QString("└─ 🔗 状态已同步: my_pid 写入共享内存并广播 roomJoined 信号 (PID: %1, Name: %2)")
                                            .arg(m_myPid).arg(effectiveUserName), 0, true);

    IpcManager::instance().updatePidMapping(m_myPid, effectiveUserName);

    updateOnHostStatus();
    emit roomJoined(true, tr("成功进入房间"));
    emit systemMessageReceived(tr("已进入房间：%1").arg(m_roomName.isEmpty() ? tr("当前房间") : m_roomName));
}

void RoomManager::parsePlayerInfo(const QByteArray &payload)
{
    const QString logFile = "room_player";

    if (payload.size() < 6) {
        DebugHelper::recordTreeLog(logFile, QString("⚠ [W3GS] 玩家信息报文长度不足 (Size: %1 < 6 字节)，跳过解析")
                                                .arg(payload.size()), 0, true);
        return;
    }

    QDataStream in(payload);
    in.setByteOrder(QDataStream::LittleEndian);

    // 1. 读取 Internal ID (4字节)
    quint32 internalId;
    in >> internalId;

    // 2. 读取 PID (1字节)
    quint8 pid;
    in >> pid;

    // 3. 读取 Null-terminated 名字字符串
    QByteArray nameBytes;
    char c;
    while (!in.atEnd()) {
        in.readRawData(&c, 1);
        if (c == 0) break;
        nameBytes.append(c);
    }

    QString playerName = QString::fromUtf8(nameBytes);
    if (playerName.isEmpty()) {
        playerName = QString::fromLocal8Bit(nameBytes);
    }

    QString cleanName = playerName;

    // 清理魔兽 |c / |r 颜色代码
    cleanName = cleanName.section(QChar('\0'), 0, 0);
    static QRegularExpression colorRegex("\\|c[0-9a-fA-F]{8}|\\|r", QRegularExpression::CaseInsensitiveOption);
    cleanName.remove(colorRegex);

    // 4. 树状展开玩家报文详情
    DebugHelper::recordTreeLog(logFile, QString("┌─ 📥 [玩家信息] 捕获 W3GS_PLAYERINFO (0x06) | PID: %1").arg(pid), 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 🆔 内部编号 (InternalID): 0x%1 (%2)")
                                            .arg(internalId, 8, 16, QLatin1Char('0')).toUpper().arg(internalId), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📝 原始字节 (Hex): %1").arg(QString(nameBytes.toHex(' ').toUpper())), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ 🎨 原始文本: \"%1\"").arg(playerName), 1);
    DebugHelper::recordTreeLog(logFile, QString("├─ ✨ 纯净用户名: \"%1\"").arg(cleanName), 1);

    // 5. 颜色代码诊断子树 (level: 1 与 level: 2)
    bool hasColor = playerName.contains("|c", Qt::CaseInsensitive);
    bool hasReset = playerName.contains("|r", Qt::CaseInsensitive);

    if (hasColor || hasReset) {
        QString colorHex = "未知";
        int colorPos = playerName.indexOf("|c", 0, Qt::CaseInsensitive);
        if (colorPos != -1 && playerName.length() >= colorPos + 10) {
            colorHex = "#" + playerName.mid(colorPos + 4, 6).toUpper();
        }

        DebugHelper::recordTreeLog(logFile, "├─ 🎨 颜色代码诊断:", 1);
        DebugHelper::recordTreeLog(logFile, QString("│  ├─ 🌈 提取颜色 (RGB): %1").arg(colorHex), 2);
        DebugHelper::recordTreeLog(logFile, QString("│  └─ 格式规范: 起始代码=[%1] | 结束重置=[%2]")
                                                .arg(hasColor ? "✅ 存在 (|cff...)" : "❌ 缺失", hasReset ? "✅ 存在 (|r)" : "⚠ 缺失"), 2);
    } else {
        DebugHelper::recordTreeLog(logFile, "├─ ⚪ 颜色代码诊断: 无特殊颜色代码 (默认纯白)", 1);
    }

    DebugHelper::recordTreeLog(logFile, "└─ 🔗 已更新 m_playerNames 映射表并同步至共享内存", 0, true);

    // 6. 更新内存映射
    bool isNewPlayer = false;
    {
        QMutexLocker locker(&m_playerNamesMutex);
        isNewPlayer = !m_playerNames.contains(pid);
        m_playerNames.insert(pid, cleanName);
    }
    IpcManager::instance().updatePidMapping(pid, cleanName);
    if (isInRoom() && isNewPlayer && pid != m_myPid && pid != 2 && !cleanName.isEmpty()) {
        emit systemMessageReceived(tr("玩家 [%1] 加入了房间").arg(cleanName));
    }
}

void RoomManager::handlePlayerLeft(const QByteArray &payload)
{
    const QString logFile = "room_player";

    if (payload.size() < 1) {
        DebugHelper::recordTreeLog(logFile, "⚠ [W3GS] 玩家离开报文长度异常 (< 1 字节)，跳过解析", 0, true);
        return;
    }

    quint8 pid = static_cast<quint8>(payload[0]);
    QString playerName = getPlayerName(pid);

    DebugHelper::recordTreeLog(logFile, QString("🚪 [W3GS_PLAYERLEFT 0x07] 玩家离开房间 | PID: %1 | 玩家名: %2")
                                            .arg(pid).arg(playerName.isEmpty() ? "(未记录)" : playerName), 0, true);

    // 1. 移除名字映射
    {
        QMutexLocker locker(&m_playerNamesMutex);
        m_playerNames.remove(pid);
    }
    IpcManager::instance().updatePidMapping(pid, "");
    // 彻底移除准备状态缓存
    m_playerReadyStates.remove(QString::number(pid));
    // 彻底移除该玩家的延迟缓存
    m_gamePings.remove(QString::number(pid));
    PingHelper::instance().removeGamePing(pid);
    // if (pid == m_myPid) {
    //     IpcManager::instance().updateGamePingHud(0, false);
    // }
    if (pid == m_myPid) {
        IpcManager::instance().updateGamePingHud(0, true);
    }

    if (!playerName.isEmpty()) {
        m_playerReadyStates.remove(playerName);
        if (pid != 2) {
            emit systemMessageReceived(tr("玩家 [%1] 离开了房间").arg(playerName));
        }
    }

    // 2. 刷新槽位 UI
    emit slotUpdated();
}

void RoomManager::handlePlayerLoaded(const QByteArray &payload)
{
    if (payload.size() < 1) return;

    const QString logFile = "room_player";
    quint8 pid = static_cast<quint8>(payload[0]);
    QString name = getPlayerName(pid);

    DebugHelper::recordTreeLog(logFile, QString("🏁 [W3GS_PLAYERLOADED 0x08] 玩家地图加载完成 | PID: %1 | 玩家名: %2")
                                            .arg(pid).arg(name.isEmpty() ? "(未知)" : name), 0, true);
}

void RoomManager::handlePlayerSlotInfo(const QByteArray &payload)
{
    PERF_FUNCTION();
    PERF_PARAMETER("payloadSizeBytes", QString::number(payload.size()));
    const QString logFile = "room_slot";

    if (payload.size() < 3) {
        DebugHelper::recordTreeLog(logFile, "⚠ [W3GS] 槽位信息报文长度不足 (< 3 字节)，跳过解析", 0, true);
        return;
    }

    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData) {
        memset(sharedData->pid_to_slot, 0xFF, MAX_SLOT);
    }

    QDataStream in(payload);
    in.setByteOrder(QDataStream::LittleEndian);

    // 1. 读取内部数据长度 (2字节)
    quint16 internalDataLen;
    in >> internalDataLen;

    // 2. 读取槽位数量 (1字节)
    quint8 numSlots;
    in >> numSlots;

    DebugHelper::recordTreeLog(logFile, QString("┌─ 📥 [W3GS 槽位同步] 收到全员槽位信息 (0x09) | 报文长: %1 字节 | 槽位数: %2")
                                            .arg(internalDataLen).arg(numSlots), 0);

    QVector<GameSlot> parsedSlots;
    parsedSlots.reserve(numSlots);
    for (int i = 0; i < numSlots; ++i) {
        GameSlot slot;
        in >> slot.pid;
        in >> slot.downloadStatus;
        in >> slot.slotStatus;
        in >> slot.computer;
        in >> slot.team;
        in >> slot.color;
        in >> slot.race;
        in >> slot.computerType;
        in >> slot.handicap;

        parsedSlots.append(slot);

        // 处理已占用的真人玩家槽位映射 (slotStatus == 2)
        if (slot.slotStatus == 2 && slot.pid < MAX_SLOT) {
            int logicalIdx = -1;

            if (i >= 0 && i <= 4) {
                logicalIdx = i + 1;
            } else if (i >= 5 && i <= 9) {
                logicalIdx = i + 2;
            }

            if (logicalIdx != -1) {
                if (sharedData) {
                    sharedData->pid_to_slot[slot.pid] = static_cast<uint8_t>(logicalIdx);
                }

                QString pName = getPlayerName(slot.pid);
                DebugHelper::recordTreeLog(logFile, QString("├─ 🔗 [映射] PID: %1 (%2) ➔ 逻辑槽位: %3 (物理索引: %4)")
                                                        .arg(slot.pid).arg(pName.isEmpty() ? "未知" : pName).arg(logicalIdx).arg(i), 1);
            }
        }
    }

    {
        QWriteLocker locker(&m_stateLock);
        m_gameSlots = parsedSlots;
    }

    // 3. 发出信号并同步战绩
    emit slotUpdated();
    fetchPlayersStats();

    DebugHelper::recordTreeLog(logFile, "└─ ✅ 槽位信息解析完毕，本地映射已同步并触发 fetchPlayersStats()", 0, true);
}

void RoomManager::handleCountdownStart(const QByteArray &payload)
{
    Q_UNUSED(payload);
    emit systemMessageReceived(tr("倒计时开始，游戏即将开始！"));
    DebugHelper::recordTreeLog("room_manager", "⚔ [W3GS_COUNTDOWN_START 0x0A] 倒计时开始，魔兽争霸3客户端正式进入倒计时", 0, true);
}

void RoomManager::handleCountdownEnd(const QByteArray &payload)
{
    Q_UNUSED(payload);
    emit systemMessageReceived(tr("倒计时结束，游戏即将开始！"));
    DebugHelper::recordTreeLog("room_manager", "⚔ [W3GS_COUNTDOWN_END 0x0B] 倒计时结束，魔兽争霸3客户端正式切入游戏对局", 0, true);
}

void RoomManager::handleIncomingAction(const QByteArray &payload)
{
    PERF_FUNCTION();
    PERF_PARAMETER("payloadSizeBytes", QString::number(payload.size()));
    PERF_PARAMETER("inRoom", isInRoom() ? QStringLiteral("true")
                                          : QStringLiteral("false"));
    // 退房后魔兽仍可能转发动作包，不能用这些残留包重新打开对局界面。
    if (!isInRoom() || payload.size() < 4) return;
    confirmGameConnection();
    transition(RoomPhase::InGame, QStringLiteral("Handle Incoming Action"));

    QDataStream ds(payload);
    ds.setByteOrder(QDataStream::LittleEndian);

    quint16 sendInterval;
    quint16 crc16;
    ds >> sendInterval >> crc16;

    // 剩余数据偏移
    int offset = 4;
    const QString logFile = "action_report";
    int parsedActionCount = 0;
    int chatActionCount = 0;
    int mapCommandActionCount = 0;

    // 循环遍历包内所有玩家的操作
    while (offset < payload.size()) {
        if (offset + 3 > payload.size()) break;

        quint8 pid = static_cast<quint8>(payload[offset]);
        // 读取该玩家动作数据的长度
        quint16 actionLen = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(payload.constData() + offset + 1));
        offset += 3;

        if (offset + actionLen > payload.size()) break;

        // 提取该玩家的动作数据体
        QByteArray actionData = payload.mid(offset, actionLen);

        if (!actionData.isEmpty()) {
            unsigned char type = static_cast<unsigned char>(actionData[0]);
            ++parsedActionCount;

            // 0x60: 快捷/游戏内聊天动作
            if (type == 0x60) {
                ++chatActionCount;
                PERF_FUNCTION();
                PERF_PARAMETER("playerId", QString::number(pid));
                PERF_PARAMETER("actionSizeBytes", QString::number(actionLen));
                QString chatMsg = QString::fromUtf8(actionData.mid(9)).trimmed();
                QString playerName = getPlayerName(pid);
                DebugHelper::recordTreeLog(logFile, QString("💬 [动作流] 玩家 %1 (PID:%2) 发送聊天: \"%3\"")
                                                        .arg(playerName.isEmpty() ? "未知" : playerName)
                                                        .arg(pid)
                                                        .arg(chatMsg), 0, true);
            }

            // 0x6B: 地图模式/开局同步指令
            if (type == 0x6B) {
                ++mapCommandActionCount;
                QString playerName = getPlayerName(pid);
                DebugHelper::recordTreeLog(logFile, QString("⚙ [动作流] 玩家 %1 (PID:%2) 触发地图同步指令 (0x6B)")
                                                        .arg(playerName.isEmpty() ? "未知" : playerName)
                                                        .arg(pid), 0, true);
            }
        }

        offset += actionLen;
    }
    PERF_PARAMETER("parsedActionCount", QString::number(parsedActionCount));
    PERF_PARAMETER("chatActionCount", QString::number(chatActionCount));
    PERF_PARAMETER("mapCommandActionCount", QString::number(mapCommandActionCount));
}

void RoomManager::handleMapCheck(const QByteArray &payload)
{
    PERF_FUNCTION();
    PERF_PARAMETER("payloadSizeBytes", QString::number(payload.size()));
    const QString logFile = "map_check";

    if (payload.size() < 5) {
        DebugHelper::recordTreeLog(logFile, QString("⚠ [W3GS] 地图检查数据包长度不足 (< 5 字节，实际: %1)，忽略处理")
                                                .arg(payload.size()), 0, true);
        return;
    }

    QDataStream in(payload);
    in.setByteOrder(QDataStream::LittleEndian);

    // 1. 跳过未知数据 (4字节)
    in.skipRawData(4);

    // 2. 读取以 \0 结尾的地图路径
    QByteArray pathBytes;
    char c;
    while (!in.atEnd()) {
        in.readRawData(&c, 1);
        if (c == 0) break;
        pathBytes.append(c);
    }

    QString fullPathFromServer = QString::fromLocal8Bit(pathBytes).section(QChar('\0'), 0, 0);
    QString mapName = fullPathFromServer.section('\\', -1).trimmed();

    m_mapName = mapName;

    // 3. 树状展开地图校验请求与回复
    DebugHelper::recordTreeLog(logFile, QString("┌─ 🗺 [W3GS] 收到房主地图校验请求 (W3GS_MAPCHECK 0x3D) | 地图: \"%1\"")
                                            .arg(mapName), 0);
    DebugHelper::recordTreeLog(logFile, QString("├─ 📂 服务端原始路径: \"%1\"").arg(fullPathFromServer), 1);

    // 4. 获取本地地图大小并构造 W3GS_MAPSIZE (0x42) 回复
    quint32 fileSize = MapManager::instance().getMapSize(mapName);

    QByteArray response;
    QDataStream out(&response, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    out << static_cast<quint32>(1);        // Unknown
    out << static_cast<quint8>(1);         // MapFound
    out << static_cast<quint32>(fileSize); // FileSize

    sendW3GSPacket(W3GS_MAPSIZE, response);

    DebugHelper::recordTreeLog(logFile, QString("└─ 🚀 已回复 W3GS_MAPSIZE: 文件大小=%1 字节 (MapFound=1)")
                                            .arg(fileSize), 0, true);
}

void RoomManager::sendW3GSPacket(W3GSPacketID id, const QByteArray &payload)
{
    QByteArray packet;
    packet.append((char)0xF7);
    packet.append((char)id);
    quint16 len = payload.size() + 4;
    packet.append((char)(len & 0xFF));
    packet.append((char)((len >> 8) & 0xFF));
    packet.append(payload);
    m_vSocket->write(packet);
}

void RoomManager::sendRoomMessage(const QString &message, const QString &target)
{
    const QString logFile = "room_manager";

    // 1. 套接字连通状态校验
    if (!m_vSocket || m_vSocket->state() != QAbstractSocket::ConnectedState) {
        DebugHelper::recordTreeLog(logFile, "⚠️ [RoomManager] 消息发送失败: 虚拟套接字未连接到房间主机", 0, true);
        return;
    }

    QString finalMsg = message.trimmed();
    if (finalMsg.isEmpty()) return;

    // 2. 处理私聊逻辑：如果 target 不为空且不是指令，自动包装成 /w
    if (!target.isEmpty() && !finalMsg.startsWith("/")) {
        finalMsg = QString("/w %1 %2").arg(target, finalMsg);
    }

    // 3. 树状记录下发详情
    DebugHelper::recordTreeLog(logFile, "┌─ 📤 [W3GS] 下发聊天/指令到房间主机 (W3GS_CHAT_TO_HOST 0x28)", 0);
    if (!target.isEmpty()) {
        DebugHelper::recordTreeLog(logFile, QString("├─ 🎯 私聊目标: %1").arg(target), 1);
    }
    DebugHelper::recordTreeLog(logFile, QString("├─ 👤 本地发件人 PID: %1 | 目标 PID: 2 (Bot/Host)").arg(m_myPid), 1);
    DebugHelper::recordTreeLog(logFile, QString("└─ 💬 最终文本内容: \"%1\"").arg(finalMsg), 0, true);

    // 4. 构造 W3GS_CHAT_TO_HOST (0x28) 协议载荷
    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    out << static_cast<quint8>(1);       // 收件人数量 (1个)
    out << static_cast<quint8>(2);       // 收件人 PID 为 2 (机器人/Host)
    out << static_cast<quint8>(m_myPid); // 发件人 (我自己的 PID)
    out << static_cast<quint8>(0x10);    // 消息类型 (0x10 = 普通消息/指令)

    // 5. 写入消息内容 (\0 结尾)
    QByteArray msgBytes = finalMsg.toUtf8();
    out.writeRawData(msgBytes.constData(), msgBytes.size());
    out << static_cast<quint8>(0);

    sendW3GSPacket(W3GS_CHAT_TO_HOST, payload);
}

QByteArray RoomManager::createJoinPayload(const QString &name)
{
    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    // [4]HostCounter, [4]EntryKey, [1]Unknown, [2]ListenPort, [4]PeerKey
    out << static_cast<quint32>(0)
        << static_cast<quint32>(0)
        << static_cast<quint8>(0)
        << static_cast<quint16>(6112)
        << static_cast<quint32>(0);

    // Player Name (\0 结尾)
    QByteArray nameBytes = name.toUtf8();
    out.writeRawData(nameBytes.constData(), nameBytes.size());
    out.writeRawData("\0", 1);

    // [4]Unknown, [2]IntPort, [4]IntIP
    out << static_cast<quint32>(0)
        << static_cast<quint16>(0)
        << static_cast<quint32>(0);

    return payload;
}

RoomChatPacket RoomManager::parseRoomChatPacket(const QByteArray &payload)
{
    PERF_FUNCTION();
    PERF_PARAMETER("payloadSizeBytes", QString::number(payload.size()));
    RoomChatPacket result;
    const int size = payload.size();
    if (size <= 0) {
        return result;
    }

    const auto *data = reinterpret_cast<const quint8*>(payload.constData());
    const quint8 count = data[0]; // 接收者/目标数量

    // 格式校验：count 限制最大 16，且保证数据至少有 count + 1(count自身) + 1(sender) + 1(flag) 字节
    if (count > 16 || size < (count + 3)) {
        return result;
    }

    const quint8 sender = data[count + 1];
    const quint8 flag   = data[count + 2];
    int textOffset      = count + 3;

    if (flag == 0x20) {
        textOffset += 4; // 对局聊天携带 4 字节接收范围
    } else if (flag != 0x10) {
        return result;   // 队伍、颜色等状态变更不是普通聊天文本
    }

    if (textOffset >= size) {
        return result;
    }

    // 查找字符串结束符 '\0'
    const int end = payload.indexOf('\0', textOffset);
    if (end == -1 || end == textOffset) {
        return result;
    }

    // 提取消息文本（魔兽在大部分平台下为 UTF-8 编码，若特定版本存在 GBK 乱码可依需要选用 QTextCodec）
    result.sender = sender;
    result.text = QString::fromUtf8(payload.constData() + textOffset, end - textOffset);
    result.isValid = true;
    PERF_PARAMETER("textLengthBytes", QString::number(end - textOffset));

    return result;
}

void RoomManager::onDisconnected()
{
    static const QString LOG_TAG = "connect";

    if (!m_launchState.virtualDisconnected()) {
        DebugHelper::recordTreeLog(LOG_TAG, "🔌 [RoomManager] 捕获到 vSocket 断开事件", 0, false);
        DebugHelper::recordTreeLog(LOG_TAG, m_launchState.hasGameConnection()
            ? "└─ 旧虚拟连接退出：游戏连接已确认接管，保留房间"
            : "└─ 启动中虚拟连接断开：暂存断开状态，等待接管确认或明确失败", 1, true);
        return;
    }

    // 正常断开逻辑
    DebugHelper::recordTreeLog(LOG_TAG, "🔌 [RoomManager] vSocket 正常断开，重置本地房间状态", 0, true);
    emit disconnected();
}

void RoomManager::onError(QAbstractSocket::SocketError socketError)
{
    static const QString LOG_TAG = "socket_error";

    QString errorMsg = m_vSocket ? m_vSocket->errorString() : "未知错误(Socket为空)";

    // 启动中或已接管：旧虚拟连接发生任何网络错误都属正常交接，严禁打断启动！
    if (isLaunching() || m_launchState.hasGameConnection()) {
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 🛡 启动保护: 忽略交接期间的 Socket 错误 (Code: %1, Msg: %2)")
                                                .arg(socketError).arg(errorMsg), 1, true);
        m_launchState.virtualDisconnected(); // 记录断开意向，等待接管
        return;
    }

    if (isLaunching()) {
        transition(RoomPhase::InRoom, QStringLiteral("On Socket Error"));
        if (isInRoom()) emit disconnected();
        return;
    }

    if (socketError == QAbstractSocket::RemoteHostClosedError ||
        socketError == QAbstractSocket::SocketTimeoutError) {
        if (isInRoom()) {
            DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 🛡 状态拦截: 已在房间内，忽略断开/超时错误 (Code: %1)").arg(socketError), 1, true);
            return;
        }
    }

    if (!isInRoom() && isJoining()) {
        transition(RoomPhase::Lobby, QStringLiteral("On Socket Error"));
        DebugHelper::recordTreeLog(LOG_TAG, "└─ ❌ 物理连接建立失败", 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString(" │   ├─ 错误枚举码: %1").arg(socketError), 2, true);
        DebugHelper::recordTreeLog(LOG_TAG, QString(" │   ├─ 系统错误原因: %1").arg(errorMsg), 2, true);
        DebugHelper::recordTreeLog(LOG_TAG, " │   └─ 执行动作: 发送加入房间失败信号", 2, true);
        emit roomJoined(false, tr("无法连接至游戏服务器: ") + errorMsg);
    }
}

void RoomManager::switchServerForRoom(const QString &serverName,
                                      const QString &fallbackIp)
{
    const int fallbackControlPort = static_cast<int>(GlobalConfig::instance().serverPort());
    DebugHelper::recordTreeLog("server_change",
        QString("🧭 [房间自动切服代理] 目标标签=[%1] IP=[%2] 控制端口=[%3]")
            .arg(serverName, fallbackIp).arg(fallbackControlPort), 0, true);
    const bool queued = QMetaObject::invokeMethod(
        &NetworkManager::instance(),
        "switchServerForRoom",
        Qt::QueuedConnection,
        Q_ARG(QString, serverName),
        Q_ARG(QString, fallbackIp),
        Q_ARG(int, fallbackControlPort));
    if (!queued) {
        const QString error = tr("无法向网络线程发送服务器切换请求");
        DebugHelper::recordTreeLog("server_change",
                                   QString("❌ [房间自动切服] %1").arg(error), 0, true);
        emit roomServerSwitchCompleted(false, serverName, error);
    } else {
        DebugHelper::recordTreeLog("server_change",
                                   "✅ [房间自动切服代理] 请求已排入网络线程", 0, true);
    }
}

void RoomManager::onNetworkDisconnected()
{
    static const QString LOG_TAG = "connect";
    DebugHelper::recordTreeLog(LOG_TAG, "⚠ [RoomManager] 收到全局网络(控制链路)断开信号", 0, false);

    // 控制链路不属于旧虚拟连接，不能按接管过程忽略。
    const bool wasReplacing = isReplacingSlot();
    m_launchState.reset();
    if (isLaunching()) {
        transition(RoomPhase::InRoom, QStringLiteral("onNetworkDisconnected"));
    } else if (wasReplacing) {
        emit isReplacingSlotChanged(false);
    }

    if (isInRoom()) {
        DebugHelper::recordTreeLog(LOG_TAG, "└─ 🏠 已向 UI 发送控制链路断开信号", 1, true);
        emit networkDisconnected();
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, "└─ ℹ 当前不在房间内，忽略此信号", 1, true);
    }
}

void RoomManager::onRoomReadyStatesReceived(const QVariantMap &readyStates)
{
    static const QString LOG_TAG = "room_ready_state";
    bool coreStateChanged = false;
    QString changeDetail;

    // 1. 检测成员构成变化
    if (m_playerReadyStates.keys().size() != readyStates.keys().size()) {
        coreStateChanged = true;
        changeDetail = QString("成员构成变更 (Key数量: %1 -> %2)")
                           .arg(m_playerReadyStates.keys().size())
                           .arg(readyStates.keys().size());
    }
    else {
        // 2. 成员没变，深入检查每个人的准备状态 'r'
        for (auto it = readyStates.constBegin(); it != readyStates.constEnd(); ++it) {
            QString key = it.key();

            bool isPid;
            int pidVal = key.toInt(&isPid);
            if (!isPid) continue;

            QVariantMap newData = it.value().toMap();
            QVariantMap oldData = m_playerReadyStates.value(key).toMap();

            bool oldReady = oldData.value("r", false).toBool();
            bool newReady = newData.value("r", false).toBool();

            if (oldReady != newReady) {
                coreStateChanged = true;
                QString pName = newData.value("name").toString();
                changeDetail = QString("玩家 [%1] 状态切换: %2 -> %3")
                                   .arg(pName,
                                        oldReady ? "已准备" : "未准备",
                                        newReady ? "已准备" : "未准备");
                if (isInRoom() && !pName.isEmpty() && pidVal != 2) {
                    emit systemMessageReceived(tr("玩家 [%1] %2").arg(pName, newReady ? tr("已准备") : tr("取消准备")));
                }
                break;
            }
        }
    }

    // 3. 处理变更逻辑
    if (coreStateChanged) {
        DebugHelper::recordTreeLog(LOG_TAG, "🔥 [RoomManager] 检测到核心状态变更!", 0, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 原因: %1").arg(changeDetail), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, "├─ 执行动作: 发送 /swapself 同步 UI 状态", 1, false);

        // 这里的 /swapself 是为了触发机器人重新广播 SlotInfo，确保界面同步
        DebugHelper::recordTreeLog(LOG_TAG, "└─ 执行动作: 压入防抖队列 (500ms后发送 /swapself)", 1, true);
        if (!isLaunching() && !isInGame()) {
            m_swapSelfTimer->start(500);
        }

        // 打印树状列表
        logReadyStatesTree(readyStates);
    }

    // 4. 更新本地缓存
    m_playerReadyStates = readyStates;

    // 5. 同步到共享内存
    if (isInRoom()) {
        DebugHelper::recordTreeLog(LOG_TAG, "🔗 [RoomManager] 转发准备状态至 IpcManager (共享内存)...", 0, false);
        IpcManager::instance().updatePlayerStatus(readyStates);
    }

    emit slotUpdated();
}

void RoomManager::onGamePingsReceived(const QVariantMap &pings)
{
    const QString logFile = "game_ping";

    // if (pings.isEmpty()) return;
    DebugHelper::recordTreeLog(logFile, QString("┌─ 📶 [Game Ping] 收到当前对局玩家延迟 (共 %1 位成员)").arg(pings.size()), 0);

    QVariantMap cleanedPings;

    for (auto it = pings.constBegin(); it != pings.constEnd(); ++it) {
        QString rawKey = it.key().trimmed();

        QString cleanKey = rawKey;
        if (cleanKey.startsWith("P", Qt::CaseInsensitive)) {
            cleanKey = cleanKey.mid(1);
        }

        int pid = cleanKey.toInt();
        if (pid <= 0 || pid >= MAX_SLOT) {
            DebugHelper::recordTreeLog(logFile, QString("⚠ [Game Ping] 忽略无效 PID: %1").arg(rawKey), 1, true);
            continue;
        }
        int rawPing = it.value().toInt();

        QString playerName = getPlayerName(pid);
        cleanedPings.insert(QString::number(pid), rawPing);

        if (rawPing > 0) {
            const int smoothedPing = PingHelper::instance().recordGamePing(pid, rawPing);
            DebugHelper::recordTreeLog(logFile, QString("├─ 👤 PID: %1 (%2) | ⚡ 平滑后: %3 ms | Game RTT: %4 ms")
                                                    .arg(pid, -2)
                                                    .arg(playerName.isEmpty() ? "未知" : playerName, -12)
                                                    .arg(smoothedPing)
                                                    .arg(rawPing), 1);
        } else {
            // PingHelper::instance().removeGamePing(pid);
            DebugHelper::recordTreeLog(logFile, QString("├─ 👤 PID: %1 (%2) | ⚠ 当前 RTT 无新样本，保留最近有效显示至采样超时")
                                                    .arg(pid, -2)
                                                    .arg(playerName.isEmpty() ? "未知" : playerName, -12), 1);
        }
    }

    /*
    for (auto it = m_gamePings.constBegin(); it != m_gamePings.constEnd(); ++it) {
        if (!cleanedPings.contains(it.key())) {
            PingHelper::instance().removeGamePing(it.key().toInt());
        }
    }
    */

    m_gamePings = cleanedPings;
    const int localPid = (m_myPid > 0 && m_myPid < MAX_SLOT)
            ? m_myPid
            : (IpcManager::instance().m_pSharedData
               ? IpcManager::instance().m_pSharedData->my_pid
               : 0);
    const int localGamePing = localPid > 0 && localPid < MAX_SLOT
            ? PingHelper::instance().getGamePing(localPid, 0)
            : 0;
    const bool hudSent = IpcManager::instance().updateGamePingHud(
            static_cast<quint32>(qMax(0, localGamePing)), true);
    DebugHelper::recordTreeLog(
            logFile,
            QString("[GamePing HUD] 本机 PID=%1 (RoomManager=%2) | 平滑 Ping=%3 ms | HUD 已启用 | 已入 IPC=%4")
                    .arg(localPid)
                    .arg(m_myPid)
                    .arg(localGamePing)
                    .arg(hudSent ? "是" : "否"),
            0, true);
    emit slotUpdated();
}

void RoomManager::onHostCommandReceived(const QString &fullText)
{
    static const QString LOG_TAG = "room_host";
    DebugHelper::recordTreeLog(LOG_TAG, QString("🎮 [RoomManager] 开始解析复杂指令: %1").arg(fullText.section('|', 0, 0)), 0, false);

    QString commandText = fullText.trimmed();
    QString roomPass;
    const int pipeIdx = commandText.indexOf(QLatin1Char('|'));
    if (pipeIdx >= 0) {
        roomPass = commandText.mid(pipeIdx + 1);
        commandText = commandText.left(pipeIdx).trimmed();
        setSendPassword(roomPass, "On Host Command Received");
    }

    // 正则表达式说明：
    // ^/host\s+          : 指令起始
    // ([a-zA-Z]+)        : 组1：前置模式 (ap, rd, solo)
    // (\d*)              : 组2：地图数字 (83)
    // ([a-zA-Z]*)        : 组3：模式后缀 (tb)
    // (?:\s+(.*))?$      : 组4：可选的自定义房名
    static QRegularExpression hostRegex("^/host\\s+([a-zA-Z]+)(\\d*)([a-zA-Z]*)(?:\\s+(.*))?$",
                                        QRegularExpression::CaseInsensitiveOption);

    QRegularExpressionMatch match = hostRegex.match(commandText);

    if (match.hasMatch()) {
        QString prefixMode = match.captured(1).toUpper(); // "AP"
        QString mapAlias   = match.captured(2);           // "83"
        QString suffixMode = match.captured(3).toUpper(); // "TB"
        QString customName = match.captured(4).trimmed(); // "123456"

        // 1. 组合完整模式 (如 "AP" + "TB" = "APTB")
        QString combinedMode = prefixMode + suffixMode;
        setSelectedMode(combinedMode, "On Host Command Received");

        // 2. 地图文件映射
        if (mapAlias == "83") {
            setSelectedMap("DotA v6.83d.w3x", "On Host Command Received");
        }

        // 3. 构造展示用的完整房名
        QString fullRoomName = QString("[%1%2%3] %4")
                                   .arg(prefixMode, mapAlias, suffixMode, customName);

        setSendName(customName, "On Host Command Received");
        setRoomName(fullRoomName, "On Host Command Received");

        // 4. 权限与状态同步
        setHostName(m_userName, "On Host Command Received");
        setIsOnHost(true, "On Host Command Received");
        NetworkManager::instance().recordCommandTiming(
                    NetworkManager::CommandTimingEvent::LocalHostFlagSet,
                    "客户端本地将 isOnHost 预置为 true（不是服务端授权确认）",
                    QDateTime::currentMSecsSinceEpoch());
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QString("🕒 [房主状态时序] 客户端根据本地 /host 指令将 isOnHost 预置为 true | epoch_ms=%1 | 注意：此状态不等同于服务端授权确认")
                                       .arg(QDateTime::currentMSecsSinceEpoch()),
                                   0, true);

        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 识别模式: %1").arg(combinedMode), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 地图别名: %1").arg(mapAlias), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 最终房名: %1").arg(fullRoomName), 1, true);

    } else {
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ❌ [RoomManager] 指令格式不正确: %1").arg(fullText), 1, true);
    }

    emit hostCommandReceived(fullText);
}

void RoomManager::retireRoomIdLocked(quint32 oldRoomId)
{
    if (oldRoomId == 0) {
        return;
    }
    m_retiredRoomIds.removeAll(oldRoomId);
    m_retiredRoomIds.append(oldRoomId);
    while (m_retiredRoomIds.size() > 4) {
        m_retiredRoomIds.removeFirst();
    }
}

quint32 RoomManager::currentRoomId() const
{
    QReadLocker locker(&m_stateLock);
    return m_currentRoomId;
}

bool RoomManager::isRetiredRoomId(quint32 roomId) const
{
    if (roomId == 0) {
        return false;
    }
    QReadLocker locker(&m_stateLock);
    return m_retiredRoomIds.contains(roomId);
}

void RoomManager::setCurrentRoomId(quint32 roomId, const QString &reason, bool retireOld)
{
    quint32 oldRoomId = 0;
    {
        QWriteLocker locker(&m_stateLock);
        oldRoomId = m_currentRoomId;
        if (retireOld && oldRoomId != 0 && oldRoomId != roomId) {
            retireRoomIdLocked(oldRoomId);
        }
        if (roomId != 0) {
            m_retiredRoomIds.removeAll(roomId);
        }
        m_currentRoomId = roomId;
    }
    if (oldRoomId != roomId) {
        DebugHelper::recordTreeLog(
            "room_manager",
            QString("🆔 [RoomId变更] 0x%1 -> 0x%2 | 来源: %3")
                .arg(QString::number(oldRoomId, 16).toUpper())
                .arg(QString::number(roomId, 16).toUpper())
                .arg(reason.isEmpty() ? QStringLiteral("未注明") : reason),
            0, true);
    }
}

void RoomManager::onUnhostResponseReceived()
{
    static const QString LOG_TAG = "room_host";
    DebugHelper::recordTreeLog(LOG_TAG, "🧵 [RoomManager] 收到解散确认信号，准备执行物理断开", 0, true);
    emit unhostCommandConfirmed();
}

void RoomManager::onBotChanged(GlobalConfig::ServerName serverName)
{
    if (serverName == GlobalConfig::UNKNOWN) {
        setSelectedServer(tr("自定义"), "On Bot Changed Custom");
    } else {
        setSelectedServer(GlobalConfig::instance().serverNameToString(serverName), "On Bot Changed Defined");
    }
}

void RoomManager::onStatsReplyFinished(QNetworkReply *reply)
{
    static const QString LOG_TAG = "player_stats";

    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString errContent = QString::fromUtf8(reply->readAll());

        DebugHelper::recordTreeLog(LOG_TAG, QString("❌ [PHP请求失败] 错误信息: %1").arg(reply->errorString()), 0, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ HTTP状态码: %1").arg(statusCode), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 服务器返回内容: %1").arg(errContent.isEmpty() ? "(空)" : errContent), 1, true);
        return;
    }

    QByteArray data = reply->readAll();

    DebugHelper::recordTreeLog(LOG_TAG, "📩 收到战绩查询接口响应", 0, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 原始响应载荷: %1").arg(QString::fromUtf8(data)), 1, false);

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
        m_statsCache = doc.object().toVariantMap();
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ✅ [战绩解析成功] 缓存玩家数: %1").arg(m_statsCache.size()), 1, true);
        emit playerStatsUpdated();
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ ❌ [JSON解析失败] 错误: %1").arg(parseError.errorString()), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 错误偏移位置: %1").arg(parseError.offset), 1, true);
    }
}

QVariantMap RoomManager::getPlayerStats(const QString &playerName) const
{
    if (m_statsCache.contains(playerName)) {
        return m_statsCache.value(playerName).toMap();
    }
    return QVariantMap();
}

bool RoomManager::getPlayerReady(int pid) const
{
    QString key = QString::number(pid);
    if (!m_playerReadyStates.contains(key)) {
        return false;
    }
    return m_playerReadyStates.value(key).toMap().value("r", false).toBool();
}

int RoomManager::getPlayerCountdown(int pid) const
{
    QString key = QString::number(pid);
    if (!m_playerReadyStates.contains(key)) {
        return 10;
    }
    return m_playerReadyStates.value(key).toMap().value("c", 10).toInt();
}

int RoomManager::getPlayerGamePing(int pid) const
{
    return PingHelper::instance().getGamePing(pid, 0);
}

QString RoomManager::getPlayerName(int pid) const
{
    QMutexLocker locker(&m_playerNamesMutex);
    return m_playerNames.value(static_cast<quint8>(pid), "");
}

int RoomManager::getPlayerSlot(int pid) const
{
    if (pid <= 0) {
        return -1;
    }

    {
        QReadLocker locker(&m_stateLock);
        for (int i = 0; i < m_gameSlots.size(); ++i) {
            if (m_gameSlots[i].pid == static_cast<quint8>(pid) && m_gameSlots[i].slotStatus == 2) {
                if (i >= 0 && i <= 4) {
                    return i + 1;
                }
                else if (i >= 5 && i <= 9) {
                    return i + 2;
                }
            }
        }
    }

    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData && pid < MAX_SLOT) {
        uint8_t mappedSlot = sharedData->pid_to_slot[pid];
        if (mappedSlot != 0xFF && mappedSlot != 0) {
            return static_cast<int>(mappedSlot);
        }
    }

    return -1;
}

int RoomManager::getLocalPlayerSlot() const
{
    static const QString LOG_TAG = "room_local_player_slot";

    // 1. 短时持读锁快照 m_userName 与 m_gameSlots，释放后再调用 GlobalConfig / getPlayerName 避免锁嵌套
    QString rawUserName;
    QVector<GameSlot> slotsSnapshot;
    {
        QReadLocker locker(&m_stateLock);
        rawUserName = m_userName;
        slotsSnapshot = m_gameSlots;
    }

    // 获取有效用户名 (m_userName 为空时自动回退至 GlobalConfig)
    QString myName = rawUserName.trimmed();
    if (myName.isEmpty()) {
        myName = GlobalConfig::instance().userName().trimmed();
    }

    DebugHelper::recordTreeLog(LOG_TAG, "🔍 [发起本地玩家槽位查询]", 0, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 👤 本地目标用户名: \"%1\" (m_userName: \"%2\")").arg(myName, rawUserName), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🆔 本地 PID: %1").arg(m_myPid), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 📊 当前房间槽位数: %1").arg(slotsSnapshot.size()), 1, false);

    // 2. 优先通过用户名遍历槽位快照匹配
    if (!myName.isEmpty()) {
        for (int i = 0; i < slotsSnapshot.size(); ++i) {
            if (slotsSnapshot[i].slotStatus == 2) {
                QString slotPlayerName = getPlayerName(slotsSnapshot[i].pid).trimmed();
                if (slotPlayerName.compare(myName, Qt::CaseInsensitive) == 0) {
                    int logicalSlot = (i <= 4) ? (i + 1) : (i + 2);
                    DebugHelper::recordTreeLog(LOG_TAG, QString("✅ [用户名匹配成功] 物理索引: %1 | 玩家名: \"%2\" ➔ 逻辑槽位: %3")
                                                            .arg(i).arg(slotPlayerName).arg(logicalSlot), 1, false);
                    DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 🏁 最终输出 SlotId: %1").arg(logicalSlot), 0, true);
                    return logicalSlot;
                }
            }
        }
        DebugHelper::recordTreeLog(LOG_TAG, "├─ ⚠ [用户名匹配落空] 房间槽位列表中未找到匹配的真人玩家", 1, false);
    }

    // 3. 通过 PID 遍历匹配 (兼容 m_myPid 与共享内存中的 my_pid)
    quint8 targetPid = m_myPid;
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (targetPid == 0 && sharedData && sharedData->my_pid != 0) {
        targetPid = sharedData->my_pid;
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ ℹ [PID纠偏] m_myPid 为 0，从共享内存提取 targetPid: %1").arg(targetPid), 1, false);
    }

    if (targetPid != 0) {
        for (int i = 0; i < slotsSnapshot.size(); ++i) {
            if (slotsSnapshot[i].pid == targetPid && slotsSnapshot[i].slotStatus == 2) {
                int logicalSlot = (i <= 4) ? (i + 1) : (i + 2);
                DebugHelper::recordTreeLog(LOG_TAG, QString("✅ [PID匹配成功] 物理索引: %1 | PID: %2 ➔ 逻辑槽位: %3")
                                                        .arg(i).arg(targetPid).arg(logicalSlot), 1, false);
                DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 🏁 最终输出 SlotId: %1").arg(logicalSlot), 0, true);
                return logicalSlot;
            }
        }
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ ⚠ [PID匹配落空] 列表中未找到 PID 为 %1 的占用槽位").arg(targetPid), 1, false);
    }

    // 4. 从共享内存的 pid_to_slot 映射表中兜底查询
    if (sharedData && targetPid != 0 && targetPid < MAX_SLOT) {
        uint8_t mappedSlot = sharedData->pid_to_slot[targetPid];
        if (mappedSlot != 0xFF && mappedSlot != 0) {
            DebugHelper::recordTreeLog(LOG_TAG, QString("✅ [共享内存兜底成功] pid_to_slot[%1] = %2").arg(targetPid).arg(mappedSlot), 1, false);
            DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 🏁 最终输出 SlotId: %1").arg(mappedSlot), 0, true);
            return static_cast<int>(mappedSlot);
        }
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ ⚠ [共享内存匹配落空] pid_to_slot[%1] 为 0xFF 或 0").arg(targetPid), 1, false);
    }

    // 5. 全部途径失败
    DebugHelper::recordTreeLog(LOG_TAG, "└─ ❌ [查询失败] 无法识别到本地玩家所在的有效逻辑槽位，返回 -1", 0, true);
    return -1;
}

QVariantList RoomManager::getGameSlots() const
{
    PERF_FUNCTION();
    QVector<GameSlot> slotsSnapshot;
    {
        QReadLocker locker(&m_stateLock);
        slotsSnapshot = m_gameSlots;
    }
    PERF_PARAMETER("slotCount", QString::number(slotsSnapshot.size()));
    QVariantList list;
    for (const auto &slot : qAsConst(slotsSnapshot)) {
        QVariantMap map;
        map["pid"] = slot.pid;
        map["downloadStatus"] = slot.downloadStatus;
        map["slotStatus"] = slot.slotStatus;
        map["computer"] = slot.computer;
        map["team"] = slot.team;
        map["color"] = slot.color;
        map["race"] = slot.race;
        map["computerType"] = slot.computerType;
        map["handicap"] = slot.handicap;
        list.append(map);
    }
    return list;
}

void RoomManager::fetchPlayersStats()
{
    static const QString LOG_TAG = "player_stats";

    if (m_playerNames.isEmpty()) return;

    QStringList usernames;

    for (auto it = m_playerNames.constBegin(); it != m_playerNames.constEnd(); ++it) {
        quint8 pid = it.key();
        QString rawName = it.value();
        QString name = rawName.section(QChar('\0'), 0, 0).trimmed();

        if (pid == 2) {
            DebugHelper::recordTreeLog(LOG_TAG, QString("ℹ [战绩请求] 跳过机器人 (PID 2): %1").arg(name), 0, false);
            continue;
        }

        if (!name.isEmpty()) {
            usernames << name;
        }
    }

    if (usernames.isEmpty()) return;

    QString userList = usernames.join(",");
    qint64 timestamp = QDateTime::currentSecsSinceEpoch();
    QString secretKey = GlobalConfig::instance().appSecret();

    // 计算签名
    QString rawStr = userList + QString::number(timestamp) + secretKey;
    QString sign = QString(QCryptographicHash::hash(rawStr.toUtf8(), QCryptographicHash::Md5).toHex());

    // 构建 URL
    QUrl url(GlobalConfig::instance().bnetApiAddress() + "/players_stats.php");
    QUrlQuery query;
    query.addQueryItem("usernames", userList);
    query.addQueryItem("t", QString::number(timestamp));
    query.addQueryItem("sign", sign);
    url.setQuery(query);

    DebugHelper::recordTreeLog(LOG_TAG, QString("🌐 [战绩请求] 发起查询 (已过滤机器人): %1").arg(usernames.join(", ")), 0, true);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, "War3Launcher-Client/1.0");

    QNetworkReply *reply = m_networkMgr->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        onStatsReplyFinished(reply);
    });
}

void RoomManager::updateOnHostStatus()
{
    static const QString LOG_TAG = "room_host";

    bool currentStatus = (!m_userName.isEmpty() && !m_hostName.isEmpty() &&
                          (m_userName == m_hostName));

    if (m_isOnHost != currentStatus) {
        m_isOnHost = currentStatus;
        DebugHelper::recordTreeLog(LOG_TAG, QString("👑 [权限检查] 当前房主状态变更: %1")
                                                .arg(m_isOnHost ? "我是房主" : "我是普通玩家"), 0, true);
        emit isOnHostChanged(m_isOnHost);
    }
}

void RoomManager::updateHostByPid(int pid)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, pid]() {
            updateHostByPid(pid);
        }, Qt::QueuedConnection);
        return;
    }

    static const QString LOG_TAG = "room_host";

    QString newHostName = getPlayerName(static_cast<quint8>(pid));

    if (!newHostName.isEmpty()) {
        if (m_hostName != newHostName) {
            {
                QWriteLocker locker(&m_stateLock);
                m_hostName = newHostName;
            }
            updateOnHostStatus();

            DebugHelper::recordTreeLog(LOG_TAG, "👑 [RoomManager] 识别到房主权限转移", 0, false);
            DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🆔 目标 PID: %1").arg(pid), 1, false);
            DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 👤 新房主名: %1").arg(m_hostName), 1, true);

            if (pid != 2) {
                if (m_isOnHost) {
                    emit systemMessageReceived(tr("原房主已离开，你成为了新房主"));
                } else {
                    emit systemMessageReceived(tr("原房主已离开，[%1] 成为了新房主").arg(m_hostName));
                }
            }

            emit hostNameChanged(newHostName);
            emit slotUpdated();
        }
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, QString("⚠ [RoomManager] 房主转移失败：本地映射表中找不到 PID 为 %1 的玩家").arg(pid), 0, true);
    }
}

void RoomManager::setIsScorePopupVisible(bool isScorePopupVisible, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, isScorePopupVisible, setFrom]() {
            setIsScorePopupVisible(isScorePopupVisible, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    if (m_isScorePopupVisible != isScorePopupVisible) {
        m_isScorePopupVisible = isScorePopupVisible;

        QString logMsg = QString("📊 [RoomManager] 计分板显示状态变更: %1").arg(m_isScorePopupVisible ? "显示" : "隐藏");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_ui", logMsg, 0, true);

        emit isScorePopupVisibleChanged(m_isScorePopupVisible);
    }
}

void RoomManager::setIsChatPopupVisible(bool isChatPopupVisible, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, isChatPopupVisible, setFrom]() {
            setIsChatPopupVisible(isChatPopupVisible, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    if (m_isChatPopupVisible != isChatPopupVisible) {
        m_isChatPopupVisible = isChatPopupVisible;

        QString logMsg = QString("💬 [RoomManager] 聊天弹窗显示状态变更: %1").arg(m_isChatPopupVisible ? "显示" : "隐藏");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_ui", logMsg, 0, true);

        emit isChatPopupVisibleChanged(m_isChatPopupVisible);
    }
}

void RoomManager::setIsCreateProcessing(bool isCreateProcessing, const QString &setFrom)
{
    if (m_isCreateProcessing != isCreateProcessing) {
        m_isCreateProcessing = isCreateProcessing;

        QString logMsg = QString("🏗 [RoomManager] 创建房间处理状态变更: %1").arg(m_isCreateProcessing ? "进行中" : "空闲");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_state", logMsg, 0, true);

        emit isCreateProcessingChanged(m_isCreateProcessing);
    }
}

void RoomManager::setIsVersionSwitching(bool isVersionSwitching, const QString &setFrom)
{
    if (m_isVersionSwitching != isVersionSwitching) {
        m_isVersionSwitching = isVersionSwitching;

        QString logMsg = QString("🛠 [RoomManager] 版本转换状态变更: %1").arg(m_isVersionSwitching ? "进行中" : "完成/空闲");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_state", logMsg, 0, true);

        emit isVersionSwitchingChanged(m_isVersionSwitching);
    }
}

void RoomManager::setIsNetworkConnected(bool isNetworkConnected, const QString &setFrom)
{
    m_isNetworkConnected = isNetworkConnected;

    QString logMsg = QString("🌐 [RoomManager] 网络物理状态同步 (强制广播): %1")
                         .arg(m_isNetworkConnected ? "已连接 (Connected)" : "已断开 (Disconnected)");
    if (!setFrom.isEmpty()) {
        logMsg += QString(" | 来源: [%1]").arg(setFrom);
    }
    DebugHelper::recordTreeLog("room_network", logMsg, 0, true);

    emit isNetworkConnectedChanged(m_isNetworkConnected);
}

void RoomManager::setIsEditingSettings(bool isEditingSettings, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, isEditingSettings, setFrom]() {
            setIsEditingSettings(isEditingSettings, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    if (m_isEditingSettings != isEditingSettings) {
        m_isEditingSettings = isEditingSettings;

        QString logMsg = QString("⚙ [RoomManager] 房间设置编辑状态变更: %1").arg(m_isEditingSettings ? "编辑中" : "已关闭");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_state", logMsg, 0, true);

        emit isEditingSettingsChanged(m_isEditingSettings);
    }
}

void RoomManager::setIsLaunchFailed(bool isFailed, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, isFailed, setFrom]() {
            setIsLaunchFailed(isFailed, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    if (m_isLaunchFailed != isFailed) {
        m_isLaunchFailed = isFailed;
        DebugHelper::recordTreeLog("game_launch", QString("🚨 [RoomManager] 启动失败标记变更: %1 | 来源: [%2]")
                                       .arg(isFailed ? "TRUE" : "FALSE", setFrom), 0, true);
        emit isLaunchFailedChanged(m_isLaunchFailed);
    }
}

void RoomManager::setIsGameRunning(bool isGameRunning, const QString &setFrom)
{
    if (m_isGameRunning != isGameRunning) {
        m_isGameRunning = isGameRunning;

        QString logMsg = QString("🎮 [RoomManager] 游戏进程运行状态变更: %1").arg(m_isGameRunning ? "运行中" : "未运行");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("game_process", logMsg, 0, true);

        emit isGameRunningChanged(m_isGameRunning);
    }
}

void RoomManager::setIsMapMissing(bool isMapMissing, const QString &setFrom)
{
    if (m_isMapMissing != isMapMissing) {
        m_isMapMissing = isMapMissing;

        QString logMsg = QString("🎮 [RoomManager] 游戏地图缺失状态变更: %1").arg(m_isMapMissing ? "缺失" : "正常");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_map", logMsg, 0, true);

        emit isMapMissingChanged(m_isMapMissing);
    }
}

QString RoomManager::phaseToString(RoomPhase phase)
{
    switch (phase) {
    case RoomPhase::Lobby:     return QStringLiteral("Lobby");
    case RoomPhase::Creating:  return QStringLiteral("Creating");
    case RoomPhase::Joining:   return QStringLiteral("Joining");
    case RoomPhase::InRoom:    return QStringLiteral("InRoom");
    case RoomPhase::Launching: return QStringLiteral("Launching");
    case RoomPhase::InGame:    return QStringLiteral("InGame");
    }
    return QStringLiteral("Unknown");
}

bool RoomManager::isAllowedTransition(RoomPhase from, RoomPhase to)
{
    if (from == to) {
        return true;
    }
    switch (from) {
    case RoomPhase::Lobby:
        return to == RoomPhase::Creating || to == RoomPhase::Joining || to == RoomPhase::InRoom;
    case RoomPhase::Creating:
        return to == RoomPhase::Lobby || to == RoomPhase::Joining || to == RoomPhase::InRoom;
    case RoomPhase::Joining:
        return to == RoomPhase::Lobby || to == RoomPhase::InRoom;
    case RoomPhase::InRoom:
        return to == RoomPhase::Lobby || to == RoomPhase::Joining || to == RoomPhase::Launching || to == RoomPhase::InGame;
    case RoomPhase::Launching:
        return to == RoomPhase::Lobby || to == RoomPhase::InRoom || to == RoomPhase::InGame;
    case RoomPhase::InGame:
        return to == RoomPhase::Lobby || to == RoomPhase::InRoom;
    }
    return false;
}

RoomManager::RoomPhase RoomManager::phase() const
{
    QReadLocker locker(&m_stateLock);
    return m_phase;
}

bool RoomManager::transition(RoomPhase to, const QString &source)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, to, source]() {
            transition(to, source);
        }, Qt::QueuedConnection);
        return true;
    }

    const RoomPhase from = phase();
    if (from == to) {
        return true;
    }

    if (!isAllowedTransition(from, to)) {
        DebugHelper::recordTreeLog(
            "room_phase",
            QString("🚫 [RoomPhase] 拦截非法状态迁移: %1 -> %2 | 来源: [%3]")
                .arg(phaseToString(from), phaseToString(to),
                     source.isEmpty() ? QStringLiteral("unknown") : source),
            0, true);
        return false;
    }

    const bool oldCreating  = (from == RoomPhase::Creating);
    const bool oldJoining   = (from == RoomPhase::Joining);
    const bool oldInRoom    = (from == RoomPhase::InRoom || from == RoomPhase::Launching || from == RoomPhase::InGame);
    const bool oldLaunching = (from == RoomPhase::Launching);
    const bool oldInGame    = (from == RoomPhase::InGame);
    const bool oldReplacing = m_launchState.isReplacingSlot();

    const bool newCreating  = (to == RoomPhase::Creating);
    const bool newJoining   = (to == RoomPhase::Joining);
    const bool newInRoom    = (to == RoomPhase::InRoom || to == RoomPhase::Launching || to == RoomPhase::InGame);
    const bool newLaunching = (to == RoomPhase::Launching);
    const bool newInGame    = (to == RoomPhase::InGame);

    {
        QWriteLocker locker(&m_stateLock);
        m_phase = to;
        if (newInRoom && (!oldInRoom || !m_roomActiveSince.isValid())) {
            m_roomActiveSince = QDateTime::currentDateTime();
        } else if (!newInRoom) {
            m_roomActiveSince = QDateTime();
        }
    }

    bool lostConnection = false;
    if (to == RoomPhase::Launching) {
        m_launchState.begin();
        setIsLaunchFailed(false, source.isEmpty() ? QStringLiteral("Begin New Launch") : source);
        setIsEditingSettings(false, source);
        if (m_mapCheckTimer) {
            m_mapCheckTimer->stop();
        }
    } else if (to == RoomPhase::InGame) {
        if (from == RoomPhase::Launching) {
            m_launchState.finishLaunch();
        }
        setIsEditingSettings(false, source);
        if (m_mapCheckTimer) {
            m_mapCheckTimer->stop();
        }
    } else if (from == RoomPhase::Launching && to == RoomPhase::InRoom) {
        const bool keepReplaceProtection = source.contains(QLatin1String("Revert To InRoom"));
        lostConnection = m_launchState.fail(keepReplaceProtection);
    } else if (!newInRoom) {
        m_launchState.reset();
        if (m_mapCheckTimer) {
            m_mapCheckTimer->stop();
        }
    }

    if (from == RoomPhase::InGame && to != RoomPhase::InGame) {
        clearRuntimeMode(QStringLiteral("Leave Game"));
    }
    if (from == RoomPhase::Creating && to == RoomPhase::Lobby && m_isCreateProcessing) {
        setIsCreateProcessing(false, source);
    }
    if (to == RoomPhase::InRoom) {
        onMapCheckTimeout();
        if (m_mapCheckTimer) {
            m_mapCheckTimer->start();
        }
    }

    DebugHelper::recordTreeLog(
        "room_phase",
        QString("🔄 [RoomPhase] 状态迁移: %1 -> %2 | 来源: [%3]")
            .arg(phaseToString(from), phaseToString(to),
                 source.isEmpty() ? QStringLiteral("unknown") : source),
        0, true);

    emit phaseChanged(from, to);
    if (oldCreating != newCreating) {
        emit isCreatingChanged(newCreating);
    }
    if (oldJoining != newJoining) {
        emit isJoiningChanged(newJoining);
    }
    if (oldInRoom != newInRoom) {
        emit isInRoomChanged(newInRoom);
    }
    if (oldLaunching != newLaunching) {
        emit isLaunchingChanged(newLaunching);
    }
    if (oldInGame != newInGame) {
        emit isInGameChanged(newInGame);
    }
    const bool newReplacing = m_launchState.isReplacingSlot();
    if (oldReplacing != newReplacing) {
        emit isReplacingSlotChanged(newReplacing);
    }
    if (lostConnection && newInRoom) {
        emit disconnected();
    }
    return true;
}

void RoomManager::beginCreateRoom()
{
    transition(RoomPhase::Creating, QStringLiteral("QML::beginCreateRoom"));
}

void RoomManager::cancelCreateRoom()
{
    if (phase() == RoomPhase::Creating) {
        transition(RoomPhase::Lobby, QStringLiteral("QML::cancelCreateRoom"));
    }
}

void RoomManager::requestStartLaunch(const QString &source)
{
    transition(RoomPhase::Launching, source.isEmpty() ? QStringLiteral("QML::requestStartLaunch") : source);
}

void RoomManager::notifyLaunchStopped(bool failed, const QString &source)
{
    const QString src = source.isEmpty() ? QStringLiteral("QML::notifyLaunchStopped") : source;
    if (failed) {
        setIsLaunchFailed(true, src);
    }
    if (phase() == RoomPhase::Launching) {
        transition(RoomPhase::InRoom, src);
    }
}

void RoomManager::notifyEnteredGame(const QString &source)
{
    transition(RoomPhase::InGame, source.isEmpty() ? QStringLiteral("QML::notifyEnteredGame") : source);
}

void RoomManager::notifyExitedGame(const QString &source)
{
    if (phase() == RoomPhase::InGame) {
        transition(RoomPhase::InRoom, source.isEmpty() ? QStringLiteral("QML::notifyExitedGame") : source);
    }
}

void RoomManager::confirmEnteredRoom()
{
    transition(RoomPhase::InRoom, QStringLiteral("QML::confirmEnteredRoom"));
}

void RoomManager::setIsLaunching(bool launching, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, launching, setFrom]() {
            setIsLaunching(launching, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    const QString src = setFrom.isEmpty() ? QStringLiteral("setIsLaunching") : setFrom;
    if (launching) {
        transition(RoomPhase::Launching, src);
        return;
    }

    if (phase() == RoomPhase::Launching) {
        transition(RoomPhase::InRoom, src);
        return;
    }

    // 兜底：非 Launching 相位时若仍有残留 m_launchState（例如 expireLaunchProtection），仍执行 fail 清理
    const bool wasReplacing = isReplacingSlot();
    const bool keepReplaceProtection = src.contains(QLatin1String("Revert To InRoom"));
    const bool lostConnection = m_launchState.fail(keepReplaceProtection);
    if (wasReplacing != isReplacingSlot()) {
        emit isReplacingSlotChanged(isReplacingSlot());
    }
    if (lostConnection && isInRoom()) {
        emit disconnected();
    }
}

void RoomManager::beginReplaceSlot(const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, setFrom]() {
            beginReplaceSlot(setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    const QString src = setFrom.isEmpty() ? QStringLiteral("Begin Replace Slot") : setFrom;
    const bool wasReplacing = isReplacingSlot();
    m_launchState.beginReplace();
    transition(RoomPhase::Launching, src);
    if (!wasReplacing && isReplacingSlot()) {
        emit isReplacingSlotChanged(true);
    }
    setLaunchStatusText(tr("正在启动"), src);
    DebugHelper::recordTreeLog("replace_slot", "🔄 [RoomManager] 进入虚拟槽位替换，保持房间视图并显示正在启动", 0, true);
}

void RoomManager::confirmGameConnection()
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this]() {
            confirmGameConnection();
        }, Qt::QueuedConnection);
        return;
    }

    if (!isInRoom() && !isLaunching() && !isReplacingSlot() && !m_launchState.hasGameConnection()) return;
    if (!isInRoom()) {
        transition(RoomPhase::InRoom, QStringLiteral("confirmGameConnection"));
    }
    m_launchState.confirmHandover();
    DebugHelper::recordTreeLog("connect", "游戏连接接管已确认，旧虚拟连接不再决定房间存续", 0, true);
}

void RoomManager::finishLaunch(const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, setFrom]() {
            finishLaunch(setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    const bool wasLaunching = isLaunching();
    m_launchState.finishLaunch();
    if (wasLaunching) {
        QString logMsg = QStringLiteral("🚀 [RoomManager] 启动流程正常完成 (保留游戏连接接管标记)");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("game_launch", logMsg, 0, true);
    }
}

void RoomManager::expireLaunchProtection()
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this]() {
            expireLaunchProtection();
        }, Qt::QueuedConnection);
        return;
    }

    if (!m_launchState.hasGameConnection()) {
        DebugHelper::recordTreeLog("connect", "服务端启动保护已结束，尚未确认游戏接管，结束本地等待并处理暂存断开", 0, true);
        setIsLaunching(false, "Expire Launch Protection");
    }
}

void RoomManager::setIsCreating(bool creating, const QString &setFrom)
{
    const QString src = setFrom.isEmpty() ? QStringLiteral("setIsCreating") : setFrom;
    if (creating) {
        transition(RoomPhase::Creating, src);
    } else if (phase() == RoomPhase::Creating) {
        transition(RoomPhase::Lobby, src);
    }
}

void RoomManager::setIsJoining(bool joining, const QString &setFrom)
{
    const QString src = setFrom.isEmpty() ? QStringLiteral("setIsJoining") : setFrom;
    if (joining) {
        transition(RoomPhase::Joining, src);
    } else if (phase() == RoomPhase::Joining) {
        transition(RoomPhase::Lobby, src);
    }
}

void RoomManager::setTransitionMessage(const QString &message)
{
    if (m_transitionMessage == message)
        return;

    m_transitionMessage = message;
    emit transitionMessageChanged(m_transitionMessage);
}

void RoomManager::setIsInRoom(bool inRoom, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, inRoom, setFrom]() {
            setIsInRoom(inRoom, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    const QString src = setFrom.isEmpty() ? QStringLiteral("setIsInRoom") : setFrom;
    if (inRoom) {
        if (!isInRoom()) {
            transition(RoomPhase::InRoom, src);
        }
    } else {
        if (isInRoom()) {
            transition(RoomPhase::Lobby, src);
        }
    }
}

void RoomManager::setIsInGame(bool inGame, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, inGame, setFrom]() {
            setIsInGame(inGame, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    const QString src = setFrom.isEmpty() ? QStringLiteral("setIsInGame") : setFrom;
    if (inGame) {
        transition(RoomPhase::InGame, src);
    } else if (phase() == RoomPhase::InGame) {
        transition(RoomPhase::InRoom, src);
    }
}

void RoomManager::setIsOnHost(bool onHost, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, onHost, setFrom]() {
            setIsOnHost(onHost, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    if (m_isOnHost != onHost) {
        QString logMsg = QString("📢 [RoomManager] 管理权限变更 (isOnHost): %1 -> %2")
                             .arg(m_isOnHost ? "TRUE" : "FALSE", onHost ? "TRUE" : "FALSE");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_host", logMsg, 0, true);

        m_isOnHost = onHost;
        emit isOnHostChanged(m_isOnHost);
    }
}

void RoomManager::setLaunchProgress(double progress, const QString &setFrom)
{
    if (progress < 0) progress = 0;
    if (progress > 1.0) progress = 1.0;

    if (!qFuzzyCompare(m_launchProgress, progress)) {
        m_launchProgress = progress;

        // 记录启动进度日志与来源
        QString logMsg = QString("🚀 [RoomManager] 启动进度变更: %1%").arg(m_launchProgress * 100, 0, 'f', 0);
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_launch", logMsg, 0, true);

        emit launchProgressChanged(m_launchProgress);
    }
}

void RoomManager::setLaunchStatusText(const QString &statusText, const QString &setFrom)
{
    if (m_launchStatusText != statusText) {
        m_launchStatusText = statusText;

        // 记录启动文案变更日志与来源
        QString logMsg = QString("🚀 [RoomManager] 启动状态文本变更: \"%1\"").arg(m_launchStatusText);
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_launch", logMsg, 0, true);

        emit launchStatusTextChanged(m_launchStatusText);
    }
}

void RoomManager::setHasMap(bool hasMap, const QString &setFrom)
{
    if (m_hasMap != hasMap) {
        m_hasMap = hasMap;

        QString logMsg = QString("🗺 [RoomManager] 地图就绪状态变更: %1").arg(m_hasMap ? "已就绪" : "未就绪");
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_map", logMsg, 0, true);

        emit hasMapChanged(m_hasMap);
    }
}

void RoomManager::setServerMapCrc(quint32 crc, const QString &setFrom)
{
    if (m_serverMapCrc != crc) {
        m_serverMapCrc = crc;

        QString logMsg = QString("🛡 [RoomManager] 已同步服务器地图 CRC: 0x%1")
                             .arg(QString::number(crc, 16).toUpper());
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_map", logMsg, 0, true);

        emit serverMapCrcChanged();
    }
}

void RoomManager::setSendName(const QString &name, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, name, setFrom]() {
            setSendName(name, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    QString sendName = name.section(QChar('\0'), 0, 0).trimmed();
    if (m_sendName != sendName) {
        QString logMsg = QString("👑 [RoomManager] 发送房名变更: %1 -> %2").arg(m_sendName, sendName);
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_info", logMsg, 0, true);

        m_sendName = sendName;
        emit sendNameChanged(sendName);
    }
}

void RoomManager::setSendPassword(const QString &passWord, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, passWord, setFrom]() {
            setSendPassword(passWord, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    QString sanitized = passWord.section(QChar('\0'), 0, 0);
    sanitized.remove(QLatin1Char('|'));
    if (m_sendPassword == sanitized) {
        return;
    }

    QString logMsg = QString("🔐 [RoomManager] 房间密码变更: %1 -> %2")
                         .arg(m_sendPassword.isEmpty() ? "无" : "有",
                              sanitized.isEmpty() ? "无" : "有");
    if (!setFrom.isEmpty()) {
        logMsg += QString(" | 来源: [%1]").arg(setFrom);
    }
    DebugHelper::recordTreeLog("room_info", logMsg, 0, true);

    {
        QWriteLocker locker(&m_stateLock);
        m_sendPassword = sanitized;
    }
    emit sendPasswordChanged(sanitized);
}

void RoomManager::setRoomName(const QString &name, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, name, setFrom]() {
            setRoomName(name, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    QString roomName = name.section(QChar('\0'), 0, 0).trimmed();

    if (m_roomName != roomName) {
        QString logMsg = QString("🏠 [RoomManager] 房名变更: %1 -> %2").arg(m_roomName, roomName);
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_info", logMsg, 0, true);

        {
            QWriteLocker locker(&m_stateLock);
            m_roomName = roomName;
        }
        emit roomNameChanged(roomName);
        IpcManager::instance().updateGlobalConfigToSharedMemory("Set Room Name");
    }
}

void RoomManager::setHostName(const QString &name, const QString &setFrom)
{
    QString hostName = name.section(QChar('\0'), 0, 0).trimmed();
    if (m_hostName != hostName) {
        QString logMsg = QString("👑 [RoomManager] 房主名变更: %1 -> %2").arg(m_hostName, hostName);
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_host", logMsg, 0, true);

        {
            QWriteLocker locker(&m_stateLock);
            m_hostName = hostName;
        }
        updateOnHostStatus();
        emit hostNameChanged(hostName);
    }
}

void RoomManager::setUserName(const QString &name, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, name, setFrom]() {
            setUserName(name, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    static const QString LOG_TAG = "room_username";

    QString userName = name.section(QChar('\0'), 0, 0).trimmed();
    if (m_userName != userName) {
        QString oldName = m_userName.isEmpty() ? "空" : m_userName;
        QString newName = userName.isEmpty() ? "(清空/空字符串)" : userName;

        DebugHelper::recordTreeLog(LOG_TAG, "👤 [RoomManager] 用户名发生变更", 0, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🔴 变更前: %1").arg(oldName), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🟢 变更后: %1").arg(newName), 1, false);
        if (!setFrom.isEmpty()) {
            DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🏷 来源: [%1]").arg(setFrom), 1, false);
        }
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 🌐 全局登录名备份: %1").arg(GlobalConfig::instance().userName()), 1, true);

        {
            QWriteLocker locker(&m_stateLock);
            m_userName = userName;
        }
        emit userNameChanged(userName);
    }
}

void RoomManager::setJoinSource(JoinSource source, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, source, setFrom]() {
            setJoinSource(source, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    if (m_joinSource != source) {
        QString logMsg = QString("📥 [RoomManager] 进房来源变更: %1 -> %2")
                             .arg(static_cast<int>(m_joinSource))
                             .arg(static_cast<int>(source));
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_state", logMsg, 0, true);

        m_joinSource = source;
        emit joinSourceChanged(m_joinSource);

        if (IpcManager::instance().m_pSharedData) {
            IpcManager::instance().m_pSharedData->joinSource = static_cast<uint8_t>(source);
        }
    }
}

QString RoomManager::effectiveMode() const
{
    QReadLocker locker(&m_stateLock);
    return m_runtimeMode.isEmpty() ? m_selectedMode : m_runtimeMode;
}

void RoomManager::clearRuntimeMode(const QString &setFrom)
{
    if (m_runtimeMode.isEmpty())
        return;

    QString logMsg = QString("🏠 [RoomManager] 清除运行时模式: %1").arg(m_runtimeMode);
    if (!setFrom.isEmpty())
        logMsg += QString(" | 来源: [%1]").arg(setFrom);
    DebugHelper::recordTreeLog("room_info", logMsg, 0, true);

    {
        QWriteLocker locker(&m_stateLock);
        m_runtimeMode.clear();
    }
    emit runtimeModeChanged(QString());
    emit effectiveModeChanged(effectiveMode());
    IpcManager::instance().updateGlobalConfigToSharedMemory("Clear Runtime Mode");
}

void RoomManager::setGameMode(const QString &mode, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, mode, setFrom]() {
            setGameMode(mode, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    // DLL IPC 校准真实对局模式：只更新 runtimeMode，不改 ComboBox 的 selectedMode
    QString gameMode = mode.section(QChar('\0'), 0, 0).trimmed().toUpper();
    if (gameMode.isEmpty())
        return;

    if (m_runtimeMode != gameMode) {
        QString logMsg = QString("🏠 [RoomManager] 运行时模式校准: %1 -> %2 (host=%3)")
                             .arg(m_runtimeMode.isEmpty() ? QStringLiteral("(空)") : m_runtimeMode,
                                  gameMode,
                                  m_selectedMode);
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_info", logMsg, 0, true);

        {
            QWriteLocker locker(&m_stateLock);
            m_runtimeMode = gameMode;
        }
        emit runtimeModeChanged(gameMode);
        emit effectiveModeChanged(effectiveMode());
        IpcManager::instance().updateGlobalConfigToSharedMemory("Set Runtime Game Mode");
    }
}

void RoomManager::setSelectedServer(const QString &selectedServer, const QString &setFrom)
{
    QString cleanServer = selectedServer.trimmed().toUpper();
    if (m_selectedServer != cleanServer) {
        {
            QWriteLocker locker(&m_stateLock);
            m_selectedServer = cleanServer;
        }

        SettingsManager::instance().setSelectedServer(cleanServer);

        QString logMsg = QString("🚀 [RoomManager] 服务器节点变更: %1").arg(cleanServer);
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("server_change", logMsg, 0, true);

        emit selectedServerChanged(m_selectedServer);
    }
}

void RoomManager::setSelectedMode(const QString &selectedMode, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, selectedMode, setFrom]() {
            setSelectedMode(selectedMode, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    QString cleanMode = selectedMode.trimmed().toUpper();
    if (m_selectedMode != cleanMode) {
        {
            QWriteLocker locker(&m_stateLock);
            m_selectedMode = cleanMode;
        }

        QString logMsg = QString("🕹 [RoomManager] 游戏模式变更为: %1").arg(cleanMode);
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_info", logMsg, 0, true);

        emit selectedModeChanged(cleanMode);
        emit effectiveModeChanged(effectiveMode());
        IpcManager::instance().updateGlobalConfigToSharedMemory("Set Room Mode");
    }
}

void RoomManager::setSelectedMap(const QString &selectedMap, const QString &setFrom)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, selectedMap, setFrom]() {
            setSelectedMap(selectedMap, setFrom);
        }, Qt::QueuedConnection);
        return;
    }

    if (m_selectedMap != selectedMap) {
        m_selectedMap = selectedMap;

        QString logMsg = QString("🗺 [RoomManager] 选中地图变更为: %1").arg(m_selectedMap);
        if (!setFrom.isEmpty()) {
            logMsg += QString(" | 来源: [%1]").arg(setFrom);
        }
        DebugHelper::recordTreeLog("room_map", logMsg, 0, true);

        emit selectedMapChanged(m_selectedMap);
    }
}

QString RoomManager::lastRoomName() const
{
    QReadLocker locker(&m_stateLock);
    return m_lastRoomName;
}

QString RoomManager::selectedMapName() const
{
    return m_selectedMap;
}

void RoomManager::sendCreateRoomCommand()
{
    QString userName = GlobalConfig::instance().userName();

    // 来源：派发待处理的建房指令
    NetworkManager::instance().handleChatCommand(
        m_pendingCommand,
        userName,
        "Dispatch Pending Create Room Command"
        );

    m_pendingCommand = "";
    setIsCreateProcessing(true, "Send Create Room Command");
    emit createRoomCommandSent();
}

void RoomManager::createGameRoom(const QString &modeAndMap, const QString &roomName, const QString &passWord)
{
    static const QString LOG_TAG = "create_room";

    const QString sanitizedPass = QString(passWord).remove(QLatin1Char('|'));
    setSendPassword(sanitizedPass, "Create Game Room");

    QString targetFullName = QString("[%1] %2").arg(modeAndMap.toUpper(), roomName);

    NetworkManager::instance().setGameState(targetFullName, GAME_STATE_IDLE);
    if (!m_lastRoomName.isEmpty()) {
        NetworkManager::instance().clearGameState(m_lastRoomName);
    }
    if (!m_roomName.isEmpty()) {
        NetworkManager::instance().clearGameState(m_roomName);
    }

    const QString nextLastRoomName = QString("[%1] %2").arg(modeAndMap.toUpper(), roomName);
    {
        QWriteLocker locker(&m_stateLock);
        m_lastRoomName = nextLastRoomName;
    }
    m_pendingCommand = QString("/host %1 %2").arg(modeAndMap, roomName);
    if (!sanitizedPass.isEmpty()) {
        m_pendingCommand += QLatin1Char('|') + sanitizedPass;
    }
    NetworkManager::instance().setExpectedHostRoomName(m_lastRoomName);

    // 4. 树状日志输出
    DebugHelper::recordTreeLog(LOG_TAG, "🎮 [UI->NetworkManager] 发起创建房间请求", 0, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🗺 地图模式: %1").arg(modeAndMap), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🏠 发送房名: %1").arg(roomName), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🏠 最终房名: %1").arg(m_lastRoomName), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🔐 房间密码: %1").arg(sanitizedPass.isEmpty() ? "无" : "有"), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 🚀 执行动作: 发送控制指令 [%1]").arg(m_pendingCommand.section('|', 0, 0)), 1, true);

    // 5. 版本检测
    if (!VersionManager::instance().forceSwitchToTargetVersion(GlobalConfig::instance().war3TargetVersion(), MessageType::ShowError, true, true)) {
        DebugHelper::recordTreeLog(LOG_TAG, "⏳ [CreateRoom] 版本不匹配，挂起创建请求，开始转换...", 0, true);
        emit switchToTargetVersion();
        return;
    }

    // 6. 处理并发送
    sendCreateRoomCommand();

    // 7. 设置房间名
    setRoomName(m_lastRoomName, "Create Game Room");
}

void RoomManager::updateGameRoomSettings(const QString &modeAndMap, const QString &roomName, const QString &passWord)
{
    static const QString LOG_TAG = "update_room";

    if (!m_isOnHost || !isInRoom() || isInGame() || isLaunching()) {
        DebugHelper::recordTreeLog(LOG_TAG, "└─ 🚫 [UpdateRoom] 当前不可热更新房间设置", 0, true);
        emit showMessage(tr("当前状态无法修改房间设置"), MessageType::Warning);
        emit roomSettingsUpdateFailed(tr("当前状态无法修改房间设置"), static_cast<int>(ERR_GAME_STARTED));
        return;
    }

    const QString sanitizedPass = QString(passWord).remove(QLatin1Char('|'));
    const QString customName = roomName.trimmed();
    const QString modeUpper = modeAndMap.trimmed().toUpper();
    if (customName.isEmpty() || modeUpper.isEmpty()) {
        emit showMessage(tr("房间名称或模式无效"), MessageType::Warning);
        emit roomSettingsUpdateFailed(tr("房间名称或模式无效"), static_cast<int>(ERR_PARAM_ERROR));
        return;
    }

    // 暂存待确认密码（MSG_ROOM_SETTINGS_CHANGED 仅回传 hasPassword 布尔位，待服务端确认后再落库）；
    // 不再乐观修改本地房名 / 模式 / 密码 / m_lastRoomName / GameState，等服务端确认后再统一更新。
    m_pendingRoomSettingsPassword = sanitizedPass;

    QString command = QString("/roomset %1 %2").arg(modeUpper, customName);
    // 始终附带 |，无密码时表示清空密码
    command += QLatin1Char('|') + sanitizedPass;

    DebugHelper::recordTreeLog(LOG_TAG, "♻ [UI->NetworkManager] 发起房间设置热更新（等待服务端确认）", 0, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🗺 目标模式: %1").arg(modeUpper), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🏠 目标房名: %1").arg(customName), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🔐 房间密码: %1").arg(sanitizedPass.isEmpty() ? "无" : "有"), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 🚀 执行动作: 发送控制指令 [/roomset ...]"), 1, true);

    NetworkManager::instance().handleChatCommand(
                command,
                GlobalConfig::instance().userName(),
                "Update Game Room Settings");
}

void RoomManager::syncConfirmedRoomSettings(const QString &serverRoomName, bool hasPassword)
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this, serverRoomName, hasPassword]() {
            syncConfirmedRoomSettings(serverRoomName, hasPassword);
        }, Qt::QueuedConnection);
        return;
    }

    if (!serverRoomName.isEmpty()) {
        QWriteLocker locker(&m_stateLock);
        m_lastRoomName = serverRoomName;
    }
    if (hasPassword && !m_pendingRoomSettingsPassword.isEmpty()) {
        setSendPassword(m_pendingRoomSettingsPassword, "NetworkManager Room Settings Changed");
    }
    m_pendingRoomSettingsPassword.clear();
}

void RoomManager::clearPendingRoomSettingsPassword()
{
    if (QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, [this]() {
            clearPendingRoomSettingsPassword();
        }, Qt::QueuedConnection);
        return;
    }
    m_pendingRoomSettingsPassword.clear();
}

void RoomManager::joinGameRoom(const QString &roomName, quint16 controlPort)
{
    static const QString LOG_TAG = "join_room";

    // 1. 获取服务器 IP 和 用户名
    QString serverIp = NetworkManager::instance().getCurrentServerAddress();
    QString userName = GlobalConfig::instance().userName();

    // 2. 树状日志输出
    DebugHelper::recordTreeLog(LOG_TAG, "🔗 [UI->RoomManager] 准备发起房间连接", 0, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 👤 用户: %1").arg(userName), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🏠 房名: %1").arg(roomName.isEmpty() ? "空" : roomName), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🌍 地址: %1").arg(serverIp), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🔧 端口: %1").arg(controlPort), 1, false);

    if (controlPort == 0 || serverIp.isEmpty()) {
        DebugHelper::recordTreeLog(LOG_TAG, "└─ ❌ 失败: 连接参数无效 (IP 或 端口为空)", 1, true);
        return;
    }

    DebugHelper::recordTreeLog(LOG_TAG, "└─ 🚀 动作: 启动 RoomManager 虚拟握手流程", 1, true);

    // 3. 驱动 RoomManager 处理并发送
    requestPreJoin(serverIp, controlPort, userName, userName, roomName, m_sendPassword);
}

void RoomManager::startWar3(bool success, const QString &errorMsg, const QStringList &playerList) {
    static const QString LOG_TAG = "start_game";

    if (!success) {
        setIsLaunching(false, "Start War3 Fail");
        DebugHelper::recordTreeLog(LOG_TAG, QString("🚫 [RoomManager] 服务器拒绝启动申请: %1").arg(errorMsg), 0, true);
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, "✅ [RoomManager] 服务器准入通过！执行本地位置保护状态...", 0, false);

        setIsLaunching(true, "Start War3 Success");

        IpcManager::instance().lockLaunchPlayerList(playerList);

        DebugHelper::recordTreeLog(LOG_TAG, "🛡 [位置保护激活]", 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 授权人数: %1 人").arg(playerList.size()), 2, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 名单快照: %1").arg(playerList.join(" | ")), 2, false);
        DebugHelper::recordTreeLog(LOG_TAG, "└─ 状态: 共享内存已同步，等待魔兽争霸3进程接管。", 2, true);
    }
    IpcManager::instance().updateGlobalConfigToSharedMemory("Start War3");
    emit startWar3Received(success, errorMsg, playerList);
}

bool RoomManager::checkGamePathValid()
{
    static const QString LOG_TAG = "game_path";
    QString path = SettingsManager::instance().loadGamePath();

    DebugHelper::recordTreeLog(LOG_TAG, "🛡 [路径校验] 开始执行游戏环境完整性检查", 0, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 📂 待校验路径: %1").arg(path.isEmpty() ? "空" : path), 1, false);

    // 1. 非空检查
    if (path.isEmpty()) {
        DebugHelper::recordTreeLog(LOG_TAG, "└─ ❌ 失败: 路径未设置", 1, true);
        emit showMessage(tr("请先设置游戏安装路径"), MessageType::Error, true);
        emit switchToSetPath();
        return false;
    }

    QFileInfo fileInfo(path);

    // 2. 物理存在检查
    if (!fileInfo.exists()) {
        DebugHelper::recordTreeLog(LOG_TAG, "└─ ❌ 失败: 物理路径不存在", 1, true);
        emit showMessage(tr("游戏路径不存在"), MessageType::Error, true);
        emit switchToSetPath();
        return false;
    }

    // 3. 文件类型检查
    if (!fileInfo.isFile()) {
        DebugHelper::recordTreeLog(LOG_TAG, "└─ ❌ 失败: 目标不是文件", 1, true);
        emit showMessage(tr("选择的路径不是有效的文件"), MessageType::Error, true);
        emit switchToSetPath();
        return false;
    }

    // 4. 文件名规范检查
    if (fileInfo.fileName().toLower() != "war3.exe") {
        DebugHelper::recordTreeLog(LOG_TAG, "└─ ❌ 失败: 文件名不是 war3.exe", 1, true);
        emit showMessage(tr("请选择 War3.exe 文件"), MessageType::Error, true);
        emit switchToSetPath();
        return false;
    }

    DebugHelper::recordTreeLog(LOG_TAG, "└─ ✅ 成功: 游戏环境校验通过", 1, true);
    return true;
}

bool RoomManager::verifyMapCrc(quint32 serverCrc)
{
    m_isVerifyingMap = true;
    /**
     * @note 参数 serverCrc 逻辑说明:
     * - 若 serverCrc != 0: 执行严格校验。必须本地文件存在、未损坏且 CRC 与服务端完全一致。
     * - 若 serverCrc == 0: 执行存在性校验。仅检查本地地图是否存在且未损坏，不比对具体数值。
     */
    static const QString LOG_FILE = "map_verify.log";

    // 1. 入口日志
    QString requestType = (serverCrc == 0) ? "仅存在性检查" : "数值严格比对";
    DebugHelper::recordSimpleLog(LOG_FILE, QString("--- [C++] %1 | 目标值: 0x%2 ---")
                                               .arg(requestType, QString::number(serverCrc, 16).toUpper()));

    // 2. 获取当前选中的地图名
    QString currentMap = m_selectedMap;
    if (currentMap.isEmpty()) {
        QString errMsg = "❌ [CRC 校验中止] 致命错误: m_selectedMap 为空";
        DebugHelper::recordTreeLog(LOG_FILE, errMsg, 0, false);
        DebugHelper::recordTreeLog(LOG_FILE, "原因: 调用校验前未通过 setSelectedMap 设置地图", 1, true);

        emit roomCreatedFailed(tr("本地地图识别失败，请重新选择房间"), ERR_MAP_NOT_SUPPORTED);
        m_isVerifyingMap = false;
        return false;
    }

    // 3. 计算本地 CRC
    quint32 localCrc = MapManager::instance().checkAndVerifyMap(currentMap);

    // 4. 记录比对细节
    DebugHelper::recordTreeLog(LOG_FILE, "🛡 [地图文件完整性分析]", 0, false);
    DebugHelper::recordTreeLog(LOG_FILE, "📄 目标文件: " + currentMap, 1, false);

    if (serverCrc != 0) {
        DebugHelper::recordTreeLog(LOG_FILE, "🌍 服务端要求: 0x" + QString::number(serverCrc, 16).toUpper(), 1, false);
    } else {
        DebugHelper::recordTreeLog(LOG_FILE, "🌍 服务端要求: 无 (仅检查本地是否存在)", 1, false);
    }

    DebugHelper::recordTreeLog(LOG_FILE, "💻 本地计算值: 0x" + QString::number(localCrc, 16).toUpper(), 1, false);

    // 5. 比对逻辑处理

    // 情况 A: 基础检查失败 (localCrc == 0 表示文件缺失, == 1 表示文件损坏/无法解析)
    if (localCrc == 0 || localCrc == 1) {
        QString res = (localCrc == 0) ? "❌ 结果: 本地地图文件缺失" : "❌ 结果: 本地地图文件损坏或被占用";
        DebugHelper::recordSimpleLog(LOG_FILE, "🔚 校验结束: 失败 (文件不可用)");
        DebugHelper::recordTreeLog(LOG_FILE, res, 1, true);
        m_isVerifyingMap = false;
        setIsMapMissing(true, "Verify Map Crc Not Find Local");
        setHasMap(false, "Verify Map Crc Not Find Local");
        return false;
    }

    // 情况 B: 严格比对模式下，数值不匹配
    if (serverCrc != 0 && localCrc != serverCrc) {
        QString res = QString("❌ 结果: 版本不匹配 (本地:0x%1 != 服务端:0x%2)")
                          .arg(QString::number(localCrc, 16).toUpper(), QString::number(serverCrc, 16).toUpper());
        emit roomCreatedFailed(tr("地图文件与服务器不匹配，请检查版本或重新下载。"), ERR_MAP_NOT_SUPPORTED);
        DebugHelper::recordSimpleLog(LOG_FILE, "🔚 校验结束: 失败 (数值不匹配)");
        DebugHelper::recordTreeLog(LOG_FILE, res, 1, true);
        m_isVerifyingMap = false;
        setIsMapMissing(true, "Verify Map Crc Not Match Server");
        setHasMap(false, "Verify Map Crc Not Match Server");
        return false;
    }

    // 情况 C: 校验成功
    QString successMsg = (serverCrc == 0) ? "✅ 结果: 文件存在且完整" : "✅ 结果: 数值比对一致";
    DebugHelper::recordTreeLog(LOG_FILE, successMsg, 1, true);
    DebugHelper::recordSimpleLog(LOG_FILE, "🔚 校验结束: 成功");

    m_isVerifyingMap = false;
    setIsMapMissing(false, "Verify Map Crc Success");
    setHasMap(true, "Verify Map Crc Success");
    return true;
}


void RoomManager::logReadyStatesTree(const QVariantMap &readyStates)
{
    static const QString LOG_TAG = "room";

    // 1. 过滤需要输出的 key，确保计算 isLast / isEnd 时树形结构闭合正确
    QStringList validKeys;
    for (const QString &key : readyStates.keys()) {
        if (key.toInt() > 0) continue;
        validKeys.append(key);
    }

    if (validKeys.isEmpty()) {
        DebugHelper::recordTreeLog(LOG_TAG, "🧵 [RoomManager] 收到房间准备状态同步 (无有效条目)", 0, true);
        return;
    }

    // 2. 根节点
    DebugHelper::recordTreeLog(LOG_TAG, "🧵 [RoomManager] 收到房间准备状态同步:", 0, false);

    // 3. 子节点输出
    for (int i = 0; i < validKeys.size(); ++i) {
        const QString &key = validKeys[i];
        bool isLast = (i == validKeys.size() - 1);
        QVariantMap data = readyStates[key].toMap();

        QString line = QString("%1 %2 : ID:%3 | Color:%4 | %5")
                           .arg(isLast ? "└─" : "├─", key)
                           .arg(data["pid"].toInt(), -2)
                           .arg(data["c"].toInt(), -2)
                           .arg(data["r"].toBool() ? "✅ 已就绪" : "⏳ 未准备");

        DebugHelper::recordTreeLog(LOG_TAG, line, 1, isLast);
    }
}

QStringList RoomManager::rankCodes() const
{
    return QStringList{ "-", "D", "C", "B", "A", "S", "SS", "SSS" };
}

QStringList RoomManager::rankTitles() const
{
    return QStringList{
        QStringLiteral("见习新手"),
        QStringLiteral("青铜守护"),
        QStringLiteral("白银先锋"),
        QStringLiteral("黄金勇士"),
        QStringLiteral("铂金统领"),
        QStringLiteral("璀璨钻石"),
        QStringLiteral("超凡大师"),
        QStringLiteral("最强王者")
    };
}

QStringList RoomManager::rankFullTitles() const
{
    return QStringList{
        QStringLiteral("见习新手 (-)"),
        QStringLiteral("青铜守护 (D)"),
        QStringLiteral("白银先锋 (C)"),
        QStringLiteral("黄金勇士 (B)"),
        QStringLiteral("铂金统领 (A)"),
        QStringLiteral("璀璨钻石 (S)"),
        QStringLiteral("超凡大师 (SS)"),
        QStringLiteral("最强王者 (SSS)")
    };
}

QVariantList RoomManager::rankScoreMap() const
{
    return QVariantList{ 0, 1000, 3000, 5000, 7000, 9000, 11000, 13000 };
}

QString RoomManager::rankCode(int level) const
{
    const QStringList codes = rankCodes();
    if (level >= 0 && level < codes.size()) {
        return codes.at(level);
    }
    return QStringLiteral("-");
}

QString RoomManager::rankTitle(int level) const
{
    const QStringList titles = rankTitles();
    if (level >= 0 && level < titles.size()) {
        return titles.at(level);
    }
    return QStringLiteral("见习新手");
}

QString RoomManager::rankFullTitle(int level) const
{
    const QStringList fullTitles = rankFullTitles();
    if (level >= 0 && level < fullTitles.size()) {
        return fullTitles.at(level);
    }
    return QStringLiteral("见习新手 (-)");
}

int RoomManager::scoreToRankLevel(int score) const
{
    const QVariantList scores = rankScoreMap();
    for (int i = scores.size() - 1; i >= 0; --i) {
        if (score >= scores.at(i).toInt()) {
            return i;
        }
    }
    return 0;
}

void RoomManager::fetchLadderProfile(const QString &userName)
{
    static const QString LOG_TAG = QStringLiteral("ladder_profile");
    QString target = userName.trimmed();
    if (target.isEmpty()) {
        target = GlobalConfig::instance().userName().trimmed();
    }
    if (target.isEmpty()) {
        DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("❌ [天梯档案] 缺少用户名，跳过请求"), 0, true);
        return;
    }

    // 与登录/注册一致：走 GlobalConfig.bnetApiAddress（已含 /api 前缀）
    // 例: http://139.155.155.166/api + /ladder/profile
    QString apiBase = GlobalConfig::instance().bnetApiAddress().trimmed();
    while (apiBase.endsWith(QLatin1Char('/'))) {
        apiBase.chop(1);
    }

    QUrl url(apiBase + QStringLiteral("/ladder/profile"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("user"), target);
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, "War3Launcher-Client/1.0");
    request.setRawHeader("Accept", "application/json");

    DebugHelper::recordTreeLog(LOG_TAG,
                               QStringLiteral("🌐 [天梯档案] 请求 %1").arg(url.toString()), 0, true);

    QNetworkReply *reply = m_networkMgr->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, target]() {
        static const QString LOG_TAG = QStringLiteral("ladder_profile");
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            DebugHelper::recordTreeLog(LOG_TAG,
                QStringLiteral("❌ [天梯档案] 请求失败: %1").arg(reply->errorString()), 0, true);
            return;
        }

        const QByteArray raw = reply->readAll();
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            DebugHelper::recordTreeLog(LOG_TAG,
                QStringLiteral("❌ [天梯档案] JSON 解析失败: %1").arg(parseError.errorString()), 0, true);
            return;
        }

        const QJsonObject root = doc.object();
        if (!root.value(QStringLiteral("success")).toBool()) {
            DebugHelper::recordTreeLog(LOG_TAG,
                QStringLiteral("⚠ [天梯档案] 接口返回失败: %1")
                    .arg(root.value(QStringLiteral("error")).toString()), 0, true);
            return;
        }

        QVariantMap profile = root.value(QStringLiteral("data")).toObject().toVariantMap();
        if (!profile.contains(QStringLiteral("userName"))) {
            profile.insert(QStringLiteral("userName"), target);
        }
        const int score = profile.value(QStringLiteral("score"), 1000).toInt();
        const int level = profile.contains(QStringLiteral("rank_level"))
                ? profile.value(QStringLiteral("rank_level")).toInt()
                : scoreToRankLevel(score);
        profile.insert(QStringLiteral("rank_level"), level);
        profile.insert(QStringLiteral("rank_code"), rankCode(level));
        profile.insert(QStringLiteral("rank_title"), rankTitle(level));
        profile.insert(QStringLiteral("rank_full_title"), rankFullTitle(level));

        m_ladderProfile = profile;
        emit ladderProfileChanged();
        DebugHelper::recordTreeLog(LOG_TAG,
            QStringLiteral("✅ [天梯档案] %1 | %2 | 积分 %3")
                .arg(target, rankFullTitle(level)).arg(score), 0, true);
    });
}

void RoomManager::viewPlayerStats(const QString &userName)
{
    QString target = userName.trimmed();
    if (target.isEmpty()) {
        target = GlobalConfig::instance().userName().trimmed();
    }
    if (target.isEmpty()) {
        m_statsError = tr("缺少玩家名，无法查询战绩");
        emit statsErrorChanged();
        return;
    }

    if (m_statsQueryUser != target) {
        m_statsQueryUser = target;
        emit statsQueryUserChanged();
    }
    emit viewPlayerStatsRequested(target);
    fetchDetailedPlayerStats(target);
}

void RoomManager::fetchDetailedPlayerStats(const QString &userName)
{
    static const QString LOG_TAG = QStringLiteral("player_stats_detail");
    QString target = userName.trimmed();
    if (target.isEmpty()) {
        target = GlobalConfig::instance().userName().trimmed();
    }
    if (target.isEmpty()) {
        m_statsError = tr("缺少玩家名，无法查询战绩");
        emit statsErrorChanged();
        return;
    }

    if (m_statsQueryUser != target) {
        m_statsQueryUser = target;
        emit statsQueryUserChanged();
    }

    m_statsError.clear();
    emit statsErrorChanged();
    m_statsLoading = true;
    m_statsPendingReplies = 2;
    emit statsLoadingChanged();

    // 预填骨架，避免 UI 空白闪烁
    QVariantMap skeleton = m_detailedPlayerStats;
    skeleton.insert(QStringLiteral("userName"), target);
    skeleton.insert(QStringLiteral("loading"), true);
    m_detailedPlayerStats = skeleton;
    emit detailedPlayerStatsChanged();

    QString apiBase = GlobalConfig::instance().bnetApiAddress().trimmed();
    while (apiBase.endsWith(QLatin1Char('/'))) {
        apiBase.chop(1);
    }

    const qint64 timestamp = QDateTime::currentSecsSinceEpoch();
    const QString secretKey = QString::fromUtf8(GlobalConfig::instance().appSecret());
    const QString signRaw = target + QString::number(timestamp) + secretKey;
    const QString sign = QString(QCryptographicHash::hash(signRaw.toUtf8(), QCryptographicHash::Md5).toHex());

    // 1) 完整战绩（签名鉴权，CORS 关闭 —— 原生客户端不受 CORS 限制）
    {
        QUrl url(apiBase + QStringLiteral("/player_stats.php"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("userName"), target);
        query.addQueryItem(QStringLiteral("t"), QString::number(timestamp));
        query.addQueryItem(QStringLiteral("sign"), sign);
        url.setQuery(query);

        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("War3Launcher-Client/1.0"));
        request.setRawHeader("Accept", "application/json");
        request.setAttribute(QNetworkRequest::User, target);

        DebugHelper::recordTreeLog(LOG_TAG,
            QStringLiteral("🌐 [详细战绩] 请求 %1").arg(url.toString()), 0, true);

        QNetworkReply *reply = m_networkMgr->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            onDetailedStatsReplyFinished(reply);
        });
    }

    // 2) 认证 / 素质状态（user_status.php）
    {
        QUrl url(apiBase + QStringLiteral("/user_status.php"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("userName"), target);
        url.setQuery(query);

        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("War3Launcher-Client/1.0"));
        request.setRawHeader("Accept", "application/json");
        request.setAttribute(QNetworkRequest::User, target);

        QNetworkReply *reply = m_networkMgr->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            onUserStatusReplyFinished(reply);
        });
    }
}

void RoomManager::onDetailedStatsReplyFinished(QNetworkReply *reply)
{
    static const QString LOG_TAG = QStringLiteral("player_stats_detail");
    reply->deleteLater();

    const QString target = reply->request().attribute(QNetworkRequest::User).toString();
    auto finishOne = [this]() {
        if (m_statsPendingReplies > 0) {
            --m_statsPendingReplies;
        }
        if (m_statsPendingReplies <= 0 && m_statsLoading) {
            m_statsLoading = false;
            m_detailedPlayerStats.insert(QStringLiteral("loading"), false);
            emit statsLoadingChanged();
            emit detailedPlayerStatsChanged();
        }
    };

    if (reply->error() != QNetworkReply::NoError) {
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errBody = QString::fromUtf8(reply->readAll());
        DebugHelper::recordTreeLog(LOG_TAG,
            QStringLiteral("❌ [详细战绩] 失败 HTTP=%1 err=%2 body=%3")
                .arg(statusCode).arg(reply->errorString(), errBody.left(200)), 0, true);
        if (m_statsError.isEmpty()) {
            m_statsError = tr("战绩请求失败 (%1)").arg(statusCode > 0 ? QString::number(statusCode) : reply->errorString());
            emit statsErrorChanged();
        }
        finishOne();
        return;
    }

    const QByteArray raw = reply->readAll();
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        m_statsError = tr("战绩数据解析失败");
        emit statsErrorChanged();
        finishOne();
        return;
    }

    const QJsonObject root = doc.object();
    if (root.contains(QStringLiteral("error"))) {
        m_statsError = root.value(QStringLiteral("error")).toString();
        emit statsErrorChanged();
        finishOne();
        return;
    }

    QVariantMap merged = m_detailedPlayerStats;
    merged.insert(QStringLiteral("userName"), target.isEmpty() ? m_statsQueryUser : target);
    merged.insert(QStringLiteral("ladder"), root.value(QStringLiteral("ladder")).toObject().toVariantMap());
    merged.insert(QStringLiteral("heroes"), root.value(QStringLiteral("heroes")).toArray().toVariantList());
    merged.insert(QStringLiteral("modes"), root.value(QStringLiteral("modes")).toObject().toVariantMap());
    merged.insert(QStringLiteral("recent_matches"), root.value(QStringLiteral("recent_matches")).toArray().toVariantList());
    merged.insert(QStringLiteral("fetchedAt"), QDateTime::currentSecsSinceEpoch());
    m_detailedPlayerStats = merged;
    emit detailedPlayerStatsChanged();

    // 同步精简档案到 ladderProfile（匹配页积分展示可复用）
    const QVariantMap ladder = merged.value(QStringLiteral("ladder")).toMap();
    if (!ladder.isEmpty()) {
        QVariantMap profile = ladder;
        profile.insert(QStringLiteral("userName"), merged.value(QStringLiteral("userName")));
        const int score = profile.value(QStringLiteral("score"), 1000).toInt();
        const int level = profile.contains(QStringLiteral("rank_level"))
                ? profile.value(QStringLiteral("rank_level")).toInt()
                : scoreToRankLevel(score);
        profile.insert(QStringLiteral("rank_level"), level);
        profile.insert(QStringLiteral("rank_code"), rankCode(level));
        profile.insert(QStringLiteral("rank_title"), rankTitle(level));
        profile.insert(QStringLiteral("rank_full_title"), rankFullTitle(level));
        if (merged.value(QStringLiteral("userName")).toString().compare(
                GlobalConfig::instance().userName(), Qt::CaseInsensitive) == 0) {
            m_ladderProfile = profile;
            emit ladderProfileChanged();
        }
    }

    DebugHelper::recordTreeLog(LOG_TAG,
        QStringLiteral("✅ [详细战绩] %1 已写入缓存").arg(merged.value(QStringLiteral("userName")).toString()), 0, true);
    finishOne();
}

void RoomManager::onUserStatusReplyFinished(QNetworkReply *reply)
{
    static const QString LOG_TAG = QStringLiteral("player_stats_detail");
    reply->deleteLater();

    auto finishOne = [this]() {
        if (m_statsPendingReplies > 0) {
            --m_statsPendingReplies;
        }
        if (m_statsPendingReplies <= 0 && m_statsLoading) {
            m_statsLoading = false;
            m_detailedPlayerStats.insert(QStringLiteral("loading"), false);
            emit statsLoadingChanged();
            emit detailedPlayerStatsChanged();
        }
    };

    if (reply->error() != QNetworkReply::NoError) {
        DebugHelper::recordTreeLog(LOG_TAG,
            QStringLiteral("⚠ [认证状态] 请求失败: %1").arg(reply->errorString()), 0, true);
        finishOne();
        return;
    }

    const QByteArray raw = reply->readAll();
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        finishOne();
        return;
    }

    const QJsonObject root = doc.object();
    if (!root.value(QStringLiteral("success")).toBool()) {
        finishOne();
        return;
    }

    QVariantMap merged = m_detailedPlayerStats;
    merged.insert(QStringLiteral("user_status"), root.value(QStringLiteral("data")).toObject().toVariantMap());
    m_detailedPlayerStats = merged;
    emit detailedPlayerStatsChanged();
    DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("✅ [认证状态] 已合并"), 0, true);
    finishOne();
}
