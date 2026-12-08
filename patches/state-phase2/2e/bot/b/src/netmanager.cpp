#include "dbmanager.h"
#include "botmanager.h"
#include "matchmanager.h"
#include "netmanager.h"
#include "calculate.h"
#include "war3map.h"
#include "logger.h"
#include <QDir>
#include <QTimer>
#include <QPointer>
#include <QFileInfo>
#include <QDateTime>
#include <QDataStream>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QNetworkDatagram>
#include <QRandomGenerator>
#include <QCryptographicHash>
#include <chrono>

#ifdef Q_OS_WIN
#include <winsock2.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#endif

NetManager *NetManager::instance()
{
    static NetManager s_instance;
    return &s_instance;
}

NetManager::NetManager(QObject *parent)
    : QObject(parent)
{
    // 1. 优先尝试标准的缓存目录 (Linux: ~/.cache/..., Win: AppData/Local/...)
    QString writeRoot = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);

    // 2. 如果 CacheLocation 不可用，尝试 AppLocalData
    if (writeRoot.isEmpty()) {
        writeRoot = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    }

    // 3. 定义 CRC 存放路径中
    m_crcRootPath = writeRoot + "/war3files/crc";
    m_allowedCrcMaps << "3AEBCEF3";

    // 4. 尝试创建目录
    QDir dir;
    if (!dir.mkpath(m_crcRootPath)) {
        // --- 降级方案 1: 尝试程序运行目录 ---
        QString fallbackPath = QCoreApplication::applicationDirPath() + "/war3files/crc";
        if (dir.mkpath(fallbackPath)) {
            LOG_WARNING(QString("⚠ [权限警告] 标准路径不可写，已回退至运行目录: %1").arg(fallbackPath));
            m_crcRootPath = fallbackPath;
        }
        else {
            // --- 降级方案 2: 尝试系统临时目录 (/tmp/...) ---
            fallbackPath = QDir::tempPath() + "/war3files/crc";
            if (dir.mkpath(fallbackPath)) {
                LOG_WARNING(QString("⚠ [权限警告] 运行目录不可写，已回退至临时目录: %1").arg(fallbackPath));
                m_crcRootPath = fallbackPath;
            } else {
                LOG_CRITICAL("❌ [致命错误] 没有任何目录可写！CRC 功能将失效。");
                m_crcRootPath = QCoreApplication::applicationDirPath() + "/war3files/crc";
            }
        }
    } else {
        LOG_BOT_MAP(QString("✅ [目录设置] CRC 缓存目录已就绪: %1").arg(m_crcRootPath));
    }
}

NetManager::~NetManager()
{
    stopServer();
}

// ==================== 数据库管理与初始化 ====================

bool NetManager::setupDatabase()
{
    LOG_APP_RUN("│   ├─ 🛠 准备数据库配置...");

    // 规则：本地自定义 / is_local=true → SQLite(pvpgn.db)；CN1/CN2/非本地 → MySQL
    const bool isLocal = m_settings
            ? m_settings->value(QStringLiteral("server/is_local"), false).toBool()
            : false;
    QString driver;
    QString dbName;
    if (isLocal) {
        driver = QStringLiteral("QSQLITE");
        dbName = QCoreApplication::applicationDirPath() + QStringLiteral("/pvpgn.db");
        LOG_APP_RUN(QStringLiteral("│   ├─ 🏠 本地模式 → SQLite: %1").arg(dbName));
    } else {
        driver = QStringLiteral("QMYSQL");
        dbName = QStringLiteral("pvpgn");
        LOG_APP_RUN(QStringLiteral("│   ├─ 🌐 非本地模式 → MySQL (CN1/CN2/远程)"));
    }

    // 2. 定义本项目需要的所有表结构（默认 MySQL DDL；本地再覆盖为 SQLite）
    QHash<QString, QString> myTables;

    // a. 用户基础表
    myTables["users"] =
        "CREATE TABLE IF NOT EXISTS users ("
        // --- [第一部分：PvPGN 原生字段 (28个)] ---
        "uid int NOT NULL AUTO_INCREMENT COMMENT '战网唯一ID',"
        "acct_username varchar(32) DEFAULT NULL,"
        "userName varchar(32) NOT NULL PRIMARY KEY COMMENT '平台登录名',"
        "acct_userid int DEFAULT NULL,"
        "acct_passhash1 varchar(40) DEFAULT NULL,"
        "acct_email varchar(128) DEFAULT NULL,"
        "auth_admin varchar(6) DEFAULT 'false',"
        "auth_normallogin varchar(6) DEFAULT 'true',"
        "auth_changepass varchar(6) DEFAULT 'true',"
        "auth_changeprofile varchar(6) DEFAULT 'true',"
        "auth_botlogin varchar(6) DEFAULT 'false',"
        "auth_operator varchar(6) DEFAULT 'false',"
        "new_at_team_flag int DEFAULT 0,"
        "auth_lock varchar(6) DEFAULT 'false',"
        "auth_locktime int DEFAULT 0,"
        "auth_lockreason varchar(128) DEFAULT NULL,"
        "auth_mute varchar(6) DEFAULT 'false',"
        "auth_mutetime int DEFAULT 0,"
        "auth_mutereason varchar(128) DEFAULT NULL,"
        "auth_command_groups varchar(16) DEFAULT '1',"
        "acct_lastlogin_time int DEFAULT 0,"
        "acct_lastlogin_owner varchar(128) DEFAULT NULL,"
        "acct_lastlogin_clienttag varchar(4) DEFAULT NULL,"
        "acct_lastlogin_ip varchar(45) DEFAULT NULL COMMENT '支持IPv6',"
        "acct_ctime varchar(128) DEFAULT NULL,"
        "acct_userlang varchar(128) DEFAULT NULL,"
        "acct_verifier varchar(128) DEFAULT NULL,"
        "acct_salt varchar(128) DEFAULT NULL,"

        // --- [第二部分：CC 平台扩展字段] ---
        "nickname VARCHAR(32) DEFAULT '' COMMENT '显示昵称',"
        "last_clientId VARCHAR(40) DEFAULT '' COMMENT '软件安装实例ClientId',"
        "last_hwid VARCHAR(64) DEFAULT '' COMMENT '物理硬件指纹',"

        // --- [双重验证与来源追踪] ---
        "web_password_hash VARCHAR(255) DEFAULT NULL COMMENT '网页端登录密码Hash',"
        "login_source VARCHAR(20) DEFAULT 'web' COMMENT '登录来源: web, launcher, game',"
        "is_web_verified TINYINT(1) DEFAULT 0 COMMENT '网页端验证状态',"

        // --- [认证与安全相关字段] ---
        "tellphone_number VARCHAR(20) DEFAULT NULL COMMENT '绑定手机号',"
        "is_email_verified TINYINT(1) DEFAULT 0 COMMENT '邮箱是否已激活',"
        "is_phone_verified TINYINT(1) DEFAULT 0 COMMENT '手机是否已绑定',"
        "total_ingame_time INT DEFAULT 0 COMMENT '游戏内累计时长(分钟)',"
        "cheat_records_count INT DEFAULT 0 COMMENT '作弊记录次数',"
        "report_records_count INT DEFAULT 0 COMMENT '被举报次数',"

        // --- [Token 验证相关字段] ---
        "email_verify_token VARCHAR(64) DEFAULT NULL COMMENT '邮箱验证Token',"
        "email_verify_expires DATETIME DEFAULT NULL COMMENT '邮箱验证链接过期时间',"
        "password_reset_token VARCHAR(64) DEFAULT NULL COMMENT '密码重置Token',"
        "password_reset_expires DATETIME DEFAULT NULL COMMENT '密码重置链接过期时间',"

        "register_ip VARCHAR(45) DEFAULT '' COMMENT '初始注册IP (支持IPv6)',"
        "register_location VARCHAR(64) DEFAULT '未知' COMMENT '注册地理位置',"
        "register_time DATETIME DEFAULT CURRENT_TIMESTAMP COMMENT '平台注册时间',"
        "deleted_time DATETIME DEFAULT NULL COMMENT '注销时间(软删除)',"

        "role TINYINT DEFAULT 0 COMMENT '0玩家, 1管理, 2超管',"
        "status TINYINT DEFAULT 0 COMMENT '0离线 1在线 2房间 3匹配 4启动 5游戏 6结算',"
        "current_room VARCHAR(128) DEFAULT '' COMMENT '当前房间名',"
        "current_host VARCHAR(32) DEFAULT '' COMMENT '当前房主',"
        "total_online_time INT DEFAULT 0 COMMENT '累计在线分钟',"
        "avatar_url VARCHAR(255) DEFAULT '' COMMENT '用户头像路径',"
        "banned_until DATETIME DEFAULT NULL COMMENT 'Web端封禁截止时间',"

        "coins_current_balance DECIMAL(10,2) DEFAULT 0.00 COMMENT 'CC币余额',"
        "coins_total_recharged DECIMAL(10,2) DEFAULT 0.00 COMMENT '累计充值总额',"

        "is_vip BOOLEAN DEFAULT FALSE COMMENT '是否是VIP',"
        "vip_expires_at DATETIME DEFAULT NULL COMMENT 'VIP到期时间',"

        // 增加唯一键索引
        "UNIQUE KEY idx_uid (uid),"
        "INDEX idx_hwid (last_hwid),"
        "INDEX idx_email (acct_email),"
        "INDEX idx_phone (tellphone_number)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // b. 用户临时表
    myTables["temp_users"] =
        "CREATE TABLE IF NOT EXISTS temp_users ("
        "id INT NOT NULL AUTO_INCREMENT PRIMARY KEY COMMENT '临时表自增ID',"
        "userName VARCHAR(32) NOT NULL COMMENT '平台登录名',"
        "acct_email VARCHAR(128) NOT NULL COMMENT '注册邮箱',"
        "tellphone_number VARCHAR(20) DEFAULT NULL COMMENT '绑定手机号',"

        // --- [密码与安全相关] ---
        "web_password_hash VARCHAR(255) NOT NULL COMMENT '网页端登录密码Hash',"
        "encrypted_password VARCHAR(255) NOT NULL COMMENT '加密的明文密码用于PvPGN注册',"
        "acct_salt VARCHAR(128) DEFAULT NULL COMMENT '战网密码盐值',"
        "acct_verifier VARCHAR(128) DEFAULT NULL COMMENT '战网密码验证器',"

        // --- [邮箱验证相关] ---
        "email_verify_token VARCHAR(64) NOT NULL COMMENT '邮箱验证Token',"
        "email_verify_expires DATETIME NOT NULL COMMENT '邮箱验证链接过期时间',"

        // --- [注册信息] ---
        "register_ip VARCHAR(45) DEFAULT '' COMMENT '初始注册IP (支持IPv6)',"
        "created_at DATETIME DEFAULT CURRENT_TIMESTAMP COMMENT '临时记录创建时间',"

        // --- [索引] ---
        "UNIQUE KEY idx_temp_username (userName),"
        "UNIQUE KEY idx_temp_email (acct_email),"
        "INDEX idx_temp_token (email_verify_token)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // c. 天梯数据表
    myTables["ladder_stats"] =
        "CREATE TABLE IF NOT EXISTS ladder_stats ("
        "userName VARCHAR(32) PRIMARY KEY,"

        // --- 核心等级与分数 ---
        // 0:-, 1:D, 2:C, 3:B, 4:A, 5:S, 6:SS, 7:SSS
        "rank_level TINYINT DEFAULT 0 COMMENT '等级索引',"
        "score INT DEFAULT 1000 COMMENT '天梯积分',"

        // --- 基础胜负统计 ---
        "wins INT DEFAULT 0,"
        "losses INT DEFAULT 0,"
        "draws INT DEFAULT 0,"
        "escapes INT DEFAULT 0 COMMENT '逃跑/秒退',"

        // --- 表现数据 (用于计算 KDA, GPM) ---
        "total_kills INT DEFAULT 0,"
        "total_deaths INT DEFAULT 0,"
        "total_assists INT DEFAULT 0,"
        "total_gold INT DEFAULT 0,"
        "mvp_count INT DEFAULT 0,"

        // --- 连胜系统 ---
        "current_win_streak INT DEFAULT 0,"
        "max_win_streak INT DEFAULT 0,"

        // --- 时间统计 ---
        "total_play_time_mins INT DEFAULT 0 COMMENT '游戏总时长',"

        "FOREIGN KEY (userName) REFERENCES users(userName) ON DELETE CASCADE,"
        "INDEX idx_score (score)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // d. 游戏比赛主表
    myTables["matches"] =
        "CREATE TABLE IF NOT EXISTS matches ("
        "match_id BIGINT AUTO_INCREMENT PRIMARY KEY, "
        "map_name VARCHAR(128), "
        "game_mode VARCHAR(32) COMMENT '如: -ap, -rd, -cm', "
        "winner_team TINYINT COMMENT '1: 近卫, 2: 天灾', "
        "start_time DATETIME, "
        "duration_seconds INT COMMENT '比赛时长', "
        "match_type TINYINT COMMENT '1: 天梯积分赛, 2: 普通练习赛' "
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // e. 比赛结算详情
    myTables["match_results"] =
        "CREATE TABLE IF NOT EXISTS match_results ("
        "id BIGINT AUTO_INCREMENT PRIMARY KEY, "
        "match_id BIGINT, "
        "userName VARCHAR(32), "
        "team_id TINYINT COMMENT '1:近卫, 2:天灾', "
        "is_winner BOOLEAN, "

        // --- 英雄信息 ---
        "hero_name VARCHAR(64) COMMENT '英雄全名: 如 影魔 - 奈文摩尔', "
        "hero_level TINYINT DEFAULT 1, "

        // --- 基础战斗 (KDA) ---
        "kills INT DEFAULT 0, "
        "deaths INT DEFAULT 0, "
        "assists INT DEFAULT 0, "

        // --- 经济与资源 ---
        "last_hits INT DEFAULT 0 COMMENT '正补', "
        "denies INT DEFAULT 0 COMMENT '反补', "
        "gold_earned INT DEFAULT 0 COMMENT '总获得金钱', "
        "xp_earned INT DEFAULT 0 COMMENT '总获得经验 (用于计算XPM)', "

        // --- MVP 计算核心字段 (新增) ---
        "hero_damage INT DEFAULT 0 COMMENT '对英雄造成的总伤害', "
        "tower_damage INT DEFAULT 0 COMMENT '对建筑造成的总伤害', "
        "damage_taken INT DEFAULT 0 COMMENT '承受的总伤害 (坦克指标)', "
        "hero_healing INT DEFAULT 0 COMMENT '治疗量 (辅助指标)', "
        "wards_placed INT DEFAULT 0 COMMENT '插眼数量 (辅助指标)', "
        "courier_kills INT DEFAULT 0 COMMENT '杀鸡次数', "
        "apm INT DEFAULT 0, "

        // --- 最终评价 ---
        "is_mvp BOOLEAN DEFAULT FALSE COMMENT '是否为本场MVP', "
        "score_point DECIMAL(5,2) DEFAULT 0.00 COMMENT '系统评分: 如 9.8', "

        "FOREIGN KEY (match_id) REFERENCES matches(match_id) ON DELETE CASCADE"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // f. 英雄汇总统计表
    myTables["player_hero_stats"] =
        "CREATE TABLE IF NOT EXISTS player_hero_stats ("
        "id BIGINT AUTO_INCREMENT PRIMARY KEY,"
        "userName VARCHAR(32),"
        "hero_name VARCHAR(64),"
        "games_played INT DEFAULT 0,"
        "wins INT DEFAULT 0,"
        "total_kills INT DEFAULT 0,"
        "total_deaths INT DEFAULT 0,"
        "total_assists INT DEFAULT 0,"
        "max_kills INT DEFAULT 0 COMMENT '该英雄单场最高击杀',"
        "max_duration_secs INT DEFAULT 0 COMMENT '该英雄最长比赛时间',"
        "UNIQUE KEY idx_user_hero (userName, hero_name),"
        "FOREIGN KEY (userName) REFERENCES users(userName) ON DELETE CASCADE"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // g. 游戏模式汇总表
    myTables["player_mode_stats"] =
        "CREATE TABLE IF NOT EXISTS player_mode_stats ("
        "id BIGINT AUTO_INCREMENT PRIMARY KEY,"
        "userName VARCHAR(32),"
        "game_mode VARCHAR(32),"
        "games_played INT DEFAULT 0,"
        "wins INT DEFAULT 0,"
        "UNIQUE KEY idx_user_mode (userName, game_mode),"
        "FOREIGN KEY (userName) REFERENCES users(userName) ON DELETE CASCADE"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // h. 好友关系表
    myTables["friendships"] =
        "CREATE TABLE IF NOT EXISTS friendships ("
        "user_id VARCHAR(32) NOT NULL,"
        "friend_id VARCHAR(32) NOT NULL,"
        "status TINYINT NOT NULL DEFAULT 0 COMMENT '0申请中 1已是好友 2黑名单 3已拒绝',"
        "initiated_by VARCHAR(32) NOT NULL COMMENT '谁发起的申请',"
        "remark VARCHAR(64) DEFAULT '' COMMENT '备注名',"
        "created_at DATETIME DEFAULT CURRENT_TIMESTAMP,"
        "updated_at DATETIME DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,"
        "PRIMARY KEY (user_id, friend_id),"
        "KEY idx_friend_status (friend_id, status),"
        "KEY idx_user_status (user_id, status),"
        "FOREIGN KEY (user_id) REFERENCES users(userName) ON DELETE CASCADE,"
        "FOREIGN KEY (friend_id) REFERENCES users(userName) ON DELETE CASCADE"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // i. 邮件发送记录表
    myTables["email_logs"] =
        "CREATE TABLE IF NOT EXISTS email_logs ("
        "id INT NOT NULL AUTO_INCREMENT PRIMARY KEY COMMENT '自增ID', "
        "email VARCHAR(128) NOT NULL COMMENT '邮箱地址', "
        "sent_at DATETIME DEFAULT CURRENT_TIMESTAMP COMMENT '发送时间', "
        "INDEX idx_email_sent (email, sent_at)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // j. 聊天记录表（全局/兼容）
    myTables["chat_logs"] =
        "CREATE TABLE IF NOT EXISTS chat_logs ("
        "id BIGINT AUTO_INCREMENT PRIMARY KEY, "
        "sender VARCHAR(32), "
        "receiver VARCHAR(32) DEFAULT 'GLOBAL' COMMENT 'GLOBAL或私聊用户名', "
        "message TEXT, "
        "sent_at DATETIME DEFAULT CURRENT_TIMESTAMP"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // j2. 好友私聊
    myTables["friend_messages"] =
        "CREATE TABLE IF NOT EXISTS friend_messages ("
        "id BIGINT AUTO_INCREMENT PRIMARY KEY,"
        "sender VARCHAR(32) NOT NULL,"
        "receiver VARCHAR(32) NOT NULL,"
        "message TEXT NOT NULL,"
        "is_read TINYINT(1) DEFAULT 0,"
        "sent_at DATETIME DEFAULT CURRENT_TIMESTAMP,"
        "KEY idx_pair_time (sender, receiver, sent_at),"
        "KEY idx_recv_unread (receiver, is_read, sent_at)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // j3. API 会话（与网页端共用）
    myTables["api_sessions"] =
        "CREATE TABLE IF NOT EXISTS api_sessions ("
        "token CHAR(64) PRIMARY KEY,"
        "username VARCHAR(32) NOT NULL,"
        "source VARCHAR(20) DEFAULT 'launcher',"
        "expires_at DATETIME NOT NULL,"
        "created_at DATETIME DEFAULT CURRENT_TIMESTAMP,"
        "KEY idx_api_session_user (username),"
        "KEY idx_api_session_exp (expires_at)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // j4. 好友房间邀请
    myTables["friend_invites"] =
        "CREATE TABLE IF NOT EXISTS friend_invites ("
        "id BIGINT AUTO_INCREMENT PRIMARY KEY,"
        "inviter VARCHAR(32) NOT NULL,"
        "invitee VARCHAR(32) NOT NULL,"
        "room_name VARCHAR(128) NOT NULL,"
        "host_name VARCHAR(32) DEFAULT '',"
        "created_at DATETIME DEFAULT CURRENT_TIMESTAMP,"
        "expires_at DATETIME NOT NULL,"
        "KEY idx_invitee_exp (invitee, expires_at),"
        "KEY idx_inviter (inviter)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // k. 黑名单表
    myTables["banned_hwids"] =
        "CREATE TABLE IF NOT EXISTS banned_hwids ("
        "hwid VARCHAR(64) PRIMARY KEY, "
        "userName VARCHAR(32), "
        "reason TEXT, "
        "banned_at DATETIME DEFAULT CURRENT_TIMESTAMP, "
        "expires_at DATETIME"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;";

    // 本地 SQLite：覆盖为兼容 DDL（MySQL 的 ENGINE/COMMENT/KEY 语法在 SQLite 下会建表失败，导致 0 字节空库）
    if (isLocal) {
        myTables.clear();
        myTables[QStringLiteral("users")] =
            QStringLiteral(
                "CREATE TABLE IF NOT EXISTS users ("
                "uid INTEGER PRIMARY KEY AUTOINCREMENT,"
                "userName TEXT NOT NULL UNIQUE,"
                "acct_email TEXT,"
                "is_phone_verified INTEGER DEFAULT 0,"
                "total_ingame_time INTEGER DEFAULT 0,"
                "cheat_records_count INTEGER DEFAULT 0,"
                "report_records_count INTEGER DEFAULT 0"
                ")");
        myTables[QStringLiteral("ladder_stats")] =
            QStringLiteral(
                "CREATE TABLE IF NOT EXISTS ladder_stats ("
                "userName TEXT PRIMARY KEY,"
                "rank_level INTEGER DEFAULT 0,"
                "score INTEGER DEFAULT 1000,"
                "wins INTEGER DEFAULT 0,"
                "losses INTEGER DEFAULT 0,"
                "draws INTEGER DEFAULT 0,"
                "escapes INTEGER DEFAULT 0,"
                "total_kills INTEGER DEFAULT 0,"
                "total_deaths INTEGER DEFAULT 0,"
                "total_assists INTEGER DEFAULT 0,"
                "total_gold INTEGER DEFAULT 0,"
                "mvp_count INTEGER DEFAULT 0,"
                "current_win_streak INTEGER DEFAULT 0,"
                "max_win_streak INTEGER DEFAULT 0,"
                "total_play_time_mins INTEGER DEFAULT 0,"
                "trust_score INTEGER DEFAULT 100"
                ")");
        myTables[QStringLiteral("matches")] =
            QStringLiteral(
                "CREATE TABLE IF NOT EXISTS matches ("
                "match_id INTEGER PRIMARY KEY,"
                "map_name TEXT,"
                "game_mode TEXT,"
                "winner_team INTEGER,"
                "start_time TEXT,"
                "duration_seconds INTEGER,"
                "match_type INTEGER DEFAULT 1,"
                "ac_status TEXT DEFAULT 'PENDING'"
                ")");
        myTables[QStringLiteral("match_results")] =
            QStringLiteral(
                "CREATE TABLE IF NOT EXISTS match_results ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "match_id INTEGER,"
                "userName TEXT,"
                "team_id INTEGER,"
                "is_winner INTEGER,"
                "hero_name TEXT,"
                "hero_level INTEGER DEFAULT 1,"
                "kills INTEGER DEFAULT 0,"
                "deaths INTEGER DEFAULT 0,"
                "assists INTEGER DEFAULT 0,"
                "last_hits INTEGER DEFAULT 0,"
                "denies INTEGER DEFAULT 0,"
                "gold_earned INTEGER DEFAULT 0,"
                "is_mvp INTEGER DEFAULT 0,"
                "score_point REAL DEFAULT 0,"
                "delta_score INTEGER DEFAULT 0"
                ")");
        myTables[QStringLiteral("player_hero_stats")] =
            QStringLiteral(
                "CREATE TABLE IF NOT EXISTS player_hero_stats ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "userName TEXT,"
                "hero_name TEXT,"
                "games_played INTEGER DEFAULT 0,"
                "wins INTEGER DEFAULT 0,"
                "total_kills INTEGER DEFAULT 0,"
                "total_deaths INTEGER DEFAULT 0,"
                "total_assists INTEGER DEFAULT 0,"
                "max_kills INTEGER DEFAULT 0,"
                "max_duration_secs INTEGER DEFAULT 0,"
                "UNIQUE(userName, hero_name)"
                ")");
        myTables[QStringLiteral("player_mode_stats")] =
            QStringLiteral(
                "CREATE TABLE IF NOT EXISTS player_mode_stats ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "userName TEXT,"
                "game_mode TEXT,"
                "games_played INTEGER DEFAULT 0,"
                "wins INTEGER DEFAULT 0,"
                "UNIQUE(userName, game_mode)"
                ")");
        myTables[QStringLiteral("banned_hwids")] =
            QStringLiteral(
                "CREATE TABLE IF NOT EXISTS banned_hwids ("
                "hwid TEXT PRIMARY KEY,"
                "userName TEXT,"
                "reason TEXT,"
                "banned_at TEXT DEFAULT CURRENT_TIMESTAMP,"
                "expires_at TEXT"
                ")");
    }

    LOG_APP_RUN(QString("│   ├─ 📝 已加载表结构定义: %1 张表 (%2)")
                    .arg(myTables.size())
                    .arg(isLocal ? QStringLiteral("SQLite") : QStringLiteral("MySQL")));

    // 3. 读取连接参数（仅非本地 MySQL 使用）
    QString host = m_settings ? m_settings->value("mysql/host", "127.0.0.1").value<QString>() : "127.0.0.1";
    quint16 port = m_settings ? m_settings->value("mysql/port", 3306).value<quint16>() : 3306;
    QString user = m_settings ? m_settings->value("mysql/user", "pvpgn").value<QString>() : "pvpgn";
    QString pass = m_settings ? m_settings->value("mysql/pass", "Wxc@15685243548").value<QString>() : "Wxc@15685243548";

    if (!isLocal) {
        LOG_APP_RUN(QString("│   ├─ 🌐 远程服务器: %1:%2").arg(host).arg(port));
        LOG_APP_RUN(QString("│   └─ 👤 数据库用户: %1").arg(user));
    }

    // 4. 调用通用的 DbManager 进行初始化
    LOG_APP_RUN(QString("│   └─ 🚀 移交权限至 DbManager 进行物理初始化..."));

    if (!DbManager::instance().init(driver, dbName, myTables, host, port, user, pass)) {
        LOG_ERROR("❌ 错误: 初始化关键环节失败！");
        return false;
    }

    // 5. 后续同步操作
    LOG_APP_RUN("│   ├─ ♻  正在执行数据预热与同步...");
    DbManager::instance().syncBannedList();

    LOG_APP_RUN("│   └─ ✅ 环境部署就绪");
    return true;
}

