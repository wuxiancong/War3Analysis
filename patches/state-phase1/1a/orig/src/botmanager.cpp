#include "botmanager.h"
#include "matchmanager.h"
#include "dbmanager.h"
#include "logger.h"
#include <QByteArray>
#include <QDir>
#include <QThread>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRandomGenerator>
#include <QCoreApplication>
#include <algorithm>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <sys/syscall.h>
#include <unistd.h>
#endif

// =========================================================
// 扩充的拟人化词库 (DotA 深度定制版)
// =========================================================

static const QStringList s_adjectives = {
    // 基础形容词
    "Dark", "Silent", "Holy", "Crazy", "Super", "Pro", "Mad", "Ghost",
    "Shadow", "Iron", "Ice", "Fire", "Storm", "Fast", "Lazy", "Best",
    "Top", "Old", "New", "Blue", "Red", "Evil", "Good", "Cyber",
    "Epic", "Rare", "Legend", "Hyper", "Ultra", "Mega", "Neon", "Void",
    "Dead", "Live", "Cool", "Hot", "Cold", "Wild", "Brave", "Calm",
    "Angry", "Happy", "Sad", "Lucky", "Fatal", "Toxic", "Swift", "Grand",
    "Fallen", "Lost", "Bloody", "Broken", "Frozen", "Burning",

    // DotA 状态/属性形容词
    "Divine", "Ethereal", "Arcane", "Mystic", "Secret", "Ancient",
    "Invisible", "Hasted", "Doomed", "Stunned", "Silenced", "Immune",
    "Greedy", "Salty", "Tilted", "Feeder", "Aggressive", "Passive",
    "Magic", "Physical", "Pure", "Random", "Solo", "Dual", "Tri"
};

static const QStringList s_nouns = {
    // 基础名词
    "Knight", "Wolf", "Tiger", "Dragon", "Killer", "Boy", "Girl", "Man",
    "Master", "King", "Lord", "Sniper", "Gamer", "Player", "Walker",
    "Runner", "Spirit", "Soul", "Moon", "Star", "Hero", "Peon", "Grunt",
    "Mage", "Rogue", "Priest", "Hunter", "Warrior", "Demon", "Angel", "God",
    "Titan", "Giant", "Dwarf", "Elf", "Orc", "Human", "Beast", "Bear",
    "Eagle", "Snake", "Viper", "Cobra", "Lion", "Shark", "Whale", "Panda",
    "Ninja", "Samurai", "Robot", "Cyborg", "Alien", "Phantom", "Reaper",

    // DotA 物品/单位/建筑名词
    "Roshan", "Aegis", "Cheese", "Courier", "Chicken", "Ward", "Sentry",
    "Tangos", "Salve", "Bottle", "Clarity", "Midas", "Blink", "Dagon",
    "Radiance", "Rapier", "Butterfly", "Buriza", "Basher", "Mekansm",
    "Pipe", "BKB", "Aghanim", "Scepter", "Orb", "Relic", "Gem",
    "Throne", "Rax", "Tower", "Fountain", "Shop", "Rune", "Creep"
};

static const QStringList s_verbs = {
    // 基础动词
    "Kill", "Love", "Hate", "Eat", "Drink", "Smash", "Crush", "Kick",
    "Punch", "Kiss", "Hug", "Shoot", "Slash", "Hunt", "Chasing", "Fighting",

    // DotA 行为动词
    "Gank", "Carry", "Push", "Defend", "Feed", "Farm", "Support", "Roam",
    "Jungle", "Mid", "Solo", "Own", "Pwn", "Rekt", "Juke", "Bait",
    "Deny", "LastHit", "Stun", "Hex", "Silence", "Nuke", "Heal", "Buff",
    "TP", "Blink", "Dodge", "Miss", "Report", "Commend"
};

static const QStringList s_wc3names = {
    // War3 剧情人物
    "Arthas", "Thrall", "Jaina", "Illidan", "Tyrande", "Cairne", "Rexxar",
    "KelThuzad", "Sylvanas", "Muradin", "Uther", "Grom", "Voljin",
    "Archimonde", "Kiljaeden", "Mannoroth", "Tichondrius", "Malganis",

    // DotA 力量英雄 (经典名字)
    "Pudge", "Tiny", "Kunkka", "Beastmaster", "Clockwerk", "Omniknight",
    "Huskar", "Alchemist", "Brewmaster", "Treant", "Io", "Centaur",
    "Timbersaw", "Bristleback", "Tusk", "ElderTitan", "Legion", "EarthSpirit",
    "Axe", "Sven", "SandKing", "Slardar", "Tidehunter", "SkeletonKing",
    "Lifestealer", "NightStalker", "Doom", "SpiritBreaker", "Lycan", "ChaosKnight",
    "Undying", "Magnus", "Abaddon",

    // DotA 敏捷英雄
    "AntiMage", "Drow", "Juggernaut", "Mirana", "Morphling", "PhantomLancer",
    "Vengeful", "Riki", "Sniper", "Templar", "Luna", "BountyHunter",
    "Ursa", "Gyrocopter", "LoneDruid", "Naga", "Troll", "Ember",
    "Bloodseeker", "ShadowFiend", "Razor", "Venomancer", "FacelessVoid",
    "Phantom", "Viper", "Clinkz", "Brood", "Weaver", "Spectre",
    "Meepo", "Nyx", "Slark", "Medusa", "Terrorblade", "ArcWarden",

    // DotA 智力英雄
    "CrystalMaiden", "Puck", "Storm", "Windrunner", "Zeus", "Lina",
    "ShadowShaman", "Tinker", "Prophet", "Jakiro", "Chen", "Silencer",
    "Ogre", "Rubick", "Disruptor", "Keeper", "Skywrath", "Oracle", "Techies",
    "Bane", "Lich", "Lion", "WitchDoctor", "Enigma", "Necrolyte",
    "Warlock", "QueenOfPain", "DeathProphet", "Pugna", "Dazzle", "Leshrac",
    "DarkSeer", "Batrider", "AncientApparition", "Invoker", "Visage",

    // DotA 1 英雄真名 (老玩家一眼懂)
    "Magina", "Rylai", "Yurnero", "Alleria", "Raigor", "Kardel", "Gondar",
    "Nortrom", "Rhana", "Strygwyr", "Nevermore", "Mercurial", "Azwraith",
    "MogulKhan", "Bradwarden", "Lucifer", "Balanar", "Leoric", "Nessaj",
    "Mortred", "Anubarak", "Lanaya", "Ulfsaar", "Aggron", "Ostarion",
    "Rotundjere", "Demnok", "Boush", "Rhasta", "Ishkafel", "Krobelus",
    "Lesale", "Medusa", "Akasha", "Atropos", "Zet", "Kaolin", "Xin"
};

// 游戏常用后缀
static const QStringList s_suffixes = {
    "Pro", "Noob", "God", "King", "GG", "EZ", "Win", "Lose", "Gaming",
    "TV", "Show", "Zone", "Base", "City", "Team", "Clan", "Club",
    "CN", "US", "KR", "RU", "EU",
    "One", "Zero", "X", "Z", "S", "V",
    "Doto", "MMR", "Player", "Carry", "Supp", "Mid", "Off", "AFK"
};

// 头衔前缀
static const QStringList s_prefixes = {
    "Mr", "Dr", "Sir", "Miss", "Lady", "The", "iAm", "MyNameIs", "Real", "True",
    "Captain", "Carry", "Support", "Mid", "Jungle", "Best", "Top", "Only"
};

BotManager *BotManager::instance()
{
    static BotManager s_instance;
    return &s_instance;
}

BotManager::BotManager(QObject *parent) : QObject(parent)
{
    QString mainThreadHex = "0x" + QString::number(reinterpret_cast<quintptr>(QThread::currentThread()), 16).toUpper();
    LOG_APP_THREAD(QString("👑 [BotManager] 主控实例启动 | 当前主控线程: %1").arg(mainThreadHex));

    m_threadCount = QThread::idealThreadCount();
    if (m_threadCount <= 0) m_threadCount = 4;

    LOG_APP_THREAD(QString("│   ├─ 🚀 正在初始化工作线程池，分片总数: %1").arg(m_threadCount));

    for (int i = 0; i < m_threadCount; ++i) {
        QThread *thread = new QThread(this);
        thread->setObjectName(QString("WorkerThread-%1").arg(i));
        thread->start();
        connect(thread, &QThread::started, this, [this, thread]() {
            quint32 threadId = getCurrentOsThreadId();
            m_threadIds[thread] = threadId;
        });
        if(!thread->isRunning()) {
            LOG_CRITICAL(QString("│   │  🔥 线程 %1 启动失败！检查系统资源。").arg(i));
        }
        m_workerThreads.append(thread);
    }

    LOG_APP_THREAD("│   └─ ✅ 线程池构建完成，等待任务调度");

    QTimer *botPeriodicCheckTimer = new QTimer(this);
    connect(botPeriodicCheckTimer, &QTimer::timeout, this, &BotManager::onBotPeriodicCheck);
    botPeriodicCheckTimer->start(1000);

    if (NetManager::instance()) {
        bool ok = connect(NetManager::instance(), &NetManager::roomPingReceived, this, &BotManager::onBotRoomPingReceived);

        if (ok) {
            LOG_ROOM_INFO("🔗 [链路配置] 信号 roomPingReceived -> 槽 onBotRoomPingReceived 连接成功");
        } else {
            LOG_CRITICAL("❌ [链路配置] 信号连接失败！请检查函数签名和 Q_OBJECT 宏");
        }
    }
}

BotManager::~BotManager()
{
    cleanup(); // 先清空机器人

    // 停止所有工作线程
    for (QThread *thread : qAsConst(m_workerThreads)) {
        thread->quit();
        if (!thread->wait(3000)) {
            LOG_WARNING(QString("⚠ [析构函数] 工作线程 %1 退出耗时较长，等待系统调度结束").arg(thread->objectName()));
        }
    }
    LOG_INFO("🛑 [系统] 线程池已完全卸载");
}

quint32 BotManager::getCurrentOsThreadId() {
#if defined(Q_OS_WIN)
    return static_cast<quint32>(GetCurrentThreadId());
#elif defined(Q_OS_LINUX)
    return static_cast<quint32>(syscall(SYS_gettid));
#else
    // 其它平台退回 Qt 通用实现
    return static_cast<quint32>(reinterpret_cast<quintptr>(QThread::currentThreadId()));
#endif
}

void BotManager::initializeBots(const quint32 initialCount, const QString &configPath)
{
    // 1. 打印初始化头部
    LOG_BOT_LINK("🤖 [BotManager] 初始化序列启动");
    if (m_tempRegistrationClient) {
        m_tempRegistrationClient->disconnect(this);
        m_tempRegistrationClient->disconnectFromHost();
        m_tempRegistrationClient->deleteLater();
        m_tempRegistrationClient = nullptr;
    }

    // 2. 清理旧数据
    cleanup();
    m_currentFileIndex = 0;
    m_currentAccountIndex = 0;
    m_globalBotIdCounter = 1;
    m_allAccountFilePaths.clear();
    m_newAccountFilePaths.clear();
    m_pendingGameRequests.clear();
    m_initializingBotIds.clear();

    LOG_BOT_LINK("│   ├─ 🧹 环境清理: 完成");

    // 3. 读取配置文件
    QSettings settings(configPath, QSettings::IniFormat);
    m_targetServer = settings.value("bnet/server", "127.0.0.1").value<QString>();
    m_targetPort = settings.value("bnet/port", 6112).value<quint16>();

    m_botDisplayName = settings.value("bots/display_name", "CC.Dota.XXX").value<QString>();
    m_isRunningDebugMode = settings.value("bots/debug_mode", false).value<bool>();
    bool autoGenerate = settings.value("bots/auto_generate", false).value<bool>();
    int listNumber = settings.value("bots/list_number", 0).toInt();

    m_initialLoginCount = initialCount;
    // 允许 list_number=0 -> bots_auto_00.json（AI 联调账号库）
    if (listNumber < 0) listNumber = 0;
    if (listNumber > 10) listNumber = 10;

    LOG_BOT_LINK(QString("│   ├─ ⚙ 加载配置: %1").arg(QFileInfo(configPath).fileName()));
    LOG_BOT_LINK(QString("│   ├─ 🖥 服务器: %1:%2").arg(m_targetServer).arg(m_targetPort));
    LOG_BOT_LINK(QString("│   ├─ 👤 显示名: %1").arg(m_botDisplayName));
    LOG_BOT_LINK(QString("│   ├─ 🏭 自动生成: %1").arg(autoGenerate ? "✅ 开启" : "⛔ 关闭"));
    LOG_BOT_LINK(QString("│   ├─ 🛠 调试模式: %1").arg(m_isRunningDebugMode ? "☢ 开启 (跳过启动条件检查)" : "⛔ 关闭"));
    LOG_BOT_LINK(QString("│   └─ 📑 列表编号: #%1 (仅加载 bots_auto_%2.json)").arg(listNumber).arg(listNumber, 2, 10, QChar('0')));

    // 4. 生成或加载文件
    bool isNewFiles = createBotAccountFilesIfNotExist(autoGenerate, listNumber);

    // 5. 根据文件状态决定流程
    if (isNewFiles) {
        LOG_BOT_LINK("│   └─ 🆕 模式切换: [批量注册模式]");

        // 只加载 "新生成的文件" 到注册队列
        m_registrationQueue.clear();

        int fileCount = m_newAccountFilePaths.size();
        for (int i = 0; i < fileCount; ++i) {
            const QString &path = m_newAccountFilePaths[i];
            QFile file(path);
            if (file.open(QIODevice::ReadOnly)) {
                QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
                QJsonArray array = doc.array();
                for (const QJsonValue &val : qAsConst(array)) {
                    QJsonObject obj = val.toObject();
                    m_registrationQueue.enqueue(qMakePair(obj["u"].toString(), obj["p"].toString()));
                }
                file.close();
                LOG_BOT_LINK(QString("│   ├─ 📄 加载新文件: %1").arg(QFileInfo(path).fileName()));
            }
        }

        m_totalRegistrationCount = m_registrationQueue.size();
        LOG_BOT_LINK(QString("│   ├─ 🔢 待注册总数: %1 个").arg(m_totalRegistrationCount));

        // 双重检查
        if (m_totalRegistrationCount > 0) {
            m_isMassRegistering = true;
            LOG_BOT_LINK("│   └─ 🚀 动作执行: 启动注册队列 (间隔防止封IP)");
            processNextRegistration();
        } else {
            LOG_WARNING("│   └─ ⚠ 异常警告: 队列为空 -> 降级为常规加载");
            loadMoreBots(initialCount);
        }

    } else {
        LOG_BOT_LINK("│   └─ ✅ 模式切换: [常规加载模式]");
        LOG_BOT_LINK("│   ├─ 📂 状态: 所有账号文件已存在，跳过注册");
        LOG_BOT_LINK(QString("│   ├─ 📥 目标加载数: %1 个 Bot").arg(initialCount));
        LOG_BOT_LINK(QString("│   └─ 🚀 动作执行: 启动连接 (Bot当前数量: %1)").arg(m_bots.size()));
        loadMoreBots(initialCount);
    }
}

quint32 BotManager::loadMoreBots(const quint32 count)
{
    LOG_BOT_LINK(QString("│   ├─ 📥 [批量添加] 请求增加: %1 个机器人").arg(count));

    quint32 loadedCount = 0;
    QString u, p;

    // 循环提取账号并添加
    while (loadedCount < count && getBotFromJsonFiles(u, p)) {
        addBot(u, p);
        loadedCount++;
    }

    QString statusIcon = (loadedCount >= count) ? "✅" : "⚠";
    LOG_BOT_LINK(QString("│   └─ %1 [加载统计] 实际增加: %2 / 目标: %3")
                     .arg(statusIcon).arg(loadedCount).arg(count));

    return loadedCount;
}

bool BotManager::getBotFromJsonFiles(QString &botUserName, QString &botPassWord)
{
    while (m_currentFileIndex < m_allAccountFilePaths.size()) {
        QString currentFullPath = m_allAccountFilePaths[m_currentFileIndex];
        QString fileName = QFileInfo(currentFullPath).fileName();

        QFile file(currentFullPath);
        if (!file.open(QIODevice::ReadOnly)) {
            LOG_ERROR(QString("❌ [账号读取失败] 无法打开文件 %1 -> 跳过").arg(fileName));
            m_currentFileIndex++;
            m_currentAccountIndex = 0;
            continue;
        }

        QJsonParseError parseError;
        QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
        file.close();

        if (parseError.error != QJsonParseError::NoError) {
            LOG_ERROR(QString("❌ [JSON解析失败] 文件: %1 | 原因: %2").arg(fileName, parseError.errorString()));
            m_currentFileIndex++;
            m_currentAccountIndex = 0;
            continue;
        }

        QJsonArray array = doc.array();
        quint32 totalInFile = array.size();

        // 提取下一个有效账号
        while (m_currentAccountIndex < totalInFile) {
            QJsonObject obj = array[m_currentAccountIndex].toObject();
            m_currentAccountIndex++;

            QString u = obj["u"].toString();
            QString p = obj["p"].toString();

            // 该账号正被真人玩家（Launcher 客户端）登录使用时跳过：
            // 否则机器人用同一账号登录战网会把玩家顶下线（bnetd: forcing logout of previous login），
            // 玩家断线 -> 退出房间清理 -> 建房等待房主超时
            PlayerInfo onlinePlayer;
            if (!u.isEmpty() && NetManager::instance()
                && NetManager::instance()->getPlayerInfoByUserName(u, onlinePlayer)) {
                LOG_BOT_LINK(QString("⏭ [账号跳过] %1 正被在线玩家使用，不作为机器人登录").arg(u));
                continue;
            }

            if (!u.isEmpty() && !p.isEmpty()) {
                botUserName = u;
                botPassWord = p;

                // 若当前文件读完，自动切换到下一个文件
                if (m_currentAccountIndex >= totalInFile) {
                    m_currentFileIndex++;
                    m_currentAccountIndex = 0;
                }
                return true; // 成功提取到一个真实可用凭据
            }
        }

        // 文件读完却没拿到合法账号，跳到下一个
        m_currentFileIndex++;
        m_currentAccountIndex = 0;
    }

    LOG_WARNING("⚠ [账号用完] 所有的 JSON 账号文件已全部用尽，无法再提供新账号！");
    return false;
}

bool BotManager::checkBotExists(QPointer<Bot> bot, const QString &context)
{
    // 1. 基础非空检查
    if (!bot) {
        if (!context.isEmpty()) LOG_INFO(QString("❌ [致命] %1 收到空 Bot 指针").arg(context));
        return false;
    }

    // 2. bot 是否还在管理池中
    if (!m_bots.contains(bot)) {
        if (!context.isEmpty()) LOG_WARNING(QString("⚠ [拦截] %1: Bot-%2 (%3) 没有初始化")
                            .arg(context).arg(bot->id).arg(bot->userName));
        return false;
    }

    return true;
}

bool BotManager::checkBotClient(QPointer<Bot> bot, const QString &context)
{
    // 1. 第一层：内存与容器校验
    if (!bot) {
        if (!context.isEmpty()) LOG_WARNING(QString("❌ [致命] %1 收到空 Bot 指针").arg(context));
        return false;
    }

    // 2. 第二层：组件校验
    if (!bot->client) {
        if (!context.isEmpty()) LOG_WARNING(QString("⚠ [拦截] %1: Bot-%2 (%3) 客户端为空")
                            .arg(context).arg(bot->id).arg(bot->userName));
        return false;
    }

    return true;
}

const QVector<QPointer<Bot>>& BotManager::getAllBots() const
{
    return m_bots;
}

const QVector<QPointer<Bot>>& BotManager::getIdleBots() const
{
    return m_idleBots;
}

const QVector<QPointer<Bot>>& BotManager::getBusyBots() const
{
    return m_busyBots;
}

void BotManager::connectBotToHost(QPointer<Bot> bot)
{
    if (!bot) {
        LOG_ERROR("❌ [连接主机] 失败：接收到空的 Bot 指针");
        return;
    }

    quint32 botId = bot->id;
    QString name = bot->userName;

    LOG_BOT_LINK(QString("⚡ [连接主机] 正在为 Bot-%1 (%2) 发起连接...").arg(botId).arg(name));
    LOG_INFO(QString("│   ├─ 🌐 目标服务器: %1").arg(m_targetServer));
    LOG_INFO(QString("│   └─ 🔌 目标端口:   %1").arg(m_targetPort));

    emit connectToHost(bot, m_targetServer, m_targetPort);
}

void BotManager::connectAllBotsToHost()
{
    // 1. 启动前汇总日志
    LOG_BOT_LINK(QString("🚀 [批量连接] 准备激活所有机器人实例 | 总数: %1 | 目标服务器: %2:%3")
                     .arg(m_bots.size())
                     .arg(m_targetServer)
                     .arg(m_targetPort));

    int delay = 0;
    int scheduledCount = 0;

    for (const QPointer<Bot> &bot : qAsConst(m_bots)) {
        // 2. 预检日志
        if (!checkBotClient(bot, "StartAllBots")) {
            LOG_WARNING(QString("   ⚠ [连接启动] Bot-%1 引擎未就绪或指针失效").arg(bot ? QString::number(bot->id) : "Unknown"));
            continue;
        }

        quint32 botId = bot->id;
        QString name = bot->userName;

        // 3. 调度日志
        LOG_INFO(QString("│   ├─ 📅 [连接任务] Bot-%1 (%2) 已排队，预计延迟 %3ms 后启动").arg(botId).arg(name).arg(delay));

        QTimer::singleShot(delay, this, [this, bot, botId, name]() {
            if (bot) {
                // 4. 真正执行连接时的瞬时日志
                LOG_BOT_LINK(QString("⚡ [连接主机] 队列时间到！Bot-%1 (%2) 正在发起连接...").arg(botId).arg(name));
                emit connectToHost(bot, m_targetServer, m_targetPort);
            } else {
                LOG_ERROR(QString("❌ [连接失败] 计划执行时 Bot-%1 指针已失效").arg(botId));
            }
        });

        delay += 200;
        scheduledCount++;
    }

    // 5. 循环结束日志
    LOG_BOT_LINK(QString("🏁 [连接完成] 已成功安排 %1 个机器人的错峰连接").arg(scheduledCount));
}

void BotManager::cleanup()
{
    LOG_INFO("🤖 [BotManager] 启动多线程安全回收序列...");
    rejectPendingGameRequests("机器人管理器正在清理，建房请求已取消");
    m_initializingBotIds.clear();

    if (m_tempRegistrationClient) {
        m_tempRegistrationClient->disconnect();
        m_tempRegistrationClient->disconnectFromHost();
        m_tempRegistrationClient->deleteLater();
        m_tempRegistrationClient = nullptr;
    }

    // 1. 遍历重置所有 Bot 实例
    for (const QPointer<Bot> &bot : qAsConst(m_bots)) {
        if (!bot) continue;
        LOG_CMD_CANCEL("🤖 [BotManager] 析构函数执行清理");
        emit resetGame(bot, true, "BotManager Cleanup", true);
        bot->disconnect();
        bot->deleteLater();
    }

    // 2. 清理所有 Bot 队列容器
    m_bots.clear();
    m_idleBots.clear();
    m_busyBots.clear();

    // 3. 清理映射容器
    m_commandInfos.clear();
    m_lastHostTime.clear();
    m_activeLaunchGames.clear();

    // 4. 清理底层 Bot 映射与锁保护
    bool bOwnerClientIdMapChanged = false;
    bool bOwnerHostNameMapChanged = false;
    bool bMemberClientIdMapChanged = false;
    bool bMemberUserNameMapChanged = false;
    {
        QWriteLocker locker(&m_botMapLock);
        m_roomNameToBot.clear();

        if (!m_ownerHostNameToBot.isEmpty()) {
            m_ownerHostNameToBot.clear();
            bOwnerHostNameMapChanged = true;
        }

        if (!m_ownerClientIdToBot.isEmpty()) {
            m_ownerClientIdToBot.clear();
            bOwnerClientIdMapChanged = true;
        }

        if (!m_memberClientIdToBot.isEmpty()) {
            m_memberClientIdToBot.clear();
            bMemberClientIdMapChanged = true;
        }

        if (!m_memberUserNameToBot.isEmpty()) {
            m_memberUserNameToBot.clear();
            bMemberUserNameMapChanged = true;
        }
    }

    // 锁释放后发射信号
    if (bOwnerClientIdMapChanged) {
        emit ownerClientIdMapChanged(nullptr, m_ownerClientIdToBot, "cleanup");
    }
    if (bOwnerHostNameMapChanged) {
        emit ownerHostNameMapChanged(nullptr, m_ownerHostNameToBot, "cleanup");
    }
    if (bMemberClientIdMapChanged) {
        emit memberClientIdMapChanged(nullptr, m_memberClientIdToBot, "cleanup");
    }
    if (bMemberUserNameMapChanged) {
        emit memberUserNameMapChanged(nullptr, m_memberUserNameToBot, "cleanup");
    }

    // 5. 清理底层 Client 映射与锁保护
    {
        QWriteLocker locker(&m_ownerClientMapLock);
        m_ownerClientIdToClient.clear();
        m_ownerHostNameToClient.clear();
        m_ownerRoomNameToClient.clear();
    }

    LOG_INFO("🤖 [BotManager] 所有资源及映射表已彻底清理完毕。");
}

QString BotManager::makeErrorTraceTag(const quint8 flag, const QString &command, quint64 timestamp,
                                      const QString &description)
{
    if (timestamp == 0) {
        timestamp = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());
    }

    QString commandTag = command.left(12);
    QString descriptionTag = description;
    QString tag;
    do {
        tag = QString("ts=%1;flag=%2(0x%3);cmd=%4")
                  .arg(timestamp)
                  .arg(flag)
                  .arg(QString::number(flag, 16).toUpper())
                  .arg(commandTag);
        if (!descriptionTag.isEmpty()) {
            tag += QString(";desc=%1").arg(descriptionTag);
        }

        // S_C_ERROR 的 tag 字段为 64 字节，保留终止符空间并优先保留描述。
        if (tag.toUtf8().size() <= 63) {
            break;
        }
        if (!commandTag.isEmpty()) {
            commandTag.chop(1);
        } else if (!descriptionTag.isEmpty()) {
            descriptionTag.chop(1);
        } else {
            break;
        }
    } while (true);

    return tag;
}

void BotManager::addBot(const QString& userName, const QString& passWord)
{
    quint32 currentId = m_globalBotIdCounter;
    LOG_BOT_LINK(QString("🆕 [创建实例] 正在初始化新实例: %1 (ID: %2)...").arg(userName).arg(currentId));

    // 1. 创建机器人实例
    Bot *rawBot = new Bot(m_globalBotIdCounter++, userName, passWord);
    QPointer<Bot> bot(rawBot);
    // m_bots.append(bot);
    m_initializingBotIds.insert(bot->id);

    // 2. 信号绑定
    LOG_INFO(QString("│   ├─ 🔗 [信号绑定] 正在建立 BotManager <-> Bot-%1 的主控隧道...").arg(currentId));
    setupBotConnections(bot);

    // 3. 线程分配
    QThread *targetThread = m_workerThreads[bot->id % m_threadCount];
    bot->assignedThreadName = targetThread->objectName();
    LOG_BOT_LINK(QString("│   ├─ 🧵 [线程调度] Bot-%1 归属于组 [%2]，准备迁往线程: %3")
                     .arg(currentId)
                     .arg(bot->id % m_threadCount)
                     .arg(bot->assignedThreadName));

    bot->moveToThread(targetThread);
    quint32 threadId = m_threadIds.value(targetThread, 0);
    emit threadAssigned(userName, threadId);

    // 4. 异步指令发送
    LOG_BOT_LINK(QString("│   ├─ 📡 [指令分发] 正在发出异步信号: Bot::setupClient()..."));
    emit setupClient(bot);
}

