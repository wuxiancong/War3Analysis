#ifndef NETMANAGER_H
#define NETMANAGER_H

#include "protocol.h"
#include "securitywatchdog.h"

#include <QHash>
#include <QTimer>
#include <QObject>
#include <QDateTime>
#include <QSettings>
#include <QUdpSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QHostAddress>
#include <QReadWriteLock>
#include <QNetworkDatagram>

class Client;
class BotManager;

// NAT类型枚举
enum NATType : quint8 {
    NAT_UNKNOWN = 0,
    NAT_OPEN_INTERNET = 1,
    NAT_FULL_CONE = 2,
    NAT_RESTRICTED_CONE = 3,
    NAT_PORT_RESTRICTED_CONE = 4,
    NAT_SYMMETRIC = 5,
    NAT_SYMMETRIC_UDP_FIREWALL = 6,
    NAT_BLOCKED = 7,
    NAT_DOUBLE_NAT = 8,
    NAT_CARRIER_GRADE = 9,
    NAT_IP_RESTRICTED = 10
};

enum RegistrationState : quint8 {
    Unregistered = 0,
    Registering,
    Registered
};

enum PingSearchMode : quint8 {
    ByHostName = 0,
    ByClientId = 1,
    ByBoth     = 2
};

enum JoinSource : quint8 {
    Unknown = 0,
    Launcher = 1,
    War3Client = 2
};

enum DisconnectFlag : quint8 {
    Flag_UserLeft = 0,
    Flag_UserKicked = 1,
    Flag_GhostSession = 2
};
Q_DECLARE_METATYPE(DisconnectFlag)

struct PreJoinData {
    QTcpSocket *socket = nullptr;
    Client *targetClient = nullptr;
    QString hostName;
    QString userName;
    QString clientId;
    JoinSource joinSource;
};

struct RegisterInfo {
    QString clientId;
    QString hardwareId;
    QString userName;
    QString localIp;
    quint64 localPort;
    QString publicIp;
    quint64 publicPort;
    quint32 sessionId;
    quint64 lastSeq;
    quint64 lastSeen;
    quint64 firstSeen;
    QString crcToken;
    quint32 natType;
    bool isRegistered;
};

struct PlayerInfo {
    QString clientId;
    QString hardwareId;
    QString userName;
    quint32 sessionId           = 0;

    QString localIp;
    quint16 localPort           = 0;
    QString publicIp;
    quint16 publicPort          = 0;
    quint8  natType             = 0;

    PlayerState state           = PlayerState::Offline;
    quint64 lastHostRequestTime = 0;
    quint64 firstSeen           = 0;
    quint64 lastSeen            = 0;
    quint32 lastSeq             = 0;

    bool    isRoomOwner         = false;
    QString currentRoomName;
    QString currentHostName;
    QString crcToken;

    bool isValid() const { return !clientId.isEmpty() && sessionId != 0; }
    bool isOnline() const { return state != PlayerState::Offline; }
    bool isCreatingRoom() const { return state == PlayerState::CreatingRoom; }
};

class NetManager : public QObject
{
    Q_OBJECT

public:
    static NetManager *instance();
    NetManager(const NetManager&) = delete;
    NetManager& operator=(const NetManager&) = delete;

    void stopServer();
    bool setupDatabase();
    bool isRunning() const;
    bool startServer(quint16 port, const QString &configFile = "war3bot.ini");

    QByteArray getAppSecret() const;
    QList<RegisterInfo> getOnlinePlayers() const;
    // quint32 broadcastGamePings(const QVariantMap &pings);
    quint32 getUdpSessionCount() const { return m_sessionIndex.size(); }
    quint32 getTcpConnectionCount() const { return m_tcpClients.size(); }
    QString serverName() const { return m_settings ? m_settings->value("server/server_name").toString().trimmed() : QString(); }
    QString botDisplayName() const { return m_settings ? m_settings->value("bots/display_name").toString().trimmed() : QString(); }
    // 上报给 Launcher 的服务器标签：优先 server_name(Test)，回退 display_name(CC.Dota.Test)，避免 Custom/自定义
    QString resolveReportServerName() const;

