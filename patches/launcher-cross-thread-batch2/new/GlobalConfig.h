#ifndef GLOBALCONFIG_H
#define GLOBALCONFIG_H

#include <QHash>
#include <QPoint>
#include <QMutex>
#include <QCursor>
#include <QObject>
#include <QString>
#include <QReadWriteLock>

class GlobalConfig : public QObject
{
    Q_OBJECT
    // --- 1. 属性定义 (QML 响应式核心) ---
    // 注意：READ 和 WRITE 函数无需 Q_INVOKABLE
    Q_PROPERTY(QString appName READ appName CONSTANT)
    Q_PROPERTY(QString clientId READ clientId CONSTANT)
    Q_PROPERTY(QString hardwareId READ hardwareId CONSTANT)
    Q_PROPERTY(QString serverPort READ serverPort CONSTANT)
    Q_PROPERTY(QString buildNumber READ buildNumber CONSTANT)
    Q_PROPERTY(QStringList gameModes READ gameModes CONSTANT)
    Q_PROPERTY(QVariantList langModes READ langModes CONSTANT)
    Q_PROPERTY(QString bnetApiAddress READ bnetApiAddress CONSTANT)
    Q_PROPERTY(QString organizationName READ organizationName CONSTANT)
    Q_PROPERTY(bool isVip READ isVip WRITE setIsVip NOTIFY isVipChanged)
    Q_PROPERTY(QString userName READ userName WRITE setUserName NOTIFY userNameChanged)
    Q_PROPERTY(QString apiToken READ apiToken WRITE setApiToken NOTIFY apiTokenChanged)
    Q_PROPERTY(bool rememberMe READ rememberMe WRITE setRememberMe NOTIFY rememberMeChanged)
    Q_PROPERTY(bool silentMode READ silentMode WRITE setSilentMode NOTIFY silentModeChanged)
    Q_PROPERTY(QString rememberedUserName READ rememberedUserName NOTIFY rememberedUserNameChanged)
    Q_PROPERTY(QString savedPassword READ savedPassword WRITE setSavedPassword NOTIFY savedPasswordChanged)
    Q_PROPERTY(QStringList targetLanguages READ targetLanguages WRITE setTargetLanguages NOTIFY targetLanguagesChanged)
    Q_PROPERTY(QString war3TargetVersion READ war3TargetVersion WRITE setWar3TargetVersion NOTIFY war3TargetVersionChanged)
    Q_PROPERTY(bool isLauncherLoggedIn READ isLauncherLoggedIn WRITE setIsLauncherLoggedIn NOTIFY isLauncherLoggedInChanged)
    Q_PROPERTY(bool isCredentialScreen READ isCredentialScreen WRITE setIsCredentialScreen NOTIFY isCredentialScreenChanged)
    Q_PROPERTY(QString war3TargetLanguage READ war3TargetLanguage WRITE setWar3TargetLanguage NOTIFY war3TargetLanguageChanged)

public:
    // 禁止拷贝和赋值
    GlobalConfig(const GlobalConfig &) = delete;
    GlobalConfig &operator=(const GlobalConfig &) = delete;

    // 获取单例实例
    static GlobalConfig &instance();

    enum UserStatus
    {
        StatusOffline = 0,
        StatusOnline = 1,
        StatusInRoom = 2,
        StatusMatching = 3,
        StatusStarting = 4,
        StatusGaming = 5,
        StatusEnding = 6
    };
    Q_ENUM(UserStatus)

    enum ServerName
    {
        CN1,
        CN2,
        US1,
        UNKNOWN
    };
    Q_ENUM(ServerName)

    bool isVip() const;
    void setIsVip(bool isVip);

    bool silentMode() const;
    Q_INVOKABLE void setSilentMode(bool silentMode);

    Q_INVOKABLE QString war3TargetLanguage() const;
    void setWar3TargetLanguage(const QString &version);

    Q_INVOKABLE QString war3TargetVersion() const;
    void setWar3TargetVersion(const QString &version);

    Q_INVOKABLE QStringList targetLanguages() const;
    void setTargetLanguages(const QStringList &languages);

    QString userName() const;
    Q_INVOKABLE void setUserName(const QString &name);

    QString apiToken() const;
    Q_INVOKABLE void setApiToken(const QString &token);

    QString savedPassword() const;
    Q_INVOKABLE void setSavedPassword(const QString &pass);

    bool rememberMe() const;
    Q_INVOKABLE void setRememberMe(bool remember);

    QString rememberedUserName() const;

    QStringList gameModes() const;
    QVariantList langModes() const;

    Q_INVOKABLE void clearSession();
    Q_INVOKABLE void resetClientId();
    Q_INVOKABLE void setIsLauncherLoggedIn(bool loggedIn);
    Q_INVOKABLE void setIsCredentialScreen(bool credentialScreen);
    Q_INVOKABLE bool isLauncherLoggedIn() const { return m_isLauncherLoggedIn; }
    Q_INVOKABLE bool isCredentialScreen() const { return m_isCredentialScreen; }
    Q_INVOKABLE void saveLoginConfig(const QString &user, const QString &pass, bool remember);

    // 工具类函数
    Q_INVOKABLE QPoint globalCursorPos() const;
    Q_INVOKABLE bool isClickedOutside(int x, int y, int w, int h, bool checkFocus = false) const;
    Q_INVOKABLE bool isHoveredOutside(int x, int y, int w, int h, bool checkFocus = false) const;
    /// 托盘通知面板锚点：主屏工作区右下角（任务栏系统托盘上方）
    Q_INVOKABLE QPoint trayNotifyAnchor(int panelW, int panelH) const;
    /// 光标是否在系统托盘角区域（用于 Hover 弹出通知）
    Q_INVOKABLE bool isCursorNearSystemTray(int pad = 24) const;