// ==================== Socket 管理与启动 ====================

bool NetManager::startServer(quint16 port, const QString &configFile)
{
    if (m_isRunning) return true;

    // 1. 根节点：启动流程
    LOG_APP_RUN("📂 [启动服务] 开始全系统启动流程...");

    // 2. 配置文件加载
    LOG_APP_RUN(QString("├─ 📄 正在读取配置文件: %1").arg(configFile));
    m_settings = new QSettings(configFile, QSettings::IniFormat, this);
    loadConfiguration();
    LOG_APP_RUN("│   └─ ✅ 配置信息已载入内存");

    // 3. 进入数据库核心初始化
    LOG_APP_RUN("├─ 🔧 启动数据库子系统...");
    if (!setupDatabase()) {
        LOG_CRITICAL("❌ 数据库初始化异常中断，数据无法保存到服务器！");
    }

    // 4. UDP 网络配置
    LOG_APP_RUN(QString("├─ 📡 正在配置 UDP 链路 (目标端口: %1)...").arg(port));
    m_udpSocket = new QUdpSocket(this);
    if (!bindSocket(port)) {
        LOG_APP_RUN("│   └─ ❌ UDP 端口绑定失败");
        cleanupResources();
        return false;
    }
    setupSocketOptions();
    LOG_APP_RUN(QString("│   └─ ✅ UDP 链路就绪: %1").arg(m_udpSocket->localPort()));

    connect(m_udpSocket, &QUdpSocket::readyRead, this, &NetManager::onUDPReadyRead);

    // 5. TCP 监听配置
    LOG_APP_RUN(QString("├─ 🤝 正在开启 TCP 服务监听 (端口: %1)...").arg(port));
    m_tcpServer = new QTcpServer(this);
    if (!m_tcpServer->listen(QHostAddress::AnyIPv4, port)) {
        LOG_APP_RUN(QString("│   └─ ❌ TCP 监听失败: %1").arg(m_tcpServer->errorString()));
        cleanupResources();
        return false;
    }

    LOG_APP_RUN(QString("├─ 🤝 TCP 服务监听中..."));
    LOG_APP_RUN(QString("│   ├─ 绑定地址: %1").arg(m_tcpServer->serverAddress().toString()));
    LOG_APP_RUN(QString("│   ├─ 绑定端口: %1").arg(m_tcpServer->serverPort()));
    LOG_APP_RUN(QString("│   └─ 状态: 等待客户端连接..."));

    connect(m_tcpServer, &QTcpServer::newConnection, this, &NetManager::onNewTcpConnection);
    LOG_APP_RUN("│   └─ ✅ TCP 服务已在线");

    // 6. 最终完成
    m_controlPort = m_udpSocket->localPort();
    m_isRunning = true;
    setupTimers();

    LOG_APP_RUN(QString("└─ 🎉 服务端启动圆满完成 - UDP/TCP 端口: %1").arg(m_controlPort));

    MatchManager::instance()->start();
    emit serverStarted(port);
    return true;
}

void NetManager::loadConfiguration()
{
    if (!m_settings) {
        LOG_ERROR("❌ [CONFIG] 加载失败: QSettings 指针为空，将维持头文件默认值");
        return;
    }

    LOG_APP_RUN(QString("⚙ [CONFIG] 开始从配置文件 [%1] 加载网络服务配置...").arg(m_settings->fileName()));

    // 辅助宏/ lambda 用于检查配置项是否存在并安全读取
    auto readValue = [this](const QString &key, const QVariant &defaultValue) -> QVariant {
        if (!m_settings->contains(key)) {
            LOG_WARNING(QString("⚠ 配置项 '%1' 未找到，使用默认值: %2").arg(key, defaultValue.toString()));
            return defaultValue;
        }
        QVariant val = m_settings->value(key);
        LOG_APP_RUN(QString("✅ 加载成功 '%1' -> %2").arg(key, val.toString()));
        return val;
    };

    m_peerTimeout        = readValue("server/peer_timeout", 60000).toULongLong();
    m_cleanupInterval    = readValue("server/cleanup_interval", 20000).toInt();
    m_enableBroadcast    = readValue("server/enable_broadcast", false).toBool();
    m_broadcastInterval  = readValue("server/broadcast_interval", 10000).toInt();
    m_allowDuplicateHwid = readValue("server/allow_duplicate_hwid", false).toBool();

    LOG_APP_RUN("⚙ [CONFIG] 网络配置加载完成。");
}

bool NetManager::setupSocketOptions()
{
    if (!m_udpSocket) {
        LOG_ERROR("❌ [SOCKET] 设置选项失败: m_udpSocket 未初始化");
        return false;
    }

    int fd = m_udpSocket->socketDescriptor();
    if (fd == -1) {
        LOG_ERROR("❌ [SOCKET] 设置选项失败: 无法获取有效的 Socket 描述符 (fd == -1)");
        return false;
    }

    int reuse = 1;
    int result = 0;

#ifdef Q_OS_WIN
    result = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (char*)&reuse, sizeof(reuse));
    if (result != 0) {
        LOG_ERROR(QString("❌ [SOCKET] 开启 SO_REUSEADDR 失败 | Windows Error Code: %1").arg(WSAGetLastError()));
        return false;
    }
#else
    result = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    if (result != 0) {
        LOG_ERROR(QString("❌ [SOCKET] 开启 SO_REUSEADDR 失败 | errno: %1 (%2)")
                         .arg(errno).arg(strerror(errno)));
        return false;
    }
#endif

    LOG_NET_PORT(QString("⚙ [SOCKET] 成功为 Socket (FD: %1) 开启 SO_REUSEADDR 端口复用选项").arg(fd));
    return true;
}

bool NetManager::bindSocket(quint16 port)
{
    if (!m_udpSocket) {
        LOG_ERROR(QString("❌ [BIND] 绑定失败: UDP Socket 未初始化 (目标端口: %1)").arg(port));
        return false;
    }

    LOG_NET_PORT(QString("🔄 [BIND] 正在尝试绑定 UDP 端口: %1 (允许地址共享)...").arg(port));

    if (!m_udpSocket->bind(QHostAddress::AnyIPv4, port, QUdpSocket::ShareAddress)) {
        LOG_ERROR(QString("❌ [BIND] 端口 %1 绑定失败! Qt Error: %2").arg(port).arg(m_udpSocket->errorString()));
        return false;
    }

    LOG_NET_PORT(QString("🚀 [BIND] UDP 端口 %1 绑定成功，开始监听入站数据").arg(port));
    return true;
}


void NetManager::setupTimers()
{
    LOG_NET_DATA("⏳ [TIMER] 开始初始化系统定时器任务...");

    // 1. 初始化并启动清理定时器
    m_cleanupTimer = new QTimer(this);
    connect(m_cleanupTimer, &QTimer::timeout, this, &NetManager::onCleanupTimeout);
    m_cleanupTimer->start(m_cleanupInterval);
    LOG_NET_DATA(QString("   ✅ 死锁/僵尸节点清理定时器已启动，触发间隔: %1 ms").arg(m_cleanupInterval));

    // 2. 根据配置决定是否初始化广播定时器
    if (m_enableBroadcast) {
        int interval = m_broadcastInterval != 0 ? m_broadcastInterval :
                           m_settings->value("server/broadcast_interval", 10000).toInt();

        m_broadcastTimer = new QTimer(this);
        connect(m_broadcastTimer, &QTimer::timeout, this, &NetManager::onBroadcastTimeout);
        m_broadcastTimer->start(interval);

        LOG_NET_DATA(QString("   ✅ 局域网探活广播定时器已启动，触发间隔: %1 ms").arg(interval));
    } else {
        LOG_WARNING("   ⚠ 广播功能当前未开启 (m_enableBroadcast == false)，跳过广播定时器初始化");
    }
}

void NetManager::stopServer()
{
    if (!m_isRunning) {
        LOG_WARNING("⚠ [SERVER] 收到停止服务请求，但当前服务本就处于未运行状态 (m_isRunning == false)，放弃操作");
        return;
    }

    LOG_NET_DATA("🛑 [SERVER] 正在触发服务停止流程...");
    m_isRunning = false;

    // 记录资源清理前的数据状态
    int registerCountBefore = m_registerInfos.size();
    LOG_NET_DATA(QString("   🔄 开始回收系统资源并清空缓存 (当前注册节点数: %1)...").arg(registerCountBefore));

    // 执行核心清理逻辑
    cleanupResources();
    m_registerInfos.clear();

    LOG_NET_DATA("   ✅ 缓存及底层网络资源回收完毕，正在抛出注销信号...");
    emit serverStopped();

    LOG_NET_DATA("🏁 [SERVER] 服务已彻底关闭。");
}


// ==================== 二进制发送逻辑 ====================

qint64 NetManager::sendUdpPacket(const QHostAddress &target, quint16 port, PacketType type, const void *payload, quint64 payloadLen, quint32 sessionId)
{
    // 0. 基础状态与参数校验
    if (!m_udpSocket) {
        LOG_ERROR("❌ [UDP] 发送失败: UDP Socket 未初始化");
        return -1;
    }

    if (target.isNull() || port == 0) {
        LOG_ERROR(QString("❌ [UDP] 发送失败: 目标地址或端口非法 -> %1:%2").arg(target.toString()).arg(port));
        return -1;
    }

    // 1. 准备 Buffer
    int totalSize = sizeof(PacketHeader) + payloadLen;
    QByteArray buffer;
    buffer.resize(totalSize);

    // 2. 填充 Header
    PacketHeader *header = reinterpret_cast<PacketHeader*>(buffer.data());
    header->magic = PROTOCOL_MAGIC;
    header->version = PROTOCOL_VERSION;
    header->command = static_cast<quint8>(type);
    header->sessionId = sessionId;
    header->seq = ++m_serverSeq;
    header->payloadLen = payloadLen;
    header->checksum = 0;
    memset(header->signature, 0, 16);

    // 3. 填充 Payload
    if (payloadLen > 0) {
        if (payload != nullptr) {
            memcpy(buffer.data() + sizeof(PacketHeader), payload, payloadLen);
        } else {
            LOG_WARNING(QString("⚠ [UDP] 潜在逻辑错误: 指定了负载长度 (%1) 但 payload 指针为空").arg(payloadLen));
        }
    }

    // 4. 计算 CRC
    header->checksum = calculateStandardCRC16(buffer);

    // 5. 后计算安全签名
    QByteArray secret = getAppSecret();
    QByteArray signSource = buffer + secret;
    QByteArray signature = QCryptographicHash::hash(signSource, QCryptographicHash::Sha256);
    memcpy(header->signature, signature.constData(), 16);

    // 获取易读的命令类型
    QString typeStr = packetTypeToString(type);
    QString peerInfo = QString("%1:%2").arg(target.toString()).arg(port);

    // 针对非高频心跳包，打印发送前的构建调试日志
    if (type != C_S_HEARTBEAT && type != S_C_PONG) {
        LOG_NET_DATA(QString("📦 [UDP] 准备发送 -> 目标:%1 | 类型:%2 | 序列号:%3 | SID:%4 | 总长:%5 字节")
                         .arg(peerInfo, typeStr)
                         .arg(header->seq)
                         .arg(sessionId)
                         .arg(totalSize));
    }

    // 6. 执行发送
    qint64 sent = m_udpSocket->writeDatagram(buffer, target, port);

    // 7. 结果判断
    if (sent < 0) {
        LOG_ERROR(QString("❌ [UDP] 发送失败 -> %1 | 类型:%2 | 错误原因:%3")
                      .arg(peerInfo, typeStr, m_udpSocket->errorString()));
    } else {
        if (type == C_S_HEARTBEAT || type == S_C_PONG) {
            // 心跳包采用极简输出，防止日常运行时高频日志刷屏
            LOG_NET_DATA(QString("📤 [UDP] 心跳同步 -> %1 | %2 (Len: %3)").arg(typeStr, peerInfo).arg(sent));
        } else {
            // 业务数据包输出详细的发送成功确认
            LOG_NET_DATA(QString("🚀 [UDP] 发送成功 -> %1 | 类型:%2 | 成功写入: %3 字节")
                             .arg(peerInfo, typeStr)
                             .arg(sent));
        }
    }
    return sent;
}

