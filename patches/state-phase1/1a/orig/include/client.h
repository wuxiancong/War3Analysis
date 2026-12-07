#ifndef CLIENT_H
#define CLIENT_H

#include <QAbstractSocket>
#include <QReadWriteLock>
#include <QHostAddress>
#include <QDataStream>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QMetaType>
#include <QPointer>
#include <QObject>
#include <QVector>
#include <QTimer>
#include <QHash>
#include <QSet>

#include <chrono>

#include "anticheatmonitor.h"
#include "command.h"
#include "logger.h"
#include "netmanager.h"
#include "protocol.h"
#include "war3map.h"

// 前置声明
class Bot;
class BnetSRP3;

// ============================================================================
// 1. 网络协议与认证枚举 (Protocol & Auth Enums)
// ============================================================================

// 登录协议版本
enum LoginProtocol {
  Protocol_Old_0x29           = 0x29, // 旧版 (DoubleHash)
  Protocol_Logon2_0x3A        = 0x3A, // 中期 (同0x29算法)
  Protocol_SRP_0x53           = 0x53  // 新版 (SRP NLS)
};

// TCP 协议 ID (BNET)
enum BNCSPacketID {
  SID_NULL                    = 0x00, // [C->S] 空包
  SID_STOPADV                 = 0x02, // [C->S] 停止广播
  SID_GETADVLISTEX            = 0x09, // [C->S] 房间列表响应
  SID_ENTERCHAT               = 0x0A, // [C->S] 进入聊天
  SID_GETCHANNELLIST          = 0x0B, // [C->S] 获取频道列表
  SID_JOINCHANNEL             = 0x0C, // [C->S] 加入频道
  SID_CHATCOMMAND             = 0x0E, // [C->S] 聊天命令
  SID_CHATEVENT               = 0x0F, // [C->S] 聊天事件
  SID_STARTADVEX3             = 0x1C, // [C->S] 创建房间(TFT)
  SID_PING                    = 0x25, // [C->S] 心跳包
  SID_LOGONRESPONSE           = 0x29, // [C->S] 登录响应(旧)
  SID_LOGONRESPONSE2          = 0x3A, // [C->S] 登录响应(中)
  SID_NETGAMEPORT             = 0x45, // [C->S] 游戏端口通知
  SID_AUTH_INFO               = 0x50, // [C->S] 认证信息
  SID_AUTH_CHECK              = 0x51, // [C->S] 版本检查
  SID_AUTH_ACCOUNTCREATE      = 0x52, // [C->S] 账号创建
  SID_AUTH_ACCOUNTLOGON       = 0x53, // [C->S] SRP登录请求
  SID_AUTH_ACCOUNTLOGONPROOF  = 0x54, // [C->S] SRP登录验证
  SID_SETEMAIL                = 0x59  // [C->S] 绑定账号邮箱（登录返回 0x0E 时需要）
};

// W3GS 协议 ID 定义 (TCP 游戏逻辑 & UDP 局域网广播)
enum W3GSPacketID {
  // --- 基础握手与心跳 (TCP) ---
  W3GS_PING_FROM_HOST         = 0x01, // [S->C] 主机发送的心跳包 (每30秒)
  W3GS_PONG_TO_HOST           = 0x46, // [C->S] 客户端回复的心跳包
    
  // --- 房间/大厅信息 (TCP   ) ---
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

// 离开游戏原因
enum LeaveReason {
  LEAVE_DISCONNECT            = 0x01, // 掉线
  LEAVE_NORMAL                = 0x08, // 主动离开
  LEAVE_KICKED                = 0x0C, // 被踢出
  LEAVE_LOBBY                 = 0x0D  // 离开大厅
};

// 拒绝加入原因
enum RejectReason {
  GAME_NOT_FOUND              = 0x01, // 游戏未找到
  BAD_GAME                    = 0x05, // 指定的游戏不存在
  GAME_CLOSED                 = 0x06, // 游戏已关闭
  FULL_OLD                    = 0x07, // 房间已满(旧)
  FULL                        = 0x09, // 房间已满
  REQUIRES_PASS               = 0x0A, // 需要密码
  TOURNAMENT_REQ              = 0x0B, // 需要进入锦标赛模式
  TOO_POOR                    = 0x0D, // 指积分不足
  SOLO_REQ                    = 0x0E, // 需要单人模式
  CHANNEL_RESTRICTED          = 0x0F, // 频道限制
  STARTED                     = 0x10, // 游戏已开始
  GENERIC_ERROR               = 0x1B, // 版本不匹配、地图不匹配或被主机拉黑
  MAP_AUTH_FAILED             = 0x1D, // 地图验证失败
  WRONGPASS                   = 0x27  // 密码错误
};

// ============================================================================
// 2. 游戏配置与环境枚举 (Game Configuration Enums)
// ============================================================================

// 基础游戏类型
enum BaseGameType {
  Type_All                    = 0x00, // 所有类型
  Type_Melee                  = 0x02, // 常规对战
  Type_FFA                    = 0x03, // 混战
  Type_1v1                    = 0x04, // 单挑
  Type_CTF                    = 0x05, // 夺旗
  Type_Greed                  = 0x06, // 贪婪
  Type_Slaughter              = 0x07, // 屠宰
  Type_SuddenDeath            = 0x08, // 猝死模式
  Type_Ladder                 = 0x09, // 天梯
  Type_UMS                    = 0x0A, // 自定义地图(UMS)
  Type_TeamMelee              = 0x0B, // 团队对战
  Type_TeamFFA                = 0x0C, // 团队混战
  Type_TeamCTF                = 0x0D, // 团队夺旗
  Type_TopVsBottom            = 0x0F, // 上下半场
  Type_IronManLadder          = 0x10, // 铁人天梯
  Type_PGL                    = 0x20  // 专业联赛
};

// 房间创建/广播状态 (SID_STARTADVEX3 响应)
enum GameCreationStatus {
  GameCreate_Ok               = 0x00, // 创建成功
  GameCreate_NameExists       = 0x01, // 失败：房间名已存在
  GameCreate_TypeUnavailable  = 0x02, // 失败：游戏类型不可用
  GameCreate_Error            = 0x03, // 失败：通用错误
  GameCreate_MapNotExists     = 0x04  // 失败：地图不存在
};

// 游戏布局/队伍设置
enum GameLayoutStyle {
  Melee                       = 0x00, // 标准 (可换队)
  FreeForAll                  = 0x01, // 混战
  OneVsOne                    = 0x02, // 1v1
  CustomForces                = 0x03, // 自定义 (DotA/RPG必选)
  Ladder                      = 0x04  // 天梯
};

// 游戏类型标志位
enum GameTypeFlags {
  Flag_None                   = 0x0000,
  Flag_Expansion              = 0x2000, // 冰封王座
  Flag_FixedTeams             = 0x4000, // 固定队伍
  Flag_Official               = 0x8000  // 官方地图
};

// 组合游戏类型 (版本+类型)
enum ComboGameType {
  Game_RoC_Custom             = 0x0001, // 混乱之治 自定义
  Game_TFT_Custom             = 0x2001, // 冰封王座 自定义
  Game_TFT_Official           = 0xC009  // 冰封王座 官方对战
};

// 子游戏类型
enum SubGameType {
  SubType_None                = 0x00,
  SubType_Blizzard            = 0x42,
  SubType_Scenario            = 0x43,
  SubType_Internet            = 0x49,
  SubType_Load                = 0x4C,
  SubType_Save                = 0x53
};

// 游戏版本提供商
enum ProviderVersion {
  Provider_RoC                = 0x00000000, // 混乱之治
  Provider_SC_BW              = 0x000000FF, // 星际争霸
  Provider_TFT_New            = 0x000003FF, // 冰封王座(新)
  Provider_All_Bits           = 0xFFFFFFFF
};

// 天梯类型
enum LadderType {
  Ladder_None                 = 0x00000000,
  Ladder_Standard             = 0x00000001,
  Ladder_IronMan              = 0x00000003
};

// ============================================================================
// 3. 玩家、槽位与动作枚举 (Player, Slot & Action Enums)
// ============================================================================

// 槽位状态
enum SlotStatus {
  Open                        = 0x00, // 开放
  Close                       = 0x01, // 关闭
  Occupied                    = 0x02  // 占用
};

// 地图下载状态
enum DownloadStatus {
  DownloadStart               = 0,   // 0-99%
  Completed                   = 100, // 100%
  NotStarted                  = 255  // 无地图
};

// 队伍定义
enum class SlotTeam : quint8 {
  Sentinel                    = 0, // 近卫
  Scourge                     = 1, // 天灾
  Observer                    = 12 // 裁判/观众
};

// 种族定义
enum class SlotRace : quint8 {
  Human                       = 0x01, // 人族
  Orc                         = 0x02, // 兽族
  NightElf                    = 0x04, // 暗夜
  Undead                      = 0x08, // 不死
  Random                      = 0x20, // 随机
  Selectable                  = 0x40, // 可选