void BotManager::setupBotConnections(QPointer<Bot> bot)
{
    // 1. 基础指针校验
    if (!bot) {
        LOG_ERROR("❌ [信号连接] 失败：接收到空的 Bot 指针");
        return;
    }
    quint32 botId = bot->id;

    LOG_BOT_LINK(QString("🛠 [信号连接] 权限校验通过，开始为 Bot-%1 建立信号隧道...").arg(bot->id));

    // 2. 定义内部追踪工具
    auto arrivalLog = [botId](const QString &sig) {
        LOG_BOT_LINK(QString("│   │  🔔 [信号捕获] BotManager: 捕获到 Bot-%1 的 %2 代理信号").arg(botId).arg(sig));
    };

    auto checkConnect = [botId](bool success, const char *signalName) {
        if (!success) {
            LOG_CRITICAL(QString("❌ [物理失败] Bot-%1 隧道建立失败: %2 (检查参数类型是否1:1对应)").arg(botId).arg(signalName));
        } else {
            LOG_BOT_LINK(QString("│   │  🆗 [信号绑定] %1").arg(signalName));
        }
    };

    // 3. 开始执行 25 路信号绑定

    // 1. 机器人销毁
    checkConnect(connect(bot, &Bot::destroyed, this, [this, arrivalLog]() {
                     arrivalLog("destroyed");
                     onBotDestroyed();
                 }), "destroyed");

    // 2. 机器人状态
    checkConnect(connect(bot, &Bot::stateChanged, this, [this, bot, arrivalLog](const BotState oldState, const BotState newState, const QString &username, const QString &threadName, const QString &threadCode, const quint16 port) {
                     arrivalLog("stateChanged");
                     onBotStateChanged(bot, oldState, newState, username, threadName, threadCode, port);
                 }), "stateChanged");

    // 3. 认证结果
    checkConnect(connect(bot, &Bot::authenticated, this, [this, bot, arrivalLog]() {
                     arrivalLog("authenticated");
                     onBotAuthenticated(bot);
                 }), "authenticated");

    checkConnect(connect(bot, &Bot::authenticationFailed, this, [this, bot, arrivalLog](const QString &botUserName, const QString &botPassWord, const QString &reason) {
                     arrivalLog("authenticationFailed");
                     onBotAuthenticationFailed(bot, botUserName, botPassWord, reason);
                 }), "authenticationFailed");

    // 3. 端口绑定
    checkConnect(connect(bot, &Bot::addressAndPortChanged, this, [this, bot, arrivalLog](const BotState botState, const QString &roomName, const QString &hostName, const QString &username, const QString &threadName, const QString &threadCode, const QString &address, const quint16 port, const bool isLocal) {
                     arrivalLog("addressAndPortChanged");
                     onBotAddressAndPortChanged(bot, botState, roomName, hostName, username, threadName, threadCode, address, port, isLocal);
                 }), "addressAndPortChanged");

    // 4. 进入聊天
    checkConnect(connect(bot, &Bot::enteredChat, this, [this, bot, arrivalLog]() {
                     arrivalLog("enteredChat");
                     onBotEnteredChat(bot);
                 }), "enteredChat");

    // 5. 游戏创建成功
    checkConnect(connect(bot, &Bot::mapLoadSuccess, this, [this, bot, arrivalLog](const QString &mapPath, const QString &mapName, const quint32 mapCRC) {
                     arrivalLog(QString("mapLoadSuccess (Path: %1)").arg(mapPath));
                     onBotMapLoadSuccess(bot, mapPath, mapName, mapCRC);
                 }), "mapLoadSuccess");

    // 6. 游戏创建成功
    checkConnect(connect(bot, &Bot::gameCreateSuccess, this, [this, bot, arrivalLog](const bool isHotRefresh, const quint16 controlPort, const quint32 serverMapCrc, const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, const CommandSource commandSource) {
                     arrivalLog(QString("gameCreateSuccess (HotRefresh: %1)").arg(isHotRefresh));
                     onBotGameCreateSuccess(bot, isHotRefresh, controlPort, serverMapCrc, clientId, hostName, roomName, gameMode, commandSource);
                 }), "gameCreateSuccess");

    // 7. 断开连接
    checkConnect(connect(bot, &Bot::disconnected, this, [this, bot, arrivalLog](const QString &clientId, const QString &hostName, const QString &roomName, const bool needRemove) {
                     arrivalLog("disconnected");
                     onBotDisconnected(bot, clientId, hostName, roomName, needRemove);
                 }), "disconnected");

    // 8. 游戏取消
    checkConnect(connect(bot, &Bot::gameCancelled, this, [this, bot, arrivalLog](const QString &clientId, const QString &hostName, const QString &roomName, const QStringList &clientIds) {
                     arrivalLog("gameCancelled");
                     onBotGameCancelled(bot, clientId, hostName, roomName, clientIds);
                 }), "gameCancelled");

    // 9. 游戏启动
    checkConnect(connect(bot, &Bot::gameStarting, this, [this, bot, arrivalLog](const QString &roomName, const QStringList &clientIds) {
                     arrivalLog("gameStarting");
                     onBotGameStarting(bot, roomName, clientIds);
                 }), "gameStarting");

    // 10. 游戏开始
    checkConnect(connect(bot, &Bot::gameStarted, this, [this, bot, arrivalLog](const QString &roomName, const QStringList &clientIds) {
                     arrivalLog("gameStarted");
                     onBotGameStarted(bot, roomName, clientIds);
                 }), "gameStarted");

    // 11. 账号创建
    checkConnect(connect(bot, &Bot::accountCreated, this, [this, bot, arrivalLog]() {
                     arrivalLog("accountCreated");
                     onBotAccountCreated(bot);
                 }), "accountCreated");

    // 12. 视觉房主离开
    checkConnect(connect(bot, &Bot::visualHostLeft, this, [this, bot, arrivalLog](const QHash<quint8, PlayerData> &players, const QString &clientId, const QString &hostName, const QString &roomName, const QString &newClientId, const QString &newHostName, const quint8 &newHostPid, const bool needRemove) {
                     arrivalLog("visualHostLeft");
                     onBotVisualHostLeft(bot, players, clientId, hostName, roomName, newClientId, newHostName, newHostPid, needRemove);
                 }), "visualHostLeft");

    // 13. Socket 错误
    checkConnect(connect(bot, &Bot::socketError, this, [this, bot, arrivalLog](const QAbstractSocket::SocketError error, const QString &errorString, const QString &userName, const QString &clientId, const QString &hostName, const QString &roomName, const BotState botState, bool needRemove, bool taskInterrupted, const QString &taskOwnerClientId) {
                     arrivalLog("socketError (" + errorString + ")");
                     onBotSocketError(bot, error, errorString, userName, clientId, hostName, roomName, botState, needRemove, taskInterrupted, taskOwnerClientId);
                 }), "socketError");

    // 14. 玩家人数变动
    checkConnect(connect(bot, &Bot::playerCountChanged, this, [this, bot, arrivalLog](const int count) {
                     arrivalLog("playerCountChanged");
                     onBotPlayerCountChanged(bot, count);
                 }), "playerCountChanged");

    // 15. 玩家加入
    checkConnect(connect(bot, &Bot::playerJoined, this, [this, bot, arrivalLog](const QString &clientId, const QString &userName) {
                     arrivalLog("playerJoined");
                     onBotPlayerJoined(bot, clientId, userName);
                 }), "playerJoined");

    // 16. 玩家离开
    checkConnect(connect(bot, &Bot::playerLeft, this, [this, bot, arrivalLog](const QString &clientId, const QString &userName) {
                     arrivalLog("playerLeft");
                     onBotPlayerLeft(bot, clientId, userName);
                 }), "playerLeft");

    // 17. 房主进入游戏
    checkConnect(connect(bot, &Bot::hostJoinedGame, this, [this, bot, arrivalLog](const QString &clientId, const QString &hostName, const quint64 joinedTime, const bool needResponse) {
                     arrivalLog("hostJoinedGame");
                     onBotHostJoinedGame(bot, clientId, hostName, joinedTime, needResponse);
                 }), "hostJoinedGame");

    // 18. 房主权限交接
    checkConnect(connect(bot, &Bot::roomHostChanged, this, [this, bot, arrivalLog](const QHash<quint8, PlayerData> &players, const quint8 heirPid, const quint8 botPid, const QString &oldClientId, const QString &oldHostName, const bool needResponse) {
                     arrivalLog("roomHostChanged");
                     onBotRoomHostChanged(bot, players, heirPid, botPid, oldClientId, oldHostName, needResponse);
                 }), "roomHostChanged");

    // 19. 游戏创建失败
    checkConnect(connect(bot, &Bot::gameCreateFail, this, [this, bot, arrivalLog](const GameCreationStatus gameCreationStatus, const ErrorCode errorCode, const QString &reason, const QString &clientId, const QString &hostName, const QString &roomName, bool needRemove) {
                     arrivalLog("gameCreateFail");
                     onBotGameCreateFail(bot, gameCreationStatus, errorCode, reason, clientId, hostName, roomName, needRemove);
                 }), "gameCreateFail");

    checkConnect(connect(bot, &Bot::gamePingsUpdated, this, [this, bot, arrivalLog](const QHash<quint8, quint32> &inPings, const QVariantMap &outPings, const QSet<QString> &clientIds, const QString &clientId) {
                     arrivalLog(QString("gamePingsUpdated(Size=%1)").arg(inPings.size()));
                     onBotGamePingsUpdated(bot, outPings, clientIds, clientId);
                 }), "gamePingsUpdated");

    // 21. 游戏状态改变
    checkConnect(connect(bot, &Bot::gameStateChanged, this, [this, bot, arrivalLog](GameState oldState, GameState newState, const QStringList &clientIds, const QString &clientId, const QString &roomName, const QString &hostName) {
                     arrivalLog("gameStateChanged");
                     onBotGameStateChanged(bot, oldState, newState, clientIds, clientId, roomName, hostName);
                 }), "gameStateChanged");

    // 22. 准备状态改变
    checkConnect(connect(bot, &Bot::readyStateChanged, this, [this, bot, arrivalLog](const QVariantMap &inRreadyData, const QVariantMap &outReadyData, const QSet<QString> &clientIds) {
                     arrivalLog(QString("readyStateChanged(Size=%1)").arg(inRreadyData.size()));
                     onBotReadyStateChanged(bot, outReadyData, clientIds);
                 }), "readyStateChanged");

    // 23. 重入拒绝通知
    checkConnect(connect(bot, &Bot::rejoinRejected, this, [this, bot, arrivalLog](const QString &clientId, const quint32 remainingMs) {
                     arrivalLog("rejoinRejected");
                     onBotRejoinRejected(bot, clientId, remainingMs);
                 }), "rejoinRejected");

    // 24. 虚拟替换通知
    checkConnect(connect(bot, &Bot::playerTransitioned, this, [this, bot, arrivalLog](const quint8 pid, const QString &clientId, const QString &playerName) {
                     arrivalLog("playerTransitioned");
                     onBotPlayerTransitioned(bot, pid, clientId, playerName);
                 }), "playerTransitioned");

    // 25. 加入状态保护
    checkConnect(connect(bot, &Bot::protectionTimeout, this, [this, bot, arrivalLog](const QHash<quint8, PlayerData> &players, const quint8 botPid) {
                     arrivalLog("protectionTimeout");
                     onBotProtectionTimeout(bot, players, botPid);
                 }), "protectionTimeout");

    // 26. 正式开始通知
    checkConnect(connect(bot, &Bot::gameLoadedSelf, this, [this, bot, arrivalLog](const quint8 pid, const QString &clientId, const QHash<quint8, PlayerData> &players, const QString &hostName, const QString &roomName, const bool needResponse){
                     arrivalLog("gameLoadedSelf");
                     onBotGameLoadedSelf(bot, pid, clientId, players, hostName, roomName, needResponse);
                 }), "gameLoadedSelf");

    // 27. 正式开始通知
    checkConnect(connect(bot, &Bot::startLagFinished, this, [this, bot, arrivalLog](const QHash<quint8, PlayerData> &players, const QString &userName, const QString &roomName, const QString &gameMode){
                     arrivalLog("startLagFinished");
                     onBotStartLagFinished(bot, players, userName, roomName, gameMode);
                 }), "startLagFinished");

    // 28. 指定动作回应
    checkConnect(connect(bot, &Bot::designatedActionReceived, this, [this, bot, arrivalLog](const quint8 actionId, const quint8 pid, const QString &playerName, const quint32 interval, const QString &data, const QStringList &clientIds) {
                     arrivalLog("designatedActionReceived");
                     onBotDesignatedActionReceived(bot, actionId, pid, playerName, interval, data, clientIds);
                 }), "designatedActionReceived");

    // 29. 同步保护时间
    checkConnect(connect(bot, &Bot::protectionTick, this, [this, bot, arrivalLog](const quint8 remaining, const QStringList &clientIds) {
                     arrivalLog("protectionTick");
                     onBotProtectionTick(bot, remaining, clientIds);
                 }), "protectionTick");

    // 30. 玩家白名单
    checkConnect(connect(bot, &Bot::launchSnapshotCaptured, this, [this, bot, arrivalLog](const QString &roomName, const QHash<QString, QString> &userToClientIdMap) {
                     arrivalLog("launchSnapshotCaptured");
                     onBotLaunchSnapshotCaptured(bot, roomName, userToClientIdMap);
                 }), "launchSnapshotCaptured");

    // 31. 冷却时间
    checkConnect(connect(bot, &Bot::cooldownCheckCompleted, this, [this, bot, arrivalLog](const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, quint8 flag, const bool success) {
                     arrivalLog("cooldownCheckCompleted");
                     onBotCooldownCheckCompleted(bot, clientId, userName, roomName, command, text, flag, success);
                 }), "cooldownCheckCompleted");

    // 32. 玩家是否在房间内
    checkConnect(connect(bot, &Bot::playerInRoomCheckCompleted, this, [this, bot, arrivalLog](const QString &clientId, const QString &userName, const QString &text, quint8 flag, bool inRoom, const QString &roomName) {
                     arrivalLog("playerInRoomCheckCompleted");
                     onBotPlayerInRoomCheckCompleted(bot, clientId, userName, text, flag, inRoom, roomName);
                 }), "playerInRoomCheckCompleted");

    // 33. 游戏列表更新
    checkConnect(connect(bot, &Bot::gameListUpdated, this, &BotManager::gameListUpdated), "gameListUpdated");

    LOG_BOT_LINK(QString("│   │  ✅ Bot-%1 全部信号隧道建立完毕").arg(bot->id));
}

bool BotManager::selectBotAndCreateGame(const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, const CommandSource commandSource, const bool isSolo, const QString &passWord)
{
    LOG_CMD_HOST("----------------------------------------");
    LOG_CMD_HOST("🎮 [开始创建]");
    LOG_CMD_HOST(QString("│   ├─ 👤 房主: %1 | 模式: %2 | 🏆 SOLO: %3")
                     .arg(hostName, gameMode, isSolo ? "YES" : "NO"));
    LOG_CMD_HOST(QString("│   ├─ 📝 房间: %1").arg(roomName));
    LOG_CMD_HOST(QString("│   ├─ 🆔 来源: %1 (%2)").arg((commandSource == From_Client ? "Client" : "Server"), clientId));
    // 优化：统一树状层级，直观输出：总共、空闲、繁忙
    LOG_CMD_HOST(QString("│   └─ 📊 机器人池: 总共 %1 | 🟢 空闲: %2 | 🔴 繁忙: %3")
                     .arg(m_bots.size())
                     .arg(m_idleBots.size())
                     .arg(m_busyBots.size()));

    for (int i = 0; i < m_bots.size(); ++i) {
        QPointer<Bot> bot = m_bots[i];
        emit requestAudit(bot, i);
    }

    QPointer<Bot> targetBot = nullptr;

    while (!m_idleBots.isEmpty()) {
        QPointer<Bot> idleBot = m_idleBots.takeFirst();

        if (idleBot) {
            targetBot = idleBot;
            if (!m_busyBots.contains(targetBot)) {
                m_busyBots.append(targetBot);
            }
            LOG_CMD_HOST(QString("   ✅ [成功选中] 空闲机器人: [%1]").arg(idleBot->userName));
            break;
        }
    }

    if (targetBot) {
        ensureIdleBotCapacity();
    }

    if (!targetBot) {
        const bool hasPreparingBot = !m_initializingBotIds.isEmpty();

        if (hasPreparingBot) {
            m_pendingGameRequests.enqueue({clientId, hostName, roomName, gameMode, commandSource, isSolo, passWord});
            LOG_CMD_HOST(QString("   ⏳ [等待机器人就绪] 建房请求已排队 (等待数: %1, 初始化中: %2)")
                             .arg(m_pendingGameRequests.size())
                             .arg(m_initializingBotIds.size()));
            LOG_CMD_HOST("----------------------------------------");
            return true;
        }

        LOG_ERROR(QString("   ❌ [创建中断] 无空闲机器人可用 (总共: %1, 空闲: %2, 繁忙: %3)")
                      .arg(m_bots.size())
                      .arg(m_idleBots.size())
                      .arg(m_busyBots.size()));
        // 立即通知客户端弹出“当前没有空闲的机器人/主机”，避免仅依赖上层调用方补发错误码
        if (NetManager::instance() && !clientId.isEmpty()) {
            NetManager::instance()->sendMessageToClient(
                clientId, S_C_ERROR, ERR_NO_BOTS_AVAILABLE, 0,
                makeErrorTraceTag(Flag_Unknown, "select-bot-no-idle"));
        }
        LOG_CMD_HOST("----------------------------------------");
        return false;
    }

    emit createGame(targetBot, clientId, hostName, roomName, gameMode, commandSource, isSolo, m_botDisplayName, passWord);
    LOG_CMD_HOST(QString("   📥 [任务分发] 信号已发送至 Bot-%1 (%2) 的专属线程")
                     .arg(targetBot->id).arg(targetBot->userName));
    LOG_CMD_HOST("----------------------------------------");
    return true;
}

void BotManager::dissolveMatchRoom(const QString &roomName, const QString &hostClientId, const QString &hostName)
{
    QPointer<Bot> bot = findBotByRoomName(roomName, false);
    if (!bot || !bot->client) {
        return;
    }
    if (bot->client->thread() == QThread::currentThread()) {
        bot->client->clearMatchRoster();
    } else {
        QMetaObject::invokeMethod(bot->client, "clearMatchRoster", Qt::BlockingQueuedConnection);
    }
    emit unhost(bot, hostClientId, hostName);
}

bool BotManager::addBotAndCreateGame(const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, const CommandSource commandSource, const bool isSolo, const QString &passWord)
{
    // 1. 从账号库中提取一个未使用的合法账号
    QString botUserName, botPassWord;
    if (!getBotFromJsonFiles(botUserName, botPassWord)) {
        LOG_ERROR(QString("❌ [动态扩容] 账号库全部耗尽，无法创建新机器人！"));
        NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_NO_BOTS_AVAILABLE, 0,
                                                    makeErrorTraceTag(Flag_Unknown, "dynamic-bot-expand"));
        return false;
    }

    quint32 currentId = m_globalBotIdCounter;
    LOG_BOT_LINK(QString("🚀 [动态扩容] 成功从账号库提取凭据: [%1] (分配ID: %2)...")
                     .arg(botUserName).arg(currentId));

    // 2. 实例化机器人
    Bot *rawBot = new Bot(m_globalBotIdCounter++, botUserName, botPassWord);
    QPointer<Bot> bot(rawBot);
    // m_initializingBotIds.insert(bot->id);

    // 3. 挂起建房任务
    bot->setupPendingTask(hostName, roomName, gameMode, clientId, commandSource, isSolo, m_botDisplayName, passWord);

    // 4. 添加到机器池
    if (!m_busyBots.contains(bot)) {
        m_busyBots.append(bot);
    }

    // 5. 绑定信号
    setupBotConnections(bot);

    // 6. 移到工作线程
    QThread *targetThread = m_workerThreads[bot->id % m_threadCount];
    bot->assignedThreadName = targetThread->objectName();
    bot->moveToThread(targetThread);

    quint32 threadId = m_threadIds.value(targetThread, 0);
    emit threadAssigned(botUserName, threadId);

    LOG_CMD_HOST(QString("│   └─ 📡 触发信号，机器人连接战网后将自动创建房间"));
    emit setupClient(bot);

    return true;
}

void BotManager::registerHostBotMapping(QPointer<Bot> bot, const QString &where)
{
    if (!bot) return;

    LOG_BOT_FIND(QString("🔗 [注册映射] 来自: %1").arg(where));

    bool bOwnerClientIdMapChanged = false;
    bool bOwnerHostNameMapChanged = false;
    bool bMemberClientIdMapChanged = false;
    bool bMemberUserNameMapChanged = false;
    Client *targetClient = bot->client;

    // 1. 映射 ClientId
    if (!bot->gameCreateInfo.clientId.isEmpty()) {
        {
            QWriteLocker locker(&m_botMapLock);
            m_ownerClientIdToBot.insert(bot->gameCreateInfo.clientId, bot);
            m_memberClientIdToBot.insert(bot->gameCreateInfo.clientId, bot);
            bMemberClientIdMapChanged = true;
            bOwnerClientIdMapChanged = true;
        }
        LOG_BOT_FIND(QString("│   ├─ 🆔 映射 ID: %1 -> Bot:%2").arg(bot->gameCreateInfo.clientId, bot->userName));
    } else {
        LOG_BOT_FIND("│   ├─ 🆔 ClientId 为空，跳过映射建立");
    }

    // 2. 映射房主名称
    if (!bot->gameCreateInfo.hostName.isEmpty()) {
        QString lowerName = bot->gameCreateInfo.hostName.toLower();
        {
            QWriteLocker locker(&m_botMapLock);
            m_ownerHostNameToBot.insert(lowerName, bot);
            m_memberUserNameToBot.insert(lowerName, bot);
            bMemberUserNameMapChanged = true;
            bOwnerHostNameMapChanged = true;
        }
        LOG_BOT_FIND(QString("│   ├─ 👤 映射房主: %1 -> Bot:%2").arg(lowerName, bot->userName));
    } else {
        LOG_BOT_FIND("│   ├─ 👤 房主名为空，跳过映射建立");
    }

    // 3. 映射房间名
    if (!bot->gameCreateInfo.roomName.isEmpty()) {
        QString lowerRoom = bot->gameCreateInfo.roomName.toLower();
        QWriteLocker locker(&m_botMapLock);
        m_roomNameToBot.insert(lowerRoom, bot);
        LOG_BOT_FIND(QString("│   └─ 🏠 映射房间: %1 -> Bot:%2").arg(lowerRoom, bot->userName));
    } else {
        LOG_BOT_FIND("│   └─ 🏠 房间名为空，跳过映射建立");
    }

    // 锁释放后发射信号
    if (bOwnerClientIdMapChanged) {
        emit ownerClientIdMapChanged(targetClient, m_ownerClientIdToBot, where);
    }
    if (bOwnerHostNameMapChanged) {
        emit ownerHostNameMapChanged(targetClient, m_ownerHostNameToBot, where);
    }
    if (bMemberClientIdMapChanged) {
        emit memberClientIdMapChanged(targetClient, m_memberClientIdToBot, where);
    }
    if (bMemberUserNameMapChanged) {
        emit memberUserNameMapChanged(targetClient, m_memberUserNameToBot, where);
    }

    registerHostClientMapping(bot->gameCreateInfo.clientId, bot->gameCreateInfo.hostName, bot->gameCreateInfo.roomName, bot->client);
}

void BotManager::unregisterHostBotMapping(QPointer<Bot> bot, const QString &where)
{
    if (!bot) return;

    bool bOwnerClientIdMapChanged = false;
    bool bOwnerHostNameMapChanged = false;
    bool bMemberClientIdMapChanged = false;
    bool bMemberUserNameMapChanged = false;
    Client *targetClient = bot->client;

    {
        QWriteLocker locker(&m_botMapLock);

        // 1. 清理房主 ClientId 映射
        auto itClient = m_ownerClientIdToBot.begin();
        while (itClient != m_ownerClientIdToBot.end()) {
            if (itClient.value() == bot) {
                itClient = m_ownerClientIdToBot.erase(itClient);
                bOwnerClientIdMapChanged = true;
            } else {
                ++itClient;
            }
        }

        // 2. 清理房主映射
        auto itHost = m_ownerHostNameToBot.begin();
        while (itHost != m_ownerHostNameToBot.end()) {
            if (itHost.value() == bot) {
                itHost = m_ownerHostNameToBot.erase(itHost);
                bOwnerHostNameMapChanged = true;
            } else {
                ++itHost;
            }
        }

        // 3. 清理房间映射
        auto itGame = m_roomNameToBot.begin();
        while (itGame != m_roomNameToBot.end()) {
            if (itGame.value() == bot) itGame = m_roomNameToBot.erase(itGame);
            else ++itGame;
        }

        // 4. 清理属于该 Bot 房间内的所有成员映射
        auto itMemC = m_memberClientIdToBot.begin();
        while (itMemC != m_memberClientIdToBot.end()) {
            if (itMemC.value() == bot) {
                itMemC = m_memberClientIdToBot.erase(itMemC);
                bMemberClientIdMapChanged = true;
            } else {
                ++itMemC;
            }
        }

        auto itMemU = m_memberUserNameToBot.begin();
        while (itMemU != m_memberUserNameToBot.end()) {
            if (itMemU.value() == bot) {
                itMemU = m_memberUserNameToBot.erase(itMemU);
                bMemberUserNameMapChanged = true;
            } else {
                ++itMemU;
            }
        }
    }

    // 锁释放后发射信号
    if (bOwnerClientIdMapChanged) {
        emit ownerClientIdMapChanged(targetClient, m_ownerClientIdToBot, where);
    }
    if (bOwnerHostNameMapChanged) {
        emit ownerHostNameMapChanged(targetClient, m_ownerHostNameToBot, where);
    }
    if (bMemberClientIdMapChanged) {
        emit memberClientIdMapChanged(targetClient, m_memberClientIdToBot, where);
    }
    if (bMemberUserNameMapChanged) {
        emit memberUserNameMapChanged(targetClient, m_memberUserNameToBot, where);
    }

    // 5. 清理底层的 Client 映射
    if (bot->client) {
        QWriteLocker locker(&m_ownerClientMapLock);
        auto itC2C = m_ownerClientIdToClient.begin();
        while (itC2C != m_ownerClientIdToClient.end()) {
            if (itC2C.value() == bot->client) itC2C = m_ownerClientIdToClient.erase(itC2C);
            else ++itC2C;
        }
        auto itH2C = m_ownerHostNameToClient.begin();
        while (itH2C != m_ownerHostNameToClient.end()) {
            if (itH2C.value() == bot->client) itH2C = m_ownerHostNameToClient.erase(itH2C);
            else ++itH2C;
        }
        auto itR2C = m_ownerRoomNameToClient.begin();
        while (itR2C != m_ownerRoomNameToClient.end()) {
            if (itR2C.value() == bot->client) itR2C = m_ownerRoomNameToClient.erase(itR2C);
            else ++itR2C;
        }
    }
}

