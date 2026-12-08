#ifndef NETWORKMANAGER_H
#define NETWORKMANAGER_H

#include "../detectors/NetworkDetector.h"
#include "../managers/RoomManager.h"
#include "../shared/SharedMemory.h"
#include "../GlobalConfig.h"
#include "../protocol.h"
#include "../helpers/PingHelper.h"

#include <QAtomicInteger>
#include <QHostAddress>
#include <QUdpSocket>
#include <QTcpSocket>
#include <QAtomicInt>
#include <QDateTime>
#include <QMetaType>
#include <QObject>
#include <QTimer>
#include <QMutex>
#include <QMap>

const int PUNCH_TIMER_INTERVAL_MS = 200;
const int MAX_PUNCH_PHASE_TIME_MS = 1500;
const int MAX_TEST_PHASE_TIME_MS = 3000;
const int P2P_KEEP_ALIVE_TIMEOUT_MS = 30000;
const int MAX_SESSION_LIFETIME_MS = 6000;
const int MAX_PUNCH_COUNT = MAX_PUNCH_PHASE_TIME_MS / PUNCH_TIMER_INTERVAL_MS;

enum RegistrationState {
    Unregistered,
    Registering,
    Registered,
    Failed
};
// udpConnectionStatusChanged 会跨线程（networkThread -> 主线程 AiControlManager）排队传递，必须注册
Q_DECLARE_METATYPE(RegistrationState)

struct GlobalConstString {
    QString     key;
    QString     originalValue;
    QString     translatedValue;
    quint32     bufferMaxSize = 0;
    quint64     hitCount = 0;
    QDateTime   lastSeenTime;
};

struct BotInfo {
    QString     userName;
    QString     address;
    quint16     port;
    BotState    botState;
    bool        isLocal;
    QString     roomName;
    QString     hostName;
    QString     serverName;
    QDateTime   updateTime;
    QDateTime   roomCreatedTime;
};
Q_DECLARE_METATYPE(BotInfo)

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
Q_DECLARE_METATYPE(CommandFlag)

enum DisconnectFlag : quint8 {
    Flag_UserLeft = 0,
    Flag_UserKicked = 1,
    Flag_GhostSession = 2
};
Q_DECLARE_METATYPE(DisconnectFlag)

class NetworkManager : public QObject
{
    Q_OBJECT

public:
    enum class CommandTimingEvent : quint8 {
        HostCommandSent,
        HostCreatedAckReceived,
        HostJoinedNoticeReceived,
        UnhostCommandSent,
        LocalHostFlagSet,
        PermissionDeniedReceived
    };

    // 禁止拷贝和赋值
    NetworkManager(const NetworkManager&) = delete;
    NetworkManager& operator=(const NetworkManager&) = delete;

    // 获取单例实例
    static NetworkManager &instance();

    // 监听和退出
    bool initNetworkManager();
    Q_INVOKABLE void stopListening();
    Q_INVOKABLE void gracefulExit();

    // 服务器交互
    bool pingServerByUdp();
    bool pingServerByTcp();
    void connectToTcpServer();
    void changeServerAddress(const QString &newIp, quint16 newPort);

    Q_INVOKABLE void registerToServer();
    Q_INVOKABLE void unregisterToServer();
    Q_INVOKABLE QString handleCustomServer();
    Q_INVOKABLE quint64 getTcpLatency() const;
    Q_INVOKABLE quint64 getUdpLatency() const;
    Q_INVOKABLE QString getCurrentServerAddress() const;
    Q_INVOKABLE bool pingServer(bool isTcp = true, bool isUdp = true);
    Q_INVOKABLE void setupServer(GlobalConfig::ServerName serverName = GlobalConfig::UNKNOWN);
    // Q_INVOKABLE void switchServerForRoom(const QString &serverName);
    Q_INVOKABLE void switchServerForRoom(const QString &serverName,
                                         const QString &fallbackIp = QString(),
                                         int fallbackControlPort = 0);

    // Bot 指令
    Q_INVOKABLE void handleChatCommand(const QString &fullText, const QString &userName, const QString &cmdFrom = "QML", quint8 flag = Flag_Unknown);
    Q_INVOKABLE void sendCommandMessage(const QString &userName, const QString &roomName, const QString &command, const QString &text, quint8 flag = Flag_Unknown);
    void recordCommandTiming(CommandTimingEvent event, const QString &eventName, qint64 timestampMs = 0);

    // 动作指令
    Q_INVOKABLE void sendDesignatedAction(quint8 actionId, const QString &userName, const QString &data, quint32 dataSize);