  // DotA 专用别名
  Sentinel                    = NightElf,
  Scourge                     = Undead,
  Observer                    = Random
};

// 玩家控制类型
enum PlayerController {
  Human                       = 0x00, // 玩家
  Computer                    = 0x01  // 电脑
};

// 电脑难度
enum ComputerLevel {
  Easy                        = 0x00, // 简单
  Normal                      = 0x01, // 中等
  Insane                      = 0x02  // 疯狂
};

// 玩家动作分类 (用于动作流解析与反作弊分析)
enum class PlayerActionCategory {
  Unknown,
  GameControl,                        // 0x01 暂停 / 0x02 恢复 / 0x03~0x05 游戏速度 / 0x06~0x07 存盘
  UnitOrder,                          // 0x10 无目标命令 / 0x11 点目标 / 0x12 单位目标 / 0x13 丢物品 / 0x14 迷雾命令 / 0x15 双目标+物品
  Selection,                          // 0x16 选中 / 0x17 编队 / 0x18 选队 / 0x19 子队 / 0x1A 预选子队 / 0x1B 选单单位
  ItemAndUI,                          // 0x1C 地面物品 / 0x1D 取消复活 / 0x1E 取消建造 / 0x61 ESC / 0x66 技能菜单 / 0x67 建造菜单 / 0x68 地图标记 / 0x69~0x6A 对话框
  Chat,                               // 0x60 触发聊天事件
  SyncData,                           // 0x6B~0x6E / 0x70~0x74 GameCache 同步 (DotA 战绩走 0x6B)
  Trigger                             // 0x62 剧情触发器 / 0x63 同步就绪 / 0x64~0x65 可跟踪对象
};

// ============================================================================
// 4. 聊天、指令与视觉效果枚举 (Chat, Command & Effect Enums)
// ============================================================================

// 聊天标志
enum ChatFlag {
  Message                     = 0x10, // 普通消息
  TeamChange                  = 0x11, // 队伍变更
  ColorChange                 = 0x12, // 颜色变更
  RaceChange                  = 0x13, // 种族变更
  HandicapChange              = 0x14, // 让步变更
  Scope                       = 0x20  // 聊天范围
};

// 聊天范围 (与 MessageScope 对应)
enum ChatScope {
  All                         = 0x00, // 所有人
  Allies                      = 0x01, // 仅盟友
  Observers                   = 0x02, // 仅观察者
  Directed                    = 0x03  // 指定玩家
};

// 消息范围
enum MessageScope {
  SCOPE_ALL                   = 0x00, // 发送给所有人 (All)
  SCOPE_ALLIES                = 0x01, // 发送给盟友 (Allies)
  SCOPE_OBSERVERS             = 0x02, // 发送给观察者 (Observers)
  SCOPE_DIRECTED              = 0x03  // 定向消息/私聊 (Directed/Private)
};

// 命令来源
enum CommandSource {
  From_Unknow                 = 0x00, // 未知来源的命令
  From_Client                 = 0x01, // 客户端输入命令
  From_Server                 = 0x02  // 服务端输入命令
};
Q_DECLARE_METATYPE(CommandSource)

// UI 文本效果
enum TextEffect {
  EF_NONE                     = 0,
  EF_BLINK                    = 1, // 1 << 0 闪烁
  EF_FADEIN                   = 2, // 1 << 1 淡入
  EF_FADEOUT                  = 4  // 1 << 2 淡出
};

// ============================================================================
// 5. 数据结构与模型定义 (Data Structures & Models)
// ============================================================================

// 游戏槽位数据
struct GameSlot {
  quint8 pid                  = 0;   // 玩家ID
  quint8 downloadStatus       = 0;   // 下载进度 (0-100, 255=无)
  quint8 slotStatus           = 0;   // 状态 (Open/Closed/Occupied)
  quint8 computer             = 0;   // 是否电脑 (0=人, 1=电脑)
  quint8 team                 = 0;   // 队伍ID
  quint8 color                = 0;   // 颜色ID
  quint8 race                 = 32;  // 种族标识 (默认随机)
  quint8 computerType         = 1;   // 电脑难度
  quint8 handicap             = 100; // 生命值百分比
};

// 游戏创建信息
struct GameCreateInfo {
  quint32 botId               = 0;
  QString clientId            = "";
  QString hostName            = "";
  QString roomName            = "";
  QString passWord            = "";
  QString gameMode            = "";
  bool isSolo                 = false;
  QString mapName             = "";
  QString mapPath             = "";
  quint32 mapCRC              = 0;

  quint16 port                = 0;
  quint8 maxPlayers           = 10;
  quint8 currentPlayerCount   = 0;

  qint64 createTime           = 0;
  bool hostJoined             = false;
  qint64 hostJoindeTime       = 0;
  qint64 gameStartingTime     = 0;
  qint64 gameStartedTime      = 0;
  qint64 gameEndedTime        = 0;
  CommandSource commandSource;
};

// 战网游戏列表项
struct GameListInfo {
  unsigned int settings;
  unsigned int languageId;
  unsigned short port;
  std::wstring ipAddress;     // 例如 L"192.168.1.1"
  unsigned int status;
  std::wstring statusDesc;    // 状态描述，例如 L"公开(OPEN)"
  unsigned int elapsedTime;   // 已开始时间(秒)

  std::wstring gameName;      // 游戏名称
  std::wstring password;      // 游戏密码
  std::wstring statStringRaw; // 原始状态字符串

  char freeSlots;             // 空闲槽位
  std::string hostCounter;    // 主机计数(Hex)
};

// 游戏配置数据
struct GameConfig {
  QString roomName;
  QString passWord;
  ProviderVersion providerVersion;
  ComboGameType comboGameType;
  SubGameType subGameType;
  LadderType ladderType;
};

// 玩家运行时数据
struct PlayerData {
  qint64 joinedTime                             = 0;
  qint64 downloadStartTime                      = 0;
  qint64 lastSpeedUpdateTime                    = 0;
  qint64 secondStartTime                        = 0;
  qint64 lastDownloadTime                       = 0;
  qint64 lastResponseTime                       = 0;
  double currentSpeedKBps                       = 0.0;

  QString name;
  QString clientId;
  QTcpSocket *socket                            = nullptr;
  QTextCodec *codec                             = nullptr;
  QHostAddress extIp;
  QHostAddress intIp;
  QString language;

  quint32 lastDownloadOffset                    = 0;
  quint32 currentDownloadOffset                 = 0;
  quint32 bytesSentInWindow                     = 0;
  quint32 bytesSentThisSecond                   = 0;
  quint32 currentLatency                        = 0;
  QHash<quint32, qint64> pendingGamePingProbes;
  qint64 lastPingUpdateTime                     = 0;

  quint16 extPort                               = 0;
  quint16 intPort                               = 0;

  JoinSource joinSource                         = Unknown;

  quint8 pid                                    = 0;
  bool isVisualHost                             = false;
  bool isDownloadStart                          = false;
  bool isFinishedLoading                        = false;
  bool isRealConnection                         = false;
  bool isReady                                  = false;
  int readyCountdown                            = 10;
  qint64 lastCountdownTick                      = 0;
  qint64 loadDurationMs                         = 0;
};
Q_DECLARE_METATYPE(PlayerData)

// 玩家重新加入冷却记录
struct PlayerRejoin {
  qint64 leaveTime;
  bool isVisualHost;
};

// 解析后的玩家动作参数
struct ParsedPlayerAction {
  quint8 actionId                               = 0;
  PlayerActionCategory category                 = PlayerActionCategory::Unknown;
  QString actionName;
  int payloadLength                             = 0;
  QByteArray payload;