bool NetManager::sendTcpPacket(QTcpSocket *socket, const PacketType type, const void *payload, const quint64 payloadLen, const quint32 sessionId)
{
    if (!socket) {
        LOG_ERROR("❌ [TCP] 发送失败: Socket 指针为空");
        return false;
    }

    if (socket->thread() != QThread::currentThread()) {
        QByteArray data((const char*)payload, (int)payloadLen);
        QPointer<QTcpSocket> safeSocket(socket);

        QMetaObject::invokeMethod(this, [this, safeSocket, type, data, sessionId]() {
            if (safeSocket) {
                this->sendTcpPacket(safeSocket.data(), type, data.constData(), data.size(), sessionId);
            }
        }, Qt::QueuedConnection);
        return true;
    }

    // 1. 状态数值有效性校验
    int s = static_cast<int>(socket->state());
    if (s < 0 || s > 6) {
        LOG_ERROR(QString("❌ [TCP] 内存风险拦截: 检测到非法状态码 (%1)！指针可能已失效，放弃操作防止崩溃").arg(s));
        return false;
    }

    // 2. 业务连接状态校验
    if (socket->state() != QAbstractSocket::ConnectedState) {
        LOG_ERROR(QString("❌ [TCP] 发送失败: Socket 当前未连接 (当前状态: %1)").arg(s));
        return false;
    }

    // 3. 准备数据 Buffer
    int totalSize = sizeof(PacketHeader) + payloadLen;
    QByteArray buffer;
    buffer.resize(totalSize);

    // 4. 填充 Header
    PacketHeader *header = reinterpret_cast<PacketHeader*>(buffer.data());
    header->magic = PROTOCOL_MAGIC;
    header->version = PROTOCOL_VERSION;
    header->command = static_cast<quint8>(type);

    quint32 finalSessionId = sessionId;
    if (finalSessionId == 0) {
        QVariant sidProp = socket->property("sessionId");
        finalSessionId = sidProp.isValid() ? sidProp.toUInt() : 0;
    }

    QVariant cidProp = socket->property("clientId");
    QString clientId = cidProp.isValid() ? cidProp.toString() : "Unknown";

    // 预先获取对端网络信息，用于日志输出
    QString peerInfo = QString("%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort());

    header->sessionId = finalSessionId;
    header->seq = ++m_serverSeq;
    header->payloadLen = payloadLen;
    header->checksum = 0;
    memset(header->signature, 0, 16);

    // 5. 填充负载
    if (payloadLen > 0) {
        if (payload != nullptr) {
            memcpy(buffer.data() + sizeof(PacketHeader), payload, payloadLen);
        } else {
            LOG_WARNING(QString("⚠ [TCP] 潜在逻辑错误: 指定了负载长度 (%1) 但 payload 指针为空").arg(payloadLen));
        }
    }

    // 6. 计算校验
    header->checksum = calculateStandardCRC16(buffer);
    QByteArray secret = getAppSecret();
    QByteArray signature = QCryptographicHash::hash(buffer + secret, QCryptographicHash::Sha256);
    memcpy(header->signature, signature.constData(), 16);

    // 打印数据包构建完成的调试日志
    LOG_NET_DATA(QString("📦 [TCP] 准备发送 -> 目标:%1 | 类型:%2 | 序列号:%3 | SID:%4 | CID:%5 | 总长:%6 字节")
                     .arg(peerInfo, packetTypeToString(type))
                     .arg(header->seq)
                     .arg(finalSessionId)
                     .arg(clientId)
                     .arg(totalSize));

    // 7. 执行发送
    qint64 sent = socket->write(buffer);
    socket->flush();

    // 8. 结果判断
    if (sent == totalSize) {
        LOG_NET_DATA(QString("🚀 [TCP] 发送成功 -> %1 | 类型:%2 | 成功写入: %3 字节")
                         .arg(peerInfo, packetTypeToString(type))
                         .arg(sent));
        return true;
    } else {
        LOG_ERROR(QString("❌ [TCP] 发送失败: 写入数据不完整 -> %1 | 类型: %2 | 计划发送: %3 | 实际写入: %4")
                         .arg(peerInfo, packetTypeToString(type))
                         .arg(totalSize)
                         .arg(sent));
        return false;
    }
}


bool NetManager::onNetSendTcpPacket(QTcpSocket *socket, const PacketType type, const QByteArray &payload)
{
    if (type == S_C_PREJOINROOM) {
        LOG_CMD_JOIN(QString("📤 [TCP 发送] 正在发送加入意向回复 | Socket: %1 | 负载长度: %2")
                         .arg(reinterpret_cast<quintptr>(socket), 16)
                         .arg(payload.size()));
    }

    return sendTcpPacket(socket, type, payload.constData(), payload.size());
}

// ==================== 二进制接收逻辑 ====================

void NetManager::onUDPReadyRead()
{
    while (m_udpSocket && m_udpSocket->hasPendingDatagrams()) {
        QNetworkDatagram datagram = m_udpSocket->receiveDatagram();
        handleIncomingDatagram(datagram);
    }
}

void NetManager::handleIncomingDatagram(const QNetworkDatagram &datagram)
{
    QByteArray data = datagram.data();
    QString senderInfo = QString("%1:%2").arg(datagram.senderAddress().toString()).arg(datagram.senderPort());

    // 1. 极简长度预检
    if (data.size() < static_cast<int>(sizeof(PacketHeader))) {
        LOG_WARNING(QString("🗑 [UDP 丢弃] 来自 %1 的异常碎片数据 (长度仅 %2 字节)").arg(senderInfo).arg(data.size()));
        return;
    }

    const PacketHeader *header = reinterpret_cast<const PacketHeader*>(data.constData());
    PacketType packetType = static_cast<PacketType>(header->command);
    bool isRoomPing = (packetType == C_S_ROOM_PING);
    bool isHeartbeat = (packetType == C_S_PING || packetType == C_S_HEARTBEAT);

    // 心跳包不刷屏，但对 C_S_ROOM_PING 等业务包展开树状追踪
    if (isRoomPing) {
        LOG_ROOM_INFO("┌────────────────────────────────────────────────────────");
        LOG_ROOM_INFO(QString("│ 🎯 [捕获 RoomPing 报文] 来自: %1 | 报文大小: %2 字节").arg(senderInfo).arg(data.size()));
        LOG_ROOM_INFO(QString("│ ├─ 报文概览: Cmd=0x%1 | SID=%2 | Seq=%3 | PayloadLen=%4")
                          .arg(packetTypeToString(packetType))
                          .arg(header->sessionId)
                          .arg(header->seq)
                          .arg(header->payloadLen));
    } else if (!isHeartbeat) {
        LOG_NET_DATA(QString("┌── [UDP] 收到报文: %1 | Cmd: %2 (0x%3)")
                         .arg(senderInfo, packetTypeToString(packetType), QString::number(packetType, 16).toUpper()));
    }

    // 2. 看门狗检查
    if (!m_watchdog.checkUdpPacket(datagram.senderAddress(), data.size(), packetType, header->sessionId)) {
        if (isRoomPing) {
            LOG_ERROR("❌ [拦截-看门狗] 未通过流量/频率风控检查，报文被丢弃！");
            LOG_ROOM_INFO("└────────────────────────────────────────────────────────");
        } else {
            LOG_NET_DATA("│   └─ ❌ [拒绝] 未通过看门狗流量检查");
        }
        return;
    }

    // 3. 基础协议头校验
    if (header->magic != PROTOCOL_MAGIC || header->version != PROTOCOL_VERSION) {
        QString err = QString("魔数或版本不符 (Magic: 0x%1 vs 0x%2, Ver: %3 vs %4)")
                          .arg(QString::number(header->magic, 16).toUpper(), QString::number(PROTOCOL_MAGIC, 16).toUpper())
                          .arg(header->version).arg(PROTOCOL_VERSION);
        if (isRoomPing) {
            LOG_ERROR(QString("❌ [拦截-协议头] %1").arg(err));
            LOG_ROOM_INFO("└────────────────────────────────────────────────────────");
        } else {
            LOG_NET_DATA(QString("│   └─ ❌ [丢弃] %1").arg(err));
        }
        return;
    }

    if (data.size() != static_cast<int>(sizeof(PacketHeader) + header->payloadLen)) {
        QString err = QString("长度异常 (实际: %1 字节 != 标称: %2 字节)")
                          .arg(data.size()).arg(sizeof(PacketHeader) + header->payloadLen);
        if (isRoomPing) {
            LOG_ERROR(QString("❌ [拦截-长度校验] %1").arg(err));
            LOG_ROOM_INFO("└────────────────────────────────────────────────────────");
        } else {
            LOG_NET_DATA(QString("│   └─ ❌ [丢弃] %1").arg(err));
        }
        return;
    }

    // 4. 心跳/Ping 快速通道（无签名，快速回显）
    if (isHeartbeat) {
        handleUdpPing(header, datagram.senderAddress(), datagram.senderPort());
        return;
    }

    // 5. 准备签名与 CRC 比对
    PacketHeader *mutableHeader = reinterpret_cast<PacketHeader*>(data.data());
    quint16 receivedChecksum = mutableHeader->checksum;
    char receivedSignature[16];
    memcpy(receivedSignature, mutableHeader->signature, 16);

    // 清空签名与校验位以计算对比
    memset(mutableHeader->signature, 0, 16);
    mutableHeader->checksum = 0;

    // 6. HMAC-SHA256 签名校验
    QByteArray secret = getAppSecret();
    QCryptographicHash hasher(QCryptographicHash::Sha256);
    hasher.addData(data);
    hasher.addData(secret);
    QByteArray expectedHash = hasher.result();

    if (memcmp(receivedSignature, expectedHash.constData(), 16) != 0) {
        QString recvHex = QString::fromLatin1(QByteArray(receivedSignature, 16).toHex().toUpper());
        QString expHex  = QString::fromLatin1(expectedHash.left(16).toHex().toUpper());
        if (isRoomPing) {
            LOG_ERROR("❌ [拦截-签名失败] 安全密钥可能不一致！");
            LOG_ERROR(QString("├─ 收到签名: %1").arg(recvHex));
            LOG_ERROR(QString("└─ 期望签名: %1").arg(expHex));
            LOG_ROOM_INFO("└────────────────────────────────────────────────────────");
        } else {
            LOG_NET_DATA(QString("│   └─ ❌ [丢弃] 签名失败 (Recv: %1, Exp: %2)").arg(recvHex, expHex));
        }
        return;
    }

    // 7. CRC16 校验
    memcpy(mutableHeader->signature, receivedSignature, 16); // 恢复签名参与 CRC 计算
    quint16 calculatedCrc = calculateStandardCRC16(data);

    if (calculatedCrc != receivedChecksum) {
        if (isRoomPing) {
            LOG_ERROR(QString("❌ [拦截-CRC失败] 报文损坏 (收到: 0x%1 != 计算: 0x%2)")
                          .arg(QString::number(receivedChecksum, 16).toUpper(), QString::number(calculatedCrc, 16).toUpper()));
            LOG_ROOM_INFO("└────────────────────────────────────────────────────────");
        } else {
            LOG_NET_DATA("│   └─ ❌ [丢弃] CRC 校验未通过");
        }
        return;
    }

    // 8. 业务分发
    char *payload = data.data() + sizeof(PacketHeader);

    switch (packetType) {
    case C_S_ROOM_PING: {
        LOG_ROOM_INFO("│ ├─ ✅ 安全校验全部通过 (签名+CRC一致)");
        LOG_ROOM_INFO("│ └─ 🚀 [进入分发] 移交 handleRoomPing 处理...");
        LOG_ROOM_INFO("└────────────────────────────────────────────────────────");

        handleRoomPing(header, payload, datagram.senderAddress(), datagram.senderPort());
        break;
    }

    case C_S_REGISTER: {
        if (header->payloadLen >= sizeof(CSRegisterPacket)) {
            LOG_NET_AUTH("📥 [UDP 接收] C_S_REGISTER (注册请求)");
            handleRegister(header, reinterpret_cast<CSRegisterPacket*>(payload), datagram.senderAddress(), datagram.senderPort());
        }
        break;
    }

    case C_S_UNREGISTER: {
        LOG_NET_DATA(QString("📤 [UDP 接收] C_S_UNREGISTER (注销请求) | SID: %1").arg(header->sessionId));
        handleUnregister(header, datagram.senderAddress(), datagram.senderPort());
        break;
    }

    case C_S_CHECKMAPCRC: {
        if (header->payloadLen >= sizeof(CSCheckMapCRCPacket)) {
            LOG_NET_DATA("📥 [UDP 接收] C_S_CHECKMAPCRC (地图校验检查请求)");
            handleCheckMapCRC(header, reinterpret_cast<CSCheckMapCRCPacket*>(payload),
                              datagram.senderAddress(), datagram.senderPort());
        }
        break;
    }

    default:
        LOG_NET_DATA(QString("❓ [UDP 未知指令] 来自 %1 | Cmd: 0x%2 | SID: %3")
                         .arg(senderInfo, QString::number(packetType, 16).toUpper()).arg(header->sessionId));
        break;
    }
}

// ==================== 具体业务处理器 ====================

void NetManager::handleRegister(const PacketHeader *header, const CSRegisterPacket *packet, const QHostAddress &senderAddr, quint64 senderPort, QTcpSocket *socket)
{
    // 1. 数据解析
    QString hardwareId = QString::fromUtf8(packet->hardwareId).trimmed();
    QString clientId   = QString::fromUtf8(packet->clientId).trimmed();
    QString userName   = QString::fromUtf8(packet->userName).trimmed();
    QString localIp    = QString::fromUtf8(packet->localIp).trimmed();
    QString reportedPublicIp = QString::fromUtf8(packet->publicIp).trimmed();
    QString actualPublicIp = cleanAddress(senderAddr);
    QString natStr = natTypeToString(static_cast<NATType>(packet->natType));

    // 2. 安全检查
    if (clientId.isEmpty() || hardwareId.isEmpty() || userName.isEmpty()) {
        LOG_NET_AUTH(QString("┌── [注册失败] 关键协议字段缺失"));
        LOG_NET_AUTH(QString("├─ 来源地址: %1:%2").arg(actualPublicIp).arg(senderPort));

        QString uidStatus = clientId.isEmpty()   ? "EMPTY" : "OK";
        QString hwidStatus = hardwareId.isEmpty() ? "EMPTY" : "OK";
        QString userStatus = userName.isEmpty()   ? "EMPTY" : "OK";

        LOG_NET_AUTH(QString("├─ 字段校验: UID[%1] | HWID[%2] | User[%3]")
                         .arg(uidStatus, hwidStatus, userStatus));
        LOG_NET_AUTH(QString("├─ 原始快照: User(%1) | UID(%2)...")
                         .arg(userName.isEmpty() ? "EMPTY" : userName, clientId.isEmpty() ? "EMPTY" : clientId));
        LOG_NET_AUTH(QString("└─ 动作执行: 丢弃该非法数据包"));
        return;
    }

    // ClientId 唯一性与冲突校验
    {
        QReadLocker locker(&m_registerInfosLock);
        if (m_registerInfos.contains(clientId)) {
            const RegisterInfo &existing = m_registerInfos[clientId];

            // 只有当同一个 ClientId 被完全不同的用户名、或者不同的机器码（硬件）盗用时，才判定为非法冲突！
            // 允许同一用户在局域网内端口变化或者重连！
            if (existing.userName != userName || existing.hardwareId != hardwareId)
            {
                LOG_NET_AUTH(QString("🛡 [冲突拦截] 检测到重复的 ClientId 被其他用户/设备占用: %1").arg(clientId));
                LOG_NET_AUTH(QString("│   ├─ 已在线: %1 (HWID: %2)").arg(existing.userName, existing.hardwareId));
                LOG_NET_AUTH(QString("│   └─ 新请求: %1 (HWID: %2)").arg(userName, hardwareId));

                SCMessagePacket errPkt;
                memset(&errPkt, 0, sizeof(errPkt));
                errPkt.type = static_cast<quint8>(S_C_ERROR);
                errPkt.code = ERR_DUPLICATE_CLIENTID;

                if (socket) {
                    sendTcpPacket(socket, S_C_ERROR, &errPkt, sizeof(errPkt), header->sessionId);
                } else {
                    sendUdpPacket(senderAddr, senderPort, S_C_ERROR, &errPkt, sizeof(errPkt), header->sessionId);
                }
                return;
            }
        }
    }

    // 封禁检查
    if (DbManager::instance().isHardwareIdBanned(hardwareId) ||
        DbManager::instance().isUsernameBanned(userName)) {

        LOG_NET_AUTH(QString("🚫 [登录拒绝] 封禁名单匹配: 用户:%1 | 硬件:%2")
                         .arg(userName, hardwareId));

        SCRegisterPacket responsePacket;
        responsePacket.sessionId = 0;
        responsePacket.status = 0;

        if (socket) {
            sendTcpPacket(socket, S_C_REGISTER, &responsePacket, sizeof(responsePacket), 0);
        } else {
            sendUdpPacket(senderAddr, senderPort, S_C_REGISTER, &responsePacket, sizeof(responsePacket), 0);
        }
        return;
    }

    quint32 sessionId = 0;
    qint64 now = QDateTime::currentMSecsSinceEpoch();

    // 3. 核心注册数据更新
    {
        QWriteLocker locker(&m_registerInfosLock);

        // 多开拦截
        if (!m_allowDuplicateHwid) {
            for (const auto &peer : qAsConst(m_registerInfos)) {
                if (peer.hardwareId == hardwareId && peer.userName != userName) {
                    LOG_NET_AUTH(QString("┌─ [注册拦截] 拒绝多开 (开关开启中)"));
                    LOG_NET_AUTH(QString("└─ 机器 %1 已有账号 %2 在线，当前请求: %3").arg(hardwareId, peer.userName, userName));

                    SCRegisterPacket resp;
                    resp.sessionId = 0;
                    resp.status = 0;
                    if (socket) {
                        sendTcpPacket(socket, S_C_REGISTER, &resp, sizeof(resp), 0);
                    } else {
                        sendUdpPacket(senderAddr, senderPort, S_C_REGISTER, &resp, sizeof(resp), 0);
                    }
                    return;
                }
            }
        }

        // 生成全局唯一的非 0 会话 ID
        do {
            sessionId = QRandomGenerator::global()->generate();
        } while (sessionId == 0 || m_sessionIndex.contains(sessionId));

        // 如果该 Client 之前已有旧会话，清理旧会话映射
        if (m_registerInfos.contains(clientId)) {
            m_sessionIndex.remove(m_registerInfos[clientId].sessionId);
        }

        RegisterInfo registerInfo;
        registerInfo.clientId       = clientId;
        registerInfo.hardwareId     = hardwareId;
        registerInfo.userName       = userName;
        registerInfo.localIp        = localIp;
        registerInfo.localPort      = packet->localPort;
        registerInfo.publicIp       = actualPublicIp;
        registerInfo.sessionId      = sessionId;
        registerInfo.lastSeen       = now;
        registerInfo.firstSeen      = now;
        registerInfo.isRegistered   = true;
        registerInfo.natType        = packet->natType;
        registerInfo.lastSeq        = header->seq;

        if (socket) {
            if (m_registerInfos.contains(clientId) && m_registerInfos[clientId].publicPort != 0) {
                registerInfo.publicPort = m_registerInfos[clientId].publicPort;
            } else {
                registerInfo.publicPort = packet->publicPort;
            }
        } else {
            registerInfo.publicPort = senderPort;
        }

        m_registerInfos[clientId] = registerInfo;
        m_sessionIndex[sessionId] = clientId;
    }

    // 4. 同步更新业务玩家实体表 PlayerInfo
    {
        QWriteLocker pLocker(&m_playerInfosLock);

        // 如果之前已经有记录，且修改了用户名，清理旧的反查索引
        if (m_playerInfos.contains(clientId)) {
            QString oldUser = m_playerInfos[clientId].userName;
            if (!oldUser.isEmpty() && oldUser.compare(userName, Qt::CaseInsensitive) != 0) {
                m_userNameToClientId.remove(oldUser.toLower());
            }
        }

        PlayerInfo player;
        player.clientId       = clientId;
        player.hardwareId     = hardwareId;
        player.userName       = userName;
        player.sessionId      = sessionId;
        player.localIp        = localIp;
        player.localPort      = packet->localPort;
        player.publicIp       = actualPublicIp;
        player.publicPort     = senderPort;
        player.natType        = packet->natType;
        player.state          = PlayerState::Lobby;
        player.firstSeen      = now;
        player.lastSeen       = now;
        player.lastSeq        = header->seq;
        player.lastHostRequestTime = 0;

        m_playerInfos.insert(clientId, player);
        m_userNameToClientId.insert(userName.toLower(), clientId);
    }

    // 5. TCP 连接接管与旧连接释放
    if (socket) {
        if (m_tcpClients.contains(clientId)) {
            QPointer<QTcpSocket> oldSocket = m_tcpClients.value(clientId);
            if (oldSocket && oldSocket != socket) {
                oldSocket->disconnect(this);
                if (oldSocket->state() == QAbstractSocket::ConnectedState) {
                    oldSocket->abort();
                }
                oldSocket->deleteLater();
                LOG_NET_DATA(QString("🔄 [TCP] ClientId %1 建立新链路，已主动切断旧链路").arg(clientId));
            }
        }

        m_tcpClients[clientId] = socket;
        socket->setProperty("clientId", clientId);
        socket->setProperty("sessionId", sessionId);
        socket->setProperty("ConnType", Tcp_Custom);
    }

    m_watchdog.markSessionActive(senderAddr, sessionId);
    DbManager::instance().updateUserHwid(userName, hardwareId);
    // 注册成功 → 在线（大厅）
    DbManager::instance().setUserStatus(userName, 1);

    // 6. 打印结构化树状日志
    LOG_NET_AUTH(QString("┌── [用户注册] 来自: %1:%2").arg(actualPublicIp).arg(senderPort));
    LOG_NET_AUTH(QString("├─ 用户标识: %1").arg(userName));
    LOG_NET_AUTH(QString("├─ 会话标识: %1").arg(sessionId));
    LOG_NET_AUTH(QString("├─ 软件标识: %1").arg(clientId));
    LOG_NET_AUTH(QString("├─ 硬件标识: %1").arg(hardwareId));
    LOG_NET_AUTH(QString("├─ 本地端口: %1:%2").arg(localIp).arg(packet->localPort));

    QString ipStatus = (reportedPublicIp == actualPublicIp) ? "一致" : "不一致/尚未获取";
    LOG_NET_AUTH(QString("├─ 公网端口: %1:%2 (汇报: %3:%4 | %5)")
                     .arg(actualPublicIp).arg(senderPort).arg(reportedPublicIp.isEmpty() ? "None" : reportedPublicIp).arg(packet->publicPort).arg(ipStatus));

    LOG_NET_AUTH(QString("└─ 网络类型: %1 | 序列: %2 | 状态: 注册成功").arg(natStr).arg(header->seq));

    // 7. 发送成功响应
    SCRegisterPacket responsePacket;
    responsePacket.sessionId = sessionId;
    responsePacket.status = 2; // Registered

    if (socket) {
        sendTcpPacket(socket, S_C_REGISTER, &responsePacket, sizeof(responsePacket), sessionId);
        LOG_NET_AUTH("└─ 🚀 响应结果: 已通过 TCP 通道下发 RegisterResponse");
        sendAllReportBotInfos(clientId);
    } else {
        sendUdpPacket(senderAddr, senderPort, S_C_REGISTER, &responsePacket, sizeof(responsePacket), sessionId);
        LOG_NET_AUTH("└─ 🚀 响应结果: 已通过 UDP 通道下发 RegisterResponse");
    }
}

void NetManager::handleUnregister(const PacketHeader *header, const QHostAddress &senderAddr, quint64 senderPort, QTcpSocket *socket)
{
    if (!header || header->sessionId == 0) return;

    quint32 sid = header->sessionId;
    QString clientId;
    RegisterInfo info;
    bool sessionFound = false;

    // --- 1. 原子式提取会话数据 ---
    {
        QWriteLocker locker(&m_registerInfosLock);
        if (m_sessionIndex.contains(sid)) {
            clientId = m_sessionIndex.take(sid);
            if (m_registerInfos.contains(clientId)) {
                info = m_registerInfos.take(clientId);
                sessionFound = true;
            }
        }
    }

    if (!sessionFound || clientId.isEmpty()) {
        LOG_NET_AUTH(QString("⚠ [注销失败] 未找到活跃会话: SID(%1)").arg(sid));
        return;
    }

    // --- 2. 回复注销确认响应 ---
    if (socket && socket->state() == QAbstractSocket::ConnectedState) {
        sendTcpPacket(socket, S_C_UNREGISTER, nullptr, 0, sid);
        LOG_NET_AUTH("│   ├─ 📤 已通过 TCP 发送注销确认");
    } else {
        sendUdpPacket(senderAddr, senderPort, S_C_UNREGISTER, nullptr, 0, sid);
        LOG_NET_AUTH("│   ├─ 📤 已通过 UDP 尝试回复注销确认");
    }

    // --- 3. 看门狗状态同步 ---
    QString userIp = info.publicIp.isEmpty() ? cleanAddress(senderAddr) : info.publicIp;
    m_watchdog.markSessionInactive(QHostAddress(userIp), sid);

    // --- 4. 清理业务玩家表 PlayerInfo ---
    {
        QWriteLocker pLocker(&m_playerInfosLock);
        m_playerInfos.remove(clientId);
        if (!info.userName.isEmpty()) {
            m_userNameToClientId.remove(info.userName.toLower());
        }
    }

    // --- 5. 回收物理 TCP 链路 ---
    if (m_tcpClients.contains(clientId)) {
        QTcpSocket* clientSocket = m_tcpClients.take(clientId);
        if (clientSocket) {
            clientSocket->disconnect(this);
            if (clientSocket->state() == QAbstractSocket::ConnectedState) {
                clientSocket->disconnectFromHost();
            }
            clientSocket->deleteLater();
            LOG_NET_AUTH("│   ├─ 🔌 物理 TCP 链路已断开释放");
        }
    }

    // --- 6. 准确统计并输出审计日志 ---
    qint64 durationSec = (info.firstSeen > 0) ? (QDateTime::currentMSecsSinceEpoch() - info.firstSeen) / 1000 : 0;
    QString durationStr = QString("%1h %2m %3s")
                              .arg(durationSec / 3600)
                              .arg((durationSec % 3600) / 60)
                              .arg(durationSec % 60);

    LOG_NET_AUTH(QString("┌── [用户注销成功] 用户: %1").arg(info.userName));
    LOG_NET_AUTH(QString("├─ ClientId: %1").arg(clientId));
    LOG_NET_AUTH(QString("├─ 会话时长: %1").arg(durationStr));
    LOG_NET_AUTH(QString("└─ 状态: 内存凭证与物理连接已彻底释放"));

    if (!info.userName.isEmpty())
        DbManager::instance().setUserStatus(info.userName, 0);

    // --- 7. 通知 BotManager 及时释放房间成员与槽位映射 ---
    emit clientExpired(clientId);
    MatchManager::instance()->onClientDisconnected(clientId);
}

quint8 NetManager::updateSessionState(quint32 sessionId, const QHostAddress &addr, quint16 port, bool isTcp, bool *outIpChanged)
{
    if (sessionId == 0) {
        LOG_WARNING("⚠ [AUTH] 拒绝状态更新: 传入的会话ID为匿名ID (0)");
        return Unregistered;
    }

    m_watchdog.markSessionActive(addr, sessionId);

    QWriteLocker locker(&m_registerInfosLock);

    // 1. 校验会话索引是否存在
    if (!m_sessionIndex.contains(sessionId)) {
        LOG_ERROR(QString("❌ [AUTH] 状态更新失败: 会话 SID:%1 未在系统索引中登记（可能已被踢出或未注册）").arg(sessionId));
        return Unregistered;
    }

    QString clientId = m_sessionIndex.value(sessionId);

    // 2. 校验具体注册信息是否存在
    if (!m_registerInfos.contains(clientId)) {
        LOG_ERROR(QString("❌ [AUTH] 状态更新失败: 找不到与 SID:%1 绑定的客户端身份 CID:%2").arg(sessionId).arg(clientId));
        return Unregistered;
    }

    RegisterInfo &info = m_registerInfos[clientId];

    // 3. 更新活跃时间
    info.lastSeen = QDateTime::currentMSecsSinceEpoch();

    // 4. 检测并更新 IP / 端口变更
    QString cleanIp = cleanAddress(addr);
    if (outIpChanged) *outIpChanged = false;

    // A. IP 变动检测（无论 TCP 还是 UDP 都会改变真实的公网出网 IP）
    bool ipMismatched = (info.publicIp != cleanIp && !info.publicIp.isEmpty());
    if (ipMismatched) {
        if (outIpChanged) *outIpChanged = true;
        LOG_NET_AUTH(QString("🔄 [AUTH] 检测到客户端公网 IP 发生变动 -> CID: %1 | 原IP: %2 | 新IP: %3 (协议: %4)")
                         .arg(clientId, info.publicIp, cleanIp, isTcp ? "TCP" : "UDP"));
        info.publicIp = cleanIp;
    }

    // B. 端口变动检测（核心修复：只有 UDP 心跳包才允许更新 publicPort 打洞端口！）
    if (!isTcp) {
        // 如果是首次记录 UDP 端口，或者 UDP NAT 映射真的漂移了
        if (info.publicPort != port) {
            if (info.publicPort != 0) {
                LOG_NET_AUTH(QString("🔄 [AUTH] 客户端 UDP 映射端口变动 -> CID: %1 | 原UDP端口: %2 | 新UDP端口: %3")
                                 .arg(clientId).arg(info.publicPort).arg(port));
            }
            info.publicPort = port;
        }
    }
    // 注意：如果是 TCP 流量，绝对不覆盖 info.publicPort！TCP 直接使用 socket 发送。

    // 5. 同步业务玩家表
    {
        QWriteLocker pLocker(&m_playerInfosLock);
        if (m_playerInfos.contains(clientId)) {
            PlayerInfo &pInfo = m_playerInfos[clientId];
            pInfo.lastSeen = QDateTime::currentMSecsSinceEpoch();
            pInfo.publicIp = cleanIp;
            if (!isTcp) {
                pInfo.publicPort = port;
            }
        }
    }

    return Registered;
}

void NetManager::handleTcpPing(QTcpSocket *socket, const PacketHeader *header)
{
    if (!socket || !header) return;

    QString peerInfo = QString("%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort());

    LOG_NET_DATA(QString("📥 [TCP] 收到来自 %1 的探测包 | 命令: %2 | SID: %3")
                     .arg(peerInfo, packetTypeToString(static_cast<PacketType>(header->command)))
                     .arg(header->sessionId));

    // 1. 将探测包里的 sessionId 记录到当前 Socket 的动态属性中
    if (header->sessionId != 0) {
        socket->setProperty("sessionId", header->sessionId);

        // 2. 刷新 Session 活跃时间，彻底防止 60 秒定时器误杀断开
        bool ipChanged = false;
        quint8 status = updateSessionState(header->sessionId, socket->peerAddress(), socket->peerPort(), true, &ipChanged);

        // 3. 回复 PONG 探测响应包
        SCPongPacket pong;
        pong.status = status; // 返回当前会话的注册状态 (2: Registered, 0: Unregistered)
        sendTcpPacket(socket, S_C_PONG, &pong, sizeof(pong), header->sessionId);

        LOG_NET_DATA(QString("⚡ [TCP Ping] 成功向 %1 响应 PONG | SID: %2 | 状态: %3")
                         .arg(peerInfo)
                         .arg(header->sessionId)
                         .arg(status == Registered ? "Registered" : "Unregistered"));
    } else {
        LOG_WARNING(QString("⚠ [TCP Ping] %1 发送了匿名探测包 (SID 为 0)，跳过会话刷新").arg(peerInfo));
        SCPongPacket pong;
        pong.status = Unregistered;
        sendTcpPacket(socket, S_C_PONG, &pong, sizeof(pong), 0);
    }

    // 4. 提取 clientId 并尝试关联
    QString clientId = socket->property("clientId").toString();

    // 如果当前 Socket 尚未关联 clientId，尝试通过 sessionId 反查并绑定
    if (clientId.isEmpty() && header->sessionId != 0) {
        QReadLocker locker(&m_registerInfosLock);
        clientId = m_sessionIndex.value(header->sessionId);
        if (!clientId.isEmpty()) {
            socket->setProperty("clientId", clientId);
            LOG_NET_AUTH(QString("🔗 [TCP Ping] 成功通过 SID:%1 反查并为 Socket 绑定本地客户端标识 CID:%2")
                             .arg(header->sessionId).arg(clientId));
        }
    }

    // 5. 如果已经具有合法的客户端身份，同步当前在线的机器人状态
    if (!clientId.isEmpty()) {
        sendAllReportBotInfos(clientId);
    }
}

void NetManager::handleUdpPing(const PacketHeader *header, const QHostAddress &senderAddr, quint64 senderPort)
{
    bool ipChanged = false;
    quint32 sessionId = header->sessionId;
    int status = updateSessionState(sessionId, senderAddr, senderPort, false, &ipChanged);

    SCPongPacket pongPkt;
    pongPkt.status = status;
    sendUdpPacket(senderAddr, senderPort, S_C_PONG, &pongPkt, sizeof(pongPkt), sessionId);

    QString statusStr = (status == 2) ? "已注册 (Registered)" : "未注册 (Unregistered)";
    QString peerInfo = QString("%1:%2").arg(senderAddr.toString()).arg(senderPort);

    if (status == 2) {
        LOG_NET_DATA(QString("🏓 [UDP] 有效链路 Ping 探测 -> 目标:%1 | 会话 SID:%2 | 状态:%3 | IP变动:%4")
                         .arg(peerInfo)
                         .arg(sessionId)
                         .arg(statusStr, ipChanged ? "是" : "否"));
    } else {
        LOG_WARNING(QString("⚠ [UDP Ping] 匿名/无效探测 -> 目标:%1 | 会话 SID:%2 | 状态:%3")
                         .arg(peerInfo)
                         .arg(sessionId)
                         .arg(statusStr));
    }
}

void NetManager::handleRoomPing(const PacketHeader *header, const char *payload, const QHostAddress &addr, quint16 port)
{
    QString peerInfo = QString("%1:%2").arg(addr.toString()).arg(port);
    LOG_ROOM_INFO(QString("📥 [UDP 房间探测] 收到来自 %1 的 Room Ping 包，开始解析...").arg(peerInfo));

    if (header->payloadLen != sizeof(CSRoomPingPacket)) {
        LOG_ROOM_INFO(QString("│   └─ ❌ [错误] 校验失败: 负载长度不符 (%1 != 期望:%2 字节)")
                         .arg(header->payloadLen).arg(sizeof(CSRoomPingPacket)));
        return;
    }

    const CSRoomPingPacket *ping = reinterpret_cast<const CSRoomPingPacket*>(payload);
    if (ping->probeId == 0) {
        LOG_ROOM_INFO("│   └─ ❌ [拒绝探测] 探测 ID 为空");
        return;
    }

    // 安全提取固定长度字符串，防止末尾无 \0 溢出
    QString hostName = QString::fromUtf8(ping->targetHostName, strnlen(ping->targetHostName, 32)).trimmed();
    QString clientId = QString::fromUtf8(ping->targetClientId, strnlen(ping->targetClientId, 64)).trimmed();

    QString finalIdentifier;
    PingSearchMode mode;

    if (!hostName.isEmpty()) {
        finalIdentifier = hostName;
        mode = ByHostName;
        LOG_ROOM_INFO(QString("│   ├─ 🔍 识别模式: 依据主机名 (ByHostName) -> [%1]").arg(hostName));
    } else if (!clientId.isEmpty()) {
        finalIdentifier = clientId;
        mode = ByClientId;
        LOG_ROOM_INFO(QString("│   ├─ 🔍 识别模式: 依据客户端ID (ByClientId) -> [%1]").arg(clientId));
    } else {
        LOG_ERROR("│   └─ ❌ [错误] 识别失败: 探测包中数据不完整，HostName 与 ClientId 均为空");
        return;
    }

    struct RoomPingRateState {
        qint64 lastUpdateMs = 0;
        double tokens = 256.0;
    };
    static QHash<QString, RoomPingRateState> rateBySourceIp;
    const qint64 nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now().time_since_epoch()).count();
    for (auto it = rateBySourceIp.begin(); it != rateBySourceIp.end();) {
        if (nowMs - it->lastUpdateMs > 60000) {
            it = rateBySourceIp.erase(it);
        } else {
            ++it;
        }
    }

    const QString sourceIp = addr.toString();
    auto rateIt = rateBySourceIp.find(sourceIp);
    if (rateIt == rateBySourceIp.end()) {
        if (rateBySourceIp.size() >= 4096) {
            LOG_ROOM_INFO("│   └─ 🚫 [拒绝探测] 来源速率表已满，暂不接受新来源");
            return;
        }
        rateIt = rateBySourceIp.insert(sourceIp, RoomPingRateState{nowMs, 256.0});
    }

    RoomPingRateState &rateState = rateIt.value();
    const qint64 elapsedMs = qMax<qint64>(0, nowMs - rateState.lastUpdateMs);
    rateState.tokens = qMin(256.0, rateState.tokens + elapsedMs * 0.064);
    rateState.lastUpdateMs = nowMs;
    if (rateState.tokens < 1.0) {
        LOG_ROOM_INFO(QString("│   └─ 🚫 [拒绝探测] 来源 %1 超出 UDP 回显速率限制").arg(sourceIp));
        return;
    }
    rateState.tokens -= 1.0;

    LOG_ROOM_INFO(QString("│   └─ 📢 路由分发: 抛出 roomPingReceived 信号 | 目标标识:%1 | Probe ID:%2 -> 移交 BotManager")
                     .arg(finalIdentifier)
                     .arg(ping->probeId, 0, 16));

    emit roomPingReceived(addr, port, finalIdentifier, ping->probeId, mode);
}

void NetManager::handlePreJoinRoom(const PacketHeader *header, const CSPreJoinRoomPacket *packet, QTcpSocket *socket)
{
    QString userName = QString::fromUtf8(packet->userName, strnlen(packet->userName, sizeof(packet->userName))).trimmed();
    QString clientId = QString::fromUtf8(packet->clientId, strnlen(packet->clientId, sizeof(packet->clientId))).trimmed();
    QString roomName = QString::fromUtf8(packet->roomName, strnlen(packet->roomName, sizeof(packet->roomName))).trimmed();
    QString hostName = QString::fromUtf8(packet->hostName, strnlen(packet->hostName, sizeof(packet->hostName))).trimmed();
    JoinSource joinSource = static_cast<JoinSource>(packet->joinSource);
    QString passWord;
    if (header && header->payloadLen >= sizeof(CSPreJoinRoomPacket)) {
        passWord = QString::fromUtf8(packet->passWord, strnlen(packet->passWord, sizeof(packet->passWord))).trimmed();
    }

    // 树状日志根节点
    LOG_CMD_JOIN(QString("📥 [加入申报] 收到预加入房间意向请求 (Session: 0x%1)")
                     .arg(QString::number(header->sessionId, 16)));

    // 1. 解析参数
    LOG_CMD_JOIN(QString("  ├─ 📋 [解析数据] 玩家: %1 | 房间: %2 | 房主: %3 | 来源: %4 | ClientID: %5 | 密码: %6")
                     .arg(userName,
                          roomName.isEmpty() ? "NULL" : roomName,
                          hostName,
                          Client::joinSourceToString(joinSource),
                          clientId,
                          passWord.isEmpty() ? "无" : "有"));

    // 2. 安全检查
    {
        QReadLocker locker(&m_registerInfosLock);
        if (header->sessionId != 0) {
            if (!m_sessionIndex.contains(header->sessionId)) {
                LOG_ERROR(QString("  └─ ❌ [安全拦截] 预加入房间拒绝: 无效的 SessionID (0x%1)")
                              .arg(QString::number(header->sessionId, 16)));
                return;
            }
            QString recordedId = m_sessionIndex.value(header->sessionId);
            if (recordedId != clientId) {
                LOG_ERROR(QString("  └─ ❌ [安全拦截] 预加入房间伪造嫌疑: Session绑定ID (%1) 与包内ID (%2) 不符")
                              .arg(recordedId, clientId));
                return;
            }
            LOG_CMD_JOIN(QString("  ├─ 🔐 [鉴权通过] Session 校验成功 (0x%1)").arg(QString::number(header->sessionId, 16)));
        }
    }

    // 准备响应包
    SCPreJoinRoomPacket responsePacket;
    memset(&responsePacket, 0, sizeof(responsePacket));
    qstrncpy(responsePacket.userName, packet->userName, sizeof(responsePacket.userName));
    qstrncpy(responsePacket.hostName, packet->hostName, sizeof(responsePacket.hostName));

    // 3. 参数校验
    if (userName.isEmpty() || clientId.isEmpty()) {
        responsePacket.status = 0;
        responsePacket.errorCode = ERR_PARAM_ERROR;
        LOG_ERROR("  └─ ❌ [参数错误] 申报拒绝: 用户名或客户端标识缺失");
        sendTcpPacket(socket, S_C_PREJOINROOM, &responsePacket, sizeof(responsePacket));
        return;
    }
    // 4. 黑名单校验
    else if (DbManager::instance().isHardwareIdBanned(clientId) ||
             DbManager::instance().isUsernameBanned(userName)) {
        responsePacket.status = 0;
        responsePacket.errorCode = ERR_BANNED_USER;
        LOG_WARNING(QString("  └─ 🛑 [黑名单拦截] 申报拒绝: 玩家 %1 (%2) 已封禁").arg(userName, clientId));
        sendTcpPacket(socket, S_C_PREJOINROOM, &responsePacket, sizeof(responsePacket));
        return;
    }
    else {
        // 5. 路由查找
        bool foundByRoomName = false;
        Client *targetClient = BotManager::instance()->getClientByRoomOrHost(roomName, hostName, foundByRoomName);

        if (!targetClient) {
            responsePacket.status = 0;
            responsePacket.errorCode = ERR_GAME_NOT_FOUND;
            sendTcpPacket(socket, S_C_PREJOINROOM, &responsePacket, sizeof(responsePacket));
            LOG_ERROR(QString("  └─ ❓ [路由失败] 申报拒绝: 未找到房间 (%1) 或房主 (%2)").arg(roomName, hostName));
            return;
        }

        LOG_CMD_JOIN(QString("  ├─ 🎯 [路由成功] 通过%1 [%2] 找到实例 0x%3")
                         .arg(foundByRoomName ? "房间名" : "房主名", foundByRoomName ? roomName : hostName, QString::number(reinterpret_cast<quintptr>(targetClient), 16).toUpper()));

        // 5.1 加密房密码校验（房主本人免密）
        const QString requiredPass = targetClient->getRoomPassword();
        if (!requiredPass.isEmpty()) {
            const bool isOwner = targetClient->isOwner(clientId)
                    || targetClient->getHostName().compare(userName, Qt::CaseInsensitive) == 0;
            if (!isOwner && passWord != requiredPass) {
                responsePacket.status = 0;
                responsePacket.errorCode = ERR_WRONG_PASSWORD;
                sendTcpPacket(socket, S_C_PREJOINROOM, &responsePacket, sizeof(responsePacket));
                LOG_WARNING(QString("  └─ 🔐 [密码拦截] 玩家 %1 加入加密房 [%2] 密码错误或未提供")
                                .arg(userName, roomName));
                return;
            }
            LOG_CMD_JOIN(QString("  ├─ 🔐 [密码校验] %1").arg(isOwner ? "房主免密通过" : "密码匹配通过"));
        }

        PreJoinData preJoinData;
        preJoinData.socket       = socket;
        preJoinData.targetClient = targetClient;
        preJoinData.hostName     = hostName;
        preJoinData.userName     = userName;
        preJoinData.clientId     = clientId;
        preJoinData.joinSource   = joinSource;

        // 6. 事件派发
        LOG_CMD_JOIN("  └─ 🚀 [派发事件] 触发预加入数据处理信号");
        emit preJoinDataReceived(targetClient, userName.toLower(), preJoinData);
    }
}

void NetManager::handleStartWar3(const PacketHeader *header, const CSStartWar3Packet *packet)
{
    LOG_CMD_START(QString("🎮 [启动游戏] 收到 StartWar3 请求 (Session: 0x%1, Seq: %2)")
                 .arg(QString::number(header->sessionId, 16))
                 .arg(header->seq));

    // 1. 解析参数
    QString clientId = QString::fromUtf8(packet->clientId, strnlen(packet->clientId, sizeof(packet->clientId))).trimmed();
    QString userName = QString::fromUtf8(packet->userName, strnlen(packet->userName, sizeof(packet->userName))).trimmed();
    QString roomName = QString::fromUtf8(packet->roomName, strnlen(packet->roomName, sizeof(packet->roomName))).trimmed();

    LOG_CMD_START(QString("  ├─ 📋 [解析数据] 玩家: %1 | 房间: %2 | ClientID: %3")
                 .arg(userName, roomName.isEmpty() ? "NULL" : roomName, clientId));

    // 2. 安全检查与防重放
    {
        QReadLocker locker(&m_registerInfosLock);
        if (!m_sessionIndex.contains(header->sessionId)) {
            LOG_CMD_START(QString("  └─ ❌ [安全拦截] 启动拒绝: SessionID 0x%1 未鉴权")
                          .arg(QString::number(header->sessionId, 16)));
            return;
        }

        QString recordedId = m_sessionIndex.value(header->sessionId);
        if (recordedId != clientId) {
            LOG_CMD_START(QString("  └─ ❌ [安全拦截] 启动拒绝: 身份冒用 (Session绑定:%1, 包内:%2)")
                          .arg(recordedId, clientId));
            return;
        }

        if (m_registerInfos.contains(recordedId)) {
            if (header->seq <= m_registerInfos[recordedId].lastSeq) {
                LOG_CMD_START(QString("  └─ 🛑 [重放拦截] 启动拒绝: 收到过期 Seq (当前:%1, 记录:%2)")
                                .arg(header->seq)
                                .arg(m_registerInfos[recordedId].lastSeq));
                return;
            }
        }

        LOG_CMD_START(QString("  ├─ 🔐 [鉴权通过] 身份与防重放校验成功 (0x%1)").arg(QString::number(header->sessionId, 16)));
    }

    // 3. 路由与派发
    if (BotManager::instance()) {
        LOG_CMD_START("  └─ 🚀 [派发事件] 转交机器人管理器处理");
        BotManager::instance()->handleStartWar3(clientId, userName, roomName);
    } else {
        LOG_CMD_START("  └─ ⚠ [异常拦截] 启动终止: 机器人管理器未初始化");
    }
}

void NetManager::handleUpdateProgressResponse(const PacketHeader *header, const CSUpdateProgressPacket *packet)
{
    LOG_PROGRESS(QString("🔄 [进度同步] 收到更新包 (Session: 0x%1)")
                     .arg(QString::number(header->sessionId, 16)));

    // 1. 安全检查与身份识别
    QString clientId;
    QString registeredUserName;
    {
        QReadLocker locker(&m_registerInfosLock);
        clientId = m_sessionIndex.value(header->sessionId);
        if (!clientId.isEmpty()) {
            registeredUserName = m_registerInfos.value(clientId).userName;
        }
    }

    if (clientId.isEmpty()) {
        LOG_PROGRESS(QString("  └─ ❌ [安全拦截] 拒绝处理: 未授权的会话"));
        return;
    }
    LOG_PROGRESS(QString("  ├─ 🛡 [鉴权通过] 匹配 ClientId: %1").arg(clientId));

    // 2. 解析包内信息
    QString hostName = QString::fromUtf8(packet->hostName, strnlen(packet->hostName, sizeof(packet->hostName))).trimmed();
    QString roomName = QString::fromUtf8(packet->roomName, strnlen(packet->roomName, sizeof(packet->roomName))).trimmed();
    QString userName = QString::fromUtf8(packet->userName, strnlen(packet->userName, sizeof(packet->userName))).trimmed();

    LOG_PROGRESS(QString("  ├─ 📦 [解析数据] 会话账号: %1 | 包内玩家: %2 | ClientId: %3 | 房间: %4 | 房主: %5 | 进度: %6%% | 状态码: %7")
                     .arg(registeredUserName.isEmpty() ? "(空)" : registeredUserName,
                          userName.isEmpty() ? "(空)" : userName,
                          clientId,
                          roomName.isEmpty() ? "空" : roomName,
                          hostName.isEmpty() ? "空" : hostName)
                     .arg(packet->progress)
                     .arg(packet->stateCode));

    static QSet<QString> loggedUsers;

    // 3. 校验房间名
    if (roomName.isEmpty()) {
        if (!loggedUsers.contains(userName)) {
            LOG_PROGRESS(QString("  └─ ⚠ [协议异常] 玩家 %1 的房间名为空，终止处理！").arg(userName));
            loggedUsers.insert(userName);
        } else {
            LOG_PROGRESS(QString("  └─ ⚠ [协议异常] 拦截空房间包"));
        }
        return;
    }

    loggedUsers.remove(userName);

    // 4. 路由查找目标客户端
    bool foundByRoomName = false;
    Client *targetClient = BotManager::instance()->getClientByRoomOrHost(roomName, hostName, foundByRoomName);

    if (!targetClient) {
        LOG_PROGRESS(QString("  └─ ❓ [路由失败] 无法找到对应的客户端 (房间: %1, 房主: %2)")
                      .arg(roomName, hostName));
        return;
    }

    LOG_PROGRESS(QString("  ├─ 🎯 [路由成功] 通过%1 [%2] 找到实例 0x%3")
                     .arg(foundByRoomName ? "房间名" : "房主名", foundByRoomName ? roomName : hostName, QString::number(reinterpret_cast<quintptr>(targetClient), 16).toUpper()));

    if (packet->stateCode == 500) {
        if (getPlayerState(clientId) != PlayerState::Loading) {
            setPlayerState(clientId, PlayerState::Loading, roomName);
            LOG_PLAYER_STATE(QString("⏳ [状态迁移] 玩家 %1 状态码为 500，状态更新为 -> Loading (当前读条: %2%)")
                                 .arg(userName).arg(packet->progress));
        }
    }

    // 5. 事件派发
    LOG_PROGRESS("  └─ 🚀 [派发事件] 触发更新进度发送信号");
    emit updateProgressResponse(targetClient, *packet, m_tcpClients);
}

void NetManager::handleReplaceSlot(const PacketHeader *header, const CSReplaceSlotPacket *packet)
{
    QString userName = QString::fromUtf8(packet->userName, strnlen(packet->userName, sizeof(packet->userName))).trimmed();
    QString clientId = QString::fromUtf8(packet->clientId, strnlen(packet->clientId, sizeof(packet->clientId))).trimmed();

    {
        QReadLocker locker(&m_registerInfosLock);
        if (!m_sessionIndex.contains(header->sessionId)) {
            LOG_ERROR(QString("🛡 [安全拦截] REPLACE_SLOT 拒绝: 未经授权的 Session (0x%1)")
                          .arg(QString::number(header->sessionId, 16)));
            return;
        }

        QString recordedId = m_sessionIndex.value(header->sessionId);
        if (recordedId != clientId) {
            LOG_ERROR(QString("🛡 [安全拦截] REPLACE_SLOT 拒绝: 身份不匹配 (Session绑定:%1, 包内声明:%2)")
                          .arg(recordedId, clientId));
            return;
        }
    }

    LOG_NET_DATA(QString("🔄 [TCP 接收] C_S_REPLACE_SLOT | 用户: %1 | ID: %2").arg(userName, clientId));

    if (BotManager::instance()) {
        BotManager::instance()->handleReplaceSlot(clientId, userName);
    } else {
        LOG_WARNING("⚠ 动作拦截: BotManager 实例不可用");
    }
}

void NetManager::handleDesignatedAction(const PacketHeader *header, const CSDesignatedActionPacket *packet)
{
    QString clientId;
    {
        QReadLocker locker(&m_registerInfosLock);
        clientId = m_sessionIndex.value(header->sessionId);
    }

    if (clientId.isEmpty()) {
        LOG_ERROR(QString("🛡 [安全拦截] DESIGNATED_ACTION 拒绝: 未授权会话 0x%1").arg(QString::number(header->sessionId, 16)));
        return;
    }

    quint8 actionId  = packet->actionType;
    quint32 dataSize = packet->dataSize;
    QString data  = QString::fromUtf8(packet->data, strnlen(packet->data, sizeof(packet->data))).trimmed();
    QString userName = QString::fromUtf8(packet->userName, strnlen(packet->userName, sizeof(packet->userName))).trimmed();

    if (actionId == 0x60 || actionId == 0x6B) {
        LOG_CMD_MAP(QString("🎯 [地图动作] 玩家: %1 | 客户端: %2 | 动作: 0x%3 | 数据: [%4] (长度: %5)")
                        .arg(userName, clientId, QString::number(actionId, 16).toUpper(), data)
                        .arg(dataSize));
    }

    if (BotManager::instance()) {
        BotManager::instance()->handleDesignatedAction(clientId, userName, actionId, data, dataSize);
    }
}

void NetManager::handleTranslatedMessage(const PacketHeader *header, const CSTranslatedMessagePacket *packet)
{
    // 1. 安全检查与身份识别
    QString clientId;
    {
        QReadLocker locker(&m_registerInfosLock);
        clientId = m_sessionIndex.value(header->sessionId);
    }

    if (clientId.isEmpty()) {
        LOG_ERROR(QString("🛡 [安全拦截] TRANSLATED_MESSAGE 拒绝: 未授权会话 0x%1")
                      .arg(QString::number(header->sessionId, 16)));
        return;
    }

    // 2. 获取内容与用户名
    QString translatedMessage = QString::fromUtf8(packet->message, strnlen(packet->message, sizeof(packet->message)));
    if (translatedMessage.isEmpty()) return;

    QString userName = m_registerInfos.contains(clientId) ? m_registerInfos[clientId].userName : "Unknown";

    LOG_NET_DATA(QString("🌐 [翻译中继] 来自: %1 | PID: %2 | 译文: %3")
                 .arg(userName).arg(packet->pid).arg(translatedMessage));

    if (!BotManager::instance()) return;

    // 3. 查找上下文
    Bot *targetBot = BotManager::instance()->findBotByMemberClientId(clientId);
    bool isTranslator = (userName == "*Translator");

    // 4. 执行分发逻辑
    if (targetBot && targetBot->client) {
        // 情况 A: 翻译者在房间里，直接通过所属机器人中继
        targetBot->client->relayPlayerMessage(
            static_cast<quint8>(packet->pid),
            translatedMessage,
            QList<quint8>(),
            packet->extraScope,
            true
            );
        LOG_NET_DATA(QString("│   └─ ✅ 房间内定向中继完成 (房间: %1)").arg(targetBot->gameCreateInfo.roomName));
    }
    else if (isTranslator) {
        // 情况 B: 是 *Translator 但不在房间，寻找第一个在线的机器人进行代发
        bool relayed = false;

        for (Bot *bot : qAsConst(BotManager::instance()->m_bots)) {
            // 只要机器人在线（Client已连接），就借用它的 relayPlayerMessage 发送
            if (bot && bot->client && bot->client->isConnected()) {
                bot->client->relayPlayerMessage(
                    static_cast<quint8>(packet->pid),
                    translatedMessage,
                    QList<quint8>(),
                    packet->extraScope,
                    true
                    );

                LOG_NET_DATA(QString("│   └─ ✅ 全局翻译中继: 由在线机器人 [%1] 代发完成").arg(bot->userName));
                relayed = true;
                break;
            }
        }

        if (!relayed) {
            LOG_ERROR(QString("│   └─ ❌ 中继失败: 翻译器不在房间，且没有找到任何在线的机器人"));
        }
    }
    else {
        // 情况 C: 普通玩家且不在房间，拦截
        LOG_ERROR(QString("│   └─ ❌ 中继失败: 玩家 %1 当前不在任何活跃房间实例中").arg(userName));
    }
}

void NetManager::handleCommand(const PacketHeader *header, const CSCommandPacket *packet, QTcpSocket *socket)
{
    QString clientId = QString::fromUtf8(packet->clientId, strnlen(packet->clientId, sizeof(packet->clientId)));
    QString userName = QString::fromUtf8(packet->userName, strnlen(packet->userName, sizeof(packet->userName)));
    QString roomName = QString::fromUtf8(packet->roomName, strnlen(packet->roomName, sizeof(packet->roomName)));
    QString command = QString::fromUtf8(packet->command, strnlen(packet->command, sizeof(packet->command)));
    QString text = QString::fromUtf8(packet->text, strnlen(packet->text, sizeof(packet->text)));
    quint8 flag = packet->flag;
    const quint32 roomId = (header && header->payloadLen >= sizeof(CSCommandPacket)) ? packet->roomId : 0;

    {
        QWriteLocker locker(&m_registerInfosLock);

        if (!m_sessionIndex.contains(header->sessionId)) {
            LOG_ERROR(QString("🛑 [TCP 指令拒绝] 未鉴权连接 (SessionID: %1)").arg(header->sessionId));
            if (command == "/host") {
                LOG_CMD_ALL("│   └─ 🛡 动作: 发送 RETRY_HOST 指令");
                sendRetryCommand(socket);
            }
            return;
        }

        QString recordedId = m_sessionIndex.value(header->sessionId);
        if (recordedId != clientId) {
            LOG_WARNING("🚫 [安全拦截] 客户端 ID 不匹配 (疑似伪造包)");
            LOG_WARNING(QString("│   ├─ 🔒 Session 绑定: %1").arg(recordedId));
            LOG_WARNING(QString("│   └─ 🔓 数据包声称:   %1").arg(clientId));
            return;
        }

        if (!m_registerInfos.contains(clientId)) {
            LOG_WARNING(QString("⚠ [指令拒绝] 数据不一致: ClientId %1 的信息已丢失").arg(clientId));
            return;
        }

        RegisterInfo &registerInfo = m_registerInfos[clientId];

        if (DbManager::instance().isHardwareIdBanned(registerInfo.hardwareId) ||
            DbManager::instance().isUsernameBanned(registerInfo.userName)) {
            LOG_WARNING(QString("🛡 [安全拦截] 封禁用户试图执行指令: %1").arg(registerInfo.userName));
            sendMessageToClient(clientId, S_C_ERROR, ERR_PERMISSION_DENIED);
            return;
        }

        if (header->seq <= registerInfo.lastSeq) {
            LOG_WARNING(QString("🛡 [重放拦截] 收到过期包, Seq: %1 (当前: %2)").arg(header->seq).arg(registerInfo.lastSeq));
            return;
        }
        registerInfo.lastSeq = header->seq;
    }

    LOG_CMD_ALL("🎮 [TCP 指令接收]");
    LOG_CMD_ALL(QString("│   ├─ 👤 发送者: %1").arg(userName));
    LOG_CMD_ALL(QString("│   ├─ 🟢 状态: %1").arg(flag));
    LOG_CMD_ALL(QString("│   ├─ 🔗 ClientId: %1").arg(clientId));
    LOG_CMD_ALL(QString("│   ├─ 💬 指令:   %1").arg(command));
    if (roomId != 0) LOG_CMD_ALL(QString("│   ├─ 🆔 RoomId: 0x%1").arg(QString::number(roomId, 16).toUpper()));
    if (!text.isEmpty()) LOG_CMD_ALL(QString("│   ├─ 📄 参数:   %1").arg(text));
    LOG_CMD_ALL("│   └─ 🚀 动作:    分发至 BotManager");

    emit commandReceived(clientId, userName, roomName, command, text, flag, roomId);
}

void NetManager::hardwareBan(const QString &targetUser, const QString &reason, uint days)
{
    QString hwid = getHwidByUsername(targetUser);

    if (hwid.isEmpty()) {
        LOG_ERROR("无法封禁：找不到该用户的硬件记录");
        return;
    }

    DbManager::instance().banHardwareId(hwid, targetUser, reason, days);

    kickUserIfOnline(targetUser);

    LOG_NET_DATA(QString("🚫 管理员已封禁用户: %1 (机器码: %2)").arg(targetUser, hwid));
}

void NetManager::handleCheckMapCRC(const PacketHeader *header, const CSCheckMapCRCPacket *packet, const QHostAddress &senderAddr, quint64 senderPort)
{
    // 1. 提取并清理数据
    QString crcHex = QString::fromUtf8(packet->crcHex, strnlen(packet->crcHex, sizeof(packet->crcHex))).trimmed().toUpper();

    // 准备通用的响应结构体
    SCCheckMapCRCPacket responsePacket;
    memset(&responsePacket, 0, sizeof(responsePacket));
    qstrncpy(responsePacket.crcHex, crcHex.toUtf8().constData(), sizeof(responsePacket.crcHex));

    // 2. 校验端白名单拦截（第一道防线）
    if (!m_allowedCrcMaps.contains(crcHex)) {
        LOG_WARNING(QString("🛡 [CRC拒绝] 非白名单请求: %1 来自 %2").arg(crcHex, senderAddr.toString()));
        responsePacket.exists = 1; // 告诉客户端“已存在”，从而诱骗其放弃上传
        sendUdpPacket(senderAddr, senderPort, S_C_CHECKMAPCRC, &responsePacket, sizeof(responsePacket), header->sessionId);
        return;
    }

    // 3. 检查文件夹总数（第二道防线）
    QDir rootDir(m_crcRootPath);
    QStringList subDirs = rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const int MAX_CRC_FOLDERS = 20;

    // 如果超过上限且当前 CRC 还没有对应的文件夹
    if (subDirs.size() >= MAX_CRC_FOLDERS && !subDirs.contains(crcHex)) {
        LOG_CRITICAL(QString("⚠ [磁盘保护] CRC 缓存文件夹已达上限 (%1), 拒绝新图上传").arg(MAX_CRC_FOLDERS));
        responsePacket.exists = 1;
        sendUdpPacket(senderAddr, senderPort, S_C_CHECKMAPCRC, &responsePacket, sizeof(responsePacket), header->sessionId);
        return;
    }

    // 4. 物理文件存在性校验
    QString scriptDir = m_crcRootPath + "/" + crcHex;
    // 必须 common.j, blizzard.j, war3map.j 三者全在才视为 exists
    bool isFullyPrecached = QFile::exists(scriptDir + "/common.j") &&
                            QFile::exists(scriptDir + "/blizzard.j") &&
                            QFile::exists(scriptDir + "/war3map.j");

    if (isFullyPrecached) {
        LOG_NET_DATA(QString("✅ [CRC校验通过] %1 及其脚本已在服务器就绪").arg(crcHex));
        responsePacket.exists = 1;
    } else {
        LOG_NET_DATA(QString("🔍 [CRC脚本缺失] %1 正在授权上传 (SessionID: %2)").arg(crcHex).arg(header->sessionId));
        responsePacket.exists = 0;

        // 5. 只有在确定要上传时，才生成授权令牌
        QWriteLocker locker(&m_tokenLock);
        m_pendingUploadTokens.insert(crcHex, header->sessionId);
    }

    // 6. 发送最终判定的响应包
    sendUdpPacket(senderAddr, senderPort, S_C_CHECKMAPCRC, &responsePacket, sizeof(responsePacket), header->sessionId);
}

// ==================== TCP ====================

TcpConnType NetManager::identifyTcpProtocol(QTcpSocket *socket)
{
    qint64 available = socket->bytesAvailable();

    // 1. 最小长度检查
    if (available < 4) {
        LOG_NET_DATA(QString("│   ├─ ⏳ 等待识别: 缓冲区数据过短 (%1 字节)").arg(available));
        return Tcp_Unknown;
    }

    QString peerInfo = QString("%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort());

    // 2. 预览头部数据
    QByteArray head = socket->peek(8);
    const PacketHeader *pHeader = reinterpret_cast<const PacketHeader*>(head.constData());

    LOG_NET_DATA("🔌 [TCP 协议识别阶段]");
    LOG_NET_DATA(QString("│   ├─ 👤 连接来源: %1").arg(peerInfo));

    // --- 识别分支 ---

    // 分支 A: 检查是否为地图上传通道
    if (head.startsWith("W3UP")) {
        socket->setProperty("ConnType", Tcp_Upload);
        LOG_NET_DATA("│   ├─ 🏷  特征匹配: ASCII [W3UP]");
        LOG_NET_DATA("│   └─ ✅ 判定结果: 文件上传通道 (UPLOAD)");
        return Tcp_Upload;
    }

    // 分支 B: 检查是否为控制指令通道
    if (pHeader->magic == PROTOCOL_MAGIC) {
        socket->setProperty("ConnType", Tcp_Custom);
        LOG_NET_DATA(QString("│   ├─ 🏷  特征匹配: 指令魔数 0x%1").arg(QString::number(PROTOCOL_MAGIC, 16).toUpper()));
        LOG_NET_DATA("│   └─ ✅ 判定结果: 平台控制连接 (CUSTOM)");
        return Tcp_Custom;
    }

    // 分支 C: 检查是否为魔兽争霸3 原始游戏连接
    if (static_cast<unsigned char>(head[0]) == 0xF7) {
        socket->setProperty("ConnType", Tcp_W3GS);
        LOG_NET_DATA("│   ├─ 🏷  特征匹配: W3GS 引导符 0xF7");
        LOG_NET_DATA("│   └─ ✅ 判定结果: 魔兽游戏连接 (W3GS)");
        return Tcp_W3GS;
    }

    // 分支 D: 非法协议或垃圾数据
    if (available >= 8) {
        QString hexData = head.toHex(' ').toUpper();
        LOG_WARNING(QString("🛡 [协议安全拦截] 非法 TCP 连接头\n"
                            "│   ├─ 来源: %1\n"
                            "│   ├─ 长度: %2 字节\n"
                            "│   ├─ 原始数据: %3\n"
                            "│   └─ 动作: 拒绝识别，强制关闭").arg(peerInfo).arg(available).arg(hexData));
        socket->disconnectFromHost();
    }

    return Tcp_Unknown;
}

void NetManager::onTcpReadyRead()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) {
        LOG_ERROR("❌ [onTcpReadyRead] 异常：无法获取信号发送者 Socket");
        return;
    }

    // 获取当前连接类型
    QVariant typeProp = socket->property("ConnType");
    int connType = typeProp.isValid() ? typeProp.toInt() : Tcp_Unknown;

    LOG_NET_DATA(QString("📥 [TCP 接收] 来源: %1:%2 | 当前通道类型: %3")
                  .arg(socket->peerAddress().toString())
                  .arg(socket->peerPort())
                  .arg(connType == Tcp_Unknown ? "未知 (需识别)" : (connType == Tcp_Upload ? "文件上传" : "指令控制")));

    // 1. 如果类型未知，先进行协议识别
    if (connType == Tcp_Unknown) {
        LOG_NET_DATA("├─ 🔍 检测到未知协议连接，启动识别程序...");
        connType = identifyTcpProtocol(socket);

        if (connType == Tcp_Unknown) {
            LOG_NET_DATA("└─ ⏳ 识别结果: 数据仍不足以判断，等待后续报文...");
            return;
        } else {
            LOG_NET_DATA(QString("└─ ✅ 识别成功: 已切换至 %1 模式")
                         .arg(connType == Tcp_Upload ? "UPLOAD" : "COMMAND"));
        }
    }

    // 2. 根据识别到的类型进行逻辑分发
    switch (static_cast<TcpConnType>(connType)) {
    case Tcp_Upload:
        LOG_NET_DATA("└─ 🚀 分发数据至 handleTcpUploadMessage");
        handleTcpUploadMessage(socket);
        break;

    case Tcp_Custom:
        LOG_NET_DATA("└─ 🚀 分发数据至 handleTcpCustomMessage");
        handleTcpCustomMessage(socket);
        break;

    default:
        LOG_WARNING(QString("└─ ⚠ 异常分支：未定义的 TcpConnType 枚举值: %1").arg(connType));
        break;
    }
}