void BotManager::unregisterHostBotMapping(const QString &clientId, const QString &hostName, const QString &roomName, const QString &where, QPointer<Bot> expectedBot)
{
    LOG_BOT_FIND(QString("🔗 [清理映射] 房间: %1 | 房主: %2 | 房主客户端: %3 | 来源: %4").arg(roomName, hostName, clientId, where));

    bool clientIdMapChanged = false;
    bool bOwnerHostNameMapChanged = false;
    bool bMemberClientIdMapChanged = false;
    bool bMemberUserNameMapChanged = false;
    Client *targetClient = expectedBot ? expectedBot->client : nullptr;

    // 在抹去前预先提取目标 Client 指针
    if (!targetClient && !hostName.isEmpty()) {
        QReadLocker locker(&m_botMapLock);
        QPointer<Bot> bot = m_ownerHostNameToBot.value(hostName.toLower(), nullptr);
        if (bot) {
            targetClient = bot->client;
        }
    }
    if (!targetClient && !clientId.isEmpty()) {
        QReadLocker locker(&m_ownerClientMapLock);
        targetClient = m_ownerClientIdToClient.value(clientId.toLower(), nullptr);
    }

    // 1. 清理 ClientId 映射（若提供 expectedBot 则 compare-and-remove）
    if (!clientId.isEmpty()) {
        QWriteLocker locker(&m_botMapLock);
        auto itOwner = m_ownerClientIdToBot.find(clientId);
        if (itOwner != m_ownerClientIdToBot.end() && (!expectedBot || itOwner.value() == expectedBot)) {
            m_ownerClientIdToBot.erase(itOwner);
            clientIdMapChanged = true;
            LOG_BOT_FIND(QString("│   ├─ 🆔 移除房主客户端: %1 -> ✅ 成功").arg(clientId));
        } else {
            LOG_BOT_FIND(QString("│   ├─ 🆔 移除房主客户端: %1 -> ⚪ 无需清理").arg(clientId));
        }

        auto itMember = m_memberClientIdToBot.find(clientId);
        if (itMember != m_memberClientIdToBot.end() && (!expectedBot || itMember.value() == expectedBot)) {
            m_memberClientIdToBot.erase(itMember);
            bMemberClientIdMapChanged = true;
            LOG_BOT_FIND(QString("│   ├─ 🆔 移除成员客户端: %1 -> ✅ 成功").arg(clientId));
        } else {
            LOG_BOT_FIND(QString("│   ├─ 🆔 移除成员客户端: %1 -> ⚪ 无需清理").arg(clientId));
        }
    } else {
        LOG_BOT_FIND("│   ├─ 🆔 客户端为空，跳过映射清理");
    }

    // 2. 清理房主名称映射（compare-and-remove）
    if (!hostName.isEmpty()) {
        QString lowerName = hostName.toLower();
        {
            QWriteLocker locker(&m_botMapLock);
            auto itHost = m_ownerHostNameToBot.find(lowerName);
            if (itHost != m_ownerHostNameToBot.end() && (!expectedBot || itHost.value() == expectedBot)) {
                m_ownerHostNameToBot.erase(itHost);
                bOwnerHostNameMapChanged = true;
                LOG_BOT_FIND(QString("│   ├─ 👤 移除房主名: %1 -> ✅ 成功").arg(lowerName));
            } else {
                LOG_BOT_FIND(QString("│   ├─ 👤 移除房主名: %1 -> ⚪ 无需清理").arg(lowerName));
            }

            auto itMemberUser = m_memberUserNameToBot.find(lowerName);
            if (itMemberUser != m_memberUserNameToBot.end() && (!expectedBot || itMemberUser.value() == expectedBot)) {
                m_memberUserNameToBot.erase(itMemberUser);
                bMemberUserNameMapChanged = true;
                LOG_BOT_FIND(QString("│   ├─ 👤 移除成员用户名: %1 -> ✅ 成功").arg(lowerName));
            } else {
                LOG_BOT_FIND(QString("│   ├─ 👤 移除成员用户名: %1 -> ⚪ 无需清理").arg(lowerName));
            }
        }
    } else {
        LOG_BOT_FIND("│   ├─ 👤 房主名为空，跳过映射清理");
    }

    // 3. 清理房间映射（compare-and-remove）
    if (!roomName.isEmpty()) {
        QString lowerRoom = roomName.toLower();
        QWriteLocker locker(&m_botMapLock);
        auto itRoom = m_roomNameToBot.find(lowerRoom);
        if (itRoom != m_roomNameToBot.end() && (!expectedBot || itRoom.value() == expectedBot)) {
            m_roomNameToBot.erase(itRoom);
            LOG_BOT_FIND(QString("│   └─ 🏠 移除房间名: %1 -> ✅ 成功").arg(lowerRoom));
        } else {
            LOG_BOT_FIND(QString("│   └─ 🏠 移除房间名: %1 -> ⚪ 无需清理").arg(lowerRoom));
        }
    } else {
        LOG_BOT_FIND("│   └─ 🏠 房间名为空，跳过映射清理");
    }

    // 锁释放后发射信号
    if (clientIdMapChanged) {
        emit ownerClientIdMapChanged(targetClient, m_ownerClientIdToBot, where);
    }
    if (bOwnerHostNameMapChanged) {
        emit ownerHostNameMapChanged(targetClient, m_ownerHostNameToBot, where);
    }
    if (bMemberClientIdMapChanged) {
        emit memberClientIdMapChanged(targetClient, m_memberClientIdToBot, where);
    }
    if (bMemberUserNameMapChanged) {
        emit memberUserNameMapChanged(targetClient, m_memberUserNameToBot, where);
    }

    unregisterHostClientMapping(clientId, hostName, roomName, expectedBot ? expectedBot->client : nullptr);
}

void BotManager::registerHostClientMapping(const QString &clientId, const QString &hostName, const QString &roomName, Client *client)
{
    LOG_BOT_FIND("🔗 [注册映射]");

    // 防御空指针拦截
    if (!client) {
        LOG_BOT_FIND("│   └─ ❌ 客户端指针为空，终止注册");
        return;
    }

    QString ptrStr = QString("0x%1").arg(QString::number(reinterpret_cast<quintptr>(client), 16).toUpper());
    LOG_BOT_FIND(QString("│   ├─ 👉 Client: %1").arg(ptrStr));

    QWriteLocker locker(&m_ownerClientMapLock);

    // 1. 映射 ClientId
    if (!clientId.isEmpty()) {
        m_ownerClientIdToClient.insert(clientId.toLower(), client);
        LOG_BOT_FIND(QString("│   ├─ 🆔 房主客户端: %1 -> ✅ 成功").arg(clientId));
    } else {
        LOG_BOT_FIND("│   ├─ 🆔 房主客户端为空，跳过映射");
    }

    // 2. 映射房主名
    if (!hostName.isEmpty()) {
        m_ownerHostNameToClient.insert(hostName.toLower(), client);
        LOG_BOT_FIND(QString("│   ├─ 👤 映射房主名:   %1 -> ✅ 成功").arg(hostName));
    } else {
        LOG_BOT_FIND("│   ├─ 👤 房主名为空，跳过映射");
    }

    // 3. 映射房间名
    if (!roomName.isEmpty()) {
        m_ownerRoomNameToClient.insert(roomName.toLower(), client);
        LOG_BOT_FIND(QString("│   └─ 🏠 映射房间名:   %1 -> ✅ 成功").arg(roomName));
    } else {
        LOG_BOT_FIND("│   └─ 🏠 房间名为空，跳过映射");
    }
}

void BotManager::unregisterHostClientMapping(const QString &clientId, const QString &hostName, const QString &roomName, Client *expectedClient)
{
    LOG_BOT_FIND("🔗 [清理映射]");

    QWriteLocker locker(&m_ownerClientMapLock);

    // 1. 清理 ClientId 映射（若提供 expectedClient 则 compare-and-remove）
    if (!clientId.isEmpty()) {
        auto it = m_ownerClientIdToClient.find(clientId.toLower());
        bool ok = false;
        if (it != m_ownerClientIdToClient.end() && (!expectedClient || it.value() == expectedClient)) {
            m_ownerClientIdToClient.erase(it);
            ok = true;
        }
        LOG_BOT_FIND(QString("│   ├─ 🆔 移除房主客户端: %1 -> %2").arg(clientId, ok ? "✅ 成功" : "⚪ 无需清理"));
    } else {
        LOG_BOT_FIND("│   ├─ 🆔 房主客户端为空，跳过清理");
    }

    // 2. 清理房主名映射（compare-and-remove）
    if (!hostName.isEmpty()) {
        auto it = m_ownerHostNameToClient.find(hostName.toLower());
        bool ok = false;
        if (it != m_ownerHostNameToClient.end() && (!expectedClient || it.value() == expectedClient)) {
            m_ownerHostNameToClient.erase(it);
            ok = true;
        }
        LOG_BOT_FIND(QString("│   ├─ 👤 移除房主名:   %1 -> %2").arg(hostName, ok ? "✅ 成功" : "⚪ 无需清理"));
    } else {
        LOG_BOT_FIND("│   ├─ 👤 房主名为空，跳过清理");
    }

    // 3. 清理房间名映射（compare-and-remove）
    if (!roomName.isEmpty()) {
        auto it = m_ownerRoomNameToClient.find(roomName.toLower());
        bool ok = false;
        if (it != m_ownerRoomNameToClient.end() && (!expectedClient || it.value() == expectedClient)) {
            m_ownerRoomNameToClient.erase(it);
            ok = true;
        }
        LOG_BOT_FIND(QString("│   └─ 🏠 移除房间名:   %1 -> %2").arg(roomName, ok ? "✅ 成功" : "⚪ 无需清理"));
    } else {
        LOG_BOT_FIND("│   └─ 🏠 房间名为空，跳过清理");
    }
}

Client *BotManager::getClientByRoomOrHost(const QString &roomName, const QString &hostName, bool &foundByRoom)
{
    QReadLocker locker(&m_ownerClientMapLock);

    QString lowerRoom = roomName.toLower();
    QString lowerHost = hostName.toLower();

    // 1. 优先通过房间名查找
    Client *client = m_ownerRoomNameToClient.value(lowerRoom, nullptr);
    if (client) {
        foundByRoom = true;
        return client;
    }

    // 2. 备用：通过房主名查找
    foundByRoom = false;
    client = m_ownerHostNameToClient.value(lowerHost, nullptr);
    if (client) {
        return client;
    }

    // 3. 两次查找均失败：打印内存 Map 镜像以便排查问题
    LOG_WARNING(QString("🔍 [查找失败] 搜寻目标 -> 房间名: [%1] (长度:%2) | 房主名: [%3] (长度:%4)")
                    .arg(lowerRoom).arg(lowerRoom.length())
                    .arg(lowerHost).arg(lowerHost.length()));

    LOG_WARNING(QString("  ├─ 📸 [m_ownerRoomNameToClient 镜像] 当前条目数: %1").arg(m_ownerRoomNameToClient.size()));
    for (auto it = m_ownerRoomNameToClient.constBegin(); it != m_ownerRoomNameToClient.constEnd(); ++it) {
        LOG_WARNING(QString("  │ │   ├─ Key: [%1] (长度:%2) -> Client: 0x%3")
                        .arg(it.key())
                        .arg(it.key().length())
                        .arg(QString::number(reinterpret_cast<quintptr>(it.value()), 16).toUpper()));
    }

    // 打印 m_ownerHostNameToClient 镜像
    LOG_WARNING(QString("  └─ 📸 [m_ownerHostNameToClient 镜像] 当前条目数: %1").arg(m_ownerHostNameToClient.size()));
    for (auto it = m_ownerHostNameToClient.constBegin(); it != m_ownerHostNameToClient.constEnd(); ++it) {
        LOG_WARNING(QString(" │   ├─ Key: [%1] (长度:%2) -> Client: 0x%3")
                        .arg(it.key())
                        .arg(it.key().length())
                        .arg(QString::number(reinterpret_cast<quintptr>(it.value()), 16).toUpper()));
    }

    return nullptr;
}

void BotManager::setControlPort(const quint16 port)
{
    m_controlPort = port;
    emit controlPortChanged(port);
}

bool BotManager::isRoomExist(const QString &roomName)
{
    if (roomName.isEmpty()) return false;

    QString lowerName = roomName.toLower();

    if (!m_roomNameToBot.contains(lowerName)) {
        return false;
    }

    QPointer<Bot> bot = m_roomNameToBot.value(lowerName);
    quint64 now = QDateTime::currentMSecsSinceEpoch();

    if (isGhostRoom(bot, lowerName, now)) {
        LOG_BOT_CHECK(QString("   🧹 [延迟清理] 发现房间名 [%1] 的映射已失效 (Bot状态: %2)，正在自动移除...")
                          .arg(lowerName, bot ? Bot::botStateToString(bot->state) : "空"));

        // 1. 移除活跃房间映射
        m_roomNameToBot.remove(lowerName);

        // 2. 同步注销该 Bot 关联的其余索引
        if (bot) {
            unregisterHostBotMapping(bot, "isRoomExist-GhostRoom");
            LOG_BOT_FIND(QString("   🧹 [映射移除] 发现房间名 [%1] 的映射已失效 (Bot状态: %2)，正在自动移除...")
                             .arg(lowerName, bot ? Bot::botStateToString(bot->state) : "空"));
        }

        return false;
    }

    return true;
}

bool BotManager::isGhostBot(QPointer<Bot> bot, quint64 now) const
{
    // 1. 指针已析构/为空，必定是幽灵
    if (!bot) return true;

    // 2. 物理连接已断开，但依然存在于活跃/工作表中的幽灵
    if (bot->state == BotState::Disconnected) {
        return true;
    }

    // 3. 已经在 Idle（空闲）状态，但身上残留了旧房间/旧房主信息的脏数据幽灵
    if (bot->state == BotState::Idle) {
        if (!bot->gameCreateInfo.clientId.isEmpty() ||
            !bot->gameCreateInfo.roomName.isEmpty() ||
            !bot->gameCreateInfo.hostName.isEmpty())
        {
            return true;
        }
    }

    // 4. Creating（创建中）超时幽灵（超过 15 秒仍未完成建房）
    if (bot->state == BotState::Creating) {
        quint64 createStartTime = 0;
        if (bot->pendingTask.hasTask) {
            createStartTime = bot->pendingTask.requestTime;
        } else {
            createStartTime = bot->gameCreateInfo.createTime;
        }
        const quint64 CREATING_TIMEOUT_MS = 15000;

        // 时间戳有效且超时；若时间戳丢失(0)但状态处于Creating，视情况设定保护或判定为幽灵
        if (createStartTime > 0 && (now - createStartTime > CREATING_TIMEOUT_MS)) {
            return true;
        }
    }

    // 5. Finishing（解散中）超时幽灵（超过 20 秒仍未完成清理）
    if (bot->state == BotState::Finishing && !bot->pendingTask.hasTask) {
        const quint64 FINISHING_TIMEOUT_MS = 20000;
        if (bot->finishingStartTime > 0 && (now - bot->finishingStartTime > FINISHING_TIMEOUT_MS)) {
            return true;
        }
    }

    return false;
}

bool BotManager::isGhostRoom(QPointer<Bot> bot, const QString &mappedName, quint64 now) const
{
    // 1. 宿主 Bot 已不存在，或者 Bot 本身已经判定为幽灵 Bot
    if (!bot || isGhostBot(bot, now)) {
        return true;
    }

    // 2. Bot 不在任何正常业务的进行中状态
    if (!bot->isUnderway()) {
        return true;
    }

    // 3. 保护期判定：如果在 Creating 正常时间窗口内（未超时）且正在挂起任务，允许信息暂时为空
    if (bot->state == BotState::Creating && bot->pendingTask.hasTask) {
        return false;
    }

    // 4. 关键信息缺失校验
    if (bot->gameCreateInfo.clientId.isEmpty() ||
        bot->gameCreateInfo.hostName.isEmpty() ||
        bot->gameCreateInfo.roomName.isEmpty())
    {
        return true;
    }

    // 5. 校验映射键与实际绑定的房名是否一致（大小写不敏感）
    return bot->gameCreateInfo.roomName.compare(mappedName, Qt::CaseInsensitive) != 0;
}

void BotManager::cleanupGhostBots()
{
    quint64 now = QDateTime::currentMSecsSinceEpoch();

    // A. 扫描所有机器人：清理 Disconnected 异常残留
    for (const QPointer<Bot> &bot : qAsConst(m_bots)) {
        if (!bot) continue;

        if (bot->state == BotState::Disconnected) {
            unregisterHostBotMapping(bot, "cleanupGhostBots-Disconnected");
            LOG_BOT_FIND(QString("🧹 [移除映射] Bot-%1 (状态: %2) 当前已经断开连接！")
                             .arg(bot->id).arg(bot->botStateToString(bot->state)));
            if (!bot->gameCreateInfo.clientId.isEmpty() || !bot->gameCreateInfo.roomName.isEmpty()) {
                emit resetGameCreateInfo(bot);
            }
        }
    }

    // B. 扫描 BusyBots：清理 Creating / Finishing 超时死锁
    const auto busyCopy = m_busyBots;
    for (const QPointer<Bot> &bot : busyCopy) {
        if (!bot) continue;

        if (!isGhostBot(bot, now)) {
            continue;
        }

        // 走到这里说明该 Busy Bot 属于超时幽灵：
        LOG_BOT_CHECK(QString("👻 [幽灵清理] Bot-%1 (状态: %2) 触发超时解脱！")
                          .arg(bot->id).arg(bot->botStateToString(bot->state)));

        // 1. 如果是 Creating 挂起的申请人，下发建房超时错误包
        if (bot->state == BotState::Creating) {
            QString notifyClientId;
            if (bot->pendingTask.hasTask) {
                notifyClientId = bot->pendingTask.clientId;
            } else {
                notifyClientId = bot->gameCreateInfo.clientId;
            }
            if (!notifyClientId.isEmpty() && NetManager::instance()) {
                NetManager::instance()->sendMessageToClient(notifyClientId, S_C_ERROR, ERR_TASK_TIMEOUT, 0,
                                                            makeErrorTraceTag(Flag_Unknown, "busy-bot-timeout"));
                NetManager::instance()->unlockPlayerCreating(notifyClientId, PlayerState::Lobby);
            }
        }

        // 2. 解除全局映射并重置创建信息
        unregisterHostBotMapping(bot, "cleanupGhostBots-BusyTimeout");
        LOG_BOT_FIND(QString("👻 [映射清理] Bot-%1 (状态: %2) 在当前繁忙池处于幽灵状态！")
                         .arg(bot->id).arg(bot->botStateToString(bot->state)));
        emit resetGameCreateInfo(bot);

        // 3. 强制重置游戏逻辑并踢回 Idle
        LOG_CMD_CANCEL("🤖 [BotManager] 幽灵 Bot 强制回收清理");
        emit resetGame(bot, false, "幽灵Bot超时强制重置", true);
        emit setIdle(bot);
    }

    // C. 扫描 IdleBots：清理已空闲但残留旧数据的脏数据幽灵
    const auto idleCopy = m_idleBots;
    for (const QPointer<Bot> &bot : idleCopy) {
        if (!bot) continue;

        if (isGhostBot(bot, now)) {
            LOG_BOT_CHECK(QString("🧹 [状态纠错] Bot-%1 已是 Idle 但残留房间映射 [%2]，清理残留数据。")
                              .arg(bot->id)
                              .arg(bot->gameCreateInfo.roomName));

            unregisterHostBotMapping(bot, "cleanupGhostBots-IdleDirtyData");
            LOG_BOT_FIND(QString("👻 [映射清理] Bot-%1 (状态: %2) 在当前空闲池处于幽灵状态！")
                             .arg(bot->id).arg(bot->botStateToString(bot->state)));
            emit resetGameCreateInfo(bot);
        }
    }
}

void BotManager::cleanupGhostRooms()
{
    quint64 now = QDateTime::currentMSecsSinceEpoch();
    int count = 0;
    auto it = m_roomNameToBot.begin();

    while (it != m_roomNameToBot.end()) {
        QPointer<Bot> bot = it.value();
        QString roomKey = it.key();

        if (isGhostRoom(bot, roomKey, now)) {
            LOG_BOT_CHECK(QString("🧹 移除失效房名映射: [%1] -> Bot: %2 (状态: %3)")
                              .arg(roomKey,
                                   bot ? bot->userName : "Null",
                                   bot ? bot->botStateToString(bot->state) : "N/A"));

            // 1. 从房间字典中抹去
            it = m_roomNameToBot.erase(it);
            count++;

            // 2. 同步清理该 Bot 关联的其他反向索引
            if (bot) {
                unregisterHostBotMapping(bot, "cleanupGhostRooms");
                LOG_BOT_FIND(QString("🧹 [移除映射] Key: %1 -> Bot: %2 (状态: %3)")
                                 .arg(roomKey, bot ? bot->userName : "Null", bot ? bot->botStateToString(bot->state) : "N/A"));

                QString ghostHostId = bot->gameCreateInfo.clientId;
                if (!ghostHostId.isEmpty() && NetManager::instance()) {
                    NetManager::instance()->unlockPlayerCreating(ghostHostId, PlayerState::Lobby);
                }
            }
        } else {
            ++it;
        }
    }

    if (count > 0) {
        LOG_BOT_CHECK(QString("   ✅ 房间映射表整理完成，共移除 %1 条幽灵映射").arg(count));
    }
}

QPointer<Bot> BotManager::cleanupUserGhostSession(const QString &clientId, const QString &userName, const quint8 flag)
{
    QPointer<Bot> existingBot = findBotByMemberClientId(clientId, false);
    if (!existingBot && !userName.isEmpty()) {
        existingBot = findBotByMemberUserName(userName, false);
    }

    if (!checkBotClient(existingBot, "Cleanup User Ghost Session")) return nullptr;

    // 1. 如果机器人正在启动、游戏中、或者正常在房间等待 (Waiting / Reserved)
    // 说明玩家就是在正规流程的房间里，绝对不是幽灵连接！不能清理！
    bool isInActiveRoom = (existingBot->state == BotState::Started ||
                           existingBot->state == BotState::Starting ||
                           existingBot->state == BotState::Waiting ||
                           existingBot->state == BotState::Reserved);

    if (isInActiveRoom) {
        LOG_INFO(QString("ℹ [跳过清理] 玩家 %1 处于活跃房间中 (Bot-%2, 状态: %3)")
                     .arg(userName).arg(existingBot->id).arg(existingBot->botStateToString(existingBot->state)));
        return existingBot;
    }

    // 2. 只有当 Bot 自身处于异常/断开/未定义状态，且玩家客户端状态为 0 时，才判定为残留幽灵并回收
    if (flag == 0) {
        LOG_BOT_CHECK(QString("👻 [幽灵清理] 检测到玩家 %1 的残留孤儿会话 (Bot-%2, State:%3)，执行强制重置")
                          .arg(userName).arg(existingBot->id).arg(existingBot->botStateToString(existingBot->state)));
        unregisterHostBotMapping(clientId, userName, "", "cleanupUserGhostSession", existingBot);

        if (existingBot->client) {
            LOG_CMD_LEAVE(QString("🔌 [触发断开] 来源: cleanupUserGhostSession"));
            LOG_CMD_LEAVE(QString("│   ├─ 🤖 目标机器人 : Bot-%1 (%2)").arg(existingBot->id).arg(existingBot->userName));
            LOG_CMD_LEAVE(QString("│   ├─ 👤 目标玩家名 : [%1]").arg(userName.isEmpty() ? "空" : userName));
            LOG_CMD_LEAVE(QString("│   ├─ 🆔 客户端ID   : [%1]").arg(clientId.isEmpty() ? "空" : clientId));
            LOG_CMD_LEAVE(QString("│   ├─ 📊 客户端状态 : %1").arg(flag));
            LOG_CMD_LEAVE(QString("│   └─ 🚀 执行动作   : 发射 disconnectPlayer 信号断开该玩家连接"));

            emit disconnectPlayer(existingBot->client, clientId, 0, userName, Flag_GhostSession);
        }
        return nullptr;
    }

    return existingBot;
}

QPointer<Bot> BotManager::findBotByRoomName(const QString &roomName, const bool onlyOccupied)
{
    // 1. 非空检查
    if (roomName.isEmpty()) {
        LOG_BOT_FIND("❌ [查找失败] 传入的房间名称为空字符串");
        return nullptr;
    }

    QString lowerName = roomName.toLower();
    QReadLocker locker(&m_botMapLock);

    QPointer<Bot> bot = m_roomNameToBot.value(lowerName, nullptr);
    if (bot) {
        quint64 now = QDateTime::currentMSecsSinceEpoch();

        // 2. 幽灵房间过滤
        if (isGhostRoom(bot, lowerName, now)) {
            LOG_BOT_FIND(QString("❌ [查找失败] 命中 Bot-%1，但房间 [%2] 属于残留幽灵房间 (Bot状态: %3)")
                             .arg(bot->id)
                             .arg(roomName, Bot::botStateToString(bot->state)));
            return nullptr;
        }

        // 3. 占用状态过滤
        bool occupied = bot->isOccupied();
        if (onlyOccupied && !occupied) {
            LOG_BOT_FIND(QString("❌ [查找失败] 命中 Bot-%1 (房间: [%2])，但处于非占用/空闲状态 (onlyOccupied=True)")
                             .arg(bot->id)
                             .arg(roomName));
            return nullptr;
        }

        // 查找成功
        return bot;
    }

    // 4. 未找到映射记录
    LOG_BOT_FIND(QString("❌ [查找失败] m_roomNameToBot 表中未找到房间 [%1] 的映射记录").arg(roomName));
    return nullptr;
}

QPointer<Bot> BotManager::findBotByHostName(const QString &hostName, const bool onlyOccupied)
{
    // 1. 非空检查
    if (hostName.isEmpty()) {
        LOG_BOT_FIND("❌ [查找失败] 传入的房主名称为空字符串");
        return nullptr;
    }

    QString lowerName = hostName.toLower();
    QReadLocker locker(&m_botMapLock);

    // 2. 查询房主映射表
    QPointer<Bot> bot = m_ownerHostNameToBot.value(lowerName, nullptr);

    if (bot) {
        bool occupied   = bot->isOccupied();
        bool stateValid = !onlyOccupied || occupied;
        bool nameSet    = !bot->gameCreateInfo.roomName.isEmpty();
        bool hostSet    = !bot->gameCreateInfo.hostName.isEmpty();

        // 3. 元数据完整性校验
        if (!nameSet || !hostSet) {
            LOG_BOT_FIND(QString("❌ [查找失败] 命中 Bot-%1，但关键信息缺失 (roomName: [%2], hostName: [%3])")
                             .arg(bot->id).arg(bot->gameCreateInfo.roomName, bot->gameCreateInfo.hostName));
            return nullptr;
        }

        if (!stateValid) {
            LOG_BOT_FIND(QString("❌ [查找失败] 命中 Bot-%1，但当前处于空闲状态被过滤 (onlyOccupied=True)")
                             .arg(bot->id));
            return nullptr;
        }

        return bot;
    }

    LOG_BOT_FIND(QString("❌ [查找失败] m_ownerHostNameToBot 表中未找到房主 [%1] 的映射记录").arg(hostName));
    return nullptr;
}

QPointer<Bot> BotManager::getBotByBotUserName(const QString &userName, const bool onlyOccupied)
{
    // 1. 非空检查
    if (userName.isEmpty()) {
        LOG_BOT_FIND("❌ [查找失败] 传入的机器人账号为空字符串");
        return nullptr;
    }

    // 2. 遍历全局机器池
    for (const QPointer<Bot> &bot : qAsConst(m_bots)) {
        if (!bot) continue;

        // 机器人账号大小写不敏感匹配
        if (bot->userName.compare(userName, Qt::CaseInsensitive) == 0) {
            bool occupied   = bot->isOccupied();
            bool stateValid = !onlyOccupied || occupied;

            if (!stateValid) {
                LOG_BOT_FIND(QString("❌ [查找失败] 找到 Bot-%1 (%2)，但处于非占用/空闲状态 (onlyOccupied=True)")
                                 .arg(bot->id).arg(bot->userName));
                return nullptr;
            }

            return bot;
        }
    }

    LOG_BOT_FIND(QString("❌ [查找失败] 全局机器池中未找到账号为 [%1] 的机器人实例").arg(userName));
    return nullptr;
}

QPointer<Bot> BotManager::findBotByMemberClientId(const QString &clientId, const bool onlyOccupied)
{
    // 1. 空参数检查
    if (clientId.isEmpty()) {
        LOG_BOT_FIND("❌ [查找失败] 传入的 ClientId 为空字符串");
        return nullptr;
    }

    QReadLocker locker(&m_botMapLock);

    // 2. 先从全员成员表中查找，未命中则查房主表
    QPointer<Bot> bot = m_memberClientIdToBot.value(clientId, nullptr);
    if (!bot) {
        bot = m_ownerClientIdToBot.value(clientId, nullptr);
    }

    if (bot) {
        bool occupied = bot->isOccupied();
        if (onlyOccupied && !occupied) {
            LOG_BOT_FIND(QString("❌ [查找失败] 命中 Bot-%1，但当前处于非占用/空闲状态 (onlyOccupied=True)").arg(bot->id));
            return nullptr;
        }
        return bot;
    }

    LOG_BOT_FIND(QString("❌ [查找失败] 成员表中未找到 ClientId 为 [%1] 的记录").arg(clientId));
    return nullptr;
}

QPointer<Bot> BotManager::findBotByMemberUserName(const QString &userName, const bool onlyOccupied)
{
    // 1. 空参数检查
    if (userName.isEmpty()) {
        LOG_BOT_FIND("❌ [查找失败] 传入的 UserName 为空字符串");
        return nullptr;
    }

    QString lowerName = userName.toLower();
    QReadLocker locker(&m_botMapLock);

    // 2. 先从全员成员表中查找，未命中则查房主表
    QPointer<Bot> bot = m_memberUserNameToBot.value(lowerName, nullptr);
    if (!bot) {
        bot = m_ownerHostNameToBot.value(lowerName, nullptr);
    }

    if (bot) {
        bool occupied = bot->isOccupied();
        if (onlyOccupied && !occupied) {
            LOG_BOT_FIND(QString("❌ [查找失败] 命中 Bot-%1，但当前处于非占用/空闲状态 (onlyOccupied=True)").arg(bot->id));
            return nullptr;
        }
        return bot;
    }

    LOG_BOT_FIND(QString("❌ [查找失败] 成员表中未找到用户名 [%1] 的记录").arg(userName));
    return nullptr;
}