  // 基础参数解析
  float targetX                                 = 0.0f;
  float targetY                                 = 0.0f;
  bool hasTargetPos                             = false;
  quint32 targetUnitId1                         = 0;
  quint32 targetUnitId2                         = 0;
  QString chatText;
  quint32 orderId                               = 0;    // 指令 Order / 技能 FourCC（物品瞬移以 useslot 0xD0028..0xD002D 为准）
  QString syncCacheName;
  QString syncMissionKey;
  QString syncKey;
  quint32 syncValue                             = 0;
  bool hasSyncData                              = false;
};

// 紧凑型单条动作历史记录 (用于赛后 3D 轨迹还原与 AI 反作弊分析)
struct ActionRecord {
  quint32 timeOffsetMs                          = 0;    // 游戏开始以来的毫秒偏移
  quint8 actionId                               = 0;    // 0x11, 0x12, 0x60, 0x6B 等
  float x                                       = 0.0f; // 移动或技能目标 X
  float y                                       = 0.0f; // 移动或技能目标 Y
  quint32 targetId                              = 0;    // 目标单位或物品 Handle ID
  quint32 orderId                               = 0;    // 指令 Order / 技能 FourCC
  QString extra                                 = "";   // 聊天文本 或 DotA 键值对
};

// 单个玩家整场比赛的动作数据集
struct PlayerMatchActionLog {
  QString matchId                               = "";   // 比赛唯一标识
  QString playerName                            = "";   // 玩家名字
  QString clientId                              = "";   // 平台客户端 ID
  quint8 pid                                    = 0;    // 局内 PID
  quint32 heroId                                = 0;    // 英雄四字符 ID (如 'H008')
  qint64 gameStartMs                            = 0;    // 游戏正式开始物理时间戳
  qint64 gameEndMs                              = 0;    // 游戏结束物理时间戳
  int sentinelComputers                         = 0;    // 近卫电脑数量 (0..5)
  int scourgeComputers                          = 0;    // 天灾电脑数量 (0..5)
  QMap<int, QString> roomPlayers;                       // 局内玩家编号(DotA槽位颜色1..5/7..11及网络PID) -> 真实玩家名称
  QVector<ActionRecord> records;                        // 整场动作序列
};

// 原始玩家动作包数据
struct PlayerAction {
  quint8 pid;
  QByteArray data;
};

// 多语言消息封装 (自动回退支持)
struct MultiLangMsg {
  QHash<QString, QString> msgs;
  QString defaultMsg;

  // 默认构造
  MultiLangMsg() {}

  // 便捷初始化 (中/英)
  MultiLangMsg(const QString &cn, const QString &en) {
    msgs["CN"] = cn;
    msgs["EN"] = en;
    defaultMsg = en;
  }

  // 链式添加语言文本
  MultiLangMsg &add(const QString &lang, const QString &txt) {
    msgs[lang] = txt;
    if (defaultMsg.isEmpty())
      defaultMsg = txt;
    return *this;
  }

  // 获取对应语言消息 (自动回退至默认语言)
  QString get(const QString &lang) const {
    return msgs.value(lang, defaultMsg);
  }
};

// 流操作符重载
QDataStream &operator<<(QDataStream &out, const PlayerData &data);
QDataStream &operator>>(QDataStream &in, PlayerData &data);

// ============================================================================
// Client 主类定义
// ============================================================================

class Client : public QObject {
  Q_OBJECT
  friend class Command;

public:
  // --- 常量定义 ---
  static const quint8 BNET_HEADER = 0xFF;
  static const int MAX_CHUNK_SIZE = 1442;

  // --- 结构体定义 ---
  struct MatchRosterLock {
    QString clientId;
    QString userName;
    int slot = -1;
  };

  // --- 构造与析构 ---
  explicit Client(QObject *parent, const quint32 id, const QString &userName, const QString &passWord, const LoginProtocol loginProtocol);
  ~Client();

  // ==========================================================================
  // 公共接口：网络连接与主机管理 (Connection & Host Network)
  // ==========================================================================
  bool isLocal() const;                                                                                                                                                                                         // 是否为本地模式
  void checkRealConnection();                                                                                                                                                                                   // 检查所有玩家连接
  QString listenAddr() const;                                                                                                                                                                                   // 获取监听地址
  quint16 listenPort() const;                                                                                                                                                                                   // 获取监听端口
  bool bindToRandomPort();                                                                                                                                                                                      // 绑定随机 UDP 端口
  void setIsLocal(bool isLocal);                                                                                                                                                                                // 设置为本地模式
  QUdpSocket *getUdpSocket() const;                                                                                                                                                                             // 获取 UdpSocket
  void syncPlayerReadyStates();                                                                                                                                                                                 // 同步玩家准备状态
  Q_INVOKABLE bool isConnected() const;                                                                                                                                                                         // 是否已经连接
  Q_INVOKABLE bool isConnecting() const;                                                                                                                                                                        // 是否正在连接
  Q_INVOKABLE bool isLaunching() const;                                                                                                                                                                         // 是否正在启动
  void setIsLaunching(bool launching);                                                                                                                                                                          // 设置启动状态
  bool isEveryoneReadyInGame() const;                                                                                                                                                                           // 检查局内玩家是否均已准备
  Q_INVOKABLE void disconnectFromHost();                                                                                                                                                                        // 断开主机连接
  QString getLocalPrimaryIPv4() const;                                                                                                                                                                          // 获取主要 IPv4
  bool isBlackListedPort(quint16 port);                                                                                                                                                                         // 检查端口黑名单
  QStringList availableLocalIps() const;                                                                                                                                                                        // 获取本机可用 IPv4
  void getListenAddr(bool needLog = true);                                                                                                                                                                      // 获取控制监听地址
  quint16 getListenPort(bool needLog = true);                                                                                                                                                                   // 获取控制监听端口
  quint32 ipToUint32(const QString &ipAddress);                                                                                                                                                                 // IP 转 uint32
  quint32 ipToUint32(const QHostAddress &address);                                                                                                                                                              // IP 转 uint32
  bool isPrivateOrLocalIp(const QString &ipString);                                                                                                                                                             // 判断是否为局域网/私有 IP
  Q_INVOKABLE bool disconnectPlayerByPid(quint8 pid);                                                                                                                                                           // 断开指定 PID 玩家
  void writeIpToStreamWithLog(QDataStream &out, const QHostAddress &ip);                                                                                                                                        // IP 地址写入流
  Q_INVOKABLE bool disconnectPlayerByUserName(const QString &userName);                                                                                                                                         // 断开指定用户名玩家
  Q_INVOKABLE bool disconnectPlayerByClientId(const QString &clientId);                                                                                                                                         // 断开指定 ClientId 玩家
  Q_INVOKABLE void connectToHost(const QString &address = "", quint16 port = 0);                                                                                                                                // 连接远程主机
  QString socketErrorToString(QAbstractSocket::SocketError err, const QString &errString);                                                                                                                      // Socket 错误转文本
  Q_INVOKABLE void setCredentials(const QString &user, const QString &pass, LoginProtocol protocol = Protocol_SRP_0x53);                                                                                        // 设置认证信息

  // ==========================================================================
  // 公共接口：战网与频道交互 (Battle.net & Channel)
  // ==========================================================================
  void enterChat();                                                                                                                                                                                             // 进入聊天室
  void createAccount();                                                                                                                                                                                         // 注册战网账号
  void requestChannelList();                                                                                                                                                                                    // 请求频道列表
  void joinRandomChannel();                                                                                                                                                                                     // 加入随机频道
  QString getBnetPacketName(BNCSPacketID id);                                                                                                                                                                   // 获取包名
  void joinChannel(const QString &channelName);                                                                                                                                                                 // 加入指定频道
  QVector<GameListInfo> parseGameList(const char *buf, int len);                                                                                                                                                // 解析游戏列表

