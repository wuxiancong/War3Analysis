#ifndef BOTMANAGER_H
#define BOTMANAGER_H

#include <QPair>
#include <QQueue>
#include <QSet>
#include <QObject>
#include <QVector>
#include <QMetaType>
#include <QSettings>
#include <QJsonArray>
#include <QJsonDocument>

#include "bot.h"
#include "client.h"
#include "netmanager.h"

enum CommandFlag : quint8 {
    Flag_Unknown                = 0,
    Flag_UserActive             = 1,

    // --- 离开房间相关细分 ---
    Flag_IpcLeave               = 2, // 游戏内 DLL 触发离开
    Flag_QmlLeave               = 3, // QML 用户点击“离开/返回大厅”按钮
    Flag_QmlLeaveKeyEsc         = 4, // QML 房间内按 Esc 快捷键离开

    // --- 房主解散相关细分 ---
    Flag_IpcUnhost              = 5, // 游戏内 DLL 触发解散
    Flag_QmlUnhost              = 6, // QML 房主主动点击按钮解散 (空房离开)
    Flag_QmlUnhostKeyEsc        = 7, // QML 房主按 Esc 快捷键解散 (空房离开)

    // --- 异常与自动化场景 ---
    Flag_QmlCreateCancelBtn     = 8, // QML 用户在建房弹窗中点击取消按钮
    Flag_QmlCreateCancelEsc     = 9, // QML 用户在建房弹窗中按 Esc 关闭
    Flag_QmlTimeoutRollback     = 10,// QML 10秒建房/进房安全定时器超时触发回滚解散
    Flag_QmlNetworkDisconnect   = 11,// QML 监听到网络断开触发的回滚解散
    Flag_QmlMapVerifyFail       = 12,// QML 地图校验失败触发退出

    // --- 进程与引擎生命周期 ---
    Flag_War3ProcessExit        = 13,// 魔兽进程退出/崩溃
    Flag_War3MenuBack           = 14,// 游戏菜单返回
    Flag_LaunchFailed           = 15 // 拉起游戏失败
};

struct LaunchSnapshot {
    QString roomName;
    qint64  captureTime;
    QHash<QString, QString> userToClientIdMap;
};

class BotManager : public QObject
{
    Q_OBJECT
public:
    static BotManager *instance();
    static quint32 getCurrentOsThreadId();
    static QString commandFlagToString(quint8 flag);
    static QString makeErrorTraceTag(const quint8 flag, const QString &command, quint64 timestamp = 0,
                                     const QString &description = QString());
    BotManager(const BotManager&) = delete;
    BotManager& operator=(const BotManager&) = delete;

    const QVector<QPointer<Bot>> &getAllBots() const;
    const QVector<QPointer<Bot>> &getIdleBots() const;
    const QVector<QPointer<Bot>> &getBusyBots() const;