    // CRC检测
    Q_INVOKABLE void sendCheckCRCMessage(const QString &crcHex);

    // 消息重发
    Q_INVOKABLE void sendTranslatedMessage(quint32 pid, quint32 flag, quint32 extraScope, const QString &translatedMessage);

    // 游戏内聊天同步：普通消息 → chatSendGeneral（游戏线程）；-random(宏) → 0x60 ACTION
    // target: 空/"任何人"→0；"盟军"/__allies__→1；"观察者"/__observers__→2；其它=玩家名私聊
    Q_INVOKABLE bool sendInGameChat(const QString &message, const QString &target = QString());
    Q_INVOKABLE bool launcherRandomChatActionEnabled() const;
    // 将「发送给」目标解析为 game.dll chatSendGeneral 的 recipient
    Q_INVOKABLE quint32 resolveInGameChatRecipient(const QString &target) const;

    // 英雄选择
    Q_INVOKABLE void sendHeroPickPreview(int heroIndex);
    Q_INVOKABLE void sendHeroPickExecuted(int heroIndex);

    // 房间信息
    Q_INVOKABLE void sendStartWar3(const QString &roomName);
    Q_INVOKABLE void sendReplaceSlot(const QString &userName, const QString &clientId);
    Q_INVOKABLE void sendRoomPing(const QString &hostName, const QString &clientId, const QString &ip, quint16 port, const QString &roomName = "");
    Q_INVOKABLE void sendLaunchProgress(int progress, quint16 stateCode, bool isError, const QString &userName = "", const QString &roomName = "");
    Q_INVOKABLE void sendMapLoadProgress(int progress, quint16 stateCode, bool isError, const QString &userName = "", const QString &roomName = "");
    Q_INVOKABLE void sendPreJoinRoom(const QString &userName, const QString &roomName, const QString &hostName, const QString &clientId = "", RoomManager::JoinSource source = RoomManager::Launcher, const QString &callFrom = "", const QString &passWord = QString());
    Q_INVOKABLE void enqueueMatch(const QString &mode);
    Q_INVOKABLE void cancelMatch();
    Q_INVOKABLE void acceptMatch(int matchId, bool accept);
    void setExpectedHostRoomName(const QString &roomName);

    // 游戏状态
    Q_INVOKABLE void setGameState(const QString &roomName, GameState state, const QString &hostName = "");
    Q_INVOKABLE GameState gameState(const QString &roomName = "") const;
    QHash<QString, GameState> getGameStates() const;
    bool commandNeedInRoom(const QString &command);
    void resetGameExitCleanupGuard();
    void cleanupAfterGameExitOnce(const QString &source);
    void finishGameExitCleanup(const QString &source, bool stayedForRelaunch);
    bool isLaunchProtecting() const { return m_isLaunchProtecting; }
    void resetLaunchProtection();

    // 工具函数
    LocalAddressInfo getLocalAddressInfo();
    qint64 getLastCustomUIMessageTime() const;
    QString errorCodeToString(quint8 code) const;
    QString gameModeToString(GameMode mode) const;
    QString getErrorMessage(ErrorCode code) const;
    bool isFastMessage(IpcMessageType type) const;
    QString commandFlagToString(quint8 flag) const;
    bool isStringMessage(IpcMessageType type) const;
    QString launchErroToString(uint16_t code) const;
    QString gameModeToShortString(GameMode mode) const;
    bool isPrivateOrLocalIp(const QString &ipString) const;
    QString botStateToString(const BotState botState) const;
    QString ipcMessageTypeToString(IpcMessageType type) const;
    QString gameStateToString(const GameState gameState) const;
    QString getRegistrationStateString(RegistrationState state) const;
    QHash<QString, BotInfo> getCachedBotInfos() const { return m_cachedBotInfos; }
    QHash<QString, GlobalConstString> getGlobalConstStringMap() const { return m_globalConstStringMap; }

signals:
    void networkDisconnected();
    void unhostResponseReceived();
    void unregisteredStateDetected();
    void networkError(const QString &error);
    void unregistrationStatus(bool success);
    void turnAllocationFailed(const QString &error);
    void gamePingsReceived(const QVariantMap &pings);
    void errorReceived(int code, const QString &msg);
    void hostCommandReceived(const QString &fullText);
    void networkConnectionStateChanged(bool isConnected);
    void botChanged(GlobalConfig::ServerName serverName);
    void requestMonitorCheckType(SharedData *sharedData);
    void roomReadyStatesReceived(const QVariantMap &readyStates);
    void registrationStatus(bool success, const QString& details);
    void tcpStatusChanged(bool connected, const QString &statusText);
    void botInfosUpdated(const QHash<QString, BotInfo> &cachedBotInfos);
    void udpConnectionStatusChanged(RegistrationState registrationState);
    void turnAllocationCreated(const QHostAddress &address, quint16 port);
    void dataReceived(const QByteArray &data, const QHostAddress &fromAddr, quint16 fromPort);
    void globalConstStringReceived(const QString &key, const QString &value, quint32 maxSize);
    void incomingMessageIntercepted(quint32 pid, QString sender, QString text, quint32 direction);
    void roomServerSwitchCompleted(bool success, const QString &serverName, const QString &error);
    void gameStateChanged(Protocol::GameState gameState, const QString &roomName, const QString &hostName);
    void roomPingUpdated(const QString &ip, quint16 port, int latency, int currentPlayers,
                         const QString &hostName, const QString &clientId, const QString &roomName);
    // 天梯比赛信号
    void matchCancelled(int matchId, int reason);
    void matchStatus(int elapsedSec, int searchRadius, int score);
    void matchFound(int matchId, QString mode, QString playerNames, int acceptSeconds);
    void matchAssigned(QString roomName, QString password, QString hostAddress, int hostPort, QString mode);
    void matchResultReceived(int matchId, int winnerTeam, int durationSec, const QVariantList &players);

private:
    explicit NetworkManager(QObject  *parent = nullptr);
    ~NetworkManager();