void NetManager::handleTcpUploadMessage(QTcpSocket *socket)
{
    if (!socket) return;

    QDataStream in(socket);
    in.setVersion(QDataStream::Qt_5_15);

    while (socket->bytesAvailable() > 0) {
        // --- 阶段 1: 协议头解析 ---
        if (!socket->property("HeaderParsed").toBool()) {
            const int MIN_HEADER_SIZE = 16;
            if (socket->bytesAvailable() < MIN_HEADER_SIZE) return;

            QByteArray headerPeep = socket->peek(MIN_HEADER_SIZE);
            QDataStream peepStream(headerPeep);
            peepStream.skipRawData(12);
            quint32 nameLenPreview;
            peepStream >> nameLenPreview;

            if (nameLenPreview > 256 || socket->bytesAvailable() < MIN_HEADER_SIZE + nameLenPreview) return;

            // 1. 校验魔数
            if (socket->read(4) != "W3UP") {
                socket->disconnectFromHost();
                return;
            }

            // 2. CRC 白名单校验
            QString crcToken = QString::fromLatin1(socket->read(8)).trimmed().toUpper();
            if (!m_allowedCrcMaps.contains(crcToken)) {
                LOG_WARNING("🛡 [拒绝] 非白名单CRC: " + crcToken);
                sendUploadResult(socket, crcToken, "Forbidden CRC", false, UPLOAD_ERR_TOKEN);
                socket->disconnectFromHost();
                return;
            }

            // 3. 提取 Session & 文件名
            quint32 sid = 0;
            {
                QReadLocker locker(&m_tokenLock);
                sid = m_pendingUploadTokens.value(crcToken, 0);
            }
            socket->setProperty("CrcToken", crcToken);
            socket->setProperty("SessionId", sid);

            quint32 nameLen; in >> nameLen;
            QString fileName = QFileInfo(QString::fromUtf8(socket->read(nameLen))).fileName();
            if (!isValidFileName(fileName)) {
                socket->disconnectFromHost();
                return;
            }

            // 4. 文件大小与存在性检查 (只记录不上传)
            qint64 fileSize; in >> fileSize;
            if (fileSize <= 0 || fileSize > 3 * 1024 * 1024) {
                socket->disconnectFromHost();
                return;
            }

            LOG_NET_DATA(QString("📦 [文件上传开始] Token: %1").arg(crcToken));
            LOG_NET_DATA(QString("│   ├─ 文件: %1").arg(fileName));
            LOG_NET_DATA(QString("│   ├─ 大小: %1 KB").arg(fileSize / 1024.0, 0, 'f', 2));
            LOG_NET_DATA(QString("│   └─ 来源: %1 (Session: %2)").arg(socket->peerAddress().toString()).arg(sid));

            QString savePath = m_crcRootPath + "/" + crcToken + "/" + fileName;
            if (QFile::exists(savePath)) {
                LOG_NET_DATA(QString("⚡ [跳过上传] 文件已存在: %1/%2").arg(crcToken, fileName));
                updatePlayerCrcRecord(sid, crcToken, cleanAddress(socket->peerAddress()));
                sendUploadResult(socket, crcToken, fileName, true, UPLOAD_OK);
                updateMostFrequentCrc();
                socket->disconnectFromHost(); // 任务完成，断开即可
                return;
            }

            // 5. 准备写入文件
            QDir().mkpath(m_crcRootPath + "/" + crcToken);
            QFile *file = new QFile(savePath);
            if (!file->open(QIODevice::WriteOnly)) {
                delete file;
                socket->disconnectFromHost();
                return;
            }

            socket->setProperty("FilePtr", QVariant::fromValue((void*)file));
            socket->setProperty("BytesTotal", fileSize);
            socket->setProperty("BytesWritten", (qint64)0);
            socket->setProperty("HeaderParsed", true);
            socket->setProperty("FileName", fileName);
        }

        // --- 阶段 2: 数据流写入 ---
        if (socket->property("HeaderParsed").toBool()) {
            QFile *file = static_cast<QFile*>(socket->property("FilePtr").value<void*>());
            if (!file) break;

            qint64 total = socket->property("BytesTotal").toLongLong();
            qint64 current = socket->property("BytesWritten").toLongLong();
            qint64 bytesToRead = qMin((qint64)(total - current), socket->bytesAvailable());

            if (bytesToRead > 0) {
                file->write(socket->read(bytesToRead));
                current += bytesToRead;
                socket->setProperty("BytesWritten", current);

                if (current >= total) {
                    file->flush();
                    file->close(); // 关闭但不删除，标记成功
                    socket->setProperty("UploadSuccess", true);

                    updatePlayerCrcRecord(socket->property("SessionId").toUInt(),
                                          socket->property("CrcToken").toString(),
                                          cleanAddress(socket->peerAddress()));

                    sendUploadResult(socket, socket->property("CrcToken").toString(),
                                     socket->property("FileName").toString(), true, UPLOAD_OK);
                    updateMostFrequentCrc();
                    socket->disconnectFromHost();
                    return;
                }
            } else break;
        }
    }
}