    // 常量/配置类只读接口
    Q_INVOKABLE QString appName() const;
    Q_INVOKABLE QString clientId() const;
    Q_INVOKABLE QString hardwareId() const;
    Q_INVOKABLE QString buildNumber() const;
    Q_INVOKABLE QString storageAppName() const;
    Q_INVOKABLE QString organizationName() const;
    Q_INVOKABLE QString userStatus(int status) const;

    // 地址端口
    Q_INVOKABLE quint16 serverPort() const;
    Q_INVOKABLE QString bnetApiAddress() const;
    Q_INVOKABLE QString serverAddresses(quint32 index = 0) const;
    Q_INVOKABLE QString serverNameForAddress(const QString &address) const;

    /**
     * @brief 战网（bnetd 6112）主机覆盖：本地 War3Server 联调时由 AiControl 按 DebugConfig.ini [AiControl] Host 设置。
     * 影响：注册表 War3 网关、启动前网关校验、Launcher 注册账号、掉线自动重登。空串表示不覆盖。
     */
    void setBnetHostOverride(const QString &host);
    Q_INVOKABLE QString bnetHostOverride() const;
    /**
     * @brief HTTP API 基址覆盖（含 /api）。本地 Angular SSR（:4000）与 bnet Host 端口不同，
     * 由 AiControl 读 DebugConfig.ini [AiControl] ApiBase 设置，例如 http://127.0.0.1:4000/api
     */
    void setBnetApiBaseOverride(const QString &apiBase);
    Q_INVOKABLE QString bnetApiBaseOverride() const;
    /** 实际使用的战网主机：有覆盖用覆盖，否则 CN1 */
    Q_INVOKABLE QString bnetLoginHost() const;

    // STUN/网络配置
    Q_INVOKABLE quint16 stunPort() const;
    Q_INVOKABLE QString stunRealm() const;
    Q_INVOKABLE QString stunUserName() const;
    Q_INVOKABLE QString stunPassword() const;

    // 服务器 IP 查询
    Q_INVOKABLE QString asiaServerIp(const QString &position) const;
    Q_INVOKABLE QString europeServerIp(const QString &position) const;
    Q_INVOKABLE QString northAmericaServerIp(const QString &position) const;
    Q_INVOKABLE QString southAmericaServerIp(const QString &position) const;

    // 静态转换工具
    Q_INVOKABLE ServerName stringToServerName(const QString &str);
    Q_INVOKABLE QString serverNameToString(ServerName serverName) const;

    QByteArray appSecret() const;
    void ensurePersistentStorageReady();
    QString getRegistryPath(const QString &key = "");
    quint32 getCachedCRC(const QString &mapName) const;
    void setCachedCRC(const QString &mapName, quint32 crc);
    QString getConfigFilePath(const QString &fileName = "GameConfig.ini") const;
    QString getAppDataConfigPath(const QString &fileName = "GameConfig.ini") const;

signals:
    void isVipChanged();
    void userNameChanged();
    void apiTokenChanged();
    void rememberMeChanged();
    void silentModeChanged();
    void savedPasswordChanged();
    void targetLanguagesChanged();
    void war3TargetVersionChanged();
    void war3TargetLanguageChanged();
    void isLauncherLoggedInChanged();
    void isCredentialScreenChanged();
    void rememberedUserNameChanged();
    void clearedSessionSuccessfully();
    void alwaysShowSettingsButtonChanged();

private:
    explicit GlobalConfig(QObject *parent = nullptr);

    void loadLoginConfig();
    void initializeclientId();
    QString persistentDataRoot() const;
    void migrateLegacyPersistentStorage();
    QStringList legacyRegistryRoots() const;
    QString encryptPassword(const QString &pass);
    QString decryptPassword(const QString &pass);
    static void mergeIniFile(const QString &sourcePath, const QString &targetPath);
    static void mergeRegistryTree(const QString &sourceRoot, const QString &targetRoot);
    QStringList legacyAppDataConfigPaths(const QString &fileName = "GameConfig.ini") const;

    QString m_clientId;
    QString m_hardwareId;
    bool m_isVip = false;
    QString m_userName = "";
    QString m_apiToken;
    QString m_savedPassword;
    bool m_silentMode = false;
    bool m_rememberMe = false;
    QString m_rememberedUserName;
    bool m_isLauncherLoggedIn = false;
    bool m_isCredentialScreen = true;
    QString m_war3TargetVersion = "1.27.0.52240";
    QString m_bnetHostOverride; // 见 setBnetHostOverride；可能被后台线程读取，经 m_bnetHostLock 保护
    QString m_bnetApiBaseOverride; // 见 setBnetApiBaseOverride；与 Host 分离（API 常带 :4000）
    mutable QReadWriteLock m_bnetHostLock;
    mutable QReadWriteLock m_configLock; // 保护 m_clientId / m_hardwareId / m_userName / m_savedPassword 的跨线程读写
    QString m_war3TargetLanguage = "简体中文";
    QStringList m_targetLanguages = {
        "zh_CN", "zh_TW", "en", "ru", "es", "de", "fr", "it", "ja", "ko",
        "th", "vi", "pl", "pt", "uk", "ar", "bg", "ca", "cs", "da", "fi",
        "gd", "he", "hu", "lv", "sk", "tr", "uz"
    };

    ServerName m_serverNames[3] = {
        GlobalConfig::CN1,
        GlobalConfig::CN2,
        GlobalConfig::US1
    };

    mutable QReadWriteLock m_crcLock;
    QHash<QString, quint32> m_crcCache;
};

#endif // GLOBALCONFIG_H
