#include "managers/ClientManager.h"
#include "helpers/HardwareHelper.h"
#include "managers/RoomManager.h"
#include "helpers/DebugHelper.h"
#include "PerformanceProbe.h"
#include "GlobalConfig.h"
#include <windows.h>
#include <wincrypt.h>
#include <QDir>
#include <QFile>
#include <QRect>
#include <QUuid>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QGuiApplication>
#include <QScreen>
#include <QCursor>

GlobalConfig& GlobalConfig::instance()
{
    static GlobalConfig instance;
    return instance;
}

GlobalConfig::GlobalConfig(QObject *parent)
    : QObject(parent)
{
    // 先迁移历史散落路径，再读登录/生成 ClientId，保证三端命中同一套稳定存储
    migrateLegacyPersistentStorage();
    loadLoginConfig();
    initializeclientId();
}

void GlobalConfig::ensurePersistentStorageReady()
{
    migrateLegacyPersistentStorage();
    loadLoginConfig();
    initializeclientId();
}

void GlobalConfig::initializeclientId()
{
    PERF_FUNCTION();
    static const QString LOG_TAG = "global_config";

    QString localPath = getConfigFilePath();
    QString appDataPath = getAppDataConfigPath();
    QString regClientPath = getRegistryPath("Client");

    // --- 1. 读取逻辑 (本地 -> 注册表 -> AppData) ---
    auto loadFromIni = [](const QString& path) -> QString {
        if (!QFile::exists(path)) return "";
        QSettings settings(path, QSettings::IniFormat);
        settings.setIniCodec("UTF-8");
        return settings.value("Client/uuid").toString();
    };

    QString loadedClientId = loadFromIni(localPath);
    if (loadedClientId.isEmpty()) {
        QSettings settings(regClientPath, QSettings::NativeFormat);
        loadedClientId = settings.value("uuid").toString();
    }
    if (loadedClientId.isEmpty()) loadedClientId = loadFromIni(appDataPath);

    // --- 2. 生成逻辑 ---
    if (loadedClientId.isEmpty()) {
        loadedClientId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    const QString generatedHardwareId = HardwareHelper::instance().generateHardwareID();

    // --- 3. 写入逻辑（先完成磁盘/注册表写入，再短时持写锁发布到内存，避免持锁期间执行 I/O）---

    // A. 写入注册表
    QSettings regSettings(regClientPath, QSettings::NativeFormat);
    regSettings.setValue("uuid", loadedClientId);
    regSettings.setValue("hwid", generatedHardwareId);
    regSettings.sync();

    // B. 写入本地 INI
    QSettings localSettings(localPath, QSettings::IniFormat);
    localSettings.setIniCodec("UTF-8");
    localSettings.beginGroup("Client");
    localSettings.setValue("uuid", loadedClientId);
    localSettings.setValue("hwid", generatedHardwareId);
    localSettings.endGroup();
    localSettings.sync();

    // C. 写入 AppData INI
    QSettings appSettings(appDataPath, QSettings::IniFormat);
    appSettings.setIniCodec("UTF-8");
    appSettings.beginGroup("Client");
    appSettings.setValue("uuid", loadedClientId);
    appSettings.setValue("hwid", generatedHardwareId);
    appSettings.endGroup();
    appSettings.sync();

    {
        QWriteLocker locker(&m_configLock);
        m_clientId = loadedClientId;
        m_hardwareId = generatedHardwareId;
    }

    DebugHelper::recordTreeLog(LOG_TAG, "🛡 软件/硬件ID已通过全量同步 (本地 / 注册表 / AppData)", 0, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🆔 ClientID: %1").arg(loadedClientId), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 💻 HWID: %1").arg(generatedHardwareId), 1, true);
}

QString GlobalConfig::clientId() const
{
    QReadLocker locker(&m_configLock);
    return m_clientId;
}

QString GlobalConfig::hardwareId() const
{
    QReadLocker locker(&m_configLock);
    return m_hardwareId;
}

QString GlobalConfig::appName() const
{
    return QCoreApplication::translate("GlobalConfig", "CC对战平台");
}

QString GlobalConfig::storageAppName() const
{
    // 必须是稳定 ASCII：不可用可翻译显示名，否则 AppData/注册表路径会随语言或启动顺序漂移
    return QStringLiteral("War3Launcher");
}

QByteArray GlobalConfig::appSecret() const
{
    QByteArray part1 = "CC_War3_";
    QByteArray part2 = "@#_Plat";
    QByteArray part3 = "form_2026";
    QByteArray part4 = "_SecureKey";

    // CC_War3_@#_Platform_2026_SecureKey
    return part1 + part2 + part3 + part4;
}

QStringList GlobalConfig::gameModes() const
{
    return {"AP", "CM", "RD", "SD", "AR", "XL", "APTB", "CMTB", "RDTB", "SDTB", "ARTB", "XLTB", "SOLO"};
}