void NetManager::updatePlayerCrcRecord(quint32 sessionId, const QString &crcToken, const QString &senderIp)
{
    if (crcToken.isEmpty()) return;

    QString matchedClientId;

    // 1. 查找并更新 RegisterInfo
    {
        QWriteLocker locker(&m_registerInfosLock);
        bool updated = false;

        if (sessionId != 0 && m_sessionIndex.contains(sessionId)) {
            matchedClientId = m_sessionIndex.value(sessionId);
            if (m_registerInfos.contains(matchedClientId)) {
                m_registerInfos[matchedClientId].crcToken = crcToken;
                updated = true;
            }
        }

        if (!updated && !senderIp.isEmpty()) {
            for (auto it = m_registerInfos.begin(); it != m_registerInfos.end(); ++it) {
                if (it.value().publicIp == senderIp) {
                    it.value().crcToken = crcToken;
                    matchedClientId = it.key();
                    updated = true;
                    break;
                }
            }
        }

        if (updated) {
            LOG_NET_DATA(QString("🗺 [CRC关联] 用户: %1 -> %2").arg(matchedClientId, crcToken));
        } else {
            LOG_WARNING(QString("⚠ [CRC记录失败] 找不到对应的在线用户 (SID: %1, IP: %2)").arg(sessionId).arg(senderIp));
        }
    }

    // 2. 保证无论是通过 Session 还是 IP 匹配到的，都统一更新 PlayerInfo
    if (!matchedClientId.isEmpty()) {
        QWriteLocker pLocker(&m_playerInfosLock);
        if (m_playerInfos.contains(matchedClientId)) {
            m_playerInfos[matchedClientId].crcToken = crcToken;
        }
    }
}