    void cleanup();
    void cleanupGhostBots();
    void cleanupGhostRooms();
    void connectAllBotsToHost();
    void processNextRegistration();
    void setControlPort(const quint16 port);
    void connectBotToHost(QPointer<Bot> bot);
    bool isRoomExist(const QString &roomName);
    quint32 loadMoreBots(const quint32 count);
    void clearLaunchSnapshot(const QString &roomName);
    bool isGhostBot(QPointer<Bot> bot, quint64 now) const;
    void addBot(const QString &userName, const QString &passWord);
    bool isUserTrulyInGame(const QString &clientId, QPointer<Bot> &outBot);
    void handleReplaceSlot(const QString &clientId, const QString &userName);
    void initializeBots(const quint32 initialCount, const QString &configPath);
    /** war3bot.ini [bots] debug_mode：允许人数不足开局；结算仍须正规 5v5/SOLO */
    bool isRunningDebugMode() const { return m_isRunningDebugMode; }
    bool isGhostRoom(QPointer<Bot> bot, const QString &mappedName, quint64 now) const;
    QString getClientIdFromSnapshot(const QString &roomName, const QString &userName);
    QPointer<Bot> findBotByRoomName(const QString &roomName, const bool onlyOccupied = true);
    QPointer<Bot> findBotByHostName(const QString &hostName, const bool onlyOccupied = true);
    QPointer<Bot> getBotByBotUserName(const QString &userName, const bool onlyOccupied = true);
    QPointer<Bot> findBotByOwnerClientId(const QString &clientId, const bool onlyOccupied = true);
    QPointer<Bot> findBotByOwnerUserName(const QString &userName, const bool onlyOccupied = true);
    QPointer<Bot> findBotByMemberClientId(const QString &clientId, const bool onlyOccupied = true);
    QPointer<Bot> findBotByMemberUserName(const QString &userName, const bool onlyOccupied = true);
    bool createBotAccountFilesIfNotExist(const bool allowAutoGenerate, const int targetListNumber);
    void handleStartWar3(const QString &clientId, const QString &userName, const QString &roomName);
    Client *getClientByRoomOrHost(const QString &roomName, const QString &hostName, bool &foundByRoom);
    void dissolveMatchRoom(const QString &roomName, const QString &hostClientId, const QString &hostName);
    QPointer<Bot> cleanupUserGhostSession(const QString &clientId, const QString &userName, const quint8 flag);
    void handleHostCommand(const QString &clientId, const QString &userName, const QString &text, const quint8 flag);
    void handleDesignatedAction(const QString &clientId, const QString &userName, const quint8 actionId, const QString &data, const quint32 dataSize);
    bool addBotAndCreateGame(const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, const CommandSource commandSource, const bool isSolo = false, const QString &passWord = "");
    bool selectBotAndCreateGame(const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, const CommandSource commandSource, const bool isSolo = false, const QString &passWord = "");
    
public slots:
    void onBotSocketError(QPointer<Bot> bot, const QAbstractSocket::SocketError error, const QString &errorString, const QString &userName, const QString &clientId, const QString &hostName, const QString &roomName, const Protocol::BotState botState, bool needRemove, bool taskInterrupted, const QString &taskOwnerClientId, quint16 generation, const QStringList &memberClientIds);
    void onBotAddressAndPortChanged(QPointer<Bot> bot, const Protocol::BotState botState, const QString &roomName, const QString &hostName, const QString &userName, const QString &threadName, const QString &threadCode, const QString &address, const quint16 port, const bool isLocal = false);
    void onBotVisualHostLeft(QPointer<Bot> bot, const QHash<quint8, PlayerData> &players, const QString &clientId, const QString &hostName, const QString &roomName, const QString &newClientId, const QString &newHostName, const quint8 &newHostPid, const bool needRemove, quint16 generation);
    void onBotGameCreateSuccess(QPointer<Bot> bot, const bool isHotRefresh, const quint16 controlPort, const quint32 serverMapCrc, const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, const CommandSource commandSource, quint16 generation);
    void onBotGameCreateFail(QPointer<Bot> bot, const GameCreationStatus gameCreationStatus, const Protocol::ErrorCode errorCode, const QString &reason, const QString &clientId, const QString &hostName, const QString &roomName, const bool needRemove, quint16 generation);
    void onBotCooldownCheckCompleted(QPointer<Bot> bot, const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, const quint8 flag, const bool success);
    void onBotRoomHostChanged(QPointer<Bot> bot, const QHash<quint8, PlayerData> &players, const quint8 heirPid, const quint8 botPid, const QString &oldClientId, const QString &oldHostName, const bool needResponse, quint16 generation);
    void onBotStateChanged(QPointer<Bot> bot, const Protocol::BotState oldState, const Protocol::BotState newState, const QString &userName, const QString &threadName, const QString &threadCode, const quint16 port);
    void onBotGameStateChanged(QPointer<Bot> bot, Protocol::GameState oldState, Protocol::GameState newState, const QStringList &clientIds, const QString &clientId, const QString &roomName, const QString &hostName, quint16 generation);
    void onBotGameLoadedSelf(QPointer<Bot> bot, const quint8 pid, const QString &clientId, const QHash<quint8, PlayerData> &players, const QString &hostName, const QString &roomName, const bool needResponse, quint16 generation);
    void onBotDesignatedActionReceived(QPointer<Bot> bot, const quint8 actionId, const quint8 pid, const QString &playerName, const quint32 interval, const QString &data, const QStringList &clientIds);
    void onBotPlayerInRoomCheckCompleted(QPointer<Bot> bot, const QString &clientId, const QString &userName, const QString &text, quint8 flag, bool inRoom, const QString &roomName);
    void onBotStartLagFinished(QPointer<Bot> bot, const QHash<quint8, PlayerData> &players, const QString &userName, const QString &roomName, const QString &gameMode);
    void onBotCommandReceived(const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, quint8 flag, quint32 roomId = 0);
    void onBotRoomPingReceived(const QHostAddress &address, quint16 port, const QString &identifier, quint64 probeId, PingSearchMode mode = ByHostName);
    void onBotGameCancelled(QPointer<Bot> bot, const QString &clientId, const QString &hostName, const QString &roomName, const QStringList &clientIds, quint16 generation);
    void onBotHostJoinedGame(QPointer<Bot> bot, const QString &clientId, const QString &hostName, const quint64 joinedTime, const bool needResponse);
    void onBotDisconnected(QPointer<Bot> bot, const QString &clientId, const QString &hostName, const QString &roomName, const bool needRemove, quint16 generation, const QStringList &memberClientIds);
    void onBotGamePingsUpdated(QPointer<Bot> bot, const QVariantMap &outPings, const QSet<QString> &clientIds, const QString &clientId);
    void onBotAuthenticationFailed(QPointer<Bot> bot, const QString &botUserName, const QString &botPassWord, const QString &reason);
    void onBotGameListResponse(QPointer<Bot> requesterBot, const QStringList &roomNames, quint32 responseCount, bool authoritative);
    void onBotLaunchSnapshotCaptured(QPointer<Bot> bot, const QString &roomName, const QHash<QString, QString> &userToClientIdMap);
    void onBotPlayerTransitioned(QPointer<Bot> bot, const quint8 pid, const QString &clientId, const QString &playerName);
    void onBotMapLoadSuccess(QPointer<Bot> bot, const QString &mapPath, const QString &mapName, const quint32 mapCRC);
    void onBotReadyStateChanged(QPointer<Bot> bot, const QVariantMap &outReadyData, const QSet<QString> &clientIds);
    void onBotProtectionTimeout(QPointer<Bot> bot, const QHash<quint8, PlayerData> &players, const quint8 botPid);
    void onBotProtectionTick(QPointer<Bot> bot, const quint8 remaining, const QStringList &clientIds);
    void onBotGameStarting(QPointer<Bot> bot, const QString &roomName, const QStringList &clientIds, quint16 generation);
    void onBotGameStarted(QPointer<Bot> bot, const QString &roomName, const QStringList &clientIds, quint16 generation);
    void onBotRejoinRejected(QPointer<Bot> bot, const QString &clientId, const quint32 remainingMs);
    void onBotPlayerJoined(QPointer<Bot> bot, const QString &clientId, const QString &userName, quint16 generation);
    void onBotPlayerLeft(QPointer<Bot> bot, const QString &clientId, const QString &userName, quint16 generation);
    void onBotPlayerCountChanged(QPointer<Bot> bot, const int count);
    void onBotClientSetupCompleted(QPointer<Bot> bot);
    void onBotClientExpired(const QString &clientId);
    void onBotAccountCreated(QPointer<Bot> bot);
    void onBotAuthenticated(QPointer<Bot> bot);
    void onBotEnteredChat(QPointer<Bot> bot);
    void onBotPeriodicCheck();
    void onBotDestroyed();

signals:
    void createGame(QPointer<Bot> targetBot, quint16 generation, const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, CommandSource commandSource, const bool isSolo, const QString &botDisplayName, const QString &passWord);
    void checkCooldown(const Client *targetClient, const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, const quint8 flag);
    void designatedAction(const Client *targetClient, const QString &clientId, const QString &userName, const quint8 actionId, const QString &data, const quint32 dataSize);
    void botStateChanged(const Protocol::BotState botState, const QString &username, const QString &threadName, const QString &threadCode, const quint16 port);
    void botPortChanged(const Protocol::BotState botState, const QString &username, const QString &threadName, const QString &threadCode, const quint16 port);
    void startGame(const Client *targetClient, const QString &clientId, const QString &userName, const QString &roomName, const bool isRunningDebugMode);
    void disconnectPlayer(const Client *targetClient, const QString &clientId, quint8 pid, const QString &userName, const DisconnectFlag disconnectFlag);
    void checkPlayerInRoom(const Client *targetClient, const QString &clientId, const QString &userName, const QString &text, quint8 flag);
    void resetGame(QPointer<Bot> targetBot, const bool disconnectFlag, const QString &reason = "", const bool isForceReset = false);
    void swapSlots(const Client *targetClient, const QString &clientId, const QString &userName, const int slot1, const int slot2);
    void updateRoomSettings(const Client *targetClient, const QString &roomName, const QString &passWord, const QString &gameMode);
    void setReadyState(const Client *targetClient, const QString &clientId, const QString &userName, const bool isReady);
    void kickPlayer(const Client *targetClient, const QString &clientId, const QString &userName, const QString &text);
    // 房间槽位管理：/close /open /hold /comp（电脑）/rban（封禁）。2026-11-25 Launcher 槽位右键菜单
    void roomSlotCommand(const Client *targetClient, const QString &clientId, const QString &userName, const QString &command, const QString &text);
    void rejectCommandWithNotice(const Client *targetClient, const QString &clientId, const QString &command);
    void rejectUnhostWithNotice(const Client *targetClient, const QString &clientId, const QString &userName);
    void alreadyInGame(const Client *targetClient, const QString &clientId, const QString &userName);
    void swapSelfSlot(const Client *targetClient, const QString &clientId, const QString &userName);
    void replaceSlot(const Client *targetClient, const QString &clientId, const QString &userName);
    void connectToHost(QPointer<Bot> targetBot, const QString &server, const quint16 port);
    void unhost(QPointer<Bot> targetBot, const QString &clientId, const QString &userName);
    void setGameTickInterval(const Client *targetClient, const quint16 value);
    void showInformation(const QString &userName, const QString &information);
    void massDisconnectDetected(int disconnectedCount, const QString &reason);
    void threadAssigned(const QString &userName, const quint32 threadId);
    void requestAudit(QPointer<Bot> targetBot, const quint32 index);
    void gameListUpdated(const QVector<GameListInfo> &gameList);
    void queryGameTickInterval(const Client *targetClient);
    void getGameCreateInfo(const Client *targetClient);
    void sendBnetKeepAlive(const Client *targetClient);
    void resetGameCreateInfo(QPointer<Bot> targetBot);
    void updateGameList(const Client *targetClient);
    void resetPendingTask(QPointer<Bot> targetBot);
    void controlPortChanged(const quint16 port);
    void setupClient(QPointer<Bot> targetBot);
    void setIdle(QPointer<Bot> targetBot);

private:
    struct PendingGameRequest {
        QString clientId;
        QString hostName;
        QString roomName;
        QString gameMode;
        CommandSource commandSource;
        bool isSolo;
        QString passWord;
    };