QPointer<Bot> BotManager::findBotByOwnerClientId(const QString &clientId, const bool onlyOccupied)
{
    // 1. 空参数检查
    if (clientId.isEmpty()) {
        LOG_BOT_FIND("❌ [查找失败] 传入的 ClientId 为空字符串");
        return nullptr;
    }

    QReadLocker locker(&m_botMapLock);

    // 2. 查房主表
    QPointer<Bot> bot = m_ownerClientIdToBot.value(clientId, nullptr);
    if (bot) {
        bool occupied = bot->isOccupied();
        if (onlyOccupied && !occupied) {
            LOG_BOT_FIND(QString("❌ [查找失败] 命中 Bot-%1，但处于非占用/空闲状态被过滤 (onlyOccupied=True)").arg(bot->id));
            return nullptr;
        }
        return bot;
    }

    LOG_BOT_FIND(QString("❌ [查找失败] m_ownerClientIdToBot 表中未找到 ClientId 为 [%1] 的房主记录").arg(clientId));
    return nullptr;
}

QPointer<Bot> BotManager::findBotByOwnerUserName(const QString &userName, const bool onlyOccupied)
{
    // 1. 空参数检查
    if (userName.isEmpty()) {
        LOG_BOT_FIND("❌ [查找失败] 传入的 UserName 为空字符串");
        return nullptr;
    }

    QString lowerName = userName.toLower();
    QReadLocker locker(&m_botMapLock);

    // 2. 查房主表
    QPointer<Bot> bot = m_ownerHostNameToBot.value(lowerName, nullptr);
    if (bot) {
        bool occupied = bot->isOccupied();
        if (onlyOccupied && !occupied) {
            LOG_BOT_FIND(QString("❌ [查找失败] 命中 Bot-%1，但处于非占用/空闲状态被过滤 (onlyOccupied=True)").arg(bot->id));
            return nullptr;
        }
        return bot;
    }

    LOG_BOT_FIND(QString("❌ [查找失败] m_ownerHostNameToBot 表中未找到房主名 [%1] 的记录").arg(userName));
    return nullptr;
}

QString BotManager::getClientIdFromSnapshot(const QString &roomName, const QString &userName)
{
    QString lowerRoom = roomName.toLower();
    if (!m_activeLaunchGames.contains(lowerRoom)) return "";

    return m_activeLaunchGames[lowerRoom].userToClientIdMap.value(userName.toLower(), "");
}

void BotManager::clearLaunchSnapshot(const QString &roomName)
{
    m_activeLaunchGames.remove(roomName.toLower());
}

void BotManager::handleStartWar3(const QString &clientId, const QString &userName, const QString &roomName)
{
    LOG_INFO(QString("🚀 [启动游戏] 路由转发 | ClientId: %1 | 房间: %2").arg(clientId, roomName));

    QPointer<Bot> bot = findBotByOwnerClientId(clientId);

    if (!bot) {
        LOG_WARNING(QString("│   ├─ ⚠ 首次查找失败: 未找到房主 ClientId (%1)，尝试使用 UserName (%2) 查找...").arg(clientId, userName));
        bot = findBotByOwnerUserName(userName);
    }

    if (!bot) {
        LOG_WARNING(QString("│   └─ ❌ 启动失败: 最终未找到房主 ClientId (%1) 或 UserName (%2) 关联的机器人，流程终止").arg(clientId, userName));
        return;
    }

    emit startGame(bot->client, clientId, userName, roomName, m_isRunningDebugMode);
}

void BotManager::handleReplaceSlot(const QString &clientId, const QString &userName)
{
    QPointer<Bot> bot = findBotByMemberClientId(clientId);
    if (!bot) bot = findBotByMemberUserName(userName);

    if (!checkBotClient(bot, "ReplaceSlot")) {
        LOG_WARNING(QString("│   └─ ❌ [替换拒绝] 找不到该玩家所在的活跃房间: %1").arg(userName));
        return;
    }

    LOG_INFO(QString("│   ├─ 🎯 命中机器人房间: %1，开始执行物理接管流程").arg(bot->userName));

    emit replaceSlot(bot->client, clientId, userName);
}

void BotManager::handleDesignatedAction(const QString &clientId, const QString &userName,  const quint8 actionId, const QString &data, const quint32 dataSize)
{
    Bot *bot = findBotByMemberClientId(clientId);
    if (!bot) bot = findBotByMemberUserName(userName);
    if (!checkBotClient(bot, "HandleDesignatedAction")) return;

    LOG_DESIGNATE_ACTION(QString("📥 收到指定动作"));
    LOG_DESIGNATE_ACTION(QString("├── 🤖 机器人-%1: %2").arg(bot->id).arg(bot->userName));
    LOG_DESIGNATE_ACTION(QString("├── 💻 客户端  : %1").arg(clientId));
    LOG_DESIGNATE_ACTION(QString("├── 👤 玩家名称 : %1").arg(userName));
    LOG_DESIGNATE_ACTION(QString("├── ⚙ 动作 ID : %1").arg(actionId));
    LOG_DESIGNATE_ACTION(QString("└── 📊 数据大小 : %1 字节").arg(dataSize));

    emit designatedAction(bot->client, clientId, userName, actionId, data, dataSize);
}

void BotManager::handleHostCommand(const QString &clientId, const QString &userName, const QString &text, const quint8 flag)
{
    LOG_CMD_HOST("🎮 [房间创建前验证]");

    // 0. 基础防御校验
    if (!NetManager::instance()) {
        LOG_ERROR("│   └─ ❌ 致命错误: NetManager 实例为空，拒绝处理建房指令");
        return;
    }

    if (clientId.isEmpty() || userName.isEmpty()) {
        LOG_ERROR("│   └─ ❌ 错误: 客户端标识或用户名为空");
        return;
    }

    // 1. 查找玩家是否已经关联了某个 Bot
    QPointer<Bot> existingBot = findBotByMemberClientId(clientId, false);
    if (!existingBot && !userName.isEmpty()) {
        existingBot = findBotByMemberUserName(userName, false);
    }

    // 2. 检查关联 Bot 是否处于占用/活跃状态
    bool isBotActive = false;
    if (existingBot && checkBotClient(existingBot, "HostCheck")) {
        if (existingBot->state == BotState::Waiting  ||
            existingBot->state == BotState::Reserved ||
            existingBot->state == BotState::Starting ||
            existingBot->state == BotState::Started)
        {
            isBotActive = true;
        }
    }

    if (isBotActive && existingBot->client) {
        LOG_CMD_HOST(QString("⏳ [线程委派] 发现疑似关联活跃 Bot-%1 (状态: %2)，正在发射信号委托工作线程异步核实槽位...")
                         .arg(existingBot->id).arg(Bot::botStateToString(existingBot->state)));

        // 等待子线程事件循环执行并回发结果
        emit checkPlayerInRoom(existingBot->client, clientId, userName, text, flag);
        return;
    }

    // 3. 若根本没有关联任何活跃 Bot，直接继续执行建房
    proceedWithHostCreation(clientId, userName, text, flag);
}

namespace {

QString takeRoomPasswordFromText(QString &textWithoutCommand)
{
    const int pipeIdx = textWithoutCommand.indexOf(QLatin1Char('|'));
    if (pipeIdx < 0) {
        return QString();
    }

    const QString passWord = textWithoutCommand.mid(pipeIdx + 1).trimmed();
    textWithoutCommand = textWithoutCommand.left(pipeIdx).trimmed();
    return passWord;
}

bool parseRoomModeAndName(const QString &rawText,
                          const QString &fallbackUserName,
                          QString &outMode,
                          QString &outFinalRoomName,
                          QString &outPassWord,
                          QString *errorReason = nullptr)
{
    QString payload = rawText.trimmed();
    outPassWord = takeRoomPasswordFromText(payload);

    const QStringList parts = payload.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.size() < 2) {
        if (errorReason) {
            *errorReason = QStringLiteral("参数不足 (正确用法: <模式> <房名>[|密码])");
        }
        return false;
    }

    static const QVector<QString> allowModels = {
        "ap", "cm", "rd", "sd", "ar", "xl", "aptb", "cmtb", "rdtb", "sdtb", "artb", "xltb", "solo",
        "ap83", "cm83", "rd83", "sd83", "ar83", "xl83", "solo83", "ap83tb", "cm83tb", "rd83tb", "sd83tb", "ar83tb", "xl83tb"
    };

    const QString mapModel = parts[0].toLower();
    if (!allowModels.contains(mapModel)) {
        if (errorReason) {
            *errorReason = QStringLiteral("不支持的地图模式 [%1]").arg(mapModel);
        }
        return false;
    }

    QString baseName = parts.mid(1).join(QLatin1Char(' ')).trimmed();
    if (baseName.isEmpty()) {
        baseName = QStringLiteral("%1's Game").arg(fallbackUserName);
    }
    if (baseName.contains(QLatin1Char('|'))) {
        if (errorReason) {
            *errorReason = QStringLiteral("房间名不能包含 | 字符");
        }
        return false;
    }

    const QString displayMode = mapModel.toUpper();
    const QString prefix = QStringLiteral("[%1] ").arg(displayMode);
    const int maxBytes = 31;
    const int availableBytes = maxBytes - prefix.toUtf8().size();
    QByteArray nameBytes = baseName.toUtf8();
    if (nameBytes.size() > availableBytes) {
        nameBytes = nameBytes.left(availableBytes);
        while (nameBytes.size() > 0) {
            const QString tryStr = QString::fromUtf8(nameBytes);
            if (tryStr.toUtf8().size() == nameBytes.size() && !tryStr.contains(QChar::ReplacementCharacter)) {
                break;
            }
            nameBytes.chop(1);
        }
    }

    outMode = displayMode;
    outFinalRoomName = prefix + QString::fromUtf8(nameBytes);
    return true;
}

} // namespace

void BotManager::proceedWithHostCreation(const QString &clientId, const QString &userName, const QString &text, quint8 flag)
{
    // --- 1. 状态自愈：如果玩家被标记为非 Lobby 状态，自愈为 Lobby ---
    PlayerInfo playerInfo;
    if (NetManager::instance()->getPlayerInfoByClientId(clientId, playerInfo)) {
        if (playerInfo.state != PlayerState::Lobby) {
            LOG_PLAYER_STATE(QString("🩹 [自动纠错] 检测到玩家 %1 | 客户端: %2 | 决策: 不在任何活跃房间，强制自愈状态 %3 -> Lobby")
                                 .arg(userName, clientId, NetManager::playerStateToString(playerInfo.state)));
            NetManager::instance()->unlockPlayerCreating(clientId, PlayerState::Lobby);
        }
    }

    // --- 2. 建房冷却 ---
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    static QHash<QString, qint64> s_hostCooldowns;
    const qint64 HOST_COOLDOWN_MS = 2000;

    if (s_hostCooldowns.contains(clientId)) {
        qint64 lastTime = s_hostCooldowns.value(clientId);
        if (now - lastTime < HOST_COOLDOWN_MS) {
            quint32 remaining = static_cast<quint32>(HOST_COOLDOWN_MS - (now - lastTime));
            LOG_WARNING(QString("│   └─ ⏳ [建房冷却] 玩家 %1 触发 /host 冷却，剩余 %2 ms").arg(userName).arg(remaining));
            NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_COOLDOWN, remaining,
                                                        makeErrorTraceTag(flag, "/host"));
            return;
        }
    }

    // --- 3. 原子并发锁 ---
    if (!NetManager::instance()->lockPlayerCreating(clientId, 2000, 12000)) {
        LOG_WARNING(QString("│   └─ 🚫 [建房拦截] 玩家 %1 正在创建房间中，请勿重复点击").arg(userName));
        NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_COOLDOWN, 0,
                                                    makeErrorTraceTag(flag, "/host"));
        return;
    }

    auto abortHostCommand = [&](quint8 errorCode, const QString &reason) {
        LOG_ERROR(QString("│   └─ ❌ 建房终止: %1").arg(reason));
        NetManager::instance()->unlockPlayerCreating(clientId, PlayerState::Lobby);
        if (errorCode == ERR_PARAM_ERROR) {
            const quint64 errorTimestamp = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());
            NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, errorCode, errorTimestamp,
                                                        makeErrorTraceTag(flag, "/host", errorTimestamp));
        } else {
            NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, errorCode, 0,
                                                        makeErrorTraceTag(flag, "/host"));
        }
    };

    // --- 4. 游离状态幽灵清理 ---
    cleanupUserGhostSession(clientId, userName, flag);

    // --- 5. 参数解析与安全截断 ---
    QString displayMode;
    QString finalGameName;
    QString passWord;
    QString parseError;
    if (!parseRoomModeAndName(text, userName, displayMode, finalGameName, passWord, &parseError)) {
        const bool unsupportedMode = parseError.startsWith(QStringLiteral("不支持的地图模式"));
        abortHostCommand(unsupportedMode ? ERR_MAP_NOT_SUPPORTED : ERR_PARAM_ERROR, parseError);
        return;
    }

    const bool isSolo = displayMode.contains(QStringLiteral("solo"), Qt::CaseInsensitive);
    LOG_CMD_MAP(QString("🗺 [模式解析] 玩家: %1 | 提交模式: [%2]").arg(userName, displayMode.toLower()));
    LOG_CMD_HOST(QString("│   ├─ 🔍 解析成功: 模式[%1] | 房名[%2] | 密码[%3]")
                     .arg(displayMode, finalGameName, passWord.isEmpty() ? "无" : "有"));
    LOG_CMD_HOST(QString("│   ✅ 模式有效: %1 (是否为 Solo模式: %2)").arg(displayMode, isSolo ? "是" : "否"));
    LOG_CMD_HOST(QString("│   ├─ ✨ 最终房名: %1").arg(finalGameName));

    // 重名检查
    if (isRoomExist(finalGameName)) {
        abortHostCommand(ERR_GAME_NAME_EXISTS, QString("房间名 [%1] 已被占用").arg(finalGameName));
        return;
    }

    CommandInfo info;
    info.clientId = clientId;
    info.text = text.trimmed();
    info.timestamp = QDateTime::currentMSecsSinceEpoch();
    m_commandInfos.insert(userName, info);

    // --- 6. 分配机器人 ---
    LOG_CMD_HOST("│   ├─ 🚀 验证全部通过，正在尝试分配机器人...");
    if (selectBotAndCreateGame(clientId, userName, finalGameName, displayMode, From_Client, isSolo, passWord)) {
        s_hostCooldowns[clientId] = QDateTime::currentMSecsSinceEpoch();
        LOG_CMD_HOST("│   └─ 🎉 任务已提交: 机器人启动中 (玩家状态已安全锁定为 CreatingRoom)");
    } else {
        abortHostCommand(ERR_NO_BOTS_AVAILABLE, "资源不足，当前暂无可用空闲机器人");
    }
}

void BotManager::onBotProtectionTick(QPointer<Bot> bot, const quint8 remaining, const QStringList &clientIds)
{
    // 1. 基础指针校验日志
    if (!bot) {
        LOG_ERROR("❌ [倒计时广播] 中止：Bot 指针为空");
        return;
    }
    if (!NetManager::instance()) {
        LOG_ERROR(QString("❌ [倒计时广播] 中止：NetManager 未绑定 (Bot: %1)").arg(bot->userName));
        return;
    }

    QString roomName = bot->gameCreateInfo.roomName;
    quint64 tickTime = static_cast<quint64>(remaining);

    LOG_BOT_TIME(QString("📡 [Tick事件] Bot: %1 | 房间: %2 | 剩余: %3s | 目标数: %4")
                     .arg(bot->userName, roomName).arg(remaining).arg(clientIds.size()));

    // 2. 拦截空目标情况
    if (clientIds.isEmpty()) {
        if (tickTime % 10 == 0) {
            LOG_WARNING(QString("⚠ [倒计时广播] 房间 [%1] 当前没有可推送的客户端ID (可能玩家已断开)").arg(roomName));
        }
        return;
    }

    // 3. 执行分发
    int successCount = 0;
    for (const QString &clientId : qAsConst(clientIds)) {
        bool ok = NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_SYNC_PROTECTION_TIME, tickTime);
        if (ok) successCount++;
    }

    // 4. 关键点业务日志
    if (tickTime % 30 == 0 || tickTime <= 10) {
        LOG_BOT_TIME(QString("⏱ [独立同步] 房间: %1 | 剩余: %2s")
                         .arg(roomName).arg(tickTime));
        LOG_BOT_TIME(QString("│   └─ 🛰 状态: 已向 %1/%2 个终端下发权威时间包").arg(successCount).arg(clientIds.size()));
    }

    // 6. 异常状态检测
    if (successCount == 0 && !clientIds.isEmpty()) {
        LOG_ERROR(QString("🔥 [广播失败] 房间 [%1] 存在目标但物理下发全部失败！").arg(roomName));
    }
}

void BotManager::onBotLaunchSnapshotCaptured(QPointer<Bot> bot, const QString &roomName, const QHash<QString, QString> &userToClientIdMap)
{
    if (!checkBotClient(bot, "LaunchSnapshotCaptured")) return;
    LaunchSnapshot launchSnapshot;
    launchSnapshot.roomName = roomName;
    launchSnapshot.captureTime = QDateTime::currentMSecsSinceEpoch();
    launchSnapshot.userToClientIdMap = userToClientIdMap;
    m_activeLaunchGames.insert(roomName.toLower(), launchSnapshot);
    LOG_INFO(QString("📸 [镜像同步] 房间: %1 | 已锁定 %2 名成员").arg(roomName).arg(userToClientIdMap.size()));
}

void BotManager::onBotPlayerInRoomCheckCompleted(QPointer<Bot> bot, const QString &clientId, const QString &userName, const QString &text, quint8 flag, bool inRoom, const QString &roomName)
{
    LOG_CMD_HOST("┌─ 📬 [回执到达] 收到子线程返回的玩家状态核对结果");
    LOG_CMD_HOST(QString("│   ├─ 👤 玩家名: %1 | 客户端: %2").arg(userName, clientId));
    LOG_CMD_HOST(QString("│   ├─ 🤖 目标机器: Bot-%1 | 房间: [%2]").arg(bot ? QString::number(bot->id) : "空", roomName));
    LOG_CMD_HOST(QString("│   └─ 📊 核查结论: %1").arg(inRoom ? "真实在房中 (拦截)" : "不在槽位中 (判定为残留映射)"));

    if (inRoom) {
        LOG_WARNING(QString("│   └─ 🛡 [建房拦截] 经子线程物理槽位核查，玩家 %1 确实已在房间 [%2] 中，拒绝重复建房！")
                        .arg(userName, roomName));

        LOG_PLAYER_STATE(QString("🛡 [建房拦截] 玩家 %1 | 客户端: %2 | 决策: 在活跃房间 %3，状态保持")
                             .arg(userName, clientId, roomName));

        // 拦截并通知客户端
        NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_ALREADY_IN_ROOM, 0,
                                                    makeErrorTraceTag(flag, "/host"));
        if (bot && bot->client) {
            emit alreadyInGame(bot->client, clientId, userName);
        }
        return;
    }

    // 子线程证实玩家不在槽位里，说明映射表残留！
    LOG_WARNING(QString("🧹 [清理残留] 玩家 %1 实际已不在 Bot-%2 房间槽位中，立即注销脏映射并放行建房！")
                    .arg(userName, bot ? QString::number(bot->id) : "空"));

    unregisterHostBotMapping(clientId, userName, "", "onBotPlayerInRoomCheckCompleted-StaleCleanup", bot);

    // 线程安全地继续执行建房后续流程！
    proceedWithHostCreation(clientId, userName, text, flag);
}

void BotManager::onBotCooldownCheckCompleted(QPointer<Bot> bot, const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, const quint8 flag, const bool success)
{
    if (!checkBotClient(bot, "CooldownCheckCompleted")) return;

    Client *client = bot->client;

    if (success) {
        LOG_CMD_ALL(QString("│   ✅ 冷却状态: 正常"));
        LOG_CMD_ALL(QString("│   ├─ ℹ 报告状态: %1").arg(flag));

        // --- 1. 成员级别指令 ---
        if (command == "/ready" || command == "/unready") {
            bool isReady = (command == "/ready");
            LOG_CMD_READY(QString("│   └─ ⚙ 玩家请求变更准备状态: [%1] -> %2")
                              .arg(userName, isReady ? "未准备 -> 准备" : "准备 -> 未准备"));
            emit setReadyState(client, clientId, userName, isReady);
            return;
        }
        else if (command == "/leave") {
            CommandFlag commandFlag = static_cast<CommandFlag>(flag);
            bool isHost = bot->isOwner(clientId, userName);

            LOG_CMD_LEAVE("┌────────────────────────────────────────────────────────");
            LOG_CMD_LEAVE(QString("🚪 [收到离开请求] 玩家: %1 (CID: %2) | 房间: [%3]")
                              .arg(userName, clientId, roomName));
            LOG_CMD_LEAVE(QString("│   ├─ 身份判别 : %1").arg(isHost ? "👑 房间房主" : "👤 普通成员"));
            LOG_CMD_LEAVE(QString("│   ├─ 行为原因 : 0x%1 (Flag枚举值: %2)")
                              .arg(commandFlagToString(commandFlag), QString::number(commandFlag)));

            if (isHost) {
                const bool isGameLaunched =
                    (bot->state == BotState::Starting ||
                     bot->state == BotState::Loading ||
                     bot->state == BotState::Started);
                if (!isGameLaunched) {
                    // 游戏还未真正进入战斗画面，房主退出了（无论是因为点击退出，还是魔兽进程意外关闭）
                    LOG_CMD_LEAVE("│   ├─ 🚨 [房主防护触发] 房主在未开局状态下离线！");
                    LOG_CMD_LEAVE("│   └─ 🛑 策略决策: 坚决拒绝房主过户给其他玩家，立即执行全房间彻底解散！");
                    LOG_CMD_LEAVE("└────────────────────────────────────────────────────────");

                    // 1. 注销所有映射
                    unregisterHostBotMapping(clientId, userName, roomName, "onBotCooldownCheckCompleted-Hostleave", bot);

                    if (NetManager::instance()) {
                        NetManager::instance()->unlockPlayerCreating(clientId, PlayerState::Lobby);
                    }

                    // 2. 彻底解散房间回到大厅，防止玩家 B 篡位
                    emit unhost(bot, clientId, userName);
                    return;
                } else {
                    LOG_CMD_LEAVE("│   └─ ℹ 游戏已在战斗中，按正常离线流程处理");
                }
            }

            // 普通成员离开，正常断开
            LOG_CMD_LEAVE("│   └─ 🚀 普通成员请求离开，执行 disconnectPlayer");
            LOG_CMD_LEAVE("└────────────────────────────────────────────────────────");

            emit disconnectPlayer(client, clientId, 0, userName, Flag_UserLeft);
            return;
        }
        else if (command == "/swapself") {
            emit swapSelfSlot(client, clientId, userName);
            return;
        }
        else if (command == "/swap") {
            LOG_CMD_SWAP(QString("[命令] 玩家 %1 请求交换槽位 (/swap %2)").arg(userName, text));

            QStringList parts = text.split(" ", Qt::SkipEmptyParts);
            if (parts.size() < 2) {
                LOG_WARNING(QString("│   └─ ⚠ 参数错误: 格式不正确，收到参数: %1").arg(text));
                return;
            }

            int s1 = parts[0].toInt();
            int s2 = parts[1].toInt();

            emit swapSlots(client, clientId, userName, s1, s2);
            return;
        }
        else if (command == "/unhost") {
            CommandFlag commandFlag = static_cast<CommandFlag>(flag);
            bool isHost = bot->isOwner(clientId, userName);

            LOG_CMD_LEAVE("┌────────────────────────────────────────────────────────");
            LOG_CMD_LEAVE(QString("🚪 [收到解散请求] 玩家: %1 (CID: %2) | 房间: [%3]")
                              .arg(userName, clientId, roomName));
            LOG_CMD_LEAVE(QString("│   ├─ 身份判别 : %1").arg(isHost ? "👑 房间房主" : "👤 普通成员"));
            LOG_CMD_LEAVE(QString("│   ├─ 行为原因 : %1 (Flag: 0x%2)")
                              .arg(commandFlagToString(commandFlag), QString::number(commandFlag, 16).toUpper()));

            // 1. 基础权限拦截：非房主严禁解散他人房间
            if (!isHost) {
                LOG_CMD_LEAVE("│   └─ 🛑 权限拦截 : 非房主试图解散房间，直接拦截！");
                LOG_CMD_LEAVE("└────────────────────────────────────────────────────────");
                if (NetManager::instance()) {
                    NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_PERMISSION_DENIED, 0,
                                                                makeErrorTraceTag(flag, "/unhost"));
                }
                return;
            }

            // 2. 状态机深度安全拦截：游戏中、读条中、启动中绝对禁止解散
            PlayerState hostState = NetManager::instance() ? NetManager::instance()->getPlayerState(clientId) : PlayerState::Lobby;
            bool isBotInGame = (bot->state == BotState::Started || bot->state == BotState::Starting || bot->state == BotState::Loading);
            bool isPlayerInGame = (hostState == PlayerState::InGame || hostState == PlayerState::Loading || hostState == PlayerState::Starting);

            if (isBotInGame || isPlayerInGame) {
                QString stateDesc = QString("Bot状态: %1 | 房主状态: %2")
                                        .arg(Bot::botStateToString(bot->state), NetManager::playerStateToString(hostState));

                LOG_CMD_LEAVE(QString("│   ├─ 🚨 [安全拦截] 游戏已进入启动/战斗阶段，严禁解散！(%1)").arg(stateDesc));
                LOG_CMD_LEAVE("│   └─ 🛑 策略决策: 拒绝执行解散命令，保持房间与游戏正常运转");
                LOG_CMD_LEAVE("└────────────────────────────────────────────────────────");

                // 向平台客户端回执错误码
                if (NetManager::instance()) {
                    NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_GAME_STARTED, 0,
                                                                makeErrorTraceTag(flag, "/unhost"));
                }

                // 线程安全：发射信号通知 Client 子线程组装消息并发送魔兽聊天
                emit rejectUnhostWithNotice(bot->client, clientId, userName);
                return;
            }

            // 3. 拦截：如果 Bot 正处在建房排队申请阶段 (Creating)
            if (bot->state == BotState::Creating || hostState == PlayerState::CreatingRoom) {
                LOG_CMD_LEAVE("│   ├─ 🛑 [建房中断] 房主在建房初始化阶段点击取消，执行提前截断回收");
                LOG_CMD_LEAVE("└────────────────────────────────────────────────────────");

                unregisterHostBotMapping(clientId, userName, roomName, "onBotCooldownCheckCompleted-CancelCreating", bot);
                emit resetGame(bot, false, "建房流程中途取消", true);
                emit setIdle(bot);

                if (NetManager::instance()) {
                    NetManager::instance()->unlockPlayerCreating(clientId, PlayerState::Lobby);
                    NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_HOST_UNHOST_GAME);
                }
                return;
            }

            // 4. 正常解散流程（仅允许在 Waiting / Reserved 大厅等待阶段执行）
            LOG_CMD_LEAVE(QString("│   ├─ ✅ 状态校验通过: 房间处于大厅等候阶段，执行彻底解散 (/unhost)"));
            LOG_CMD_LEAVE("│   └─ 🚀 动作执行: 注销映射、通知全员退回大厅、复位机器人");
            LOG_CMD_LEAVE("└────────────────────────────────────────────────────────");

            // 收集当前房间内全员的 ClientId，确保全员状态自愈
            QStringList roomMembers;
            if (bot->client) {
                roomMembers = bot->client->getClientIdsInRoom();
            }
            if (!roomMembers.contains(clientId)) {
                roomMembers.append(clientId);
            }

            // 注销全局 Host 与 Bot 路由映射
            unregisterHostBotMapping(clientId, userName, roomName, "onBotCooldownCheckCompleted-Unhost", bot);

            // 通知全员退房并统一恢复大厅空闲态
            if (NetManager::instance()) {
                for (const QString &cid : qAsConst(roomMembers)) {
                    NetManager::instance()->sendMessageToClient(cid, S_C_MESSAGE, MSG_HOST_UNHOST_GAME);
                    NetManager::instance()->unlockPlayerCreating(cid, PlayerState::Lobby);
                }
            }

            // 驱动 Bot 退出房间、回到大厅频道
            emit unhost(bot, clientId, userName);
            return;
        }

        // --- 2. 房主/管理员权限校验 ---
        if (!bot->isOwner(clientId, userName)) {
            LOG_CMD_ALL(QString("│   └─ 🛑 拦截: 玩家 %1 试图执行管理指令 %2")
                            .arg(userName, command));
            emit rejectCommandWithNotice(client, clientId, command);
            return;
        }

        // --- 3. 房主级别指令 ---
        if (command == "/start") {
            LOG_CMD_START(QString("📬 [指令委派] 房主 %1 (客户端: %2) 请求启动游戏，正在推入事件队列...").arg(userName, clientId));
            emit startGame(bot->client, clientId, userName, roomName, m_isRunningDebugMode);
            return;
        }
        else if (command == "/rkick") {
            if (text.trimmed().isEmpty()) return;
            emit kickPlayer(bot->client, clientId, userName, text);
            return;
        }
        else if (command == "/rban" || command == "/close" || command == "/open" || command == "/hold" || command == "/comp") {
            // 添加电脑只在调试模式（本地联调 / 测试）开放，正式房间不允许（2026-11-25 用户：仅限调试模式或者测试模式）
            if (command == "/comp" && !m_isRunningDebugMode) {
                LOG_CMD_ALL(QString("│   └─ 🛑 拦截: 非调试模式不允许添加电脑 (%1 %2)").arg(command, text));
                emit rejectCommandWithNotice(client, clientId, command);
                return;
            }
            if (text.trimmed().isEmpty()) {
                LOG_CMD_ALL(QString("│   └─ ⚠ %1 缺少参数（槽位号 / 玩家名）").arg(command));
                return;
            }
            LOG_CMD_ALL(QString("│   └─ 🚪 房主 %1 槽位管理: %2 %3").arg(userName, command, text));
            emit roomSlotCommand(bot->client, clientId, userName, command, text);
            return;
        }
        else if (command == "/latency" || command == "/lat" || command == "/l") {
            if (!bot->isOwner(clientId, userName)) {
                LOG_CMD_LAT(QString("│   └─ 🛑 拦截: 玩家 %1 不是房主，不能执行 %2")
                                .arg(userName, command));
                emit rejectCommandWithNotice(client, clientId, command);
                return;
            }
            if (text.trimmed().isEmpty()) {
                LOG_CMD_LAT(QString("│   └─ 🔍 房主查询当前游戏延迟"));
                emit queryGameTickInterval(bot->client);
                return;
            }
            bool ok = false;
            const int value = text.toInt(&ok);
            if (!ok) {
                LOG_CMD_LAT(QString("│   └─ ⚠ 延迟参数无效: \"%1\"，允许范围 10-100 ms").arg(text));
            } else {
                const int applied = qBound(10, value, 100);
                if (applied != value) {
                    LOG_CMD_LAT(QString("│   └─ 🚀 请求 %1 ms 超出 10-100，按 %2 ms 生效").arg(value).arg(applied));
                } else {
                    LOG_CMD_LAT(QString("│   └─ 🚀 执行动作: 修改发包间隔为 %1 ms").arg(applied));
                }
                emit setGameTickInterval(bot->client, static_cast<quint16>(applied));
            }
        }
        else if (command == "/roomset") {
            QString displayMode;
            QString finalGameName;
            QString passWord;
            QString parseError;
            if (!parseRoomModeAndName(text, userName, displayMode, finalGameName, passWord, &parseError)) {
                LOG_WARNING(QString("│   └─ ❌ [/roomset] 参数错误: %1").arg(parseError));
                if (NetManager::instance()) {
                    NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_PARAM_ERROR, 0,
                                                                makeErrorTraceTag(flag, "/roomset"));
                }
                return;
            }

            if (bot->state == BotState::Starting ||
                bot->state == BotState::Loading ||
                bot->state == BotState::Started ||
                bot->state == BotState::Finishing) {
                LOG_WARNING(QString("│   └─ 🛑 [/roomset] 房间 [%1] 已进入启动/对局阶段，拒绝热更新").arg(bot->gameCreateInfo.roomName));
                if (NetManager::instance()) {
                    NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_GAME_STARTED, 0,
                                                                makeErrorTraceTag(flag, "/roomset"));
                }
                return;
            }

            const QString oldRoomName = bot->gameCreateInfo.roomName;
            const QString oldRoomKey = oldRoomName.trimmed().toLower();
            const QString newRoomKey = finalGameName.trimmed().toLower();
            if (oldRoomKey != newRoomKey && isRoomExist(finalGameName)) {
                LOG_WARNING(QString("│   └─ ❌ [/roomset] 目标房名 [%1] 已被占用").arg(finalGameName));
                if (NetManager::instance()) {
                    NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_GAME_NAME_EXISTS, 0,
                                                                makeErrorTraceTag(flag, "/roomset"));
                }
                return;
            }

            const bool isSolo = displayMode.contains(QStringLiteral("solo"), Qt::CaseInsensitive);
            bot->gameCreateInfo.roomName = finalGameName;
            bot->gameCreateInfo.passWord = passWord;
            bot->gameCreateInfo.gameMode = displayMode;
            bot->gameCreateInfo.isSolo = isSolo;

            {
                QWriteLocker locker(&m_botMapLock);
                if (!oldRoomKey.isEmpty() && oldRoomKey != newRoomKey) {
                    auto itOld = m_roomNameToBot.find(oldRoomKey);
                    if (itOld != m_roomNameToBot.end() && itOld.value() == bot) {
                        m_roomNameToBot.erase(itOld);
                    }
                }
                if (!newRoomKey.isEmpty()) {
                    m_roomNameToBot.insert(newRoomKey, bot);
                }
            }

            {
                QWriteLocker locker(&m_ownerClientMapLock);
                if (!oldRoomKey.isEmpty() && oldRoomKey != newRoomKey) {
                    auto itOldClient = m_ownerRoomNameToClient.find(oldRoomKey);
                    if (itOldClient != m_ownerRoomNameToClient.end() && itOldClient.value() == bot->client) {
                        m_ownerRoomNameToClient.erase(itOldClient);
                    }
                }
                if (!newRoomKey.isEmpty() && bot->client) {
                    m_ownerRoomNameToClient.insert(newRoomKey, bot->client);
                }
            }

            LOG_CMD_HOST(QString("♻ [/roomset] 房主 %1 热更新房间: [%2] -> [%3] | 模式=%4 | 密码=%5")
                             .arg(userName,
                                  oldRoomName.isEmpty() ? "<空>" : oldRoomName,
                                  finalGameName,
                                  displayMode,
                                  passWord.isEmpty() ? "无" : "有"));

            emit updateRoomSettings(bot->client, finalGameName, passWord, displayMode);

            if (NetManager::instance()) {
                const QByteArray encodedRoom = finalGameName.toUtf8().toBase64(
                            QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
                const QString roomTag = QStringLiteral("ROOM:%1").arg(QString::fromLatin1(encodedRoom));
                const quint64 hasPasswordFlag = passWord.isEmpty() ? 0 : 1;
                QStringList memberIds;
                if (bot->client) {
                    memberIds = bot->client->getClientIdsInRoom();
                }
                if (!memberIds.contains(clientId)) {
                    memberIds.append(clientId);
                }
                for (const QString &memberId : qAsConst(memberIds)) {
                    NetManager::instance()->sendMessageToClient(
                                memberId, S_C_MESSAGE, MSG_ROOM_SETTINGS_CHANGED, hasPasswordFlag, roomTag);
                }
            }
            return;
        }
        else {
            LOG_CMD_ALL(QString("│   └─ ❓ 未知命令: %1 (忽略)").arg(command));
        }
    } else {
        LOG_CMD_ALL(QString("│   └─ ❓ 冷却状态: 异常"));
    }
}