void NetManager::handleTcpCustomMessage(QTcpSocket *socket)
{
    if (!socket) {
        LOG_ERROR("❌ [TCP] socket 指针为空！");
        return;
    }

    // 安全过滤：只有标记为 Tcp_Custom 的连接才允许进入此解析器
    int connType = socket->property("ConnType").toInt();
    if (connType != Tcp_Custom) {
        LOG_ERROR(QString("🛡 [安全拦截] handleTcpCustomMessage 拒绝处理非自定义类型连接 (Type: %1)").arg(connType));
        return;
    }

    // 循环读取，处理粘包
    while (socket->bytesAvailable() > 0) {
        qint64 currentBytes = socket->bytesAvailable();

        // 1. 检查头部是否完整
        if (currentBytes < (qint64)sizeof(PacketHeader)) {
            LOG_NET_DATA(QString("⏳ [TCP] 剩余字节数 (%1) 不足一个包头大小 (%2)，等待下次接收...").arg(currentBytes).arg(sizeof(PacketHeader)));
            break;
        }

        // 2. 预读头部
        PacketHeader header;
        socket->peek(reinterpret_cast<char*>(&header), sizeof(PacketHeader));

        // 3. 校验魔数
        if (header.magic != PROTOCOL_MAGIC) {
            QString peerInfo = QString("%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort());
            LOG_NET_DATA("🛑 [TCP] 魔数不匹配！");
            LOG_NET_DATA(QString("│   ├─ 🔌 来源: %1").arg(peerInfo));
            LOG_NET_DATA(QString("│   ├─ ❌ 收到 Magic: 0x%1").arg(QString::number(header.magic, 16).toUpper()));
            LOG_NET_DATA(QString("│   └─ 🎯 预期 Magic: 0x%1").arg(QString::number(PROTOCOL_MAGIC, 16).toUpper()));
            socket->readAll();
            socket->disconnectFromHost();
            return;
        }

        // 4. 检查包体是否已完全到达
        qint64 totalPacketSize = sizeof(PacketHeader) + header.payloadLen;
        if (currentBytes < totalPacketSize) {
            LOG_NET_DATA(QString("⏳ [TCP] 包未完全到达。当前可用: %1 字节 | 预期总大小: %2 字节 (包含负载: %3)").arg(currentBytes).arg(totalPacketSize).arg(header.payloadLen));
            break;
        }

        // 5. 正式读取完整数据包
        LOG_NET_DATA(QString("✅ [TCP] 缓冲区数据充足 (%1/%2)，开始提取并消费完整数据包...").arg(currentBytes).arg(totalPacketSize));
        QByteArray packetData = socket->read(totalPacketSize);
        if (packetData.size() != totalPacketSize) {
            LOG_ERROR(QString("❌ [TCP] 严重错误！实际读取大小 (%1) 与预期大小 (%2) 不符").arg(packetData.size()).arg(totalPacketSize));
            break;
        }
        const PacketHeader *pHeader = reinterpret_cast<const PacketHeader*>(packetData.constData());
        const char *payload = packetData.constData() + sizeof(PacketHeader);

        PacketType packetType = static_cast<PacketType>(pHeader->command);
        LOG_NET_DATA(QString("📩 [TCP] 成功解析包 ID: 0x%1 | 负载长度: %2")
                         .arg(packetTypeToString(packetType))
                         .arg(pHeader->payloadLen));

        // A. 先尝试获取当前已绑定的 ID
        QString currentClientId = socket->property("clientId").toString();

        // 打印注册信息
        dumpRegisterInfo(currentClientId);

        // B. 如果未绑定，且包里有 SessionID，尝试进行首次绑定
        if (currentClientId.isEmpty() && pHeader->sessionId != 0) {
            LOG_NET_AUTH(QString("🔑 [TCP] 尝试使用 SessionID: %1 进行绑定...").arg(pHeader->sessionId));
            LOG_NET_AUTH("🔒 [TCP] 准备获取 m_registerInfosLock 写锁...");
            QWriteLocker locker(&m_registerInfosLock);
            LOG_NET_AUTH("🔓 [TCP] 成功持有 m_registerInfosLock 写锁");
            if (m_sessionIndex.contains(pHeader->sessionId)) {
                QString clientId = m_sessionIndex.value(pHeader->sessionId);

                int connType = socket->property("ConnType").toInt();

                if (connType == Tcp_Custom) {
                    if (m_tcpClients.contains(clientId)) {
                        QPointer<QTcpSocket> oldSocket = m_tcpClients.value(clientId);
                        if (oldSocket && oldSocket != socket) {
                            oldSocket->disconnect(this);
                            if (oldSocket->state() == QAbstractSocket::ConnectedState) {
                                LOG_NET_DATA(QString("🔄 [TCP] ClientId %1 在别处登录，断开旧连接").arg(clientId));
                                oldSocket->abort();
                            }
                            oldSocket->deleteLater();
                        }
                    }

                    m_tcpClients.insert(clientId, socket);
                    socket->setProperty("clientId", clientId);
                    socket->setProperty("sessionId", pHeader->sessionId);
                    currentClientId = clientId;

                    LOG_NET_AUTH("📢 [TCP] 准备触发 controlLinkEstablished 信号...");
                    emit controlLinkEstablished(clientId);
                    LOG_NET_AUTH("📢 [TCP] controlLinkEstablished 信号触发完毕");
                    LOG_NET_AUTH(QString("🔗 [TCP] ClientId: %1 | 状态: 绑定成功").arg(clientId));
                }
                else if (connType == Tcp_W3GS) {
                    socket->setProperty("clientId", clientId);
                    socket->setProperty("sessionId", pHeader->sessionId);
                    currentClientId = clientId;

                    LOG_NET_AUTH(QString("🎮 [TCP] 玩家: %1 (UID:%2) 已识别为 W3GS 连接")
                                 .arg(m_registerInfos[clientId].userName, clientId));
                }
            } else {
                QString peerInfo = QString("%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort());
                LOG_NET_AUTH(QString("🛡 [非法鉴权] 拦截到未知会话请求 | 来源: %1 | 提交的 SID: %2 (可能该 Session 已过期或服务端已重启)")
                                 .arg(peerInfo).arg(pHeader->sessionId));
                SCMessagePacket pkt;
                memset(&pkt, 0, sizeof(pkt));
                pkt.type = S_C_ERROR;
                pkt.code = ERR_INVALID_SESSION;
                sendTcpPacket(socket, S_C_ERROR, &pkt, sizeof(pkt), 0);
                return;
            }
             LOG_NET_AUTH("🔓 [TCP] 离开作用域，自动释放 m_registerInfosLock 写锁");
        }

        if (pHeader->sessionId != 0) {
            bool ipChanged = false;
            updateSessionState(pHeader->sessionId, socket->peerAddress(), socket->peerPort(), true, &ipChanged);
        }

        LOG_NET_DATA(QString("🔀 [TCP] 开始分发自定义分支，当前指令: %1").arg(packetTypeToString(packetType)));

        // 6. 处理具体指令
        switch (packetType) {
        case C_S_PING:
        case C_S_HEARTBEAT: {
            handleTcpPing(socket, pHeader);
            break;
        }

        case C_S_REGISTER: {
            if (pHeader->payloadLen >= sizeof(CSRegisterPacket)) {
                LOG_NET_AUTH("📥 [TCP 接收] C_S_REGISTER (玩家注册请求)");
                handleRegister(pHeader, reinterpret_cast<const CSRegisterPacket*>(payload),
                               socket->peerAddress(), socket->peerPort(), socket);
            }
            break;
        }

        case C_S_UNREGISTER: {
            if (pHeader->payloadLen != 0) {
                LOG_NET_AUTH("📨 [TCP 接收] C_S_UNREGISTER (玩家注销请求)");
                LOG_WARNING(QString("⚠ [TCP] 收到非法的注销包，负载长度为 %1 (预期为 0)").arg(pHeader->payloadLen));
            }
            handleUnregister(pHeader, socket->peerAddress(), socket->peerPort(), socket);
            break;
        }

        case C_S_PREJOINROOM: {
            if (pHeader->payloadLen >= kCSPreJoinRoomPacketBaseSize) {
                handlePreJoinRoom(pHeader, reinterpret_cast<const CSPreJoinRoomPacket*>(payload), socket);
            } else {
                LOG_ERROR(QString("⚠ [TCP] C_S_PREJOINROOM 负载长度不足 (%1 < %2)")
                              .arg(pHeader->payloadLen).arg(kCSPreJoinRoomPacketBaseSize));
            }
            break;
        }

        case C_S_START_WAR3: {
            if (pHeader->payloadLen >= sizeof(CSStartWar3Packet)) {
                handleStartWar3(pHeader, reinterpret_cast<const CSStartWar3Packet*>(payload));
            } else {
                LOG_ERROR(QString("🚀 [TCP 接收] C_S_START_WAR3 校验失败: 负载长度不足 (%1 < %2)")
                              .arg(pHeader->payloadLen).arg(sizeof(CSStartWar3Packet)));
            }
            break;
        }

        case C_S_UPDATE_PROGRESS: {
            if (pHeader->payloadLen >= sizeof(CSUpdateProgressPacket)) {
                handleUpdateProgressResponse(pHeader, reinterpret_cast<const CSUpdateProgressPacket*>(payload));
            } else {
                LOG_ERROR(QString("⚠ [TCP] C_S_UPDATE_PROGRESS 校验失败: 负载长度不足 (%1 < %2)")
                              .arg(pHeader->payloadLen).arg(sizeof(CSUpdateProgressPacket)));
            }
            break;
        }

        case C_S_REPLACE_SLOT: {
            if (pHeader->payloadLen >= sizeof(CSReplaceSlotPacket)) {
                handleReplaceSlot(pHeader, reinterpret_cast<const CSReplaceSlotPacket*>(payload));
            } else {
                LOG_ERROR(QString("⚠ [TCP] C_S_REPLACE_SLOT 校验失败: 负载长度不足 (%1 < %2)")
                              .arg(pHeader->payloadLen).arg(sizeof(CSReplaceSlotPacket)));
            }
            break;
        }

        case C_S_DESIGNATED_ACTION: {
            if (pHeader->payloadLen >= sizeof(CSDesignatedActionPacket)) {
                handleDesignatedAction(pHeader, reinterpret_cast<const CSDesignatedActionPacket*>(payload));
            } else {
                LOG_ERROR(QString("⚠ [TCP] C_S_DESIGNATED_ACTION 校验失败: 负载长度不足 (%1 < %2)")
                              .arg(pHeader->payloadLen).arg(sizeof(CSDesignatedActionPacket)));
            }
            break;
        }

        case C_S_TRANSLATED_MESSAGE: {
            if (pHeader->payloadLen >= sizeof(CSTranslatedMessagePacket)) {
                handleTranslatedMessage(pHeader, reinterpret_cast<const CSTranslatedMessagePacket*>(payload));
            } else {
                LOG_ERROR(QString("⚠ [TCP] C_S_TRANSLATED_MESSAGE 校验失败: 负载长度不足 (%1 < %2)")
                              .arg(pHeader->payloadLen).arg(sizeof(CSTranslatedMessagePacket)));
            }
            break;
        }

        case C_S_COMMAND: {
            if (pHeader->payloadLen >= kCSCommandPacketBaseSize) {
                handleCommand(pHeader, reinterpret_cast<const CSCommandPacket*>(payload), socket);
            } else {
                LOG_ERROR(QString("⚠ [TCP] C_S_COMMAND 长度异常: %1").arg(pHeader->payloadLen));
            }
            break;
        }

        case C_S_MATCH_ENQUEUE: {
            if (pHeader->payloadLen >= sizeof(CSMatchEnqueuePacket)) {
                const CSMatchEnqueuePacket *pkt = reinterpret_cast<const CSMatchEnqueuePacket*>(payload);
                QString sessionClientId;
                {
                    QReadLocker locker(&m_registerInfosLock);
                    sessionClientId = m_sessionIndex.value(pHeader->sessionId);
                }
                const QString packetClientId = QString::fromUtf8(pkt->clientId, int(strnlen(pkt->clientId, sizeof(pkt->clientId)))).trimmed();
                if (sessionClientId.isEmpty() || sessionClientId != packetClientId) {
                    sendMessageToClient(sessionClientId, S_C_ERROR, ERR_INVALID_SESSION);
                    break;
                }
                MatchManager::instance()->enqueue(pkt, pHeader->sessionId);
            }
            break;
        }

        case C_S_MATCH_CANCEL: {
            if (pHeader->payloadLen >= sizeof(CSMatchCancelPacket)) {
                QString sessionClientId;
                {
                    QReadLocker locker(&m_registerInfosLock);
                    sessionClientId = m_sessionIndex.value(pHeader->sessionId);
                }
                MatchManager::instance()->cancel(sessionClientId);
            }
            break;
        }

        case C_S_MATCH_ACCEPT: {
            if (pHeader->payloadLen >= sizeof(CSMatchAcceptPacket)) {
                const CSMatchAcceptPacket *pkt = reinterpret_cast<const CSMatchAcceptPacket*>(payload);
                QString sessionClientId;
                {
                    QReadLocker locker(&m_registerInfosLock);
                    sessionClientId = m_sessionIndex.value(pHeader->sessionId);
                }
                const QString packetClientId = QString::fromUtf8(pkt->clientId, int(strnlen(pkt->clientId, sizeof(pkt->clientId)))).trimmed();
                if (sessionClientId.isEmpty() || sessionClientId != packetClientId) {
                    sendMessageToClient(sessionClientId, S_C_ERROR, ERR_INVALID_SESSION);
                    break;
                }
                MatchManager::instance()->accept(pkt, sessionClientId);
            }
            break;
        }

        default:
            LOG_NET_DATA("❓ [TCP 未知指令]");
            LOG_NET_DATA(QString("│   └─ 🔢 Command: %1").arg(pHeader->command));
            break;
        }
        LOG_NET_DATA("🔄 [TCP] 当前包分发处理完毕，进入下一轮循环检测...");
    }
    LOG_NET_DATA(QString("🚪 [TCP] 退出 handleTcpCustomMessage，函数正常执行完毕。缓冲区剩余字节: %1").arg(socket->bytesAvailable()));
}

void NetManager::onNewTcpConnection()
{
    LOG_NET_DATA("🌐 [TCP Connection] 检测到新的挂起连接...");

    while (m_tcpServer->hasPendingConnections()) {
        QTcpSocket *socket = m_tcpServer->nextPendingConnection();
        if (!socket) {
            LOG_ERROR("│   └─ ❌ 异常: nextPendingConnection 返回空指针");
            continue;
        }

        QString peerIp = socket->peerAddress().toString();
        quint16 peerPort = socket->peerPort();

        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        LOG_NET_DATA(QString("│   ├─ 📥 握手请求: %1:%2 (已开启 LowDelayOption)").arg(peerIp).arg(peerPort));

        // 1. 看门狗拦截检查
        if (!m_watchdog.checkTcpConnection(socket->peerAddress())) {
            LOG_WARNING(QString("│   ├─ 🛡 [安全拦截] 该 IP %1 触发频率限制，强制断开").arg(peerIp));
            socket->abort();
            socket->deleteLater();
            continue;
        }

        // 2. 绑定信号
        auto c1 = connect(socket, &QTcpSocket::readyRead, this, &NetManager::onTcpReadyRead);
        auto c2 = connect(socket, &QTcpSocket::disconnected, this, &NetManager::onTcpDisconnected);
        auto c3 = connect(socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::errorOccurred),
                          this, [this, socket, peerIp](QAbstractSocket::SocketError err) {
                              QString errorDetailed = socketErrorToString(err);
                              QString stateAtError = socketStateToString(socket->state());
                              LOG_ERROR(QString("│   └─ ❗ [Socket 发生错误]"));
                              LOG_ERROR(QString(" │   ├─ 终端来源: %1").arg(peerIp));
                              LOG_ERROR(QString(" │   ├─ 异常类型: %2").arg(errorDetailed));
                              LOG_ERROR(QString(" │   ├─ 发生阶段: %3").arg(stateAtError));
                              LOG_ERROR(QString(" │   └─ 系统原文: %4").arg(socket->errorString()));
                          });

        if (c1 && c2 && c3) {
            LOG_NET_DATA(QString("✅ 信号绑定成功"));
            LOG_NET_DATA(QString("│   └─ 📝 状态: 连接已进入监听队列 (SocketID: %1)").arg(socket->socketDescriptor()));
        } else {
            LOG_CRITICAL("❌ [致命] 信号槽绑定失败！请检查函数签名。");
            socket->deleteLater();
        }
    }
}

void NetManager::onTcpDisconnected() {
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) {
        LOG_ERROR("❌ [TCP Disconnected] 严重错误：sender() 无法转换为 QTcpSocket 指针！");
        return;
    }

    // 1. 处理文件上传半途断开的情况
    QVariant fileVar = socket->property("FilePtr");
    if (fileVar.isValid()) {
        QFile *file = static_cast<QFile*>(fileVar.value<void*>());
        if (file) {
            if (file->isOpen()) file->close();
            if (!socket->property("UploadSuccess").toBool()) {
                file->remove();
                LOG_WARNING("🧹 [清理] 删除了未完成的地图文件: " + file->fileName());
            }
            delete file;
            socket->setProperty("FilePtr", QVariant());
        }
    }

    // 2. 提取当前连接中绑定的身份凭证
    QString clientId = socket->property("clientId").toString();
    quint64 sessionId = socket->property("sessionId").toULongLong();
    QString peerInfo = QString("%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort());

    // 3. 判定断开原因
    QString reason = "客户端正常关闭连接";
    if (socket->error() != QAbstractSocket::UnknownSocketError) {
        reason = QString("网络异常断开 [错误码: %1] - %2").arg(socket->error()).arg(socket->errorString());
    }

    // 🔥 【核心日志打印】：格式化输出断开节点的详细上下文信息
    LOG_WARNING("🔌 ----------------------------------------------");
    LOG_WARNING("🔌 [TCP 断开事件触发]");
    LOG_WARNING(QString("│   ├─ 🌐 物理网络地址: %1").arg(peerInfo));
    LOG_WARNING(QString("│   ├─ 🆔 玩家标识 (ClientId): %1").arg(clientId.isEmpty() ? "【🚨 未鉴权设备 / 匿名连接】" : clientId));
    LOG_WARNING(QString("│   ├─ 🔑 会话标识 (SessionId): %1").arg(sessionId == 0 ? "无" : QString::number(sessionId)));
    LOG_WARNING(QString("│   └─ ❌ 断开原因说明: %1").arg(reason));
    LOG_WARNING("🔌 ----------------------------------------------");

    // 4. 清理在线状态映射
    bool dropMatchTicket = false;
    if (!clientId.isEmpty()) {
        LOG_NET_DATA(QString("🔄 [TCP断开] 开始同步清理玩家物理连接映射 (ClientId: %1)...").arg(clientId));

        LOG_NET_DATA("🔒 [锁监控] 准备获取 m_registerInfosLock 写锁...");
        QWriteLocker locker(&m_registerInfosLock);
        LOG_NET_DATA("🔓 [锁监控] 成功持有 m_registerInfosLock 写锁");

        // 安全检查：只有当全局表中的 socket 确实是当前断开的这个 socket 时才移除
        // 防止新连接已经顶替了旧连接，旧连接断开时把新连接的映射错误删除了
        if (m_tcpClients.value(clientId) == socket) {
            m_tcpClients.remove(clientId);
            LOG_NET_DATA(QString("✨ [TCP] 映射清理成功。已从活动路由表中移除 ClientId: %1，保留会话凭证等待重连").arg(clientId));
            dropMatchTicket = true;
        } else {
            LOG_WARNING(QString("⚠️ [TCP] 活动路由表中的 Socket 与当前断开的 Socket 不一致，不执行移除。"
                                "当前全局占用者可能是新登录的连接。 (ClientId: %1)").arg(clientId));
        }
        LOG_NET_DATA("🔓 [锁监控] 离开作用域，自动释放 m_registerInfosLock 写锁");
    } else {
        LOG_NET_DATA(QString("ℹ [TCP] 该连接 (%1) 尚未绑定 ClientId，无需执行全局路由表清理。").arg(peerInfo));
    }

    if (dropMatchTicket) {
        MatchManager::instance()->onClientDisconnected(clientId);
    }

    socket->deleteLater();
}

bool NetManager::sendTcpPayload(const QString &clientId, PacketType type, const void *payload, quint64 payloadLen)
{
    if (clientId.isEmpty()) {
        return false;
    }
    QPointer<QTcpSocket> socket;
    quint32 sessionId = 0;
    {
        QReadLocker locker(&m_registerInfosLock);
        socket = m_tcpClients.value(clientId);
        if (m_registerInfos.contains(clientId)) {
            sessionId = m_registerInfos.value(clientId).sessionId;
        }
    }
    if (socket.isNull() || socket->state() != QAbstractSocket::ConnectedState) {
        return false;
    }
    return sendTcpPacket(socket.data(), type, payload, payloadLen, sessionId);
}

bool NetManager::sendCustomUIMessage(const QString &clientId, const QString &id, const QString &text,
                                     quint32 color, quint32 duration, quint8 effects, int fontSize)
{
    SCCustomUIMessagePacket pkt;
    memset(&pkt, 0, sizeof(pkt));

    strncpy(pkt.id, id.toUtf8().constData(), sizeof(pkt.id) - 1);
    strncpy(pkt.text, text.toUtf8().constData(), sizeof(pkt.text) - 1);
    pkt.color = color;
    pkt.duration = duration;
    pkt.effects = effects;
    pkt.fontSize = fontSize;

    if (m_tcpClients.contains(clientId)) {
        QTcpSocket *socket = m_tcpClients[clientId];
        if (socket && socket->state() == QAbstractSocket::ConnectedState) {
            return sendTcpPacket(socket, S_C_CUSTOM_UI_MESSAGE, &pkt, sizeof(pkt));
        }
    }
    return false;
}

bool NetManager::onNetSendCustomUIMessage(const QString &clientId, const QString &id, const QString &text, const quint32 color, const quint32 duration, const quint8 effects, const int fontSize)
{
    return sendCustomUIMessage(clientId, id, text, color, duration, effects, fontSize);
}

bool NetManager::sendEnterRoomCommand(const QString &clientId, const QString &roomName, bool isServerCmd, quint32 roomId)
{
    if(isServerCmd){
        return true;
    }

    // 1. 检查 TCP 连接是否存在
    if (!m_tcpClients.contains(clientId)) {
        LOG_ERROR("🛑 [指令发送失败]");
        LOG_ERROR(QString("│   ├─ 🎯 目标: %1").arg(clientId));
        LOG_ERROR("│   └─ ❌ 原因: 用户没有记录");
        return false;
    }

    QPointer<QTcpSocket> socket = m_tcpClients.value(clientId);

    if (socket.isNull()) {
        LOG_ERROR(QString("🛑 [发送失败] 目标 %1 已离线 (QPointer 为空)").arg(clientId));
        m_tcpClients.remove(clientId);
        return false;
    }

    // 2. 检查 Socket 状态
    if (socket->state() != QAbstractSocket::ConnectedState) {
        m_tcpClients.remove(clientId);
        LOG_ERROR("🛑 [发送失败]");
        LOG_ERROR(QString("│   ├─ 🎯 目标: %1").arg(clientId));
        LOG_ERROR("│   └─ ❌ 原因: Socket 连接已断开");
        return false;
    }

    // 3. 构造二进制 payload
    SCCommandPacket pkt;
    memset(&pkt, 0, sizeof(pkt));

    strncpy(pkt.clientId, clientId.toUtf8().constData(), sizeof(pkt.clientId) - 1);

    const char *cmd = "ENTER_ROOM";
    strncpy(pkt.command, cmd, sizeof(pkt.command) - 1);

    strncpy(pkt.text, roomName.toUtf8().constData(), sizeof(pkt.text) - 1);
    pkt.roomId = roomId;

    // 4. 发送
    bool ok = sendTcpPacket(socket, S_C_COMMAND, &pkt, sizeof(pkt));

    // 5. 日志
    if (ok) {
        LOG_CMD_HOST("🚀 [进入房间]");
        LOG_CMD_HOST(QString("│   ├─ 👤 目标用户: %1").arg(clientId));
        LOG_CMD_HOST(QString("│   ├─ 🏠 房间名称: %1").arg(roomName));
        LOG_CMD_HOST("│   └─ ✅ 发送状态: 成功！房主将自动进入房间");
    }
    return ok;
}

// void NetManager::sendUpdateProgress(const QStringList &clientIds, const QString &hostName, const QString &userName, const QString &roomName,
//                                     quint8 progress, quint16 stateCode, quint8 isError, quint8 protectionCountdown)
void NetManager::sendUpdateProgress(const QStringList &clientIds, const QString &userName, const QString &hostName, const QString &roomName,
                                    quint8 progress, quint16 stateCode, quint8 isError, quint8 protectionCountdown)
{
    LOG_PROGRESS(QString("🛰 [进度同步] 准备广播玩家 [%1] 的进度 %2% 至房间 [%3] (目标数: %4)")
                     .arg(userName).arg(progress).arg(roomName).arg(clientIds.size()));

    // 1. 构造进度包
    SCUpdateProgressPacket pkt;
    memset(&pkt, 0, sizeof(pkt));

    qstrncpy(pkt.userName, userName.toUtf8().constData(), sizeof(pkt.userName));
    qstrncpy(pkt.hostName, hostName.toUtf8().constData(), sizeof(pkt.hostName));
    qstrncpy(pkt.roomName, roomName.toUtf8().constData(), sizeof(pkt.roomName));
    pkt.progress = progress;
    pkt.stateCode = stateCode;
    pkt.isError = isError;
    pkt.protectionCountdown = protectionCountdown;

    // 2. 遍历并执行物理发送
    int successCount = 0;
    for (const QString &clientId : clientIds) {
        qstrncpy(pkt.clientId, clientId.toUtf8().constData(), sizeof(pkt.clientId));
        if (m_tcpClients.contains(clientId)) {
            QTcpSocket *socket = m_tcpClients.value(clientId);
            if (socket && socket->state() == QAbstractSocket::ConnectedState) {
                if (sendTcpPacket(socket, S_C_UPDATE_PROGRESS, &pkt, sizeof(SCUpdateProgressPacket))) {
                    successCount++;
                }
            }
        }
    }

    LOG_PROGRESS(QString("│   └─ ✅ [进度同步] 成功推送至 %1/%2 个成员").arg(successCount).arg(clientIds.size()));
}

bool NetManager::sendMapAutoCommandToHost(const QString &hostClientId, const QString &mapCommand)
{
    LOG_CMD_MAP("--------------------------------------------------");
    LOG_CMD_MAP(QString("👑 [地图命令] 正在推送专有命令至房主终端: %1").arg(hostClientId));
    LOG_CMD_MAP(QString("│   ├─ 🗺 指令内容: [%1]").arg(mapCommand));

    if (!m_tcpClients.contains(hostClientId)) {
        LOG_CMD_MAP(QString("│   └─ ❌ 发送中止: 在线列表中未找到房主 ClientId: %1").arg(hostClientId));
        LOG_CMD_MAP("--------------------------------------------------");
        return false;
    }

    QPointer<QTcpSocket> socket = m_tcpClients.value(hostClientId);
    if (socket.isNull() || socket->state() != QAbstractSocket::ConnectedState) {
        LOG_CMD_MAP("│   └─ ❌ 发送中止: 房主 Socket 连接无效或未就绪");
        LOG_CMD_MAP("--------------------------------------------------");
        m_tcpClients.remove(hostClientId);
        return false;
    }

    SCCommandPacket pkt;
    memset(&pkt, 0, sizeof(pkt));

    qstrncpy(pkt.clientId, hostClientId.toUtf8().constData(), sizeof(pkt.clientId));
    qstrncpy(pkt.command, "MAP_CMD_TO_HOST", sizeof(pkt.command));
    qstrncpy(pkt.text, mapCommand.toUtf8().constData(), sizeof(pkt.text));

    bool ok = sendTcpPacket(socket, S_C_COMMAND, &pkt, sizeof(pkt));
    if (ok) {
        LOG_CMD_MAP(QString("│   └─ ✅ 物理下发成功: [MAP_CMD_TO_HOST -> %1]").arg(mapCommand));
    } else {
        LOG_CMD_MAP("│   └─ ❌ 物理写入失败: sendTcpPacket 返回 false");
    }
    LOG_CMD_MAP("--------------------------------------------------");
    return ok;
}

bool NetManager::sendMapAutoCommandToMember(const QString &clientId, const QString &mapCommand)
{
    LOG_CMD_MAP("--------------------------------------------------");
    LOG_CMD_MAP(QString("📡 [地图指令] 准备通过 TCP 推送自动命令至客户端: %1").arg(clientId));
    LOG_CMD_MAP(QString("│   ├─ 🗺 指令内容: [%1]").arg(mapCommand));

    if (!m_tcpClients.contains(clientId)) {
        LOG_CMD_MAP(QString("│   └─ ❌ 发送中止: 在线路由表中找不到客户端: %1").arg(clientId));
        LOG_CMD_MAP("--------------------------------------------------");
        return false;
    }

    QPointer<QTcpSocket> socket = m_tcpClients.value(clientId);
    if (socket.isNull() || socket->state() != QAbstractSocket::ConnectedState) {
        LOG_CMD_MAP("│   └─ ❌ 发送中止: Socket 指针失效或非连接状态");
        LOG_CMD_MAP("--------------------------------------------------");
        m_tcpClients.remove(clientId);
        return false;
    }

    SCCommandPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    strncpy(pkt.clientId, clientId.toUtf8().constData(), sizeof(pkt.clientId) - 1);
    qstrncpy(pkt.command, "MAP_CMD", sizeof(pkt.command));
    strncpy(pkt.text, mapCommand.toUtf8().constData(), sizeof(pkt.text) - 1);

    bool ok = sendTcpPacket(socket, S_C_COMMAND, &pkt, sizeof(pkt));
    if (ok) {
        LOG_CMD_MAP(QString("│   └─ ✅ 物理写入成功: [MAP_CMD:%1] 已推送到 TCP 发送队列").arg(mapCommand));
    } else {
        LOG_CMD_MAP("│   └─ ❌ 物理写入失败: sendTcpPacket 返回 false");
    }
    LOG_CMD_MAP("--------------------------------------------------");
    return ok;
}

void NetManager::sendDesignatedActionReceived(quint8 actionId, quint32 interval, quint32 pid, const QString &playerName, const QString &data, const QStringList &clientIds)
{
    if (actionId == 0x60 || actionId == 0x6B) {
        LOG_CMD_MAP(QString("🛰 [地图动作] 动作: 0x%1 | 玩家: %2 (PID: %3) | 闭环间隔: %4 ms | 目标数: %5 | 内容: [%6]")
                        .arg(QString::number(actionId, 16).toUpper(), playerName)
                        .arg(interval)
                        .arg(clientIds.size())
                        .arg(data));
    }

    SCDesignatedActionPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.actionId = actionId;
    pkt.interval = interval;
    pkt.pid = pid;
    qstrncpy(pkt.data, data.toUtf8().constData(), sizeof(pkt.data));
    qstrncpy(pkt.userName, playerName.toUtf8().constData(), sizeof(pkt.userName));

    int successCount = 0;
    for (const QString &cid : clientIds) {
        if (m_tcpClients.contains(cid)) {
            QTcpSocket *socket = m_tcpClients.value(cid);
            if (socket && socket->state() == QAbstractSocket::ConnectedState) {
                if (sendTcpPacket(socket, S_C_DESIGNATED_ACTION, &pkt, sizeof(SCDesignatedActionPacket))) {
                    successCount++;
                }
            }
        }
    }

    if (actionId == 0x60 || actionId == 0x6B) {
        LOG_CMD_MAP(QString("│   └─ ✅ 广播送达: %1/%2 个成员").arg(successCount).arg(clientIds.size()));
    }
}

bool NetManager::sendReceivedMapCommand(const QString &hostClientId, const QString &receivedMapCommand)
{
    LOG_CMD_MAP(QString("🚀 [路障解除] 全员已对齐，指令房主 [%1] 补发 0x6B").arg(hostClientId));
    LOG_CMD_MAP(QString("│   ├─ 🗺 对应地图命令: [%1]").arg(receivedMapCommand));

    if (!m_tcpClients.contains(hostClientId)) {
        LOG_CMD_MAP(QString("│   └─ ❌ [下发失败] 房主 %1 已离线").arg(hostClientId));
        return false;
    }

    QTcpSocket *socket = m_tcpClients.value(hostClientId);
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) {
        LOG_CMD_MAP("│   └─ ❌ [下发失败] 房主 Socket 连接异常");
        return false;
    }

    SCSendSyncMapCommandPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    QByteArray utf8Mode = receivedMapCommand.toUtf8();
    qstrncpy(pkt.receivedMapCommand, utf8Mode.constData(), sizeof(pkt.receivedMapCommand));

    if (sendTcpPacket(socket, S_C_MAPCOMMAND_ACTION, &pkt, sizeof(pkt))) {
        LOG_CMD_MAP(QString("│   └─ ✅ [路障释放] 已成功将 S_C_MAPCOMMAND_ACTION 发送给房主！模式: %1").arg(receivedMapCommand));
        return true;
    }

    LOG_CMD_MAP("│   └─ ❌ 下发失败: sendTcpPacket 返回 false");
    return false;
}

bool NetManager::onNetSendReceivedMapCommand(const QString &hostClientId, const QString &receivedMapCommand)
{
    return sendReceivedMapCommand(hostClientId, receivedMapCommand);
}

QString NetManager::resolveReportServerName() const
{
    const QString configured = serverName().trimmed();
    const QString display = botDisplayName().trimmed();
    auto isGeneric = [](const QString &value) {
        const QString trimmed = value.trimmed();
        return trimmed.isEmpty()
               || trimmed.compare(QStringLiteral("Custom"), Qt::CaseInsensitive) == 0
               || trimmed.startsWith(QStringLiteral("自定义"), Qt::CaseInsensitive);
    };

    // 与公网 CN1 对齐：优先 server_name=Test；缺省再用显示前缀 CC.Dota.Test
    if (!isGeneric(configured))
        return configured;
    if (!display.isEmpty())
        return display;
    return QStringLiteral("Test");
}

// void NetManager::sendReportBotInfo(const QString &roomName, const QString &hostName, const QString &userName, const QString &address, const quint16 port, const BotState botState, const bool isLocal)
void NetManager::sendReportBotInfo(const QString &roomName, const QString &hostName, const QString &userName, const QString &address, const quint16 port, const BotState botState, const bool isLocal, const QString &serverName, quint32 roomId)
{
    const QString resolvedServerName = [&]() {
        const QString incoming = serverName.trimmed();
        auto isGeneric = [](const QString &value) {
            return value.isEmpty()
                   || value.compare(QStringLiteral("Custom"), Qt::CaseInsensitive) == 0
                   || value.startsWith(QStringLiteral("自定义"), Qt::CaseInsensitive);
        };
        return isGeneric(incoming) ? resolveReportServerName() : incoming;
    }();

    // 1. 构造协议包
    SCReportBotInfoPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    qstrncpy(pkt.roomName, roomName.toUtf8().constData(), sizeof(pkt.roomName));
    qstrncpy(pkt.hostName, hostName.toUtf8().constData(), sizeof(pkt.hostName));
    qstrncpy(pkt.userName, userName.toUtf8().constData(), sizeof(pkt.userName));
    qstrncpy(pkt.address, address.toUtf8().constData(), sizeof(pkt.address));
    pkt.port = port;
    pkt.botState = botState;
    pkt.isLocal = isLocal;
    qstrncpy(pkt.serverName, resolvedServerName.toUtf8().constData(), sizeof(pkt.serverName));
    pkt.roomId = roomId;

    // 2. 存入/更新本地底表缓存
    {
        QWriteLocker locker(&m_reportBotInfosLock);
        m_reportBotInfos.insert(userName, pkt);
    }

    LOG_BOT_INFO(QString("📡 [机器信息] 更新机器人信息: %1 -> %2:%3 | 房间: %4 | 房主: %5 | 服务器: %6")
                     .arg(userName, address).arg(port)
                     .arg(roomName.isEmpty() ? "(空)" : roomName, hostName.isEmpty() ? "(空)" : hostName,
                          resolvedServerName.isEmpty() ? "(未配置)" : resolvedServerName));

    // 3. 发给当前所有在线的 TCP 客户端
    for (auto it = m_tcpClients.begin(); it != m_tcpClients.end(); ++it) {
        QTcpSocket *socket = it.value();
        if (socket && socket->state() == QAbstractSocket::ConnectedState) {
            sendTcpPacket(socket, S_C_REPORT_BOT_INFO, &pkt, sizeof(pkt));
        }
    }
}

void NetManager::onNetRequestReportBotInfo(const QString &roomName, const QString &hostName, const QString &userName, const QString &address, const quint16 port, const BotState botState, const bool isLocal, quint32 roomId)
{
    // sendReportBotInfo(roomName, hostName, userName, address, port, botState, isLocal);
    sendReportBotInfo(roomName, hostName, userName, address, port, botState, isLocal, resolveReportServerName(), roomId);
}

void NetManager::sendAllReportBotInfos(const QString &clientId)
{
    if (!m_tcpClients.contains(clientId)) return;
    QTcpSocket *socket = m_tcpClients.value(clientId);
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) return;

    QReadLocker locker(&m_reportBotInfosLock);
    if (m_reportBotInfos.isEmpty()) return;

    int total = m_reportBotInfos.size();
    LOG_BOT_INFO(QString("📦 [机器信息] 正在为新上线终端 [%1] 补发当前已就绪的 %2 个机器人...")
                     .arg(clientId).arg(total));

    int index = 0;
    for (const auto &pkt : qAsConst(m_reportBotInfos)) {
        index++;
        bool isLast = (index == total);
        QString branch = isLast ? "│   └─ " : "│   ├─ ";

        // 提取名称、地址与端口
        QString botName = QString::fromUtf8(pkt.userName);
        QString botAddr = QString::fromUtf8(pkt.address);
        quint16 botPort = pkt.port;
        BotState botState = pkt.botState;

        // 执行发送
        bool ok = sendTcpPacket(socket, S_C_REPORT_BOT_INFO, &pkt, sizeof(pkt));
        LOG_BOT_INFO(QString("%1[%2/%3] 🤖 机器人: %4  状态: %5 | 🌐 物理端点: %6:%7 | 发送结果: %8")
                         .arg(branch)
                         .arg(index)
                         .arg(total)
                         .arg(botName, -16)
                         .arg(Bot::botStateToString(botState), botAddr)
                         .arg(botPort)
                         .arg(ok ? "✅ 成功" : "❌ 失败"));
    }
}

bool NetManager::sendRetryCommand(QTcpSocket *socket)
{
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) return false;

    SCCommandPacket pkt;
    memset(&pkt, 0, sizeof(pkt));

    // 指令: RETRY_HOST
    const char *cmd = "RETRY_HOST";
    strncpy(pkt.command, cmd, sizeof(pkt.command) - 1);

    // 参数: 提示信息 (可选)
    const char *msg = "Need Auth";
    strncpy(pkt.text, msg, sizeof(pkt.text) - 1);

    // 发送 S_C_COMMAND
    return sendTcpPacket(socket, S_C_COMMAND, &pkt, sizeof(pkt));
}

