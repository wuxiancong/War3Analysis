#ifndef BOT_H
#define BOT_H

#include <atomic>

#include <QString>
#include <QObject>
#include <QPointer>
#include <QDateTime>

#include "client.h"
#include "protocol.h"

class Bot;
class BotManager;
class NetManager;

// === 1. 挂起任务结构体 ===
struct PendingTask {
    QPointer<Bot> targetBot = nullptr;
    bool    hasTask         = false;
    quint16 generation      = 0;
    qint64  requestTime     = 0;
    QString hostName;
    QString clientId;
    QString roomName;
    QString passWord;
    QString gameMode;
    bool    isSolo          = false;
    QString displayName;
    CommandSource commandSource;
};

// === 2. 指令信息结构体 ===
struct CommandInfo {
    QString text;
    QString clientId;
    quint32 botId;
    qint64 timestamp;
};

// === 3. 信号审计结构体 ===
struct SignalAudit {
    quint32 physicalLinks       = 0;
    quint32 triggerCount        = 0;
};

class Bot : public QObject {
    Q_OBJECT
public:
    explicit Bot(quint32 id, QString userName, QString passWord);
    ~Bot();

    quint32 id;
    quint16 port;
    quint32 botPid;

    QString userName;
    QString passWord;

    QString newClientId;
    QString newHostName;

    QString oldClientId;
    QString oldHostName;

    BotState state;
    GameState gameState;

    PendingTask pendingTask;

    Client *client = nullptr;

    QString assignedThreadName;
    QString assignedThreadCode;

    quint64 authenticatedStartTime = 0;
    quint64 lastBnetKeepAliveTime  = 0;
    quint64 finishingStartTime     = 0;
    quint64 firstResetGameTime     = 0;
    quint64 allocatedRamBytes      = 0;
    quint32 activeOperations       = 0;
    quint32 osThreadId             = 0;
    int     m_reconnectAttempts    = 0;
    bool    m_reconnectPending     = false;
    static constexpr int MAX_RECONNECT_DELAY_MS = 30000;

    QString displayName = "CC.Dota.XXX";

    QString lastGameCreateFailReason;
    ErrorCode lastGameCreateFailErrorCode = ERR_UNKNOWN;

    CommandSource commandSource = From_Server;
    GameCreateInfo gameCreateInfo;
    std::atomic<quint16> roomGeneration{0};

    quint16 currentRoomGeneration() const { return roomGeneration.load(std::memory_order_acquire); }
    static quint32 makeRoomId(quint32 botId, quint16 generation);
    quint32 currentRoomId() const { return makeRoomId(id, currentRoomGeneration()); }
    quint16 advanceRoomGeneration() {
        quint16 next = static_cast<quint16>(roomGeneration.load(std::memory_order_relaxed) + 1);
        if (next == 0) {
            next = 1; // 跳过 0，兼容阶段 2 roomId = (botId << 16) | generation
        }
        roomGeneration.store(next, std::memory_order_release);
        return next;
    }

    bool pendingRemoval = false;
    bool pendingDisconnectFlag = false;
    QString pendingRemovalReason = "None";

    static QString gameStateToString(const GameState gameState);
    static QString botStateToString(const BotState botState);
    static QString ramUsageToString(const quint64 ramUsage);