void BotManager::onBotClientSetupCompleted(QPointer<Bot> bot)
{
    if (!bot) return;
    if (!m_bots.contains(bot)) {
        m_bots.append(bot);
    }
    if (bot->client) {
        const bool connected = connect(
            bot->client, &Client::gameListResponse, this,
            [this, bot](const QStringList &roomNames, const quint32 responseCount, const bool authoritative) {
                onBotGameListResponse(bot, roomNames, responseCount, authoritative);
            },
            Qt::QueuedConnection);
        if (!connected) {
            LOG_CRITICAL(QString("❌ [房间列表对账] Bot-%1 房间列表响应信号绑定失败").arg(bot->id));
        }
    } else {
        LOG_ERROR(QString("❌ [房间列表对账] Bot-%1 的 Client 为空，无法绑定对账信号").arg(bot->id));
    }

    LOG_BOT_LINK(QString("│   └─ ✅ [添加成功] Bot-%1 (%2) 已成功入驻线程: %3 (OS-TID: %4)")
                     .arg(bot->id).arg(bot->userName, bot->assignedThreadName).arg(bot->osThreadId));
    emit threadAssigned(bot->userName, bot->osThreadId);
    connectBotToHost(bot);
}

void BotManager::onBotGameListResponse(QPointer<Bot> requesterBot, const QStringList &roomNames,
                                       const quint32 responseCount, const bool authoritative)
{
    if (!requesterBot) {
        LOG_WARNING("⚠ [房间列表对账] 响应机器人已销毁，忽略本次快照");
        return;
    }

    if (!authoritative) {
        LOG_WARNING(QString("⚠ [房间列表对账] Bot-%1 返回的列表不完整或达到查询上限，声明数量=%2；只记录，不执行缺失房间清理")
                        .arg(requesterBot->id)
                        .arg(responseCount));
        return;
    }

    QSet<QString> listedRoomNames;
    for (const QString &roomName : roomNames) {
        const QString normalizedName = roomName.trimmed().toLower();
        if (!normalizedName.isEmpty()) {
            listedRoomNames.insert(normalizedName);
        }
    }

    QVector<QPair<QString, QPointer<Bot>>> registeredRooms;
    {
        QReadLocker locker(&m_botMapLock);
        registeredRooms.reserve(m_roomNameToBot.size());
        for (auto it = m_roomNameToBot.constBegin(); it != m_roomNameToBot.constEnd(); ++it) {
            registeredRooms.append(qMakePair(it.key(), it.value()));
        }
    }

    LOG_NET_LIST(QString("🔎 [房间列表对账] Bot-%1 返回 %2 个房间，检查 %3 条活跃房间映射")
                     .arg(requesterBot->id)
                     .arg(responseCount)
                     .arg(registeredRooms.size()));

    for (const auto &registeredRoom : qAsConst(registeredRooms)) {
        const QString mappedRoomName = registeredRoom.first.trimmed();
        const QString roomKey = mappedRoomName.toLower();
        QPointer<Bot> roomBot = registeredRoom.second;
        if (listedRoomNames.contains(roomKey)) {
            continue;
        }

        LOG_WARNING(QString("⚠ [房间列表对账] PvPGN 列表未包含映射房间 [%1]，登记机器人=%2")
                        .arg(mappedRoomName)
                        .arg(roomBot ? QString("Bot-%1").arg(roomBot->id) : "已销毁"));

        if (!roomBot) {
            QWriteLocker locker(&m_botMapLock);
            if (!m_roomNameToBot.value(roomKey)) {
                m_roomNameToBot.remove(roomKey);
            }
            LOG_WARNING(QString("🧹 [残留映射清理] 已移除无效房间映射 [%1]").arg(mappedRoomName));
            continue;
        }

        const QString currentRoomName = roomBot->gameCreateInfo.roomName.trimmed();
        if (currentRoomName.compare(mappedRoomName, Qt::CaseInsensitive) != 0) {
            QWriteLocker locker(&m_botMapLock);
            if (m_roomNameToBot.value(roomKey) == roomBot) {
                m_roomNameToBot.remove(roomKey);
            }
            LOG_WARNING(QString("🧹 [残留映射清理] 房间映射 [%1] 与 Bot-%2 当前房间 [%3] 不一致，仅移除旧映射")
                            .arg(mappedRoomName)
                            .arg(roomBot->id)
                            .arg(currentRoomName.isEmpty() ? "<空>" : currentRoomName));
            continue;
        }

        const BotState botState = roomBot->state;
        if (botState == BotState::Reserved) {
            LOG_INFO(QString("⏳ [房间列表对账] 房间 [%1] 对应 Bot-%2 仍处于 Reserved，保留等待房主进入")
                         .arg(mappedRoomName)
                         .arg(roomBot->id));
            continue;
        }

        const bool launchSnapshotExists = m_activeLaunchGames.contains(roomKey);
        const bool isStableRoomState = botState == BotState::Waiting || botState == BotState::Started;
        if (botState == BotState::Finishing) {
            LOG_WARNING(QString("🧹 [残留映射清理] 房间 [%1] 对应 Bot-%2 已处于 Finishing，仅清理残留映射")
                            .arg(mappedRoomName)
                            .arg(roomBot->id));
            unregisterHostBotMapping(roomBot, "GameListMissingRoom-Finishing");
            clearLaunchSnapshot(mappedRoomName);
            continue;
        }

        const bool launchSnapshotProtectsRoom =
            launchSnapshotExists && botState != BotState::Started;
        if (!isStableRoomState ||
            roomBot->gameCreateInfo.currentPlayerCount != 0 ||
            launchSnapshotProtectsRoom) {
            LOG_INFO(QString("ℹ [房间列表对账] 保留未匹配房间 [%1]：Bot-%2 状态=%3，真人数=%4，启动快照=%5")
                         .arg(mappedRoomName)
                         .arg(roomBot->id)
                         .arg(Bot::botStateToString(botState))
                         .arg(roomBot->gameCreateInfo.currentPlayerCount)
                         .arg(launchSnapshotExists ? "存在" : "无"));
            continue;
        }

        LOG_WARNING(QString("🛑 [保底清理] 确认残留空房 [%1]：Bot-%2 状态=%3 且真人数为 0，清理映射与房间状态")
                        .arg(mappedRoomName)
                        .arg(roomBot->id)
                        .arg(Bot::botStateToString(botState)));
        unregisterHostBotMapping(roomBot, "GameListMissingRoom");
        clearLaunchSnapshot(mappedRoomName);
        emit resetGame(roomBot, false, "GameListMissingRoom", true);
    }
}

void BotManager::onBotDestroyed()
{
    auto it = std::remove_if(m_bots.begin(), m_bots.end(), [](const QPointer<Bot> &p) {
        return p.isNull();
    });
    m_bots.erase(it, m_bots.end());

    LOG_INFO("🤖 监测到机器人实例析构，已从 QVector 中移除空指针。");
}

void BotManager::onBotStateChanged(QPointer<Bot> bot, const BotState oldState, const BotState newState, const QString &userName, const QString &threadName, const QString &threadCode, const quint16 port)
{
    emit botStateChanged(newState, userName, threadName, threadCode, port);
    if (!checkBotClient(bot, "StateChanged")) return;

    LOG_INFO(QString("🔄 [状态更新] Bot-%1 (%2): [%3] -> [%4]")
                 .arg(bot->id).arg(userName, Bot::botStateToString(oldState), Bot::botStateToString(newState)));

    if (newState == BotState::Idle) {
        m_initializingBotIds.remove(bot->id);
    }

    if (newState != BotState::Authenticated && newState != BotState::Finishing) {
        emit showInformation(userName, "");
    }

    if (newState == BotState::Idle) {
        // 1. 只有真正空闲时，才移入 idle 列表
        m_busyBots.removeAll(bot);
        if (!m_idleBots.contains(bot)) {
            m_idleBots.append(bot);
        }
    }
    else if (newState == BotState::Disconnected) {
        m_initializingBotIds.remove(bot->id);
        m_idleBots.removeAll(bot);
        m_busyBots.removeAll(bot);
    }
    else if (newState == BotState::Creating ||
             newState == BotState::Reserved ||
             newState == BotState::Waiting  ||
             newState == BotState::Starting ||
             newState == BotState::Started  ||
             newState == BotState::Finishing)
    {
        // 2. 只有正在接任务、建房、游戏中、解散冷却中的才算繁忙
        m_idleBots.removeAll(bot);
        if (!m_busyBots.contains(bot)) {
            m_busyBots.append(bot);
        }
    }
    else {
        // 3. 已认证 (Authenticated)、连接中 (Connecting)、已连接 (Connected)、
        //    未注册 (Unregistered)、已断开 (Disconnected) 等准备期状态：
        //    既不是 Idle，也绝不能放入 Busy！两边全部移除！
        m_idleBots.removeAll(bot);
        m_busyBots.removeAll(bot);
    }

    dispatchPendingGameRequests();

    ensureIdleBotCapacity();
}

void BotManager::dispatchPendingGameRequests()
{
    while (!m_pendingGameRequests.isEmpty()) {
        QPointer<Bot> targetBot;

        while (!m_idleBots.isEmpty()) {
            QPointer<Bot> candidate = m_idleBots.takeFirst();
            if (candidate && candidate->state == BotState::Idle &&
                candidate->client && !candidate->pendingTask.hasTask) {
                targetBot = candidate;
                break;
            }
        }

        if (!targetBot) {
            return;
        }

        if (!m_busyBots.contains(targetBot)) {
            m_busyBots.append(targetBot);
        }

        const PendingGameRequest request = m_pendingGameRequests.dequeue();
        LOG_CMD_HOST(QString("⏳ [排队建房] Bot-%1 已就绪，开始处理房间 [%2] (剩余请求: %3)")
                         .arg(targetBot->id)
                         .arg(request.roomName)
                         .arg(m_pendingGameRequests.size()));
        emit createGame(targetBot, request.clientId, request.hostName, request.roomName,
                        request.gameMode, request.commandSource, request.isSolo,
                        m_botDisplayName, request.passWord);
    }
}

void BotManager::ensureIdleBotCapacity()
{
    const quint32 targetCapacity = m_initialLoginCount > 10 ? m_initialLoginCount : 10;
    const quint32 idleCount = static_cast<quint32>(m_idleBots.size());
    const quint32 initializingCount = static_cast<quint32>(m_initializingBotIds.size());
    quint32 missingCount = targetCapacity > idleCount + initializingCount
                               ? targetCapacity - idleCount - initializingCount
                               : 0;

    while (missingCount > 0) {
        QString botUserName;
        QString botPassWord;
        if (!getBotFromJsonFiles(botUserName, botPassWord)) {
            LOG_ERROR(QString("❌ [空闲池补充失败] 目标容量: %1 | 当前空闲: %2 | 初始化中: %3 | 缺少: %4")
                          .arg(targetCapacity)
                          .arg(m_idleBots.size())
                          .arg(m_initializingBotIds.size())
                          .arg(missingCount));
            return;
        }

        LOG_BOT_LINK(QString("♻️ [空闲池补充] 正在创建备用机器人: %1 (还需补充: %2)")
                         .arg(botUserName)
                         .arg(missingCount));
        addBot(botUserName, botPassWord);
        --missingCount;
    }
}

void BotManager::rejectPendingGameRequests(const QString &reason)
{
    while (!m_pendingGameRequests.isEmpty()) {
        const PendingGameRequest request = m_pendingGameRequests.dequeue();
        if (NetManager::instance()) {
            NetManager::instance()->sendMessageToClient(request.clientId, S_C_ERROR, ERR_NO_BOTS_AVAILABLE, 0,
                                                        makeErrorTraceTag(Flag_Unknown, "pending-host-startup"));
        }
        LOG_ERROR(QString("❌ [建房请求失败] 房间 [%1] 无法继续处理：%2")
                      .arg(request.roomName, reason));
        MatchManager::instance()->onRoomCreateFailed(request.roomName);
    }
}

bool BotManager::cancelPendingGameRequest(const QString &clientId)
{
    if (clientId.isEmpty() || m_pendingGameRequests.isEmpty()) {
        return false;
    }

    QQueue<PendingGameRequest> retainedRequests;
    bool removedRequest = false;
    while (!m_pendingGameRequests.isEmpty()) {
        PendingGameRequest request = m_pendingGameRequests.dequeue();
        if (request.clientId == clientId) {
            removedRequest = true;
            LOG_CMD_CANCEL(QString("🛑 [取消排队建房] 已移除客户端 %1 的房间请求 [%2]")
                               .arg(clientId, request.roomName));
            continue;
        }
        retainedRequests.enqueue(request);
    }
    m_pendingGameRequests.swap(retainedRequests);
    return removedRequest;
}

void BotManager::onBotAuthenticated(QPointer<Bot> bot)
{
    if (!checkBotClient(bot, "Authenticated")) return;
    LOG_INFO(QString("🔄 [状态更新] Bot-%1 (%2) 验证通过，准备进入大厅").arg(bot->id).arg(bot->userName));
}

void BotManager::onBotAuthenticationFailed(QPointer<Bot> bot, const QString &botUserName, const QString &botPassWord, const QString &reason)
{
    if (!checkBotClient(bot, "AuthenticationFailed")) return;

    m_initializingBotIds.remove(bot->id);
    ensureIdleBotCapacity();
    if (m_initializingBotIds.isEmpty() && m_idleBots.isEmpty()) {
        rejectPendingGameRequests(QString("所有正在初始化的机器人均不可用：%1").arg(reason));
    }

    QString currentName = bot->userName;
    QString currentPass = bot->passWord;

    LOG_BOT_INFO(QString("│   🔄 [认证失败] Bot-%1").arg(botUserName));
    LOG_BOT_INFO(QString("│   ├─ 💬 原因: %1").arg(reason));
    LOG_BOT_INFO(QString("│   ├─ 🧑 用户名比对: [输入] %1 <=> [当前] %2 (结果: %3)")
                     .arg(botUserName, currentName, botUserName == currentName ? "✅ 一致" : "❌ 不一致！"));
    LOG_BOT_INFO(QString("│   └─ 🔑 密码比对  : [输入] %1 <=> [当前] %2 (结果: %3)")
                     .arg(botPassWord, currentPass, botPassWord == currentPass ? "✅ 一致" : "❌ 不一致！"));
}

void BotManager::onBotAddressAndPortChanged(QPointer<Bot> bot, const BotState botState, const QString &roomName, const QString &hostName, const QString &userName, const QString &threadName, const QString &threadCode, const QString &address, const quint16 port, const bool isLocal)
{
    emit botPortChanged(botState, userName, threadName, threadCode, port);
    if (!checkBotClient(bot, "PortChanged")) {
        LOG_ERROR(QString("❌ [端点更新] 机器人未初始化"));
        return;
    }

    quint32 botId = bot ? bot->id : 0;
    QString displayAddr = address.isEmpty() ? "127.0.0.1" : address;
    QString finalRoomName = roomName.isEmpty() ? (bot ? bot->gameCreateInfo.roomName : "") : roomName;
    QString finalHostName = hostName.isEmpty() ? (bot ? bot->gameCreateInfo.hostName : "") : hostName;


    LOG_NET_PORT(QString("🔄 [端口更新] 捕获 Bot-%1 网络监听变动").arg(botId));
    LOG_NET_PORT(QString("│   ├─ 🤖 机器人账号: %1 (ID: %2)").arg(userName).arg(botId));
    LOG_NET_PORT(QString("│   ├─ 📊 当前状态  : %1").arg(Bot::botStateToString(botState)));
    LOG_NET_PORT(QString("│   ├─ 🏠 房间名称  : %1").arg(finalRoomName.isEmpty() ? "(未建房)" : finalRoomName));
    LOG_NET_PORT(QString("│   ├─ 👑 房主账号  : %1").arg(finalHostName.isEmpty() ? "(无)" : finalHostName));
    LOG_NET_PORT(QString("│   ├─ 🧵 线程调度  : %1 (%2)").arg(threadName, threadCode));
    LOG_NET_PORT(QString("│   ├─ 🌐 物理服务点: %1:%2").arg(displayAddr).arg(port));
    LOG_NET_PORT(QString("│   ├─ 📍 是否为本地地址: %1").arg(isLocal ? "是" : "否"));

    if (NetManager::instance()) {
        const QString serverName = NetManager::instance()->resolveReportServerName();
        LOG_NET_PORT(QString("│   └─ 🚀 移交网络层: 更新底表并向全员广播，服务器标签: %1")
                         .arg(serverName.isEmpty() ? "(未配置)" : serverName));
        // NetManager::instance()->sendReportBotInfo(finalRoomName, finalHostName, userName, displayAddr, port, botState, isLocal);
        NetManager::instance()->sendReportBotInfo(finalRoomName, finalHostName, userName, displayAddr, port, botState, isLocal, serverName);
    } else {
        LOG_NET_PORT("│   └─ ❌ 网络层异常: NetManager::instance() 为空，无法同步端点信息");
    }
}

void BotManager::onBotEnteredChat(QPointer<Bot> bot)
{
    if (!checkBotClient(bot, "EnteredChat")) return;
    LOG_INFO(QString("💬 [场景改变] Bot-%1 (%2) 已进入聊天大厅").arg(bot->id).arg(bot->userName));
}

void BotManager::onBotMapLoadSuccess(QPointer<Bot> bot, const QString &mapPath, const QString &mapName, const quint32 mapCRC)
{
    if (!checkBotClient(bot, "MapLoadSuccess")) return;

    LOG_CMD_HOST(QString("🗺 [地图加载完成]"));
    LOG_CMD_HOST(QString("│   ├─ 🤖 机器人: %1").arg(bot->userName));
    LOG_CMD_HOST(QString("│   ├─ 📊 当前状态: %1").arg(Bot::botStateToString(bot->state)));
    LOG_CMD_HOST(QString("│   ├─ 📄 地图文件: %1").arg(mapName));
    LOG_CMD_HOST(QString("│   ├─ 📂 物理路径: %1").arg(mapPath));
    LOG_CMD_HOST(QString("│   ├─ 🔐 校验码: 0x%1").arg(QString::number(mapCRC, 16).toUpper().rightJustified(8, '0')));
    LOG_CMD_HOST(QString("│   └─ 🚀 校验通过: 正在下发房间创建指令..."));
}