bool NetManager::sendStartWar3(const QString &clientId, quint8 status, quint8 errorCode, quint8 current, quint8 required, const QByteArray &playerList)
{
    LOG_CMD_START(QString("[TCP 发送] -> Client: %1 | Status: %2 | Error: %3 | Players: %4/%5")
                      .arg(clientId).arg(status).arg(errorCode).arg(current).arg(required));

    // 1. 构造正确的业务数据包
    SCStartWar3Packet pkt;
    pkt.status = status;
    pkt.errorCode = errorCode;
    pkt.current = current;
    pkt.required = required;

    QByteArray fullPayload;
    fullPayload.append(reinterpret_cast<const char*>(&pkt), sizeof(pkt));
    fullPayload.append(playerList);

    // 2. 逻辑分支 A: 优先尝试 TCP 发送
    if (m_tcpClients.contains(clientId)) {
        QTcpSocket *socket = m_tcpClients[clientId];
        if (socket && socket->state() == QAbstractSocket::ConnectedState) {
            bool ok = sendTcpPacket(socket, S_C_START_WAR3, fullPayload.constData(), fullPayload.size());
            if (ok) {
                LOG_CMD_START(QString("✅ [TCP 发送] 客户端: %1 | 状态: %2 | 人数: %3/%4")
                                  .arg(clientId).arg(status).arg(current).arg(required));
                return true;
            }
        }
    }

    // 3. 逻辑分支 B: UDP 发送 (回退方案)
    QReadLocker locker(&m_registerInfosLock);
    if (m_registerInfos.contains(clientId)) {
        const RegisterInfo &info = m_registerInfos[clientId];
        QHostAddress targetAddr(info.publicIp);
        quint16 targetPort = static_cast<quint16>(info.publicPort);
        locker.unlock();

        sendUdpPacket(targetAddr, targetPort, S_C_START_WAR3, fullPayload.constData(), fullPayload.size());

        LOG_CMD_START(QString("✅ [UDP 回复] 客户端: %1:%2 | 状态: %3 | 人数: %4/%5")
                          .arg(targetAddr.toString()).arg(targetPort).arg(status).arg(current).arg(required));
        return true;
    }

    LOG_ERROR(QString("❌ [发送失败] 找不到目标用户: %1").arg(clientId));
    return false;
}

bool NetManager::onNetSendStartWar3(const QString &clientId, const quint8 status, const quint8 errorCode, const quint8 current, const quint8 required, const QByteArray &playerList)
{
    return sendStartWar3(clientId, status, errorCode, current, required, playerList);
}

bool NetManager::sendMessageToClient(const QString &clientId, const PacketType type, const quint8 code, const quint64 data, const QString &tag, const bool isUdp, quint32 roomId)
{
    // 1. 构造协议包
    SCMessagePacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.type = static_cast<quint8>(type);
    pkt.code = code;
    pkt.data = data;
    pkt.roomId = roomId;

    if (!tag.isEmpty()) {
        QByteArray ba = tag.toUtf8();
        strncpy(pkt.tag, ba.constData(), sizeof(pkt.tag) - 1);
    }

    QString codeStr;
    if (type == S_C_ERROR) {
        codeStr = errorCodeToString(code);
    } else if (type == S_C_MESSAGE) {
        codeStr = messageCodeToString(code);
    } else {
        codeStr = QString("%1").arg(code);
    }

    // 2. 逻辑分支 A: 优先尝试 TCP 发送
    if (!isUdp) {
        if (m_tcpClients.contains(clientId)) {
            QTcpSocket *socket = m_tcpClients[clientId];
            if (socket && socket->state() == QAbstractSocket::ConnectedState) {
                bool ok = sendTcpPacket(socket, type, &pkt, sizeof(pkt));
                if (ok) {
                    LOG_NET_DATA(QString("🚫 [TCP 发送] -> %1 | Type: %2 | Code: %3 | Data: %4 | Tag: %5")
                                 .arg(clientId, packetTypeToString(type), codeStr).arg(data).arg(tag));
                    return true;
                }
            }
        }
    }

    // 3. 逻辑分支 B: UDP 发送 (回退方案)
    QReadLocker locker(&m_registerInfosLock);
    if (m_registerInfos.contains(clientId)) {
        const RegisterInfo &info = m_registerInfos[clientId];
        QHostAddress targetAddr(info.publicIp);
        quint16 targetPort = static_cast<quint16>(info.publicPort);
        locker.unlock();

        sendUdpPacket(targetAddr, targetPort, type, &pkt, sizeof(pkt));

        LOG_NET_DATA(QString("🚫 [UDP 发送] -> %1 | Type: %2 | Code: %3 | Data: %4 | Tag: %5")
                     .arg(clientId, packetTypeToString(type), codeStr).arg(data).arg(tag));
        return true;
    }

    LOG_ERROR(QString("❌ [发送失败] 找不到目标用户: %1").arg(clientId));
    return false;
}

bool NetManager::onNetSendMessageToClient(const QString &clientId, const PacketType type, const quint8 code, const quint64 data, const QString &flag, const bool isUdp, quint32 roomId)
{
    return sendMessageToClient(clientId, type, code, data, flag, isUdp, roomId);
}

bool NetManager::sendToClient(const QString &clientId, const QByteArray &data)
{
    if (!m_tcpClients.contains(clientId)) {
        LOG_WARNING(QString("❌ 发送 TCP 失败: 找不到在线的 clientId %1").arg(clientId));
        return false;
    }

    QTcpSocket *socket = m_tcpClients[clientId];
    if (socket->state() != QAbstractSocket::ConnectedState) {
        m_tcpClients.remove(clientId); // 清理死链接
        return false;
    }

    qint64 written = socket->write(data);
    socket->flush();

    LOG_NET_DATA(QString("🚀 TCP 发送 %1 字节 -> %2").arg(written).arg(clientId));
    return true;
}

void NetManager::sendRoomPong(const QHostAddress &targetAddr, quint16 targetPort, quint64 probeId, quint8 current, quint8 max,
                              const QString &hostName, const QString &clientId)
{
    SCRoomPongPacket responsePacket;
    memset(&responsePacket, 0, sizeof(responsePacket));

    // 赋值核心字段
    responsePacket.probeId = probeId;
    responsePacket.currentPlayers = current;
    responsePacket.maxPlayers     = max;

    // 填充房主名
    QByteArray nameBytes = hostName.toUtf8();
    memcpy(responsePacket.targetHostName, nameBytes.constData(), qMin(nameBytes.size(), 31));

    // 填充 ClientId
    QByteArray idBytes = clientId.toUtf8();
    memcpy(responsePacket.targetClientId, idBytes.constData(), qMin(idBytes.size(), 63));

    LOG_ROOM_INFO("📤 [UDP] 下发房间信息响应包");
    LOG_ROOM_INFO(QString("│   ├─ 📍 目标: %1:%2").arg(targetAddr.toString()).arg(targetPort));
    LOG_ROOM_INFO(QString("│   ├─ 👤 房主: %1").arg(hostName.isEmpty() ? "N/A" : hostName));
    LOG_ROOM_INFO(QString("│   ├─ 🆔 ClientId: %1").arg(clientId.isEmpty() ? "N/A" : clientId));
    LOG_ROOM_INFO(QString("│   ├─ 🆔 探测 ID: %1").arg(probeId, 0, 16));
    LOG_ROOM_INFO(QString("│   ├─ 👥 当前人数:   %1").arg(current));
    LOG_ROOM_INFO(QString("│   └─ 📏 最大人数:   %1").arg(max));

    sendUdpPacket(targetAddr, targetPort, S_C_ROOM_PONG, &responsePacket, sizeof(responsePacket));
}

bool NetManager::sendGamePings(const QString &clientId, const QVariantMap &pings)
{
    QPointer<QTcpSocket> socket = m_tcpClients.value(clientId);

    if (socket.isNull()) {
        LOG_WARNING(QString("   ⚠ [Ping下发中止] 客户端 %1 已断开").arg(clientId));
        m_tcpClients.remove(clientId);
        return false;
    }

    QJsonDocument doc = QJsonDocument::fromVariant(pings);
    QByteArray payload = doc.toJson(QJsonDocument::Compact);
    if (payload.isEmpty()) payload = "{}";

    if (socket->state() == QAbstractSocket::ConnectedState) {
        return sendTcpPacket(socket.data(), S_C_GAME_PING_LIST, payload.data(), payload.size());
    }

    return false;
}

void NetManager::sendRoomReadyStates(const QSet<QString> &clientIds, const QVariantMap &readyStates)
{
    QJsonDocument doc = QJsonDocument::fromVariant(readyStates);
    QByteArray payload = doc.toJson(QJsonDocument::Compact);
    if (payload.isEmpty()) payload = "{}";

    int successCount = 0;
    int totalCount = clientIds.size();

    LOG_NET_DATA(QString("🌐 [NetManager] 开始执行状态定向广播 | 目标总数: %1").arg(totalCount));

    for (const QString &clientId : clientIds) {
        QPointer<QTcpSocket> socket = m_tcpClients.value(clientId);

        // 1. 检查 Socket 是否存在于字典中或是否已被销毁
        if (socket.isNull()) {
            LOG_WARNING(QString("│   ├─ ❌ [失败] 目标: %1 -> 找不到 Socket (连接已销毁或 ClientId 无效)").arg(clientId));
            continue;
        }

        // 2. 检查 Socket 的物理连接状态
        if (socket->state() != QAbstractSocket::ConnectedState) {
            LOG_WARNING(QString("│   ├─ ❌ [失败] 目标: %1 -> Socket 状态异常 (当前状态值: %2)").arg(clientId).arg(socket->state()));
            continue;
        }

        // 3. 检查自定义属性类型
        int connType = socket->property("ConnType").toInt();
        if (connType != Tcp_Custom) {
            LOG_WARNING(QString("│   ├─ ❌ [失败] 目标: %1 -> ConnType 属性不符 (当前值: %2)").arg(clientId).arg(connType));
            continue;
        }

        // 4. 执行底层发送
        if (sendTcpPacket(socket.data(), S_C_READY_LIST, payload.data(), payload.size())) {
            LOG_NET_DATA(QString("│   ✅ [成功] 目标: %1").arg(clientId));
            successCount++;
        } else {
            LOG_WARNING(QString("│   ├─ ❌ [失败] 目标: %1 -> sendTcpPacket 写入失败").arg(clientId));
        }
    }

    // 总结报告
    if (successCount == totalCount) {
        LOG_NET_DATA(QString("📢 [定向广播总结] 完美送达: %1/%2").arg(successCount).arg(totalCount));
    } else {
        LOG_WARNING(QString("📢 [定向广播总结] 部分或全部失败: 成功 %1 个 / 总计 %2 个").arg(successCount).arg(totalCount));
    }
}

void NetManager::sendUploadResult(QTcpSocket* socket, const QString& crc, const QString& fileName, bool success, UploadErrorCode reason)
{
    if (!socket || !m_udpSocket) return;

    QString senderIp = cleanAddress(socket->peerAddress().toString());
    QHostAddress targetAddr;
    quint64 targetPort = 0;
    bool found = false;
    quint32 fallbackSessionId = socket->property("SessionId").toUInt(); // 获取 SessionID

    QReadLocker locker(&m_registerInfosLock);

    // 策略 1: 优先尝试通过 IP 匹配
    for (const auto &info : qAsConst(m_registerInfos)) {
        // 如果 SessionID 存在，优先匹配 SessionID (最准确)
        if (fallbackSessionId != 0 && info.sessionId == fallbackSessionId) {
            targetAddr = QHostAddress(info.publicIp);
            targetPort = info.publicPort;
            found = true;
            // 如果 IP 变了，顺便打印个日志
            if (info.publicIp != senderIp) {
                LOG_NET_DATA(QString("🔄 [TCP/UDP关联] IP不一致 (TCP:%1 vs UDP:%2)，使用 SessionID:%3 修正")
                             .arg(senderIp, info.publicIp).arg(fallbackSessionId));
            }
            break;
        }

        // 如果没有 SessionID，才尝试 IP 匹配
        if (fallbackSessionId == 0 && info.publicIp == senderIp) {
            targetAddr = QHostAddress(info.publicIp);
            targetPort = info.publicPort;
            found = true;
            break;
        }
    }

    // 策略 2: 如果遍历完还没找到
    if (!found && fallbackSessionId != 0) {
        // 尝试通过索引直接查找
        if (m_sessionIndex.contains(fallbackSessionId)) {
            QString clientId = m_sessionIndex.value(fallbackSessionId);
            if (m_registerInfos.contains(clientId)) {
                const RegisterInfo &info = m_registerInfos[clientId];
                targetAddr = QHostAddress(info.publicIp);
                targetPort = info.publicPort;
                found = true;
                LOG_NET_DATA(QString("✅ 通过索引找回用户: %1 (Session: %2)").arg(clientId).arg(fallbackSessionId));
            }
        }
    }

    locker.unlock(); // 尽早解锁

    if (!found) {
        LOG_WARNING(QString("⚠ 上传结束，无法找到 UDP 用户 (IP: %1, SessionID: %2)")
                        .arg(senderIp)
                        .arg(fallbackSessionId));
        return;
    }

    SCUploadResultPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    strncpy(pkt.crcHex, crc.toUtf8().constData(), sizeof(pkt.crcHex) - 1);
    strncpy(pkt.fileName, fileName.toUtf8().constData(), sizeof(pkt.fileName) - 1);
    pkt.status = success ? 1 : 0;
    pkt.reason = static_cast<quint8>(reason);

    sendUdpPacket(targetAddr, targetPort, S_C_UPLOADRESULT, &pkt, sizeof(pkt));

    LOG_NET_DATA(QString("📤 发送上传回执 -> %1:%2 (Session: %5) | 文件: %3 | 结果: %4")
                 .arg(targetAddr.toString()).arg(targetPort)
                 .arg(fileName, success ? "成功" : "失败")
                 .arg(fallbackSessionId));
}

// ==================== 玩家管理 ====================

bool NetManager::getPlayerInfoByClientId(const QString &clientId, PlayerInfo &playerInfo) const
{
    if (clientId.isEmpty()) return false;

    QReadLocker locker(&m_playerInfosLock);
    auto it = m_playerInfos.find(clientId);
    if (it != m_playerInfos.end()) {
        playerInfo = it.value();
        return true;
    }
    return false;
}

bool NetManager::getPlayerInfoByUserName(const QString &userName, PlayerInfo &playerInfo) const
{
    if (userName.isEmpty()) return false;

    QString lowerName = userName.trimmed().toLower();
    QReadLocker locker(&m_playerInfosLock);

    // 优先从索引中快速命中
    QString clientId = m_userNameToClientId.value(lowerName);
    if (!clientId.isEmpty() && m_playerInfos.contains(clientId)) {
        playerInfo = m_playerInfos.value(clientId);
        return true;
    }

    // 索引未命中时作为兜底
    for (auto it = m_playerInfos.constBegin(); it != m_playerInfos.constEnd(); ++it) {
        if (it.value().userName.compare(userName, Qt::CaseInsensitive) == 0) {
            playerInfo = it.value();
            return true;
        }
    }
    return false;
}

PlayerState NetManager::getPlayerState(const QString &clientId) const
{
    QReadLocker locker(&m_playerInfosLock);
    return m_playerInfos.value(clientId).state;
}

bool NetManager::setPlayerState(const QString &clientId, PlayerState playerState,
                                const QString &roomName, const QString &hostName)
{
    QString userName;
    QString effectiveRoom;
    QString effectiveHost;
    PlayerState oldState = PlayerState::Offline;

    {
        QWriteLocker locker(&m_playerInfosLock);
        auto it = m_playerInfos.find(clientId);
        if (it == m_playerInfos.end()) {
            return false;
        }

        PlayerInfo &info = it.value();
        oldState = info.state;
        info.state = playerState;

        if (!roomName.isEmpty())
            info.currentRoomName = roomName;
        if (!hostName.isEmpty())
            info.currentHostName = hostName;

        if (playerState == PlayerState::Lobby || playerState == PlayerState::Offline) {
            info.currentRoomName.clear();
            info.currentHostName.clear();
        }

        userName = info.userName;
        effectiveRoom = info.currentRoomName;
        effectiveHost = info.currentHostName;

        LOG_PLAYER_STATE(QString("🔄 [玩家状态] %1 -> %2 | 玩家: %3 | 房间: %4 | 客户端: %5")
                             .arg(playerStateToString(oldState), playerStateToString(playerState),
                                  info.userName, effectiveRoom.isEmpty() ? "无" : effectiveRoom, clientId));
    }

    Q_UNUSED(oldState);
    syncPresenceToDb(userName, playerState, effectiveRoom, effectiveHost);
    return true;
}

bool NetManager::lockPlayerCreating(const QString &clientId, quint64 cooldownMs, quint64 timeoutMs)
{
    QWriteLocker locker(&m_playerInfosLock);
    auto it = m_playerInfos.find(clientId);
    if (it == m_playerInfos.end()) {
        LOG_PLAYER_STATE(QString("❌ [建房拦截] 未找到玩家客户端: %1 的注册信息").arg(clientId));
        return false;
    }

    PlayerInfo &info = it.value();
    quint64 now = QDateTime::currentMSecsSinceEpoch();

    // 1. 操作冷却检查
    if (now - info.lastHostRequestTime < cooldownMs) {
        LOG_PLAYER_STATE(QString("🛡 [建房拦截] 玩家: %1 | 客户端: %2 | 距上次请求: %3 ms | 阈值: %4 ms")
                             .arg(info.userName, clientId)
                             .arg(now - info.lastHostRequestTime)
                             .arg(cooldownMs));
        return false;
    }

    // 2. 状态检查：如果当前处于 InRoom / InGame，但实际已无房间，应允许自愈
    if (info.state == PlayerState::InRoom || info.state == PlayerState::InGame) {
        LOG_PLAYER_STATE(QString("🛡 [建房拦截] 玩家: %1 | 客户端: %2 | 当前状态锁定为 %3 | 所在房间: %4 | 决策: 拒绝重复创建")
                             .arg(info.userName, clientId,
                                  playerStateToString(info.state),
                                  info.currentRoomName.isEmpty() ? "未知" : info.currentRoomName));
        return false;
    }

    // 3. 互斥防重：如果当前标记为 CreatingRoom
    if (info.state == PlayerState::CreatingRoom) {
        if (now - info.lastHostRequestTime > timeoutMs) {
            LOG_PLAYER_STATE(QString("⚠ [建房超时] 玩家: %1 | 客户端: %2 | 决策: 建房状态停留在 CreatingRoom 超时 (%3 ms)，强制解锁重试")
                                 .arg(info.userName, clientId)
                                 .arg(now - info.lastHostRequestTime));
        } else {
            LOG_PLAYER_STATE(QString("🛡 [并发拦截] 玩家: %1 | 客户端: %2 | 决策: 上一个房间正在创建中，拦截并发请求")
                                 .arg(info.userName, clientId));
            return false;
        }
    }

    // 4. 成功上锁
    PlayerState oldState = info.state;
    info.state = PlayerState::CreatingRoom;
    info.lastHostRequestTime = now;
    const QString userName = info.userName;
    const QString roomName = info.currentRoomName;
    const QString hostName = info.currentHostName;

    LOG_PLAYER_STATE(QString("🔒 [建房上锁] 玩家: %1 | 客户端: %2 | %3 -> CreatingRoom (建房中)")
                         .arg(info.userName, clientId, playerStateToString(oldState)));
    locker.unlock();
    syncPresenceToDb(userName, PlayerState::CreatingRoom, roomName, hostName);
    return true;
}

void NetManager::unlockPlayerCreating(const QString &clientId, PlayerState nextState)
{
    QString userName;
    QString roomName;
    QString hostName;
    bool found = false;

    {
        QWriteLocker locker(&m_playerInfosLock);
        if (m_playerInfos.contains(clientId)) {
            PlayerInfo &info = m_playerInfos[clientId];
            PlayerState oldState = info.state;
            info.state = nextState;
            if (nextState == PlayerState::Lobby || nextState == PlayerState::Offline) {
                info.currentRoomName.clear();
                info.currentHostName.clear();
            }
            userName = info.userName;
            roomName = info.currentRoomName;
            hostName = info.currentHostName;
            found = true;
            LOG_PLAYER_STATE(QString("🔓 [建房解锁] 玩家: %1 | 客户端: %2 | %3 -> %4")
                                 .arg(info.userName, clientId,
                                      playerStateToString(oldState),
                                      playerStateToString(nextState)));
        } else {
            LOG_PLAYER_STATE(QString("⚠ [建房解锁] 未在玩家信息中找到客户端: %1").arg(clientId));
        }
    }

    if (found)
        syncPresenceToDb(userName, nextState, roomName, hostName);
}

// ==================== 定时任务 ====================

void NetManager::onCleanupTimeout()
{
    cleanupExpiredClients();
    DbManager::instance().checkConnection();

    int udpSessions = m_sessionIndex.size();
    int tcpLinks = m_tcpClients.size();

    LOG_APP_RUN(QString("📊 [服务端运行简报] %1").arg(QDateTime::currentDateTime().toString("HH:mm:ss")));
    LOG_APP_RUN(QString("│   ├─ 活跃会话 (UDP): %1").arg(udpSessions));
    LOG_APP_RUN(QString("│   ├─ 控制链路 (TCP): %1").arg(tcpLinks));
    LOG_APP_RUN(QString("│   ├─ 待处理上传: %1").arg(m_pendingUploadTokens.size()));
    LOG_APP_RUN(QString("│   └─ 数据库状态: %1").arg(DbManager::instance().isOpen() ? "✅ 正常" : "❌ 断开"));
}

void NetManager::onBroadcastTimeout()
{
    // 基础检查
    if (!m_enableBroadcast || !m_udpSocket || !m_settings) return;

    // 1. 从配置文件动态读取 display_name
    QString displayName = m_settings->value("bots/display_name", "CC.Dota.XXX").toString();

    // 2. 构造二进制 Payload
    SCServerInfo payload;
    memset(&payload, 0, sizeof(payload));

    // 设置监听端口
    payload.listenPort = static_cast<quint16>(m_controlPort);

    // 设置显示名称
    QByteArray byteArray = displayName.toUtf8();
    strncpy(payload.displayName, byteArray.constData(), sizeof(payload.displayName) - 1);

    // 3. 使用统一的加密和 CRC 流程发送 UDP 广播包
    sendUdpPacket(QHostAddress::Broadcast, m_broadcastPort,
                  S_C_SERVERINFO,
                  &payload, sizeof(payload), 0);

    LOG_DEBUG(QString("📡 [局域网广播] 名称: %1 | 端口: %2")
                  .arg(displayName).arg(m_controlPort));
}

void NetManager::updateMostFrequentCrc()
{
    m_crcCounts.clear();

    {
        QReadLocker locker(&m_registerInfosLock);
        for (const RegisterInfo &peer : qAsConst(m_registerInfos)) {
            if (!peer.crcToken.isEmpty()) {
                m_crcCounts[peer.crcToken]++;
            }
        }
    }

    QString maxCrcToken;
    int maxCount = 0;

    QHashIterator<QString, int> i(m_crcCounts);
    while (i.hasNext()) {
        i.next();
        if (i.value() > maxCount) {
            maxCount = i.value();
            maxCrcToken = i.key();
        }
    }

    if (!maxCrcToken.isEmpty()) {
        QString path = m_crcRootPath + "/" + maxCrcToken;
        QDir dir(path);

        if (dir.exists()) {
            War3Map::setPriorityCrcDirectory(path);
            LOG_NET_DATA(QString("🔥 更新热门地图 CRC: %1").arg(maxCrcToken));
        } else {
            War3Map::setPriorityCrcDirectory("");
        }
    }
}

// ==================== 清理函数 ====================

void NetManager::cleanupResources()
{
    // 处理定时器
    if (m_cleanupTimer) m_cleanupTimer->deleteLater();
    if (m_broadcastTimer) m_broadcastTimer->deleteLater();

    {
        QWriteLocker pLocker(&m_playerInfosLock);
        m_playerInfos.clear();
        m_userNameToClientId.clear();
    }

    // 清理 TCP 客户端映射表
    for (auto it = m_tcpClients.begin(); it != m_tcpClients.end(); ++it) {
        QTcpSocket* socket = it.value();
        if (socket) {
            socket->disconnect(this);
            // 跨线程安全断开
            QMetaObject::invokeMethod(socket, "disconnectFromHost", Qt::QueuedConnection);
            socket->deleteLater();
        }
    }

    m_tcpClients.clear();

    // 处理服务端 Socket
    if (m_udpSocket) {
        m_udpSocket->close();
        m_udpSocket->deleteLater();
    }

    if (m_tcpServer) {
        m_tcpServer->close();
        m_tcpServer->deleteLater();
    }

    m_cleanupTimer = nullptr;
    m_broadcastTimer = nullptr;
    m_udpSocket = nullptr;
    m_tcpServer = nullptr;
}

void NetManager::cleanupExpiredClients()
{
    quint64 now = QDateTime::currentMSecsSinceEpoch();

    struct ExpiredClient {
        QString clientId;
        QString userName;
        quint64 silenceDuration;
    };
    QList<ExpiredClient> expiredList;

    // --- 步骤 1: 加读锁快速扫描超时的客户端，提取后立即解锁 ---
    {
        QReadLocker locker(&m_registerInfosLock);
        for (auto it = m_registerInfos.begin(); it != m_registerInfos.end(); ++it) {
            quint64 silence = now - it.value().lastSeen;
            if (silence > m_peerTimeout) {
                expiredList.append({it.key(), it.value().userName, silence});
            }
        }
    }

    if (expiredList.isEmpty()) {
        return;
    }

    // --- 步骤 2: 锁外逐个调用销毁，并安全发射信号 ---
    LOG_NET_AUTH("🗑 [会话超时清理任务]");
    LOG_NET_AUTH(QString("│   ├─ ⏱ 超时阈值: %1 ms").arg(m_peerTimeout));
    LOG_NET_AUTH(QString("│   ├─ 📉 清理数量: %1 人").arg(expiredList.size()));

    for (int i = 0; i < expiredList.size(); ++i) {
        const auto &client = expiredList.at(i);
        bool isLast = (i == expiredList.size() - 1);
        QString prefix = isLast ? "│   └─ " : "│   ├─ ";

        LOG_NET_AUTH(QString("%1🚫 移除: %2 (ClientId: %3...) | 已沉默: %4s")
                         .arg(prefix, client.userName, client.clientId)
                         .arg(client.silenceDuration / 1000.0, 0, 'f', 1));

        removeClientInternal(client.clientId);
        emit clientExpired(client.clientId);
    }
}

