#ifndef ROOMMANAGER_H
#define ROOMMANAGER_H

#include <QNetworkReply>
#include <QTcpSocket>
#include <QDateTime>
#include <QObject>
#include <QVector>
#include <QTimer>
#include <QMutex>
#include <QReadWriteLock>
#include <QMap>

#include "../GlobalConfig.h"

enum W3GSPacketID {
    // --- 基础握手与心跳 (TCP) ---
    W3GS_PING_FROM_HOST         = 0x01, // [S->C] 主机发送的心跳包 (每30秒)
    W3GS_PONG_TO_HOST           = 0x46, // [C->S] 客户端回复的心跳包

    // --- 房间/大厅信息 (TCP) ---
    W3GS_SLOTINFOJOIN           = 0x04, // [S->C] 玩家加入时发送的完整槽位信息
    W3GS_REJECTJOIN             = 0x05, // [S->C] 拒绝加入 (房间满/游戏开始)
    W3GS_PLAYERINFO             = 0x06, // [S->C] 玩家详细信息 (PID, IP, 端口等)
    W3GS_PLAYERLEFT             = 0x07, // [S->C] 通知某玩家离开
    W3GS_PLAYERLOADED           = 0x08, // [S->C] 通知某玩家加载完毕
    W3GS_SLOTINFO               = 0x09, // [S->C] 槽位状态更新 (Slot Update)
    W3GS_REQJOIN                = 0x1E, // [C->S] 客户端请求加入房间
    W3GS_LEAVEREQ               = 0x21, // [C->S] 客户端请求离开
    W3GS_GAMELOADED_SELF        = 0x23, // [C->S] 客户端通知自己加载完毕
    W3GS_CLIENTINFO             = 0x37, // [C->S] 客户端发送自身信息 (端口等)
    W3GS_LEAVERS                = 0x1B, // [S->C] 离开者列表 / 踢人响应 (部分版本)
    W3GS_HOST_KICK_PLAYER       = 0x1C, // [S->C] 主机踢人

    // --- 游戏流程控制 (TCP) ---
    W3GS_COUNTDOWN_START        = 0x0A, // [S->C] 开始倒计时
    W3GS_COUNTDOWN_END          = 0x0B, // [S->C] 倒计时结束 (游戏开始)
    W3GS_START_LAG              = 0x10, // [S->C] 开始等待界面 (有人卡顿)
    W3GS_STOP_LAG               = 0x11, // [S->C] 停止等待界面
    W3GS_OUTGOING_KEEPALIVE     = 0x27, // [C->S] 客户端保持连接
    W3GS_DROPREQ                = 0x29, // [C->S] 请求断开连接 (掉线/强退)

    // --- 游戏内动作与同步 (TCP) ---
    W3GS_INCOMING_ACTION        = 0x0C, // [S->C] 广播玩家动作 (核心同步包)
    W3GS_OUTGOING_ACTION        = 0x26, // [C->S] 客户端发送动作 (点击/技能)
    W3GS_INCOMING_ACTION2       = 0x48, // [S->C] 扩展动作包 (通常用于录像/裁判)

    // --- 聊天系统 (TCP) ---
    W3GS_CHAT_FROM_HOST         = 0x0F, // [S->C] 主机转发的聊天消息
    W3GS_CHAT_TO_HOST           = 0x28, // [C->S] 客户端发送的聊天消息

    // --- 地图下载与校验 (TCP) ---
    W3GS_MAPCHECK               = 0x3D, // [S->C] 主机发起地图校验请求
    W3GS_STARTDOWNLOAD          = 0x3F, // [S->C] 主机通知开始下载 / [C->S] 客户端请求开始
    W3GS_MAPSIZE                = 0x42, // [C->S] 客户端报告地图大小/CRC状态
    W3GS_MAPPART                = 0x43, // [S->C] 地图文件分片数据
    W3GS_MAPPARTOK              = 0x44, // [C->S] 客户端确认收到分片 (ACK)
    W3GS_MAPPARTNOTOK           = 0x45, // [C->S] 客户端报告分片错误 (NACK)