void BotManager::onBotGameCreateSuccess(QPointer<Bot> bot, const bool isHotRefresh, const quint16 controlPort, const quint32 serverMapCrc, const QString &clientId, const QString &hostName, const QString &roomName, const QString &gameMode, const CommandSource commandSource)
{
    if (!checkBotClient(bot, "GameCreateSuccess")) return;

    if (!isHotRefresh) {
        registerHostBotMapping(bot, "onBotGameCreateSuccess");

        if (NetManager::instance() && !clientId.isEmpty()) {
            // 建房成功：进入房间态并写入房间/房主，供好友跟踪使用
            NetManager::instance()->setPlayerState(clientId, PlayerState::InRoom, roomName, hostName);
        }

        QString ptrStr = QString("0x%1").arg(QString::number(reinterpret_cast<quintptr>(bot ? bot->client : nullptr), 16).toUpper());
        LOG_BOT_FIND("🔗 [注册映射]");
        LOG_BOT_FIND(QString("│   ├─ 💡 注册来源: onBotGameCreateSuccess"));
        LOG_BOT_FIND(QString("│   ├─ 🆔 房主客户端: %1").arg(clientId));
        LOG_BOT_FIND(QString("│   ├─ 👤 房主名称:   %1").arg(hostName));
        LOG_BOT_FIND(QString("│   ├─ 🏠 房间名称:   %1").arg(roomName));
        LOG_BOT_FIND(QString("│   └─ 👉 Client:   %1").arg(ptrStr));
    }

    if (!NetManager::instance()) {
        LOG_CRITICAL("│   └─ ❌ 系统错误: NetManager 未绑定，无法同步指令消息");
        return;
    }

    LOG_CMD_HOST(isHotRefresh ? "♻ [创建完成] 房主更换" : "🎮 [创建完成] 首次创建");
    LOG_CMD_HOST(QString("│   ├─ 👤 房主名称:  %1").arg(hostName));
    LOG_CMD_HOST(QString("│   ├─ 🆔 客户端Id: %1").arg(clientId));
    LOG_CMD_HOST(QString("│   ├─ 🏠 房间名称:  %1").arg(roomName));
    LOG_CMD_HOST(QString("│   ├─ 🚩 游戏模式:  %1").arg(gameMode));
    LOG_CMD_HOST(QString("│   └─ 💻 创建来源:  %1").arg(commandSource == 0 ? "服务端" : "客户端"));

    if (isHotRefresh) {
        // --- 场景 A: 房主交接热更新 ---
        LOG_CMD_HOST("   🚀 [状态同步序列] 正在为新房主同步 UI 状态...");

        // A-1. 发送 CRC 校验
        bool okCrc = NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_CHECK_MAP_CRC, (quint64)serverMapCrc);

        // A-2. 发送 JOINED
        bool okSync = NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_HOST_JOINED_GAME, 1);

        if (okCrc && okSync) {
            LOG_CMD_HOST("│   └─ ✅ 结果: 房主交接成功。已发送热更新标志 (data=1)");
        } else {
            LOG_ERROR("│   └─ ❌ 警告: 状态同步消息下发失败 (用户可能突然离线)");
        }

        return;
    }

    // --- 场景 B: 全新创建房间 ---

    const QByteArray roomNameUtf8 = roomName.toUtf8();
    const QString roomInfoTag = QString("ROOM:%1").arg(
                QString::fromLatin1(roomNameUtf8.toBase64(
                                        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
    LOG_CMD_HOST("┌─ 🧾 [建房回执诊断] 准备向 Launcher 回传服务器实际房名");
    LOG_CMD_HOST(QString("│   ├─ 🆔 目标客户端: %1").arg(clientId.isEmpty() ? "空" : clientId));
    LOG_CMD_HOST(QString("│   ├─ 🏠 服务端房名: [%1] | UTF-8=%2 字节").arg(roomName).arg(roomNameUtf8.size()));
    LOG_CMD_HOST(QString("│   ├─ 🏷 回执 tag: [%1] | %2/%3 字节")
                     .arg(roomInfoTag)
                     .arg(roomInfoTag.toUtf8().size())
                     .arg(sizeof(SCMessagePacket::tag)));
    LOG_CMD_HOST(QString("│   ├─ 🔌 房间端口: %1").arg(controlPort));

    LOG_CMD_HOST("   🚀 [控制指令] 正在通知 Launcher 进入房间...");

    // B-1. 发送控制命令
    bool okCmd = NetManager::instance()->sendEnterRoomCommand(clientId, roomName, commandSource == From_Server);

    bool okCreated = NetManager::instance()->sendMessageToClient(
                clientId, S_C_MESSAGE, MSG_HOST_CREATED_GAME, controlPort, roomInfoTag);

    // B-3. 发送地图校验
    bool okCrc = NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_CHECK_MAP_CRC, (quint64)serverMapCrc);

    LOG_CMD_HOST(QString("│   ├─ 📤 ENTER_ROOM 指令: %1").arg(okCmd ? "已发送" : "发送失败"));
    LOG_CMD_HOST(QString("│   ├─ 📤 建房成功回执(含房名): %1").arg(okCreated ? "已发送" : "发送失败"));
    LOG_CMD_HOST(QString("│   ├─ 📤 地图 CRC 回执: %1").arg(okCrc ? "已发送" : "发送失败"));
    if (okCmd && okCreated && okCrc) {
        LOG_CMD_HOST(QString("└─ ✅ [建房回执诊断] 初始指令已全部送达"));
    } else {
        LOG_ERROR("└─ ❌ [建房回执诊断] 部分控制指令发送失败，请结合客户端回执 tag 日志检查");
    }

    if (commandSource == From_Server) {
        const QString address = bot->client ? bot->client->listenAddr() : QString();
        MatchManager::instance()->onRoomCreated(roomName, address, controlPort);
    }
}

void BotManager::onBotDisconnected(QPointer<Bot> bot, const QString &clientId, const QString &hostName, const QString &roomName, const bool needRemove)
{
    if (!checkBotExists(bot, "Disconnected")) return;

    LOG_INFO(QString("🔌 [连接断开] Bot-%1 与战网断开连接 | 房间: %2 | 房主: %3")
                 .arg(bot->id).arg(roomName, hostName));

    if (NetManager::instance()) {
        QStringList notifyList;
        if (!clientId.isEmpty()) notifyList.append(clientId);

        if (bot->client) {
            const auto &players = bot->client->getPlayers();
            for (auto it = players.begin(); it != players.end(); ++it) {
                if (it.key() != bot->client->getBotPid() && !it.value().clientId.isEmpty()) {
                    if (!notifyList.contains(it.value().clientId)) {
                        notifyList.append(it.value().clientId);
                    }
                }
            }
        }

        // 通知所有人主机已异常解散，并统一将全员重置为大厅空闲
        for (const QString &targetId : notifyList) {
            NetManager::instance()->sendMessageToClient(targetId, S_C_MESSAGE, MSG_HOST_UNHOST_GAME);
            NetManager::instance()->sendMessageToClient(targetId, S_C_ERROR, ERR_TASK_INTERRUPTED, 0,
                                                        makeErrorTraceTag(Flag_Unknown, "bot-disconnected"));

            // 全员状态回退大厅
            LOG_PLAYER_STATE(QString("🔌 [断开回退] 客户端: %1 | 决策: 恢复玩家状态为大厅").arg(targetId));
            NetManager::instance()->unlockPlayerCreating(targetId, PlayerState::Lobby);
        }

        if (!notifyList.isEmpty()) {
            LOG_INFO(QString("│   └─ 📢 [全员通告] 机器人断开，已通知 %1 个客户端离开房间").arg(notifyList.size()));
        }
    }

    if (needRemove) {
        LOG_INFO(QString("🧹 [移除映射] Bot-%1 与战网断开连接 | 房间: %2 | 房主: %3") .arg(bot->id).arg(roomName, hostName));
        unregisterHostBotMapping(clientId, hostName, roomName, "onBotDisconnected-Info", bot);
        unregisterHostBotMapping(bot, "onBotDisconnected-Bot");
    }
}

void BotManager::onBotGameCancelled(QPointer<Bot> bot, const QString &clientId, const QString &hostName, const QString &roomName, const QStringList &clientIds)
{
    if (!checkBotExists(bot, "GameCancelled")) return;
    unregisterHostBotMapping(clientId, hostName, roomName, "onBotGameCancelled", bot);
    if (NetManager::instance()) {
        for (const QString &clientId : clientIds) {
            if (!clientId.isEmpty()) {
                NetManager::instance()->setPlayerState(clientId, PlayerState::Lobby, roomName);
            }
        }
    }
    LOG_INFO(QString("🧹 [移除映射] Bot-%1 已经取消了游戏 | 房间: %2 | 房主: %3") .arg(bot->id).arg(roomName, hostName));
}

void BotManager::onBotGameStarting(QPointer<Bot> bot, const QString &roomName, const QStringList &clientIds)
{
    if (!checkBotClient(bot, "GameStarting")) return;
    if (NetManager::instance()) {
        for (const QString &clientId : clientIds) {
            if (!clientId.isEmpty()) {
                NetManager::instance()->setPlayerState(clientId, PlayerState::Starting, roomName);
            }
        }
    }
}

void BotManager::onBotGameStarted(QPointer<Bot> bot, const QString &roomName, const QStringList &clientIds)
{
    if (!checkBotClient(bot, "GameStarted")) return;
    if (NetManager::instance()) {
        for (const QString &clientId : clientIds) {
            if (!clientId.isEmpty()) {
                NetManager::instance()->setPlayerState(clientId, PlayerState::Started, roomName);
            }
        }
    }
}

void BotManager::onBotAccountCreated(QPointer<Bot> bot)
{
    if (!checkBotExists(bot, "AccountCreated")) return;
    LOG_INFO(QString("│   └─ 🆕 [%1] 账号注册成功，正在尝试登录...").arg(bot->userName));
}

void BotManager::onBotVisualHostLeft(QPointer<Bot> bot, const QHash<quint8, PlayerData> &players, const QString &clientId, const QString &hostName, const QString &roomName, const QString &newClientId, const QString &newHostName, const quint8 &newHostPid, const bool needRemove)
{
    if (!checkBotClient(bot, "VisualHostLeft")) return;

    if (!newClientId.isEmpty()) {
        LOG_INFO(QString("👑 [房主转移] 房间: %1 | 新房主: %2 (PID: %3)")
                     .arg(roomName, newHostName).arg(newHostPid));

        for (const auto &player : players) {
            if (player.pid != 2 && !player.clientId.isEmpty()) {
                NetManager::instance()->sendMessageToClient(player.clientId, PacketType::S_C_MESSAGE, MSG_HOST_LEAVE_GAME, newHostPid);
            }
        }

        LOG_INFO(QString("│   └─ ✅ 房间 [%1] 已由玩家 %2 成功接管，所有映射已同步").arg(roomName, newHostName));
    }
    else {
        LOG_INFO(QString("🚫 [房间关闭] 房主 %1 离开且无继承人，正在解散房间: %2").arg(hostName, roomName));
        if (needRemove) {
            unregisterHostBotMapping(clientId, hostName, roomName, "onBotVisualHostLeft-NoHeir", bot);
            LOG_BOT_FIND(QString("🧹 [移除映射] 房主 %1 离开且无继承人，正在解散房间: %2").arg(hostName, roomName));
        }
    }
}

void BotManager::onBotSocketError(QPointer<Bot> bot, const QAbstractSocket::SocketError error, const QString &errorString, const QString &userName, const QString &clientId, const QString &hostName, const QString &roomName, const BotState botState, bool needRemove, bool taskInterrupted, const QString &taskOwnerClientId)
{
    if (!checkBotClient(bot, "Error")) return;

    LOG_ERROR(QString("🌐 [网络故障] 机器人: %1 (ID: %2) 报告异常").arg(userName).arg(bot->id));
    LOG_ERROR(QString("│   ├─ ❌ 错误代码: %1").arg(error));
    LOG_ERROR(QString("│   ├─ ❌ 错误根源: %1").arg(errorString.isEmpty() ? "未知物理连接重置" : errorString));
    LOG_ERROR(QString("│   └─  📍  场景上下文: 房间[%1] | 房主:%2 | 状态:%3")
                  .arg(roomName.isEmpty() ? "N/A" : roomName,
                       hostName.isEmpty() ? "未指派" : hostName,
                       Bot::botStateToString(botState)));

    if (NetManager::instance() && botState != BotState::Connecting) {
        // 提取当前房间内的所有玩家 ClientId (包括房主和其他成员)
        QStringList targetClientIds;
        if (!clientId.isEmpty()) {
            targetClientIds.append(clientId);
        }
        if (bot->client) {
            const auto &players = bot->client->getPlayers();
            for (auto it = players.begin(); it != players.end(); ++it) {
                if (it.key() != bot->client->getBotPid() && !it.value().clientId.isEmpty()) {
                    if (!targetClientIds.contains(it.value().clientId)) {
                        targetClientIds.append(it.value().clientId);
                    }
                }
            }
        }

        // 根据不同阶段，向所有受影响的客户端下发对应指令
        if (botState == BotState::Creating || botState == BotState::Reserved) {
            for (const QString &targetId : targetClientIds) {
                NetManager::instance()->sendMessageToClient(targetId, S_C_ERROR, ERR_CREATE_INTERRUPTED, 0,
                                                            makeErrorTraceTag(Flag_Unknown, "bot-create-interrupted"));
                LOG_PLAYER_STATE(QString("🚨 [建房中断] 客户端: %1 | 决策: 恢复玩家状态为大厅").arg(targetId));
                NetManager::instance()->unlockPlayerCreating(targetId, PlayerState::Lobby);
            }
            LOG_ERROR(QString("│   ├─ 📡 协议反馈: 已向 %1 个终端下发创建流程中断通知").arg(targetClientIds.size()));
        }
        else if (botState == BotState::Waiting) {
            // 房间等待中解散：通知全员退房回到大厅
            for (const QString &targetId : targetClientIds) {
                NetManager::instance()->sendMessageToClient(targetId, S_C_MESSAGE, MSG_HOST_UNHOST_GAME);
                LOG_PLAYER_STATE(QString("🚨 [等待中断] 客户端: %1 | 决策: 恢复玩家状态为大厅").arg(targetId));
                NetManager::instance()->unlockPlayerCreating(targetId, PlayerState::Lobby);
            }
            LOG_ERROR(QString("│   ├─ 📡 协议反馈: 已向 %1 个终端下发房间异常解散通知").arg(targetClientIds.size()));
        }
        else if (botState == BotState::Starting || botState == BotState::Loading) {
            // 启动或载入中崩溃，下发开局中断通知
            for (const QString &targetId : targetClientIds) {
                NetManager::instance()->sendMessageToClient(targetId, S_C_ERROR, ERR_TASK_INTERRUPTED, 0,
                                                            makeErrorTraceTag(Flag_Unknown, "bot-game-interrupted"));
                NetManager::instance()->sendMessageToClient(targetId, S_C_MESSAGE, MSG_HOST_UNHOST_GAME);
                LOG_PLAYER_STATE(QString("🚨 [开局中断] 客户端: %1 | 决策: 恢复玩家状态为大厅").arg(targetId));
                NetManager::instance()->unlockPlayerCreating(targetId, PlayerState::Lobby);
            }
            LOG_ERROR(QString("│   ├─ 📡 协议反馈: 已向 %1 个终端下发开局阶段崩溃/解散通知").arg(targetClientIds.size()));
        }

        // 预约任务被中断时的申请人通知
        if (taskInterrupted && !taskOwnerClientId.isEmpty()) {
            NetManager::instance()->sendMessageToClient(taskOwnerClientId, S_C_ERROR, ERR_TASK_INTERRUPTED, 0,
                                                        makeErrorTraceTag(Flag_Unknown, "reserved-task-interrupted"));
            LOG_ERROR(QString("│   ├─ ⚡ 任务撤销: 已告知预约申请人 [%1] 指令执行失败").arg(taskOwnerClientId));
        }
    }

    if (needRemove){
        LOG_BOT_FIND(QString("🧹 [移除映射] 机器人: %1 (ID: %2) 报告异常").arg(userName).arg(bot->id));
        LOG_BOT_FIND(QString("│   ├─ ❌ 错误代码: %1").arg(error));
        LOG_BOT_FIND(QString("│   ├─ ❌ 错误根源: %1").arg(errorString.isEmpty() ? "未知物理连接重置" : errorString));
        LOG_BOT_FIND(QString("│   └─  📍  场景上下文: 房间[%1] | 房主:%2 | 状态:%3")
                         .arg(roomName.isEmpty() ? "N/A" : roomName,
                              hostName.isEmpty() ? "未指派" : hostName,
                              Bot::botStateToString(botState)));
        unregisterHostBotMapping(clientId, hostName, roomName, "onBotSocketError-Info", bot);
        unregisterHostBotMapping(bot, "onBotSocketError-Bot");
        LOG_ERROR(QString("│   └─ 🧹 空间回收: 正在强制注销房间 [%1] 的映射关系").arg(roomName));
    } else {
        LOG_ERROR("│   └─ 🛡 容错策略: 当前异常无需立即销毁映射");
    }

    // 检测是否发生短时间内大量断开或空闲机器人全军覆没
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 TIME_WINDOW_MS = 3000;         // 3 秒时间窗口
    const qint64 ALERT_COOLDOWN_MS = 20000;     // 告警抑制期 20 秒 (防止一秒内弹窗十次)
    const int DISCONNECT_THRESHOLD = 3;         // 3 秒内断开 >= 3 台即视为异常突发

    // 只有非正在游戏加载/进行中的断开才纳入异常池
    bool isIdleOrLobby = (botState != BotState::Starting &&
                          botState != BotState::Loading  &&
                          botState != BotState::Started);

    if (isIdleOrLobby) {
        m_recentDisconnectTimestamps.append(now);
    }

    // 剔除滑动窗口之外的旧时间戳
    while (!m_recentDisconnectTimestamps.isEmpty() && (now - m_recentDisconnectTimestamps.first() > TIME_WINDOW_MS)) {
        m_recentDisconnectTimestamps.removeFirst();
    }

    // 条件 1: 3 秒内断线数量达到阈值
    int recentCount = m_recentDisconnectTimestamps.size();
    bool condFastSpike = (recentCount >= DISCONNECT_THRESHOLD);

    // 条件 2: 所有的闲置/可用机器人全部断开
    bool condAllIdleDown = (m_idleBots.isEmpty() && m_bots.size() > 0 && isIdleOrLobby);

    // 如果满足告警条件，且不在 20 秒的冷却抑制期内
    if ((condFastSpike || condAllIdleDown) && (now - m_lastMassDisconnectAlertTime > ALERT_COOLDOWN_MS)) {
        m_lastMassDisconnectAlertTime = now;

        QString alertReason;
        if (condAllIdleDown && m_bots.size() > 1) {
            alertReason = QString("所有空闲机器人已全部掉线（共配置 %1 台实例）！").arg(m_bots.size());
        } else {
            alertReason = QString("检测到网络突发异常：3秒内有 %1 台机器人被战网切断连接！").arg(recentCount);
        }

        LOG_CRITICAL(QString("🚨🚨🚨 [突发灾难] %1 正在向管理前端发起弹窗警告...").arg(alertReason));

        // 向外发射信号通知 War3Bot -> 通知 QML 弹窗
        emit massDisconnectDetected(recentCount, alertReason);
    }
}

void BotManager::onBotPlayerCountChanged(QPointer<Bot> bot, const int count)
{
    if (!checkBotExists(bot, "PlayerCountChanged")) return;

    LOG_CMD_JOIN(QString("👥 [人数变动] 机器人-%1 (%2) 所在房间当前真人玩家数: %3")
                     .arg(bot->id).arg(bot->userName).arg(count));
}

void BotManager::onBotPlayerJoined(QPointer<Bot> bot, const QString &clientId, const QString &userName)
{
    if (!bot) return;

    LOG_INFO(QString("🔗 [成员登记] 玩家 [%1] (CID: %2) 关联到 Bot-%3 (房间: %4)")
                 .arg(userName, clientId.isEmpty() ? "无" : clientId)
                 .arg(bot->id).arg(bot->gameCreateInfo.roomName));

    bool bMemberClientIdMapChanged = false;
    bool bMemberUserNameMapChanged = false;
    Client *targetClient = bot->client;

    {
        QWriteLocker locker(&m_botMapLock);
        if (!clientId.isEmpty()) {
            m_memberClientIdToBot.insert(clientId, bot);
            bMemberClientIdMapChanged = true;
        }
        if (!userName.isEmpty()) {
            m_memberUserNameToBot.insert(userName.toLower(), bot);
            bMemberUserNameMapChanged = true;
        }
    }

    // 锁释放后发射信号
    if (bMemberClientIdMapChanged) {
        emit memberClientIdMapChanged(targetClient, m_memberClientIdToBot, "onBotPlayerJoined");
    }
    if (bMemberUserNameMapChanged) {
        emit memberUserNameMapChanged(targetClient, m_memberUserNameToBot, "onBotPlayerJoined");
    }

    if (NetManager::instance() && !clientId.isEmpty()) {
        NetManager::instance()->setPlayerState(clientId, PlayerState::InRoom,
                                               bot->gameCreateInfo.roomName,
                                               bot->gameCreateInfo.hostName);
    }
    MatchManager::instance()->onPlayerJoinedRoom(bot->gameCreateInfo.roomName, clientId);

    QString ptrStr = QString("0x%1").arg(QString::number(reinterpret_cast<quintptr>(targetClient), 16).toUpper());
    LOG_BOT_FIND("🔗 [注册映射]");
    LOG_BOT_FIND(QString("│   ├─ 💡 注册来源: onBotPlayerJoined"));
    LOG_BOT_FIND(QString("│   ├─ 🆔 成员客户端: %1").arg(clientId.isEmpty() ? "<空>" : clientId));
    LOG_BOT_FIND(QString("│   ├─ 👤 玩家名称:   %1").arg(userName.isEmpty() ? "<空>" : userName));
    LOG_BOT_FIND(QString("│   ├─ 👑 所属房主:   %1").arg(bot->gameCreateInfo.hostName.isEmpty() ? "<空>" : bot->gameCreateInfo.hostName));
    LOG_BOT_FIND(QString("│   ├─ 🏠 房间名称:   %1").arg(bot->gameCreateInfo.roomName.isEmpty() ? "<空>" : bot->gameCreateInfo.roomName));
    LOG_BOT_FIND(QString("│   └─ 👉 Client:   %1").arg(ptrStr));
}

void BotManager::onBotPlayerLeft(QPointer<Bot> bot, const QString &clientId, const QString &userName)
{
    if (bot) {
        MatchManager::instance()->onPlayerLeftRoom(bot->gameCreateInfo.roomName, clientId);
    }
    LOG_CMD_LEAVE(QString("🔗 [成员注销] 玩家 %1 | 客户端: %2 | 决策: 移除映射")
                      .arg(userName, clientId.isEmpty() ? "无" : clientId));

    bool bMemberClientIdMapChanged = false;
    bool bMemberUserNameMapChanged = false;
    Client *targetClient = bot ? bot->client : nullptr;

    {
        QWriteLocker locker(&m_botMapLock);
        if (!clientId.isEmpty()) {
            auto itCid = m_memberClientIdToBot.find(clientId);
            if (itCid != m_memberClientIdToBot.end() && (!bot || itCid.value() == bot)) {
                m_memberClientIdToBot.erase(itCid);
                bMemberClientIdMapChanged = true;
            }
        }
        if (!userName.isEmpty()) {
            auto itUser = m_memberUserNameToBot.find(userName.toLower());
            if (itUser != m_memberUserNameToBot.end() && (!bot || itUser.value() == bot)) {
                m_memberUserNameToBot.erase(itUser);
                bMemberUserNameMapChanged = true;
            }
        }
    }

    // 锁释放后发射信号
    if (bMemberClientIdMapChanged) {
        emit memberClientIdMapChanged(targetClient, m_memberClientIdToBot, "onBotPlayerLeft");
        LOG_BOT_FIND(QString("🧹 [移除映射] 客户端: %1").arg(clientId.isEmpty() ? "无" : clientId));
    }
    if (bMemberUserNameMapChanged) {
        emit memberUserNameMapChanged(targetClient, m_memberUserNameToBot, "onBotPlayerLeft");
        LOG_BOT_FIND(QString("🧹 [移除映射] 用户名: %1").arg(userName.isEmpty() ? "无" : userName));
    }

    // 仅当成员映射确实属于本 bot（或无 bot 上下文）时才将玩家状态重置为大厅，防止旧房迟到事件误清玩家在新房的状态
    const bool belongsToThisBot = (!bot || bMemberClientIdMapChanged || bMemberUserNameMapChanged);
    if (NetManager::instance() && belongsToThisBot) {
        if (!clientId.isEmpty()) {
            LOG_PLAYER_STATE(QString("🚪 [离开房间] 玩家: %1 | 客户端: %2 | 决策: 通过客户端将状态重置为大厅").arg(userName, clientId));
            NetManager::instance()->unlockPlayerCreating(clientId, PlayerState::Lobby);
        } else if (!userName.isEmpty()) {
            PlayerInfo pInfo;
            if (NetManager::instance()->getPlayerInfoByUserName(userName, pInfo)) {
                LOG_PLAYER_STATE(QString("🚪 [离开房间] 玩家 %1 | 客户端: %2 | 决策: 通过用户名将状态重置为大厅").arg(userName, pInfo.clientId));
                NetManager::instance()->unlockPlayerCreating(pInfo.clientId, PlayerState::Lobby);
            }
        }
    }
}

void BotManager::onBotHostJoinedGame(QPointer<Bot> bot, const QString &clientId, const QString &hostName, const quint64 joinedTime, const bool needResponse)
{
    if (!checkBotExists(bot, "JoinedGame")) return;

    if (needResponse) {
        if (!clientId.isEmpty()) {
            NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_HOST_JOINED_GAME, joinedTime);
            LOG_CMD_JOIN(QString("🛰 [房主就绪] 房主 %1 已加入房间").arg(hostName));
        } else {
            LOG_ERROR(QString("❌ 无法回应玩家：因为 clientId 为空").arg(hostName));
        }
    } else {
        LOG_ERROR(QString("❌  玩家 %1 加入房间，但拒绝回应。").arg(hostName));
    }
}

void BotManager::onBotRoomHostChanged(QPointer<Bot> bot, const QHash<quint8, PlayerData> &players, const quint8 heirPid, const quint8 botPid, const QString &oldClientId, const QString &oldHostName, const bool needResponse)
{
    if (!checkBotClient(bot, "RoomHostChanged")) return;

    if (!oldClientId.isEmpty() && !oldHostName.isEmpty()) {
        unregisterHostBotMapping(oldClientId, oldHostName, "", "onBotRoomHostChanged-OldHost", bot);
    }

    registerHostBotMapping(bot, "onBotRoomHostChanged-NewHost");
    LOG_BOT_FIND(QString("🔗 [映射房主] 房主已改变 -> 房间: %1 | 旧房主: %2 | 新房主: %3").arg(bot->gameCreateInfo.roomName, oldHostName, bot->gameCreateInfo.hostName));

    if (needResponse) {
        if (NetManager::instance()) {
            for (auto it = players.begin(); it != players.end(); ++it) {
                const QString &targetClientId = it.value().clientId;
                if (it.key() == botPid) continue;
                if (targetClientId.isEmpty()) continue;
                if (targetClientId == oldClientId) {
                    LOG_INFO(QString("⏭ [房主交接] 跳过向已离线的原房主 %1 (%2) 发送通知")
                                 .arg(oldHostName, oldClientId));
                    continue;
                }
                NetManager::instance()->sendMessageToClient(targetClientId, S_C_MESSAGE, MSG_ROOM_HOST_CHANGE, heirPid);
            }
        }
    }
}

void BotManager::onBotGameCreateFail(QPointer<Bot> bot, const GameCreationStatus gameCreationStatus, const ErrorCode errorCode, const QString &reason, const QString &clientId, const QString &hostName, const QString &roomName, bool needRemove)
{
    if (!checkBotExists(bot, "CreateFail")) return;

    LOG_INFO(QString("🔍 [创建失败] 房间: %1 | 房主: %2 | 原因: %3 原始错误码: %4")
                 .arg(roomName, hostName, reason, clientId).arg(static_cast<quint8>(gameCreationStatus)));

    if (!clientId.isEmpty()) {
        if (NetManager::instance()) {
            NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, errorCode, 0,
                                                        makeErrorTraceTag(Flag_Unknown, "bot-create-failed"));
            NetManager::instance()->unlockPlayerCreating(clientId, PlayerState::Lobby);
            LOG_INFO(QString("│   ├─ 🛰 [错误下发] 已向 Client-%1 发送错误码: %2").arg(clientId).arg(static_cast<quint8>(errorCode)));
        }
    } else {
        LOG_WARNING("│   ├─ ⚠ 无法下发网络通知：clientId 为空");
    }

    if (needRemove) {
        unregisterHostBotMapping(clientId, hostName, roomName, "onBotGameCreateFail", bot);
        LOG_INFO(QString("│   └─ 🧹 [移除映射] 创建游戏失败"));
        LOG_BOT_FIND(QString("🧹 [移除映射] 创建游戏失败"));
    }
    MatchManager::instance()->onRoomCreateFailed(roomName);
}

void BotManager::onBotGamePingsUpdated(QPointer<Bot> bot, const QVariantMap &outPings, const QSet<QString> &clientIds, const QString &clientId)
{
    if (!checkBotClient(bot, "RoomPingsUpdated")) return;

    if (!NetManager::instance()) {
        LOG_ERROR("❌ [Ping广播] NetManager 未初始化，放弃发送延迟列表");
        return;
    }

    QString roomName = bot->gameCreateInfo.roomName.isEmpty() ? "未命名房间" : bot->gameCreateInfo.roomName;
    int roomMemberCount = clientIds.size();

    // 1. 树状根节点展开：展示房间基本信息与房间成员数量
    LOG_INFO(QString("┌─ 📡 [延迟同步审计] 房间: [%1] (房主CID: %2)")
                 .arg(roomName, clientId.isEmpty() ? "未指派" : clientId));
    LOG_INFO(QString("├─ 👥 房间内部成员 (共 %1 人):").arg(roomMemberCount));

    // 2. 详细列出当前房间内的每一个成员 ClientId
    if (roomMemberCount == 0) {
        LOG_INFO("│   └─ ⚪ (房间内暂无活跃客户端)");
    } else {
        int idx = 0;
        for (const QString &targetCid : clientIds) {
            idx++;
            bool isLast = (idx == roomMemberCount);
            QString branch = isLast ? "│   └─ " : "│   ├─ ";
            bool isHost = (targetCid == clientId);

            LOG_INFO(QString("%1%2 CID: %3")
                         .arg(branch, isHost ? "👑 [房主]" : "👤 [成员]", targetCid));
        }
    }

    int deliveredCount = 0;
    for (const QString &targetCid : clientIds) {
        if (NetManager::instance()->sendGamePings(targetCid, outPings)) {
            ++deliveredCount;
        }
    }
    LOG_INFO(QString("└─ 🚀 [房间内广播] Game Ping 定向发送完成 (成功: %1 / %2)")
                 .arg(deliveredCount)
                 .arg(clientIds.size()));
}

