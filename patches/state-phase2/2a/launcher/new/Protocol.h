#ifndef PROTOCOL_H
#define PROTOCOL_H

// ==================== 跨平台/跨框架类型兼容 ====================
#ifdef QT_CORE_LIB
#include <QtGlobal>
#include <QObject>
#else
// 纯 C++ DLL 编译环境
#include <cstdint>
using quint8  = uint8_t;
using quint16 = uint16_t;
using quint32 = uint32_t;
using quint64 = uint64_t;
using qint16  = int16_t;
using qint64  = int64_t;
#endif

namespace Protocol {
#ifdef QT_CORE_LIB
Q_NAMESPACE
#endif

// ==================== 协议常量 ====================
const quint16 PROTOCOL_MAGIC        = 0xF801;   // 魔数
const quint8  PROTOCOL_VERSION      = 0x01;     // 版本号

// ==================== 指令集 ====================
enum PacketType : quint8 {
    S_C_SERVERINFO                  = 0x01,
    C_S_HEARTBEAT                   = 0x02,
    C_S_REGISTER                    = 0x03,
    S_C_REGISTER                    = 0x04,
    C_S_UNREGISTER                  = 0x05,
    S_C_UNREGISTER                  = 0x06,
    C_S_GAMEDATA                    = 0x07,
    S_C_GAMEDATA                    = 0x08,
    C_S_COMMAND                     = 0x09,
    S_C_COMMAND                     = 0x0A,
    C_S_CHECKMAPCRC                 = 0x0B,
    S_C_CHECKMAPCRC                 = 0x0C,
    C_S_PING                        = 0x0D,
    S_C_PONG                        = 0x0E,
    S_C_ERROR                       = 0x0F,
    S_C_MESSAGE                     = 0x10,
    S_C_UPLOADRESULT                = 0x11,
    S_C_GAME_PING_LIST              = 0x12,
    S_C_READY_LIST                  = 0x13,
    C_S_PREJOINROOM                 = 0x14,
    S_C_PREJOINROOM                 = 0x15,
    C_S_ROOM_PING                   = 0x16,
    S_C_ROOM_PONG                   = 0x17,
    C_S_START_WAR3                  = 0x18,
    S_C_START_WAR3                  = 0x19,
    C_S_REPLACE_SLOT                = 0x20,
    S_C_REPLACE_SLOT                = 0x21,
    S_C_CUSTOM_UI_MESSAGE           = 0x22,
    C_S_UPDATE_PROGRESS             = 0x23,
    S_C_UPDATE_PROGRESS             = 0x24,
    C_S_TRANSLATED_MESSAGE          = 0x25,
    S_C_DESIGNATED_ACTION           = 0x26,
    C_S_DESIGNATED_ACTION           = 0x27,
    S_C_MAPCOMMAND_ACTION           = 0x28,
    S_C_REPORT_BOT_INFO             = 0x29,
    C_S_MATCH_ENQUEUE               = 0x2A,
    C_S_MATCH_CANCEL                = 0x2B,
    C_S_MATCH_ACCEPT                = 0x2C,
    S_C_MATCH_STATUS                = 0x2D,
    S_C_MATCH_FOUND                 = 0x2E,
    S_C_MATCH_ASSIGN                = 0x2F,
    S_C_MATCH_CANCELLED             = 0x30,
    S_C_MATCH_RESULT                = 0x31
};
#ifdef QT_CORE_LIB
Q_ENUM_NS(PacketType)
#endif

// ==================== 错误码定义 ====================

enum UploadErrorCode : quint8 {
    UPLOAD_ERR_UNKNOWN              = 0,
    UPLOAD_OK                       = 1,
    UPLOAD_ERR_MAGIC                = 2,
    UPLOAD_ERR_TOKEN                = 3,
    UPLOAD_ERR_FILENAME             = 4,
    UPLOAD_ERR_SIZE                 = 5,
    UPLOAD_ERR_IO                   = 6,
    UPLOAD_ERR_OVERFLOW             = 7
};

// ==================== 消息码定义 ====================

enum ErrorCode : quint8 {
    ERR_OK                          = 0,
    ERR_UNKNOWN                     = 1,
    ERR_PARAM_ERROR                 = 2,
    ERR_ALREADY_IN_GAME             = 3,
    ERR_ALREADY_IN_ROOM             = 4,
    ERR_NOT_IN_ROOM                 = 5,
    ERR_NOT_ROOM_HOST               = 6,
    ERR_COOLDOWN                    = 7,
    ERR_PERMISSION_DENIED           = 8,
    ERR_MAP_NOT_SUPPORTED           = 9,
    ERR_NAME_TOO_LONG               = 10,
    ERR_GAME_NAME_EXISTS            = 11,
    ERR_NO_BOTS_AVAILABLE           = 12,
    ERR_NOT_ENOUGH_PLAYERS          = 13,
    ERR_WAIT_HOST_TIMEOUT           = 14,
    ERR_CREATE_ERROR                = 15,
    ERR_TASK_TIMEOUT                = 16,
    ERR_CREATE_INTERRUPTED          = 17,
    ERR_TASK_INTERRUPTED            = 18,
    ERR_GAME_NOT_FOUND              = 19,
    ERR_GAME_FULL                   = 20,
    ERR_GAME_STARTED                = 21,
    ERR_DUPLICATE_NAME              = 22,
    ERR_BANNED_USER                 = 23,
    ERR_PLAYERS_NOT_READY           = 24,
    ERR_HOST_DATA_NOT_FOUND         = 25,
    ERR_BOT_NOT_ACTIVE              = 26,
    ERR_BOT_STATE_NOT_RIGHT         = 27,
    ERR_VERSION_SWITCH_FAILED       = 28,
    ERR_DUPLICATE_CLIENTID          = 29,
    ERR_INVALID_SESSION             = 30,
    ERR_ALREADY_IN_QUEUE            = 31,
    ERR_NOT_IN_QUEUE                = 32,
    ERR_MATCH_PROPOSAL_INVALID      = 33,
    ERR_PARTY_NOT_SUPPORTED         = 34,
    ERR_MATCH_COOLDOWN              = 35,
    ERR_WRONG_PASSWORD              = 36,
    ERR_ROOM_EXPIRED                = 37
};
#ifdef QT_CORE_LIB
Q_ENUM_NS(ErrorCode)
#endif

enum MessageCode : quint8 {
    MSG_HOST_JOINED_GAME            = 0,
    MSG_HOST_CREATED_GAME           = 1,
    MSG_CHECK_MAP_CRC               = 2,
    MSG_HOST_LEAVE_GAME             = 3,
    MSG_PLAYER_LEAVE_GAME           = 4,
    MSG_HOST_UNHOST_GAME            = 5,
    MSG_ROOM_HOST_CHANGE            = 6,
    MSG_REJECT_REJOIN               = 7,
    MSG_GAME_STATE_CHANGE           = 8,
    MSG_NOT_IN_ROOM                 = 9,
    MSG_STOP_PROTECTION             = 10,
    MSG_PLAYER_REPLACE_OK           = 11,
    MSG_SYNC_PROTECTION_TIME        = 12,
    MSG_ROOM_SETTINGS_CHANGED       = 13
};

enum GameState : quint8 {
    GAME_STATE_IDLE                 = 0,
    GAME_STATE_INROOM               = 1,
    GAME_STATE_STARTING             = 2,
    GAME_STATE_LOADING              = 3,
    GAME_STATE_STARTED              = 4,
    GAME_STATE_FINISHED             = 5
};
#ifdef QT_CORE_LIB
Q_ENUM_NS(GameState)
#endif

enum class BotState : quint8 {
    Unregistered                    = 0,
    Disconnected                    = 1,
    Connecting                      = 2,
    Connected                       = 3,
    Authenticated                   = 4,
    Idle                            = 5,
    Creating                        = 6,
    Reserved                        = 7,
    Waiting                         = 8,
    Starting                        = 9,
    Loading                         = 10,
    Started                         = 11,
    Finishing                       = 12
};

enum MatchCancelReason : quint8 {
    MATCH_CANCEL_NONE               = 0,
    MATCH_CANCEL_DECLINED           = 1,
    MATCH_CANCEL_TIMEOUT            = 2,
    MATCH_CANCEL_CREATE_FAILED      = 3,
    MATCH_CANCEL_JOIN_TIMEOUT       = 4,
    MATCH_CANCEL_DISCONNECT         = 5,
    MATCH_CANCEL_USER               = 6
};
#ifdef QT_CORE_LIB
Q_ENUM_NS(MatchCancelReason)
#endif

enum class PlayerState : quint8 {
    Offline                         = 0,
    Lobby                           = 1,
    CreatingRoom                    = 2,
    InRoom                          = 3,
    Starting                        = 4,
    Started                         = 5,
    Loading                         = 6,
    Loaded                          = 7,
    InGame                          = 8
};

enum TcpConnType {
    Tcp_Unknown                     = 0,
    Tcp_Upload                      = 1,
    Tcp_Custom                      = 2,
    Tcp_W3GS                        = 3
};

enum LaunchStateCode1 {
    LSC_IDLE                        = 0,
    LSC_CHECK_GETAWAY               = 1,
    LSC_SWITCH_VERSION              = 2,
    LSC_CLEANING_PROCESS            = 3,
    LSC_APPLYING_SETTINGS           = 4,
    LSC_COPYING_COMPONENTS          = 5,
    LSC_STARTING_PROCESS            = 6,
    LSC_CREATING_PROCESS            = 7,
    LSC_PATCHING_MEMORY             = 8,
    LSC_RESUMING_THREAD             = 9,
    LSC_WAITING_FOR_GAME            = 10,
    LSC_INJECTING_COMPONENTS        = 11,
    LSC_INITIALIZING_HOOKS          = 12,
    LSC_CHANGE_LAUNCH_MODE          = 13,
    LSC_CHECK_DISK_SPACE            = 14,
    LSC_SUCCESS                     = 100,