void NetManager::removeClientInternal(const QString &clientId)
{
    QString uName;
    quint32 sid = 0;
    QString ip;

    // --- 1. 在函数内部安全加写锁，提取并移除 RegisterInfo 与 Session ---
    {
        QWriteLocker locker(&m_registerInfosLock);
        if (!m_registerInfos.contains(clientId)) {
            return;
        }

        const RegisterInfo &info = m_registerInfos[clientId];
        uName = info.userName;
        sid   = info.sessionId;
        ip    = info.publicIp;

        m_sessionIndex.remove(sid);
        m_registerInfos.remove(clientId);
    }

    LOG_NET_AUTH(QString("┌── [身份注销] 正在清理玩家会话: %1").arg(uName));
    LOG_NET_AUTH(QString("│   ├─ 软件标识(CID): %1").arg(clientId));
    LOG_NET_AUTH(QString("│   ├─ 会话标识(SID): %1").arg(sid));
    LOG_NET_AUTH(QString("│   └─ 物理来源: %1").arg(ip));

    // --- 2. 看门狗状态同步 ---
    m_watchdog.markSessionInactive(QHostAddress(ip), sid);

    // --- 3. 物理链路强制回收 ---
    if (m_tcpClients.contains(clientId)) {
        QTcpSocket *socket = m_tcpClients.take(clientId);
        if (socket) {
            LOG_NET_AUTH(QString("│   ├─ 🔌 检测到活跃 TCP 链路，正在执行强制物理切断..."));
            socket->disconnect(this);
            if (socket->state() == QAbstractSocket::ConnectedState) {
                socket->abort();
            }
            socket->deleteLater();
            LOG_NET_AUTH(QString("│   └─ ✅ 物理链路已标记释放"));
        }
    } else {
        LOG_NET_AUTH(QString("│   ├─ ℹ 该会话仅存在 UDP 记录，无需清理 TCP"));
    }

    // --- 4. 同步删除 PlayerInfo ---
    {
        QWriteLocker pLocker(&m_playerInfosLock);
        m_playerInfos.remove(clientId);
        m_userNameToClientId.remove(uName.toLower());
    }

    LOG_NET_AUTH(QString("└── ✅ 用户 %1 的所有内存凭证与物理连接已彻底销毁").arg(uName));
}

// ==================== 工具函数 ====================

QList<RegisterInfo> NetManager::getOnlinePlayers() const
{
    QReadLocker locker(&m_registerInfosLock);
    return m_registerInfos.values();
}

/*
quint32 NetManager::broadcastGamePings(const QVariantMap &pings)
{
    if (m_tcpClients.isEmpty()) {
        return 0;
    }

    QJsonDocument doc = QJsonDocument::fromVariant(pings);
    QByteArray payload = doc.toJson(QJsonDocument::Compact);
    if (payload.isEmpty()) payload = "{}";

    int sentCount = 0;
    auto it = m_tcpClients.begin();
    while (it != m_tcpClients.end()) {
        QPointer<QTcpSocket> socket = it.value();
        if (socket && socket->state() == QAbstractSocket::ConnectedState) {
            if (sendTcpPacket(socket.data(), S_C_GAME_PING_LIST, payload.data(), payload.size())) {
                ++sentCount;
            }
            ++it;
        } else {
            it = m_tcpClients.erase(it);
        }
    }
    return sentCount;
}
*/

void NetManager::kickUserIfOnline(const QString &userName)
{
    QString targetClientId;
    quint32 sid = 0;

    // 1. 锁内仅查找并移除内存记录
    {
        QWriteLocker locker(&m_registerInfosLock);
        for (auto it = m_registerInfos.begin(); it != m_registerInfos.end(); ++it) {
            if (it.value().userName == userName) {
                targetClientId = it.key();
                sid = it.value().sessionId;
                m_sessionIndex.remove(sid);
                m_registerInfos.erase(it);
                break;
            }
        }
    }

    if (targetClientId.isEmpty()) return;

    // 2. 锁外安全发送错误通知
    sendMessageToClient(targetClientId, S_C_ERROR, ERR_PERMISSION_DENIED, 0, "kickUserIfOnline", true);

    // 3. 移除业务玩家信息
    {
        QWriteLocker pLocker(&m_playerInfosLock);
        m_playerInfos.remove(targetClientId);
        m_userNameToClientId.remove(userName.toLower());
    }

    // 4. 断开物理 TCP 链路
    if (m_tcpClients.contains(targetClientId)) {
        QTcpSocket *socket = m_tcpClients.take(targetClientId);
        if (socket) {
            socket->disconnect(this);
            if (socket->state() == QAbstractSocket::ConnectedState) {
                socket->abort();
            }
            socket->deleteLater();
        }
    }

    LOG_NET_DATA("👞 已将在线的被封禁用户踢下线: " + userName);
}

QString NetManager::getHwidByUsername(const QString &userName)
{
    {
        QReadLocker locker(&m_registerInfosLock);
        for (const auto &info : qAsConst(m_registerInfos)) {
            if (info.userName == userName) {
                LOG_NET_DATA(QString("🔍 [在线匹配] 找到用户 %1 的 HWID: %2").arg(userName, info.hardwareId));
                return info.hardwareId;
            }
        }
    }

    QString hwid = DbManager::instance().getHwidFromHistory(userName);

    if (!hwid.isEmpty()) {
        LOG_NET_DATA(QString("🔍 [数据库匹配] 找到离线用户 %1 的历史 HWID: %2").arg(userName, hwid));
    } else {
        LOG_WARNING(QString("❌ [匹配失败] 找不到用户 %1 的任何记录").arg(userName));
    }

    return hwid;
}

bool NetManager::isValidFileName(const QString &name)
{
    QString safe = QFileInfo(name).fileName();
    return (safe.compare("common.j", Qt::CaseInsensitive) == 0 ||
            safe.compare("blizzard.j", Qt::CaseInsensitive) == 0 ||
            safe.compare("war3map.j", Qt::CaseInsensitive) == 0);
}

QString NetManager::cleanAddress(const QHostAddress &address) {
    QString ip = address.toString();
    return ip.startsWith("::ffff:") ? ip.mid(7) : ip;
}

QString NetManager::cleanAddress(const QString &address) {
    return address.startsWith("::ffff:") ? address.mid(7) : address;
}

QByteArray NetManager::getAppSecret() const { return "CC_War3_@#_Platform_2026_SecureKey"; }

bool NetManager::isRunning() const { return m_isRunning; }

void NetManager::dumpRegisterInfo(const QString &clientId)
{
    QReadLocker locker(&m_registerInfosLock);

    if (!clientId.isEmpty() && !m_registerInfos.contains(clientId)) {
        LOG_WARNING(QString("🔍 [审计失败] 无法导出信息：内存中找不到 ClientId 为 %1 的记录").arg(clientId));
        return;
    }

    const RegisterInfo &info = m_registerInfos[clientId];

    auto timeToStr = [](quint64 msecs) {
        return QDateTime::fromMSecsSinceEpoch(msecs).toString("yyyy-MM-dd HH:mm:ss.zzz");
    };

    qint64 now = QDateTime::currentMSecsSinceEpoch();
    double secondsSinceLastSeen = (now - info.lastSeen) / 1000.0;
    double totalOnlineMinutes = (now - info.firstSeen) / 60000.0;

    LOG_NET_AUTH(QString("┌── 📑 [会话详情审计] 用户: %1").arg(info.userName));
    LOG_NET_AUTH(QString("│   ├─ 🆔 身份标识"));
    LOG_NET_AUTH(QString("│   │   ├─ 会话 (SID): %1").arg(info.sessionId));
    LOG_NET_AUTH(QString("│   │   ├─ 软件 (CID): %1").arg(info.clientId));
    LOG_NET_AUTH(QString("│   │   └─ 硬件 (HWID): %1").arg(info.hardwareId));

    LOG_NET_AUTH(QString("│   ├─ 🌐 网络环境"));
    LOG_NET_AUTH(QString("│   │   ├─ 本地端点: %1:%2").arg(info.localIp).arg(info.localPort));
    LOG_NET_AUTH(QString("│   │   ├─ 公网端点: %1:%2").arg(info.publicIp).arg(info.publicPort));
    LOG_NET_AUTH(QString("│   │   ├─ NAT 类型: %1").arg(natTypeToString(static_cast<NATType>(info.natType))));
    LOG_NET_AUTH(QString("│   │   └─ 地图 CRC: %1").arg(info.crcToken.isEmpty() ? "尚未校验" : info.crcToken));

    LOG_NET_AUTH(QString("│   ├─ 📈 活跃状态"));
    LOG_NET_AUTH(QString("│   │   ├─ 注册状态: %1").arg(info.isRegistered ? "✅ 已完成" : "❌ 未就绪"));
    LOG_NET_AUTH(QString("│   │   ├─ 最后序列: %1").arg(info.lastSeq));
    LOG_NET_AUTH(QString("│   │   ├─ 首次上线: %1").arg(timeToStr(info.firstSeen)));
    LOG_NET_AUTH(QString("│   │   ├─ 最后活动: %1").arg(timeToStr(info.lastSeen)));
    LOG_NET_AUTH(QStringLiteral("│   │   └─ 统计: 已在线 %1 分钟 | 距离最后心跳 %2 秒").arg(totalOnlineMinutes, 0, 'f', 1).arg(secondsSinceLastSeen, 0, 'f', 2));

    LOG_NET_AUTH(QString("└── 🏁 [审计结束] 目标: %1").arg(info.userName));
}

QString NetManager::natTypeToString(NATType type)
{
    switch (type) {
    case NAT_UNKNOWN:
        return QStringLiteral("未知");
    case NAT_OPEN_INTERNET:
        return QStringLiteral("开放互联网");
    case NAT_FULL_CONE:
        return QStringLiteral("完全锥形NAT");
    case NAT_RESTRICTED_CONE:
        return QStringLiteral("限制锥形NAT");
    case NAT_PORT_RESTRICTED_CONE:
        return QStringLiteral("端口限制锥形NAT");
    case NAT_SYMMETRIC:
        return QStringLiteral("对称型NAT");
    case NAT_SYMMETRIC_UDP_FIREWALL:
        return QStringLiteral("对称型UDP防火墙");
    case NAT_BLOCKED:
        return QStringLiteral("被阻挡");
    case NAT_DOUBLE_NAT:
        return QStringLiteral("双重NAT");
    case NAT_CARRIER_GRADE:
        return QStringLiteral("运营商级NAT");
    case NAT_IP_RESTRICTED:
        return QStringLiteral("IP限制型NAT");
    default:
        return QStringLiteral("未知类型 (%1)").arg(type);
    }
}

QString NetManager::packetTypeToString(PacketType type)
{
    switch (type) {
    case S_C_SERVERINFO:         return "S_C_SERVERINFO";
    case C_S_HEARTBEAT:          return "C_S_HEARTBEAT";
    case C_S_REGISTER:           return "C_S_REGISTER";
    case S_C_REGISTER:           return "S_C_REGISTER";
    case C_S_UNREGISTER:         return "C_S_UNREGISTER";
    case S_C_UNREGISTER:         return "S_C_UNREGISTER";
    case C_S_GAMEDATA:           return "C_S_GAMEDATA";
    case S_C_GAMEDATA:           return "S_C_GAMEDATA";
    case C_S_COMMAND:            return "C_S_COMMAND";
    case S_C_COMMAND:            return "S_C_COMMAND";
    case C_S_CHECKMAPCRC:        return "C_S_CHECKMAPCRC";
    case S_C_CHECKMAPCRC:        return "S_C_CHECKMAPCRC";
    case C_S_PING:               return "C_S_PING";
    case S_C_PONG:               return "S_C_PONG";
    case S_C_ERROR:              return "S_C_ERROR";
    case S_C_MESSAGE:            return "S_C_MESSAGE";
    case S_C_UPLOADRESULT:       return "S_C_UPLOADRESULT";
    case S_C_GAME_PING_LIST:     return "S_C_GAME_PING_LIST";
    case S_C_READY_LIST:         return "S_C_READY_LIST";
    case C_S_PREJOINROOM:        return "C_S_PREJOINROOM";
    case S_C_PREJOINROOM:        return "S_C_PREJOINROOM";
    case C_S_ROOM_PING:          return "C_S_ROOM_PING";
    case S_C_ROOM_PONG:          return "S_C_ROOM_PONG";
    case C_S_START_WAR3:         return "C_S_START_WAR3";
    case S_C_START_WAR3:         return "S_C_START_WAR3";
    case C_S_REPLACE_SLOT:       return "C_S_REPLACE_SLOT";
    case S_C_REPLACE_SLOT:       return "S_C_REPLACE_SLOT";
    case S_C_CUSTOM_UI_MESSAGE:  return "S_C_CUSTOM_UI_MESSAGE";
    case C_S_UPDATE_PROGRESS:    return "C_S_UPDATE_PROGRESS";
    case S_C_UPDATE_PROGRESS:    return "S_C_UPDATE_PROGRESS";
    case S_C_REPORT_BOT_INFO:    return "S_C_REPORT_BOT_INFO";
    case C_S_MATCH_ENQUEUE:      return "C_S_MATCH_ENQUEUE";
    case C_S_MATCH_CANCEL:       return "C_S_MATCH_CANCEL";
    case C_S_MATCH_ACCEPT:       return "C_S_MATCH_ACCEPT";
    case S_C_MATCH_STATUS:       return "S_C_MATCH_STATUS";
    case S_C_MATCH_FOUND:        return "S_C_MATCH_FOUND";
    case S_C_MATCH_ASSIGN:       return "S_C_MATCH_ASSIGN";
    case S_C_MATCH_CANCELLED:    return "S_C_MATCH_CANCELLED";
    default: return QString("UNKNOWN_PACKET_TYPE(0x%1)").arg(static_cast<int>(type), 2, 16, QChar('0')).toUpper();
    }
}

QString NetManager::errorCodeToString(quint8 code)
{
    switch (code) {
    case ERR_OK:                    return "ERR_OK";
    case ERR_UNKNOWN:               return "ERR_UNKNOWN";
    case ERR_PARAM_ERROR:           return "ERR_PARAM_ERROR";
    case ERR_ALREADY_IN_GAME:       return "ERR_ALREADY_IN_GAME";
    case ERR_ALREADY_IN_ROOM:       return "ERR_ALREADY_IN_ROOM";
    case ERR_NOT_IN_ROOM:           return "ERR_NOT_IN_ROOM";
    case ERR_COOLDOWN:              return "ERR_COOLDOWN";
    case ERR_PERMISSION_DENIED:     return "ERR_PERMISSION_DENIED";
    case ERR_MAP_NOT_SUPPORTED:     return "ERR_MAP_NOT_SUPPORTED";
    case ERR_NAME_TOO_LONG:         return "ERR_NAME_TOO_LONG";
    case ERR_GAME_NAME_EXISTS:      return "ERR_GAME_NAME_EXISTS";
    case ERR_NO_BOTS_AVAILABLE:     return "ERR_NO_BOTS_AVAILABLE";
    case ERR_NOT_ENOUGH_PLAYERS:    return "ERR_NOT_ENOUGH_PLAYERS";
    case ERR_WAIT_HOST_TIMEOUT:     return "ERR_WAIT_HOST_TIMEOUT";
    case ERR_CREATE_ERROR:          return "ERR_CREATE_ERROR";
    case ERR_TASK_TIMEOUT:          return "ERR_TASK_TIMEOUT";
    case ERR_CREATE_INTERRUPTED:    return "ERR_CREATE_INTERRUPTED";
    case ERR_TASK_INTERRUPTED:      return "ERR_TASK_INTERRUPTED";
    case ERR_GAME_NOT_FOUND:        return "ERR_GAME_NOT_FOUND";
    case ERR_GAME_FULL:             return "ERR_GAME_FULL";
    case ERR_GAME_STARTED:          return "ERR_GAME_STARTED";
    case ERR_DUPLICATE_NAME:        return "ERR_DUPLICATE_NAME";
    case ERR_BANNED_USER:           return "ERR_BANNED_USER";
    case ERR_PLAYERS_NOT_READY:     return "ERR_PLAYERS_NOT_READY";
    case ERR_HOST_DATA_NOT_FOUND:   return "ERR_HOST_DATA_NOT_FOUND";
    case ERR_BOT_NOT_ACTIVE:        return "ERR_BOT_NOT_ACTIVE";
    case ERR_BOT_STATE_NOT_RIGHT:   return "ERR_BOT_STATE_NOT_RIGHT";
    case ERR_VERSION_SWITCH_FAILED: return "ERR_VERSION_SWITCH_FAILED";
    case ERR_DUPLICATE_CLIENTID:    return "ERR_DUPLICATE_CLIENTID";
    case ERR_INVALID_SESSION:       return "ERR_INVALID_SESSION";
    case ERR_ALREADY_IN_QUEUE:      return "ERR_ALREADY_IN_QUEUE";
    case ERR_NOT_IN_QUEUE:          return "ERR_NOT_IN_QUEUE";
    case ERR_MATCH_PROPOSAL_INVALID:return "ERR_MATCH_PROPOSAL_INVALID";
    case ERR_PARTY_NOT_SUPPORTED:   return "ERR_PARTY_NOT_SUPPORTED";
    case ERR_MATCH_COOLDOWN:        return "ERR_MATCH_COOLDOWN";
    case ERR_WRONG_PASSWORD:        return "ERR_WRONG_PASSWORD";
    case ERR_ROOM_EXPIRED:          return "ERR_ROOM_EXPIRED";
    default:
        return QString("UNKNOWN_ERR(0x%1)").arg(static_cast<int>(code), 2, 16, QChar('0')).toUpper();
    }
}

QString NetManager::messageCodeToString(quint8 code)
{
    switch (code) {
    case MSG_HOST_JOINED_GAME:      return "HOST_JOINED_GAME";
    case MSG_HOST_CREATED_GAME:     return "HOST_CREATED_GAME";
    case MSG_CHECK_MAP_CRC:         return "CHECK_MAP_CRC";
    case MSG_HOST_LEAVE_GAME:       return "HOST_LEAVE_GAME";
    case MSG_PLAYER_LEAVE_GAME:     return "PLAYER_LEAVE_GAME";
    case MSG_HOST_UNHOST_GAME:      return "HOST_UNHOST_GAME";
    case MSG_ROOM_HOST_CHANGE:      return "ROOM_HOST_CHANGE";
    case MSG_REJECT_REJOIN:         return "REJECT_REJOIN";
    case MSG_GAME_STATE_CHANGE:     return "GAME_STATE_CHANGE";
    case MSG_NOT_IN_ROOM:           return "NOT_IN_ROOM";
    case MSG_STOP_PROTECTION:       return "STOP_PROTECTION";
    case MSG_PLAYER_REPLACE_OK:     return "PLAYER_REPLACE_OK";
    case MSG_SYNC_PROTECTION_TIME:  return "SYNC_PROTECTION_TIME";
    case MSG_ROOM_SETTINGS_CHANGED: return "ROOM_SETTINGS_CHANGED";
    default:
        return QString("UNKNOWN_MSG(0x%1)").arg(static_cast<int>(code), 2, 16, QChar('0')).toUpper();
    }
}

QString NetManager::socketErrorToString(QAbstractSocket::SocketError error)
{
    switch (error) {
    case QAbstractSocket::ConnectionRefusedError:
        return "ConnectionRefused (连接被拒绝: 目标端口未开放或被防火墙拦截)";
    case QAbstractSocket::RemoteHostClosedError:
        return "RemoteHostClosed (对端关闭: 客户端主动断开或网络链路异常断开)";
    case QAbstractSocket::HostNotFoundError:
        return "HostNotFound (主机未找到: 域名解析失败或地址输入有误)";
    case QAbstractSocket::SocketAccessError:
        return "SocketAccess (权限不足: 缺乏网络访问权限，请检查防火墙/管理员权限)";
    case QAbstractSocket::SocketResourceError:
        return "SocketResource (资源不足: 系统打开了太多的 Socket 连接)";
    case QAbstractSocket::SocketTimeoutError:
        return "SocketTimeout (连接超时: 网络响应太慢或对方完全无响应)";
    case QAbstractSocket::DatagramTooLargeError:
        return "DatagramTooLarge (数据包过大)";
    case QAbstractSocket::NetworkError:
        return "NetworkError (网络故障: 网线断了、网卡关闭或路由不可达)";
    case QAbstractSocket::AddressInUseError:
        return "AddressInUse (地址已被占用: 端口已被其他程序抢占)";
    case QAbstractSocket::SocketAddressNotAvailableError:
        return "AddressNotAvailable (地址不可用: 无法绑定到指定的 IP 地址)";
    case QAbstractSocket::UnsupportedSocketOperationError:
        return "UnsupportedOperation (操作不支持: 当前系统/驱动不支持此 Socket 操作)";
    case QAbstractSocket::ProxyAuthenticationRequiredError:
        return "ProxyAuth (需要代理认证)";
    case QAbstractSocket::SslHandshakeFailedError:
        return "SslHandshakeFailed (SSL 握手失败: 证书无效或协议不匹配)";
    case QAbstractSocket::UnfinishedSocketOperationError:
        return "UnfinishedOperation (操作未完成)";
    case QAbstractSocket::ProxyConnectionRefusedError:
        return "ProxyRefused (代理服务器拒绝连接)";
    case QAbstractSocket::ProxyConnectionClosedError:
        return "ProxyClosed (代理连接意外关闭)";
    case QAbstractSocket::ProxyConnectionTimeoutError:
        return "ProxyTimeout (代理连接超时)";
    case QAbstractSocket::ProxyNotFoundError:
        return "ProxyNotFound (未找到代理服务器)";
    case QAbstractSocket::ProxyProtocolError:
        return "ProxyProtocol (代理协议错误)";
    case QAbstractSocket::OperationError:
        return "OperationError (内部操作错误)";
    case QAbstractSocket::SslInternalError:
        return "SslInternalError (SSL 内部错误)";
    case QAbstractSocket::SslInvalidUserDataError:
        return "SslInvalidUserData (SSL 用户数据无效)";
    case QAbstractSocket::TemporaryError:
        return "TemporaryError (临时错误: 请尝试重试)";
    default: {
        QMetaEnum me = QMetaEnum::fromType<QAbstractSocket::SocketError>();
        const char *key = me.valueToKey(error);
        return key ? QString("%1 (未知错误)").arg(key) : QString("UnknownError (Code: %1)").arg(static_cast<int>(error));
    }
    }
}

QString NetManager::socketStateToString(QAbstractSocket::SocketState state)
{
    switch (state) {
    case QAbstractSocket::UnconnectedState:
        return "Disconnected (已断开/未连接)";
    case QAbstractSocket::HostLookupState:
        return "HostLookup (正在解析域名...)";
    case QAbstractSocket::ConnectingState:
        return "Connecting (正在建立连接...)";
    case QAbstractSocket::ConnectedState:
        return "Connected (✅ 已建立连接)";
    case QAbstractSocket::BoundState:
        return "Bound (已绑定本地地址)";
    case QAbstractSocket::ListeningState:
        return "Listening (正在监听端口...)";
    case QAbstractSocket::ClosingState:
        return "Closing (正在关闭连接...)";
    default:
        return QString("UnknownState (未知状态: %1)").arg(static_cast<int>(state));
    }
}

QString NetManager::playerStateToString(PlayerState state)
{
    switch (state) {
    case PlayerState::Offline:      return "Offline (离线)";
    case PlayerState::Lobby:        return "Lobby (大厅空闲)";
    case PlayerState::CreatingRoom: return "CreatingRoom (建房中)";
    case PlayerState::InRoom:       return "InRoom (房间等待中)";
    case PlayerState::Starting:     return "Starting (启动唤醒中)";
    case PlayerState::Started:      return "Started (游戏启动中)";
    case PlayerState::Loading:      return "Loading (游戏加载中)";
    case PlayerState::Loaded:       return "Loaded (游戏加载完毕)";
    case PlayerState::InGame:       return "InGame (游戏中)";
    default:                        return QString("Unknown(%1)").arg(static_cast<quint8>(state));
    }
}

int NetManager::playerStateToUserStatus(PlayerState state)
{
    // 对齐 GlobalConfig::UserStatus：0离线 1在线 2房间 3匹配 4启动 5游戏 6结算
    switch (state) {
    case PlayerState::Offline:      return 0;
    case PlayerState::Lobby:        return 1;
    case PlayerState::CreatingRoom: return 2;
    case PlayerState::InRoom:       return 2;
    case PlayerState::Starting:     return 4;
    case PlayerState::Started:      return 4;
    case PlayerState::Loading:      return 4;
    case PlayerState::Loaded:       return 5;
    case PlayerState::InGame:       return 5;
    default:                        return 1;
    }
}

void NetManager::syncPresenceToDb(const QString &userName, PlayerState state,
                                  const QString &roomName, const QString &hostName)
{
    if (userName.trimmed().isEmpty())
        return;
    const int status = playerStateToUserStatus(state);
    DbManager::instance().setUserStatus(userName, status, roomName, hostName);
}