    enum class PlayerRole : quint8 {
        None   = 0,
        Member = 1,
        Owner  = 2
    };

    struct PlayerSession {
        QString clientId;
        QString userName;          // 原始大小写
        QPointer<Bot> bot;
        quint16 roomGeneration = 0;
        PlayerRole role        = PlayerRole::None;
    };

    enum class GhostRoomKind : quint8 {
        None      = 0,
        WholeRoom = 1,
        StaleKey  = 2
    };

    GhostRoomKind classifyGhostRoom(QPointer<Bot> bot, const QString &mappedName, quint64 now) const;
    static QString makeSessionKey(const QString &clientId, const QString &lowerUserName);
    void bindOwner(QPointer<Bot> bot, const QString &clientId, const QString &userName, const QString &roomName, const QString &where);
    void bindMember(QPointer<Bot> bot, const QString &clientId, const QString &userName, const QString &where);
    bool unbindPlayer(const QString &clientId, const QString &userName, QPointer<Bot> expectedBot, quint16 expectedGen, const QString &where);
    void unbindRoom(QPointer<Bot> bot, quint16 expectedGen, const QString &roomName, const QString &where);
    void renameRoom(QPointer<Bot> bot, const QString &oldRoomName, const QString &newRoomName);
    void clearAllSessions();
    void syncPlayerStateForRoom(const QString &clientId, QPointer<Bot> expectedBot, quint16 expectedGen,
                                PlayerState newState, const QString &roomName = QString(),
                                const QString &hostName = QString(), bool unlockCreating = false) const;