    // 初始化相关
    void initializeTimers();
    void initializeServer();
    void setupConnections();

    // Socket管理
    bool createAndBindGameSocket();
    bool createAndBindPublicSocket();
    bool ensureGameSocketCreated();
    bool ensurePublicSocketCreated();
    bool isGameSocketValid() const;
    bool isPublicSocketValid() const;
    void cleanupExistingGameSocket();
    void cleanupExistingPublicSocket();
    void setupGameSocketConnections();
    void setupPublicSocketConnections();
    void configureGameSocketOptions();
    void configurePublicSocketOptions();

    // 日志记录
    void dumpGlobalConstStringMap();

    // 网络服务管理
    void executePendingServerSwitch();
    void cleanupExistingTcpSocket();
    void resetLaunchingState();
    void resetConnectionState();
    void startNetworkTimers();
    void cleanupSockets();
    void cleanupTimers();

    // 发送通用函数
    quint64 sendUdpPacket(PacketType type, const void *payloadData = nullptr, quint16 payloadSize = 0);
    quint64 sendTcpPacket(PacketType type, const void *payloadData = nullptr, quint16 payloadSize = 0);
    QByteArray preparePacket(PacketType type, const void *payloadData, quint16 payloadSize);
    quint64 sendUdpRaw(const QByteArray &data, const QHostAddress &address, quint16 port);
    quint64 sendTcpRaw(const QByteArray &data);

    // 辅助函数
    quint16 calculateCRC16(const QByteArray &data);
    void getUserNameAndClientId(QString &userName, QString &clientId);

    // 接收处理
    void handleIncomingDatagram(const QNetworkDatagram &datagram);

    // === /bot 当前机器人；/bots 全部机器人（均无服务器名时为查询，不切服） ===
    bool isLocalOrDebugBotMode() const;
    QString currentServerShortName() const;
    QString reportedBotServerLabel() const;
    QString buildUiServerLabel() const;
    QString formatBotInfoLine(int index, const QString &key, const BotInfo &bot) const;
    QStringList buildBotStatusContextLines() const;
    QString buildSingleBotStatusText() const;
    QString buildDetailedBotStatusText() const;
    void replyBotStatusQuery(const QString &source, bool allBots);
    void pushBotStatusToGameUi(const QString &text);

    // === BOT响应处理器 ===
    void handlePongResponse(const SCPongPacket *packet);
    void handleErrorResponse(const SCMessagePacket *packet, quint16 payloadLen);
    void handleMessageResponse(const SCMessagePacket *packet, quint16 payloadLen);
    void handleCommandResponse(const SCCommandPacket *packet, quint16 payloadLen);
    void handleRegisterResponse(const SCRegisterPacket *packet);
    bool dispatchValidatedHostEnterRoom(const QString &roomName);
    void handlePreJoinRoomResponse(const SCPreJoinRoomPacket *packet, quint16 payloadLen);
    void handleCheckMapCRCResponse(const SCCheckMapCRCPacket *packet);
    void handleStartWar3Response(const char *payload, quint16 length);
    void handleReadyListResponse(const char *payload, quint16 length);
    void handleGamePingListResponse(const char *payload, quint16 length);
    void handleUpdateProgressResponse(const SCUpdateProgressPacket *packet);
    void handleCustomUIMessageResponse(const SCCustomUIMessagePacket *packet);
    void handleDesignatedActionReceived(const SCDesignatedActionPacket *packet);
    void handleMapCommandActionReceived(const SCSendSyncMapCommandPacket *packet);
    void handleIpcDirectMessage(SharedData *sharedData, QString &userName, QString &clientId);
    void handleReportBotInfoResponse(const SCReportBotInfoPacket *packet, quint16 payloadLength);
    bool compareCreatedRoomInfo(const QString &localRoomName, const QString &serverRoomName) const;
    void rollbackMismatchedRoomCreation(const QString &localRoomName, const QString &serverRoomName);
    void handleRoomPingResponse(const QHostAddress &sender, quint16 port, const SCRoomPongPacket *packet);