QVariantList GlobalConfig::langModes() const
{
    static const QVariantList langList = {
        QVariantMap{{"name", tr("简体中文")}, {"code", "zh_CN"}},
        QVariantMap{{"name", tr("繁體中文")}, {"code", "zh_TW"}},
        QVariantMap{{"name", tr("English")}, {"code", "en"}},
        QVariantMap{{"name", tr("Русский")}, {"code", "ru"}},
        QVariantMap{{"name", tr("Español")}, {"code", "es"}},
        QVariantMap{{"name", tr("Deutsch")}, {"code", "de"}},
        QVariantMap{{"name", tr("Français")}, {"code", "fr"}},
        QVariantMap{{"name", tr("Italiano")}, {"code", "it"}},
        QVariantMap{{"name", tr("日本語")}, {"code", "ja"}},
        QVariantMap{{"name", tr("한국어")}, {"code", "ko"}},
        QVariantMap{{"name", tr("ภาษาไทย")}, {"code", "th"}},
        QVariantMap{{"name", tr("Tiếng Việt")}, {"code", "vi"}},
        QVariantMap{{"name", tr("Polski")}, {"code", "pl"}},
        QVariantMap{{"name", tr("Português")}, {"code", "pt"}},
        QVariantMap{{"name", tr("Україна")}, {"code", "uk"}},
        QVariantMap{{"name", tr("العربية")}, {"code", "ar"}},
        QVariantMap{{"name", tr("Българ")}, {"code", "bg"}},
        QVariantMap{{"name", tr("Català")}, {"code", "ca"}},
        QVariantMap{{"name", tr("Čeština")}, {"code", "cs"}},
        QVariantMap{{"name", tr("Dansk")}, {"code", "da"}},
        QVariantMap{{"name", tr("Suomi")}, {"code", "fi"}},
        QVariantMap{{"name", tr("Gàidhlig")}, {"code", "gd"}},
        QVariantMap{{"name", tr("עברית")}, {"code", "he"}},
        QVariantMap{{"name", tr("Magyar")}, {"code", "hu"}},
        QVariantMap{{"name", tr("Latviešu")}, {"code", "lv"}},
        QVariantMap{{"name", tr("Sloven")}, {"code", "sk"}},
        QVariantMap{{"name", tr("Türkçe")}, {"code", "tr"}},
        QVariantMap{{"name", tr("O'zbekcha")}, {"code", "uz"}}
    };
    return langList;
}

bool GlobalConfig::isVip() const
{
    return m_isVip;
}

void GlobalConfig::setIsVip(bool isVip)
{
    if (m_isVip != isVip) {
        m_isVip = isVip;
        emit isVipChanged();
    }
}

bool GlobalConfig::silentMode() const {
    return m_silentMode;
}

void GlobalConfig::setSilentMode(bool silentMode) {
    if (m_silentMode != silentMode) {
        m_silentMode = silentMode;
        emit silentModeChanged();
        DebugHelper::recordTreeLog("global_config", QString("🛡 全局静默模式已更新为: %1").arg(m_silentMode ? "开启" : "关闭"), 0, true);
    }
}

QString GlobalConfig::war3TargetVersion() const
{
    return m_war3TargetVersion;
}
void GlobalConfig::setWar3TargetVersion(const QString &version)
{
    if (m_war3TargetVersion != version) {
        m_war3TargetVersion = version;
        emit war3TargetVersionChanged();
    }
}

QStringList GlobalConfig::targetLanguages() const
{
    return m_targetLanguages;
}

void GlobalConfig::setTargetLanguages(const QStringList &languages)
{
    if (&m_targetLanguages == &languages) return;

    bool isChanged = false;

    if (m_targetLanguages.size() != languages.size()) {
        isChanged = true;
    }
    else {
        for (int i = 0; i < languages.size(); ++i) {
            if (m_targetLanguages.at(i) != languages.at(i)) {
                isChanged = true;
                break;
            }
        }
    }

    if (isChanged) {
        m_targetLanguages = languages;
        emit targetLanguagesChanged();
    }
}

QString GlobalConfig::war3TargetLanguage() const
{
    return m_war3TargetLanguage;
}
void GlobalConfig::setWar3TargetLanguage(const QString &version)
{
    if (m_war3TargetLanguage != version) {
        m_war3TargetLanguage = version;
        emit war3TargetLanguageChanged();
    }
}

QString GlobalConfig::userName() const
{
    QReadLocker locker(&m_configLock);
    return m_userName;
}

void GlobalConfig::setUserName(const QString &name)
{
    bool changed = false;
    {
        QWriteLocker locker(&m_configLock);
        if (m_userName != name) {
            m_userName = name;
            changed = true;
        }
    }
    if (changed) {
        emit userNameChanged();
        DebugHelper::recordTreeLog("global_config", QString("👤 全局用户名已更新为: %1").arg(name), 0, true);
    }
}

QString GlobalConfig::apiToken() const
{
    return m_apiToken;
}

void GlobalConfig::setApiToken(const QString &token)
{
    if (m_apiToken != token) {
        m_apiToken = token;
        emit apiTokenChanged();
    }
}

QString GlobalConfig::userStatus(int status) const
{
    // 这里使用 switch 匹配枚举
    switch (status) {
    case StatusOffline:  return tr("离线");
    case StatusOnline:   return tr("在线");
    case StatusInRoom:   return tr("房间中");
    case StatusMatching: return tr("匹配中");
    case StatusStarting: return tr("启动中");
    case StatusGaming:   return tr("游戏中");
    case StatusEnding:   return tr("结算中");
    default:             return tr("未知");
    }
}

QString GlobalConfig::buildNumber() const
{
    return "Build at 20261006";
}

QString GlobalConfig::organizationName() const
{
    return "Wuxiancong";
}

quint16 GlobalConfig::stunPort() const
{
    return 3478;
}

QString GlobalConfig::stunRealm() const
{
    return "war3nat";
}

QString GlobalConfig::stunUserName() const
{
    return "testuser";
}

QString GlobalConfig::stunPassword() const
{
    return "testpass";
}

quint16 GlobalConfig::serverPort() const
{
    return 6116;
}