    void proceedWithHostCreation(const QString &clientId, const QString &userName, const QString &text, quint8 flag);
    bool getBotFromJsonFiles(QString &botUserName, QString &botPassWord);
    bool checkBotClient(QPointer<Bot> bot, const QString &context);
    bool checkBotExists(QPointer<Bot> bot, const QString &context);
    bool isStaleRoomEvent(QPointer<Bot> bot, quint16 generation, const QString &where) const;
    bool cancelPendingGameRequest(const QString &clientId);
    void rejectPendingGameRequests(const QString &reason);
    void setupBotConnections(QPointer<Bot> bot);
    void dispatchPendingGameRequests();
    void ensureIdleBotCapacity();
    QString generateRandomPassword(int length);
    QString toLeetSpeak(const QString &input);
    QString generateUniqueUsername();
    QChar randomCase(QChar c);

public:
    QVector<QPointer<Bot>>                  m_bots;
    QVector<QPointer<Bot>>                  m_idleBots;
    QVector<QPointer<Bot>>                  m_busyBots;
    QHash<QThread*, quint32>                m_threadIds;
    QString                                 m_targetServer;
    quint16                                 m_targetPort                  = 6112;

private:
    explicit BotManager(QObject *parent = nullptr);
    ~BotManager();

    QString                                 m_botDisplayName              = "CC.Dota.XXX";
    QStringList                             m_allAccountFilePaths;
    QStringList                             m_newAccountFilePaths;
    QQueue<QPair<QString, QString>>         m_registrationQueue;
    QQueue<PendingGameRequest>              m_pendingGameRequests;
    QSet<quint32>                           m_initializingBotIds;
    Client                                  *m_tempRegistrationClient     = nullptr;