    // === NAT响应处理器 ===
    void handleNATTestCompleted(NATType natType);
    void handleDataIndication(const QByteArray &response);
    void handlePublicAddressDetected(const QString &ip, quint16 port);
    void handleRefreshResponse(const QByteArray &response, const QByteArray &transactionId);
    void handleAllocateResponse(const QByteArray &response, const QByteArray &transactionId);
    void handleChannelBindResponse(const QByteArray &response, const QByteArray &transactionId);
    void handleAllocateErrorResponse(const QByteArray &response, const QByteArray &transactionId);
    void handleCreatePermissionResponse(const QByteArray &response, const QByteArray &transactionId);
    void handleTURNResponse(const QByteArray &response, const QHostAddress &sender, quint16 senderPort);
    void handleSTUNRequestReady(const QByteArray &request, const QHostAddress &address, quint16 port, const QByteArray &transactionId);

    // === CMD 响应处理器 ===
    void handleServerCommand(const QString &type, const QString &data, quint32 roomId = 0);

    // 数据上传
    void uploadDebugScripts(const QString &crcHex);

    // 地址处理
    quint16 getPublicPort() const;
    QString getPublicAddress() const;
    quint16 getLocalPort() const;
    QHostAddress getLocalAddress() const;

    // 心跳机制
    void startHeartbeat();
    void stopHeartbeat();

    // NAT 相关
    bool createTurnAllocation();
    QByteArray generateTransactionId();
    bool isSTUNResponse(const QByteArray &data) const;
    bool isTURNResponse(const QByteArray &data) const;
    void parseRelayedAddress(const QByteArray &response);
    QByteArray hmacSha1(const QByteArray &key, const QByteArray &message);

    // 数据转发
    bool sendIpcBufferMessage(IpcMessageType type, const QString &data);
    bool sendIpcDirectMessage(IpcMessageType type, const QString &data);
    bool sendIpcBufferMessage(IpcMessageType type, const void *pData, size_t dataSize);
    bool sendIpcDirectMessage(IpcMessageType type, const void *pData, size_t dataSize);

    // 消息分发
    void dispatchIpcBufferMessage(const MessageSlot &messageSlot, const QString &userName, const QString &clientId);

public slots:
    void clearGameState(const QString &roomName);

private slots:
    // 定时器处理
    void onIpcMessageReceived();
    void onTcpHeartbeatTimeout();
    void onUdpHeartbeatTimeout();
    void onRegistrationTimeout();
    void onNetworkCheckTimeout();

    // TCP连接事件处理
    void onTcpConnected();
    void onTcpReadyRead();
    void onTcpDisconnected();
    void onTcpError(QAbstractSocket::SocketError socketError);
    void onTcpStateChanged(QAbstractSocket::SocketState socketState);

    // 全局字符串
    void onGlobalConstStringDumpTimeout();

    // 服务器切换
    void onRoomStateChangedForPendingSwitch();

    // 状态检测
    void onUnregisteredStateDetected();
    void onUdpConnectionStatusChanged(RegistrationState registrationState);

    // Socket事件处理
    void onGameSocketReadyRead();
    void onPublicSocketReadyRead();
    void onSocketError(QAbstractSocket::SocketError error);
    void onSocketStateChanged(QAbstractSocket::SocketState state) const;

    // 翻译处理
    void onTranslationFinished(quint32 msgId, quint32 pid, quint32 flag, quint32 extraScope, quint32 direction, QString originalMessage, QString translatedMessage, QString language);
private:
    // Socket相关
    QTcpSocket *m_tcpSocket = nullptr;
    QUdpSocket *m_gameSocket = nullptr;
    QUdpSocket *m_publicSocket = nullptr;
    mutable QMutex m_socketMutex;