    void sendUpdateProgress(const QStringList &clientIds, const QString &userName, const QString &hostName, const QString &roomName, quint8 progress, quint16 stateCode, quint8 isError = 0, quint8 protectionCountdown = 0);
    // void sendReportBotInfo(const QString &roomName, const QString &hostName, const QString &userName, const QString &address, const quint16 port, const BotState botState, const bool isLocal);
    void sendReportBotInfo(const QString &roomName, const QString &hostName, const QString &userName, const QString &address, const quint16 port, const BotState botState, const bool isLocal, const QString &serverName, quint32 roomId = 0);
    void sendRoomPong(const QHostAddress &targetAddr, quint16 targetPort, quint64 probeId, quint8 current, quint8 max, const QString &hostName, const QString &clientId);
    bool sendMessageToClient(const QString &clientId, const PacketType type, const quint8 code, const quint64 data = 0, const QString &tag = "", const bool isUdp = false, quint32 roomId = 0);
    void sendDesignatedActionReceived(quint8 actionId, quint32 interval, quint32 pid, const QString &playerName, const QString &data, const QStringList &clientIds);
    bool sendCustomUIMessage(const QString &clientId, const QString &id, const QString &text, quint32 color, quint32 duration, quint8 effects, int fontSize);
    bool sendStartWar3(const QString &clientId, quint8 status, quint8 errorCode, quint8 current, quint8 required, const QByteArray &playerList);
    bool sendEnterRoomCommand(const QString &clientId, const QString &roomName, bool isServerCmd, quint32 roomId = 0);
    bool sendReceivedMapCommand(const QString &hostClientId, const QString &receivedMapCommand);
    void sendRoomReadyStates(const QSet<QString> &clientIds, const QVariantMap &readyStates);
    bool sendMapAutoCommandToHost(const QString &hostClientId, const QString &mapCommand);
    bool sendMapAutoCommandToMember(const QString &clientId, const QString &mapCommand);
    bool sendGamePings(const QString &clientId, const QVariantMap &pings);
    void sendAllReportBotInfos(const QString &clientId);
    bool sendRetryCommand(QTcpSocket *socket);
    bool sendTcpPayload(const QString &clientId, PacketType type, const void *payload, quint64 payloadLen);


    static QString playerStateToString(PlayerState state);
    /** PlayerState → users.status(0-6)，并写 current_room/current_host */
    static int playerStateToUserStatus(PlayerState state);
    void syncPresenceToDb(const QString &userName, PlayerState state,
                          const QString &roomName = QString(),
                          const QString &hostName = QString());

    PlayerState getPlayerState(const QString &clientId) const;
    bool getPlayerInfoByClientId(const QString &clientId, PlayerInfo &playerInfo) const;
    bool getPlayerInfoByUserName(const QString &userName, PlayerInfo &playerInfo) const;
    void unlockPlayerCreating(const QString &clientId, PlayerState playerState = PlayerState::Lobby);
    bool setPlayerState(const QString &clientId, PlayerState playerState,
                        const QString &roomName = QString(),
                        const QString &hostName = QString());
    bool lockPlayerCreating(const QString &clientId, quint64 cooldownMs = 2000, quint64 timeoutMs = 12000);

signals:
    void serverStopped();
    void serverStarted(quint16 port);
    void clientExpired(const QString &clientId);
    void controlLinkEstablished(const QString clientId);
    void preJoinDataReceived(Client *targetClient, const QString &userName, const PreJoinData &preJoinData);
    void playerStateChanged(const QString &clientId, Protocol::PlayerState oldPlayerState, Protocol::PlayerState newPlayerState);
    void roomPingReceived(const QHostAddress &senderAddr, quint16 senderPort, const QString &targetClientId, quint64 probeId, PingSearchMode mode);
    void commandReceived(const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, quint8 flag, quint32 roomId);
    void updateProgressResponse(const Client *targetClient, const Protocol::CSUpdateProgressPacket &packet, const QHash<QString, QPointer<QTcpSocket>> &tcpClients);

public slots:
    bool onNetSendReceivedMapCommand(const QString &hostClientId, const QString &receivedMapCommand);
    bool onNetSendTcpPacket(QTcpSocket *socket, const Protocol::PacketType type, const QByteArray &payload);
    bool onNetSendMessageToClient(const QString &clientId, const Protocol::PacketType type, const quint8 code, const quint64 data, const QString &flag, const bool isUdp, quint32 roomId = 0);
    bool onNetSendStartWar3(const QString &clientId, const quint8 status, const quint8 errorCode, const quint8 current, const quint8 required, const QByteArray &playerList);
    bool onNetSendCustomUIMessage(const QString &clientId, const QString &id, const QString &text, const quint32 color, const quint32 duration, const quint8 effects, const int fontSize);
    void onNetRequestReportBotInfo(const QString &roomName, const QString &hostName, const QString &userName, const QString &address, const quint16 port, const Protocol::BotState botState, const bool isLocal, quint32 roomId);

private slots:
    void onUDPReadyRead();
    void onTcpReadyRead();
    void onCleanupTimeout();
    void onTcpDisconnected();
    void onBroadcastTimeout();
    void onNewTcpConnection();

private:
    explicit NetManager(QObject *parent = nullptr);
    ~NetManager();