    QList<qint64>                           m_recentDisconnectTimestamps;
    qint64                                  m_lastMassDisconnectAlertTime = 0;

    int                                     m_currentFileIndex            = 0;
    quint32                                 m_currentAccountIndex         = 0;
    quint32                                 m_initialLoginCount           = 0;
    quint32                                 m_totalRegistrationCount      = 0;
    quint32                                 m_globalBotIdCounter          = 1;
    bool                                    m_isMassRegistering           = false;
    bool                                    m_isRunningDebugMode          = false;

    QString                                 m_configPath;
    quint16                                 m_controlPort                 = 0;
    int                                     m_threadCount                 = 4;
    QVector<QThread*>                       m_workerThreads;

    QHash<QString, LaunchSnapshot>          m_activeLaunchGames;

    QHash<QString, qint64>                  m_lastHostTime;
    QHash<QString, CommandInfo>             m_commandInfos;

    // 玩家会话唯一权威表（由 m_botMapLock 保护）
    mutable QReadWriteLock                  m_botMapLock;
    QHash<QString, PlayerSession>           m_sessions;       // sessionKey(clientId 或 @user:<lower>) -> PlayerSession
    QHash<QString, QString>                 m_sessionByUser;  // userName.toLower() -> sessionKey
    QHash<QString, QPointer<Bot>>           m_roomNameToBot;  // roomName.toLower() -> Bot
};

#endif // BOTMANAGER_H