    // NAT 相关
    quint16 m_relayPort = 0;
    QString m_turnRealm;
    quint16 m_relayedPort = 0;
    QString m_turnUsername;
    QString m_turnPassword;
    QByteArray m_turnNonce;
    quint32 m_turnLifetime = 0;
    QTimer *m_turnRefreshTimer = nullptr;
    QByteArray m_transactionId;
    QHostAddress m_relayAddress;
    QHostAddress m_relayedAddress;

    // 服务器配置
    QHostAddress m_serverAddress;
    quint16 m_serverPort = 6116;

    // 状态标志
    QAtomicInteger<bool> m_heartbeatRunning{false};
    QAtomicInteger<bool> m_isListening{false};
    QAtomicInt m_gameExitCleanupDone{0};

    // 定时器
    QTimer *m_tcpHeartbeatTimer = nullptr;
    QTimer *m_tcpReconnectTimer = nullptr;
    QTimer *m_udpHeartbeatTimer = nullptr;
    QTimer *m_registrationTimer = nullptr;
    QTimer *m_networkCheckTimer = nullptr;

    // 网络状态
    QString m_detectedPublicIp;
    quint16 m_detectedPublicPort = 0;
    NATType m_natType = NATType::NAT_UNKNOWN;
    std::atomic<int> m_remoteHostClosedRetryCount{0};
    std::atomic<bool> m_isConnectionReportedBroken{false};
    RegistrationState m_registrationState = Unregistered;

    // 游戏状态
    mutable QMutex m_stateMutex;
    QHash<QString, GameState> m_roomGameStates;
    QHash<QString, QString>   m_roomHostMap;

    // 连接状态
    std::atomic<quint64> m_tcpLastPingTime{0};
    std::atomic<quint64> m_tcpLastPongTime{0};
    std::atomic<quint64> m_udpLastPingTime{0};
    std::atomic<quint64> m_udpLastPongTime{0};
    std::atomic<int> m_tcpConsecutiveFailures{0};
    std::atomic<int> m_udpConsecutiveFailures{0};

    // 统计信息
    quint64 m_totalBytesSent = 0;
    quint64 m_totalBytesReceived = 0;
    quint64 m_totalPacketsSent = 0;
    quint64 m_totalPacketsReceived = 0;

    // 共享内存
    HANDLE  m_hSharedMemory = nullptr;
    QString m_lastIpcUsername;
    QString m_lastIpcUserFrom;
    QMutex m_ipcSendMutex;

    // 二进制协议状态
    quint32 m_sessionId = 0;
    quint64 m_localSeq = 0;

    struct PendingRoomPingProbe {
        QHostAddress address;
        quint16 port = 0;
        QString roomName;
        QString hostName;
        QString clientId;
        PingHelper::TimePoint sentAt;
    };
    QHash<quint64, PendingRoomPingProbe> m_pendingRoomPingProbes;

    // 聊天命令
    QString m_lastHostCommand;
    QString m_lastHostUserName;
    QMap<CommandTimingEvent, qint64> m_commandTimingMs;
    QString m_expectedHostRoomName;
    QString m_validatedHostRoomName;
    QString m_pendingServerEnterRoomName;
    bool m_hostCreateValidationPending = false;
    bool m_hostCreateValidationPassed = false;
    quint64 m_hostCreateValidationToken = 0;

    // 错误信息
    QString m_lastErrorText;
    int m_lastErrorCode = 0;

    // 加入防重
    QString m_lastPreJoinUser;
    QString m_lastPreJoinRoom;
    qint64 m_lastPreJoinTime = 0;
    RoomManager::JoinSource m_lastPreJoinSource = RoomManager::Unknown;

    // 启动有关
    bool m_isLaunchProtecting = false;
    QStringList m_lockedPlayerList;
    QHash<QString, uint8_t> m_maxProgressMap;
    QHash<QString, quint16> m_lastStateCodeMap;

    // 机器人信息
    QHash<QString, BotInfo> m_cachedBotInfos;

    // 服务器切换
    bool m_isBotSwitching = false;
    bool m_hasPendingBotSwitch = false;
    bool m_isPendingCustom = false;
    QString m_pendingCustomIp;
    int m_pendingCustomPort = 6116;
    GlobalConfig::ServerName m_pendingServerName = GlobalConfig::UNKNOWN;
    QString m_pendingServerDisplayName;
    bool m_roomServerSwitchPending = false;
    QString m_roomServerSwitchTarget;

    // 自定义界面
    qint64 m_lastCustomUIMessageTime = 0;

    // 全局字符串
    QTimer *m_globalConstStringDumpTimer = nullptr;
    QHash<QString, GlobalConstString> m_globalConstStringMap;
};

#endif // NETWORKMANAGER_H