  // ==========================================================================
  // 公共接口：游戏生命周期管理 (Game Lifecycle)
  // ==========================================================================
  void updateAdv();                                                                                                                                                                                             // 更新局域网/战网广播
  void startGame();                                                                                                                                                                                             // 正式开始游戏
  void abortGame();                                                                                                                                                                                             // 中断游戏启动
  void startLoadGame();                                                                                                                                                                                         // 开始加载游戏
  void startGameCountdown();                                                                                                                                                                                    // 启动倒计时
  void stopAdv(const QString &context = "None");                                                                                                                                                                // 停止广播
  void cancelGame(const QString &stopReason = "CancelGame");                                                                                                                                                    // 取消/解散游戏
  void resetGame(const QString &stopReason = "ResetGame");                                                                                                                                                      // 重置游戏房间
  void startProtectionTick(const QString &startFrom);                                                                                                                                                           // 启动保护倒计时
  void stopProtectionTick(const QString &stopFrom);                                                                                                                                                             // 停止保护倒计时
  void changeGameCreateInfo(Client *targetClient, const GameCreateInfo &gameCreateInfo);                                                                                                                        // 更改游戏信息
  bool updateRoomSettings(const QString &roomName, const QString &passWord, const QString &gameMode);                                                                                                           // 热更新房间名/密码/模式
  void executeStartSequence(quint8 current, quint8 required, const QByteArray &whitelistData);                                                                                                                  // 执行启动流程
  void createGame(const QString &roomName, const QString &passWord, ProviderVersion providerVersion, ComboGameType comboGameType, SubGameType subGameType, LadderType ladderType, CommandSource commandSource); // 创建游戏房间

  // ==========================================================================
  // 公共接口：房间与状态查询 (Room State & Queries)
  // ==========================================================================
  quint32 getMapCRC() const;                                                                                                                                                                                    // 获取地图 CRC
  QString getIniPath() const;                                                                                                                                                                                   // 获取配置文件路径
  bool isSoloMode() const;                                                                                                                                                                                      // 是否为单挑模式
  bool isHostJoined() const;                                                                                                                                                                                    // 房主是否已加入
  bool isGameUnderway() const;                                                                                                                                                                                  // 游戏是否正在进行
  void setSoloMode(bool enable);                                                                                                                                                                                // 设置单挑模式
  void setBotFlag(bool isBot);                                                                                                                                                                                  // 设置机器人标志
  QString getRoomPassword() const { return m_gameConfig.passWord; }                                                                                                                                             // 获取当前房间密码
  bool hasRoomPassword() const { return !m_gameConfig.passWord.isEmpty(); }                                                                                                                                     // 房间是否加密
  bool isStartSequenceLocked() const;                                                                                                                                                                           // 启动流程是否被锁定
  quint8 getProtectionRemaining() const;                                                                                                                                                                        // 获取剩余保护时间
  quint16 getGameTickInterval() const;                                                                                                                                                                          // 获取同步 Tick 间隔
  void setGameCreator(QString creatorName);                                                                                                                                                                     // 设置游戏创建者
  QString getActivedMapCommand() const;                                                                                                                                                                         // 获取已激活地图命令
  void setBotDisplayName(const QString &name);                                                                                                                                                                  // 设置 Bot 显示名称
  bool isVisualHostSend(quint8 pid) const;                                                                                                                                                                      // 是否由虚拟主机发送
  bool isOwner(const QString &senderClientId) const;                                                                                                                                                            // 是否为房间主人
  void setGameTickInterval(quint16 interval = 10);                                                                                                                                                              // 设置同步 Tick 间隔
  bool isMapCommand(const QString &message) const;                                                                                                                                                              // 是否为地图命令
  void setMaxDownloadSpeed(quint32 kbps);                                                                                                                                                                       // 设置地图最大下载速度
  void setGameState(const GameState gameState, const QString &clientId = "");                                                                                                                                   // 设置游戏状态

  // ==========================================================================
  // 公共接口：玩家与槽位管理 (Players & Slots)
  // ==========================================================================
  void updateCountdowns();                                                                                                                                                                                      // 刷新未就绪倒计时
  quint8 getBotPid() const;                                                                                                                                                                                     // 获取 Bot 的局内 PID
  void initBotPlayerData();                                                                                                                                                                                     // 初始化 Bot 自身玩家数据
  void checkPlayerTimeout();                                                                                                                                                                                    // 检查玩家响应超时
  quint8 getHostPid() const;                                                                                                                                                                                    // 获取房主的局内 PID
  quint8 findFreePid() const;                                                                                                                                                                                   // 分配未被占用的 PID
  QString getHostName() const;                                                                                                                                                                                  // 获取房主名字
  quint8 getTotalSlots() const;                                                                                                                                                                                 // 获取总槽位数
  quint8 getMaxPlayers() const;                                                                                                                                                                                 // 获取最大玩家数
  quint8 getHumanCount() const;                                                                                                                                                                                 // 获取真人玩家数量
  quint8 getOccupiedSlots() const;                                                                                                                                                                              // 获取已占用槽位数
  QString getSlotInfoString() const;                                                                                                                                                                            // 获取槽位文本信息
  Q_INVOKABLE void clearMatchRoster();                                                                                                                                                                          // 清理比赛阵容
  void swapSlots(int slot1, int slot2);                                                                                                                                                                         // 交换两个槽位
  QVector<GameSlot> getGameSlots() const;                                                                                                                                                                       // 获取槽位数据列表
  QStringList getClientIdsInRoom() const;                                                                                                                                                                       // 获取房内所有客户端ID列表
  int getSlotIndexByPid(quint8 pid) const;                                                                                                                                                                      // 根据 PID 获取槽位索引
  bool isSlotOccupied(int slotIndex) const;                                                                                                                                                                     // 槽位是否被占用
  QString getClientIdByPid(quint8 pid) const;                                                                                                                                                                   // 根据 PID 获取 ClientId
  QTextCodec *getCodecByPid(quint8 pid) const;                                                                                                                                                                  // 根据 PID 获取字符编码
  QString getPlayerNameByPid(quint8 pid) const;                                                                                                                                                                 // 根据 PID 获取玩家名字
  QHash<quint8, PlayerData> getPlayers() const;                                                                                                                                                                 // 获取所有玩家运行时数据
  QMap<int, QString> getDotaPlayerNameMap() const;                                                                                                                                                              // 获取局内编号到真实玩家名映射
  quint8 getPidBySocket(QTcpSocket *socket) const;                                                                                                                                                              // 根据 Socket 获取 PID
  QString getUserNameBySocket(QTcpSocket *socket) const;                                                                                                                                                        // 根据 Socket 获取用户名
  quint8 getPidByUserName(const QString &userName) const;                                                                                                                                                       // 根据用户名查 PID
  quint8 getPidByClientId(const QString &clientId) const;                                                                                                                                                       // 根据 ClientId 查 PID
  QTextCodec *getCodecBySocket(QTcpSocket *socket) const;                                                                                                                                                       // 根据 Socket 获取编码
  bool hasPlayerByUserName(const QString &userName) const;                                                                                                                                                      // 房间是否存在用户名
  bool hasPlayerByClientId(const QString &clientId) const;                                                                                                                                                      // 房间是否存在客户端ID
  PreJoinData getClientIdByPreJoinName(const QString &userName);                                                                                                                                                // 获取预加入缓存数据
  void handlePlayerLeave(quint8 pidToRemove, LeaveReason leaveReason);                                                                                                                                          // 处理玩家离开
  quint8 getPidByClientIdAndUserName(const QString &clientId, const QString &userName) const;                                                                                                                   // 组合查询
  Q_INVOKABLE void setMatchRoster(QStringList clientIds, QStringList userNames, QList<int> slotIndexes);                                                                                                        // 设置比赛阵容

  // ==========================================================================
  // 公共接口：消息提示与广播 (Messaging & Broadcast)
  // ==========================================================================
  void broadcastSlotInfo(quint8 excludePid = m_botPid);                                                                                                                                                         // 广播槽位状态
  void broadcastLoadingTimes(bool isCustomMessage = true);                                                                                                                                                      // 广播加载耗时
  void broadcastWelcomeMessage(bool isCustomMessage = true);                                                                                                                                                    // 广播欢迎语
  void sendHandshakeSequence(quint8 targetPid, QTcpSocket *socket);                                                                                                                                             // 发送握手
  void sendAccessDeniedMessage(quint8 targetPid, const QString &command);                                                                                                                                       // 发送越权拒绝
  void sendStartConditionFailedMessage(quint8 targetPid, int current, int required);                                                                                                                            // 开始条件不足
  void broadcastPacket(const QByteArray &packet, quint8 excludePid, bool includeOnly = false);                                                                                                                  // 广播数据包
  void broadcastChatMessage(const MultiLangMsg &msg, quint8 fromPid = m_botPid, quint8 scop = 0);                                                                                                               // 广播多语言聊天
  void relayPlayerMessage(quint8 senderPid, const QString &text, const QList<quint8> &targetPids = QList<quint8>(), quint32 extraScope = 0, bool isTranslate = false);                                          // 转发