    LSC_ERR_GETAWAY_EMPTY           = 101,
    LSC_ERR_PATH_EMPTY              = 102,
    LSC_ERR_PATH_NOT_FOUND          = 103,
    LSC_ERR_INVALID_FILE            = 104,
    LSC_ERR_NOT_WAR3                = 105,
    LSC_SWITCH_VERSION_FAILED       = 106,
    LSC_ERR_ACCESS_DENIED           = 107,
    LSC_ERR_DISK_SPACE_LOW          = 108,

    LSC_ERR_KILL_FAILED             = 121,
    LSC_ERR_CREATE_PROC             = 122,
    LSC_ERR_CRASHED                 = 123,
    LSC_ERR_TIMEOUT                 = 124,

    LSC_ERR_COPY_FAILED             = 141,
    LSC_ERR_INJECT_FAILED           = 142,
    LSC_ERR_MEMORY_PATCH_FAILED     = 143
};

#pragma pack(push, 1)
struct SCServerInfo {
    quint16 listenPort;
    char displayName[32];
};

struct PacketHeader {
    quint16 magic;
    quint8 version;
    quint8 command;
    quint32 sessionId;
    quint64 seq;
    quint16 payloadLen;
    quint16 checksum;
    char signature[16];
};

struct SCMessagePacket {
    quint8 type;
    quint8 code;
    quint64 data;
    char tag[64];
    quint32 roomId; // 阶段 2 追加（0 表示无房间 / 非房间消息 / 旧端未携带）
};
static constexpr quint16 kSCMessagePacketBaseSize = 74;

struct CSRegisterPacket {
    char clientId[40];
    char hardwareId[65];
    char userName[32];
    char localIp[16];
    char publicIp[16];
    quint16 localPort;
    quint16 publicPort;
    quint8 natType;
};

struct SCRegisterPacket {
    quint32 sessionId;
    quint8 status;
};

struct SCPongPacket {
    quint8 status;
};

struct CSCommandPacket {
    char clientId[40];
    char userName[32];
    char roomName[32];
    char command[16];
    char text[200];
    quint8 flag;
    quint32 roomId; // 阶段 2 追加（0 表示无房间 / 旧端未携带）
};
static constexpr quint16 kCSCommandPacketBaseSize = 321;

struct SCCommandPacket {
    char clientId[40];
    char userName[32];
    char command[16];
    char text[200];
    quint32 roomId; // 阶段 2 追加（0 表示无房间 / 旧端未携带）
};
static constexpr quint16 kSCCommandPacketBaseSize = 288;

struct CSCheckMapCRCPacket {
    char crcHex[10];
};

struct SCCheckMapCRCPacket {
    char crcHex[10];
    quint8 exists;
};

struct SCUploadResultPacket {
    char crcHex[10];
    char fileName[64];
    quint8 status;
    quint8 reason;
};

struct CSPreJoinRoomPacket {
    quint8 joinSource;
    char userName[32];
    char roomName[32];
    char hostName[32];
    char clientId[64];
    char passWord[16]; // 可选字段：旧客户端可不带；含结尾 '\0'，有效密码最长 15
};

// 不含 passWord 的基础载荷长度，用于兼容旧客户端
static constexpr quint16 kCSPreJoinRoomPacketBaseSize =
        sizeof(quint8) + 32 + 32 + 32 + 64;

struct SCPreJoinRoomPacket {
    char userName[32];
    char hostName[32];
    quint8 status;
    quint8 errorCode;
    quint32 mapCRC;
    quint32 roomId; // 阶段 2 追加（成功时填目标房间 roomId，否则填 0）
};
static constexpr quint16 kSCPreJoinRoomPacketBaseSize = 70;

struct CSRoomPingPacket {
    union {
        quint64 probeId;
        quint64 clientSendTime; // 兼容旧字段名，线上内容现在是探测 ID
    };
    char targetHostName[32];
    char targetClientId[64];
};

struct SCRoomPongPacket {
    union {
        quint64 probeId;
        quint64 clientSendTime; // 兼容旧字段名，线上内容现在是探测 ID
    };
    quint8 currentPlayers;
    quint8 maxPlayers;
    char targetHostName[32];
    char targetClientId[64];
};

static_assert(sizeof(CSRoomPingPacket) == 104, "CSRoomPingPacket wire size changed");
static_assert(sizeof(SCRoomPongPacket) == 106, "SCRoomPongPacket wire size changed");

struct CSStartWar3Packet {
    char clientId[64];
    char userName[32];
    char roomName[32];
};

struct SCStartWar3Packet {
    quint8 status;
    quint8 errorCode;
    quint8 current;
    quint8 required;
};

struct CSReplaceSlotPacket {
    char userName[32];
    char clientId[64];
};

struct SCCustomUIMessagePacket {
    char id[16];
    char text[256];
    quint32 color;
    quint32 duration;
    quint8 effects;
    int fontSize;
};

struct CSUpdateProgressPacket {
    char clientId[64];
    char hostName[32];
    char roomName[32];
    char userName[32];
    quint8 protectionCountdown;
    quint8 progress;
    quint16 stateCode;
    quint8 isError;
};


typedef CSUpdateProgressPacket SCUpdateProgressPacket;

struct CSTranslatedMessagePacket {
    quint32 pid;
    quint32 flag;
    quint32 extraScope;
    char message[512];
};

struct SCDesignatedActionPacket {
    quint8 actionId;
    quint32 interval;
    quint32 pid;
    char data[64];
    char userName[32];
};

struct CSDesignatedActionPacket {
    quint8 actionType;
    quint32 dataSize;
    char data[64];
    char userName[32];
};

struct SCSendSyncMapCommandPacket {
    char receivedMapCommand[32];
};

struct SCReportBotInfoPacket {
    char roomName[32];
    char hostName[32];
    char userName[32];
    char address[64];
    quint16 port;
    BotState botState;
    bool isLocal;
    char serverName[64];
    quint32 roomId; // 阶段 2 追加（该 Bot 当前房间 roomId，无房间时为 0）
};
static constexpr quint16 kSCReportBotInfoPacketBaseSize = 228;

struct MatchPlayerWire {
    char userName[32];
    char clientId[40];
    quint16 score;
    quint8 team;
    quint8 slot;
    quint8 accepted;
};

struct CSMatchEnqueuePacket {
    char clientId[40];
    char userName[32];
    char mode[16];
    quint32 partyId;
};

struct CSMatchCancelPacket {
    char clientId[40];
};

struct CSMatchAcceptPacket {
    char clientId[40];
    quint32 matchId;
    quint8 accept;
};

struct SCMatchStatusPacket {
    quint32 elapsedSec;
    quint16 searchRadius;
    quint16 score;
    quint8 state;
};

struct SCMatchFoundPacket {
    quint32 matchId;
    char mode[16];
    quint32 acceptDeadlineUnix;
    quint8 playerCount;
    MatchPlayerWire players[10];
};

struct SCMatchAssignPacket {
    quint32 matchId;
    char roomName[32];
    char password[16];
    char hostAddress[64];
    quint16 hostPort;
    char mode[16];
    quint8 playerCount;
    MatchPlayerWire players[10];
};

struct SCMatchCancelledPacket {
    quint32 matchId;
    quint8 reason;
};

struct MatchPlayerResultWire {
    char userName[32];
    char clientId[40];
    char heroCode[8];
    quint16 oldScore;
    qint16 deltaScore;
    quint16 newScore;
    quint8 team;
    quint8 slot;
    quint16 kills;
    quint16 deaths;
    quint16 assists;
    quint16 lastHits;
    quint16 denies;
    quint8 isWinner;
    quint8 isMvp;
    quint8 isAbandon;
    quint8 isSvp;
};

struct SCMatchResultPacket {
    quint32 matchId;
    quint8 winnerTeam;
    quint16 durationSec;
    quint8 playerCount;
    MatchPlayerResultWire players[10];
};

static_assert(sizeof(SCMessagePacket) == 78, "SCMessagePacket wire size changed");
static_assert(sizeof(CSCommandPacket) == 325, "CSCommandPacket wire size changed");
static_assert(sizeof(SCCommandPacket) == 292, "SCCommandPacket wire size changed");
static_assert(sizeof(SCPreJoinRoomPacket) == 74, "SCPreJoinRoomPacket wire size changed");
static_assert(sizeof(SCReportBotInfoPacket) == 232, "SCReportBotInfoPacket wire size changed");
static_assert(sizeof(MatchPlayerWire) == 77, "MatchPlayerWire wire size changed");
static_assert(sizeof(CSMatchEnqueuePacket) == 92, "CSMatchEnqueuePacket wire size changed");
static_assert(sizeof(CSMatchCancelPacket) == 40, "CSMatchCancelPacket wire size changed");
static_assert(sizeof(CSMatchAcceptPacket) == 45, "CSMatchAcceptPacket wire size changed");
static_assert(sizeof(SCMatchStatusPacket) == 9, "SCMatchStatusPacket wire size changed");
static_assert(sizeof(SCMatchFoundPacket) == 795, "SCMatchFoundPacket wire size changed");
static_assert(sizeof(SCMatchAssignPacket) == 905, "SCMatchAssignPacket wire size changed");
static_assert(sizeof(SCMatchCancelledPacket) == 5, "SCMatchCancelledPacket wire size changed");
#pragma pack(pop)

}

using namespace Protocol;

#endif // PROTOCOL_H