    // --- 局域网发现与 P2P (UDP) ---
    W3GS_SEARCHGAME             = 0x2F, // [UDP] 搜索局域网游戏
    W3GS_GAMEINFO               = 0x30, // [UDP] 游戏信息广播 (Game Info)
    W3GS_CREATEGAME             = 0x31, // [UDP] 创建游戏广播
    W3GS_REFRESHGAME            = 0x32, // [UDP] 刷新游戏信息 (Refresh)
    W3GS_DECREATEGAME           = 0x33, // [UDP] 取消/销毁游戏
    W3GS_PING_FROM_OTHERS       = 0x35, // [UDP] P2P Ping
    W3GS_PONG_TO_OTHERS         = 0x36, // [UDP] P2P Pong
    W3GS_TEST                   = 0x88  // [UDP] 测试/私有包
};

struct RoomInfo {
    quint32 id;
    quint16 ping;
    QString name;
    QString host;
    QString passWord;
    QString mode;
    QString map;
    QString players;                    // 格式: "1/10"
    // 内部连接信息
    QString ip;
    quint16 port;
    QString status;
    bool    isLocal = false;
    QString server;
};

struct GameSlot {
    quint8 pid                  = 0;
    quint8 downloadStatus       = 255;
    quint8 slotStatus           = 0;
    quint8 computer             = 0;
    quint8 team                 = 0;
    quint8 color                = 0;
    quint8 race                 = 32;
    quint8 computerType         = 1;
    quint8 handicap             = 100;
};

struct RoomChatPacket {
    quint8 sender = 0;
    QString text;
    bool isValid = false;
};

class RoomLaunchState
{
public:
    bool isLaunching() const { return m_launching; }
    bool hasGameConnection() const { return m_gameConnection; }
    void begin() { m_launching = true; }

    bool isReplacingSlot() const { return m_replacingSlot; }

    void beginReplace()
    {
        m_replacingSlot = true;
        m_launching = true;
    }

    void confirmHandover()
    {
        m_gameConnection = true;
        m_pendingDisconnect = false;
    }

    // 对局已正式开始：仅结束启动中状态，必须保留 m_gameConnection，避免后续旧虚拟连接断开误判掉线
    void finishLaunch()
    {
        m_launching = false;
        m_pendingDisconnect = false;
    }

    // keepReplaceProtection 为 true 时，槽位替换或已接管的旧连接不能把玩家踢出房间。
    // 返回 true 表示房间连接已经丢失，需要退房。
    bool fail(bool keepReplaceProtection)
    {
        if (keepReplaceProtection && (m_gameConnection || m_replacingSlot)) {
            m_launching = false;
            m_pendingDisconnect = false;
            return false;
        }
        const bool shouldLeave = m_pendingDisconnect && !m_gameConnection;
        reset();
        return shouldLeave;
    }

    bool virtualDisconnected()
    {
        if (m_gameConnection || m_replacingSlot) return false;
        if (m_launching) {
            m_pendingDisconnect = true;
            return false;
        }
        return true;
    }

    void reset()
    {
        m_launching = false;
        m_gameConnection = false;
        m_pendingDisconnect = false;
        m_replacingSlot = false;
    }

private:
    bool m_launching = false;
    bool m_gameConnection = false;
    bool m_pendingDisconnect = false;
    bool m_replacingSlot = false;
};

class RoomManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(quint16 port READ port NOTIFY portChanged)
    Q_PROPERTY(QString host READ host NOTIFY hostChanged)
    Q_PROPERTY(bool hasMap READ hasMap WRITE setHasMap NOTIFY hasMapChanged)
    Q_PROPERTY(QVariantList getGameSlots READ getGameSlots NOTIFY slotUpdated)
    Q_PROPERTY(quint32 serverMapCrc READ serverMapCrc NOTIFY serverMapCrcChanged)
    Q_PROPERTY(bool isWar3Exiting READ isWar3Exiting NOTIFY isWar3ExitingChanged)
    Q_PROPERTY(RoomPhase phase READ phase NOTIFY phaseChanged)
    Q_PROPERTY(bool isInGame READ isInGame WRITE setIsInGame NOTIFY isInGameChanged)
    Q_PROPERTY(bool isInRoom READ isInRoom WRITE setIsInRoom NOTIFY isInRoomChanged)
    Q_PROPERTY(bool isOnHost READ isOnHost WRITE setIsOnHost NOTIFY isOnHostChanged)
    Q_PROPERTY(bool isReplacingSlot READ isReplacingSlot NOTIFY isReplacingSlotChanged)
    Q_PROPERTY(bool isJoining READ isJoining WRITE setIsJoining NOTIFY isJoiningChanged)
    Q_PROPERTY(bool isCreating READ isCreating WRITE setIsCreating NOTIFY isCreatingChanged)
    Q_PROPERTY(bool isLaunching READ isLaunching WRITE setIsLaunching NOTIFY isLaunchingChanged)
    Q_PROPERTY(bool isMapMissing READ isMapMissing WRITE setIsMapMissing NOTIFY isMapMissingChanged)
    Q_PROPERTY(bool isGameRunning READ isGameRunning WRITE setIsGameRunning NOTIFY isGameRunningChanged)
    Q_PROPERTY(bool isLaunchFailed READ isLaunchFailed WRITE setIsLaunchFailed NOTIFY isLaunchFailedChanged)
    Q_PROPERTY(bool isEditingSettings READ isEditingSettings WRITE setIsEditingSettings NOTIFY isEditingSettingsChanged)
    Q_PROPERTY(bool isVersionSwitching READ isVersionSwitching WRITE setIsVersionSwitching NOTIFY isVersionSwitchingChanged)
    Q_PROPERTY(bool isCreateProcessing READ isCreateProcessing WRITE setIsCreateProcessing NOTIFY isCreateProcessingChanged)
    Q_PROPERTY(bool isChatPopupVisible READ isChatPopupVisible WRITE setIsChatPopupVisible NOTIFY isChatPopupVisibleChanged)
    Q_PROPERTY(bool isScorePopupVisible READ isScorePopupVisible WRITE setIsScorePopupVisible NOTIFY isScorePopupVisibleChanged)
    Q_PROPERTY(bool isNetworkConnected READ isNetworkConnected NOTIFY isNetworkConnectedChanged)
    Q_PROPERTY(QString sendName READ sendName WRITE setSendName NOTIFY sendNameChanged)
    Q_PROPERTY(QString sendPassword READ sendPassword WRITE setSendPassword NOTIFY sendPasswordChanged)
    Q_PROPERTY(QString roomName READ roomName WRITE setRoomName NOTIFY roomNameChanged)
    Q_PROPERTY(QString hostName READ hostName WRITE setHostName NOTIFY hostNameChanged)
    Q_PROPERTY(QString userName READ userName WRITE setUserName NOTIFY userNameChanged)
    Q_PROPERTY(JoinSource joinSource READ joinSource WRITE setJoinSource NOTIFY joinSourceChanged)
    Q_PROPERTY(QString selectedMap READ selectedMap WRITE setSelectedMap NOTIFY selectedMapChanged)
    Q_PROPERTY(QString selectedMode READ selectedMode WRITE setSelectedMode NOTIFY selectedModeChanged)
    // DLL 检测到的真实对局模式（ComboBox 不含 NM，但选人视图要以 DLL 为准）
    Q_PROPERTY(QString runtimeMode READ runtimeMode NOTIFY runtimeModeChanged)
    Q_PROPERTY(QString effectiveMode READ effectiveMode NOTIFY effectiveModeChanged)
    Q_PROPERTY(QString selectedServer READ selectedServer WRITE setSelectedServer NOTIFY selectedServerChanged)

    Q_PROPERTY(double launchProgress READ launchProgress WRITE setLaunchProgress NOTIFY launchProgressChanged)
    Q_PROPERTY(QString launchStatusText READ launchStatusText WRITE setLaunchStatusText NOTIFY launchStatusTextChanged)
    Q_PROPERTY(QString transitionMessage READ transitionMessage WRITE setTransitionMessage NOTIFY transitionMessageChanged)

    Q_PROPERTY(QStringList rankCodes READ rankCodes CONSTANT)
    Q_PROPERTY(QStringList rankTitles READ rankTitles CONSTANT)
    Q_PROPERTY(QVariantList rankScoreMap READ rankScoreMap CONSTANT)
    Q_PROPERTY(QStringList rankFullTitles READ rankFullTitles CONSTANT)
    Q_PROPERTY(QVariantMap ladderProfile READ ladderProfile NOTIFY ladderProfileChanged)
    Q_PROPERTY(QVariantMap detailedPlayerStats READ detailedPlayerStats NOTIFY detailedPlayerStatsChanged)
    Q_PROPERTY(QString statsQueryUser READ statsQueryUser NOTIFY statsQueryUserChanged)
    Q_PROPERTY(bool statsLoading READ statsLoading NOTIFY statsLoadingChanged)
    Q_PROPERTY(QString statsError READ statsError NOTIFY statsErrorChanged)