QString GlobalConfig::serverAddresses(quint32 index) const
{
    QString address = "139.155.155.166";
    switch (index) {
    case CN1:
        address = "139.155.155.166";
        break;
    case CN2:
        address = "162.14.75.121";
        break;
    case US1:
        address = "166.1.43.111";
        break;
    default:
        address = "139.155.155.166";
        break;
    }
    return address;
}

QString GlobalConfig::serverNameForAddress(const QString &address) const
{
    QString normalizedAddress = address.trimmed();
    if (normalizedAddress.startsWith("::ffff:", Qt::CaseInsensitive)) {
        normalizedAddress = normalizedAddress.mid(7);
    }

    for (ServerName serverName : m_serverNames) {
        if (normalizedAddress.compare(serverAddresses(serverName), Qt::CaseInsensitive) == 0) {
            return serverNameToString(serverName);
        }
    }

    return QString();
}

QString GlobalConfig::bnetApiAddress() const
{
    // 优先：显式 ApiBase（本地 Angular http://127.0.0.1:4000/api）
    const QString apiBaseOverride = bnetApiBaseOverride();
    if (!apiBaseOverride.isEmpty()) {
        QString base = apiBaseOverride;
        while (base.endsWith(QLatin1Char('/')))
            base.chop(1);
        return base;
    }
    // 其次：仅 Host 覆盖时拼 http://host/api（传统本机 nginx/PHP:80）
    const QString overrideHost = bnetHostOverride();
    if (!overrideHost.isEmpty())
        return "http://" + overrideHost + "/api";
    return "http://139.155.155.166/api";
}

void GlobalConfig::setBnetHostOverride(const QString &host)
{
    QWriteLocker locker(&m_bnetHostLock);
    m_bnetHostOverride = host.trimmed();
}

QString GlobalConfig::bnetHostOverride() const
{
    QReadLocker locker(&m_bnetHostLock);
    return m_bnetHostOverride;
}

void GlobalConfig::setBnetApiBaseOverride(const QString &apiBase)
{
    QWriteLocker locker(&m_bnetHostLock);
    m_bnetApiBaseOverride = apiBase.trimmed();
}

QString GlobalConfig::bnetApiBaseOverride() const
{
    QReadLocker locker(&m_bnetHostLock);
    return m_bnetApiBaseOverride;
}

QString GlobalConfig::bnetLoginHost() const
{
    const QString overrideHost = bnetHostOverride();
    return overrideHost.isEmpty() ? serverAddresses(CN1) : overrideHost;
}

QString GlobalConfig::asiaServerIp(const QString &position) const
{
    if(position == "Cheng Du") {
        return "139.155.155.166";
    }
    return "";
}

QString GlobalConfig::europeServerIp(const QString &position) const
{
    Q_UNUSED(position)
    return QString();
}

QString GlobalConfig::northAmericaServerIp(const QString &position) const
{
    if(position == "New York") {
        return "166.1.43.111";
    }
    return "";
}

QString GlobalConfig::southAmericaServerIp(const QString &position) const
{
    Q_UNUSED(position)
    return QString();
}

void GlobalConfig::setCachedCRC(const QString &mapName, quint32 crc)
{
    QWriteLocker locker(&m_crcLock);
    m_crcCache.insert(mapName, crc);
    DebugHelper::recordTreeLog("global_config", QString("💾 已缓存地图 CRC: %1 -> 0x%2")
                                                    .arg(mapName, QString::number(crc, 16).toUpper()), 0, true);
}

quint32 GlobalConfig::getCachedCRC(const QString &mapName) const
{
    QReadLocker locker(&m_crcLock);
    return m_crcCache.value(mapName, 0);
}

QPoint GlobalConfig::globalCursorPos() const
{
    QPoint pos = QCursor::pos();
    DebugHelper::recordTreeLog("global_config", QString("🖱 全局鼠标坐标: QPoint(%1, %2)")
                                                    .arg(pos.x()).arg(pos.y()), 0, true);

    return pos;
}

QPoint GlobalConfig::trayNotifyAnchor(int panelW, int panelH) const
{
    // 锚定到主屏「工作区」右下角 = 任务栏上方、靠近系统托盘通知区
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen)
        return QPoint(8, 8);

    const QRect ag = screen->availableGeometry();
    const int margin = 8;
    const int w = qMax(1, panelW);
    const int h = qMax(1, panelH);
    int x = ag.x() + ag.width() - w - margin;
    int y = ag.y() + ag.height() - h - margin;
    if (x < ag.x())
        x = ag.x() + margin;
    if (y < ag.y())
        y = ag.y() + margin;
    return QPoint(x, y);
}

bool GlobalConfig::isCursorNearSystemTray(int pad) const
{
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen)
        return false;

    const QRect full = screen->geometry();
    const QRect ag = screen->availableGeometry();
    const int p = qMax(8, pad);

    // 任务栏占用的底/右/顶/左条带 + 托盘侧一角
    QRect zone;
    if (ag.bottom() < full.bottom()) {
        // 任务栏在底部：右下角托盘区
        zone = QRect(ag.right() - 220 - p, ag.bottom() - p, 220 + p * 2, full.bottom() - ag.bottom() + p * 2);
    } else if (ag.right() < full.right()) {
        // 任务栏在右侧
        zone = QRect(ag.right() - p, ag.bottom() - 220 - p, full.right() - ag.right() + p * 2, 220 + p * 2);
    } else if (ag.top() > full.top()) {
        // 任务栏在顶部
        zone = QRect(ag.right() - 220 - p, full.top() - p, 220 + p * 2, ag.top() - full.top() + p * 2);
    } else if (ag.left() > full.left()) {
        // 任务栏在左侧
        zone = QRect(full.left() - p, ag.bottom() - 220 - p, ag.left() - full.left() + p * 2, 220 + p * 2);
    } else {
        zone = QRect(full.right() - 220 - p, full.bottom() - 48 - p, 220 + p * 2, 48 + p * 2);
    }
    return zone.contains(QCursor::pos());
}