void BotManager::onBotGameStateChanged(QPointer<Bot> bot, GameState oldState, GameState newState, const QStringList &clientIds, const QString &clientId, const QString &roomName, const QString &hostName)
{
    if (!checkBotClient(bot, "GameStateChanged")) return;

    LOG_GAME_STATE(QString("🔍 [游戏状态] 房间: %1 | 房主: %2 | 主机客户端: %3 | 游戏状态: [%4] -> [%5] | 待发射目标数: %6")
                 .arg(roomName, hostName,
                      clientId.isEmpty() ? "空" : clientId,
                      Bot::gameStateToString(oldState),
                      Bot::gameStateToString(newState))
                 .arg(clientIds.size()));

    QString flagPayload = roomName;
    if (!hostName.isEmpty()) {
        flagPayload += "|" + hostName;
    }

    // 同步好友可见的在线状态
    PlayerState mapped = PlayerState::InRoom;
    bool shouldSync = true;
    switch (newState) {
    case GAME_STATE_INROOM:   mapped = PlayerState::InRoom; break;
    case GAME_STATE_STARTING: mapped = PlayerState::Starting; break;
    case GAME_STATE_LOADING:  mapped = PlayerState::Loading; break;
    case GAME_STATE_STARTED:  mapped = PlayerState::InGame; break;
    case GAME_STATE_FINISHED:
        // 结算中：先写 Ending(6)，随后仍留在房间则保持房间态由后续流程纠正
        if (NetManager::instance()) {
            for (const QString &targetClientId : clientIds) {
                if (targetClientId.isEmpty()) continue;
                PlayerInfo pInfo;
                if (NetManager::instance()->getPlayerInfoByClientId(targetClientId, pInfo) && !pInfo.userName.isEmpty()) {
                    DbManager::instance().setUserStatus(pInfo.userName, 6, roomName, hostName);
                }
            }
        }
        shouldSync = false;
        break;
    case GAME_STATE_IDLE:
        mapped = PlayerState::Lobby;
        break;
    default:
        shouldSync = false;
        break;
    }

    for (const QString &targetClientId : clientIds) {
        if (!targetClientId.isEmpty()) {
            NetManager::instance()->sendMessageToClient(targetClientId, S_C_MESSAGE, MSG_GAME_STATE_CHANGE, static_cast<quint64>(newState), flagPayload);
            if (shouldSync) {
                NetManager::instance()->setPlayerState(targetClientId, mapped, roomName, hostName);
            }
        }
    }

    LOG_GAME_STATE(QString("│   └─ 🛰 [协议广播] 状态消息已成功推入 %1 个目标客户端的发送队列").arg(clientIds.size()));
}

void BotManager::onBotReadyStateChanged(QPointer<Bot> bot, const QVariantMap &outReadyData, const QSet<QString> &clientIds)
{
    if(!checkBotClient(bot, "ReadyStateChanged")) return;

    if (NetManager::instance() && !clientIds.isEmpty()) {
        NetManager::instance()->sendRoomReadyStates(clientIds, outReadyData);
    }
}

void BotManager::onBotRejoinRejected(QPointer<Bot> bot, const QString &clientId, const quint32 remainingMs)
{
    if (!checkBotExists(bot, "RejoinRejected")) return;

    if (NetManager::instance() && !clientId.isEmpty()) {
        NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_REJECT_REJOIN, static_cast<quint64>(remainingMs));
    }
}

void BotManager::onBotPlayerTransitioned(QPointer<Bot> bot, const quint8 pid, const QString &clientId, const QString &playerName)
{
    if (!checkBotClient(bot, "PlayerTransitioned")) return;

    if (NetManager::instance()) {
        if (clientId.isEmpty()) {
            LOG_ERROR(QString("🚨 [通知中断] 无法发送 MSG_PLAYER_REPLACE_OK，ClientId 为空！")
                          .arg(playerName));
            return;
        }
        NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_PLAYER_REPLACE_OK, (quint64)pid);
        NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_GAME_STATE_CHANGE, (quint64)GAME_STATE_INROOM);
        LOG_INFO(QString("│   └─ ✅ 已通知 Launcher 终端 (ClientId: %1) 物理连接已就绪").arg(clientId));
    } else {
        LOG_ERROR(QString("❌ [系统错误] NetManager 未就绪，无法通知玩家 %1").arg(playerName));
    }
}

void BotManager::onBotProtectionTimeout(QPointer<Bot> bot, const QHash<quint8, PlayerData> &players, const quint8 botPid)
{
    if (!checkBotClient(bot, "ProtectionTimeout")) return;

    for (auto it = players.begin(); it != players.end(); ++it) {
        const PlayerData &playerData = it.value();
        if (playerData.pid == botPid || playerData.clientId.isEmpty()) continue;
        NetManager::instance()->sendMessageToClient(playerData.clientId, S_C_MESSAGE, MSG_STOP_PROTECTION);
    }
}

void BotManager::onBotGameLoadedSelf(QPointer<Bot> bot, const quint8 pid, const QString &clientId, const QHash<quint8, PlayerData> &players, const QString &hostName, const QString &roomName, const bool needResponse)
{
    if (!checkBotClient(bot, "GameLoadedSelf")) return;

    const PlayerData &loadedPlayer = players.value(pid);
    QString loadedUserName = loadedPlayer.name;

    LOG_INFO(QString("🗺 [地图加载完成] 玩家: %1 (PID: %2) | 房间: %3")
                 .arg(loadedUserName).arg(pid).arg(roomName));

    QStringList roomClientIds;
    for (auto it = players.begin(); it != players.end(); ++it) {
        const PlayerData &playerData = it.value();
        if (!playerData.clientId.isEmpty()) {
            roomClientIds << playerData.clientId;
        }
    }

    if (roomClientIds.isEmpty()) {
        LOG_WARNING("│   └─ ⚠ 广播取消: 房间内没有找到任何有效的 ClientID 链路");
        return;
    }

    if (NetManager::instance()) {
        LOG_INFO(QString("│   └─ 🛰 正在广播 [%1] 已完成加载至 %2 个成员").arg(loadedUserName).arg(roomClientIds.size()));
        if (needResponse) {
            NetManager::instance()->sendUpdateProgress(roomClientIds, loadedUserName, hostName, roomName, 100, 500);
        }

        if (!clientId.isEmpty()) {
            NetManager::instance()->setPlayerState(clientId, PlayerState::Loaded, roomName);
        }
    } else {
        LOG_ERROR("│   └─ ❌ 系统错误: NetManager 实例为空");
    }
}

void BotManager::onBotStartLagFinished(QPointer<Bot> bot, const QHash<quint8, PlayerData> &players, const QString &userName, const QString &roomName, const QString &gameMode)
{
    if (!checkBotClient(bot, "StartLagFinished")) return;

    LOG_CMD_MAP("┌────────────────────────────────────────────────────────");
    LOG_CMD_MAP(QString("🎬 [地图命令] 机器人: %1 | 房间: %2").arg(userName, roomName));
    LOG_CMD_MAP(QString("│   ├─ 🏷 传入原始模式字符串: [%1]").arg(gameMode));

    QString rawMode = gameMode.toLower().trimmed();
    if (rawMode.isEmpty()) {
        LOG_CMD_MAP("│   └─ ❌ [致命警告] 模式参数为空！跳过命令下发！");
        LOG_CMD_MAP("└────────────────────────────────────────────────────────");
        return;
    }

    // 1. 去除开头的 '-' (如果有)
    if (rawMode.startsWith("-")) {
        rawMode = rawMode.mid(1);
    }

    QString finalCmd;

    // 2. 特殊模式优先判断：SOLO / apomnpdu
    if (rawMode.contains("solo") || rawMode.contains("apomnpdu")) {
        finalCmd = "-apomnpdu";
    }
    // 3. 常见 DotA 主模式识别与净化
    else if (rawMode.startsWith("ap")) {
        finalCmd = "-ap";
    }
    else if (rawMode.startsWith("rd")) {
        finalCmd = "-rd";
    }
    else if (rawMode.startsWith("cm")) {
        finalCmd = "-cm";
    }
    else if (rawMode.startsWith("sd")) {
        finalCmd = "-sd";
    }
    else if (rawMode.startsWith("ar")) {
        finalCmd = "-ar";
    }
    else if (rawMode.startsWith("xl")) {
        finalCmd = "-xl";
    }
    // 4. 兜底处理
    else {
        QString cleanLetters = rawMode;
        cleanLetters.remove(QRegularExpression("[^a-zA-Z]")); // 移除非字母字符
        finalCmd = "-" + cleanLetters;
    }

    LOG_CMD_MAP(QString("│   ├─ 🛠 映射为地图指令: [%1] -> [%2]").arg(gameMode, finalCmd));

    QString vhClientId = "";
    QString vhName = "";
    QStringList memberClientIds;

    for (auto it = players.begin(); it != players.end(); ++it) {
        const PlayerData &playerData = it.value();
        if (playerData.isVisualHost) {
            vhClientId = playerData.clientId;
            vhName = playerData.name;
        } else if (!playerData.clientId.isEmpty()) {
            memberClientIds.append(playerData.clientId);
        }
    }

    if (vhClientId.isEmpty()) {
        LOG_CMD_MAP(QString("│   └─ ❌ [拦截失败] 无法下发自动命令: 未在房主 [%1] 身上找到有效客户端").arg(vhName));
        LOG_CMD_MAP("└────────────────────────────────────────────────────────");
        return;
    }

    LOG_CMD_MAP(QString("│   ├─ 👑 [房主定位成功] 房主: [%1] (CID: %2) -> 下发执行命令 (MAP_CMD_TO_HOST)").arg(vhName, vhClientId));
    LOG_CMD_MAP(QString("│   └─ 👥 [成员通告列表] 准备同步模式至其余 %1 名成员").arg(memberClientIds.size()));
    LOG_CMD_MAP("└────────────────────────────────────────────────────────");

    // 1. 专门发给房主执行注入
    NetManager::instance()->sendMapAutoCommandToHost(vhClientId, finalCmd);

    // 2. 发给其余普通成员，仅做模式通知
    for (const QString &clientId : memberClientIds) {
        NetManager::instance()->sendMapAutoCommandToMember(clientId, finalCmd);
    }
}

void BotManager::onBotDesignatedActionReceived(QPointer<Bot> bot, const quint8 actionId, const quint8 pid, const QString &playerName, const quint32 interval, const QString &data, const QStringList &clientIds)
{
    // 1. 基础活跃性校验
    if (!checkBotClient(bot, "DesignatedActionReceived")) return;

    QString roomName = bot->gameCreateInfo.roomName;
    QString actName = (actionId == 0x60) ? "CHAT (0x60)" : (actionId == 0x6B ? "SYNC (0x6B)" : "OTHER");

    if (actionId == 0x60 || actionId == 0x6B) {
        LOG_CMD_MAP(QString("📊 [动作回执] 房间: %1 | 动作: %2 | 玩家: %3 | PID: %4 | 耗时: %5 ms | 数据: [%6]")
                        .arg(bot->gameCreateInfo.roomName, actName, playerName)
                        .arg(pid).arg(interval).arg(data));
    }

    // 2. 增强型业务审计日志
    LOG_INFO(QString("📊 [动作回执审计] 房间: %1 | 动作: %2").arg(roomName, actName));
    LOG_INFO(QString("│   ├─ 👤 玩家: %1 (PID: %2)").arg(playerName).arg(pid));

    if (!data.isEmpty()) {
        LOG_INFO(QString("│   ├─ 📝 内容: %1").arg(data));
    }

    if (interval > 0) {
        // 关键性能数据：0x60 到 0x6B 的物理消耗时间
        LOG_INFO(QString("│   └─ ⏱ 闭环耗时: %1 ms (指令已生效)").arg(interval));

        // 针对 10 人局的响应特征分析
        if (interval > 1500) {
            LOG_WARNING(QString("       ⚠ [性能警报] 房间 [%1] 脚本处理延迟较高，当前负载较大").arg(roomName));
        }
    } else {
        LOG_INFO(QString("│   └─ ⏳ 状态: 序列起始捕获"));
    }

    // 3. 移交物理层下发
    if (NetManager::instance() && !clientIds.isEmpty()) {
        NetManager::instance()->sendDesignatedActionReceived(actionId, interval, pid, playerName, data, clientIds);
    }
}

void BotManager::onBotCommandReceived(const QString &clientId, const QString &userName, const QString &roomName, const QString &command, const QString &text, quint8 flag)
{
    const QString trimmedCommand = command.trimmed().toLower();
    if (!trimmedCommand.startsWith('/')) {
        return;
    }

    // --- 1. 基础信息日志 ---
    LOG_CMD_ALL("📨 [收到用户指令]");
    LOG_CMD_ALL(QString("│   ├─ 👤 发送者: %1 (ClientId: %2)").arg(userName, clientId));
    LOG_CMD_ALL(QString("│   ├─ 🏠 房间名: %1").arg(roomName.isEmpty() ? "空" : roomName));
    LOG_CMD_ALL(QString("│   ├─ 💻 命令:   %1").arg(trimmedCommand));
    LOG_CMD_ALL(QString("│   ├─ 💬 内容:   %1").arg(text.isEmpty() ? "空" : text));

    if (!NetManager::instance()) {
        LOG_ERROR(QString("│   └─ ❌ 错误: NetManager 实例为空，拒绝处理"));
        return;
    }

    // --- 2. 全局指令 ---
    if (trimmedCommand == "/host") {
        LOG_CMD_HOST("│   └─ 🚀 执行创建房间命令...)");
        handleHostCommand(clientId, userName, text, flag);
        return;
    }
    else if (trimmedCommand == "/unhost") {
        if (cancelPendingGameRequest(clientId)) {
            if (NetManager::instance()) {
                NetManager::instance()->unlockPlayerCreating(clientId, PlayerState::Lobby);
            }
            m_commandInfos.remove(userName);
            NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_HOST_UNHOST_GAME);
            return;
        }
    }
    // --- 3. 统一房间匹配 ---
    QPointer<Bot> bot = nullptr;

    // 优先 1：数据包自带 roomName 时，直接查活跃房间表
    if (!roomName.isEmpty()) {
        bot = findBotByRoomName(roomName);
        if (bot) {
            LOG_CMD_ALL(QString("│   ✅ [匹配成功] 通过 roomName [%1] 锁定 Bot-%2").arg(roomName).arg(bot->id));
        }
    }

    // 优先 2：通过 ClientId 查成员表
    if (!bot && !clientId.isEmpty()) {
        bot = findBotByMemberClientId(clientId);
        if (bot) {
            LOG_CMD_ALL(QString("│   ✅ [匹配成功] 通过 ClientId [%1] 锁定 Bot-%2").arg(clientId).arg(bot->id));
        }
    }

    // 优先 3：通过用户名查成员表
    if (!bot && !userName.isEmpty()) {
        bot = findBotByMemberUserName(userName);
        if (bot) {
            LOG_CMD_ALL(QString("│   ✅ [匹配成功] 通过 UserName [%1] 锁定 Bot-%2").arg(userName).arg(bot->id));
        }
    }

    // 如果上述映射表没找到，但玩家处于 Creating/Reserved 阶段取消，从 busyBots 中查找匹配！
    if (!bot && !clientId.isEmpty()) {
        for (const auto &busyBot : qAsConst(m_busyBots)) {
            if (busyBot && (busyBot->state == BotState::Creating || busyBot->state == BotState::Reserved)) {
                if (busyBot->gameCreateInfo.clientId == clientId || busyBot->pendingTask.clientId == clientId) {
                    bot = busyBot;
                    LOG_CMD_ALL(QString("│   ✅ [匹配成功] 锁定正在建房中但尚未完成的 Bot-%1").arg(bot->id));
                    break;
                }
            }
        }
    }

    // 最终防御：未找到合法 Bot
    if (!bot) {
        LOG_CMD_ALL(QString("│   ├─ ℹ 忽略: 玩家 %1 当前不在任何房间内或已关闭连接").arg(userName));
        LOG_CMD_ALL(QString("│   └─ 💻 命令: %1").arg(trimmedCommand));
        return;
    }

    // 如果是 /unhost，且 Bot 尚在 Creating 或 Reserved 阶段，先校验房主身份再掐断创建并回退！
    if (trimmedCommand == "/unhost" && (bot->state == BotState::Creating || bot->state == BotState::Reserved)) {
        if (!bot->isOwner(clientId, userName)) {
            LOG_WARNING(QString("│   🚫 [权限拦截] 非房主 %1 (CID: %2) 试图取消 Creating/Reserved 阶段的 Bot-%3，已拒绝")
                            .arg(userName, clientId).arg(bot->id));
            if (NetManager::instance()) {
                NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_NOT_ROOM_HOST, 0,
                                                            makeErrorTraceTag(flag, trimmedCommand));
            }
            return;
        }
        LOG_CMD_HOST(QString("│   🛑 检测到房主 %1 在创建阶段取消建房，强制中止 Bot-%2").arg(userName).arg(bot->id));
        unregisterHostBotMapping(bot, "onBotCommandReceived-CancelCreatingEarly");
        if (NetManager::instance()) {
            NetManager::instance()->unlockPlayerCreating(clientId, PlayerState::Lobby);
        }
        emit resetGame(bot, false, "用户建房中途取消", true);
        emit setIdle(bot);
        if (NetManager::instance()) {
            NetManager::instance()->sendMessageToClient(clientId, S_C_MESSAGE, MSG_HOST_UNHOST_GAME);
        }
        return;
    }

    Client *targetClient = bot->client;
    if (!targetClient) {
        LOG_CMD_ALL(QString("│   └─ ❌ 拒绝: 机器人 %1 未激活客户端，无法处理指令 [%2]")
                        .arg(bot->userName, trimmedCommand));
        NetManager::instance()->sendMessageToClient(clientId, S_C_ERROR, ERR_BOT_NOT_ACTIVE, 0,
                                                    makeErrorTraceTag(flag, trimmedCommand));
        return;
    }

    // --- 4. 关键身份参数非空校验 ---
    QString trimmedCid  = clientId.trimmed();
    QString trimmedUser = userName.trimmed();

    if (trimmedCid.isEmpty() || trimmedUser.isEmpty()) {
        const QString missingField = trimmedCid.isEmpty()
                                         ? (trimmedUser.isEmpty() ? "both-empty" : "clientId-empty")
                                         : "userName-empty";
        LOG_WARNING("🛑 [指令拦截] 关键身份参数缺失，拒绝执行冷却检测与指令下发");
        LOG_WARNING(QString("│   ├─ 💻 执行命令: %1").arg(trimmedCommand));
        LOG_WARNING(QString("│   ├─ 🆔 客户端ID: %1").arg(trimmedCid.isEmpty() ? "空 [缺失]" : trimmedCid));
        LOG_WARNING(QString("│   ├─ 👤 玩家名称: %1").arg(trimmedUser.isEmpty() ? "空 [缺失]" : trimmedUser));
        LOG_WARNING(QString("│   ├─ ❌ 缺失字段: %1").arg(missingField));
        LOG_WARNING(QString("│   ├─ 🏠 归属房间: %1").arg(roomName.isEmpty() ? "空" : roomName));
        LOG_WARNING(QString("│   ├─ 🤖 目标机器: Bot-%1 (%2)").arg(bot->id).arg(bot->userName));
        LOG_WARNING("│   └─ 🚀 动作执行: 拦截本次指令，放弃发送 checkCooldown 信号");

        if (!trimmedCid.isEmpty()) {
            const quint64 errorTimestamp = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());
            NetManager::instance()->sendMessageToClient(trimmedCid, S_C_ERROR, ERR_PARAM_ERROR,
                                                        errorTimestamp,
                                                        makeErrorTraceTag(flag, trimmedCommand.left(12),
                                                                          errorTimestamp, missingField));
        }
        return;
    }

    // 冷却检查
    emit checkCooldown(targetClient, trimmedCid, trimmedUser, roomName, trimmedCommand, text, flag);
}

void BotManager::onBotPeriodicCheck()
{
    quint64 now = QDateTime::currentMSecsSinceEpoch();
    const quint64 TASK_TIMEOUT_MS      = 12000; // 12秒创建超时
    const quint64 HOST_JOIN_TIMEOUT_MS = 10000; // 10秒进房超时
    const quint64 COOLING_DOWN_MS      = 10000; // 10秒入池缓冲
    const quint64 KEEP_ALIVE_INTERVAL  = 60000; // 60秒保活周期

    // 每 6 秒依次从活跃房间映射中选择 1 个机器人刷新游戏列表
    static int s_fetchListIntervalCounter = 0;

    // 只有当累加满 6 秒时，才执行一次列表查询
    if (++s_fetchListIntervalCounter >= 6) {
        s_fetchListIntervalCounter = 0; // 计数器复位

        /*
        if (!m_idleBots.isEmpty()) {
            QVector<QPointer<Bot>> candidates;
            for (const QPointer<Bot> &bot : qAsConst(m_idleBots)) {
                if (bot && bot->state == BotState::Idle && bot->client && !bot->pendingTask.hasTask) {
                    candidates.append(bot);
                }
            }

            if (!candidates.isEmpty()) {
                static int s_roundRobinIndex = 0;
                s_roundRobinIndex = s_roundRobinIndex % candidates.size();
                QPointer<Bot> selectedBot = candidates[s_roundRobinIndex];
                s_roundRobinIndex = (s_roundRobinIndex + 1) % candidates.size();
                if (selectedBot && selectedBot->client) {
                    emit updateGameList(selectedBot->client);
                }
            }
        }
        */

        QVector<QPair<QString, QPointer<Bot>>> candidates;
        QSet<Bot*> seenBots;
        for (auto it = m_roomNameToBot.constBegin(); it != m_roomNameToBot.constEnd(); ++it) {
            QPointer<Bot> bot = it.value();
            if (!bot || !bot->client || seenBots.contains(bot.data())) {
                continue;
            }

            seenBots.insert(bot.data());
            candidates.append(qMakePair(it.key(), bot));
        }

        if (!candidates.isEmpty()) {
            static int s_roundRobinIndex = 0;
            s_roundRobinIndex %= candidates.size();

            const QPair<QString, QPointer<Bot>> selected = candidates.at(s_roundRobinIndex);
            s_roundRobinIndex = (s_roundRobinIndex + 1) % candidates.size();

            if (selected.second && selected.second->client) {
                LOG_NET_LIST(QString("📋 [房间列表] 已匹配房间映射 [%1] -> Bot-%2，仅由该房间机器人发起查询")
                                 .arg(selected.first)
                                 .arg(selected.second->id));
                emit updateGameList(selected.second->client);
            }
        } else {
            LOG_NET_LIST("📋 [房间列表] 当前没有已登记的活跃房间，跳过列表请求");
        }
    }

    // 1. 扫描所有 Bot：处理 10 秒冷却完毕转为 Idle
    for (const QPointer<Bot> &bot : qAsConst(m_bots)) {
        if (!bot) continue;

        // 只有非断开、非未注册的在线机器人需要保活
        if (bot->state != BotState::Disconnected &&
            bot->state != BotState::Connecting   &&
            bot->state != BotState::Unregistered)
        {
            // 首次进入在线状态：计算初始错峰延迟
            if (bot->lastBnetKeepAliveTime == 0) {
                int staggerDelayMs = bot->id * 2000;
                bot->lastBnetKeepAliveTime = now + staggerDelayMs;

                LOG_BOT_TIME(QString("💓 [保活调度] Bot-%1 (%2) 已激活保活轮询 | 错峰基准延时: +%3ms")
                                 .arg(bot->id)
                                 .arg(bot->userName)
                                 .arg(staggerDelayMs));
            }
            // 达到 60s 周期：触发保活心跳并记录
            else if (now - bot->lastBnetKeepAliveTime >= KEEP_ALIVE_INTERVAL) {
                quint64 elapsedMs = now - bot->lastBnetKeepAliveTime;
                bot->lastBnetKeepAliveTime = now;

                LOG_BOT_TIME(QString("💓 [战网保活] 触发心跳推送 -> Bot-%1 (%2)")
                                 .arg(bot->id)
                                 .arg(bot->userName));
                LOG_BOT_TIME(QString("│   ├─ 📊 当前状态: %1").arg(Bot::botStateToString(bot->state)));
                LOG_BOT_TIME(QString("│   ├─ ⏱ 距上次周期: %1ms (设定周期: %2ms)")
                                 .arg(elapsedMs)
                                 .arg(KEEP_ALIVE_INTERVAL));

                if (bot->client) {
                    LOG_BOT_TIME(QString("│   └─ 🚀 动作执行: 发送 SID_NULL (0x00) 保活包至专属线程"));
                    emit sendBnetKeepAlive(bot->client);
                } else {
                    LOG_BOT_TIME(QString("│   └─ ⚠ 异常中断: Bot-%1 底层 Client 指针为空").arg(bot->id));
                }
            }
        }

        // A. 刚认证完成冷却 (Authenticated -> Idle)
        if (bot->state == BotState::Authenticated && !bot->pendingTask.hasTask) {
            if (bot->authenticatedStartTime > 0) {
                quint64 elapsed = now - bot->authenticatedStartTime;
                if (elapsed >= COOLING_DOWN_MS) {
                    bot->authenticatedStartTime = 0;
                    emit showInformation(bot->userName, ""); // 倒计时结束，清空提示
                    emit setIdle(bot);
                } else {
                    // 计算剩余秒数（向上取整，10 ~ 1）
                    int remainingSec = static_cast<int>((COOLING_DOWN_MS - elapsed + 999) / 1000);
                    emit showInformation(bot->userName, QString("%1秒后进入空闲").arg(remainingSec));
                }
            }
        }
        // B. 解散重置完成冷却 (Finishing -> Idle)
        else if (bot->state == BotState::Finishing && !bot->pendingTask.hasTask) {
            if (bot->finishingStartTime > 0) {
                quint64 elapsed = now - bot->finishingStartTime;
                if (elapsed >= COOLING_DOWN_MS) {
                    bot->finishingStartTime = 0;
                    emit showInformation(bot->userName, ""); // 倒计时结束，清空提示
                    emit setIdle(bot);
                } else {
                    int remainingSec = static_cast<int>((COOLING_DOWN_MS - elapsed + 999) / 1000);
                    emit showInformation(bot->userName, QString("%1秒后进入空闲").arg(remainingSec));
                }
            }
        }
    }

    // 2. 检查处于忙碌中的任务超时与进房超时
    for (const QPointer<Bot> &bot : qAsConst(m_busyBots)) {
        if (!checkBotClient(bot, "Periodic Check")) continue;

        // 统一捕获所有卡在 Creating 状态超过 12 秒的机器人
        if (bot->state == BotState::Creating) {
            quint64 startTime = 0;
            if (bot->pendingTask.hasTask) {
                startTime = bot->pendingTask.requestTime;
            } else {
                startTime = bot->gameCreateInfo.createTime;
            }

            // 如果有时间戳且超时
            if (startTime > 0 && (now - startTime > TASK_TIMEOUT_MS)) {
                LOG_BOT_CHECK(QString("🚨 [创建超时] Bot-%1 处于 Creating 状态已超 %2 秒，执行强制重置！")
                                  .arg(bot->id).arg(TASK_TIMEOUT_MS / 1000));
                QString notifyClientId;
                if (bot->pendingTask.hasTask) {
                    notifyClientId = bot->pendingTask.clientId;
                } else {
                    notifyClientId = bot->gameCreateInfo.clientId;
                }

                if (!notifyClientId.isEmpty() && NetManager::instance()) {
                    NetManager::instance()->sendMessageToClient(notifyClientId, S_C_ERROR, ERR_TASK_TIMEOUT, 0,
                                                                makeErrorTraceTag(Flag_Unknown, "create-timeout"));
                    NetManager::instance()->unlockPlayerCreating(notifyClientId, PlayerState::Lobby);
                }

                // 彻底清理映射表并重置
                LOG_BOT_FIND(QString("🧹 [移除映射] 房间 %1 创建超时").arg(bot->gameCreateInfo.roomName));
                unregisterHostBotMapping(bot, "onBotPeriodicCheck-CreatingTimeout");
                emit resetGame(bot, false, "建房超时强制清理", true);
                continue;
            }
        }

        // 房主进场超时
        if (bot->state == BotState::Reserved && !bot->gameCreateInfo.hostJoined) {
            quint64 diff = now - bot->gameCreateInfo.createTime;
            if (diff > HOST_JOIN_TIMEOUT_MS) {
                LOG_BOT_CHECK(QString("🚨 [进房超时] Bot-%1 房主未按时加入，强制释放").arg(bot->id));
                if (!bot->gameCreateInfo.clientId.isEmpty()) {
                    NetManager::instance()->sendMessageToClient(bot->gameCreateInfo.clientId, S_C_ERROR,
                                                                ERR_WAIT_HOST_TIMEOUT, 0,
                                                                makeErrorTraceTag(Flag_Unknown, "wait-host-timeout"));
                    // 确保将房主状态释放回 Lobby
                    LOG_PLAYER_STATE(QString("🚨 [进房超时] 玩家: %1 | 客户端: %2 | 决策: 释放房主状态为大厅").arg(bot->gameCreateInfo.hostName, bot->gameCreateInfo.clientId));
                    NetManager::instance()->unlockPlayerCreating(bot->gameCreateInfo.clientId, PlayerState::Lobby);
                }
                LOG_BOT_FIND(QString("🧹 [移除映射] 房主 %1 加入超时").arg(bot->gameCreateInfo.hostName));
                unregisterHostBotMapping(bot, "onBotPeriodicCheck-WaitHostTimeout");
                emit resetGame(bot, false, "房主加入超时强制清理", true);
                continue;
            }
        }
    }

    // 3. 统一清理幽灵房间映射与异常挂起机器人
    // 记录上一次的指标数量（初始化为 -1，确保第一次启动巡检时必定打印一次初始基准日志）
    static int s_lastBusyBotsCount    = -1;
    static int s_lastActiveGamesCount = -1;
    static int s_lastHostNamesCount   = -1;

    int currentBusyBots    = m_busyBots.size();
    int currentActiveGames = m_roomNameToBot.size();
    int currentHostNames   = m_ownerHostNameToBot.size();

    // 只有三者之一的数量发生变化时，才打印详细巡检日志
    bool sizeChanged = (currentBusyBots != s_lastBusyBotsCount) ||
                       (currentActiveGames != s_lastActiveGamesCount) ||
                       (currentHostNames != s_lastHostNamesCount);

    if (sizeChanged) {
        // 更新缓存的数量指标
        s_lastBusyBotsCount    = currentBusyBots;
        s_lastActiveGamesCount = currentActiveGames;
        s_lastHostNamesCount   = currentHostNames;

        LOG_BOT_CHECK(QString("🔍 [巡检变动] 繁忙机器人: %1 | 活跃房间映射: %2 | 房主映射: %3")
                          .arg(currentBusyBots)
                          .arg(currentActiveGames)
                          .arg(currentHostNames));

        // 若存在繁忙 Bot，展开输出其详细信息
        if (!m_busyBots.isEmpty()) {
            LOG_BOT_CHECK(QString("│   ├─ 🔴 [BusyBots 列表] 共 %1 个:").arg(m_busyBots.size()));
            for (int i = 0; i < m_busyBots.size(); ++i) {
                const QPointer<Bot> &bot = m_busyBots[i];
                bool isLast = (i == m_busyBots.size() - 1);
                QString branch = isLast ? "│   │   └─ " : "│   │   ├─ ";
                if (bot) {
                    LOG_BOT_CHECK(QString("%1Bot-%2 (%3) | 状态: %4 | 房间: [%5] | 任务挂起: %6")
                                      .arg(branch)
                                      .arg(bot->id)
                                      .arg(bot->userName,
                                           Bot::botStateToString(bot->state),
                                           bot->gameCreateInfo.roomName.isEmpty() ? "无" : bot->gameCreateInfo.roomName,
                                           bot->pendingTask.hasTask ? "是" : "否"));
                } else {
                    LOG_BOT_CHECK(QString("%1[空指针/已析构]").arg(branch));
                }
            }
        }

        // 若存在活跃房间映射，展开输出其键值对
        if (!m_roomNameToBot.isEmpty()) {
            LOG_BOT_CHECK(QString("│   ├─ 🏠 [ActiveGames 映射] 共 %1 条:").arg(m_roomNameToBot.size()));
            int idx = 0;
            int total = m_roomNameToBot.size();
            for (auto it = m_roomNameToBot.constBegin(); it != m_roomNameToBot.constEnd(); ++it) {
                idx++;
                bool isLast = (idx == total);
                QString branch = isLast ? "│   │   └─ " : "│   │   ├─ ";
                QPointer<Bot> bot = it.value();
                LOG_BOT_CHECK(QString("%1房间键: [%2] -> Bot: %3 (State: %4)")
                                  .arg(branch, it.key(),
                                       bot ? QString("Bot-%1 (%2)").arg(bot->id).arg(bot->userName) : "Null",
                                       bot ? Bot::botStateToString(bot->state) : "N/A"));
            }
        }

        // 若存在房主名映射，展开输出其键值对
        if (!m_ownerHostNameToBot.isEmpty()) {
            LOG_BOT_CHECK(QString("│   ├─ 👤 [HostNameToBot 映射] 共 %1 条:").arg(m_ownerHostNameToBot.size()));
            int idx = 0;
            int total = m_ownerHostNameToBot.size();
            for (auto it = m_ownerHostNameToBot.constBegin(); it != m_ownerHostNameToBot.constEnd(); ++it) {
                idx++;
                bool isLast = (idx == total);
                QString branch = isLast ? "│   │   └─ " : "│   │   ├─ ";
                QPointer<Bot> bot = it.value();
                LOG_BOT_CHECK(QString("%1房主名: [%2] -> Bot: %3 (State: %4)")
                                  .arg(branch, it.key(),
                                       bot ? QString("Bot-%1 (%2)").arg(bot->id).arg(bot->userName) : "Null",
                                       bot ? Bot::botStateToString(bot->state) : "N/A"));
            }
        }
    }

    // 只有当存在忙碌 Bot，或者映射表有未清项时才清理幽灵 Bot
    if (!m_busyBots.isEmpty() || !m_roomNameToBot.isEmpty() || !m_ownerHostNameToBot.isEmpty()) {
        cleanupGhostBots();
    }

    // 只有存在活跃房间时才巡检房间
    if (!m_roomNameToBot.isEmpty()) {
        cleanupGhostRooms();
    }
}