public:
    // 禁止拷贝和赋值
    RoomManager(const RoomManager&) = delete;
    RoomManager& operator=(const RoomManager&) = delete;

    // 获取单例实例
    static RoomManager& instance();

    enum JoinSource {
        Unknown          = 0,
        Launcher         = 1,   // 从 Launcher 游戏列表点击进入
        War3Client       = 2    // 直接在魔兽争霸游戏列表点击进入
    };
    Q_ENUM(JoinSource)          // 使枚举在 QML 中可用

    // 阶段 3：房间状态机唯一相位（由 m_stateLock 保护，经由 transition() 校验白名单迁移）
    enum class RoomPhase {
        Lobby     = 0,          // 大厅空闲
        Creating  = 1,          // 建房中（建房弹窗打开或 /host 进行中）
        Joining   = 2,          // 进房中（PreJoin / 虚拟 W3GS 握手）
        InRoom    = 3,          // 房间大厅等待中
        Launching = 4,          // 启动/加载中（拉起 war3 / 槽位替换 / 读图）
        InGame    = 5           // 正式对局中
    };
    Q_ENUM(RoomPhase)

    static QString phaseToString(RoomPhase phase);
    static bool isAllowedTransition(RoomPhase from, RoomPhase to);
    RoomPhase phase() const;
    bool transition(RoomPhase to, const QString &source);

    // 阶段 3：QML 意图方法（替代 QML 直接写房间阶段属性）
    Q_INVOKABLE void beginCreateRoom();
    Q_INVOKABLE void cancelCreateRoom();
    Q_INVOKABLE void requestStartLaunch(const QString &source = QStringLiteral("QML"));
    Q_INVOKABLE void notifyLaunchStopped(bool failed = false, const QString &source = QStringLiteral("QML"));
    Q_INVOKABLE void notifyEnteredGame(const QString &source = QStringLiteral("QML"));
    Q_INVOKABLE void notifyExitedGame(const QString &source = QStringLiteral("QML"));
    Q_INVOKABLE void confirmEnteredRoom();

    // 天梯段位称号与等级枚举
    enum LadderRankLevel {
        RankNovice      = 0, // 见习新手 (-)
        RankBronze      = 1, // 青铜守护 (D)
        RankSilver      = 2, // 白银先锋 (C)
        RankGold        = 3, // 黄金勇士 (B)
        RankPlatinum    = 4, // 铂金统领 (A)
        RankDiamond     = 5, // 璀璨钻石 (S)
        RankMaster      = 6, // 超凡大师 (SS)
        RankChallenger  = 7  // 最强王者 (SSS)
    };
    Q_ENUM(LadderRankLevel)     // 使段位枚举在 QML 中可用

    QStringList rankCodes() const;
    QStringList rankTitles() const;
    QStringList rankFullTitles() const;
    QVariantList rankScoreMap() const;

    Q_INVOKABLE QString rankCode(int level) const;
    Q_INVOKABLE QString rankTitle(int level) const;
    Q_INVOKABLE int scoreToRankLevel(int score) const;
    Q_INVOKABLE QString rankFullTitle(int level) const;
    Q_INVOKABLE void fetchLadderProfile(const QString &userName = QString());
    /** 打开战绩页并拉取指定玩家完整档案（房间/好友入口统一走此接口） */
    Q_INVOKABLE void viewPlayerStats(const QString &userName);
    /** 拉取单人完整战绩（player_stats.php 签名鉴权）+ 认证状态 */
    Q_INVOKABLE void fetchDetailedPlayerStats(const QString &userName);

    // 阶段 2：当前房间 roomId（跨线程读写统一由 m_stateLock 保护，0 表示无房间或旧端未携带）
    quint32 currentRoomId() const;
    bool isRetiredRoomId(quint32 roomId) const;
    Q_INVOKABLE void setCurrentRoomId(quint32 roomId, const QString &reason = QString(), bool retireOld = true);


    JoinSource                  joinSource() const { return m_joinSource; }
    QMap<quint8, QString>       playerNames() const { QMutexLocker locker(&m_playerNamesMutex); return m_playerNames; }
    QVariantMap                 ladderProfile() const { return m_ladderProfile; }
    QVariantMap                 detailedPlayerStats() const { return m_detailedPlayerStats; }
    QString                     statsQueryUser() const { return m_statsQueryUser; }
    bool                        statsLoading() const { return m_statsLoading; }
    QString                     statsError() const { return m_statsError; }

    bool                        hasGameConnection() const { return m_launchState.hasGameConnection(); }
    bool                        isScorePopupVisible() const { return m_isScorePopupVisible; }
    bool                        isChatPopupVisible() const { return m_isChatPopupVisible; }
    bool                        isCreateProcessing() const { return m_isCreateProcessing; }
    bool                        isVersionSwitching() const { return m_isVersionSwitching; }
    bool                        isNetworkConnected() const { return m_isNetworkConnected; }
    bool                        isLaunching() const { return phase() == RoomPhase::Launching; }
    bool                        isReplacingSlot() const { return m_launchState.isReplacingSlot(); }
    bool                        isEditingSettings() const { return m_isEditingSettings; }
    bool                        isLaunchFailed() const { return m_isLaunchFailed; }
    bool                        isGameRunning() const { return m_isGameRunning; }
    bool                        isWar3Exiting() const { return m_isWar3Exiting; }
    bool                        isMapMissing() const { return m_isMapMissing; }
    bool                        isCreating() const { return phase() == RoomPhase::Creating; }
    bool                        isJoining() const { return phase() == RoomPhase::Joining; }
    bool                        isInGame() const { return phase() == RoomPhase::InGame; }
    bool                        isInRoom() const {
        const RoomPhase p = phase();
        return p == RoomPhase::InRoom || p == RoomPhase::Launching || p == RoomPhase::InGame;
    }
    bool                        isOnHost() const { return m_isOnHost; }
    bool                        hasMap() const { return m_hasMap; }

    double                      launchProgress() const { return m_launchProgress; }
    QString                     launchStatusText() const { return m_launchStatusText; }
    QString                     transitionMessage() const { return m_transitionMessage; }
    Q_INVOKABLE void            setTransitionMessage(const QString &message);

    QString                     selectedServer() const { QReadLocker locker(&m_stateLock); return m_selectedServer; }
    QString                     selectedMode() const { QReadLocker locker(&m_stateLock); return m_selectedMode; }
    QString                     runtimeMode() const { QReadLocker locker(&m_stateLock); return m_runtimeMode; }
    QString                     effectiveMode() const;
    QString                     selectedMap() const { return m_selectedMap; }
    quint32                     serverMapCrc() const { return m_serverMapCrc; }
    QString                     sendName() const { return m_sendName; }
    QString                     sendPassword() const { QReadLocker locker(&m_stateLock); return m_sendPassword; }
    QString                     roomName() const { QReadLocker locker(&m_stateLock); return m_roomName; }
    QString                     hostName() const { QReadLocker locker(&m_stateLock); return m_hostName; }
    QString                     userName() const { QReadLocker locker(&m_stateLock); return m_userName; }
    /** 进入当前房间的本地时刻（用于 /bot 状态中的「创建时间」展示） */
    QDateTime                   roomActiveSince() const { QReadLocker locker(&m_stateLock); return m_roomActiveSince; }
    QString                     host() const { return m_currentHost; }
    quint16                     port() const { return m_currentPort; }
    quint8                      myPid() const { return m_myPid; }

    Q_INVOKABLE void            requestPreJoin(const QString &host, quint16 port, const QString &userName, const QString &hostName, const QString &roomName, const QString &passWord = QString());
    Q_INVOKABLE void            updateGameRoomSettings(const QString &modeAndMap, const QString &roomName, const QString &passWord = "");
    void                        syncConfirmedRoomSettings(const QString &serverRoomName, bool hasPassword);
    void                        clearPendingRoomSettingsPassword();
    Q_INVOKABLE void            createGameRoom(const QString &modeAndMap, const QString &roomName, const QString &passWord = "");
    Q_INVOKABLE void            startWar3(bool success, const QString &errorMsg, const QStringList &playerList);
    Q_INVOKABLE void            switchServerForRoom(const QString &serverName, const QString &fallbackIp);
    Q_INVOKABLE void            processForwardedW3GSPacket(W3GSPacketID id, const QByteArray &payload);
    Q_INVOKABLE void            sendRoomMessage(const QString &message, const QString &target = "");
    Q_INVOKABLE void            joinGameRoom(const QString &roomName, quint16 controlPort);
    Q_INVOKABLE QVariantMap     getPlayerStats(const QString &playerName) const;
    Q_INVOKABLE bool            isPlayerInRoom(const QString &playerName) const;
    Q_INVOKABLE bool            isRoomInCooldown(const QString &roomName);
    Q_INVOKABLE void            requestSwapToSlot(int targetSlotIndex);
    void                        beginWar3Exit(const QString &source);
    void                        endWar3Exit(const QString &source);
    // war3 进程退出：启动阶段（isLaunching 或 120s 保护内且未进对局）留房可重开；否则退房清理。
    // 返回 true 表示已退房清理。
    Q_INVOKABLE bool            handleWar3ProcessExited(const QString &source);
    Q_INVOKABLE int             getPlayerCountdown(int pid) const;
    Q_INVOKABLE int             getPlayerGamePing(int pid) const;
    Q_INVOKABLE bool            verifyMapCrc(quint32 serverCrc);
    Q_INVOKABLE bool            getPlayerReady(int pid) const;
    Q_INVOKABLE QString         getPlayerName(int pid) const;
    Q_INVOKABLE int             getPlayerSlot(int pid) const;
    Q_INVOKABLE void            cleanup(bool force = false);
    Q_INVOKABLE int             getLocalPlayerSlot() const;
    void                        expireLaunchProtection();
    void                        confirmGameConnection();
    void                        finishLaunch(const QString &setFrom = QString());
    void                        beginReplaceSlot(const QString &setFrom = QString());
    Q_INVOKABLE QString         selectedMapName() const;
    Q_INVOKABLE QVariantList    getGameSlots() const;
    Q_INVOKABLE QString         lastRoomName() const;
    Q_INVOKABLE bool            checkGamePathValid();
    Q_INVOKABLE void            requestLeave();
    Q_INVOKABLE void            requestJoin();

    Q_INVOKABLE void            setJoinSource(RoomManager::JoinSource joinSource, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsScorePopupVisible(bool isScorePopupVisible, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsChatPopupVisible(bool isChatPopupVisible, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsCreateProcessing(bool isCreateProcessing, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsVersionSwitching(bool isVersionSwitching, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsNetworkConnected(bool isNetworkConnected, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsEditingSettings(bool isEditingSettings, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsLaunchFailed(bool sLaunchFailed, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsGameRunning(bool isGameRunning, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsMapMissing(bool isMapMissing, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsLaunching(bool isLaunching, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsCreating(bool isCreating, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsJoining(bool isJoining, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsInRoom(bool inRoom, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsInGame(bool inGame, const QString &setFrom = "QML");
    Q_INVOKABLE void            setIsOnHost(bool onHost, const QString &setFrom = "QML");

    Q_INVOKABLE void            setLaunchProgress(double progress, const QString &setFrom = "QML");
    Q_INVOKABLE void            setLaunchStatusText(const QString &statusText, const QString &setFrom = "QML");

    Q_INVOKABLE void            setSelectedServer(const QString &selectedServer, const QString &setFrom = "QML");
    Q_INVOKABLE void            setSelectedMode(const QString &selectedMode, const QString &setFrom = "QML");
    Q_INVOKABLE void            setSelectedMap(const QString &selectedMap, const QString &setFrom = "QML");
    Q_INVOKABLE void            setSendName(const QString &name, const QString &setFrom = "QML");
    Q_INVOKABLE void            setSendPassword(const QString &passWord, const QString &setFrom = "QML");
    Q_INVOKABLE void            setRoomName(const QString &name, const QString &setFrom = "QML");
    Q_INVOKABLE void            setHostName(const QString &name, const QString &setFrom = "QML");
    Q_INVOKABLE void            setUserName(const QString &name, const QString &setFrom = "QML");
    Q_INVOKABLE void            setGameMode(const QString &mode, const QString &setFrom = "QML");
    Q_INVOKABLE void            clearRuntimeMode(const QString &setFrom = "QML");
    Q_INVOKABLE void            setServerMapCrc(quint32 crc, const QString &setFrom = "QML");
    Q_INVOKABLE void            setHasMap(bool hasMap, const QString &setFrom = "QML");
    Q_INVOKABLE void            updateHostByPid(int pid);
    Q_INVOKABLE void            sendCreateRoomCommand();
    Q_INVOKABLE void            updateOnHostStatus();

    void                        processW3GSPacket(W3GSPacketID id, const QByteArray &payload);
    void                        logReadyStatesTree(const QVariantMap &readyStates);

signals:
    void                        isInRoomChanged(bool isInRoom);
    void                        isInGameChanged(bool isInGame);
    void                        isOnHostChanged(bool isOnHost);
    void                        isJoiningChanged(bool isJoining);
    void                        isCreatingChanged(bool isCreating);
    void                        isWar3ExitingChanged(bool isWar3Exiting);
    void                        isLaunchingChanged(bool isLaunching);
    void                        isReplacingSlotChanged(bool isReplacingSlot);
    void                        isMapMissingChanged(bool isMapMissing);
    void                        isGameRunningChanged(bool isGameRunning);
    void                        isLaunchFailedChanged(bool isLaunchFailed);
    void                        isEditingSettingsChanged(bool isEditingSettings);
    void                        isNetworkConnectedChanged(bool isNetworkConnected);
    void                        isVersionSwitchingChanged(bool isVersionSwitching);
    void                        isCreateProcessingChanged(bool isCreateProcessing);
    void                        isChatPopupVisibleChanged(bool isChatPopupVisible);
    void                        isScorePopupVisibleChanged(bool isScorePopupVisible);

    void                        launchProgressChanged(double progress);
    void                        launchStatusTextChanged(const QString &statusText);
    void                        transitionMessageChanged(const QString &message);

    void                        roomSettingsUpdated(const QString &roomName, bool hasPassword);
    void                        selectedServerChanged(const QString &selectedServer);
    void                        sendPasswordChanged(const QString &newPassword = "");
    void                        selectedModeChanged(const QString &selectedMode);
    void                        runtimeModeChanged(const QString &runtimeMode);
    void                        effectiveModeChanged(const QString &effectiveMode);
    void                        selectedMapChanged(const QString &selectedMap);
    void                        sendNameChanged(const QString &newName = "");
    void                        roomNameChanged(const QString &newName = "");
    void                        hostNameChanged(const QString &newName = "");
    void                        userNameChanged(const QString &newName = "");
    void                        hasMapChanged(bool hasMap);
    void                        serverMapCrcChanged();

    void                        slotUpdated();
    void                        disconnected();
    void                        switchToSetPath();
    void                        playerStatsUpdated();
    void                        networkDisconnected();
    void                        switchToTargetVersion();
    void                        createRoomCommandSent();
    void                        unhostCommandConfirmed();
    void                        portChanged(quint16 port);
    void                        hostChanged(const QString &host);
    void                        statusChanged(const QString &msg);
    void                        rejoinRejected(quint32 remainingMs);
    void                        matchCancelled(int matchId, int reason);
    void                        clearGameState(const QString &roomName = "");
    void                        roomJoined(bool success, const QString &msg);
    void                        hostCommandReceived(const QString &fullText);
    void                        systemMessageReceived(const QString &message);
    void                        serverErrorReceived(int code, const QString &msg);
    void                        roomCreatedSuccessfully(bool isMigration = false);
    void                        joinSourceChanged(RoomManager::JoinSource joinSource);
    void                        roomHostChanged(bool isMe, const QString &newHostName);
    void                        mapVerifyFailed(const QString &message, int errorCode);
    void                        roomJoinedFailed(const QString &reason, int errorCode);
    void                        roomCreatedFailed(const QString &reason, int errorCode);
    void                        matchStatus(int elapsedSec, int searchRadius, int score);
    void                        registrationStatusChanged(bool success, const QString &details);
    void                        startWar3Received(bool success, QString errorMsg, QStringList playerList);
    void                        showMessage(const QString &message, int type = 0, bool pathAnimation = false);
    void                        roomServerSwitchCompleted(bool success, const QString &serverName, const QString &error);
    void                        matchFound(int matchId, const QString &mode, const QString &playerNames, int acceptSeconds);
    void                        matchAssigned(const QString &roomName, const QString &password, const QString &hostAddress, int hostPort, const QString &mode);
    void                        matchResultReceived(int matchId, int winnerTeam, int durationSec, const QVariantList &players);
    void                        ladderProfileChanged();
    void                        detailedPlayerStatsChanged();
    void                        statsQueryUserChanged();
    void                        statsLoadingChanged();
    void                        statsErrorChanged();
    /** QML：切到战绩 Tab（mainWindow 监听） */
    void                        viewPlayerStatsRequested(const QString &userName);
    void                        roomSettingsUpdateFailed(const QString &reason, int errorCode);
    void                        phaseChanged(RoomManager::RoomPhase from, RoomManager::RoomPhase to);

private slots:
    void                        onConnected();
    void                        onReadyRead();
    void                        onDisconnected();
    void                        onAppQuitCleanup();
    void                        onMapCheckTimeout();
    void                        onNetworkDisconnected();
    void                        onUnhostResponseReceived();
    void                        onError(QAbstractSocket::SocketError err);
    void                        onStatsReplyFinished(QNetworkReply *reply);
    void                        onDetailedStatsReplyFinished(QNetworkReply *reply);
    void                        onUserStatusReplyFinished(QNetworkReply *reply);
    void                        onGamePingsReceived(const QVariantMap &pings);
    void                        onHostCommandReceived(const QString &fullText);
    void                        onBotChanged(GlobalConfig::ServerName serverName);
    void                        onRoomReadyStatesReceived(const QVariantMap &readyStates);

private:
    explicit RoomManager(QObject *parent = nullptr);
    ~RoomManager();

    void                        sendW3GSPacket(W3GSPacketID id, const QByteArray &payload);
    void                        handleIncomingAction(const QByteArray &payload);
    void                        handlePlayerSlotInfo(const QByteArray &payload);
    void                        handleCountdownStart(const QByteArray &payload);
    void                        handleSlotInfoJoin(const QByteArray &payload);
    void                        handlePlayerLoaded(const QByteArray &payload);
    void                        handleCountdownEnd(const QByteArray &payload);
    void                        handlePlayerLeft(const QByteArray &payload);
    void                        parsePlayerInfo(const QByteArray &payload);
    void                        handleMapCheck(const QByteArray &payload);

    void                        fetchPlayersStats();
    void                        retireRoomIdLocked(quint32 oldRoomId);
    QByteArray                  createJoinPayload(const QString &name);
    RoomChatPacket              parseRoomChatPacket(const QByteArray &payload);

    bool                        m_isScorePopupVisible = false;
    bool                        m_isChatPopupVisible  = false;
    bool                        m_isCreateProcessing  = false;
    bool                        m_isVersionSwitching  = false;
    bool                        m_isNetworkConnected  = false;
    bool                        m_isEditingSettings   = false;
    bool                        m_isVerifyingMap      = false;
    bool                        m_isLaunchFailed      = false;
    bool                        m_isGameRunning       = false;
    bool                        m_isWar3Exiting       = false;
    bool                        m_isMapMissing        = false;
    RoomLaunchState             m_launchState;
    bool                        m_isOnHost            = false;
    bool                        m_hasMap              = false;
    QString                     m_mapName;
    QString                     m_userName;
    QString                     m_sendName;
    QString                     m_sendPassword;
    QString                     m_pendingRoomSettingsPassword;
    QString                     m_roomName;
    QString                     m_hostName;
    QString                     m_currentHost;
    quint16                     m_currentPort;
    QString                     m_pendingHost;
    quint16                     m_pendingPort;
    QString                     m_pendingCommand;
    QTcpSocket                  *m_vSocket;
    mutable QReadWriteLock      m_stateLock;
    QVector<GameSlot>           m_gameSlots;
    mutable QMutex              m_playerNamesMutex;
    QMap<quint8, QString>       m_playerNames;
    QNetworkAccessManager       *m_networkMgr;
    QVariantMap                 m_statsCache;
    QVariantMap                 m_ladderProfile;
    QVariantMap                 m_detailedPlayerStats;
    QString                     m_statsQueryUser;
    QString                     m_statsError;
    bool                        m_statsLoading = false;
    int                         m_statsPendingReplies = 0;
    QVariantMap                 m_gamePings;
    QVariantMap                 m_playerReadyStates;
    QString                     m_lastLeftRoomName;
    QString                     m_lastRoomName;
    qint64                      m_lastLeaveTime      = 0;
    quint32                     m_serverMapCrc       = 0;
    quint8                      m_myPid              = 0;

    QString                     m_selectedServer     = "CN1";
    QString                     m_selectedMode       = "AP";
    QString                     m_runtimeMode;                          // DLL IPC 校准后的真实模式，可为空
    QString                     m_selectedMap        = "DotA v6.83d.w3x";
    JoinSource                  m_joinSource         = Unknown;
    double                      m_launchProgress     = 0.0;
    QString                     m_launchStatusText   = tr("开始游戏");
    QString                     m_transitionMessage;
    /** 放在成员末尾，避免插入中间改变其它成员偏移导致未全量重编崩溃 */
    QDateTime                   m_roomActiveSince;
    QTimer                      *m_mapCheckTimer     = nullptr;
    QTimer                      *m_swapSelfTimer     = nullptr;
    quint32                     m_currentRoomId      = 0;
    QVector<quint32>            m_retiredRoomIds;
    RoomPhase                   m_phase              = RoomPhase::Lobby;
};

Q_DECLARE_METATYPE(RoomManager::JoinSource)
Q_DECLARE_METATYPE(RoomManager::RoomPhase)
#endif