bool GlobalConfig::isClickedOutside(int x, int y, int w, int h, bool checkFocus) const
{
    // 1. 检查物理按键
    bool leftPressed = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool rightPressed = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;

    if (leftPressed || rightPressed) {

        // 2. 如果要求检查焦点
        if (checkFocus) {
            HWND foregroundWin = GetForegroundWindow();
            if (foregroundWin != NULL) {
                DWORD foregroundPid;
                GetWindowThreadProcessId(foregroundWin, &foregroundPid);
                // 如果当前前台窗口不属于本进程，直接忽略这次点击
                if (foregroundPid != GetCurrentProcessId()) {
                    return false;
                }
            }
        }

        // 3. 执行坐标判断
        QPoint cursorPos = QCursor::pos();
        QRect rect(x, y, w, h);
        return !rect.contains(cursorPos);
    }

    return false;
}

bool GlobalConfig::isHoveredOutside(int x, int y, int w, int h, bool checkFocus) const
{
    // 1. 如果要求检查焦点
    if (checkFocus) {
        HWND foregroundWin = GetForegroundWindow();
        if (foregroundWin != NULL) {
            DWORD foregroundPid;
            GetWindowThreadProcessId(foregroundWin, &foregroundPid);
            if (foregroundPid != GetCurrentProcessId()) {
                return true;
            }
        } else {
            return true;
        }
    }

    // 2. 坐标判断逻辑
    QPoint cursorPos = QCursor::pos();
    QRect rect(x, y, w, h);
    bool isOutside = !rect.contains(cursorPos);

    return isOutside;
}


void GlobalConfig::setIsLauncherLoggedIn(bool loggedIn) {
    if (m_isLauncherLoggedIn != loggedIn) {
        m_isLauncherLoggedIn = loggedIn;
        emit isLauncherLoggedInChanged();
    }
}

void GlobalConfig::setIsCredentialScreen(bool credentialScreen) {
    if (m_isCredentialScreen != credentialScreen) {
        m_isCredentialScreen = credentialScreen;
        emit isCredentialScreenChanged();
    }
}

void GlobalConfig::loadLoginConfig()
{
    static const QString LOG_TAG = "global_config";

    struct LoginCandidate {
        QString path;
        bool isReg = false;
        QString label;
    };

    const QString localPath = getConfigFilePath();
    const QString regRoot = getRegistryPath();
    const QString appDataPath = getAppDataConfigPath();

    QList<LoginCandidate> candidates;
    candidates.append({localPath, false, QStringLiteral("本地 INI")});
    candidates.append({regRoot, true, QStringLiteral("Windows 注册表")});
    candidates.append({appDataPath, false, QStringLiteral("AppData 目录")});

    const QStringList legacyRegs = legacyRegistryRoots();
    for (const QString &reg : legacyRegs) {
        if (reg.compare(regRoot, Qt::CaseInsensitive) == 0)
            continue;
        candidates.append({reg, true, QStringLiteral("历史注册表")});
    }
    const QStringList legacyInis = legacyAppDataConfigPaths();
    for (const QString &ini : legacyInis) {
        if (QFileInfo(ini).canonicalFilePath() == QFileInfo(appDataPath).canonicalFilePath())
            continue;
        candidates.append({ini, false, QStringLiteral("历史 AppData")});
    }

    bool loginLoaded = false;
    QString loadedFromLabel;
    bool loadedFromLegacy = false;
    bool decryptFailed = false;
    bool hadCiphertext = false;

    for (const LoginCandidate &c : candidates) {
        if (c.path.isEmpty())
            continue;
        if (!c.isReg && !QFile::exists(c.path))
            continue;

        QSettings settings(c.path, c.isReg ? QSettings::NativeFormat : QSettings::IniFormat);
        if (!c.isReg)
            settings.setIniCodec("UTF-8");

        settings.beginGroup("Login");
        QString user = settings.value("userName").toString().trimmed();
        if (user.isEmpty()) {
            settings.endGroup();
            continue;
        }

        m_rememberedUserName = user;
        m_rememberMe = settings.value("remember", false).toBool();
        QString loadedPassword;

        QString encryptedPass = settings.value("passWord", "").toString().trimmed();
        hadCiphertext = !encryptedPass.isEmpty();
        if (hadCiphertext) {
            const QString plain = decryptPassword(encryptedPass).trimmed();
            if (!plain.isEmpty()) {
                loadedPassword = plain;
                decryptFailed = false;
            } else {
                decryptFailed = true;
                DebugHelper::recordTreeLog(LOG_TAG,
                                           QString("⚠ [GlobalConfig] 登录密文存在但 DPAPI 解密失败，密码框将为空（来源: %1, 密文长度: %2）")
                                               .arg(c.label)
                                               .arg(encryptedPass.size()),
                                           0, true);
            }
        }
        settings.endGroup();

        {
            QWriteLocker locker(&m_configLock);
            m_savedPassword = loadedPassword;
        }

        loadedFromLabel = c.label;
        loadedFromLegacy = (c.label.startsWith(QStringLiteral("历史")));
        DebugHelper::recordTreeLog(LOG_TAG, "🔑 [GlobalConfig] 成功读取历史登录配置", 0, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 📂 配置来源: %1").arg(loadedFromLabel), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 👤 历史用户名: %1").arg(m_rememberedUserName), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🔐 密文: %1 | 解密: %2")
                                                .arg(hadCiphertext ? "有" : "无",
                                                     !loadedPassword.isEmpty() ? "成功"
                                                                               : (decryptFailed ? "失败" : "无密文")), 1, false);
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 💾 记住状态: %1 (包含密码: %2)")
                                                .arg(m_rememberMe ? "开启" : "关闭",
                                                     !loadedPassword.isEmpty() ? "是" : "否"), 1, true);

        setUserName(m_rememberedUserName);
        loginLoaded = true;
        break;
    }

    if (!loginLoaded) {
        DebugHelper::recordTreeLog(LOG_TAG, "ℹ [GlobalConfig] 未发现历史登录配置", 0, true);
        return;
    }

    // 任一端缺 Login、命中历史源、或解密失败需把用户名/开关补齐到三端时回写。
    // saveLoginConfig 在「记住=开且明文为空」时会保留已有密文，避免把坏解密写成清空。
    auto hasLoginUser = [](const QString &path, bool isReg) -> bool {
        if (path.isEmpty())
            return false;
        if (!isReg && !QFile::exists(path))
            return false;
        QSettings s(path, isReg ? QSettings::NativeFormat : QSettings::IniFormat);
        if (!isReg)
            s.setIniCodec("UTF-8");
        return !s.value(QStringLiteral("Login/userName")).toString().trimmed().isEmpty();
    };

    const bool localHasLogin = hasLoginUser(localPath, false);
    const bool regHasLogin = hasLoginUser(regRoot, true);
    const bool appDataHasLogin = hasLoginUser(appDataPath, false);
    const bool needResync = loadedFromLegacy || !localHasLogin || !regHasLogin || !appDataHasLogin || decryptFailed;

    if (needResync) {
        saveLoginConfig(m_rememberedUserName, savedPassword(), m_rememberMe);
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QString("♻ [GlobalConfig] 已将登录配置从 [%1] 回写到稳定三端 (local=%2 reg=%3 appdata=%4 decryptFail=%5)")
                                       .arg(loadedFromLabel)
                                       .arg(localHasLogin ? "有" : "无")
                                       .arg(regHasLogin ? "有" : "无")
                                       .arg(appDataHasLogin ? "有" : "无")
                                       .arg(decryptFailed ? "是" : "否"),
                                   0, true);
    }
}