  // ==========================================================================
  // 公共接口：动作流解析与比赛归档 (Action Stream & Match Log)
  // ==========================================================================
  void initPlayerMatchLogs();                                                                                                                                                                                   // 初始化日志
  void saveAllPlayerMatchLogs();                                                                                                                                                                                // 保存全场日志
  qint64 matchStartTime() const;
  bool isLiveMatchActive() const;
  QString currentMatchId() const;
  QString currentRoomName() const;
  void settleMatchResult(quint8 winnerTeam);
  QList<quint8> liveMatchPlayerPids() const;
  QString getActionName(quint8 actionId) const;                                                                                                                                                                 // 动作名称
  QJsonObject buildLiveMatchJsonObject(quint8 pid, bool includeActions = true) const;
  PlayerActionCategory categorizeAction(quint8 actionId) const;                                                                                                                                                 // 动作分类
  void savePlayerMatchLog(const PlayerMatchActionLog &matchLog);                                                                                                                                                // 保存单条日志
  int getActionPayloadLength(const QByteArray &data, int offset) const;                                                                                                                                         // 负载长度
  void recordPlayerAction(quint8 pid, const ParsedPlayerAction &action);                                                                                                                                        // 记录动作
  static void cleanupOldMatchLogs(const QString &playerDir, int maxKeepCount = 100);                                                                                                                            // 清理历史归档
  void updateDotaLiveSyncData(const QString &missionKey, const QString &key, quint32 value);
  void processPlayerActions(quint8 pid, const QString &playerName, const QByteArray &actionData);                                                                                                               // 处理动作包
  void logParsedPlayerAction(quint8 pid, const QString &playerName, const ParsedPlayerAction &action) const;                                                                                                    // 打印日志

  // ==========================================================================
  // 公共接口：格式化、着色与辅助工具 (Utility Helpers)
  // ==========================================================================
  QString coloredReady();                                                                                                                                                                                       // "已准备"着色文本
  QString coloredUnready();                                                                                                                                                                                     // "未准备"着色文本
  void syncPingsToLauncher();                                                                                                                                                                                   // 同步 Ping 给启动器
  void dumpPacket(const QByteArray &bytes);                                                                                                                                                                     // 打印数据包 Hex
  QString stripColorCode(const QString &text);                                                                                                                                                                  // 剥离魔兽颜色代码
  QString extractCommand(const QString &command);                                                                                                                                                               // 提取指令名
  QString coloredRedText(const QString &name);                                                                                                                                                                  // 红色高亮
  QString coloredBlueText(const QString &name);                                                                                                                                                                 // 蓝色高亮
  QString coloredGreenText(const QString &name);                                                                                                                                                                // 绿色高亮
  static QString formatTime(qint64 msSinceEpoch);                                                                                                                                                               // 格式化时间戳字符串
  static bool commandNeedIsHost(const QString &command);                                                                                                                                                        // 命令是否要求房主权限
  static bool commandNeedInRoom(const QString &command);                                                                                                                                                        // 命令是否需在房间中
  QString getColoredTextBySystem(const QString &text);                                                                                                                                                          // 获取系统着色文本
  QString getCodecNameByLanguage(const QString &lang);                                                                                                                                                          // 根据语言获取编码名
  quint64 calculateRamUsage(bool needLog = false) const;                                                                                                                                                        // 计算内存占用
  QString getRamUsageString(bool needLog = false) const;                                                                                                                                                        // 获取格式化内存占用
  static QString joinSourceToString(JoinSource joinSource);                                                                                                                                                     // 加入来源字符串
  static QString leaveReasonToString(LeaveReason leaveReason);                                                                                                                                                  // 离开原因字符串
  QString getColoredText(const QString &text, const QString &colorHex);                                                                                                                                         // 获取自定义着色文本
  void dumpPlayers(Logger::LogLevel logLevelel = Logger::LOG_INFO) const;                                                                                                                                       // 抓取全部玩家信息
  QString getColoredTextByState(quint8 pid, const QString &text, bool isPlayerName = false);                                                                                                                    // 根据玩家状态着色
  QString getColoredTextByState(const PlayerData &p, const QString &text, bool isPlayerName = false);                                                                                                           // 根据玩家数据着色
  void dumpPlayer(const PlayerData &player, Logger::LogLevel logLevelel = Logger::LOG_INFO) const;                                                                                                              // 抓取单个玩家信息

  // ==========================================================================
  // 公共数据成员 (Public Data Members)
  // ==========================================================================
  QString m_botDisplayName = "CC.Dota.XXX";
  GameCreateInfo m_gameCreateInfo;

// ============================================================================
// 信号定义 (Signals)
// ============================================================================
signals:
  // --- 1. 基础连接与认证信号 ---
  void connected();                                                                                                                                                                                             // 已连接
  void enteredChat();                                                                                                                                                                                           // 进入聊天室
  void disconnected();                                                                                                                                                                                          // 连接断开
  void authenticated();                                                                                                                                                                                         // 认证成功
  void accountCreated();                                                                                                                                                                                        // 账号注册成功
  void addressChanged(const bool isLocal = false);                                                                                                                                                              // 地址变更
  void socketError(const QAbstractSocket::SocketError error, const QString &errorString);                                                                                                                       // 套接字异常
  void addressAndPortChanged(const QString &address, const quint16 port, const bool isLocal = false);                                                                                                           // 地址端口变更
  void authenticationFailed(const QString &botUserName, const QString &botPassWord, const QString &reason);                                                                                                     // 认证失败

  // --- 2. 游戏生命周期与状态信号 ---
  void gameCreateFail(const GameCreationStatus status);                                                                                                                                                         // 房间创建失败
  void gameCancelled(const QStringList &clientIds);                                                                                                                                                             // 游戏解散/取消
  void gameStarting(const QStringList &clientIds);                                                                                                                                                              // 游戏开始准备
  void gameStarted(const QStringList &clientIds);                                                                                                                                                               // 游戏正式开始
  void startLagFinished(const QHash<quint8, PlayerData> &players);                                                                                                                                              // 等待界面结束
  void gameCreateSuccess(const CommandSource commandSource, const bool isHotRefresh);                                                                                                                           // 房间创建成功
  void launchSnapshotCaptured(const QString &roomName, const QHash<QString, QString> &userToClientIdMap);                                                                                                       // 启动快照生成
  void gameLoadedSelf(const quint8 pid, const QString &clientId, const QHash<quint8, PlayerData> &players);                                                                                                     // 自身加载完成
  void sendStartWar3(const QString &clientId, const quint8 status, const quint8 errorCode, const quint8 current, quint8 const required, const QByteArray &playerList);                                          // 发送启动魔兽命令
  void gameStateChanged(const Protocol::GameState gameState, const QStringList &clientIds, const QString &clientId, const QString &roomName, const QString &hostName);                                          // 状态变更通知

  // --- 3. 房间、玩家与槽位事件信号 ---
  void visualHostLeft();                                                                                                                                                                                        // 虚拟房主离开
  void roomHostChanged(const quint8 heirPid);                                                                                                                                                                   // 房主权转移
  void playerCountChanged(const int count);                                                                                                                                                                     // 玩家人数变更
  void readyStateChanged(const QVariantMap &inReadyData);                                                                                                                                                       // 准备状态变更
  void playerLeft(const QString &clientId, const QString &userName);                                                                                                                                            // 玩家离开
  void playerJoined(const QString &clientId, const QString &userName);                                                                                                                                          // 玩家加入
  void hostJoinedGame(const QString &hostName, const qint64 joinedTime);                                                                                                                                        // 房主加入游戏
  void rejoinRejected(const QString &clientId, const quint32 remainingMs);                                                                                                                                      // 重连拒绝
  void playerTransitioned(const quint8 pid, const QString &clientId, const QString &playerName);                                                                                                                // 玩家转换状态
  void playerInRoomCheckCompleted(const QString &clientId, const QString &userName, const QString &text, quint8 flag, bool inRoom, const QString &roomName);                                                    // 房内玩家检测完成