    void handleTcpUploadMessage(QTcpSocket *socket);
    void handleTcpCustomMessage(QTcpSocket *socket);
    void handleIncomingDatagram(const QNetworkDatagram &datagram);
    void handleTcpPing(QTcpSocket *socket, const PacketHeader *header);
    void handleStartWar3(const PacketHeader *header, const CSStartWar3Packet *packet);
    void handleReplaceSlot(const PacketHeader *header, const CSReplaceSlotPacket *packet);
    void handleDesignatedAction(const PacketHeader *header, const CSDesignatedActionPacket *packet);
    void handleTranslatedMessage(const PacketHeader *header, const CSTranslatedMessagePacket *packet);
    void handleCommand(const PacketHeader *header, const CSCommandPacket *packet, QTcpSocket *socket);
    void handleUdpPing(const PacketHeader *header, const QHostAddress &senderAddr, quint64 senderPort);
    void handleUpdateProgressResponse(const PacketHeader *header, const CSUpdateProgressPacket *packet);
    void handlePreJoinRoom(const PacketHeader *header, const CSPreJoinRoomPacket *packet, QTcpSocket *socket);
    void handleRoomPing(const PacketHeader *header, const char *payload, const QHostAddress &addr, quint16 port);
    void handleUnregister(const PacketHeader *header, const QHostAddress &senderAddr, quint64 senderPort, QTcpSocket *socket = nullptr);
    void handleCheckMapCRC(const PacketHeader *header, const CSCheckMapCRCPacket *packet, const QHostAddress &senderAddr, quint64 senderPort);
    void handleRegister(const PacketHeader *header, const CSRegisterPacket *packet, const QHostAddress &senderAddr, quint64 senderPort, QTcpSocket *socket = nullptr);

    qint64 sendUdpPacket(const QHostAddress &target, quint16 port, PacketType type, const void *payload = nullptr, quint64 payloadLen = 0, quint32 sessionId = 0);
    bool sendTcpPacket(QTcpSocket *socket, const PacketType type, const void *payload, const quint64 payloadLen, const quint32 sessionId = 0);
    void sendUploadResult(QTcpSocket *socket, const QString &crc, const QString &fileName, bool success, UploadErrorCode reason);
    bool sendToClient(const QString &clientId, const QByteArray &data);

    TcpConnType identifyTcpProtocol(QTcpSocket *socket);

    void setupTimers();
    void cleanupResources();
    void loadConfiguration();
    bool setupSocketOptions();
    void updateMostFrequentCrc();
    void cleanupExpiredClients();
    bool bindSocket(quint16 port);
    bool isValidFileName(const QString &name);
    void kickUserIfOnline(const QString &userName);
    void dumpRegisterInfo(const QString &clientId);
    void removeClientInternal(const QString &clientId);
    void hardwareBan(const QString &targetUser, const QString &reason, uint days = 0);
    void updatePlayerCrcRecord(quint32 sessionId, const QString &crcToken, const QString &senderIp);
    quint8 updateSessionState(quint32 sessionId, const QHostAddress &addr, quint16 port, bool isTcp = false, bool *outIpChanged = nullptr);

    QString socketErrorToString(QAbstractSocket::SocketError error);
    QString socketStateToString(QAbstractSocket::SocketState state);
    QString getHwidByUsername(const QString &userName);
    QString cleanAddress(const QHostAddress &address);
    QString cleanAddress(const QString &address);
    QString packetTypeToString(PacketType type);
    QString messageCodeToString(quint8 code);
    QString errorCodeToString(quint8 code);
    QString natTypeToString(NATType type);

public:
    mutable QReadWriteLock m_playerInfosLock;
    QHash<QString, PlayerInfo> m_playerInfos;
    mutable QReadWriteLock m_registerInfosLock;
    QHash<QString, RegisterInfo> m_registerInfos;
    mutable QReadWriteLock m_reportBotInfosLock;
    QHash<QString, SCReportBotInfoPacket> m_reportBotInfos;

private:
    // 基础状态与配置
    bool m_isRunning = false;
    bool m_enableBroadcast = false;
    int m_cleanupInterval = 20000;
    int m_broadcastInterval = 10000;
    quint64 m_peerTimeout = 60000;
    quint64 m_controlPort = 6116;
    quint64 m_broadcastPort = 6112;
    QSettings *m_settings = nullptr;

    // 用户名映射
    QHash<QString, QString> m_userNameToClientId;

    // 定时器
    QTimer *m_cleanupTimer = nullptr;
    QTimer *m_broadcastTimer = nullptr;

    // 网络组件
    QUdpSocket *m_udpSocket = nullptr;
    QTcpServer *m_tcpServer = nullptr;

    // 客户端与会话管理
    QHash<QString, QPointer<QTcpSocket>> m_tcpClients;
    QHash<quint32, QString> m_sessionIndex;
    QHash<QString, int> m_crcCounts;
    QSet<QString> m_allowedCrcMaps;
    QString m_crcRootPath;

    // 安全与 Token 锁
    QReadWriteLock m_tokenLock;
    QHash<QString, quint32> m_pendingUploadTokens;

    // 标识符与序列号
    quint32 m_nextSessionId = 1000;
    quint64 m_serverSeq = 0;

    // 安全看门狗与黑名单
    bool m_allowDuplicateHwid = false;
    SecurityWatchdog m_watchdog;
    QSet<QString> m_bannedHwids;
    QReadWriteLock m_bannedListLock;
};

#endif // NETMANAGER_H