void GlobalConfig::saveLoginConfig(const QString &user, const QString &pass, bool remember)
{
    static const QString LOG_TAG = "global_config";

    QString userToSave = user.trimmed();
    // 启动阶段输入框尚未填入记住的账号时，禁止用空用户名覆盖已保存的账号。
    if (userToSave.isEmpty()) {
        if (!m_rememberedUserName.trimmed().isEmpty()) {
            DebugHelper::recordTreeLog(LOG_TAG,
                                       QStringLiteral("⚠ [GlobalConfig] 拒绝用空用户名覆盖已保存账号: %1")
                                           .arg(m_rememberedUserName),
                                       0, true);
            return;
        }
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QStringLiteral("⚠ [GlobalConfig] 用户名为空，跳过登录配置写入"),
                                   0, true);
        return;
    }

    // 1. 更新内存状态
    setUserName(userToSave);
    if (m_rememberedUserName != userToSave) {
        m_rememberedUserName = userToSave;
        emit rememberedUserNameChanged();
    }
    setRememberMe(remember);

    // 2. 获取基础路径
    QString regRoot = getRegistryPath();
    QString localPath = getConfigFilePath();
    QString appDataPath = getAppDataConfigPath();

    auto readExistingEncPass = [&]() -> QString {
        auto readOne = [](const QString &path, bool isReg) -> QString {
            if (path.isEmpty())
                return {};
            if (!isReg && !QFile::exists(path))
                return {};
            QSettings s(path, isReg ? QSettings::NativeFormat : QSettings::IniFormat);
            if (!isReg)
                s.setIniCodec("UTF-8");
            return s.value(QStringLiteral("Login/passWord")).toString().trimmed();
        };
        const QString fromLocal = readOne(localPath, false);
        if (!fromLocal.isEmpty())
            return fromLocal;
        const QString fromAppData = readOne(appDataPath, false);
        if (!fromAppData.isEmpty())
            return fromAppData;
        return readOne(regRoot, true);
    };

    QString encPass;
    bool preservedCiphertext = false;
    if (!remember) {
        encPass.clear();
    } else if (!pass.isEmpty()) {
        encPass = encryptPassword(pass);
        if (encPass.isEmpty()) {
            const QString existing = readExistingEncPass();
            if (!existing.isEmpty()) {
                encPass = existing;
                preservedCiphertext = true;
                DebugHelper::recordTreeLog(LOG_TAG,
                                           QStringLiteral("⚠ [GlobalConfig] DPAPI 加密失败，保留已有登录密文，避免清空"),
                                           0, true);
            } else {
                DebugHelper::recordTreeLog(LOG_TAG,
                                           QStringLiteral("❌ [GlobalConfig] DPAPI 加密失败且无已有密文可保留"),
                                           0, true);
            }
        }
    } else {
        // 记住=开但明文为空（常见于解密失败后回写 / 仅勾选未输入）：禁止 remove(passWord)
        const QString existing = readExistingEncPass();
        if (!existing.isEmpty()) {
            encPass = existing;
            preservedCiphertext = true;
            DebugHelper::recordTreeLog(LOG_TAG,
                                       QStringLiteral("⚠ [GlobalConfig] 记住密码开启但明文为空，保留已有密文，不覆盖清空"),
                                       0, true);
        } else {
            DebugHelper::recordTreeLog(LOG_TAG,
                                       QStringLiteral("⚠ [GlobalConfig] 记住密码开启但明文为空，且三端均无密文可保留"),
                                       0, true);
        }
    }

    // 3. 定义一个通用的写入逻辑（remember=false 时显式清除密码；remember=true 且无新密文时保留）
    auto writeData = [&](QSettings &s, bool isReg) {
        if (!isReg) s.setIniCodec("UTF-8");

        s.beginGroup("Login");
        s.setValue("userName", userToSave);
        s.setValue("remember", remember);

        if (!remember) {
            s.remove("passWord");
        } else if (!encPass.isEmpty()) {
            s.setValue("passWord", encPass);
        }
        // remember=true 且 encPass 空：不动既有 passWord 键
        s.endGroup();
        s.sync();
    };

    // --- 执行同步 ---

    // 1. 同步到注册表
    QSettings regSettings(regRoot, QSettings::NativeFormat);
    writeData(regSettings, true);

    // 2. 同步到本地 INI
    QSettings localSettings(localPath, QSettings::IniFormat);
    writeData(localSettings, false);

    // 3. 同步到 AppData INI
    QSettings appDataSettings(appDataPath, QSettings::IniFormat);
    writeData(appDataSettings, false);

    // 4. 更新内存中的密码（保留密文场景下勿把已有明文冲成空）
    if (!pass.isEmpty() || !remember) {
        setSavedPassword(pass);
    } else if (savedPassword().isEmpty()) {
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QStringLiteral("ℹ [GlobalConfig] 明文未更新（解密失败或尚未输入），内存密码保持为空"),
                                   0, true);
    }

    DebugHelper::recordTreeLog(LOG_TAG, "💾 [GlobalConfig] 登录配置已成功同步至三端 (注册表 / 本地INI / AppData)", 0, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 👤 目标用户: %1").arg(userToSave), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 📂 路径: reg=%1 | local=%2 | appdata=%3")
                                            .arg(regRoot, localPath, appDataPath), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 🛡 记住密码: %1 (密文写入: %2%3)")
                                            .arg(remember ? "开启" : "关闭",
                                                 !encPass.isEmpty() ? "是" : "否",
                                                 preservedCiphertext ? QStringLiteral(", 保留旧密文") : QString()), 1, true);
}