  // --- 4. 房间保护期倒计时信号 ---
  void protectionTick(const quint8 remaining, const QStringList &clientIds);                                                                                                                                    // 保护期倒计时 Tick
  void protectionTimeout(const QHash<quint8, PlayerData> &players, const quint8 botPid);                                                                                                                        // 保护期超时解散

  // --- 5. 战网游戏列表与信息信号 ---
  void gameListUpdated(const QVector<GameListInfo> gameList);                                                                                                                                                   // 游戏列表更新
  void gameCreateInfoReady(const QString &userName, const QVariantMap &info);                                                                                                                                   // 游戏创建信息就绪
  void gameListResponse(const QStringList &roomNames, quint32 responseCount, bool authoritative);                                                                                                               // 游戏列表响应通知

  // --- 6. 网络包与客户端通信信号 ---
  void gamePingsUpdated(const QHash<quint8, quint32> &inPings);                                                                                                                                                 // 延迟刷新
  void sendTcpPacket(QTcpSocket *socket, const Protocol::PacketType type, const QByteArray &payload);                                                                                                           // 发送 TCP 数据包
  void sendMessageToClient(const QString &clientId, const Protocol::PacketType type, const quint8 code, const quint64 data = 0, const QString &tag = "", const bool isUdp = false);                             // 发送平台消息
  bool sendCustomUIMessage(const QString &clientId, const QString &id, const QString &text, const quint32 color, const quint32 duration, const quint8 effects, const int fontSize);                             // 发送自定义UI消息

  // --- 7. 地图、动作与命令校验信号 ---
  void mapLoadSuccess(const QString &mapPath, const QString &mapName, const quint32 mapCRC);                                                                                                                    // 地图加载成功
  void sendReceivedMapCommand(const QString &hostClientId, const QString &expectedCmd);                                                                                                                         // 收到地图指令
  void designatedActionReceived(const quint8 actionId, const quint8 pid, const QString &playerName, const quint32 interval, const QString &data, const QStringList &clientIds);                                 // 收到指定动作包
  void cooldownCheckCompleted(const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, const quint8 flag, const bool success);                   // 冷却检测完成

// ============================================================================
// 公共槽函数 (Public Slots)
// ============================================================================
public slots:
  // --- 1. 房间控制与玩家管理 ---
  void onClientSwapSelfSlot(const Client *targetClient, const QString &clientId, const QString &userName);                                                                                                      // 玩家自主交换槽位
  void onClientReplaceSlot(const Client *targetClient, const QString &clientId, const QString &userName);                                                                                                       // 玩家替补指定槽位
  void onClientAlreadyInGame(const Client *targetClient, const QString &clientId, const QString &userName);                                                                                                     // 玩家已在游戏中
  void onClientKickPlayer(const Client *targetClient, const QString &clientId, const QString &userName, const QString &text);                                                                                   // 踢出指定玩家
  void onClientRoomSlotCommand(const Client *targetClient, const QString &clientId, const QString &userName, const QString &command, const QString &text);  // /close /open /hold /comp /rban
  void onClientSetReadyState(const Client *targetClient, const QString &clientId, const QString &userName, const bool isReady);                                                                                 // 设置准备状态
  void onClientSwapSlots(const Client *targetClient, const QString &clientId, const QString &userName, const int slot1, const int slot2);                                                                       // 主动交换两槽位
  void onClientCheckPlayerInRoom(const Client *targetClient, const QString &clientId, const QString &userName, const QString &text, quint8 flag);                                                               // 检测房内玩家
  void onClientUpdateRoomSettings(const Client *targetClient, const QString &roomName, const QString &passWord, const QString &gameMode);                                                                       // 更新房间配置
  void onClientStartGame(const Client *targetClient, const QString &clientId, const QString &userName, const QString &roomName, const bool isRunningDebugMode);                                                 // 发起开始游戏
  void onClientDisconnectPlayer(const Client *targetClient, const QString &clientId, quint8 pid, const QString &userName, const DisconnectFlag disconnectFlag);                                                 // 强制断开玩家

  // --- 2. 命令冷却与拒绝提示 ---
  void onClientRejectUnhostWithNotice(const Client *targetClient, const QString &clientId, const QString &userName);                                                                                            // 拒绝取消建房提示
  void onClientRejectCommandWithNotice(const Client *targetClient, const QString &clientId, const QString &command);                                                                                            // 拒绝命令执行提示
  void onClientCheckCooldown(const Client *targetClient, const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, const quint8 flag);            // 校验命令冷却

  // --- 3. 机器人与玩家路由映射 ---
  void onClientPreJoinDataReceived(const Client *targetClient, const QString &userName, const PreJoinData &preJoinData);                                                                                        // 预加入数据就绪
  void onClientOwnerHostNameMapChanged(const Client *targetClient, const QHash<QString, QPointer<Bot>> &map, const QString &where);                                                                             // 房主名映射变更
  void onClientOwnerClientIdMapChanged(const Client *targetClient, const QHash<QString, QPointer<Bot>> &map, const QString &where);                                                                             // 房主客户端ID映射变更
  void onClientMemberUserNameMapChanged(const Client *targetClient, const QHash<QString, QPointer<Bot>> &map, const QString &where);                                                                            // 成员用户名映射变更
  void onClientMemberClientIdMapChanged(const Client *targetClient, const QHash<QString, QPointer<Bot>> &map, const QString &where);                                                                            // 成员客户端ID映射变更

  // --- 4. 客户端进度与动作响应 ---
  void onClientDesignatedAction(const Client *targetClient, const QString &clientId, const QString &userName, const quint8 actionId, const QString &data, const quint32 dataSize);                              // 接收指定动作包
  void onClientUpdateProgressResponse(const Client *targetClient, const Protocol::CSUpdateProgressPacket &packet, const QHash<QString, QPointer<QTcpSocket>> &tcpClients);                                      // 进度响应包处理

  // --- 5. 战网请求与端口控制 ---
  void onClientUpdateGameList(const Client *targetClient);                                                                                                                                                      // 刷新游戏列表
  void onClientControlPortChanged(const quint16 port);                                                                                                                                                          // 控制端口变更
  void onClientGetGameCreateInfo(const Client *targetClient);                                                                                                                                                   // 获取创建房间信息
  void onClientSendBnetKeepAlive(const Client *targetClient);                                                                                                                                                   // 发送战网保活心跳

  // --- 6. 游戏同步 Tick 与日志配置 ---
  void onClientQueryGameTickInterval(const Client *targetClient);                                                                                                                                               // 查询同步 Tick 频率
  void onClientEnableGameTickLogChanged(const bool enableGameTickLog);                                                                                                                                          // 开关 Tick 同步日志
  void onClientEnableKeepAliveLogChanged(const bool enableKeepAliveLog);                                                                                                                                        // 开关保活心跳日志
  void onClientEnableEmptyActionLogChanged(const bool enableEmptyActionLog);                                                                                                                                    // 开关空动作记录日志
  void onClientSetGameTickInterval(const Client *targetClient, const quint16 value);                                                                                                                            // 动态设置同步 Tick
  void onClientGameTickLogFrequencyChanged(const int gameTickLogFrequency);                                                                                                                                     // 修改日志采样频率
  void onClientGameTickLogSpecificActionOnlyChanged(const bool gameTickLogSpecificActionOnly);                                                                                                                  // 开关仅特定动作日志

// ============================================================================
// 私有槽函数 (Private Slots)
// ============================================================================
private slots:
  // --- 1. 网络套接字事件回调 ---
  void onConnected();                                                                                                                                                                                           // 连接成功回调
  void onTcpReadyRead();                                                                                                                                                                                        // TCP 接收可读
  void onUdpReadyRead();                                                                                                                                                                                        // UDP 接收可读
  void onDisconnected();                                                                                                                                                                                        // 连接断开回调
  void onNewConnection();                                                                                                                                                                                       // 新连接进入
  void onPlayerReadyRead();                                                                                                                                                                                     // 玩家 Socket 数据到来
  void onPlayerDisconnected();                                                                                                                                                                                  // 玩家 Socket 断开连接