    void afterConnected();
    void afterEnteredChat();
    void afterAuthenticated();
    void afterPlayerCountChanged(const quint8 count);
    void afterPlayerLeft(const QString &clientId, const QString &userName);
    void afterPlayerJoined(const QString &clientId, const QString &userName);
    void afterRejoinRejected(const QString &clientId, const quint32 remainingMs);
    void afterGameStarted(const QString &roomName, const QStringList &clientIds);
    void afterGameStarting(const QString &roomName, const QStringList &clientIds);
    void afterProtectionTick(const quint8 remaining, const QStringList &clientIds);
    void afterProtectionTimeout(const QHash<quint8, PlayerData> &players, const quint8 botPid);
    void afterMapLoadSuccess(const QString &mapPath, const QString &mapName, const quint32 mapCRC);
    void afterPlayerTransitioned(const quint8 pid, const QString &clientId, const QString &playerName);
    void afterLaunchSnapshotCaptured(const QString &roomName, const QHash<QString, QString> &userToClientIdMap);
    void afterAuthenticationFailed(const QString &botUserName, const QString &botPassWord, const QString &reason);
    void afterReadyStateChanged(const QVariantMap &inReadyData, QVariantMap &outReadyData, QSet<QString> &clientIds);
    void afterDisconnected(const QString &clientId, const QString &hostName, const QString &roomName, bool &needRemove);
    void afterHostJoinedGame(const QString &clientId, const QString &hostName, const quint64 joinedTime, bool &needResponse);
    void onBotLogin(QPointer<Bot> targetBot, const QString &userName, const QString &passWord, const QString &server, quint16 port);
    void afterGameCancelled(const QString &clientId, const QString &hostName, const QString &roomName, const QStringList &clientIds);
    void afterGamePingsUpdated(const QHash<quint8, quint32> &inPings, QVariantMap &outPings, QSet<QString> &clientIds, const QString &clientId);
    void afterStartLagFinished(const QHash<quint8, PlayerData> &players, const QString &userName, const QString &roomName, const QString &gameMode);
    void extracted(const QString &clientId, const QString &userName,
                   const QString &text, quint8 &flag, bool &inRoom,
                   const QString &roomName);
    void afterPlayerInRoomCheckCompleted(const QString &clientId,
                                         const QString &userName,
                                         const QString &text, quint8 flag,
                                         bool inRoom, const QString &roomName);
    void afterRoomHostChanged(QHash<quint8, PlayerData> &players, const quint8 heirPid, quint8 &botPid, QString &oldClientId, QString &oldHostName, bool &needResponse);
    void afterGameLoadedSelf(const quint8 pid, const QString &clientId, const QHash<quint8, PlayerData> &players, const QString &hostName, const QString &roomName, bool &needResponse);
    void afterCooldownCheckCompleted(const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, const quint8 flag, const bool success);
    void afterGameStateChanged(const GameState &oldState, const GameState &newState, const QStringList &clientIds, const QString &clientId, const QString &roomName, const QString &hostName);
    void afterGameCreateFail(const GameCreationStatus gameCreationStatus, ErrorCode &errorCode, QString &reason, const QString &clientId, const QString &hostName, const QString &roomName, bool &needRemove);
    void afterVisualHostLeft(QHash<quint8, PlayerData> &players, const QString &clientId, const QString &hostName, const QString &roomName, QString &newClientId, QString &newHostName, quint8 &newHostPid, bool &needRemove);
    void afterGameCreateSuccess(bool isHotRefresh, quint16 controlPort, quint32 serverMapCrc, const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, CommandSource commandSource);
    void afterAddressAndPortChanged(const BotState botState, const QString &roomName, const QString &hostName, const QString &username, const QString &threadName, const QString &threadCode, const QString &address, const quint16 port, const bool isLocal = false);
    void afterSocketError(const QAbstractSocket::SocketError error, const QString &errorString, const QString &userName, const QString &clientId, const QString &hostName, const QString &roomName, BotState botState, bool &needRemove, bool &taskInterrupted, QString &taskOwnerClientId);