QString GlobalConfig::encryptPassword(const QString &pass)
{
    static const QString LOG_TAG = "global_config";
    if (pass.isEmpty()) return "";

    QByteArray data = pass.toUtf8();
    DATA_BLOB input;
    input.pbData = reinterpret_cast<BYTE*>(data.data());
    input.cbData = static_cast<DWORD>(data.size());

    DATA_BLOB output;
    ZeroMemory(&output, sizeof(output));
    SetLastError(0);
    if (CryptProtectData(&input, nullptr, nullptr, nullptr, nullptr, 0, &output)) {
        QByteArray encryptedData(reinterpret_cast<char*>(output.pbData), static_cast<int>(output.cbData));
        LocalFree(output.pbData);
        const QByteArray b64 = encryptedData.toBase64();
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QString("🔒 [GlobalConfig] DPAPI 加密成功 (明文长度: %1, 密文Base64长度: %2)")
                                       .arg(pass.size())
                                       .arg(b64.size()),
                                   0, true);
        return QString::fromLatin1(b64);
    }

    const DWORD err = GetLastError();
    DebugHelper::recordTreeLog(LOG_TAG,
                               QString("❌ [GlobalConfig] DPAPI CryptProtectData 失败 (err=0x%1, 明文长度: %2)")
                                   .arg(err, 0, 16)
                                   .arg(pass.size()),
                               0, true);
    return "";
}

QString GlobalConfig::decryptPassword(const QString &pass)
{
    static const QString LOG_TAG = "global_config";
    if (pass.isEmpty()) return "";

    QByteArray data = QByteArray::fromBase64(pass.toUtf8());
    if (data.isEmpty()) {
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QString("❌ [GlobalConfig] 登录密文 Base64 解码失败 (原始长度: %1)").arg(pass.size()),
                                   0, true);
        return "";
    }

    DATA_BLOB input;
    input.pbData = reinterpret_cast<BYTE*>(data.data());
    input.cbData = static_cast<DWORD>(data.size());

    DATA_BLOB output;
    ZeroMemory(&output, sizeof(output));
    SetLastError(0);
    if (CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, 0, &output)) {
        QByteArray decryptedData(reinterpret_cast<char*>(output.pbData), static_cast<int>(output.cbData));
        LocalFree(output.pbData);
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QString("🔓 [GlobalConfig] DPAPI 解密成功 (密文字节: %1, 明文长度: %2)")
                                       .arg(data.size())
                                       .arg(QString::fromUtf8(decryptedData).size()),
                                   0, true);
        return QString::fromUtf8(decryptedData);
    }

    const DWORD err = GetLastError();
    DebugHelper::recordTreeLog(LOG_TAG,
                               QString("❌ [GlobalConfig] DPAPI CryptUnprotectData 失败 (err=0x%1, 密文字节: %2, Base64长度: %3)")
                                   .arg(err, 0, 16)
                                   .arg(data.size())
                                   .arg(pass.size()),
                               0, true);
    return "";
}