  // --- 2. 定时器与生命周期回调 ---                                                                                                      
  void onGameTick();                                                                                                                                                                                            // 游戏同步主循环 Tick
  void onPingLoop();                                                                                                                                                                                            // 自动 Ping 循环回调
  void onDisbandTick();                                                                                                                                                                                         // 房间自动解散倒计时
  void onProtectionTick();                                                                                                                                                                                      // 房主保护期倒计时
  void onStartLagFinished();                                                                                                                                                                                    // 游戏等待延迟完成
  void onGameStartCutdown();                                                                                                                                                                                    // 游戏开局倒计时回调

  // --- 3. 认证与地图加载回调 ---                                                                                                      
  void onSRPStep2Finished(const QByteArray &M1_bytes);                                                                                                                                                          // SRP 登录第二阶段验证
  void onSRPStep1Finished(BnetSRP3 *srp, const QByteArray &A_bytes);                                                                                                                                            // SRP 登录第一阶段准备
  void onMapLoad(const bool success, const QString &mapPath, const QString &mapName, const quint32 mapCRC);                                                                                                     // 地图解析加载完毕

// ============================================================================
// 私有成员函数 (Private Member Functions)
// ============================================================================
private:
  // --- 1. 槽位与玩家阵容初始化 ---
  GameSlot *findEmptySlot();                                                                                                                                                                                    // 寻找首个空置槽位
  QByteArray serializeSlotData();                                                                                                                                                                               // 序列化槽位数据结构
  void initSlots(quint8 maxPlayers = 10);                                                                                                                                                                       // 初始化默认槽位
  void initSlotsFromMap(quint8 maxPlayers = 10);                                                                                                                                                                // 依据地图配置初始化槽位
  int matchSlotIndexFor(const QString &clientId, const QString &userName) const;                                                                                                                                // 查询指定玩家匹配槽位

  // --- 2. W3GS 协议包构建 ---                                                                                                       
  QByteArray createW3GSMapCheckPacket();                                                                                                                                                                        // 构建地图校验包
  QByteArray createW3GSSlotInfoPacket();                                                                                                                                                                        // 构建槽位状态信息包
  QByteArray createW3GSCountdownEndPacket();                                                                                                                                                                    // 构建倒计时结束包
  QByteArray createW3GSCountdownStartPacket();                                                                                                                                                                  // 构建倒计时开始包
  QByteArray createW3GSPlayerLoadedPacket(quint8 pid);                                                                                                                                                          // 构建玩家加载完毕包
  QByteArray createW3GSStartDownloadPacket(quint8 fromPid);                                                                                                                                                     // 构建开始下载地图请求包
  QByteArray createW3GSRejectJoinPacket(RejectReason reason);                                                                                                                                                   // 构建拒绝进入房间响应包
  QByteArray createW3GSIncomingActionPacket(quint16 sendInterval);                                                                                                                                              // 构建广播动作数据包
  QByteArray createW3GSPlayerLeftPacket(quint8 pid, LeaveReason reason);                                                                                                                                        // 构建玩家离开通知包
  QByteArray createW3GSPingFromHostPacket(quint32 *sentTick = nullptr);                                                                                                                                         // 构建主机发出的心跳包
  QByteArray createChatCommandPacket(const QString &user, const QString &text);                                                                                                                                 // 构建聊天命令发送包
  QByteArray createW3GSMapPartPacket(quint8 toPid, quint8 fromPid, quint32 offset, const QByteArray &chunkData);                                                                                                // 构建地图数据分片包
  QByteArray createW3GSSlotInfoJoinPacket(quint8 playerID, const QHostAddress &externalIp, quint16 localPort);                                                                                                  // 构建加入房间槽位响应包
  QByteArray createPlayerInfoPacket(quint8 pid, const QString &name, const QHostAddress &externalIp, quint16 externalPort, const QHostAddress &internalIp, quint16 internalPort);                               // 构建玩家详情信息包
  QByteArray createW3GSChatFromHostPacket(const QByteArray &rawBytes, quint8 senderPid = m_botPid, quint8 toPid = 255, ChatFlag flag = Message, quint32 extraData = 0);                                         // 构建主机广播聊天消息包

  // --- 3. 聊天与房间消息处理 ---
  void sendJoinRoomMessage(const QString &playerName);                                                                                                                                                          // 发送进入房间欢迎公告
  void sendChatCommand(const QString &user, const QString &text);                                                                                                                                               // 转发文本聊天命令
  void handleChatCommand(quint8 senderPid, const QString &fullMsg);                                                                                                                                             // 解析局内玩家聊天指令
  void sendPrivateMessageToSelf(const MultiLangMsg &msg, quint8 slefPid);                                                                                                                                       // 向自己发送本地提示
  void sendLeaveRoomMessage(const QString &playerName, const QString &newHostName);                                                                                                                             // 发送离开房间及交接公告
  void sendChatMessage(const MultiLangMsg &msg, quint8 targetPid, quint8 fromPid = m_botPid, quint32 scop = SCOPE_ALL);                                                                                         // 发送局内聊天消息

  // --- 4. 协议解析与包处理 ---
  void sendPacket(BNCSPacketID id, const QByteArray &payload);                                                                                                                                                  // 发送战网 BNCS 封包
  void handleBNETTcpPacket(BNCSPacketID id, const QByteArray &data);                                                                                                                                            // 解析战网 TCP 封包
  void handlePlatformTcpPacket(const QByteArray &data, QTcpSocket *socket);                                                                                                                                     // 解析平台 TCP 协议数据
  void handleW3GSPacket(QTcpSocket *socket, quint8 id, const QByteArray &payload);                                                                                                                              // 解析 W3GS 游戏逻辑 TCP 封包
  QByteArray createPlatformPacket(PacketType type, const void *payload, quint16 payloadSize);                                                                                                                   // 组装平台自定义封包
  void handleW3GSUdpPacket(const QByteArray &data, const QHostAddress &sender, quint16 senderPort);                                                                                                             // 解析局域网游戏广播 UDP 封包
  void handlePlatformUdpPacket(const QByteArray &data, const QHostAddress &sender, quint16 senderPort);                                                                                                         // 解析平台发现控制 UDP 封包

  // --- 5. 状态流转与白名单校验 ---
  void checkAllPlayersLoaded();                                                                                                                                                                                 // 检查所有已连接玩家是否载入完毕
  QByteArray generatePlayerWhitelist();                                                                                                                                                                         // 生成局内进入白名单数据
  QHash<QString, QString> captureLaunchSnapshot();                                                                                                                                                              // 生成开局玩家映射快照
  ErrorCode checkStartCondition(quint8 &current, quint8 &required, const QString &clientId, bool isRunningDebugMode);                                                                                           // 校验游戏是否满足开启条件

  // --- 6. 游戏延迟与同步广播 ---
  quint8 livingChatSenderPid() const;                                                                                                                                                                           // 检索当前可发言的 Bot PID
  void announceCurrentGameTickInterval();                                                                                                                                                                       // 房间公告当前游戏 Tick 频率
  void publishGameTickInterval(quint16 interval);                                                                                                                                                               // 向所有玩家发布最新 Tick 间隔

  // --- 7. 地图数据与分片管理 ---
  void initiateMapDownload(quint8 pid);                                                                                                                                                                         // 为指定玩家建立地图下载任务
  void setMapData(const QByteArray &data);                                                                                                                                                                      // 载入并缓存地图二进制数据
  void setCurrentMap(const QString &filePath);                                                                                                                                                                  // 设置当前托管地图文件路径
  void sendNextMapPart(quint8 toPid, quint8 fromPid = m_botPid);                                                                                                                                                // 发送下一个地图分块数据

  // --- 8. 认证流程 (BNET & SRP) ---
  void sendAuthInfo();                                                                                                                                                                                          // 发送客户端版本与平台认证请求
  void handleAuthInfo(const QByteArray &data);                                                                                                                                                                  // 处理战网服务端认证信息回包
  void handleAuthCheck(const QByteArray &data);                                                                                                                                                                 // 处理客户端版本检查响应
  void sendLoginRequest(LoginProtocol protocol);                                                                                                                                                                // 依据协议版本发起登录验证
  void handleSRPLoginResponse(const QByteArray &data);                                                                                                                                                          // 处理 SRP 登录握手应答