void BotManager::onBotRoomPingReceived(const QHostAddress &address, quint16 port, const QString &identifier, quint64 probeId, PingSearchMode mode)
{
    LOG_ROOM_INFO("📩 [BotManager] 接收到 roomPingReceived 信号");

    QPointer<Bot> bot = nullptr;
    QString modeTag;

    // 1. 根据模式执行查找逻辑
    switch (mode) {
    case ByClientId:
        bot = findBotByMemberClientId(identifier);
        modeTag = "ClientId Only";
        break;
    case ByBoth:
        bot = findBotByMemberClientId(identifier);
        if (!bot) bot = findBotByHostName(identifier);
        modeTag = "Both (Name & ClientId)";
        break;
    case ByHostName:
    default:
        bot = findBotByHostName(identifier);
        modeTag = "HostName Only";
        break;
    }

    // 2. 提取房间状态
    quint8 current = 0;
    quint8 max = 0;
    bool isHit = (bot != nullptr);

    if (isHit) {
        current = bot->gameCreateInfo.currentPlayerCount;
        max     = bot->gameCreateInfo.maxPlayers;
    }

    // 3. 树状日志记录
    LOG_ROOM_INFO(QString("│   ├─ 👤 来源地址: %1:%2").arg(address.toString()).arg(port));
    LOG_ROOM_INFO(QString("│   ├─ 🔍 匹配模式: %1").arg(modeTag));
    LOG_ROOM_INFO(QString("│   ├─ 🆔 搜索标识: %1").arg(identifier));

    if (isHit) {
        LOG_ROOM_INFO(QString("│   ├─ 🎯 命中目标: %1").arg(bot->gameCreateInfo.roomName));
        LOG_ROOM_INFO(QString("│   ├─ 📊 房间人数: %1 / %2").arg(current).arg(max));
        LOG_ROOM_INFO(QString("│   ├─ 🏠 房间状态: %1").arg(Bot::botStateToString(bot->state)));
    } else {
        LOG_ROOM_INFO("│   ├─ ⚠  查找结果: 未找到匹配的活跃 Bot");
    }

    // 4. 根据模式准备发送给客户端的参数
    if (NetManager::instance()) {
        QString outHost = "";
        QString outClientId = "";

        if (isHit) {
            outHost = bot->gameCreateInfo.hostName;
            outClientId = bot->gameCreateInfo.clientId;
        }

        NetManager::instance()->sendRoomPong(address, port, probeId, current, max, outHost, outClientId);

        LOG_ROOM_INFO(QString("│   └─ ✅ 动作执行: 已回发房间信息 (Host:%1 | ClientId:%2)")
                          .arg(outHost.isEmpty() ? "N/A" : outHost, outClientId.isEmpty() ? "N/A" : outClientId));
    }
}

void BotManager::onBotClientExpired(const QString &clientId)
{
    QPointer<Bot> ownerBot = findBotByOwnerClientId(clientId);
    QPointer<Bot> bot = ownerBot ? ownerBot : findBotByMemberClientId(clientId);

    if (!bot) {
        return;
    }

    const bool isOwner = (ownerBot != nullptr);
    const bool isGameLaunched =
        (bot->state == BotState::Starting ||
         bot->state == BotState::Loading ||
         bot->state == BotState::Started);

    LOG_INFO(QString("🧹 [自动回收] 检测到 ClientId %1 (%2) 会话已过期 | Bot-%3 状态: %4")
                 .arg(clientId, isOwner ? "房主" : "成员").arg(bot->id).arg(Bot::botStateToString(bot->state)));

    // 已开局（Starting/Loading/Started）：保持现状，不因控制连接 60s 超时打断正在进行的 W3GS 对局
    if (isGameLaunched) {
        LOG_INFO(QString("ℹ [跳过回收] Bot-%1 已开局 (%2)，保留房间与映射交由对局结束流程清理")
                     .arg(bot->id).arg(Bot::botStateToString(bot->state)));
        return;
    }

    if (isOwner) {
        // 房主未开局过期：复用房主 /leave 未开局解散路径，先注销本 Bot 映射再触发 unhost/reset
        const QString hostName = bot->gameCreateInfo.hostName;
        unregisterHostBotMapping(bot, "onBotClientExpired-Host");
        if (bot->state == BotState::Creating || bot->state == BotState::Reserved) {
            emit resetGame(bot, false, "房主会话超时回收", true);
            emit setIdle(bot);
        } else {
            emit unhost(bot, clientId, hostName);
        }
    } else {
        // 普通成员未开局过期：仅移除该成员自身映射，不碰房主映射与房间本身
        bool removed = false;
        {
            QWriteLocker locker(&m_botMapLock);
            auto it = m_memberClientIdToBot.find(clientId);
            if (it != m_memberClientIdToBot.end() && it.value() == bot) {
                m_memberClientIdToBot.erase(it);
                removed = true;
            }
        }
        if (removed) {
            emit memberClientIdMapChanged(bot->client, m_memberClientIdToBot, "onBotClientExpired-Member");
        }
    }
}

// === 辅助函数 ===
QChar BotManager::randomCase(QChar c)
{
    // 50% 概率大写，50% 概率小写
    return (QRandomGenerator::global()->bounded(2) == 0) ? c.toLower() : c.toUpper();
}

QString BotManager::generateRandomPassword(int length)
{
    if (length < 8) length = 8;

    // 1. 定义字符池
    const QString lower = "abcdefghijklmnopqrstuvwxyz";
    const QString upper = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const QString nums  = "0123456789";
    const QString special = "~!@#$%^&*()_+-=[]{}<>;:,'.";

    QString passWord;

    // 2. 每种类型至少包含一个
    passWord.append(lower.at(QRandomGenerator::global()->bounded(lower.length())));
    passWord.append(upper.at(QRandomGenerator::global()->bounded(upper.length())));
    passWord.append(nums.at(QRandomGenerator::global()->bounded(nums.length())));
    passWord.append(special.at(QRandomGenerator::global()->bounded(special.length())));

    // 3. 剩余长度从所有池子中随机混抽
    QString allChars = lower + upper + nums + special;
    int remaining = length - 4;

    for(int i = 0; i < remaining; ++i) {
        int index = QRandomGenerator::global()->bounded(allChars.length());
        passWord.append(allChars.at(index));
    }

    // 4. 使用 Fisher-Yates 算法打乱顺序
    for (int i = passWord.length() - 1; i > 0; --i) {
        int j = QRandomGenerator::global()->bounded(i + 1);
        QChar temp = passWord[i];
        passWord[i] = passWord[j];
        passWord[j] = temp;
    }

    return passWord;
}

QString BotManager::toLeetSpeak(const QString& input)
{
    QString output = input;
    // 30% 的概率不转换
    if (QRandomGenerator::global()->bounded(100) < 30) return output;

    for (int i = 0; i < output.length(); ++i) {
        QChar c = output[i].toLower();
        if (c == 'e') output[i] = '3';
        else if (c == 'a') output[i] = '4';
        else if (c == 'o') output[i] = '0';
        else if (c == 'i' || c == 'l') output[i] = '1';
        else if (c == 's') output[i] = '5';
        else if (c == 't') output[i] = '7';
    }
    return output;
}

QString BotManager::generateUniqueUsername()
{
    // 随机模式权重
    int mode = QRandomGenerator::global()->bounded(100);
    QString baseName;

    // --- 核心命名逻辑 ---

    if (mode < 25) {
        // [模式1: 经典组合] Adj + Noun (e.g., DarkKiller)
        QString adj = s_adjectives[QRandomGenerator::global()->bounded(s_adjectives.size())];
        QString noun = s_nouns[QRandomGenerator::global()->bounded(s_nouns.size())];
        baseName = adj + noun;
    }
    else if (mode < 45) {
        // [模式2: 动作型] Verb + Noun/Hero (e.g., GankPudge, EatTrees)
        QString verb = s_verbs[QRandomGenerator::global()->bounded(s_verbs.size())];
        QString noun = (QRandomGenerator::global()->bounded(2) == 0) ?
                           s_nouns[QRandomGenerator::global()->bounded(s_nouns.size())] :
                           s_wc3names[QRandomGenerator::global()->bounded(s_wc3names.size())];
        baseName = verb + noun;
    }
    else if (mode < 60) {
        // [模式3: 装饰型] xX_Name_Xx (e.g., xX_Arthas_Xx)
        QString core = s_wc3names[QRandomGenerator::global()->bounded(s_wc3names.size())];
        // 50% 概率转火星文
        if (QRandomGenerator::global()->bounded(2) == 0) core = toLeetSpeak(core);

        baseName = "xX_" + core + "_Xx";
    }
    else if (mode < 75) {
        // [模式4: 头衔型] Prefix + Name (e.g., DrThrall, iAmPro)
        QString prefix = s_prefixes[QRandomGenerator::global()->bounded(s_prefixes.size())];
        QString core;
        if (prefix == "The") { // "The" 后面接形容词+名词更自然
            QString adj = s_adjectives[QRandomGenerator::global()->bounded(s_adjectives.size())];
            core = adj; // e.g. TheSilent
        } else {
            core = s_wc3names[QRandomGenerator::global()->bounded(s_wc3names.size())];
        }
        baseName = prefix + core;
    }
    else if (mode < 90) {
        // [模式5: 后缀型] Name + Suffix (e.g., PudgeGG, ViperCN)
        QString core = s_wc3names[QRandomGenerator::global()->bounded(s_wc3names.size())];
        QString suffix = s_suffixes[QRandomGenerator::global()->bounded(s_suffixes.size())];

        // 50% 概率加下划线连接
        if (QRandomGenerator::global()->bounded(2) == 0) {
            baseName = core + "_" + suffix;
        } else {
            baseName = core + suffix;
        }
    }
    else {
        // [模式6: 纯火星文 ID] (e.g., N1ghtH4wk)
        QString adj = s_adjectives[QRandomGenerator::global()->bounded(s_adjectives.size())];
        QString noun = s_nouns[QRandomGenerator::global()->bounded(s_nouns.size())];
        baseName = toLeetSpeak(adj + noun);
    }

    // --- 后期微调 (增加随机性但不使用纯数字后缀) ---

    // 10% 概率全小写 (很多真人玩家懒得按 Shift)
    if (QRandomGenerator::global()->bounded(100) < 10) {
        baseName = baseName.toLower();
    }
    // 5% 概率全大写 (咆哮体)
    else if (QRandomGenerator::global()->bounded(100) < 5) {
        baseName = baseName.toUpper();
    }

    // 长度截断 (War3 ID 限制 15 字符)
    if (baseName.length() > 15) {
        baseName = baseName.left(15);
        // 清理截断后末尾可能残留的尴尬符号
        while (baseName.endsWith('_') || baseName.endsWith('X') || baseName.endsWith('x')) {
            baseName.chop(1);
        }
    }

    // 长度太短补点东西 (少于4字符很难注册)
    if (baseName.length() < 4) {
        baseName += "Pro";
    }

    return baseName;
}

void BotManager::processNextRegistration()
{
    // 1. 队列为空 -> 流程结束 (闭环)
    if (m_registrationQueue.isEmpty()) {
        LOG_INFO("│   └─ 🎉 [批量注册] 流程结束");
        LOG_INFO(QString("│   │   ├─ 📊 总计处理: %1 个账号").arg(m_totalRegistrationCount));
        LOG_INFO(QString("│   │   └─ 🚀 状态切换: 正在启动前 %1 个机器人...").arg(m_initialLoginCount));

        m_isMassRegistering = false;

        if (m_tempRegistrationClient) {
            m_tempRegistrationClient->disconnect();
            m_tempRegistrationClient->deleteLater();
            m_tempRegistrationClient = nullptr;
        }

        loadMoreBots(m_initialLoginCount);
        return;
    }

    // 2. 取出下一个账号
    QPair<QString, QString> account = m_registrationQueue.dequeue();
    QString botUserName = account.first;
    QString botPassWord = account.second;

    quint32 current = m_totalRegistrationCount - m_registrationQueue.size(); // 当前是第几个

    // 为了防止日志刷屏，仅每 10 个或发生错误时打印，或者第 1 个时打印
    if (current == 1 || current % 10 == 0) {
        quint32 percent = (quint32)((double)current / m_totalRegistrationCount * 100);
        // 使用 ├─ 模拟它是初始化过程中的一个持续子项
        LOG_INFO(QString("│   ├─ ⏳ [注册进度] %1/%2 (%3%) -> 当前: %4")
                     .arg(current, 3) // 占位符对齐
                     .arg(m_totalRegistrationCount)
                     .arg(percent, 2)
                     .arg(botUserName));
    }

    // 3. 执行注册逻辑
    if (m_tempRegistrationClient) {
        LOG_WARNING("      ⚠ [注册重叠] 发现旧的注册客户端尚未清理，尝试强制回收");
        m_tempRegistrationClient->disconnect();
        m_tempRegistrationClient->deleteLater();
        m_tempRegistrationClient = nullptr;
    }
    m_tempRegistrationClient = new Client(this, current, botUserName, botPassWord, Protocol_SRP_0x53);

    // 连接成功 -> 发送注册包 (延迟50ms确保握手完成)
    connect(m_tempRegistrationClient, &Client::connected, m_tempRegistrationClient, [this]() {
        QTimer::singleShot(50, m_tempRegistrationClient, &Client::createAccount);
    });

    // 定义通用结束步骤 (Lambda)
    auto isFinished = std::make_shared<bool>(false);
    auto finishStep = [this, botUserName, isFinished](bool success, QString msg) {
        if (*isFinished) return;
        *isFinished = true;
        if (!success) {
            LOG_ERROR(QString("      │  ❌ [注册失败] 用户: %1 | 原因: %2").arg(botUserName, msg));
        }

        if (m_tempRegistrationClient) {
            m_tempRegistrationClient->disconnect();
            m_tempRegistrationClient->disconnectFromHost();
            m_tempRegistrationClient->deleteLater();
            m_tempRegistrationClient = nullptr;
        }

        // 延迟 200ms 后处理下一个 (递归调用)
        QTimer::singleShot(200, this, [this]() {
            if (m_tempRegistrationClient) {
                m_tempRegistrationClient->disconnect();
                m_tempRegistrationClient->deleteLater();
                m_tempRegistrationClient = nullptr;
            }
            this->processNextRegistration();
        });
    };

    // 绑定结果信号
    connect(m_tempRegistrationClient, &Client::accountCreated, this, [finishStep]() {
        LOG_INFO(QString("✅ 注册成功！"));
        finishStep(true, "成功");
    });

    connect(m_tempRegistrationClient, &Client::socketError, this, [finishStep](const QAbstractSocket::SocketError error, const QString errorString) {
        LOG_INFO(QString("❌ [注册失败] 错误码: %1").arg(error));
        finishStep(false, errorString);
    });

    // 超时保护 (5秒)
    QTimer::singleShot(5000, m_tempRegistrationClient, [finishStep, isFinished]() {
        LOG_INFO(QString("⚠ 注册超时！"));
        if (!*isFinished) {
            finishStep(false, "Timeout (超时)");
        }
    });

    m_tempRegistrationClient->connectToHost(m_targetServer, m_targetPort);
}

bool BotManager::createBotAccountFilesIfNotExist(const bool allowAutoGenerate, const int targetListNumber)
{
    LOG_INFO("🔐 [账号管理] 启动账号文件检查流程");

    // 1. 确定配置目录
    QString configDir;
    QStringList searchPaths;

#ifdef Q_OS_LINUX
    searchPaths << "/etc/War3Bot/config";
#endif
    searchPaths << QCoreApplication::applicationDirPath() + "/config";
    searchPaths << QDir::currentPath() + "/config";

    bool foundExistingDir = false;
    for (const QString &path : qAsConst(searchPaths)) {
        QDir checkDir(path);
        if (checkDir.exists()) {
            configDir = path;
            foundExistingDir = true;
            break;
        }
    }

    // 情况 A: 目录没找到，且不允许自动生成 -> 报错并提前返回
    if (!foundExistingDir && !allowAutoGenerate) {
        LOG_ERROR("❌ [致命错误] 未找到配置目录，且自动生成已关闭 (auto_gen=false)。");
        LOG_INFO("│   ├─ 请手动创建目录: config/");
        LOG_INFO("│   └─ 或者在 war3bot.ini 中设置 [bots] auto_generate=true");
        return false;
    }

    // 情况 B: 目录没找到，但允许自动生成 -> 创建默认目录并继续
    if (!foundExistingDir && allowAutoGenerate) {
        configDir = QCoreApplication::applicationDirPath() + "/config";
        QDir dir(configDir);
        if (!dir.exists()) {
            if (dir.mkpath(".")) {
                LOG_INFO(QString("✨ [自动创建] 已创建配置目录: %1").arg(configDir));
            } else {
                LOG_ERROR(QString("❌ [致命错误] 无法创建目录 (权限不足?): %1").arg(configDir));
                return false;
            }
        }
    }

    LOG_INFO(QString("│   ├─ 📂 配置目录: %1").arg(configDir));

    // 2. 检查文件是否存在
    // 定义 10 个文件，每个存放 100 个账号
    const int TOTAL_BOTS = 1000;
    const int BOTS_PER_FILE = 100;
    const int FILE_COUNT = TOTAL_BOTS / BOTS_PER_FILE;

    m_newAccountFilePaths.clear();
    m_allAccountFilePaths.clear();
    bool generatedAny = false;
    QSet<QString> generatedSet;

    // i 从 0 开始，支持 bots_auto_00.json（AI Test 账号库）
    for (int i = 0; i <= FILE_COUNT; ++i) {
        bool isTargetList = (i == targetListNumber);
        QString fileName = QString("bots_auto_%1.json").arg(i, 2, 10, QChar('0'));
        QString fullPath = configDir + "/" + fileName;

        // UI 格式化
        bool isLastItem = (i == FILE_COUNT);
        QString branch = isLastItem ? "│   └─ " : "│   ├─ ";
        QString indent = isLastItem ? "      " : "│   │  ";

        // Case A: 文件已存在
        if (QFile::exists(fullPath)) {
            if (isTargetList) {
                LOG_INFO(QString("%1✅ [已选中] %2").arg(branch, fileName));
                m_allAccountFilePaths.append(fullPath);
            } else {
                LOG_INFO(QString("%1   [已忽略] %2 (非当前列表)").arg(branch, fileName));
            }
            continue;
        }

        // Case B: 文件不存在，检查开关
        if (!allowAutoGenerate) {
            if (isTargetList) {
                LOG_INFO(QString("%1❌ [缺失] %2 (自动生成已关闭，无法启动)").arg(branch, fileName));
            }
            continue;
        }

        if (!isTargetList) continue;

        // Case C: 需要生成
        LOG_INFO(QString("%1🆕 [生成中] %2 (包含 %3 个账号)").arg(branch, fileName).arg(BOTS_PER_FILE));

        QJsonArray array;
        int count = 0;

        // 生成 100 个不重复的账号
        while (count < BOTS_PER_FILE) {
            QString user = generateUniqueUsername();

            // 确保不重复
            if (generatedSet.contains(user)) {
                continue;
            }
            generatedSet.insert(user);

            QJsonObject obj;
            obj["u"] = user;
            obj["p"] = generateRandomPassword(QRandomGenerator::global()->bounded(10, 15));
            array.append(obj);
            count++;
        }

        QJsonDocument doc(array);
        QByteArray jsonData = doc.toJson();

        // 写入运行目录文件
        QFile file(fullPath);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(jsonData);
            file.close();

            if (isTargetList) {
                m_allAccountFilePaths.append(fullPath);
                m_newAccountFilePaths.append(fullPath);
                LOG_INFO(QString("%1├─ 💾 写入并选中: %2").arg(indent, fileName));
            } else {
                LOG_INFO(QString("%1├─ 💾 写入成功: %2").arg(indent, fileName));
            }

            generatedAny = true;

#ifdef APP_SOURCE_DIR
            QString srcConfigDirStr = QString(APP_SOURCE_DIR) + "/config";
            QDir srcDir(srcConfigDirStr);
            if (srcDir.exists()) {
                QString destPath = srcDir.filePath(fileName);
                if (QFile::exists(destPath)) QFile::remove(destPath);

                if (QFile::copy(fullPath, destPath)) {
                    LOG_INFO(QString("%1└─ 🔄 [同步源码] 已回写到: %2").arg(indent, fileName));
                } else {
                    LOG_WARNING(QString("%1└─ ⚠ [同步失败] 无法回写到源码目录").arg(indent));
                }
            }
#endif
        } else {
            LOG_ERROR(QString("%1└─ ❌ 写入失败 (%2)").arg(indent, file.errorString()));
        }
    }

    if (m_allAccountFilePaths.isEmpty()) {
        LOG_WARNING(QString("│   └─ ⚠ [警告] 最终加载列表为空！请检查 list_number=%1 是否有对应的 bots_auto_%2.json 文件").arg(targetListNumber).arg(targetListNumber, 2, 10, QChar('0')));
    } else {
        LOG_INFO(QString("│   └─ 📋 最终加载列表包含 %1 个文件").arg(m_allAccountFilePaths.size()));
    }

    return generatedAny;
}

QString BotManager::commandFlagToString(quint8 flag)
{
    switch (static_cast<CommandFlag>(flag)) {
    case Flag_Unknown:              return "Flag_Unknown (未指定/默认标记)";
    case Flag_UserActive:           return "Flag_UserActive (用户正常活跃交互)";
    case Flag_IpcLeave:             return "Flag_IpcLeave (游戏内触发: 离开房间)";
    case Flag_QmlLeave:             return "Flag_QmlLeave (平台UI用户点击: 离开房间)";
    case Flag_QmlLeaveKeyEsc:       return "Flag_QmlLeaveKeyEsc (平台UI按Esc: 离开房间)";
    case Flag_IpcUnhost:            return "Flag_IpcUnhost (游戏内触发: 解散房间)";
    case Flag_QmlUnhost:            return "Flag_QmlUnhost (平台UI房主点击: 解散房间)";
    case Flag_QmlUnhostKeyEsc:      return "Flag_QmlUnhostKeyEsc (平台UI房主按Esc: 解散房间)";
    case Flag_QmlCreateCancelBtn:   return "Flag_QmlCreateCancelBtn (建房弹窗点击取消)";
    case Flag_QmlCreateCancelEsc:   return "Flag_QmlCreateCancelEsc (建房弹窗按Esc取消)";
    case Flag_QmlTimeoutRollback:   return "Flag_QmlTimeoutRollback (安全定时器超时自动解散)";
    case Flag_QmlNetworkDisconnect: return "Flag_QmlNetworkDisconnect (网络断开自动解散)";
    case Flag_QmlMapVerifyFail:     return "Flag_QmlMapVerifyFail (地图预检失败自动退出)";
    case Flag_War3ProcessExit:      return "Flag_War3ProcessExit (游戏进程终止: 关闭/崩溃)";
    case Flag_War3MenuBack:         return "Flag_War3MenuBack (游戏菜单动作: ESC/F10返回)";
    case Flag_LaunchFailed:         return "Flag_LaunchFailed (启动保护异常: 游戏拉起失败)";
    default:                        return QString("Flag_Custom(0x%1)").arg(flag, 2, 16, QChar('0')).toUpper();
    }
}