void GlobalConfig::setSavedPassword(const QString &pass)
{
    bool changed = false;
    {
        QWriteLocker locker(&m_configLock);
        if (m_savedPassword != pass) {
            m_savedPassword = pass;
            changed = true;
        }
    }
    if (changed) {
        emit savedPasswordChanged();
        QString maskedPass = pass.isEmpty() ? "(空)" : "******";
        DebugHelper::recordTreeLog("global_config", QString("🔒 全局密码已更新为: %1 (长度: %2)")
                                                        .arg(maskedPass)
                                                        .arg(pass.length()), 0, true);
    }
}

void GlobalConfig::setRememberMe(bool remember)
{
    if (m_rememberMe != remember) {
        m_rememberMe = remember;
        emit rememberMeChanged();

        // 1. 获取路径
        QString localPath = getConfigFilePath();
        QString appDataPath = getAppDataConfigPath();
        QString regLoginPath = getRegistryPath("Login");

        // 2. 定义同步 Lambda
        auto syncFunc = [&](const QString &path, bool isReg) {
            QSettings s(path, isReg ? QSettings::NativeFormat : QSettings::IniFormat);
            if (!isReg) s.setIniCodec("UTF-8");
            QString key = isReg ? "remember" : "Login/remember";

            s.setValue(key, remember);
            s.sync();
        };

        // 3. 三端同步写入
        syncFunc(localPath, false);
        syncFunc(regLoginPath, true);
        syncFunc(appDataPath, false);

        DebugHelper::recordTreeLog("global_config", QString("👤 全局记住密码状态已三端同步: %1")
                                                .arg(remember ? "开启" : "关闭"), 0, true);
    }
}

bool GlobalConfig::rememberMe() const
{
    return m_rememberMe;
}

QString GlobalConfig::rememberedUserName() const
{
    return m_rememberedUserName;
}

QString GlobalConfig::savedPassword() const
{
    QReadLocker locker(&m_configLock);
    return m_savedPassword;
}

void GlobalConfig::clearSession()
{
    RoomManager::instance().requestLeave();
    ClientManager::instance().logout();

    if (!m_rememberMe) {
        setSavedPassword("");
    }

    setUserName("");
    setApiToken("");
    setSilentMode(false);
    setIsLauncherLoggedIn(false);

    emit clearedSessionSuccessfully();
}

void GlobalConfig::resetClientId()
{
    static const QString LOG_TAG = "global_config";
    DebugHelper::recordTreeLog(LOG_TAG, "🔄 [GlobalConfig] 收到服务器指令：正在重置冲突的 ClientId...", 0, false);

    // 1. 清除内存中的旧 ID（短时持写锁，释放后再执行 QSettings 清除与重新初始化）
    {
        QWriteLocker locker(&m_configLock);
        m_clientId.clear();
    }

    // 2. 强制清除三端存储中的 uuid 键值，确保下一次初始化会生成全新的
    QString localPath = getConfigFilePath();
    QString appDataPath = getAppDataConfigPath();
    QString regClientPath = getRegistryPath("Client");

    // A. 清除注册表
    QSettings(regClientPath, QSettings::NativeFormat).remove("uuid");

    // B. 清除本地 INI
    QSettings localSettings(localPath, QSettings::IniFormat);
    localSettings.setIniCodec("UTF-8");
    localSettings.remove("Client/uuid");
    localSettings.sync();

    // C. 清除 AppData INI
    QSettings appSettings(appDataPath, QSettings::IniFormat);
    appSettings.setIniCodec("UTF-8");
    appSettings.remove("Client/uuid");
    appSettings.sync();

    // 3. 重新调用初始化逻辑：它会因为 m_clientId 为空而生成全新的 UUID 并同步到三端
    initializeclientId();

    DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ✨ [GlobalConfig] ClientId 重置完成，新 ID: %1").arg(clientId()), 1, true);
}

QString GlobalConfig::getConfigFilePath(const QString &fileName) const
{
    QString configPath = QDir(QCoreApplication::applicationDirPath()).filePath(fileName);
    DebugHelper::recordTreeLog("global_config", QString("📁 配置文件路径: %1").arg(configPath), 0, true);
    return configPath;
}

QString GlobalConfig::persistentDataRoot() const
{
    // GenericDataLocation = %APPDATA%（Roaming），不依赖 setApplicationName 时机
    QString roaming = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (roaming.isEmpty()) {
        roaming = QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::HomeLocation)
                                  + QStringLiteral("/AppData/Roaming"));
    }
    return QDir(roaming).filePath(organizationName() + QLatin1Char('/') + storageAppName());
}

QString GlobalConfig::getAppDataConfigPath(const QString &fileName) const
{
    QString appDataDir = persistentDataRoot();
    QDir dir(appDataDir);
    if (!dir.exists()) {
        dir.mkpath(".");
        DebugHelper::recordTreeLog("global_config",
                                   QString("📁 [System] 已自动创建不存在的 AppData 目录: %1").arg(appDataDir),
                                   0, true);
    }
    return dir.filePath(fileName);
}