  // --- 9. 安全与哈希算法 ---
  static QByteArray calculateBrokenSHA1(const QByteArray &data);                                                                                                                                                // 计算魔兽旧版 Broken SHA-1 哈希
  QByteArray calculateOldLogonProof(const QString &passWord, quint32 clientToken, quint32 serverToken);                                                                                                         // 计算早期密码校验 Proof

// ============================================================================
// 私有成员变量 (Private Member Variables)
// ============================================================================
private:
  // --- 1. 登录与身份凭证 ---
  quint32 m_botId                  = 0;
  QString m_botUserName            = "";
  QString m_botPassWord            = "";
  LoginProtocol m_loginProtocol    = Protocol_SRP_0x53;
  quint32 m_logonType              = 0;
  BnetSRP3 *m_srp                  = nullptr;
  quint32 m_serverToken            = 0;
  quint32 m_clientToken            = 0;

  // --- 2. 网络套接字与服务地址 ---
  QString m_serverAddr;
  quint16 m_serverPort             = 6112;
  QString m_controlAddr;
  quint16 m_controlPort            = 6116;
  QString m_listenAddr;
  quint16 m_listenPort             = 0;
  QUdpSocket *m_udpSocket          = nullptr;
  QTcpSocket *m_tcpSocket          = nullptr;
  QTcpServer *m_tcpServer          = nullptr;

  // --- 3. 玩家网络连接与数据 ---
  QList<QTcpSocket *> m_playerSockets;
  QHash<QTcpSocket *, QByteArray> m_playerBuffers;
  QHash<quint8, PlayerData> m_players;
  QHash<QString, PlayerRejoin> m_rejoinCooldowns;
  QSet<QString> m_bannedNames;   // 本房间被 /rban 的玩家名（小写），再加入直接拒绝；房间重置时清空
  QHash<QString, PreJoinData> m_preJoinData;
  mutable QReadWriteLock m_preJoinLock;

  // --- 4. 槽位与队伍阵容配置 ---
  const static quint8 m_botPid     = 2;
  quint8 m_maxPlayers              = 12;
  quint8 m_layoutStyle             = CustomForces;
  bool m_enableObservers           = false;
  QVector<GameSlot> m_gameSlots;
  QStringList m_playerWhitelist;
  bool m_matchRosterActive         = false;
  QVector<MatchRosterLock> m_matchRoster;

  // --- 5. 游戏配置与状态管理 ---
  GameState m_gameState            = GAME_STATE_IDLE;
  GameConfig m_gameConfig;
  QString m_gameCreator;
  quint32 m_hostCounter            = 0;
  quint32 m_randomSeed             = 0;
  bool m_isBot                     = false;
  bool m_isLocal                   = false;
  bool m_isSoloMode                = false;
  bool m_isCanceling               = false;
  bool m_isLaunching               = false;
  bool m_gameStarted               = false;
  bool m_isRefreshingAdv           = false;
  bool m_allPlayersEntered         = false;

  // --- 6. 战网频道与查询限制 ---
  QStringList m_channelList;
  bool m_joinRandomChannelAfterEnterChat = false;
  quint32 m_gameListRequestLimit         = 20;
  quint32 m_pendingGameListRequestLimit  = 0;

  // --- 7. 倒计时与定时器管理 ---
  QTimer *m_pingLoopTimer          = nullptr;
  QTimer *m_gameTickTimer          = nullptr;
  QTimer *m_disbandTickTimer       = nullptr;
  QTimer *m_protectionTickTimer    = nullptr;
  QTimer *m_startLagFinishedTimer  = nullptr;
  QTimer *m_gameStartCutdownTimer  = nullptr;

  quint16 m_gameStartLag           = 1000;
  quint16 m_gameTickInterval       = 10;
  qint64 m_lastLatencyNoticeMs     = 0;
  quint64 m_loadingStartTime       = 0;
  quint8 m_disbandRemaining        = 0;
  quint8 m_configDisbandTime       = 0;
  quint8 m_protectionRemaining     = 0;
  quint8 m_configProtectionTime    = 0;
  quint8 m_gameStartCutdownValue   = 5;
  QSet<QString> m_protectionClientIds;

  // --- 8. 命令处理与冷却控制 ---
  Command *m_command               = nullptr;
  QString m_receivedMapCommand;
  qint64 m_mapCommandStartTime     = 0;
  quint64 m_platformSeq            = 0;
  quint32 m_chatIntervalCounter    = 0;
  QHash<QString, QHash<QString, qint64>> m_commandCooldowns;
  QHash<QString, qint64> m_cooldownRules = {
      {"/host", 2000}, {"/start", 3000}, {"/join", 500},   {"/unhost", 1000},
      {"/leave", 500}, {"/swap", 500},   {"/ready", 1000}, {"/unready", 1000},
      {"/kick", 500},  {"/swapself", 5}};

  // --- 9. 客户端与机器人映射路由表 ---
  mutable QReadWriteLock m_botMapLock;
  QHash<QString, QPointer<Bot>> m_ownerClientIdToBot;
  QHash<QString, QPointer<Bot>> m_ownerHostNameToBot;
  QHash<QString, QPointer<Bot>> m_memberClientIdToBot;
  QHash<QString, QPointer<Bot>> m_memberUserNameToBot;

  mutable QReadWriteLock m_ownerClientMapLock;
  QHash<QString, Client *> m_ownerClientIdToClient;
  QHash<QString, Client *> m_ownerHostNameToClient;
  QHash<QString, Client *> m_ownerRoomNameToClient;

  // --- 10. 地图数据与 War3 文件路径 ---
  War3Map m_war3Map;
  QByteArray m_mapData;
  quint32 m_mapSize                = 0;
  quint32 m_maxDownloadSpeed       = 1000;
  QString m_war3ExePath;
  QString m_stormDllPath;
  QString m_gameDllPath;
  QString m_dota683dPath;
  QString m_currentMapPath;
  QString m_lastLoadedMapPath;

  // --- 11. 动作队列与局内动作归档 (AI反作弊/3D轨迹) ---
  QList<PlayerAction> m_actionQueue;
  QHash<QString, QSet<QString>> m_actionConfirmMap;
  qint64 m_matchStartTime          = 0;
  QString m_currentMatchId;
  QHash<quint8, PlayerMatchActionLog> m_playerMatchLogs;
  bool m_matchLogsSaved            = false;

  // 扩展 DotA 局内实时统计字段与开局玩家槽位快照
  struct DotaLivePlayerStat {
      int kills        = 0;
      int deaths       = 0;
      int assists      = 0;
      int lastHits     = 0;
      int denies       = 0;
      int neutralKills = 0;
      int gold         = 0;
      int level        = 1;
      int towers       = 0;
      int rax          = 0;
      quint32 heroId   = 0;
      quint32 items[6] = {0, 0, 0, 0, 0, 0};
  };
  struct InitialMatchSlot {
      quint8 slot   = 0;
      quint8 color  = 0;
      quint8 pid    = 0;
      quint8 team   = 1;
      QString userName;
      QString clientId;
  };
  QHash<int, DotaLivePlayerStat> m_dotaLiveStats;
  QVector<InitialMatchSlot> m_initialMatchSlots;
  QHash<QString, qint64> m_dotaEventDedupMap;
  int m_dotaWinnerMinutes = 0;
  int m_dotaWinnerSeconds = 0;
  bool m_matchSettled = false;
  AntiCheatMonitor *m_acMonitor = nullptr; // 主机侧实时反作弊监控器

  // --- 12. 调试与日志统计 ---
  bool m_enableGameTickLog                 = false;
  bool m_gameTickLogSpecificActionOnly     = false;
  bool m_enableEmptyActionLog              = false;
  bool m_enableKeepAliveLog                = false;
  quint8 m_gameTickLogShowLines            = 3;
  quint8 m_gameTickLogFrequency            = 60;
  quint64 m_actionLogCount                 = 0;
  quint64 m_keepAliveLogCount              = 0;
  quint64 m_gameTickLogCount               = 0;
};

#endif // CLIENT_H