    void reconnectToHost();
    void resetAuditCounts();
    bool isOccupied() const;
    static bool isConnectedToBnet(BotState s);
    static bool isInLobbyPhase(BotState s);
    static bool hasRoom(BotState s);
    static bool isGameLaunched(BotState s);
    static bool isClosingRoom(BotState s);
    bool isConnectedToBnet() const { return isConnectedToBnet(state); }
    bool isInLobbyPhase() const    { return isInLobbyPhase(state); }
    bool hasRoom() const           { return hasRoom(state); }
    bool isGameLaunched() const    { return isGameLaunched(state); }
    bool isClosingRoom() const     { return isClosingRoom(state); }
    void enterCriticalOperation();
    void leaveCriticalOperation();
    void setState(const BotState newState);
    void setupClient(QPointer<Bot> targetBot);
    void incrementSignalCount(const QString &sigName);
    SignalAudit getAudit(const char* signalSignature);
    quint64 calculateRamUsage(bool needLog = false) const;
    QString getRamUsageString(bool needLog = false) const;
    bool checkBotClient(const QString &context = QString()) const;
    bool isOwner(const QString &senderClientId, const QString &senderUserName = "") const;
    void resetGame(bool disconnectFlag, const QString &context = "", const bool isForceReset = false);
    void setupGameInfo(const QString &clientId, const QString &hostName, const QString &gamename, const QString &gameMode, CommandSource commandSource, bool isSolo = false, const QString &passWord = "", quint16 generation = 0);
    void setupPendingTask(const QString &hostName, const QString &roomName, const QString &gameMode, const QString &clientId, CommandSource commandSource, bool isSolo = false, const QString &displayName = "CC.Dota.XXX", const QString &passWord = "", quint16 generation = 0);

signals:
    void connected();
    void destroyed();
    void enteredChat();
    void authenticated();
    void accountCreated();
    void playerCountChanged(const quint8 count);
    void clientSetupCompleted(QPointer<Bot> targetBot);
    void gameListUpdated(const QVector<GameListInfo> &gameList);
    void playerLeft(const QString &clientId, const QString &userName, quint16 generation);
    void playerJoined(const QString &clientId, const QString &userName, quint16 generation);
    void rejoinRejected(const QString &clientId, const quint32 remainingMs);
    void gameStarted(const QString &roomName, const QStringList &clientIds, quint16 generation);
    void gameStarting(const QString &roomName, const QStringList &clientIds, quint16 generation);
    void protectionTick(const quint8 remaining, const QStringList &clientIds);
    void protectionTimeout(const QHash<quint8, PlayerData> &players, const quint8 botPid);
    void gameCreateInfoChanged(Client *targetClient, const GameCreateInfo &gameCreateInfo);
    void launchSnapshotCaptured(QString roomName, QHash<QString, QString> userToClientIdMap);
    void mapLoadSuccess(const QString &mapPath, const QString &mapName, const quint32 mapCRC);
    void playerTransitioned(const quint8 pid, const QString &clientId, const QString &playerName);
    void authenticationFailed(const QString &botUserName, const QString &botPassWord, const QString &reason);
    void disconnected(const QString &clientId, const QString &hostName, const QString &roomName, const bool needRemove, quint16 generation, const QStringList &memberClientIds);
    void readyStateChanged(const QVariantMap &inReadyData, const QVariantMap &outReadyData, const QSet<QString> &clientIds);
    void hostJoinedGame(const QString &clientId, const QString &hostName, const quint64 joinedTime, const bool needResponse);
    void gameCancelled(const QString &clientId, const QString &hostName, const QString &roomName, const QStringList &clientIds, quint16 generation);
    void startLagFinished(const QHash<quint8, PlayerData> &players, const QString &userName, const QString &roomName, const QString &gameMode);
    void gamePingsUpdated(const QHash<quint8, quint32> &pings, const QVariantMap &outPings, const QSet<QString> &clientIds, const QString &clientId);
    void playerInRoomCheckCompleted(const QString &clientId, const QString &userName, const QString &text, quint8 flag, bool inRoom, const QString &roomName);
    void designatedActionReceived(const quint8 actionId, const quint8 pid, const QString &playerName, const quint32 interval, const QString &data, const QStringList &clientIds);
    void gameLoadedSelf(const quint8 pid, const QString &clientId, const QHash<quint8, PlayerData> &players, const QString &hostName, const QString &roomName, const bool needResponse, quint16 generation);
    void stateChanged(const Protocol::BotState oldState, const Protocol::BotState newState, const QString &userName, const QString &threadName, const QString &threadCode, const quint16 port);
    void roomHostChanged(const QHash<quint8, PlayerData> &players, const quint8 heirPid, const quint8 botPid, const QString &oldClientId, const QString &oldHostName, const bool needResponse, quint16 generation);
    void cooldownCheckCompleted(const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, const quint8 flag, const bool success);
    void gameStateChanged(const Protocol::GameState oldState, const Protocol::GameState newState, const QStringList &clientIds, const QString &clientId, const QString &roomName, const QString &hostName, quint16 generation);
    void requestReportBotInfo(const QString &roomName, const QString &hostName, const QString &userName, const QString &address, const quint16 port, const Protocol::BotState botState, const bool isLocal, quint32 roomId);
    void gameCreateFail(const GameCreationStatus gameCreationStatus, const Protocol::ErrorCode &errorCode, const QString &reason, const QString &clientId, const QString &hostName, const QString &roomName, const bool needRemove, quint16 generation);
    void gameCreateSuccess(const bool isHotRefresh, const quint16 controlPort, const quint32 serverMapCrc, const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, const CommandSource commandSource, quint16 generation);
    void visualHostLeft(const QHash<quint8, PlayerData> &players, const QString &clientId, const QString &hostName, const QString &roomName, const QString &newClientId, const QString &newHostName, const quint8 &newHostPid, const bool needRemove, quint16 generation);
    void addressAndPortChanged(const Protocol::BotState botState, const QString &roomName, const QString &hostName, const QString &username, const QString &threadName, const QString &threadCode, const QString &address, const quint16 port, const bool isLocal);
    void socketError(const QAbstractSocket::SocketError error, const QString &errorString, const QString &userName, const QString &clientId, const QString &hostName, const QString &roomName, Protocol::BotState botState, bool needRemove, bool taskInterrupted, const QString &taskOwnerClientId, quint16 generation, const QStringList &memberClientIds);

public slots:
    void onBotSetIdle(QPointer<Bot> targetBot);
    void onBotSetupClient(QPointer<Bot> targetBot);
    void onBotResetPendingTask(QPointer<Bot> targetBot);
    void onBotResetGameCreateInfo(QPointer<Bot> targetBot);
    void onBotRequestAudit(QPointer<Bot> targetBot, quint32 index);
    void onBotConnectToHost(QPointer<Bot> targetBot, const QString &server, quint16 port);
    void onBotUnhost(QPointer<Bot> targetBot, const QString &clientId, const QString &userName);
    void onBotResetGame(QPointer<Bot> targetBot, const bool disconnectFlag, const QString &reason = "", const bool isForceReset = false);
    void onBotCreateGame(QPointer<Bot> targetBot, quint16 generation, const QString &clientId, const QString &hostName, const QString &gamename, const QString &gameMode, CommandSource commandSource, const bool isSolo, const QString &displayName = "CC.Dota.XXX", const QString &passWord = "");

private:
    QHash<QString, quint32> m_triggerCounts;
};

#endif // BOT_H