QStringList GlobalConfig::legacyAppDataConfigPaths(const QString &fileName) const
{
    QString roaming = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (roaming.isEmpty())
        return {};

    QStringList paths;
    // 旧：applicationName 用了可翻译显示名「CC对战平台」
    paths << QDir(roaming).filePath(organizationName() + QStringLiteral("/CC对战平台/") + fileName);
    // 旧：未设置 OrganizationName 时 Qt 落到 %APPDATA%/War3Launcher
    paths << QDir(roaming).filePath(QStringLiteral("War3Launcher/") + fileName);
    // 安装器 writeAppConfig 使用的 NativeFormat 组织键
    paths << QDir(roaming).filePath(organizationName() + QStringLiteral("/CCBattlePlatform/") + fileName);
    // 再兼容一次 AppDataLocation 可能拼出的路径
    const QString qtAppData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!qtAppData.isEmpty())
        paths << QDir(qtAppData).filePath(fileName);

    paths.removeDuplicates();
    return paths;
}

QStringList GlobalConfig::legacyRegistryRoots() const
{
    return {
        QStringLiteral("HKEY_CURRENT_USER\\Software\\CC对战平台"),
        QStringLiteral("HKEY_CURRENT_USER\\Software\\CCBattlePlatform"),
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Wuxiancong\\CCBattlePlatform"),
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Wuxiancong\\War3Launcher")
    };
}

void GlobalConfig::mergeIniFile(const QString &sourcePath, const QString &targetPath)
{
    if (sourcePath.isEmpty() || targetPath.isEmpty() || !QFile::exists(sourcePath))
        return;
    if (QFileInfo(sourcePath).canonicalFilePath() == QFileInfo(targetPath).canonicalFilePath())
        return;

    QSettings src(sourcePath, QSettings::IniFormat);
    src.setIniCodec("UTF-8");
    QSettings dst(targetPath, QSettings::IniFormat);
    dst.setIniCodec("UTF-8");

    const QStringList keys = src.allKeys();
    for (const QString &key : keys) {
        const QVariant srcVal = src.value(key);
        if (!srcVal.isValid())
            continue;
        const QString srcText = srcVal.toString().trimmed();
        if (srcText.isEmpty() && srcVal.type() == QVariant::String)
            continue;

        const QVariant dstVal = dst.value(key);
        const bool dstEmpty = !dst.contains(key)
                              || (dstVal.type() == QVariant::String && dstVal.toString().trimmed().isEmpty());
        if (dstEmpty)
            dst.setValue(key, srcVal);
    }
    dst.sync();
}

void GlobalConfig::mergeRegistryTree(const QString &sourceRoot, const QString &targetRoot)
{
    if (sourceRoot.isEmpty() || targetRoot.isEmpty())
        return;
    if (sourceRoot.compare(targetRoot, Qt::CaseInsensitive) == 0)
        return;

    QSettings src(sourceRoot, QSettings::NativeFormat);
    QSettings dst(targetRoot, QSettings::NativeFormat);
    const QStringList keys = src.allKeys();
    if (keys.isEmpty())
        return;

    for (const QString &key : keys) {
        const QVariant srcVal = src.value(key);
        if (!srcVal.isValid())
            continue;
        const QVariant dstVal = dst.value(key);
        const bool dstEmpty = !dst.contains(key)
                              || (dstVal.type() == QVariant::String && dstVal.toString().trimmed().isEmpty());
        if (dstEmpty)
            dst.setValue(key, srcVal);
    }
    dst.sync();
}

void GlobalConfig::migrateLegacyPersistentStorage()
{
    static const QString LOG_TAG = "global_config";
    const QString canonicalIni = getAppDataConfigPath();
    const QString canonicalReg = getRegistryPath();

    bool migrated = false;
    const QStringList legacyInis = legacyAppDataConfigPaths();
    for (const QString &legacy : legacyInis) {
        if (!QFile::exists(legacy))
            continue;
        if (QFileInfo(legacy).canonicalFilePath() == QFileInfo(canonicalIni).canonicalFilePath())
            continue;
        mergeIniFile(legacy, canonicalIni);
        migrated = true;
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QString("♻ 已合并历史 AppData 配置: %1 → %2").arg(legacy, canonicalIni),
                                   0, false);
    }

    const QStringList legacyRegs = legacyRegistryRoots();
    for (const QString &legacy : legacyRegs) {
        QSettings probe(legacy, QSettings::NativeFormat);
        if (probe.allKeys().isEmpty())
            continue;
        mergeRegistryTree(legacy, canonicalReg);
        migrated = true;
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QString("♻ 已合并历史注册表: %1 → %2").arg(legacy, canonicalReg),
                                   0, false);
    }

    if (migrated) {
        DebugHelper::recordTreeLog(LOG_TAG,
                                   QString("✅ 持久化存储迁移完成 → AppData:%1 | Reg:%2")
                                       .arg(canonicalIni, canonicalReg),
                                   0, true);
    }
}

QString GlobalConfig::getRegistryPath(const QString &key)
{
    // 固定用 storageAppName，避免 setApplicationName(显示名) 后注册表根漂移
    QString path = QStringLiteral("HKEY_CURRENT_USER\\Software\\%1").arg(storageAppName());

    if (!key.isEmpty()) {
        path += QLatin1Char('\\') + key;
    }

    return path;
}

GlobalConfig::ServerName GlobalConfig::stringToServerName(const QString &str)
{
    static const QMap<QString, ServerName> nameToEnum = {
        {"CN1", CN1},
        {"CN2", CN2},
        {"US1", US1}
    };

    QString key = str.toUpper().trimmed();
    return nameToEnum.value(key, UNKNOWN);
}

QString GlobalConfig::serverNameToString(ServerName serverName) const
{
    static const QMap<ServerName, QString> enumToName = {
        {CN1, "CN1"},
        {CN2, "CN2"},
        {US1, "US1"}
    };
    return enumToName.value(serverName, "UNKNOWN");
}
