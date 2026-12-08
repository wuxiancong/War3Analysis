#include "AiControlManager.h"

#include "../functions/MainUIFunction.h"

#include "../managers/SettingsManager.h"
#include "../managers/VersionManager.h"
#include "../managers/NetworkManager.h"
#include "../managers/ClientManager.h"
#include "../managers/ThreadManager.h"
#include "../managers/RoomManager.h"
#include "../managers/GameManager.h"
#include "../managers/IpcManager.h"
#include "../managers/MapManager.h"

#include "../shared/DotaItemShopAbbrev.h"
#include "../shared/DotaTavernAbbrev.h"
#include "../shared/DotaHeroAbbrev.h"
#include "../shared/SharedMemory.h"
#include "../shared/DotaActiveItemAbbrev.h"
#include "../shared/AiTactics.h"

#include "../helpers/ProcessHelper.h"
#include "../helpers/DebugHelper.h"
#include "../helpers/PathHelper.h"

#include "../GlobalConfig.h"
#include "../Protocol.h"

#include <QNetworkAccessManager>
#include <QNetworkInterface>
#include <QCoreApplication>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QHostAddress>
#include <QJsonObject>
#include <QEventLoop>
#include <QHash>
#include <QTcpServer>
#include <QTcpSocket>
#include <QFileInfo>
#include <QSettings>
#include <QUrl>
#include <QDir>

#include <algorithm>
#include <memory>
#include <vector>

// 测试账号邮箱模板：{user} 替换为小写账号名
static const QString kDefaultTestEmailTemplate = QStringLiteral("{user}@ccdzpt.com");

#include <QTimer>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

static const QString LOG_TAG = QStringLiteral("ai_control");
// RemoteControl 单行命令上限（say/text 等最长也远小于此）
static constexpr qint64 kRemoteMaxLineBytes = 8192;

#ifdef Q_OS_WIN
// ---- RemoteControl 窗口输入辅助：Launcher（管理员）向 War3 窗口投递消息，绕开外部进程的 UIPI 限制 ----
static HWND aiFindWar3Window()
{
    HWND hwnd = FindWindowW(L"Warcraft III", nullptr);
    if (!hwnd)
        hwnd = FindWindowW(nullptr, L"Warcraft III");
    return hwnd;
}

static bool aiFocusWar3Window()
{
    HWND hwnd = aiFindWar3Window();
    if (!hwnd)
        return false;
    if (IsIconic(hwnd))
        ShowWindow(hwnd, SW_RESTORE);
    // 借用前台线程输入队列，保证 SetForegroundWindow 生效
    const DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    const DWORD myThread = GetCurrentThreadId();
    if (fgThread && fgThread != myThread)
        AttachThreadInput(myThread, fgThread, TRUE);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    if (fgThread && fgThread != myThread)
        AttachThreadInput(myThread, fgThread, FALSE);
    return true;
}

static bool aiControlWar3Window(const QString &action, QString *outDesc)
{
    HWND hwnd = aiFindWar3Window();
    if (!hwnd || !IsWindow(hwnd)) {
        if (outDesc) *outDesc = QStringLiteral("war3 window not found");
        return false;
    }

    static HWND s_savedHwnd = nullptr;
    static LONG s_savedStyle = 0;
    static LONG s_savedExStyle = 0;
    static RECT s_savedRect = {};
    static bool s_isBorderless = false;
    if (s_savedHwnd != hwnd) {
        s_savedHwnd = hwnd;
        s_savedStyle = 0;
        s_savedExStyle = 0;
        s_isBorderless = false;
    }

    auto restoreNormalStyleIfBorderless = [&]() {
        if (!s_isBorderless) return;
        const LONG st = (s_savedStyle != 0) ? s_savedStyle : static_cast<LONG>(WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowLongW(hwnd, GWL_STYLE, st);
        if (s_savedExStyle != 0)
            SetWindowLongW(hwnd, GWL_EXSTYLE, s_savedExStyle);
        const int sw = s_savedRect.right - s_savedRect.left;
        const int sh = s_savedRect.bottom - s_savedRect.top;
        if (sw > 100 && sh > 100) {
            SetWindowPos(hwnd, HWND_NOTOPMOST, s_savedRect.left, s_savedRect.top, sw, sh,
                         SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        } else {
            SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
        s_isBorderless = false;
    };

    auto enterBorderless = [&]() {
        if (IsIconic(hwnd))
            ShowWindow(hwnd, SW_RESTORE);
        if (!s_isBorderless) {
            if (IsZoomed(hwnd))
                ShowWindow(hwnd, SW_RESTORE);
            s_savedStyle = GetWindowLongW(hwnd, GWL_STYLE);
            s_savedExStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);
            GetWindowRect(hwnd, &s_savedRect);
        }
        LONG style = GetWindowLongW(hwnd, GWL_STYLE);
        style &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU);
        style |= WS_POPUP | WS_VISIBLE;
        SetWindowLongW(hwnd, GWL_STYLE, style);
        LONG exStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);
        exStyle &= ~(WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE);
        SetWindowLongW(hwnd, GWL_EXSTYLE, exStyle);

        HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        RECT rc = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
        if (hMon && GetMonitorInfoW(hMon, &mi))
            rc = mi.rcMonitor;
        SetWindowPos(hwnd, HWND_TOP, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        s_isBorderless = true;
    };

    const QString act = action.trimmed().toLower();
    if (act == QLatin1String("status") || act == QLatin1String("state")) {
        RECT rc = {};
        GetWindowRect(hwnd, &rc);
        const QString st = s_isBorderless ? QStringLiteral("borderless")
                         : IsIconic(hwnd) ? QStringLiteral("minimized")
                         : IsZoomed(hwnd) ? QStringLiteral("maximized")
                                          : QStringLiteral("normal");
        if (outDesc)
            *outDesc = QStringLiteral("state=%1 size=%2x%3")
                           .arg(st)
                           .arg(rc.right - rc.left)
                           .arg(rc.bottom - rc.top);
        return true;
    }

    QString stName;
    if (act == QLatin1String("borderless") || act == QLatin1String("fullwindow") || act == QLatin1String("fs")
        || (act == QLatin1String("toggle") && !s_isBorderless)) {
        enterBorderless();
        stName = QStringLiteral("borderless");
    } else if (act == QLatin1String("toggle") && s_isBorderless) {
        restoreNormalStyleIfBorderless();
        ShowWindow(hwnd, SW_RESTORE);
        stName = QStringLiteral("normal");
    } else if (act == QLatin1String("max") || act == QLatin1String("maximize")) {
        restoreNormalStyleIfBorderless();
        ShowWindow(hwnd, SW_MAXIMIZE);
        stName = QStringLiteral("maximized");
    } else if (act == QLatin1String("min") || act == QLatin1String("minimize")) {
        ShowWindow(hwnd, SW_MINIMIZE);
        stName = QStringLiteral("minimized");
    } else if (act == QLatin1String("restore") || act == QLatin1String("normal")) {
        restoreNormalStyleIfBorderless();
        ShowWindow(hwnd, SW_RESTORE);
        stName = QStringLiteral("normal");
    } else {
        if (outDesc) *outDesc = QStringLiteral("unknown action: %1").arg(action);
        return false;
    }

    RECT rc = {};
    GetWindowRect(hwnd, &rc);
    if (outDesc)
        *outDesc = QStringLiteral("state=%1 size=%2x%3")
                       .arg(stName)
                       .arg(rc.right - rc.left)
                       .arg(rc.bottom - rc.top);
    return true;
}

// 键名 → 虚拟键码；支持 space/enter/esc/tab/back/up/down/left/right/f1-f12/单字符/十进制或 0x 十六进制
static int aiParseVirtualKey(const QString &token)
{
    const QString t = token.trimmed().toLower();
    if (t.isEmpty()) return 0;
    if (t == QLatin1String("space")) return VK_SPACE;
    if (t == QLatin1String("enter") || t == QLatin1String("return")) return VK_RETURN;
    if (t == QLatin1String("esc") || t == QLatin1String("escape")) return VK_ESCAPE;
    if (t == QLatin1String("tab")) return VK_TAB;
    if (t == QLatin1String("back") || t == QLatin1String("backspace")) return VK_BACK;
    if (t == QLatin1String("up")) return VK_UP;
    if (t == QLatin1String("down")) return VK_DOWN;
    if (t == QLatin1String("left")) return VK_LEFT;
    if (t == QLatin1String("right")) return VK_RIGHT;
    if (t.size() >= 2 && t[0] == QLatin1Char('f')) {
        bool ok = false;
        const int n = t.mid(1).toInt(&ok);
        if (ok && n >= 1 && n <= 12) return VK_F1 + n - 1;
    }
    if (t.size() == 1) {
        const SHORT vk = VkKeyScanW(t[0].unicode());
        if (vk != -1) return vk & 0xFF;
    }
    bool ok = false;
    const int v = t.startsWith(QLatin1String("0x")) ? t.mid(2).toInt(&ok, 16) : t.toInt(&ok);
    return (ok && v > 0 && v < 256) ? v : 0;
}

static bool aiPostKeyToWar3(int vk)
{
    HWND hwnd = aiFindWar3Window();
    if (!hwnd || vk <= 0)
        return false;
    const UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
    const LPARAM down = 1 | (static_cast<LPARAM>(scan) << 16);
    const LPARAM up = down | (static_cast<LPARAM>(1) << 30) | (static_cast<LPARAM>(1) << 31);
    PostMessageW(hwnd, WM_KEYDOWN, static_cast<WPARAM>(vk), down);
    PostMessageW(hwnd, WM_KEYUP, static_cast<WPARAM>(vk), up);
    return true;
}

static bool aiPostTextToWar3(const QString &text)
{
    HWND hwnd = aiFindWar3Window();
    if (!hwnd)
        return false;
    for (const QChar ch : text)
        PostMessageW(hwnd, WM_CHAR, static_cast<WPARAM>(ch.unicode()), 1);
    return true;
}

// fx/fy 为客户区 0..1 比例坐标
static bool aiPostClickToWar3(double fx, double fy, bool rightButton)
{
    HWND hwnd = aiFindWar3Window();
    if (!hwnd)
        return false;
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int x = static_cast<int>((rc.right - rc.left) * qBound(0.0, fx, 1.0));
    const int y = static_cast<int>((rc.bottom - rc.top) * qBound(0.0, fy, 1.0));
    const LPARAM pos = MAKELPARAM(x, y);
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, pos);
    PostMessageW(hwnd, rightButton ? WM_RBUTTONDOWN : WM_LBUTTONDOWN,
                 rightButton ? MK_RBUTTON : MK_LBUTTON, pos);
    PostMessageW(hwnd, rightButton ? WM_RBUTTONUP : WM_LBUTTONUP, 0, pos);
    return true;
}
#endif // Q_OS_WIN

AiControlManager &AiControlManager::instance()
{
    static AiControlManager instance;
    return instance;
}

AiControlManager::AiControlManager(QObject *parent)
    : QObject(parent)
{
    m_startupTimer = new QTimer(this);
    m_startupTimer->setSingleShot(true);
    connect(m_startupTimer, &QTimer::timeout, this, &AiControlManager::onStartupDelayElapsed);

    m_stepDelayTimer = new QTimer(this);
    m_stepDelayTimer->setSingleShot(true);
    connect(m_stepDelayTimer, &QTimer::timeout, this, &AiControlManager::onStepDelayElapsed);

    m_stepTimeoutTimer = new QTimer(this);
    m_stepTimeoutTimer->setSingleShot(true);
    connect(m_stepTimeoutTimer, &QTimer::timeout, this, &AiControlManager::onStepTimeout);

    setObjectName(QStringLiteral("AiControlManager"));
    ThreadManager::instance().registerInstance(this, QStringLiteral("AiControlManager"));

    loadConfig();

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🤖 [AiControl] 初始化完成 | enabled=%1 autoStart=%2")
            .arg(m_enabled ? "true" : "false")
            .arg(m_autoStart ? "true" : "false"),
        0, true);

    if (m_enabled && m_autoStart) {
        // 等主线程事件循环与 NetworkManager 线程就绪后再跑
        m_startupTimer->start(qMax(0, m_startupDelayMs));
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("└─ ⏱ 已预约自动启动，延迟 %1 ms").arg(m_startupDelayMs),
            1, true);
    }
}

AiControlManager::~AiControlManager()
{
    cleanup();
}

void AiControlManager::cleanup()
{
    stopAutomation();
    stopRemoteControlServer();
    disconnectSignals();
    this->disconnect();
}

void AiControlManager::reloadConfig()
{
    loadConfig();
}

bool AiControlManager::isRemoteControlListening() const
{
    return m_remoteServer && m_remoteServer->isListening();
}

void AiControlManager::ensureRemoteControlServer()
{
    if (!m_enabled || !m_remoteControlEnabled) {
        stopRemoteControlServer();
        return;
    }

    if (!m_remoteServer) {
        m_remoteServer = new QTcpServer(this);
        connect(m_remoteServer, &QTcpServer::newConnection,
                this, &AiControlManager::onRemoteNewConnection);
    }

    if (m_remoteServer->isListening()) {
        if (m_remoteServer->serverPort() == m_remoteControlPort)
            return;
        m_remoteServer->close();
    }

    if (!m_remoteServer->listen(QHostAddress::LocalHost, m_remoteControlPort)) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("❌ [AiControl] RemoteControl 监听失败 127.0.0.1:%1 | %2")
                .arg(m_remoteControlPort)
                .arg(m_remoteServer->errorString()),
            0, true);
        emit remoteControlChanged();
        return;
    }

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("✅ [AiControl] RemoteControl 已监听 127.0.0.1:%1（cmd: start|host|startgame|stop|status）")
            .arg(m_remoteServer->serverPort()),
        0, true);
    emit remoteControlChanged();
}

void AiControlManager::stopRemoteControlServer()
{
    if (!m_remoteServer)
        return;

    const bool wasListening = m_remoteServer->isListening();
    m_remoteServer->close();
    const auto sockets = m_remoteServer->findChildren<QTcpSocket *>();
    for (QTcpSocket *socket : sockets)
        socket->disconnectFromHost();

    if (wasListening) {
        DebugHelper::recordTreeLog(
            LOG_TAG, QStringLiteral("🛑 [AiControl] RemoteControl 已停止监听"), 0, true);
        emit remoteControlChanged();
    }
}

QString AiControlManager::statusLine() const
{
    return QStringLiteral("OK enabled=%1 running=%2 state=%3 lastError=%4 remote=%5:%6 testMode=%7 testUser=%8 windowMode=%9 displayMode=%10")
        .arg(m_enabled ? QStringLiteral("1") : QStringLiteral("0"))
        .arg(m_running ? QStringLiteral("1") : QStringLiteral("0"))
        .arg(stateText())
        .arg(m_lastError.isEmpty() ? QStringLiteral("-") : m_lastError)
        .arg(isRemoteControlListening() ? QStringLiteral("127.0.0.1") : QStringLiteral("off"))
        .arg(m_remoteControlPort)
        .arg(m_testMode ? QStringLiteral("1") : QStringLiteral("0"))
        .arg(m_testUserName)
        .arg(m_windowMode ? QStringLiteral("1") : QStringLiteral("0"))
        .arg(SettingsManager::instance().displayMode());
}

QString AiControlManager::handleRemoteCommand(const QString &line)
{
    const QString cmd = line.trimmed().toLower();
    if (cmd.isEmpty())
        return QStringLiteral("ERR empty");

    // 脱敏：login/creds/credentials <user> <pass> 只记录用户名
    QString logCmd = cmd;
    {
        const QStringList logParts = cmd.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (logParts.size() >= 3
            && (logParts[0] == QLatin1String("login") || logParts[0] == QLatin1String("creds")
                || logParts[0] == QLatin1String("credentials"))) {
            logCmd = logParts[0] + QLatin1Char(' ') + logParts[1] + QStringLiteral(" ***");
        }
    }
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("📥 [AiControl] RemoteControl 收到: %1").arg(logCmd),
        0, true);

    if (cmd == QLatin1String("ping"))
        return QStringLiteral("OK pong");
    if (cmd == QLatin1String("status") || cmd == QLatin1String("state"))
        return statusLine();
    if (cmd == QLatin1String("reload")) {
        reloadConfig();
        return QStringLiteral("OK reloaded ") + statusLine();
    }
    if (cmd == QLatin1String("testmode") || cmd == QLatin1String("debugmode")) {
        QStringList parts = line.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() >= 2) {
            const QString v = parts[1].toLower();
            const bool on = (v == QLatin1String("1") || v == QLatin1String("true")
                             || v == QLatin1String("on") || v == QLatin1String("yes"));
            const bool off = (v == QLatin1String("0") || v == QLatin1String("false")
                              || v == QLatin1String("off") || v == QLatin1String("no"));
            if (!on && !off)
                return QStringLiteral("ERR usage: testmode on|off");
            setTestMode(on);
        }
        return QStringLiteral("OK testMode=%1 testUser=%2")
            .arg(m_testMode ? QStringLiteral("1") : QStringLiteral("0"), m_testUserName);
    }
    // borderless [on|off|toggle|status]：直接切换运行中 War3 的无边框窗口化全屏
    if (cmd == QLatin1String("borderless") || cmd.startsWith(QLatin1String("borderless "))) {
#ifdef Q_OS_WIN
        const QStringList parts = line.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const QString v = (parts.size() >= 2) ? parts[1].toLower() : QStringLiteral("toggle");
        QString act;
        if (v == QLatin1String("1") || v == QLatin1String("on") || v == QLatin1String("true"))
            act = QStringLiteral("borderless");
        else if (v == QLatin1String("0") || v == QLatin1String("off") || v == QLatin1String("false"))
            act = QStringLiteral("restore");
        else if (v == QLatin1String("toggle"))
            act = QStringLiteral("toggle");
        else if (v == QLatin1String("status") || v == QLatin1String("state"))
            act = QStringLiteral("status");
        else
            return QStringLiteral("ERR usage: borderless [on|off|toggle|status]");
        QString desc;
        return aiControlWar3Window(act, &desc) ? (QStringLiteral("OK borderless ") + desc)
                                               : (QStringLiteral("ERR borderless: ") + desc);
#else
        return QStringLiteral("ERR borderless: unsupported platform");
#endif
    }
    // window [on|off|borderless|max|min|restore|toggle|status] | windowmode ... | displaymode window|fullscreen
    if (cmd == QLatin1String("window") || cmd.startsWith(QLatin1String("window "))
        || cmd == QLatin1String("windowmode") || cmd.startsWith(QLatin1String("windowmode "))
        || cmd == QLatin1String("displaymode") || cmd.startsWith(QLatin1String("displaymode "))) {
        const QStringList parts = line.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const bool isWindowCmd = (parts.size() >= 1 && parts[0].toLower() == QLatin1String("window"));
        if (isWindowCmd && parts.size() >= 2) {
            const QString v = parts[1].toLower();
            if (v == QLatin1String("borderless") || v == QLatin1String("fullwindow") || v == QLatin1String("fs")
                || v == QLatin1String("max") || v == QLatin1String("maximize")
                || v == QLatin1String("min") || v == QLatin1String("minimize")
                || v == QLatin1String("restore") || v == QLatin1String("normal")
                || v == QLatin1String("toggle") || v == QLatin1String("status") || v == QLatin1String("state")) {
#ifdef Q_OS_WIN
                QString desc;
                return aiControlWar3Window(v, &desc) ? (QStringLiteral("OK window ") + desc)
                                                     : (QStringLiteral("ERR window: ") + desc);
#else
                return QStringLiteral("ERR window: unsupported platform");
#endif
            }
        }
        if (parts.size() >= 2) {
            const QString v = parts[1].toLower();
            const bool on = (v == QLatin1String("1") || v == QLatin1String("true")
                             || v == QLatin1String("on") || v == QLatin1String("yes")
                             || v == QLatin1String("window") || v == QLatin1String("windowed"));
            const bool off = (v == QLatin1String("0") || v == QLatin1String("false")
                              || v == QLatin1String("off") || v == QLatin1String("no")
                              || v == QLatin1String("fullscreen") || v == QLatin1String("full")
                              || v == QLatin1String("nativefullscr"));
            if (!on && !off)
                return QStringLiteral("ERR usage: window [on|off|borderless|max|min|restore|toggle|status] | displaymode window|fullscreen");
            setWindowMode(on);
            if (!applyWindowMode())
                return QStringLiteral("ERR windowMode apply failed");
        }
        return QStringLiteral("OK windowMode=%1 displayMode=%2 (%3)")
            .arg(m_windowMode ? QStringLiteral("1") : QStringLiteral("0"))
            .arg(SettingsManager::instance().displayMode())
            .arg(SettingsManager::instance().displayMode() == 1
                     ? QStringLiteral("window")
                     : QStringLiteral("fullscreen"));
    }
    if (cmd == QLatin1String("stop")) {
        stopAutomation();
        return QStringLiteral("OK stopped ") + statusLine();
    }
    // versions：列出支持的游戏版本
    if (cmd == QLatin1String("versions")) {
        return QStringLiteral("OK versions=%1").arg(supportedGameVersions().join(QLatin1Char(',')));
    }
    // version [完整版本|前缀|auto]：查看 / 切换登录使用的游戏版本
    if (cmd == QLatin1String("version") || cmd.startsWith(QLatin1String("version "))
        || cmd == QLatin1String("gameversion") || cmd.startsWith(QLatin1String("gameversion "))) {
        const QStringList parts = line.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() < 2) {
            const QString installed = installedGameVersion();
            return QStringLiteral("OK gameVersion=%1 installed=%2 match=%3")
                .arg(currentGameVersion(),
                     installed.isEmpty() ? QStringLiteral("-") : installed,
                     installed == currentGameVersion() ? QStringLiteral("1") : QStringLiteral("0"));
        }
        return switchGameVersion(parts[1]);
    }

    // move / pick / random / heroes — 对局调试（不要求 Enabled/running；RemoteControl 常开即可）
    {
        QStringList parts = line.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (!parts.isEmpty()) {
            const QString head = parts[0].toLower();
            // minimap ping <x> <y> [z]  |  -minimap ping ...  |  /minimap ping ...：小地图信号（Alt+点击 ping）
            // minimap move <x> <y>      |  -minimap move ...  |  /minimap move ...：移动本地镜头（SetCameraPosition）
            const bool isMinimap = (head == QLatin1String("minimap")
                                    || head == QLatin1String("/minimap")
                                    || head == QLatin1String("-minimap"));
            if (isMinimap) {
                const QString sub = parts.size() >= 2 ? parts[1].toLower() : QString();
                if (sub == QLatin1String("move")) {
                    if (parts.size() < 4)
                        return QStringLiteral("ERR usage: minimap move <x> <y>");
                    bool okMoveX = false, okMoveY = false;
                    const float mx = parts[2].toFloat(&okMoveX);
                    const float my = parts[3].toFloat(&okMoveY);
                    if (!okMoveX || !okMoveY)
                        return QStringLiteral("ERR bad coords");
                    if (!setCameraPosition(mx, my))
                        return QStringLiteral("ERR minimap move ipc failed (is war3 hooked?)");
                    return QStringLiteral("OK minimap move %1 %2").arg(mx).arg(my);
                }
                if (sub == QLatin1String("look")) {
                    AiUnitCommandPayload lookPayload{};
                    lookPayload.cmd = AI_UNIT_CMD_MINIMAP_LOOK;
                    const QString a1 = parts.size() > 2 ? parts[2].toLower() : QString();
                    if (a1 == QLatin1String("on") || a1 == QLatin1String("1")) lookPayload.target = 1;
                    else if (a1 == QLatin1String("off") || a1 == QLatin1String("0")) lookPayload.target = 0;
                    else lookPayload.target = 2;
                    if (!IpcManager::instance().sendIpcBufferMessage(
                            MSG_TYPE_AI_UNIT_COMMAND, &lookPayload, sizeof(lookPayload)))
                        return QStringLiteral("ERR minimap look ipc failed (is war3 hooked?)");
                    return QStringLiteral("OK minimap look target=%1 (result: logs/AiUnit.log)").arg(lookPayload.target);
                }
                if (sub != QLatin1String("ping"))
                    return QStringLiteral("ERR usage: minimap ping <x> <y> [z] | minimap move <x> <y> | minimap look [on|off]");
                if (parts.size() < 4)
                    return QStringLiteral("ERR usage: minimap ping <x> <y> [z]");
                bool okX = false, okY = false, okZ = true;
                const float x = parts[2].toFloat(&okX);
                const float y = parts[3].toFloat(&okY);
                float z = 0.0f;
                if (parts.size() >= 5)
                    z = parts[4].toFloat(&okZ);
                if (!okX || !okY || !okZ)
                    return QStringLiteral("ERR bad coords");
                if (!sendMinimapAllyPing(x, y, z))
                    return QStringLiteral("ERR minimap ping ipc failed (is war3 hooked?)");
                return QStringLiteral("OK minimap ping %1 %2 %3").arg(x).arg(y).arg(z);
            }

            const bool isPick = (head == QLatin1String("pick")
                                 || head == QLatin1String("/pick")
                                 || head == QLatin1String("-pick"));
            if (isPick) {
                if (parts.size() < 2)
                    return QStringLiteral("ERR usage: pick <abbrev|index>");
                if (!pickHero(parts[1]))
                    return QStringLiteral("ERR pick failed token=%1 (see heroes)").arg(parts[1]);
                unsigned idx = 0;
                resolveDotaHeroToken(parts[1].toUtf8().constData(), &idx);
                return QStringLiteral("OK pick %1 #%2 %3")
                    .arg(parts[1].toLower())
                    .arg(idx)
                    .arg(QString::fromUtf8(dotaHeroZhNameByIndex(idx)));
            }

            const bool isShop = (head == QLatin1String("shop")
                                 || head == QLatin1String("/shop")
                                 || head == QLatin1String("-shop"));
            if (isShop) {
                if (parts.size() < 2)
                    return QStringLiteral("ERR usage: shop <abbrev|1-12> (e.g. shop sentinel_str)");
                if (!selectShop(parts[1]))
                    return QStringLiteral("ERR shop failed token=%1 (see taverns)").arg(parts[1]);
                unsigned idx = 0;
                resolveDotaTavernToken(parts[1].toUtf8().constData(), &idx);
                return QStringLiteral("OK shop %1 #%2 %3")
                    .arg(parts[1].toLower())
                    .arg(idx)
                    .arg(QString::fromUtf8(dotaTavernZhNameByIndex(idx)));
            }

            const bool isRandom = (head == QLatin1String("random")
                                   || head == QLatin1String("/random")
                                   || head == QLatin1String("-random"));
            if (isRandom) {
                if (!pickRandom())
                    return QStringLiteral("ERR random ipc failed");
                return QStringLiteral("OK random");
            }

#ifdef Q_OS_WIN
            // ---- 窗口输入类调试命令（由 Launcher 进程向 War3 窗口投递，外部非管理员进程做不到）----
            if (head == QLatin1String("focus")) {
                return aiFocusWar3Window() ? QStringLiteral("OK focus")
                                           : QStringLiteral("ERR focus: war3 window not found");
            }
            if (head == QLatin1String("key")) {
                if (parts.size() < 2)
                    return QStringLiteral("ERR usage: key <space|enter|esc|f1..f12|char|vk> [repeat]");
                const int vk = aiParseVirtualKey(parts[1]);
                const int repeat = (parts.size() >= 3) ? qBound(1, parts[2].toInt(), 50) : 1;
                if (vk <= 0)
                    return QStringLiteral("ERR key: unknown key %1").arg(parts[1]);
                for (int i = 0; i < repeat; ++i) {
                    if (!aiPostKeyToWar3(vk))
                        return QStringLiteral("ERR key: war3 window not found");
                }
                return QStringLiteral("OK key %1 vk=%2 x%3").arg(parts[1]).arg(vk).arg(repeat);
            }
            if (head == QLatin1String("text") || head == QLatin1String("type")) {
                const QString text = line.trimmed().mid(parts[0].length()).trimmed();
                if (text.isEmpty())
                    return QStringLiteral("ERR usage: text <string>");
                return aiPostTextToWar3(text) ? QStringLiteral("OK text %1").arg(text)
                                              : QStringLiteral("ERR text: war3 window not found");
            }
            if (head == QLatin1String("click") || head == QLatin1String("rclick")) {
                if (parts.size() < 3)
                    return QStringLiteral("ERR usage: click|rclick <fx 0..1> <fy 0..1>");
                bool okX = false, okY = false;
                const double fx = parts[1].toDouble(&okX);
                const double fy = parts[2].toDouble(&okY);
                if (!okX || !okY)
                    return QStringLiteral("ERR click: bad coords");
                return aiPostClickToWar3(fx, fy, head == QLatin1String("rclick"))
                        ? QStringLiteral("OK %1 %2 %3").arg(head).arg(fx).arg(fy)
                        : QStringLiteral("ERR click: war3 window not found");
            }
            if (head == QLatin1String("killgame")) {
                const bool ok = ProcessHelper::instance().forceTerminateAllProcesses(QStringLiteral("war3.exe"));
                // 强杀时钩子 DLL 来不及发 MSG_TYPE_GAME_CLOSED / 主 Socket 关闭 IPC，
                // Launcher 会一直停在「游戏中」，下一次 start 在 StartingGame 超时。
                // 这里主动走与正常退出相同的统一清理（/leave + RoomManager/GameManager 重置，按局去重）。
                if (ok) {
                    NetworkManager::instance().cleanupAfterGameExitOnce(QStringLiteral("RemoteControl killgame"));
                    if (m_running)
                        stopAutomation();
                    DebugHelper::recordTreeLog(
                        LOG_TAG, QStringLiteral("💀 [AiControl] killgame：已结束 war3.exe 并执行对局退出清理"), 0, true);
                }
                return ok ? QStringLiteral("OK killgame (cleanup done)") : QStringLiteral("ERR killgame failed");
            }
#endif
            if (head == QLatin1String("quit") || head == QLatin1String("exit")) {
                // 先回包再退出，便于脚本化重启 Launcher（管理员进程外部无法结束）
                QTimer::singleShot(300, qApp, []() { QCoreApplication::quit(); });
                return QStringLiteral("OK quit");
            }

            // say <text>：向游戏内注入聊天。以 - 开头的按动作包(0x60)发送，地图触发器可收到（如 -time 12、-test 指令）
            if (head == QLatin1String("say") || head == QLatin1String("chat")) {
                const QString text = line.trimmed().mid(parts[0].length()).trimmed();
                if (text.isEmpty())
                    return QStringLiteral("ERR usage: say <text>");
                InGameChatPayload chatPayload{};
                chatPayload.injectMode = text.startsWith(QLatin1Char('-'))
                        ? INGAME_CHAT_INJECT_ACTION : INGAME_CHAT_INJECT_GENERAL;
                qstrncpy(chatPayload.message, text.toUtf8().constData(), sizeof(chatPayload.message) - 1);
                if (!IpcManager::instance().sendIpcBufferMessage(
                        MSG_TYPE_INGAME_CHAT_TO_GAME, &chatPayload, sizeof(chatPayload)))
                    return QStringLiteral("ERR say ipc failed (is war3 hooked?)");
                return QStringLiteral("OK say %1").arg(text);
            }

            // loadmap [path]：单机 -loadfile 载入本地地图（带钩子）；省略 path 用 OfflineMapPath
            if (head == QLatin1String("loadmap") || head == QLatin1String("map")) {
                QString mapArg = line.trimmed().mid(parts[0].length()).trimmed();
                if (mapArg.isEmpty())
                    mapArg = m_offlineMapPath;
                if (mapArg.isEmpty())
                    return QStringLiteral("ERR usage: loadmap <path> (or set [AiControl] OfflineMapPath)");
                if (!MainUIFunction::instance().launchLocalMap(mapArg))
                    return QStringLiteral("ERR loadmap invalid map: %1").arg(mapArg);
                return QStringLiteral("OK loadmap %1").arg(mapArg);
            }

            // login <user> <pass>：写入本次会话凭据（不写回 ini）；随后可 start
            if (head == QLatin1String("login") || head == QLatin1String("creds")
                || head == QLatin1String("credentials")) {
                if (parts.size() < 3)
                    return QStringLiteral("ERR usage: login <user> <pass>");
                const QString user = parts[1];
                const QString pass = parts.mid(2).join(QLatin1Char(' '));
                if (user.isEmpty() || pass.isEmpty())
                    return QStringLiteral("ERR usage: login <user> <pass>");
                setSessionCredentials(user, pass);
                return QStringLiteral("OK login user=%1").arg(user);
            }

            // bindemail [email] [user]：测试账号绑定邮箱（默认 TestEmail / 当前登录用户）
            if (head == QLatin1String("bindemail") || head == QLatin1String("email")
                || head == QLatin1String("bindmail")) {
                QString email;
                QString user;
                if (parts.size() >= 2 && parts[1].contains(QLatin1Char('@')))
                    email = parts[1];
                else if (parts.size() >= 2)
                    user = parts[1];
                if (parts.size() >= 3) {
                    if (email.isEmpty() && parts[2].contains(QLatin1Char('@')))
                        email = parts[2];
                    else if (user.isEmpty())
                        user = parts[2];
                }
                return bindTestEmail(email, user, false);
            }

            // move [attack|patrol|move] <x> <y>：英雄点地移动（IPC → 0x11；不发聊天）
            const bool isMove = (head == QLatin1String("move")
                                 || head == QLatin1String("/move")
                                 || head == QLatin1String("-move"));
            if (isMove) {
                uint32_t orderId = 0x000D0003u;
                int coordAt = 1;
                if (parts.size() >= 2) {
                    const QString mode = parts[1].toLower();
                    if (mode == QLatin1String("attack")) {
                        orderId = 0x000D000Fu;
                        coordAt = 2;
                    } else if (mode == QLatin1String("patrol")) {
                        orderId = 0x000D0016u;
                        coordAt = 2;
                    } else if (mode == QLatin1String("move")) {
                        orderId = 0x000D0012u;
                        coordAt = 2;
                    }
                }
                if (parts.size() < coordAt + 2)
                    return QStringLiteral("ERR usage: move [attack|patrol|move] <x> <y>");
                bool okX = false, okY = false;
                const float x = parts[coordAt].toFloat(&okX);
                const float y = parts[coordAt + 1].toFloat(&okY);
                if (!okX || !okY)
                    return QStringLiteral("ERR bad coords");
                if (!moveUnit(x, y, orderId))
                    return QStringLiteral("ERR move ipc failed (is war3 hooked?)");
                return QStringLiteral("OK move order=0x%1 %2 %3")
                    .arg(orderId, 8, 16, QLatin1Char('0')).arg(x).arg(y);
            }

            // ---- AI 单位指令（MSG_TYPE_AI_UNIT_COMMAND；结果写 DLL 日志 logs\AiUnit.log）----
            // attack <x> <y>            攻击移动（A 地板，走 UNIT_MOVE 0x11 + 0xD000F）
            // attack nearest|enemy [r]  攻击最近的敌方小兵（普通攻击）
            // attack ally [r]           攻击最近的友方小兵（普通攻击，不等血量）
            // attack 0x<句柄>            攻击指定单位（句柄见 units 输出）
            // attack stop               stop，并取消补刀例程
            // lasthit|deny [伤害] [超时秒] [范围] [前摇秒] [弹道速度]   只打最后一下
            // units [半径]              输出英雄周围单位
            const QString bare = head.startsWith(QLatin1Char('/')) || head.startsWith(QLatin1Char('-'))
                    ? head.mid(1) : head;
            const bool isHeroItemsCmd = (bare == QLatin1String("bag"))
                || (head == QLatin1String("-items") || head == QLatin1String("/items"))
                || (head == QLatin1String("items") && parts.size() >= 2
                    && (parts[1].compare(QLatin1String("bag"), Qt::CaseInsensitive) == 0
                        || parts[1].compare(QLatin1String("inv"), Qt::CaseInsensitive) == 0
                        || parts[1].compare(QLatin1String("hero"), Qt::CaseInsensitive) == 0));
            if (bare == QLatin1String("attack") || bare == QLatin1String("lasthit")
                || bare == QLatin1String("deny") || bare == QLatin1String("units")
                || bare == QLatin1String("stop") || bare == QLatin1String("hold")
                || bare == QLatin1String("lock")
                || bare == QLatin1String("killable") || bare == QLatin1String("safe")
                || bare == QLatin1String("unsafe") || bare == QLatin1String("humanmode")
                || bare == QLatin1String("push") || bare == QLatin1String("back")
                || bare == QLatin1String("aggro")
                || bare == QLatin1String("learn") || bare == QLatin1String("skill")
                || bare == QLatin1String("cast") || bare == QLatin1String("autolearn")
                || bare == QLatin1String("skills") || bare == QLatin1String("lhparam")
                || bare == QLatin1String("tactic") || bare == QLatin1String("tac")
                || bare == QLatin1String("tree") || bare == QLatin1String("trees")
                || bare == QLatin1String("eattree") || bare == QLatin1String("tango")
                || bare == QLatin1String("cuttree") || bare == QLatin1String("quell")
                || bare == QLatin1String("chop")
                || isHeroItemsCmd
                || bare == QLatin1String("use") || bare == QLatin1String("item")
                || bare == QLatin1String("inv")) {
                AiUnitCommandPayload unitPayload{};
                auto numAt = [&](int i) -> float {
                    return (parts.size() > i) ? parts[i].toFloat() : 0.0f;
                };
                // 填充查树参数：[all|dead] [半径] 或 [半径]
                auto fillTreeDump = [&](int startIdx) {
                    unitPayload.cmd = AI_UNIT_CMD_DUMP_TREES;
                    const QString a1 = parts.size() > startIdx ? parts[startIdx].toLower() : QString();
                    if (a1 == QLatin1String("all")) {
                        unitPayload.target = 2;
                        unitPayload.p3 = numAt(startIdx + 1);
                    } else if (a1 == QLatin1String("dead")) {
                        unitPayload.target = 1;
                        unitPayload.p3 = numAt(startIdx + 1);
                    } else {
                        unitPayload.target = 0;
                        unitPayload.p3 = numAt(startIdx);
                    }
                };
                // 填充吃树/砍树参数：[x y [半径] | 0x<obj1>[:0x<obj2>] | 半径] [fallback]
                auto fillTreeAction = [&](bool isCut, int startIdx, const QString &cmdLabel) -> QString {
                    unitPayload.cmd = isCut ? AI_UNIT_CMD_CUT_TREE : AI_UNIT_CMD_EAT_TREE;
                    bool allowFallback = false;
                    QStringList args;
                    for (int i = startIdx; i < parts.size(); ++i) {
                        if (isCut && parts[i].compare(QLatin1String("fallback"), Qt::CaseInsensitive) == 0) {
                            allowFallback = true;
                        } else {
                            args << parts[i];
                        }
                    }
                    if (args.isEmpty()) {
                        unitPayload.target = AI_TREE_SELECT_NEAREST;
                        if (allowFallback) unitPayload.p1 = 1.0f;
                    } else if (args[0].startsWith(QLatin1String("0x"), Qt::CaseInsensitive)) {
                        unitPayload.target = AI_TREE_SELECT_BY_OBJID;
                        const QStringList idParts = args[0].split(QLatin1Char(':'));
                        bool ok1 = false;
                        unitPayload.aux = idParts[0].mid(2).toUInt(&ok1, 16);
                        if (!ok1 || (unitPayload.aux == 0 && idParts[0].mid(2) != QLatin1String("0")))
                            return QStringLiteral("ERR %1 bad tree obj1 %2").arg(cmdLabel, args[0]);
                        if (idParts.size() >= 2) {
                            QString hex2 = idParts[1];
                            if (hex2.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)) hex2 = hex2.mid(2);
                            bool ok2 = false;
                            const quint32 obj2 = hex2.toUInt(&ok2, 16);
                            if (!ok2) return QStringLiteral("ERR %1 bad tree obj2 %2").arg(cmdLabel, idParts[1]);
                            unitPayload.p1 = 1.0f;
                            memcpy(&unitPayload.p2, &obj2, sizeof(obj2));
                            if (allowFallback) unitPayload.x = 1.0f;
                        } else if (allowFallback) {
                            unitPayload.p2 = 1.0f;
                        }
                    } else if (args.size() >= 2) {
                        bool okX = false, okY = false;
                        const float tx = args[0].toFloat(&okX);
                        const float ty = args[1].toFloat(&okY);
                        if (!okX || !okY)
                            return QStringLiteral("ERR usage: %1 [x y [r] | 0x<obj1> | radius]%2")
                                .arg(cmdLabel, isCut ? QStringLiteral(" [fallback]") : QString());
                        unitPayload.target = AI_TREE_SELECT_NEAR_POINT;
                        unitPayload.x = tx;
                        unitPayload.y = ty;
                        if (args.size() >= 3) {
                            bool okR = false;
                            const float r = args[2].toFloat(&okR);
                            if (!okR) return QStringLiteral("ERR %1 bad radius %2").arg(cmdLabel, args[2]);
                            unitPayload.p3 = r;
                        }
                        if (allowFallback) unitPayload.p1 = 1.0f;
                    } else {
                        bool okR = false;
                        const float r = args[0].toFloat(&okR);
                        if (!okR || r <= 0.0f)
                            return QStringLiteral("ERR usage: %1 [x y [r] | 0x<obj1> | radius]%2")
                                .arg(cmdLabel, isCut ? QStringLiteral(" [fallback]") : QString());
                        unitPayload.target = AI_TREE_SELECT_NEAREST;
                        unitPayload.p3 = r;
                        if (allowFallback) unitPayload.p1 = 1.0f;
                    }
                    return QString();
                };
                // 技能 token：1..4 / q w e r（槽位别名）/ attr|stats / ult / 4 字符 FourCC（首字符在高字节）
                auto skillToken = [](const QString &raw, quint32 *out) -> bool {
                    const QString t = raw.trimmed();
                    const QString low = t.toLower();
                    if (low.size() == 1 && low[0] >= QLatin1Char('1') && low[0] <= QLatin1Char('5')) {
                        *out = static_cast<quint32>(low[0].unicode() - '0');
                        return true;
                    }
                    const int q = QStringLiteral("qwer").indexOf(low);
                    if (low.size() == 1 && q >= 0) { *out = static_cast<quint32>(q + 1); return true; }
                    if (low == QLatin1String("attr") || low == QLatin1String("stats") || low == QLatin1String("stat")
                        || low == QLatin1String("attribute") || low == QLatin1String("u")) { *out = 5; return true; }
                    if (low == QLatin1String("ult") || low == QLatin1String("ulti")) { *out = 4; return true; }
                    const QByteArray b = t.toLatin1();
                    if (b.size() == 4) {
                        *out = (quint32(quint8(b[0])) << 24) | (quint32(quint8(b[1])) << 16)
                             | (quint32(quint8(b[2])) << 8) | quint32(quint8(b[3]));
                        return true;
                    }
                    return false;
                };
                // 把 QStringList 从 startIdx 起转为 argv 调 shared 解析器，避免多处重复写规则
                auto parseTail = [&](int startIdx,
                                     bool (*helper)(int, const char *const *, AiUnitCommandPayload *, const char **)) -> QString {
                    std::vector<QByteArray> bufs;
                    std::vector<const char *> ptrs;
                    for (int i = startIdx; i < parts.size(); ++i) {
                        bufs.push_back(parts[i].toUtf8());
                    }
                    for (const QByteArray &b : bufs) ptrs.push_back(b.constData());
                    const char *hint = nullptr;
                    if (!helper(static_cast<int>(ptrs.size()),
                                ptrs.empty() ? nullptr : ptrs.data(),
                                &unitPayload, &hint)) {
                        return QStringLiteral("ERR usage: %1").arg(QLatin1String(hint ? hint : "invalid args"));
                    }
                    return QString();
                };
                if (bare == QLatin1String("tactic") || bare == QLatin1String("tac")) {
                    // tactic list | status | stop | on|off <技巧|分类|all> | run <技巧> [p1 p2 p3]
                    unitPayload.cmd = AI_UNIT_CMD_TACTIC;
                    const QString sub = parts.size() > 1 ? parts[1].toLower() : QStringLiteral("list");
                    if (sub == QLatin1String("list")) unitPayload.target = AI_TACTIC_SUB_LIST;
                    else if (sub == QLatin1String("status")) unitPayload.target = AI_TACTIC_SUB_STATUS;
                    else if (sub == QLatin1String("stop")) unitPayload.target = AI_TACTIC_SUB_STOP;
                    else if (sub == QLatin1String("on") || sub == QLatin1String("off") || sub == QLatin1String("run")) {
                        unitPayload.target = (sub == QLatin1String("on")) ? AI_TACTIC_SUB_ON
                                             : (sub == QLatin1String("off") ? AI_TACTIC_SUB_OFF : AI_TACTIC_SUB_RUN);
                        if (parts.size() < 3)
                            return QStringLiteral("ERR usage: tactic %1 <tactic|category|all>").arg(sub);
                        const QByteArray name = parts[2].toLower().toLatin1();
                        if (name == "all" && sub != QLatin1String("run")) {
                            unitPayload.aux = 0xFFFF;
                        } else if (const AiTacticInfo *t = findAiTacticByKey(name.constData())) {
                            unitPayload.aux = t->id;
                            if (sub != QLatin1String("off") && t->state == AI_TACTIC_CATALOG)
                                return QStringLiteral("ERR tactic %1 is catalog-only (missing engine capability, see dota-ai-tactics-library.md)")
                                    .arg(parts[2]);
                        } else if (sub != QLatin1String("run") && findAiTacticCategory(name.constData()) >= 0) {
                            unitPayload.aux = 0x8000u | static_cast<quint32>(findAiTacticCategory(name.constData()));
                        } else {
                            QStringList keys;
                            for (const AiTacticInfo &t : kAiTactics) keys << QString::fromLatin1(t.key);
                            return QStringLiteral("ERR unknown tactic %1 (tactics: %2; categories: farm kill escape lasthit ward push teamfight learn roshan defense deception)")
                                .arg(parts[2], keys.join(QLatin1Char(' ')));
                        }
                        unitPayload.p1 = numAt(3);
                        unitPayload.p2 = numAt(4);
                        unitPayload.p3 = numAt(5);
                    } else {
                        return QStringLiteral("ERR usage: tactic list|status|stop|on <x>|off <x>|run <x> [p1 p2 p3]");
                    }
                } else if (bare == QLatin1String("learn") || bare == QLatin1String("skill")) {
                    // learn <技能> [nosubmenu]
                    unitPayload.cmd = AI_UNIT_CMD_LEARN;
                    if (parts.size() < 2 || !skillToken(parts[1], &unitPayload.target))
                        return QStringLiteral("ERR usage: learn <1..4|q|w|e|r|attr|FourCC> [nosubmenu]");
                    unitPayload.p1 = (parts.size() > 2 && parts[2].toLower() == QLatin1String("nosubmenu")) ? 1.0f : 0.0f;
                } else if (bare == QLatin1String("cast")) {
                    // cast <技能> [x y | enemy | creep | ally | self | none | 0x<句柄>]
                    unitPayload.cmd = AI_UNIT_CMD_CAST;
                    if (parts.size() < 2 || !skillToken(parts[1], &unitPayload.target))
                        return QStringLiteral("ERR usage: cast <1..4|q|w|e|r|FourCC> [x y|enemy|creep|ally|self|none|0x<handle>]");
                    unitPayload.p1 = AI_CAST_TARGET_AUTO;
                    if (parts.size() > 2) {
                        const QString a2 = parts[2].toLower();
                        bool okX = false, okY = false;
                        const float cx = parts[2].toFloat(&okX);
                        const float cy = parts.size() > 3 ? parts[3].toFloat(&okY) : 0.0f;
                        if (a2 == QLatin1String("enemy") || a2 == QLatin1String("hero")) unitPayload.p1 = AI_CAST_TARGET_ENEMY_HERO;
                        else if (a2 == QLatin1String("creep")) unitPayload.p1 = AI_CAST_TARGET_ENEMY_CREEP;
                        else if (a2 == QLatin1String("ally")) unitPayload.p1 = AI_CAST_TARGET_ALLY_CREEP;
                        else if (a2 == QLatin1String("self") || a2 == QLatin1String("me")) unitPayload.p1 = AI_CAST_TARGET_SELF;
                        else if (a2 == QLatin1String("none")) unitPayload.p1 = AI_CAST_TARGET_NONE;
                        else if (a2.startsWith(QLatin1String("0x"))) {
                            bool okH = false;
                            unitPayload.aux = a2.mid(2).toUInt(&okH, 16);
                            if (!okH || unitPayload.aux == 0) return QStringLiteral("ERR cast bad handle %1").arg(parts[2]);
                            unitPayload.p1 = AI_CAST_TARGET_HANDLE;
                        } else if (okX && okY) {
                            unitPayload.p1 = AI_CAST_TARGET_POINT;
                            unitPayload.x = cx;
                            unitPayload.y = cy;
                        } else {
                            return QStringLiteral("ERR cast bad target %1").arg(parts[2]);
                        }
                    }
                } else if (bare == QLatin1String("autolearn")) {
                    // autolearn [on|off] [优先级 1234]
                    unitPayload.cmd = AI_UNIT_CMD_AUTO_LEARN;
                    int idx = 1;
                    const QString a1 = parts.size() > 1 ? parts[1].toLower() : QString();
                    if (a1 == QLatin1String("on") || a1 == QLatin1String("1")) { unitPayload.target = 1; idx = 2; }
                    else if (a1 == QLatin1String("off") || a1 == QLatin1String("0")) { unitPayload.target = 0; idx = 2; }
                    else unitPayload.target = (a1.size() > 1 && a1[0].isDigit()) ? 1 : 2;
                    unitPayload.p1 = numAt(idx);
                } else if (bare == QLatin1String("skills")) {
                    unitPayload.cmd = AI_UNIT_CMD_SKILLS;
                } else if (bare == QLatin1String("lhparam")) {
                    // lhparam [名称 值]：不带参数只输出当前参数
                    static const QHash<QString, quint32> kKeys = {
                        { QStringLiteral("reaction"), AI_HUMAN_PARAM_REACTION_MS },
                        { QStringLiteral("sigma"), AI_HUMAN_PARAM_REACTION_SIGMA },
                        { QStringLiteral("stop"), AI_HUMAN_PARAM_STOP_INTERVAL_MS },
                        { QStringLiteral("stopjitter"), AI_HUMAN_PARAM_STOP_JITTER_MS },
                        { QStringLiteral("feint"), AI_HUMAN_PARAM_FEINT_MS },
                        { QStringLiteral("feintrate"), AI_HUMAN_PARAM_FEINT_RATE },
                        { QStringLiteral("strafe"), AI_HUMAN_PARAM_STRAFE_MS },
                        { QStringLiteral("strafeamp"), AI_HUMAN_PARAM_STRAFE_AMP },
                        { QStringLiteral("miss"), AI_HUMAN_PARAM_MISS_RATE },
                        { QStringLiteral("apm"), AI_HUMAN_PARAM_APM },
                        { QStringLiteral("jitter"), AI_HUMAN_PARAM_CLICK_JITTER },
                        { QStringLiteral("idle"), AI_HUMAN_PARAM_IDLE_RATE },
                        { QStringLiteral("human"), AI_HUMAN_PARAM_ENABLED },
                        { QStringLiteral("enabled"), AI_HUMAN_PARAM_ENABLED },
                    };
                    unitPayload.cmd = AI_UNIT_CMD_HUMAN_PARAM;
                    if (parts.size() > 1) {
                        const QString key = parts[1].toLower();
                        if (!kKeys.contains(key))
                            return QStringLiteral("ERR lhparam keys: reaction sigma stop stopjitter feint feintrate strafe strafeamp miss apm jitter idle human");
                        unitPayload.target = kKeys.value(key);
                        float v = numAt(2);
                        const bool isRate = unitPayload.target == AI_HUMAN_PARAM_FEINT_RATE
                                            || unitPayload.target == AI_HUMAN_PARAM_MISS_RATE
                                            || unitPayload.target == AI_HUMAN_PARAM_IDLE_RATE;
                        if (isRate && v > 1.0f) v /= 100.0f;   // 允许写百分数
                        if (key == QLatin1String("human") || key == QLatin1String("enabled")) {
                            const QString a2 = parts.size() > 2 ? parts[2].toLower() : QString();
                            v = (a2 == QLatin1String("off") || a2 == QLatin1String("0")) ? 0.0f : 1.0f;
                        }
                        unitPayload.p1 = v;
                    }
                } else if (bare == QLatin1String("attack")) {
                    if (parts.size() < 2)
                        return QStringLiteral("ERR usage: attack <x> <y> | nearest [r] | ally [r] | 0x<handle> | stop");
                    const QString a1 = parts[1].toLower();
                    if (a1 == QLatin1String("stop")) {
                        unitPayload.cmd = AI_UNIT_CMD_STOP;
                    } else if (a1 == QLatin1String("nearest") || a1 == QLatin1String("enemy")) {
                        unitPayload.cmd = AI_UNIT_CMD_ATTACK_NEAREST;
                        unitPayload.target = 0;
                        unitPayload.p3 = numAt(2);
                    } else if (a1 == QLatin1String("ally")) {
                        unitPayload.cmd = AI_UNIT_CMD_ATTACK_NEAREST;
                        unitPayload.target = 1;
                        unitPayload.p3 = numAt(2);
                    } else if (a1.startsWith(QLatin1String("0x"))) {
                        bool okHandle = false;
                        unitPayload.cmd = AI_UNIT_CMD_ATTACK_TARGET;
                        unitPayload.target = a1.mid(2).toUInt(&okHandle, 16);
                        if (!okHandle || unitPayload.target == 0)
                            return QStringLiteral("ERR attack bad handle %1").arg(parts[1]);
                    } else {
                        if (parts.size() < 3)
                            return QStringLiteral("ERR usage: attack <x> <y>");
                        bool okX = false, okY = false;
                        const float ax = parts[1].toFloat(&okX);
                        const float ay = parts[2].toFloat(&okY);
                        if (!okX || !okY)
                            return QStringLiteral("ERR bad coords");
                        if (!moveUnit(ax, ay, 0x000D000Fu))
                            return QStringLiteral("ERR attack-move ipc failed (is war3 hooked?)");
                        return QStringLiteral("OK attack-move sent %1 %2").arg(ax).arg(ay);
                    }
                } else if (bare == QLatin1String("units")) {
                    unitPayload.cmd = AI_UNIT_CMD_DUMP_UNITS;
                    unitPayload.p3 = numAt(1);
                } else if (bare == QLatin1String("tree")) {
                    // tree cut|eat|share|give|list [参数]
                    if (parts.size() < 2)
                        return QStringLiteral("ERR usage: tree cut|eat|share|give|list [x y [r] | 0x<obj1> | radius | ally | 0x<handle>] [fallback]");
                    const QString sub = parts[1].toLower();
                    if (sub == QLatin1String("cut") || sub == QLatin1String("chop") || sub == QLatin1String("quell")) {
                        const QString err = fillTreeAction(true, 2, QStringLiteral("tree cut"));
                        if (!err.isEmpty()) return err;
                    } else if (sub == QLatin1String("eat") || sub == QLatin1String("tango")) {
                        const QString err = fillTreeAction(false, 2, QStringLiteral("tree eat"));
                        if (!err.isEmpty()) return err;
                    } else if (sub == QLatin1String("share")) {
                        const QString err = parseTail(2, dotaFillTreeSharePayload);
                        if (!err.isEmpty()) return err;
                    } else if (sub == QLatin1String("give")) {
                        const QString err = parseTail(2, dotaFillTreeGivePayload);
                        if (!err.isEmpty()) return err;
                    } else if (sub == QLatin1String("list") || sub == QLatin1String("scan") || sub == QLatin1String("dump")) {
                        fillTreeDump(2);
                    } else {
                        return QStringLiteral("ERR usage: tree cut|eat|share|give|list [x y [r] | 0x<obj1> | radius | ally | 0x<handle>] [fallback]");
                    }
                } else if (bare == QLatin1String("trees")) {
                    // trees [半径 | all [半径] | dead [半径]]
                    fillTreeDump(1);
                } else if (bare == QLatin1String("eattree") || bare == QLatin1String("tango")
                           || bare == QLatin1String("cuttree") || bare == QLatin1String("quell")
                           || bare == QLatin1String("chop")) {
                    // eattree|tango|cuttree|quell|chop [x y [半径] | 0x<obj1>[:0x<obj2>] | 半径] [fallback]
                    const bool isCut = (bare == QLatin1String("cuttree")
                                        || bare == QLatin1String("quell")
                                        || bare == QLatin1String("chop"));
                    const QString err = fillTreeAction(isCut, 1, bare);
                    if (!err.isEmpty()) return err;
                } else if (isHeroItemsCmd) {
                    unitPayload.cmd = AI_UNIT_CMD_ITEMS;
                } else if (bare == QLatin1String("use") || bare == QLatin1String("item")) {
                    const QString err = parseTail(1, dotaFillUseItemPayload);
                    if (!err.isEmpty()) return err;
                } else if (bare == QLatin1String("inv")) {
                    const QString err = parseTail(1, dotaFillInvPayload);
                    if (!err.isEmpty()) return err;
                } else if (bare == QLatin1String("stop")) {
                    unitPayload.cmd = AI_UNIT_CMD_STOP;
                } else if (bare == QLatin1String("hold")) {
                    unitPayload.cmd = AI_UNIT_CMD_HOLD;
                } else if (bare == QLatin1String("lock")) {
                    // lock [on|off|state|status]：镜头锁定本地英雄；不带参数为切换，state/status 为查询状态
                    unitPayload.cmd = AI_UNIT_CMD_CAMERA_LOCK;
                    const QString a1 = parts.size() > 1 ? parts[1].toLower() : QString();
                    if (a1 == QLatin1String("on") || a1 == QLatin1String("1")) unitPayload.target = 1;
                    else if (a1 == QLatin1String("off") || a1 == QLatin1String("0")) unitPayload.target = 0;
                    else if (a1 == QLatin1String("state") || a1 == QLatin1String("status") ||
                             a1 == QLatin1String("info") || a1 == QLatin1String("?")) unitPayload.target = 3;
                    else unitPayload.target = 2;
                } else if (bare == QLatin1String("killable")) {
                    unitPayload.cmd = AI_UNIT_CMD_KILLABLE;
                    unitPayload.p1 = numAt(1);   // 伤害
                    unitPayload.p3 = numAt(2);   // 半径
                } else if (bare == QLatin1String("safe")) {
                    unitPayload.cmd = AI_UNIT_CMD_SAFE;
                    unitPayload.p1 = numAt(1);   // 威胁半径
                    unitPayload.p2 = numAt(2);   // 撤退距离
                } else if (bare == QLatin1String("unsafe")) {
                    // unsafe [on|off|now] [阈值] [撤退距离]
                    unitPayload.cmd = AI_UNIT_CMD_UNSAFE;
                    const QString a1 = parts.size() > 1 ? parts[1].toLower() : QString();
                    if (a1 == QLatin1String("on") || a1 == QLatin1String("1")) {
                        unitPayload.target = 1;
                        unitPayload.p1 = numAt(2);
                        unitPayload.p2 = numAt(3);
                    } else if (a1 == QLatin1String("off") || a1 == QLatin1String("0")) {
                        unitPayload.target = 0;
                    } else if (a1 == QLatin1String("now")) {
                        unitPayload.target = 3;
                        unitPayload.p1 = numAt(2);
                        unitPayload.p2 = numAt(3);
                    } else {
                        unitPayload.target = 2;
                        unitPayload.p1 = numAt(1);
                        unitPayload.p2 = numAt(2);
                    }
                } else if (bare == QLatin1String("humanmode")) {
                    // humanmode [hold|scancel|strafe|hybrid|random]
                    unitPayload.cmd = AI_UNIT_CMD_HUMAN_MODE;
                    const QString a1 = parts.size() > 1 ? parts[1].toLower() : QString();
                    if (a1 == QLatin1String("hold") || a1 == QLatin1String("0")) unitPayload.target = 0;
                    else if (a1 == QLatin1String("scancel") || a1 == QLatin1String("1")) unitPayload.target = 1;
                    else if (a1 == QLatin1String("strafe") || a1 == QLatin1String("2")) unitPayload.target = 2;
                    else if (a1 == QLatin1String("random") || a1 == QLatin1String("4")) unitPayload.target = 4;
                    else unitPayload.target = 3;
                } else if (bare == QLatin1String("push")) {
                    unitPayload.cmd = AI_UNIT_CMD_PUSH;
                    const QString a1 = parts.size() > 1 ? parts[1].toLower() : QString();
                    if (a1 == QLatin1String("on") || a1 == QLatin1String("1")) unitPayload.target = 1;
                    else if (a1 == QLatin1String("off") || a1 == QLatin1String("0")) unitPayload.target = 0;
                    else unitPayload.target = 2;
                } else if (bare == QLatin1String("back")) {
                    unitPayload.cmd = AI_UNIT_CMD_BACK;
                    const QString a1 = parts.size() > 1 ? parts[1].toLower() : QString();
                    if (a1 == QLatin1String("on") || a1 == QLatin1String("1")) unitPayload.target = 1;
                    else if (a1 == QLatin1String("off") || a1 == QLatin1String("0")) unitPayload.target = 0;
                    else if (a1 == QLatin1String("now")) unitPayload.target = 3;
                    else unitPayload.target = 2;
                } else if (bare == QLatin1String("aggro")) {
                    unitPayload.cmd = AI_UNIT_CMD_AGGRO;
                    const QString a1 = parts.size() > 1 ? parts[1].toLower() : QString();
                    if (a1 == QLatin1String("draw") || a1 == QLatin1String("pull")) unitPayload.target = 1;
                    else if (a1 == QLatin1String("drop") || a1 == QLatin1String("reset")) unitPayload.target = 2;
                    else return QStringLiteral("ERR usage: aggro draw | aggro drop");
                } else {
                    unitPayload.cmd = (bare == QLatin1String("deny")) ? AI_UNIT_CMD_DENY : AI_UNIT_CMD_LASTHIT;
                    unitPayload.p1 = numAt(1);   // 伤害
                    unitPayload.p2 = numAt(2);   // 超时秒
                    unitPayload.p3 = numAt(3);   // 范围
                    unitPayload.x = numAt(4);    // 前摇秒
                    unitPayload.y = numAt(5);    // 弹道速度
                    // 可选：[攻击距离] [移动速度]，打包进 target（低 16 位 / 高 16 位），0 = 用 DLL 默认值
                    {
                        const quint32 atkRange = static_cast<quint32>(qBound(0.0f, numAt(6), 65535.0f));
                        const quint32 moveSpeed = static_cast<quint32>(qBound(0.0f, numAt(7), 65535.0f));
                        unitPayload.target = (moveSpeed << 16) | atkRange;
                    }
                }
                DebugHelper::recordTreeLog(
                    LOG_TAG,
                    QStringLiteral("🎯 [AiControl] AI_UNIT_COMMAND %1 cmd=%2").arg(line.trimmed()).arg(unitPayload.cmd),
                    0, true);
                if (!IpcManager::instance().sendIpcBufferMessage(
                        MSG_TYPE_AI_UNIT_COMMAND, &unitPayload, sizeof(unitPayload)))
                    return QStringLiteral("ERR %1 ipc failed (is war3 hooked?)").arg(bare);
                // 只表示已转交 DLL；执行结果看 logs\AiUnit.log
                return QStringLiteral("OK %1 sent cmd=%2 (result: logs/AiUnit.log)").arg(bare).arg(unitPayload.cmd);
            }

            // aichat|showchat on|off：游戏内 -move 等是否回显到聊天（默认 off）
            if (head == QLatin1String("aichat") || head == QLatin1String("showchat")) {
                if (parts.size() < 2)
                    return QStringLiteral("ERR usage: aichat on|off (default off; move spam guard)");
                const QString v = parts[1].toLower();
                const bool on = (v == QLatin1String("on") || v == QLatin1String("1")
                                 || v == QLatin1String("true") || v == QLatin1String("yes"));
                const bool off = (v == QLatin1String("off") || v == QLatin1String("0")
                                  || v == QLatin1String("false") || v == QLatin1String("no"));
                if (!on && !off)
                    return QStringLiteral("ERR usage: aichat on|off");
                m_showAiCommandChat = on;
                if (!setAiCommandShowChat(on))
                    return QStringLiteral("ERR aichat ipc failed (is war3 hooked?) local=%1")
                        .arg(on ? QStringLiteral("on") : QStringLiteral("off"));
                return QStringLiteral("OK aichat %1").arg(on ? QStringLiteral("on") : QStringLiteral("off"));
            }

            // buy <缩写|序号|FourCC> [商店实例]：在物品商店购买（DLL 选中商店 → 0x10 单位码 → 恢复选中）
            const bool isBuy = (head == QLatin1String("buy")
                                || head == QLatin1String("/buy")
                                || head == QLatin1String("-buy"));
            if (isBuy) {
                if (parts.size() < 2)
                    return QStringLiteral("ERR usage: buy <abbrev|index|fourcc> [shopInstance] (see items)");
                unsigned itemIndex = 0;
                if (!resolveDotaItemToken(parts[1].toUtf8().constData(), &itemIndex))
                    return QStringLiteral("ERR buy unknown item token=%1 (see items)").arg(parts[1]);
                const DotaItemEntry *item = dotaItemByIndex(itemIndex);
                // 货架标价为 0 的是无卷轴合成条目（如动力鞋）：实测直接购买无效，需逐件购买配件后自动合成
                if (item->gold == 0)
                    return QStringLiteral("ERR buy %1 #%2 %3 is a no-recipe combine (shelf gold=0): buy its components instead")
                        .arg(QString::fromLatin1(item->abbrev))
                        .arg(itemIndex)
                        .arg(QString::fromUtf8(item->zhName));
                ItemBuyPayload buyPayload{};
                buyPayload.itemIndex = itemIndex;
                buyPayload.shopInstance = (parts.size() >= 3) ? parts[2].toUInt() : 0;
                DebugHelper::recordTreeLog(
                    LOG_TAG,
                    QStringLiteral("🛒 [AiControl] buy %1 → #%2 %3 (%4) 实例:%5")
                        .arg(parts[1].toLower())
                        .arg(itemIndex)
                        .arg(QString::fromUtf8(item->zhName), QString::fromLatin1(item->soldUnitId))
                        .arg(buyPayload.shopInstance),
                    0, true);
                if (!IpcManager::instance().sendIpcBufferMessage(
                        MSG_TYPE_ITEM_BUY, &buyPayload, sizeof(buyPayload)))
                    return QStringLiteral("ERR buy ipc failed (is war3 hooked?)");
                // 这里只表示已转交 DLL；是否真的买到要看物品格/金钱（DLL 日志 Heropick3.log）
                return QStringLiteral("OK buy sent %1 #%2 %3 %4 gold=%5")
                    .arg(QString::fromLatin1(item->abbrev))
                    .arg(itemIndex)
                    .arg(QString::fromLatin1(item->soldUnitId), QString::fromUtf8(item->zhName))
                    .arg(item->gold);
            }
            if (head == QLatin1String("items") || head == QLatin1String("itemlist")
                || head == QLatin1String("buylist")) {
                QStringList out;
                for (unsigned i = 0; i < kDotaItemCount; ++i) {
                    const DotaItemEntry &it = kDotaItems[i];
                    const DotaItemShopEntry *shop = dotaItemShopByIndex(it.shops[0]);
                    out << QStringLiteral("%1=%2:%3:%4:%5")
                               .arg(QString::fromLatin1(it.abbrev), QString::fromLatin1(it.soldUnitId),
                                    QString::fromUtf8(it.zhName))
                               .arg(it.gold)
                               .arg(shop ? QString::fromLatin1(shop->abbrev) : QStringLiteral("?"));
                }
                return QStringLiteral("OK items ") + out.join(QLatin1Char(' '));
            }

            if (head == QLatin1String("heroes") || head == QLatin1String("picklist")
                || head == QLatin1String("herolist")) {
                return QStringLiteral("OK heroes ") + heroAbbrevList(0);
            }
            if (head == QLatin1String("taverns") || head == QLatin1String("shops")
                || head == QLatin1String("shoplist")) {
                return QStringLiteral("OK taverns ") + tavernAbbrevList(0);
            }
        }
    }

    if (!m_enabled)
        return QStringLiteral("ERR disabled");

    // start hold：登录 + 建房后停在房间里，不发 /start（之后可 swap 换阵营，再 startgame 开局）
    if (cmd == QLatin1String("start hold") || cmd == QLatin1String("start nostart")
        || cmd == QLatin1String("hostonly")) {
        if (m_running)
            return QStringLiteral("ERR busy ") + statusLine();
        m_holdInRoomOnce = true;
        startAutomation();
        return QStringLiteral("OK started (hold in room) ") + statusLine();
    }
    if (cmd == QLatin1String("start") || cmd == QLatin1String("run")
        || cmd == QLatin1String("autostart")) {
        if (m_running)
            return QStringLiteral("ERR busy ") + statusLine();
        m_holdInRoomOnce = false;
        startAutomation();
        return QStringLiteral("OK started ") + statusLine();
    }
    // swap <a> <b>：在房间里交换两个槽位（War3Bot 房间指令 /swap，可用来换近卫 / 天灾）
    if (cmd.startsWith(QLatin1String("swap "))) {
        const QStringList sp = cmd.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        bool okA = false, okB = false;
        const int a = sp.size() >= 3 ? sp[1].toInt(&okA) : 0;
        const int b = sp.size() >= 3 ? sp[2].toInt(&okB) : 0;
        if (!okA || !okB || a < 1 || b < 1 || a > 12 || b > 12 || a == b)
            return QStringLiteral("ERR usage: swap <slot1> <slot2>  (1..12, e.g. swap 1 7)");
        if (!RoomManager::instance().isInRoom())
            return QStringLiteral("ERR not in room (use: start hold → swap a b → startgame)");
        const QString chat = QStringLiteral("/swap %1 %2").arg(a).arg(b);
        requestLobbyChatCommand(chat, QStringLiteral("AiControl Swap"));
        return QStringLiteral("OK swap sent %1").arg(chat);
    }
    // comp <slot> [easy|normal|insane]：在房间里给槽位放电脑（War3Bot /comp，仅调试模式；2026-11-25）
    // comps <N> [easy|normal|insane]：AP 一键填 N 台电脑（默认槽 2-5、7-11，共最多 9）
    // open / close <slot>：移除电脑 / 关闭槽位
    if (cmd.startsWith(QLatin1String("comps ")) || cmd == QLatin1String("comps")) {
        const QStringList sp = cmd.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        bool ok = false;
        const int n = sp.size() >= 2 ? sp[1].toInt(&ok) : 9;
        if (!ok || n < 1 || n > 11)
            return QStringLiteral("ERR usage: comps <1..11> [easy|normal|insane]");
        if (!RoomManager::instance().isInRoom())
            return QStringLiteral("ERR not in room (use: start hold → comps 9 → startgame)");
        const QString level = sp.size() >= 3 ? sp[2] : QStringLiteral("normal");
        static const int kPrefer[] = { 2, 3, 4, 5, 7, 8, 9, 10, 11, 6, 12 };
        QStringList done;
        for (int i = 0; i < n && i < (int)(sizeof(kPrefer) / sizeof(kPrefer[0])); ++i) {
            const int slot = kPrefer[i];
            QString chat = QStringLiteral("/comp %1 %2").arg(slot).arg(level);
            requestLobbyChatCommand(chat, QStringLiteral("AiControl Comps"));
            done << QString::number(slot);
        }
        return QStringLiteral("OK comps %1 slots=[%2] level=%3").arg(done.size()).arg(done.join(QLatin1Char(','))).arg(level);
    }
    if (cmd.startsWith(QLatin1String("comp ")) || cmd.startsWith(QLatin1String("open ")) || cmd.startsWith(QLatin1String("close "))) {
        const QStringList sp = cmd.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        bool ok = false;
        const int slot = sp.size() >= 2 ? sp[1].toInt(&ok) : 0;
        if (!ok || slot < 1 || slot > 12)
            return QStringLiteral("ERR usage: comp <slot> [easy|normal|insane] | open <slot> | close <slot>  (slot 1..12)");
        if (!RoomManager::instance().isInRoom())
            return QStringLiteral("ERR not in room (use: start hold → comp N → startgame)");
        QString chat = QStringLiteral("/%1 %2").arg(sp[0]).arg(slot);
        if (sp[0] == QLatin1String("comp") && sp.size() >= 3) chat += QLatin1Char(' ') + sp[2];
        requestLobbyChatCommand(chat, QStringLiteral("AiControl Slot"));
        return QStringLiteral("OK slot command sent %1").arg(chat);
    }
    if (cmd == QLatin1String("startgame") || cmd == QLatin1String("/start")) {
        m_holdInRoomOnce = false;
    }
    // host [房名]：按配置的模式建房；带房名时仅本次进程内覆盖 RoomName（不写回 ini）
    if (cmd == QLatin1String("host") || cmd == QLatin1String("createroom")
        || cmd.startsWith(QLatin1String("host ")) || cmd.startsWith(QLatin1String("createroom "))) {
        const QString rawName = line.trimmed().section(QLatin1Char(' '), 1).trimmed();
        if (!rawName.isEmpty()) {
            if (rawName.contains(QLatin1Char('|')))
                return QStringLiteral("ERR host: room name cannot contain |");
            m_roomName = rawName;
        }
        stepCreateRoom();
        return QStringLiteral("OK host %1 ").arg(m_roomName) + statusLine();
    }
    // room：查询当前房间状态（自动化测试用）
    if (cmd == QLatin1String("room")) {
        RoomManager &rm = RoomManager::instance();
        return QStringLiteral("OK room inRoom=%1 inGame=%2 creating=%3 host=%4 name=%5 roomId=0x%6")
            .arg(rm.isInRoom() ? 1 : 0)
            .arg(rm.isInGame() ? 1 : 0)
            .arg((rm.isCreating() || rm.isCreateProcessing()) ? 1 : 0)
            .arg(rm.isOnHost() ? 1 : 0)
            .arg(rm.roomName().isEmpty() ? QStringLiteral("-") : rm.roomName())
            .arg(QString::number(rm.currentRoomId(), 16).toUpper());
    }
    // leave / unhost：与房间界面「离开房间」按钮同一套规则（自动化测试用，不结束 war3）
    //   建房中 -> /unhost(取消建房)；房主且房内只剩自己 -> /unhost；其余 -> /leave
    //   unhost 强制走解散（仅房主）。指令先发（携带当前 roomId），再做本地离房清理。
    if (cmd == QLatin1String("leave") || cmd == QLatin1String("unhost")) {
        RoomManager &rm = RoomManager::instance();
        const bool creating = rm.isCreating() || rm.isCreateProcessing();
        if (!rm.isInRoom() && !creating)
            return QStringLiteral("ERR %1: not in room ").arg(cmd) + statusLine();
        if (rm.isInGame())
            return QStringLiteral("ERR %1: game running, use killgame ").arg(cmd) + statusLine();
        if (cmd == QLatin1String("unhost") && !rm.isOnHost() && !creating)
            return QStringLiteral("ERR unhost: not room host ") + statusLine();

        // 与 RoomComponent.qml exitRoomAction 相同口径：已占用槽位 (slotStatus==2) 且能解析出玩家名才算真人
        int humans = 0;
        const QVariantList slotList = rm.getGameSlots();
        for (const QVariant &slotVar : slotList) {
            const QVariantMap slot = slotVar.toMap();
            if (slot.value(QStringLiteral("slotStatus")).toInt() == 2
                && !rm.getPlayerName(slot.value(QStringLiteral("pid")).toInt()).isEmpty())
                ++humans;
        }

        QString sent;
        quint8 flag = Flag_QmlLeave;
        if (creating) {
            sent = QStringLiteral("/unhost");
            flag = Flag_QmlCreateCancelBtn;
        } else if (rm.isOnHost() && (cmd == QLatin1String("unhost") || humans <= 1)) {
            sent = QStringLiteral("/unhost");
            flag = Flag_QmlUnhost;
        } else {
            sent = QStringLiteral("/leave");
        }
        NetworkManager::instance().handleChatCommand(sent, GlobalConfig::instance().userName(),
                                                     QStringLiteral("RemoteControl %1").arg(cmd), flag);
        rm.cleanup(true);
        return QStringLiteral("OK %1 sent=%2 humans=%3 ").arg(cmd, sent).arg(humans) + statusLine();
    }
    if (cmd == QLatin1String("startgame") || cmd == QLatin1String("/start")) {
        stepStartGame();
        return QStringLiteral("OK startgame ") + statusLine();
    }

    return QStringLiteral("ERR unknown cmd (ping|status|start|host [name]|room|leave|unhost|startgame|stop|reload|version|versions|window|borderless|minimap|move|attack|lasthit|deny|units|tree|trees|eattree|cuttree|bag|use|item|inv|learn|cast|autolearn|skills|lhparam|tactic|aichat|pick|shop|buy|random|heroes|taverns|say|loadmap|focus|key|text|click|rclick|killgame|quit)");
}

QStringList AiControlManager::supportedGameVersions() const
{
    // 与 components/SettingsComponent.qml「游戏版本」下拉保持一致
    return {
        QStringLiteral("1.0.17.5988"), QStringLiteral("1.0.20.6048"), QStringLiteral("1.20.4.6074"),
        QStringLiteral("1.21.0.6263"), QStringLiteral("1.22.0.6328"), QStringLiteral("1.23.0.6352"),
        QStringLiteral("1.24.1.6374"), QStringLiteral("1.24.4.6387"), QStringLiteral("1.25.1.6397"),
        QStringLiteral("1.26.0.6401"), QStringLiteral("1.27.0.52240")
    };
}

QString AiControlManager::currentGameVersion() const
{
    return SettingsManager::instance().gameVersion();
}

QString AiControlManager::installedGameVersion() const
{
#ifdef Q_OS_WIN
    const QString gamePath = SettingsManager::instance().getGamePath().trimmed();
    if (gamePath.isEmpty())
        return QString();
    const QFileInfo location(gamePath);
    const QDir directory(location.isFile() ? location.absolutePath() : location.absoluteFilePath());
    const QString exePath = QDir::toNativeSeparators(directory.filePath(QStringLiteral("war3.exe")));
    const auto nativePath = reinterpret_cast<LPCWSTR>(exePath.utf16());

    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(nativePath, &ignored);
    if (!size || size > 1024 * 1024)
        return QString();
    QByteArray data(static_cast<int>(size), 0);
    VS_FIXEDFILEINFO *info = nullptr;
    UINT infoSize = 0;
    if (!GetFileVersionInfoW(nativePath, 0, size, data.data())
        || !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void **>(&info), &infoSize)
        || infoSize < sizeof(VS_FIXEDFILEINFO) || info->dwSignature != 0xFEEF04BD)
        return QString();
    return QStringLiteral("%1.%2.%3.%4")
        .arg(HIWORD(info->dwFileVersionMS)).arg(LOWORD(info->dwFileVersionMS))
        .arg(HIWORD(info->dwFileVersionLS)).arg(LOWORD(info->dwFileVersionLS));
#else
    return QString();
#endif
}

QString AiControlManager::switchGameVersion(const QString &version)
{
    const QString requested = version.trimmed();
    if (requested.isEmpty())
        return QStringLiteral("ERR usage: version <完整版本|前缀|auto>");

    const QStringList supported = supportedGameVersions();
    const QString installed = installedGameVersion();
    QString target;

    if (requested.compare(QLatin1String("auto"), Qt::CaseInsensitive) == 0
        || requested.compare(QLatin1String("installed"), Qt::CaseInsensitive) == 0) {
        if (installed.isEmpty())
            return QStringLiteral("ERR 无法读取本机 war3.exe 版本（请先设置游戏路径）");
        if (!supported.contains(installed))
            return QStringLiteral("ERR 本机 war3.exe 版本 %1 不在支持列表中").arg(installed);
        target = installed;
    } else if (supported.contains(requested)) {
        target = requested;
    } else {
        // 前缀匹配：1.26 -> 1.26.0.6401；必须唯一
        QStringList hits;
        const QString prefix = requested.endsWith(QLatin1Char('.')) ? requested : requested + QLatin1Char('.');
        for (const QString &v : supported) {
            if (v.startsWith(prefix))
                hits << v;
        }
        if (hits.size() == 1)
            target = hits.first();
        else if (hits.isEmpty())
            return QStringLiteral("ERR 不支持的版本: %1（versions 查看列表）").arg(requested);
        else
            return QStringLiteral("ERR 版本前缀不唯一: %1 -> %2").arg(requested, hits.join(QLatin1Char(',')));
    }

    const QString previous = currentGameVersion();
    if (previous != target)
        SettingsManager::instance().setGameVersion(target);

    // 本机 war3.exe 版本与目标不一致：调用 VersionManager 把 versions/<目标版本> 的游戏文件转换到游戏目录（异步）
    const bool needFileSwitch = !installed.isEmpty() && installed != target;
    if (needFileSwitch) {
        if (ProcessHelper::instance().isProcessRunning(QStringLiteral("war3.exe")))
            return QStringLiteral("ERR 游戏正在运行，无法转换游戏文件到 %1（先 killgame）").arg(target);
        VersionManager::instance().switchVersion(target);
    }

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🔁 [AiControl] 游戏版本 %1 -> %2（请求: %3 | 本机 war3.exe: %4%5）")
            .arg(previous, target, requested, installed.isEmpty() ? QStringLiteral("-") : installed,
                 needFileSwitch ? QStringLiteral(" | 已开始转换游戏文件") : QString()),
        0, true);

    return QStringLiteral("OK gameVersion=%1 previous=%2 installed=%3 switching=%4")
        .arg(target, previous, installed.isEmpty() ? QStringLiteral("-") : installed,
             needFileSwitch ? QStringLiteral("1") : QStringLiteral("0"));
}

bool AiControlManager::sendMinimapAllyPing(float x, float y, float z)
{
    NetCommandAllyPingXYPayload payload{};
    payload.x = x;
    payload.y = y;
    payload.z = z;

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🗺 [AiControl] NetCommandAllyPingXY IPC (%1, %2, %3)")
            .arg(x).arg(y).arg(z),
        0, true);

    // Launcher → DLL；DLL 入队后在游戏 WndProc TIMER 主线程调用，避免跨线程崩溃
    const bool ok = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_NETCOMMAND_ALLY_PING_XY, &payload, sizeof(payload));
    if (!ok) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("❌ [AiControl] NetCommandAllyPingXY IPC 发送失败"),
            0, true);
    }
    return ok;
}

bool AiControlManager::setCameraPosition(float x, float y)
{
    CameraPositionSetterPayload payload{};
    payload.x = x;
    payload.y = y;

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🎥 [AiControl] CameraPositionSetter IPC (%1, %2)").arg(x).arg(y),
        0, true);

    // Launcher → DLL；DLL 入队后在游戏 WndProc TIMER 主线程调用 SetCameraPosition 原生
    const bool ok = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_CAMERA_POSITION_SETTER, &payload, sizeof(payload));
    if (!ok) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("❌ [AiControl] CameraPositionSetter IPC 发送失败"),
            0, true);
    }
    return ok;
}

bool AiControlManager::moveUnit(float x, float y, quint32 orderId)
{
    UnitMovePayload payload{};
    payload.x = x;
    payload.y = y;
    payload.orderId = orderId;
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🏃 [AiControl] UNIT_MOVE IPC order=0x%1 (%2, %3)")
            .arg(orderId, 8, 16, QLatin1Char('0')).arg(x).arg(y),
        0, true);
    const bool ok = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_UNIT_MOVE, &payload, sizeof(payload));
    if (!ok) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("❌ [AiControl] UNIT_MOVE IPC 发送失败"),
            0, true);
    }
    return ok;
}

bool AiControlManager::dumpTrees(float radius, quint32 mode)
{
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_DUMP_TREES;
    payload.target = mode;
    payload.p3 = radius;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::eatTree(float radius)
{
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_EAT_TREE;
    payload.target = AI_TREE_SELECT_NEAREST;
    payload.p3 = radius;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::eatTreeAt(float x, float y, float searchRadius)
{
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_EAT_TREE;
    payload.target = AI_TREE_SELECT_NEAR_POINT;
    payload.x = x;
    payload.y = y;
    payload.p3 = searchRadius;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::cutTree(float radius, bool allowTangoFallback)
{
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_CUT_TREE;
    payload.target = AI_TREE_SELECT_NEAREST;
    payload.p1 = allowTangoFallback ? 1.0f : 0.0f;
    payload.p3 = radius;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::cutTreeAt(float x, float y, float searchRadius, bool allowTangoFallback)
{
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_CUT_TREE;
    payload.target = AI_TREE_SELECT_NEAR_POINT;
    payload.x = x;
    payload.y = y;
    payload.p1 = allowTangoFallback ? 1.0f : 0.0f;
    payload.p3 = searchRadius;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::shareTree(quint32 targetHandle, float radius)
{
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_SHARE_TREE;
    payload.target = targetHandle ? 1u : 0u;
    payload.aux = targetHandle;
    payload.p3 = radius;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::giveTree(quint32 targetHandle)
{
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_INV;
    payload.p1 = static_cast<float>(AI_INV_GIVE);
    payload.target = AI_ITEM_TARGET_ID_BASE + AI_ACT_TANGO;
    payload.p2 = targetHandle ? 1.0f : 0.0f;
    payload.aux = targetHandle;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::dumpInventory()
{
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_ITEMS;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::useItem(const QString &spec)
{
    const QStringList parts = spec.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    std::vector<QByteArray> bufs;
    std::vector<const char *> ptrs;
    for (const QString &s : parts) bufs.push_back(s.toUtf8());
    for (const QByteArray &b : bufs) ptrs.push_back(b.constData());
    AiUnitCommandPayload payload{};
    if (!dotaFillUseItemPayload(static_cast<int>(ptrs.size()),
                                ptrs.empty() ? nullptr : ptrs.data(),
                                &payload, nullptr)) {
        return false;
    }
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::swapItemSlots(int srcSlot, int dstSlot)
{
    if (srcSlot < 1 || srcSlot > 6 || dstSlot < 1 || dstSlot > 6 || srcSlot == dstSlot)
        return false;
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_INV;
    payload.p1 = static_cast<float>(AI_INV_SWAP);
    payload.target = static_cast<quint32>(srcSlot);
    payload.p2 = static_cast<float>(dstSlot);
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::dropItemSlot(int slot, float x, float y, bool useCoords)
{
    if (slot < 1 || slot > 6) return false;
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_INV;
    payload.p1 = static_cast<float>(AI_INV_DROP);
    payload.target = static_cast<quint32>(slot);
    payload.p2 = useCoords ? 1.0f : 0.0f;
    payload.x = x;
    payload.y = y;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::giveItemSlot(int slot, quint32 targetHandle)
{
    if (slot < 1 || slot > 6) return false;
    AiUnitCommandPayload payload{};
    payload.cmd = AI_UNIT_CMD_INV;
    payload.p1 = static_cast<float>(AI_INV_GIVE);
    payload.target = static_cast<quint32>(slot);
    payload.p2 = targetHandle ? 1.0f : 0.0f;
    payload.aux = targetHandle;
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &payload, sizeof(payload));
}

bool AiControlManager::setAiCommandShowChat(bool enabled)
{
    AiCommandShowChatPayload payload{};
    payload.enabled = enabled ? 1 : 0;
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("💬 [AiControl] AI_COMMAND_SHOW_CHAT → %1")
            .arg(enabled ? QStringLiteral("on") : QStringLiteral("off")),
        0, true);
    return IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_COMMAND_SHOW_CHAT, &payload, sizeof(payload));
}

bool AiControlManager::pickHero(const QString &token)
{
    const QByteArray utf8 = token.trimmed().toUtf8();
    unsigned heroIndex = 0;
    if (!resolveDotaHeroToken(utf8.constData(), &heroIndex)) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("❌ [AiControl] pick 未知 token: %1（heroes 可列缩写表）").arg(token),
            0, true);
        return false;
    }

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🎯 [AiControl] pick %1 → #%2 %3")
            .arg(token.trimmed().toLower())
            .arg(heroIndex)
            .arg(QString::fromUtf8(dotaHeroZhNameByIndex(heroIndex))),
        0, true);

    // 同步 QML 选人 UI 状态（预览英雄 + pendingHeroPickId），确保确认后按钮切到「已选择」并高亮已选英雄
    GameManager::instance().notifyAiHeroPickRequested(static_cast<int>(heroIndex));
    // 复用 UI 双击确选 IPC → DLL 状态机（逻辑帧执行，非 IPC 线程直接调游戏）
    NetworkManager::instance().sendHeroPickExecuted(static_cast<int>(heroIndex));
    return true;
}

bool AiControlManager::selectShop(const QString &token)
{
    const QByteArray utf8 = token.trimmed().toUtf8();
    unsigned tavernIndex = 0;
    if (!resolveDotaTavernToken(utf8.constData(), &tavernIndex)) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("❌ [AiControl] shop 未知 token: %1（taverns 可列酒馆表）").arg(token),
            0, true);
        return false;
    }

    // 选酒馆 = 预览路径：找归属该店的任一英雄 → HERO_PICK_PREVIEW → sendTargetClickAction(0x1B Select)
    int sampleHero = 0;
    SharedData *shared = IpcManager::instance().m_pSharedData;
    if (shared) {
        for (int i = 1; i < MAX_HERO && i <= MAX_DOTA83_HERO; ++i) {
            if (shared->allHeroIconSource[i].belongTavernIndex == static_cast<uint8_t>(tavernIndex)) {
                sampleHero = i;
                if (shared->allHeroIconSource[i].tavernHandleId != 0)
                    break;
            }
        }
    }
    if (sampleHero == 0) {
        // SharedData 未就绪时，用固定归属表 HERO_BELONG_TAVERN 的镜像：按常见序号抽样
        // 近卫力1 的代表英雄：撼地神牛=8、流浪剑客=6 等；更稳妥：发预览给该店任一默认英雄
        static const int kSampleHeroByTavern[13] = {
            0,
            8, 33, 82, 91,   // str 1-4: ES, DK, Axe, PitLord-ish
            34, 1, 80, 85,   // agi 1-4: AM, VS, SF, Spec
            5, 19, 94, 102   // int 1-4: CM, Tinker, Invoker, Lich
        };
        if (tavernIndex <= 12)
            sampleHero = kSampleHeroByTavern[tavernIndex];
    }
    if (sampleHero == 0) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("❌ [AiControl] shop #%1 找不到样本英雄").arg(tavernIndex),
            0, true);
        return false;
    }

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🏛 [AiControl] shop %1 → tavern#%2 %3 via hero#%4")
            .arg(token.trimmed().toLower())
            .arg(tavernIndex)
            .arg(QString::fromUtf8(dotaTavernZhNameByIndex(tavernIndex)))
            .arg(sampleHero),
        0, true);

    NetworkManager::instance().sendHeroPickPreview(sampleHero);
    return true;
}

bool AiControlManager::pickRandom()
{
    InGameChatPayload payload{};
    payload.injectMode = INGAME_CHAT_INJECT_ACTION;
    qstrncpy(payload.message, "-random", sizeof(payload.message) - 1);

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🎲 [AiControl] -random ACTION IPC"),
        0, true);

    const bool ok = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_INGAME_CHAT_TO_GAME, &payload, sizeof(payload));
    if (!ok) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("❌ [AiControl] -random IPC 发送失败"),
            0, true);
    }
    return ok;
}

QString AiControlManager::heroAbbrevList(int maxEntries) const
{
    // 每英雄只输出主缩写：index:abbrev:中文
    QStringList rows;
    unsigned seen[MAX_DOTA83_HERO + 1] = {};
    for (unsigned i = 0; i < kDotaHeroAbbrevCount; ++i) {
        const unsigned idx = kDotaHeroAbbrevs[i].index;
        if (idx == 0 || idx > (unsigned)MAX_DOTA83_HERO || seen[idx])
            continue;
        seen[idx] = 1;
        rows.append(QStringLiteral("%1:%2:%3")
                        .arg(idx)
                        .arg(QLatin1String(kDotaHeroAbbrevs[i].abbrev))
                        .arg(QString::fromUtf8(kDotaHeroAbbrevs[i].zhName)));
        if (maxEntries > 0 && rows.size() >= maxEntries)
            break;
    }
    return rows.join(QLatin1Char('|'));
}

QString AiControlManager::tavernAbbrevList(int maxEntries) const
{
    QStringList rows;
    unsigned seen[13] = {};
    for (unsigned i = 0; i < kDotaTavernAbbrevCount; ++i) {
        const unsigned idx = kDotaTavernAbbrevs[i].index;
        if (idx == 0 || idx > 12 || seen[idx])
            continue;
        seen[idx] = 1;
        rows.append(QStringLiteral("%1:%2:%3:%4")
                        .arg(idx)
                        .arg(QLatin1String(kDotaTavernAbbrevs[i].abbrev))
                        .arg(QLatin1String(kDotaTavernAbbrevs[i].unitId))
                        .arg(QString::fromUtf8(kDotaTavernAbbrevs[i].zhName)));
        if (maxEntries > 0 && rows.size() >= maxEntries)
            break;
    }
    return rows.join(QLatin1Char('|'));
}

void AiControlManager::onRemoteNewConnection()
{
    if (!m_remoteServer)
        return;

    while (m_remoteServer->hasPendingConnections()) {
        QTcpSocket *socket = m_remoteServer->nextPendingConnection();
        if (!socket)
            continue;
        // --- AI 删除开始 [AI-CONTROL]：替换严格比较，原因：IPv4 映射的 IPv6 回环地址与 LocalHost 比较会不匹配 ---
        /*
        if (socket->peerAddress() != QHostAddress::LocalHost
            && socket->peerAddress() != QHostAddress::LocalHostIPv6) {
            socket->disconnectFromHost();
            socket->deleteLater();
            continue;
        }
        */
        // --- AI 删除结束 [AI-CONTROL] ---
        // --- AI 修改开始 [AI-CONTROL]：支持本机回环地址（含 IPv4/IPv6/IPv4-mapped 127.0.0.0/8） ---
        const QHostAddress peer = socket->peerAddress();
        bool isLoop = peer.isLoopback()
                      || peer == QHostAddress::LocalHost
                      || peer == QHostAddress::LocalHostIPv6;
        if (!isLoop) {
            bool ok = false;
            const quint32 ipv4 = peer.toIPv4Address(&ok);
            if (ok && (ipv4 & 0xFF000000) == 0x7F000000) {
                isLoop = true;
            }
        }
        if (!isLoop) {
            socket->disconnectFromHost();
            socket->deleteLater();
            continue;
        }
        // --- AI 修改结束 [AI-CONTROL] ---
        socket->setParent(m_remoteServer);
        // 命令都是短单行，限制读缓冲，防止不带换行的数据无限堆积
        socket->setReadBufferSize(kRemoteMaxLineBytes);
        connect(socket, &QTcpSocket::readyRead, this, &AiControlManager::onRemoteReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &AiControlManager::onRemoteDisconnected);
    }
}

void AiControlManager::onRemoteReadyRead()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket)
        return;

    while (socket->canReadLine()) {
        const QByteArray raw = socket->readLine(kRemoteMaxLineBytes);
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty())
            continue;
        const QString reply = handleRemoteCommand(line);
        socket->write(reply.toUtf8());
        socket->write("\n");
        socket->flush();
    }
    // 缓冲已满仍凑不出一整行：超长或非法输入，断开
    if (!socket->canReadLine() && socket->bytesAvailable() >= kRemoteMaxLineBytes) {
        socket->disconnectFromHost();
    }
}

void AiControlManager::onRemoteDisconnected()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    if (socket)
        socket->deleteLater();
}

void AiControlManager::loadConfig()
{
    const QString configPath = QCoreApplication::applicationDirPath()
                               + QStringLiteral("/DebugConfig.ini");
    QSettings settings(configPath, QSettings::IniFormat);
    settings.setIniCodec("UTF-8");
    settings.beginGroup(QStringLiteral("AiControl"));

#ifdef ENABLED_AI_CONTROL
    const bool defaultEnabled = true;
#else
    const bool defaultEnabled = false;
#endif

    const bool enabled = settings.value(QStringLiteral("Enabled"), defaultEnabled).toBool();
    m_autoStart = settings.value(QStringLiteral("AutoStart"), false).toBool();
    m_userName = settings.value(QStringLiteral("UserName")).toString().trimmed();
    m_password = settings.value(QStringLiteral("Password")).toString();
    m_host = settings.value(QStringLiteral("Host")).toString().trimmed();
    // Host 同时作为全局战网主机覆盖：注册表 War3 网关、启动前网关校验、注册、掉线重登都指向它
    // （否则 war3 仍按注册表网关连 CN1 远程战网，与 Launcher 登录的本地 War3Server 不一致）
    GlobalConfig::instance().setBnetHostOverride(enabled ? m_host : QString());
    // API 与 bnet 端口分离：本地 Angular SSR 用 ApiBase=http://127.0.0.1:4000/api
    // 未配置且本地联调时默认指向本机 4000，避免误打 Host:80
    QString apiBase = settings.value(QStringLiteral("ApiBase")).toString().trimmed();
    if (enabled && apiBase.isEmpty()
        && (settings.value(QStringLiteral("UseCustomServer"), false).toBool()
            || settings.value(QStringLiteral("DebugMode"), false).toBool()
            || settings.value(QStringLiteral("TestMode"), false).toBool())) {
        apiBase = QStringLiteral("http://127.0.0.1:4000/api");
    }
    GlobalConfig::instance().setBnetApiBaseOverride(enabled ? apiBase : QString());
    m_port = static_cast<quint16>(settings.value(QStringLiteral("Port"), 6112).toUInt());
    m_serverIndex = settings.value(QStringLiteral("ServerIndex"), 0).toInt();

    m_modeAndMap = settings.value(QStringLiteral("ModeAndMap"), QStringLiteral("AP83")).toString().trimmed();
    m_roomName = settings.value(QStringLiteral("RoomName"), QStringLiteral("AI_DEBUG")).toString().trimmed();
    m_roomPassword = settings.value(QStringLiteral("RoomPassword")).toString();
    m_mapFile = settings.value(QStringLiteral("MapFile")).toString().trimmed();

    m_startupDelayMs = settings.value(QStringLiteral("StartupDelayMs"), 3000).toInt();
    m_stepDelayMs = settings.value(QStringLiteral("StepDelayMs"), 1500).toInt();
    m_startGameDelayMs = settings.value(QStringLiteral("StartGameDelayMs"), 5000).toInt();
    m_stepTimeoutMs = settings.value(QStringLiteral("StepTimeoutMs"), 60000).toInt();
    m_botCheckDelayMs = settings.value(QStringLiteral("BotCheckDelayMs"), 2500).toInt();
    m_autoStartGame = settings.value(QStringLiteral("AutoStartGame"), true).toBool();
    m_skipIfAlreadyLoggedIn = settings.value(QStringLiteral("SkipIfAlreadyLoggedIn"), true).toBool();
    // 测试/调试模式（兼容旧 GuestLogin）：用测试账号真实登录，不跳过战网认证
#ifdef QT_DEBUG
    const bool defaultTestMode = true;
#else
    const bool defaultTestMode = false;
#endif
    bool testMode = settings.value(QStringLiteral("TestMode"), defaultTestMode).toBool();
    if (settings.contains(QStringLiteral("DebugMode")))
        testMode = settings.value(QStringLiteral("DebugMode")).toBool() || testMode;
    if (settings.contains(QStringLiteral("GuestLogin")))
        testMode = settings.value(QStringLiteral("GuestLogin")).toBool() || testMode;
    m_testMode = testMode;
    m_testUserName = settings.value(QStringLiteral("TestUserName"),
                                    QStringLiteral("TestUser01")).toString().trimmed();
    if (m_testUserName.isEmpty())
        m_testUserName = settings.value(QStringLiteral("GuestUserName"),
                                        QStringLiteral("TestUser01")).toString().trimmed();
    if (m_testUserName.isEmpty())
        m_testUserName = QStringLiteral("TestUser01");
    m_testPassword = settings.value(QStringLiteral("TestPassword")).toString();
    // TestEmail 支持 {user} 占位符（替换为小写账号名），默认 {user}@ccdzpt.com：TestUser01 -> testuser01@ccdzpt.com
    // 旧的共用邮箱 461079075@qq.com 统一迁移为按账号区分的模板
    m_testEmail = settings.value(QStringLiteral("TestEmail"), kDefaultTestEmailTemplate).toString().trimmed();
    if (m_testEmail.isEmpty() || m_testEmail.compare(QLatin1String("461079075@qq.com"), Qt::CaseInsensitive) == 0)
        m_testEmail = kDefaultTestEmailTemplate;
    m_autoBindTestEmail = settings.value(QStringLiteral("AutoBindTestEmail"), true).toBool();
    m_testEmailBoundThisSession = false;
    // 兼容旧键 GuestOfflineMap
    m_offlineMapPath = settings.value(QStringLiteral("OfflineMapPath")).toString().trimmed();
    if (m_offlineMapPath.isEmpty())
        m_offlineMapPath = settings.value(QStringLiteral("GuestOfflineMap")).toString().trimmed();
    m_gameVersionSetting = settings.value(QStringLiteral("GameVersion")).toString().trimmed();
    m_useCustomServer = settings.value(QStringLiteral("UseCustomServer"), false).toBool();
    // 空 / 127.0.0.1 / localhost 都会在 apply 时解析；优先对齐 War3Bot control_addr
    m_customServerIp = settings.value(QStringLiteral("CustomServerIp")).toString().trimmed();
    m_customServerPort = static_cast<quint16>(settings.value(QStringLiteral("CustomServerPort"), 6116).toUInt());
    m_war3BotIniPath = settings.value(QStringLiteral("War3BotIniPath")).toString().trimmed();
    m_reportedServerName = settings.value(QStringLiteral("ReportedServerName"),
                                          QStringLiteral("Test")).toString().trimmed();
    if (m_reportedServerName.isEmpty())
        m_reportedServerName = QStringLiteral("Test");
    m_autoSwitchServer = settings.value(QStringLiteral("AutoSwitchServer"), !m_useCustomServer).toBool();
    // 本地自定义服务器没有公网 botInfos 缓存语义，默认不做空闲机器人门控
    m_requireIdleBot = settings.value(QStringLiteral("RequireIdleBot"), !m_useCustomServer).toBool();
    m_maxServerRetries = qMax(0, settings.value(QStringLiteral("MaxServerRetries"), 3).toInt());
    m_maxRoomLostRetries = qMax(0, settings.value(QStringLiteral("MaxRoomLostRetries"), 1).toInt());
    // 自定义模式默认要求 botInfos 里能匹配到 ReportedServerName（如 Test）
    m_requireReportedServer = settings.value(QStringLiteral("RequireReportedServer"),
                                             m_useCustomServer).toBool();
    // 本机 TCP 控制口：Enabled 时默认开；仅绑 127.0.0.1
    m_remoteControlEnabled = settings.value(QStringLiteral("RemoteControlEnabled"), true).toBool();
    m_remoteControlPort = static_cast<quint16>(
        settings.value(QStringLiteral("RemoteControlPort"), 6120).toUInt());
    if (m_remoteControlPort == 0)
        m_remoteControlPort = 6120;
    // 游戏内 -move 等默认不回显聊天（频繁移动会刷屏）；仅调试时可 ShowAiCommandChat=true
    m_showAiCommandChat = settings.value(QStringLiteral("ShowAiCommandChat"), false).toBool();
    // 窗口模式：true 时 startAutomation 前强制 displayMode=1（启动带 -window）；false 不改动显示设置
    m_windowMode = settings.value(QStringLiteral("WindowMode"), false).toBool();

    m_serverOrder = {0, 1, 2}; // CN1, CN2, US1
    if (m_serverIndex < 0 || m_serverIndex > 2)
        m_serverIndex = 0;
    if (m_customServerPort == 0)
        m_customServerPort = 6116;
    // 本地自定义联调时默认不自动切公网节点
    if (m_useCustomServer) {
        m_autoSwitchServer = settings.value(QStringLiteral("AutoSwitchServer"), false).toBool();
        m_requireIdleBot = settings.value(QStringLiteral("RequireIdleBot"), false).toBool();
        m_customServerIp = resolveLocalCustomServerIp();
    }

    settings.endGroup();

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("📄 [AiControl] 配置已加载: %1 (exists=%2)")
            .arg(configPath)
            .arg(QFileInfo::exists(configPath) ? "yes" : "no"),
        0, false);
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("├─ Enabled=%1 AutoStart=%2 AutoStartGame=%3")
            .arg(enabled ? "true" : "false")
            .arg(m_autoStart ? "true" : "false")
            .arg(m_autoStartGame ? "true" : "false"),
        1, false);
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("├─ User=%1 BnetHost=%2:%3 | ApiBase=%4 | CustomServer=%5 %6:%7 | ServerIndex=%8 | Report=%9")
            .arg(m_userName.isEmpty() ? "(fallback)" : m_userName)
            .arg(m_host.isEmpty() ? "(serverAddresses)" : m_host)
            .arg(m_port)
            .arg(GlobalConfig::instance().bnetApiAddress())
            .arg(m_useCustomServer ? "true" : "false")
            .arg(m_customServerIp)
            .arg(m_customServerPort)
            .arg(m_serverIndex)
            .arg(m_reportedServerName),
        1, false);
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("├─ TestMode=%1 testUser=%2 testPassLen=%3")
            .arg(m_testMode ? "true" : "false")
            .arg(m_testUserName)
            .arg(m_testPassword.size()),
        1, false);
    emit testModeChanged(m_testMode);
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("└─ Room=[%1] %2 | delays: start=%3 step=%4 startGame=%5 timeout=%6 | switch=%7 retries=%8")
            .arg(m_modeAndMap, m_roomName)
            .arg(m_startupDelayMs)
            .arg(m_stepDelayMs)
            .arg(m_startGameDelayMs)
            .arg(m_stepTimeoutMs)
            .arg(m_autoSwitchServer ? "true" : "false")
            .arg(m_maxServerRetries),
        1, true);
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🔌 [AiControl] RemoteControl=%1 port=%2 (127.0.0.1 only) | ShowAiCommandChat=%3 | WindowMode=%4")
            .arg(m_remoteControlEnabled ? "true" : "false")
            .arg(m_remoteControlPort)
            .arg(m_showAiCommandChat ? "true" : "false")
            .arg(m_windowMode ? "true" : "false"),
        0, true);

    setEnabled(enabled);
    ensureRemoteControlServer();
    emit windowModeChanged(m_windowMode);
    // war3 已挂钩时同步回显开关（未挂钩则忽略失败；进局后可用 aichat 再推一次）
    if (ProcessHelper::instance().isProcessRunning(QStringLiteral("war3.exe")))
        setAiCommandShowChat(m_showAiCommandChat);
}

void AiControlManager::setWindowMode(bool enabled)
{
    if (m_windowMode == enabled)
        return;
    m_windowMode = enabled;
    emit windowModeChanged(m_windowMode);
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🖥 [AiControl] 会话 WindowMode=%1（不写回 DebugConfig.ini）")
            .arg(enabled ? "true" : "false"),
        0, true);
}

bool AiControlManager::applyWindowMode()
{
    // displayMode：0=全屏(-nativefullscr)，1=窗口(-window)
    const int target = m_windowMode ? 1 : 0;
    SettingsManager::instance().setDisplayMode(target);
    const int actual = SettingsManager::instance().displayMode();
    const bool ok = (actual == target);
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🖥 [AiControl] 应用显示模式 displayMode=%1 (%2) %3")
            .arg(actual)
            .arg(actual == 1 ? QStringLiteral("窗口/-window") : QStringLiteral("全屏/-nativefullscr"))
            .arg(ok ? QStringLiteral("OK") : QStringLiteral("FAILED")),
        0, true);
    return ok;
}

QString AiControlManager::stateText() const
{
    switch (m_state) {
    case Idle: return QStringLiteral("Idle");
    case WaitingReady: return QStringLiteral("WaitingReady");
    case LoggingIn: return QStringLiteral("LoggingIn");
    case WaitingNetwork: return QStringLiteral("WaitingNetwork");
    case CheckingBots: return QStringLiteral("CheckingBots");
    case EnsuringGamePath: return QStringLiteral("EnsuringGamePath");
    case PreparingUi: return QStringLiteral("PreparingUi");
    case CreatingRoom: return QStringLiteral("CreatingRoom");
    case WaitingInRoom: return QStringLiteral("WaitingInRoom");
    case StartingGame: return QStringLiteral("StartingGame");
    case SwitchingServer: return QStringLiteral("SwitchingServer");
    case Completed: return QStringLiteral("Completed");
    case Failed: return QStringLiteral("Failed");
    case Stopped: return QStringLiteral("Stopped");
    }
    return QStringLiteral("Unknown");
}

void AiControlManager::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged(m_enabled);
}

void AiControlManager::setRunning(bool running)
{
    if (m_running == running)
        return;
    m_running = running;
    emit runningChanged(m_running);
}

void AiControlManager::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🔄 [AiControl] 状态 -> %1").arg(stateText()),
        0, true);
    emit stateChanged(m_state);
}

void AiControlManager::setLastError(const QString &error)
{
    if (m_lastError == error)
        return;
    m_lastError = error;
    emit lastErrorChanged(m_lastError);
}

void AiControlManager::connectSignals()
{
    if (m_signalsConnected)
        return;

    connect(&ClientManager::instance(), &ClientManager::loginResult,
            this, &AiControlManager::onLoginResult, Qt::UniqueConnection);
    connect(&NetworkManager::instance(), &NetworkManager::tcpStatusChanged,
            this, &AiControlManager::onTcpStatusChanged, Qt::UniqueConnection);
            connect(&NetworkManager::instance(), &NetworkManager::udpConnectionStatusChanged,
            this, [this](RegistrationState registrationState) {
                if (!m_running || m_state != WaitingNetwork)
                    return;
                if (registrationState != Registered)
                    return;
                DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("✅ [AiControl] UDP 已注册，继续流程"), 0, true);
                clearStepTimeout();
                if (m_useCustomServer && !m_requireIdleBot)
                    ensureGamePathOrContinue(PreparingUi);
                else
                    scheduleNextStep(CheckingBots, 0);
            });
    connect(&RoomManager::instance(), &RoomManager::roomCreatedSuccessfully,
            this, &AiControlManager::onRoomCreatedSuccessfully, Qt::UniqueConnection);
    connect(&RoomManager::instance(), &RoomManager::roomCreatedFailed,
            this, &AiControlManager::onRoomCreatedFailed, Qt::UniqueConnection);
    connect(&RoomManager::instance(), &RoomManager::isInRoomChanged,
            this, &AiControlManager::onIsInRoomChanged, Qt::UniqueConnection);
    connect(&RoomManager::instance(), &RoomManager::isLaunchingChanged,
            this, &AiControlManager::onIsLaunchingChanged, Qt::UniqueConnection);
    connect(&RoomManager::instance(), &RoomManager::isInGameChanged,
            this, &AiControlManager::onIsInGameChanged, Qt::UniqueConnection);
    connect(&PathHelper::instance(), &PathHelper::scanFinished,
            this, &AiControlManager::onPathScanFinished, Qt::UniqueConnection);
    connect(&PathHelper::instance(), &PathHelper::scanFailed,
            this, &AiControlManager::onPathScanFailed, Qt::UniqueConnection);

    m_signalsConnected = true;
}

void AiControlManager::disconnectSignals()
{
    if (!m_signalsConnected)
        return;

    disconnect(&ClientManager::instance(), &ClientManager::loginResult,
               this, &AiControlManager::onLoginResult);
    disconnect(&NetworkManager::instance(), &NetworkManager::tcpStatusChanged,
               this, &AiControlManager::onTcpStatusChanged);
    disconnect(&NetworkManager::instance(), &NetworkManager::udpConnectionStatusChanged,
               this, nullptr);
    disconnect(&RoomManager::instance(), &RoomManager::roomCreatedSuccessfully,
               this, &AiControlManager::onRoomCreatedSuccessfully);
    disconnect(&RoomManager::instance(), &RoomManager::roomCreatedFailed,
               this, &AiControlManager::onRoomCreatedFailed);
    disconnect(&RoomManager::instance(), &RoomManager::isInRoomChanged,
               this, &AiControlManager::onIsInRoomChanged);
    disconnect(&RoomManager::instance(), &RoomManager::isLaunchingChanged,
               this, &AiControlManager::onIsLaunchingChanged);
    disconnect(&RoomManager::instance(), &RoomManager::isInGameChanged,
               this, &AiControlManager::onIsInGameChanged);
    disconnect(&PathHelper::instance(), &PathHelper::scanFinished,
               this, &AiControlManager::onPathScanFinished);
    disconnect(&PathHelper::instance(), &PathHelper::scanFailed,
               this, &AiControlManager::onPathScanFailed);

    m_signalsConnected = false;
}

void AiControlManager::armStepTimeout(int timeoutMs)
{
    clearStepTimeout();
    if (timeoutMs > 0)
        m_stepTimeoutTimer->start(timeoutMs);
}

void AiControlManager::clearStepTimeout()
{
    if (m_stepTimeoutTimer->isActive())
        m_stepTimeoutTimer->stop();
}

void AiControlManager::enableSessionAutoStart(bool enable)
{
    m_autoStart = enable;
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🤖 [AiControl] 会话 AutoStart=%1（不写回 ini）")
            .arg(enable ? "true" : "false"),
        0, true);

    if (!enable) {
        if (m_startupTimer && m_startupTimer->isActive())
            m_startupTimer->stop();
        return;
    }

    if (!m_enabled) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("⚠ [AiControl] Enabled=false，会话 AutoStart 不会自动开跑"),
            0, true);
        return;
    }

    // 构造阶段可能已错过 ini AutoStart；命令行补开时在此预约
    if (!m_running && m_state != LoggingIn && m_state != WaitingNetwork
        && m_state != CheckingBots && m_state != EnsuringGamePath && m_state != PreparingUi
        && m_state != CreatingRoom && m_state != WaitingInRoom
        && m_state != StartingGame && m_state != SwitchingServer) {
        m_startupTimer->start(qMax(0, m_startupDelayMs));
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("└─ ⏱ 会话 AutoStart 已预约，延迟 %1 ms").arg(m_startupDelayMs),
            1, true);
    }
}

void AiControlManager::startAutomation()
{
    if (!m_enabled) {
        fail(QStringLiteral("AiControl 未启用（检查 ENABLED_AI_CONTROL 或 DebugConfig.ini [AiControl] Enabled）"));
        return;
    }
    if (m_running) {
        DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("⚠ [AiControl] 流程已在运行，忽略重复 start"), 0, true);
        return;
    }

    setLastError(QString());
    m_roomReadyHandled = false;
    m_mapDownloadAttempted = false;
    m_versionSwitchAttempted = false;
    m_startHandled = false;
    m_uiPreparedHandled = false;
    m_lobbyCommandHandled = false;
    m_waitingPathScan = false;
    m_stateAfterPathReady = Idle;
    m_serverRetryCount = 0;
    m_roomLostRetryCount = 0;
    connectSignals();
    // 清掉上一轮的终态，否则下面的 m_state == Failed 检查会让重新 start 直接返回
    if (m_state == Failed || m_state == Stopped || m_state == Completed)
        setState(Idle);
    setRunning(true);
    emit automationStarted();

    DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("🚀 [AiControl] 开始自动化流程"), 0, true);
    // 窗口模式：在登录/开局前写入 displayMode，确保后续 launch 参数带 -window
    if (m_windowMode)
        applyWindowMode();
    applyCustomOrPresetServer();
    if (!m_running || m_state == Failed)
        return;
    // 先确保 war3.exe 路径，再登录
    ensureGamePathOrContinue(LoggingIn);
}

void AiControlManager::stopAutomation()
{
    m_startupTimer->stop();
    m_stepDelayTimer->stop();
    clearStepTimeout();

    if (!m_running && m_state != WaitingReady) {
        setState(Stopped);
        return;
    }

    setRunning(false);
    setState(Stopped);
    DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("🛑 [AiControl] 自动化已停止"), 0, true);
    emit automationFinished(false, QStringLiteral("stopped"));
}

void AiControlManager::stepLogin()
{
    if (!m_enabled)
        return;
    connectSignals();
    setRunning(true);
    setLastError(QString());
    scheduleNextStep(LoggingIn, 0);
}

void AiControlManager::stepCreateRoom()
{
    if (!m_enabled)
        return;
    connectSignals();
    setRunning(true);
    setLastError(QString());
    m_roomReadyHandled = false;
    m_uiPreparedHandled = false;
    m_lobbyCommandHandled = false;
    scheduleNextStep(PreparingUi, 0);
}

void AiControlManager::stepStartGame()
{
    if (!m_enabled)
        return;
    connectSignals();
    setRunning(true);
    setLastError(QString());
    m_startHandled = false;
    scheduleNextStep(StartingGame, 0);
}

void AiControlManager::onStartupDelayElapsed()
{
    if (!m_enabled || !m_autoStart)
        return;
    startAutomation();
}

void AiControlManager::scheduleNextStep(State nextState, int delayMs)
{
    if (!m_running && nextState != Idle && nextState != Stopped && nextState != Failed && nextState != Completed)
        setRunning(true);

    setState(nextState);
    const int waitMs = (delayMs >= 0) ? delayMs : m_stepDelayMs;
    if (waitMs <= 0) {
        executeCurrentState();
        return;
    }

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("⏳ [AiControl] %1 将在 %2 ms 后执行").arg(stateText()).arg(waitMs),
        0, true);
    m_stepDelayTimer->start(waitMs);
}

void AiControlManager::onStepDelayElapsed()
{
    executeCurrentState();
}

void AiControlManager::executeCurrentState()
{
    if (!m_running && m_state != Completed && m_state != Failed && m_state != Stopped)
        return;

    switch (m_state) {
    case LoggingIn: {
        // 登录前按 [AiControl] GameVersion 切换版本（版本不一致时服务端校验会直接拒绝登录）
        if (!m_gameVersionSetting.isEmpty()) {
            const QString switched = switchGameVersion(m_gameVersionSetting);
            if (!switched.startsWith(QLatin1String("OK"))) {
                fail(QStringLiteral("切换游戏版本失败（GameVersion=%1）: %2").arg(m_gameVersionSetting, switched));
                return;
            }
            // 本机 war3.exe 与目标版本不一致：已触发 VersionManager 转换游戏文件，等转换完成后再登录
            if (switched.contains(QLatin1String("switching=1"))) {
                if (m_versionSwitchAttempted) {
                    fail(QStringLiteral("游戏文件转换后本机版本仍与目标不一致（GameVersion=%1）").arg(m_gameVersionSetting));
                    return;
                }
                m_versionSwitchAttempted = true;
                armStepTimeout(qMax(m_stepTimeoutMs, 300000));
                auto connection = std::make_shared<QMetaObject::Connection>();
                *connection = connect(&VersionManager::instance(), &VersionManager::switchFinished, this,
                                      [this, connection](bool ok, const QString &versionName, const QString &message) {
                    disconnect(*connection);
                    if (!m_running || m_state != LoggingIn)
                        return;
                    clearStepTimeout();
                    if (!ok) {
                        fail(QStringLiteral("游戏文件转换到 %1 失败: %2").arg(versionName, message));
                        return;
                    }
                    DebugHelper::recordTreeLog(
                        LOG_TAG, QStringLiteral("✅ [AiControl] 游戏文件已转换到 %1，继续登录").arg(versionName), 0, true);
                    scheduleNextStep(LoggingIn, m_stepDelayMs);
                });
                return;
            }
        }
        QString user;
        QString pass;
        if (!ensureCredentials(user, pass)) {
            if (m_testMode) {
                fail(QStringLiteral("测试模式缺少测试账号密码（配置 TestUserName/TestPassword 或 UserName/Password / --ai-user --ai-password）"));
            } else {
                fail(QStringLiteral("缺少登录账号/密码（[AiControl] UserName/Password、--ai-user/--ai-password、或记住的登录信息）"));
            }
            return;
        }
        if (m_testMode) {
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("🧪 [AiControl] 测试/调试模式：使用测试账号 %1 登录战网").arg(user),
                0, true);
        }

        const QString currentUser = GlobalConfig::instance().userName().trimmed();
        if (m_skipIfAlreadyLoggedIn
            && GlobalConfig::instance().isLauncherLoggedIn()
            && ClientManager::instance().isConnected()
            && currentUser.compare(user, Qt::CaseInsensitive) == 0) {
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("✅ [AiControl] 已是目标账号 %1，跳过登录步骤").arg(user),
                0, true);
            emit stepCompleted(QStringLiteral("login"), true, QStringLiteral("already logged in"));
            ensureGamePathOrContinue(PreparingUi);
            return;
        }

        const QString host = resolveHost();
        const quint16 port = resolvePort();
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("🔐 [AiControl] 登录 %1@%2:%3").arg(user, host).arg(port),
            0, true);

        // 同步全局凭据与登录框，避免记住的账号盖掉 AiControl 指定用户
        GlobalConfig::instance().setUserName(user);
        GlobalConfig::instance().setSavedPassword(pass);
        emit loginCredentialsApplied(user, pass);

        armStepTimeout(m_stepTimeoutMs);
        ClientManager::instance().login(user, pass, host, port);
        break;
    }
    case WaitingNetwork: {
        // 网络可能已在登录前就绪：给一个短等待窗口，随后检测空闲机器人
        DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("🌐 [AiControl] 等待 NetworkManager 就绪..."), 0, true);
        armStepTimeout(qMax(m_stepTimeoutMs, 30000));
        QTimer::singleShot(qMax(m_stepDelayMs, 2000), this, [this]() {
            if (!m_running || m_state != WaitingNetwork)
                return;
            DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("↪️ [AiControl] 网络等待结束，开始检测机器人"), 0, true);
            clearStepTimeout();
            scheduleNextStep(CheckingBots, 0);
        });
        break;
    }
    case CheckingBots: {
        armStepTimeout(qMax(m_stepTimeoutMs, 30000));
        // 给 botInfos 同步一点时间（刚切服/连上本地 Bot 时缓存可能为空）
        QTimer::singleShot(qMax(0, m_botCheckDelayMs), this, [this]() {
            if (!m_running || m_state != CheckingBots)
                return;

            // 自定义/本地：优先用 botInfos 里的服务器简称（Test）对齐建房端点
            if (m_useCustomServer) {
                const int matched = countReportedBots(m_reportedServerName, false);
                const int matchedIdle = countReportedBots(m_reportedServerName, true);
                DebugHelper::recordTreeLog(
                    LOG_TAG,
                    QStringLiteral("🤖 [AiControl] 按简称匹配 botInfos: label=%1 matched=%2 idle=%3 total=%4")
                        .arg(m_reportedServerName)
                        .arg(matched)
                        .arg(matchedIdle)
                        .arg(countCachedBots()),
                    0, true);

                if (matched > 0) {
                    applyMatchedReportedServer(QStringLiteral("CheckingBots"));
                    clearStepTimeout();
                    ensureGamePathOrContinue(PreparingUi);
                    return;
                }

                if (m_requireReportedServer) {
                    const QString reason =
                        QStringLiteral("未在 botInfos 中匹配到服务器简称 [%1]，无法作为自定义服继续")
                            .arg(m_reportedServerName);
                    notifyUser(reason, 3);
                    clearStepTimeout();
                    fail(reason);
                    return;
                }

                DebugHelper::recordTreeLog(
                    LOG_TAG,
                    QStringLiteral("⚠ [AiControl] 未匹配到 [%1]，RequireReportedServer=false，沿用已解析端点继续")
                        .arg(m_reportedServerName),
                    0, true);
                clearStepTimeout();
                ensureGamePathOrContinue(PreparingUi);
                return;
            }

            const int total = countCachedBots();
            const int idle = countIdleBots();
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("🤖 [AiControl] 机器人缓存: total=%1 idle=%2 requireIdle=%3")
                    .arg(total).arg(idle).arg(m_requireIdleBot ? "true" : "false"),
                0, true);

            if (m_requireIdleBot && idle <= 0) {
                const QString reason = (total <= 0)
                    ? QStringLiteral("当前服务器未同步到任何机器人节点")
                    : QStringLiteral("当前没有空闲的机器人/主机");
                notifyUser(reason, 3);
                if (trySwitchServer(reason))
                    return;
                clearStepTimeout();
                fail(reason);
                return;
            }

            clearStepTimeout();
            ensureGamePathOrContinue(PreparingUi);
        });
        break;
    }
    case EnsuringGamePath: {
        // 由 ensureGamePathOrContinue / PathHelper 回调驱动
        break;
    }
    case PreparingUi: {
        m_uiPreparedHandled = false;
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("🧭 [AiControl] 模拟真人：关闭欢迎框并切换到房间 Tab (mainIndex=1)"),
            0, true);
        armStepTimeout(qMax(m_stepTimeoutMs, 15000));
        emit prepareUiRequested();
        // QML 异步加载房间页；若未回调则超时兜底继续，避免卡死
        QTimer::singleShot(qMax(m_stepDelayMs, 800), this, [this]() {
            if (!m_running || m_state != PreparingUi || m_uiPreparedHandled)
                return;
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("⚠ [AiControl] UI 准备未收到 QML 回调，使用超时兜底继续"),
                0, true);
            notifyUiPrepared();
        });
        break;
    }
    case SwitchingServer:
        // trySwitchServer 会把下一步设为 WaitingNetwork
        break;
    case CreatingRoom: {
        if (RoomManager::instance().isInRoom()) {
            // start hold 需要随后 /comp /swap：上一局残留的 isInRoom=true 若直接跳过建房，
            // 往往马上变 false，RemoteControl `comp` 会一直 ERR not in room（2026-11-30 实测）。
            if (m_holdInRoomOnce) {
                DebugHelper::recordTreeLog(
                    LOG_TAG,
                    QStringLiteral("⚠ [AiControl] start hold 检测到残留房间，先 /leave 再重建（保证可加电脑）"),
                    0, true);
                const QString leaveUser = GlobalConfig::instance().userName().trimmed().isEmpty()
                        ? m_testUserName : GlobalConfig::instance().userName();
                NetworkManager::instance().handleChatCommand(
                    QStringLiteral("/leave"), leaveUser,
                    QStringLiteral("AiControl hold recreate"), 0);
                RoomManager::instance().transition(RoomManager::RoomPhase::Lobby, QStringLiteral("AiControl hold recreate"));
                // 落到下面真正 /host，不要 return
            } else {
                DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("✅ [AiControl] 已在房间内，跳过建房"), 0, true);
                emit stepCompleted(QStringLiteral("createRoom"), true, QStringLiteral("already in room"));
                if (m_autoStartGame)
                    scheduleNextStep(StartingGame, m_startGameDelayMs);
                else
                    finishSuccess(QStringLiteral("in room, AutoStartGame=false"));
                return;
            }
        }

        // 建房前确认本地有地图：缺失时先下载（MapManager 依次尝试 CN1/CN2/US1/当前服务器/自定义保底源），
        // 否则 QML 预检失败、不会真正建房，只会在 WaitingInRoom 超时
        const QString mapFile = roomMapFileName();
        if (!mapFile.isEmpty() && MapManager::instance().getMapPath(mapFile).isEmpty()) {
            if (m_mapDownloadAttempted) {
                fail(QStringLiteral("地图 %1 下载后仍未找到，无法建房").arg(mapFile));
                return;
            }
            m_mapDownloadAttempted = true;
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("📥 [AiControl] 本地缺少地图 %1，开始下载: %2")
                    .arg(mapFile, MapManager::instance().downloadSources(mapFile).join(QStringLiteral(" → "))),
                0, true);
            // 多源下载可能较慢：至少给 10 分钟
            armStepTimeout(qMax(m_stepTimeoutMs, 600000));
            auto connection = std::make_shared<QMetaObject::Connection>();
            *connection = connect(&MapManager::instance(), &MapManager::downloadFinished, this,
                                  [this, connection, mapFile](bool ok, const QString &name) {
                if (name.compare(mapFile, Qt::CaseInsensitive) != 0)
                    return;
                disconnect(*connection);
                if (!m_running || m_state != CreatingRoom)
                    return;
                clearStepTimeout();
                if (!ok) {
                    fail(QStringLiteral("地图 %1 下载失败：所有下载源均不可用").arg(mapFile));
                    return;
                }
                DebugHelper::recordTreeLog(
                    LOG_TAG, QStringLiteral("✅ [AiControl] 地图 %1 下载完成，继续建房").arg(mapFile), 0, true);
                scheduleNextStep(CreatingRoom, m_stepDelayMs);
            });
            MapManager::instance().startDownload(mapFile);
            return;
        }

        const QString hostCmd = buildHostCommand();
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("🏠 [AiControl] 模拟真人输入建房指令: %1").arg(hostCmd),
            0, true);

        armStepTimeout(m_stepTimeoutMs);
        requestLobbyChatCommand(hostCmd, QStringLiteral("AiControl Fallback Host"));
        setState(WaitingInRoom);
        break;
    }
    case StartingGame: {
        if (!RoomManager::instance().isInRoom()) {
            if (tryRecreateAfterRoomLost(QStringLiteral("执行 /start 前已离开房间")))
                return;
            fail(QStringLiteral("未在房间内，无法执行 /start"));
            return;
        }
        if (RoomManager::instance().isLaunching() || RoomManager::instance().isInGame()
                || RoomManager::instance().isGameRunning()
                || MainUIFunction::instance().shouldReuseRunningWar3Process()) {
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("✅ [AiControl] 游戏已在启动/进行中或可复用平台 war3+钩子会话，跳过重复 /start"),
                0, true);
            finishSuccess(QStringLiteral("game already launching/running"));
            return;
        }

        // /start 前再次确认路径（防止中途被清空）
        if (!PathHelper::instance().hasConfiguredWar3Path()) {
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("📂 [AiControl] /start 前检测到路径未设置，先扫描"),
                0, true);
            ensureGamePathOrContinue(StartingGame);
            return;
        }

        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("⚔ [AiControl] 模拟真人在房间内输入 /start"),
            0, true);
        armStepTimeout(m_stepTimeoutMs);
        requestLobbyChatCommand(QStringLiteral("/start"), QStringLiteral("AiControl Fallback Start"));
        break;
    }
    case WaitingReady:
    case WaitingInRoom:
    case Idle:
    case Completed:
    case Failed:
    case Stopped:
        break;
    }
}

bool AiControlManager::ensureCredentials(QString &user, QString &pass) const
{
    // 1) 会话/ini 显式凭据（--ai-user / RemoteControl login / UserName）
    user = m_userName.trimmed();
    pass = m_password;

    if (m_testMode) {
        // 测试/调试模式：只用测试账号，不回退记住的个人账号（如 wuxiancong）
        if (user.isEmpty())
            user = m_testUserName.trimmed();
        if (pass.isEmpty())
            pass = m_testPassword;
        return !user.isEmpty() && !pass.isEmpty();
    }

    if (user.isEmpty())
        user = GlobalConfig::instance().rememberedUserName().trimmed();
    if (user.isEmpty())
        user = GlobalConfig::instance().userName().trimmed();
    if (pass.isEmpty())
        pass = GlobalConfig::instance().savedPassword();

    return !user.isEmpty() && !pass.isEmpty();
}

void AiControlManager::setTestMode(bool enabled)
{
    if (m_testMode == enabled)
        return;
    m_testMode = enabled;
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🧪 [AiControl] TestMode -> %1").arg(enabled ? "true" : "false"),
        0, true);
    emit testModeChanged(m_testMode);
}

void AiControlManager::setSessionCredentials(const QString &userName, const QString &password)
{
    const QString user = userName.trimmed();
    if (!user.isEmpty())
        m_userName = user;
    // 允许显式传空密码覆盖；命令行未带 --ai-password 时 value 为空，不应清空已有 ini 密码
    // 调用方：命令行仅在 isSet(aiPassword) 时传入；RemoteControl login 必带非空 pass
    if (!password.isNull())
        m_password = password;

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🔑 [AiControl] 会话凭据已设置: user=%1 passLen=%2")
            .arg(m_userName.isEmpty() ? QStringLiteral("(空)") : m_userName)
            .arg(m_password.size()),
        0, true);
    if (!m_userName.isEmpty()) {
        GlobalConfig::instance().setUserName(m_userName);
        if (!m_password.isEmpty())
            GlobalConfig::instance().setSavedPassword(m_password);
        emit loginCredentialsApplied(m_userName, m_password);
    }
}

void AiControlManager::ensureGamePathOrContinue(State nextState)
{
    if (!m_running && nextState != Idle && nextState != Stopped && nextState != Failed && nextState != Completed)
        setRunning(true);

    if (PathHelper::instance().hasConfiguredWar3Path()) {
        const QString path = PathHelper::instance().normalizeWar3ExePath(
            SettingsManager::instance().getGamePath());
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("✅ [AiControl] 游戏路径已就绪: %1").arg(path),
            0, true);
        m_waitingPathScan = false;
        scheduleNextStep(nextState, 0);
        return;
    }

    m_stateAfterPathReady = nextState;
    m_waitingPathScan = true;
    setState(EnsuringGamePath);
    armStepTimeout(qMax(m_stepTimeoutMs, 30000));

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("📂 [AiControl] 未设置 war3.exe 路径，启动 PathHelper 扫描..."),
        0, true);

    // 若扫描已在跑，等回调；否则强制扫一次
    if (PathHelper::instance().isScanning()) {
        DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("⏳ [AiControl] 复用进行中的路径扫描"), 0, true);
    } else if (!PathHelper::instance().candidatePaths().isEmpty()) {
        onPathScanFinished(PathHelper::instance().candidatePaths());
    } else {
        PathHelper::instance().startScan(true);
    }
}

bool AiControlManager::applyFirstScannedGamePath(const QStringList &paths)
{
    for (const QString &raw : paths) {
        const QString exe = PathHelper::instance().normalizeWar3ExePath(raw);
        if (exe.isEmpty())
            continue;
        SettingsManager::instance().saveGamePath(exe);
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("✅ [AiControl] 已自动设置游戏路径: %1").arg(exe),
            0, true);
        emit stepCompleted(QStringLiteral("ensureGamePath"), true, exe);
        return true;
    }
    return false;
}

void AiControlManager::onPathScanFinished(const QStringList &paths)
{
    if (!m_running || !m_waitingPathScan || m_state != EnsuringGamePath)
        return;

    clearStepTimeout();
    m_waitingPathScan = false;

    if (!applyFirstScannedGamePath(paths)) {
        fail(QStringLiteral("没有搜索到有效的魔兽争霸3路径，请下载后重试"));
        return;
    }

    const State next = (m_stateAfterPathReady == Idle) ? LoggingIn : m_stateAfterPathReady;
    m_stateAfterPathReady = Idle;
    scheduleNextStep(next, m_stepDelayMs);
}

void AiControlManager::onPathScanFailed(const QString &reason)
{
    if (!m_running || !m_waitingPathScan || m_state != EnsuringGamePath)
        return;

    clearStepTimeout();
    m_waitingPathScan = false;
    m_stateAfterPathReady = Idle;
    fail(reason.isEmpty()
             ? QStringLiteral("没有搜索到有效的魔兽争霸3路径，请下载后重试")
             : reason);
}

QString AiControlManager::resolveHost() const
{
    if (!m_host.isEmpty())
        return m_host;
    return GlobalConfig::instance().serverAddresses(static_cast<quint32>(qMax(0, m_serverIndex)));
}

quint16 AiControlManager::resolvePort() const
{
    return m_port == 0 ? static_cast<quint16>(6112) : m_port;
}

void AiControlManager::fail(const QString &reason, bool showPopup)
{
    clearStepTimeout();
    m_stepDelayTimer->stop();
    setLastError(reason);
    setState(Failed);
    setRunning(false);
    DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("❌ [AiControl] 失败: %1").arg(reason), 0, true);
    if (showPopup)
        notifyUser(reason, 3);
    emit automationFinished(false, reason);
}

void AiControlManager::finishSuccess(const QString &message)
{
    clearStepTimeout();
    m_stepDelayTimer->stop();
    setState(Completed);
    setRunning(false);
    DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("🎉 [AiControl] 完成: %1").arg(message), 0, true);
    emit automationFinished(true, message);
}

void AiControlManager::onLoginResult(bool success, const QString &message)
{
    if (!m_running || m_state != LoggingIn)
        return;

    clearStepTimeout();
    if (!success) {
        emit stepCompleted(QStringLiteral("login"), false, message);
        fail(QStringLiteral("登录失败: %1").arg(message));
        return;
    }

    GlobalConfig::instance().setIsLauncherLoggedIn(true);

    // 测试模式：登录成功后自动绑定测试邮箱（注册邮箱已验证 + 临时邮箱自动激活）
    if (m_testMode && m_autoBindTestEmail && !m_testEmailBoundThisSession) {
        QString user;
        QString pass;
        ensureCredentials(user, pass);
        bindTestEmail(m_testEmail, user, true);
    }

    emit stepCompleted(QStringLiteral("login"), true, message);
    scheduleNextStep(WaitingNetwork, m_stepDelayMs);
}

QString AiControlManager::bindTestEmail(const QString &email, const QString &userName, bool async)
{
    QString user = userName.trimmed();
    if (user.isEmpty())
        user = GlobalConfig::instance().userName().trimmed();
    if (user.isEmpty())
        user = m_testUserName.trimmed();
    if (user.isEmpty())
        user = m_userName.trimmed();

    QString mail = email.trimmed();
    if (mail.isEmpty())
        mail = m_testEmail.trimmed();
    if (mail.isEmpty())
        mail = kDefaultTestEmailTemplate;

    if (user.isEmpty())
        return QStringLiteral("ERR bindemail: empty username");

    // {user} -> 小写账号名（每个测试账号独立邮箱，如 testuser01@ccdzpt.com）
    mail.replace(QStringLiteral("{user}"), user.toLower());

    // 本地 War3Server（Host 覆盖）：没有 Web API，直接在战网连接上发 SID_SETEMAIL (0x59) 写入账号邮箱，
    // 否则 bnetd 登录返回 0x0E（未绑定邮箱），后续建房会被提示未绑定邮箱
    if (!GlobalConfig::instance().bnetHostOverride().isEmpty()) {
        if (!ClientManager::instance().isConnected())
            return QStringLiteral("ERR bindemail: 战网未连接");
        ClientManager::instance().setEmail(mail);
        m_testEmailBoundThisSession = true;
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("📧 [AiControl] 本地战网：已发送 SID_SETEMAIL user=%1 email=%2").arg(user, mail),
            0, true);
        return QStringLiteral("OK bindemail user=%1 email=%2 via=SID_SETEMAIL").arg(user, mail);
    }

    QString apiBase = GlobalConfig::instance().bnetApiAddress().trimmed();
    while (apiBase.endsWith(QLatin1Char('/')))
        apiBase.chop(1);

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("📧 [AiControl] 绑定测试邮箱 user=%1 email=%2 async=%3")
            .arg(user, mail, async ? QStringLiteral("1") : QStringLiteral("0")),
        0, true);

    auto postJson = [](QNetworkAccessManager *nam, const QUrl &url, const QJsonObject &body,
                       int timeoutMs = 12000) -> QPair<bool, QJsonObject> {
        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("War3Launcher-AiControl/1.0"));
        req.setRawHeader("Accept", "application/json");
        QNetworkReply *reply = nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
        loop.exec();
        QJsonObject obj;
        bool ok = false;
        if (reply->isFinished() && reply->error() == QNetworkReply::NoError) {
            QJsonParseError pe{};
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &pe);
            if (pe.error == QJsonParseError::NoError && doc.isObject()) {
                obj = doc.object();
                ok = obj.value(QStringLiteral("success")).toBool();
            }
        }
        reply->deleteLater();
        return qMakePair(ok, obj);
    };

    auto getUrl = [](QNetworkAccessManager *nam, const QUrl &url, int timeoutMs = 12000) -> bool {
        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("War3Launcher-AiControl/1.0"));
        QNetworkReply *reply = nam->get(req);
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
        loop.exec();
        const bool ok = reply->isFinished() && reply->error() == QNetworkReply::NoError;
        reply->deleteLater();
        return ok;
    };

    auto doBind = [this, user, mail, apiBase, postJson, getUrl]() -> QString {
        auto *nam = new QNetworkAccessManager();

        // 1) 优先新接口 bind_test_email.php（部署后可用）
        {
            QJsonObject body{{QStringLiteral("username"), user},
                             {QStringLiteral("email"), mail},
                             {QStringLiteral("auto_verify"), true},
                             {QStringLiteral("send_mail"), false}};
            auto r = postJson(nam, QUrl(apiBase + QStringLiteral("/bind_test_email.php")), body);
            if (r.first) {
                nam->deleteLater();
                m_testEmailBoundThisSession = true;
                if (ClientManager::instance().isConnected())
                    ClientManager::instance().setEmail(mail);
                DebugHelper::recordTreeLog(
                    LOG_TAG,
                    QStringLiteral("✅ [AiControl] bind_test_email 成功 user=%1 email=%2").arg(user, mail),
                    0, true);
                return QStringLiteral("OK bindemail user=%1 email=%2 via=bind_test_email").arg(user, mail);
            }
        }

        // 2) 回退：已有 set_email.php（注册邮箱直接 verified）+ set_temp_email.php + 自动点激活链接
        {
            QJsonObject regBody{{QStringLiteral("username"), user},
                                {QStringLiteral("email"), mail},
                                {QStringLiteral("type"), QStringLiteral("registered")},
                                {QStringLiteral("check_duplicate"), false}};
            auto reg = postJson(nam, QUrl(apiBase + QStringLiteral("/set_email.php")), regBody);
            if (!reg.first) {
                const QString msg = reg.second.value(QStringLiteral("message")).toString(QStringLiteral("set_email failed"));
                nam->deleteLater();
                DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("❌ [AiControl] set_email: %1").arg(msg), 0, true);
                return QStringLiteral("ERR bindemail %1").arg(msg);
            }

            QJsonObject tempBody{{QStringLiteral("username"), user},
                                 {QStringLiteral("email"), mail}};
            auto temp = postJson(nam, QUrl(apiBase + QStringLiteral("/set_temp_email.php")), tempBody);
            QString verifyLink;
            if (temp.first) {
                verifyLink = temp.second.value(QStringLiteral("data")).toObject()
                                 .value(QStringLiteral("debug_verify_link")).toString();
                if (!verifyLink.isEmpty()) {
                    const bool clicked = getUrl(nam, QUrl(verifyLink));
                    DebugHelper::recordTreeLog(
                        LOG_TAG,
                        QStringLiteral("🔗 [AiControl] 自动访问临时邮箱激活链接: %1")
                            .arg(clicked ? QStringLiteral("OK") : QStringLiteral("FAIL")),
                        0, true);
                }
            }

            nam->deleteLater();
            m_testEmailBoundThisSession = true;
            if (ClientManager::instance().isConnected())
                ClientManager::instance().setEmail(mail);
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("✅ [AiControl] set_email(+temp) 成功 user=%1 email=%2").arg(user, mail),
                0, true);
            return QStringLiteral("OK bindemail user=%1 email=%2 via=set_email").arg(user, mail);
        }
    };

    if (async) {
        QTimer::singleShot(0, this, [doBind]() { doBind(); });
        return QStringLiteral("OK bindemail queued user=%1 email=%2").arg(user, mail);
    }
    return doBind();
}

int AiControlManager::countCachedBots() const
{
    return NetworkManager::instance().getCachedBotInfos().size();
}

int AiControlManager::countIdleBots() const
{
    int idle = 0;
    const auto bots = NetworkManager::instance().getCachedBotInfos();
    for (auto it = bots.constBegin(); it != bots.constEnd(); ++it) {
        if (it.value().botState == BotState::Idle)
            ++idle;
    }
    return idle;
}

bool AiControlManager::isRetryableCreateError(int errorCode) const
{
    switch (static_cast<ErrorCode>(errorCode)) {
    case ERR_NO_BOTS_AVAILABLE:
    case ERR_WAIT_HOST_TIMEOUT:
    case ERR_TASK_TIMEOUT:
    case ERR_TASK_INTERRUPTED:
    case ERR_CREATE_INTERRUPTED:
    case ERR_CREATE_ERROR:
    case ERR_BOT_NOT_ACTIVE:
    case ERR_BOT_STATE_NOT_RIGHT:
        return true;
    default:
        return false;
    }
}

void AiControlManager::notifyUser(const QString &message, int type)
{
    if (message.isEmpty())
        return;
    emit RoomManager::instance().showMessage(message, type, false);
}

void AiControlManager::persistCustomServerConfig(const QString &ip, quint16 port) const
{
    const QStringList paths = {
        GlobalConfig::instance().getConfigFilePath(),
        GlobalConfig::instance().getRegistryPath(),
        GlobalConfig::instance().getAppDataConfigPath()
    };

    for (int i = 0; i < paths.size(); ++i) {
        const bool isReg = (i == 1);
        QSettings settings(paths[i], isReg ? QSettings::NativeFormat : QSettings::IniFormat);
        if (!isReg)
            settings.setIniCodec("UTF-8");
        settings.setValue(QStringLiteral("Bot/name"), QStringLiteral("Custom"));
        settings.setValue(QStringLiteral("Bot/custom_ip"), ip);
        settings.setValue(QStringLiteral("Bot/custom_port"), port);
        settings.sync();
    }

    // 同步写回 DebugConfig，避免下次启动仍读到过期 CustomServerIp
    const QString debugIni = QCoreApplication::applicationDirPath()
                             + QStringLiteral("/DebugConfig.ini");
    QSettings debugSettings(debugIni, QSettings::IniFormat);
    debugSettings.setIniCodec("UTF-8");
    debugSettings.beginGroup(QStringLiteral("AiControl"));
    debugSettings.setValue(QStringLiteral("CustomServerIp"), ip);
    debugSettings.setValue(QStringLiteral("CustomServerPort"), port);
    debugSettings.endGroup();
    debugSettings.sync();
}

QStringList AiControlManager::war3BotIniCandidates() const
{
    QStringList candidates;
    if (!m_war3BotIniPath.trimmed().isEmpty())
        candidates << QDir::cleanPath(m_war3BotIniPath.trimmed());

    const QDir appDir(QCoreApplication::applicationDirPath());
    const QString kit = appDir.dirName(); // e.g. Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release
    // War3Launcher/build/<kit> → War3Bot/build/<kit>/config/war3bot.ini
    candidates << QDir::cleanPath(appDir.absoluteFilePath(
        QStringLiteral("../../War3Bot/build/%1/config/war3bot.ini").arg(kit)));
    candidates << QDir::cleanPath(appDir.absoluteFilePath(
        QStringLiteral("../../../War3Bot/build/%1/config/war3bot.ini").arg(kit)));
    candidates << QStringLiteral(
        "D:/Qt/workspace/War3Bot/build/Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release/config/war3bot.ini");

    candidates.removeDuplicates();
    return candidates;
}

bool AiControlManager::readWar3BotControlEndpoint(QString *outIp, quint16 *outPort) const
{
    if (!outIp)
        return false;

    for (const QString &path : war3BotIniCandidates()) {
        if (!QFileInfo::exists(path))
            continue;

        QSettings settings(path, QSettings::IniFormat);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        settings.setIniCodec("UTF-8");
#endif

        // Bot 启动 resolveAndSyncControlAddr 写的是 [server] control_addr
        QString ip = settings.value(QStringLiteral("server/control_addr")).toString().trimmed();
        quint16 port = static_cast<quint16>(
            settings.value(QStringLiteral("server/control_port"), 6116).toUInt());

        // 兼容 [AiControl] ControlAddr（若 server 段为空）
        if (ip.isEmpty()) {
            ip = settings.value(QStringLiteral("AiControl/ControlAddr")).toString().trimmed();
            port = static_cast<quint16>(
                settings.value(QStringLiteral("AiControl/ControlPort"), port ? port : 6116).toUInt());
        }

        if (ip.isEmpty()
            || ip == QStringLiteral("127.0.0.1")
            || ip.compare(QStringLiteral("localhost"), Qt::CaseInsensitive) == 0
            || ip == QStringLiteral("0.0.0.0")
            || ip == QStringLiteral("::1")
            || ip.startsWith(QStringLiteral("127."))) {
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("⚠ [AiControl] War3Bot.ini 端点无效，跳过: %1 (addr=%2)")
                    .arg(path, ip.isEmpty() ? QStringLiteral("<empty>") : ip),
                0, true);
            continue;
        }

        if (port == 0)
            port = 6116;

        *outIp = ip;
        if (outPort)
            *outPort = port;

        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("✅ [AiControl] 读取 War3Bot control_addr=%1:%2 ← %3")
                .arg(ip).arg(port).arg(path),
            0, true);
        return true;
    }
    return false;
}

QString AiControlManager::resolveLocalCustomServerIp() const
{
    const QString configured = m_customServerIp.trimmed();
    const bool configuredIsLoopback = configured.isEmpty()
        || configured == QStringLiteral("127.0.0.1")
        || configured.compare(QStringLiteral("localhost"), Qt::CaseInsensitive) == 0
        || configured == QStringLiteral("0.0.0.0")
        || configured == QStringLiteral("::1");

    QStringList physical;
    QStringList virtualIps;
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        if (!(iface.flags() & QNetworkInterface::IsUp)
            || !(iface.flags() & QNetworkInterface::IsRunning)
            || (iface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        const QString name = iface.humanReadableName().toLower();
        const bool isVirtual = name.contains(QStringLiteral("vmware"))
                               || name.contains(QStringLiteral("virtual"))
                               || name.contains(QStringLiteral("vbox"))
                               || name.contains(QStringLiteral("vethernet"))
                               || name.contains(QStringLiteral("hyper-v"))
                               || name.contains(QStringLiteral("docker"))
                               || name.contains(QStringLiteral("wsl"))
                               || name.contains(QStringLiteral("veth"))
                               || name.contains(QStringLiteral("br-"))
                               || name.contains(QStringLiteral("tun"))
                               || name.contains(QStringLiteral("tap"))
                               || name.contains(QStringLiteral("singbox"))
                               || name.contains(QStringLiteral("clash"))
                               || name.contains(QStringLiteral("wireguard"))
                               || name.contains(QStringLiteral("wintun"));
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            const QString ip = entry.ip().toString();
            if (ip.startsWith(QStringLiteral("127.")) || ip.startsWith(QStringLiteral("169.254.")))
                continue;
            const bool entryVirtual = isVirtual
                                      || ip.startsWith(QStringLiteral("172.17."))
                                      || ip.startsWith(QStringLiteral("172.18."))
                                      || ip.startsWith(QStringLiteral("172.19."));
            if (entryVirtual)
                virtualIps << ip;
            else
                physical << ip;
        }
    }

    auto sortIps = [](QStringList &list) {
        std::sort(list.begin(), list.end(), [](const QString &a, const QString &b) {
            auto score = [](const QString &ip) -> int {
                if (ip.startsWith(QStringLiteral("192.168."))) return 100;
                if (ip.startsWith(QStringLiteral("10."))) return 80;
                if (ip.startsWith(QStringLiteral("172.17."))
                    || ip.startsWith(QStringLiteral("172.18."))
                    || ip.startsWith(QStringLiteral("172.19."))) return 10;
                if (ip.startsWith(QStringLiteral("172."))) return 50;
                return 40;
            };
            return score(a) > score(b);
        });
    };

    // 配置的 IP 必须是当前本机网卡地址，否则视为过期（例如 DHCP 变更后仍写着旧 IP）
    if (!configuredIsLoopback) {
        if (physical.contains(configured) || virtualIps.contains(configured))
            return configured;
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("⚠ [AiControl] CustomServerIp=%1 不在本机网卡上，改用当前本机 IPv4")
                .arg(configured),
            0, true);
    }

    if (!physical.isEmpty()) {
        sortIps(physical);
        return physical.first();
    }
    if (!virtualIps.isEmpty()) {
        sortIps(virtualIps);
        return virtualIps.first();
    }
    return QString();
}

bool AiControlManager::serverLabelEquals(const QString &a, const QString &b)
{
    return a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive) == 0;
}

int AiControlManager::countReportedBots(const QString &serverLabel, bool idleOnly) const
{
    if (serverLabel.trimmed().isEmpty())
        return 0;
    int count = 0;
    const auto bots = NetworkManager::instance().getCachedBotInfos();
    for (auto it = bots.constBegin(); it != bots.constEnd(); ++it) {
        if (!serverLabelEquals(it.value().serverName, serverLabel))
            continue;
        if (idleOnly && it.value().botState != BotState::Idle)
            continue;
        ++count;
    }
    return count;
}

bool AiControlManager::matchReportedServerEndpoint(const QString &serverLabel, QString *outIp,
                                                   quint16 *outPort, QString *outBotUser) const
{
    if (!outIp || serverLabel.trimmed().isEmpty())
        return false;

    const auto bots = NetworkManager::instance().getCachedBotInfos();
    const BotInfo *best = nullptr;
    for (auto it = bots.constBegin(); it != bots.constEnd(); ++it) {
        const BotInfo &bot = it.value();
        if (!serverLabelEquals(bot.serverName, serverLabel))
            continue;
        if (bot.address.trimmed().isEmpty())
            continue;
        if (!best) {
            best = &bot;
            continue;
        }
        // 优先 Idle
        const bool bestIdle = (best->botState == BotState::Idle);
        const bool curIdle = (bot.botState == BotState::Idle);
        if (curIdle && !bestIdle)
            best = &bot;
    }
    if (!best)
        return false;

    QString ip = best->address.trimmed();
    // address 偶发带端口：只取主机部分
    if (ip.contains(QLatin1Char(':'))) {
        const QHostAddress parsed(ip.section(QLatin1Char(':'), 0, 0));
        if (!parsed.isNull())
            ip = parsed.toString();
        else
            ip = ip.section(QLatin1Char(':'), 0, 0);
    }
    if (ip.isEmpty() || ip == QStringLiteral("127.0.0.1")
        || ip.startsWith(QStringLiteral("127."))) {
        return false;
    }

    *outIp = ip;
    if (outPort)
        *outPort = (m_customServerPort == 0) ? static_cast<quint16>(6116) : m_customServerPort;
    if (outBotUser)
        *outBotUser = best->userName;
    return true;
}

bool AiControlManager::applyMatchedReportedServer(const QString &reason)
{
    QString ip;
    quint16 port = m_customServerPort;
    QString botUser;
    if (!matchReportedServerEndpoint(m_reportedServerName, &ip, &port, &botUser))
        return false;

    const bool changed = (ip.compare(m_customServerIp, Qt::CaseInsensitive) != 0)
                         || (port != m_customServerPort);
    m_customServerIp = ip;
    m_customServerPort = port;
    persistCustomServerConfig(m_customServerIp, m_customServerPort);
    SettingsManager::instance().setSelectedServer(QStringLiteral("自定义"));
    RoomManager::instance().setSelectedServer(QStringLiteral("自定义"), QStringLiteral("AiControl"));
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("✅ [AiControl] 匹配服务器简称 [%1] → 自定义端点 %2:%3 (bot=%4, reason=%5)")
            .arg(m_reportedServerName, m_customServerIp)
            .arg(m_customServerPort)
            .arg(botUser.isEmpty() ? QStringLiteral("?") : botUser, reason),
        0, true);
    if (changed)
        NetworkManager::instance().handleCustomServer();
    return true;
}

void AiControlManager::applyCustomOrPresetServer()
{
    if (m_useCustomServer) {
        // 优先级：
        // 1) War3Bot.ini control_addr（本地实测以 War3Bot 当前实际启动端点为准，避免旧 botInfos 公网缓存死锁）
        // 2) 已缓存 botInfos 中匹配 ReportedServerName（如 Test）
        // 3) 本机网卡探测
        QString botIp;
        quint16 botPort = m_customServerPort;
        QString botUser;
        if (readWar3BotControlEndpoint(&botIp, &botPort)) {
            m_customServerIp = botIp;
            m_customServerPort = botPort;
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("🔗 [AiControl] 优先使用 War3Bot.ini control_addr=%1:%2 引导连接")
                    .arg(m_customServerIp).arg(m_customServerPort),
                0, true);
        } else if (matchReportedServerEndpoint(m_reportedServerName, &botIp, &botPort, &botUser)) {
            m_customServerIp = botIp;
            m_customServerPort = botPort;
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("🔗 [AiControl] 启动时已有 botInfos，匹配 [%1] → %2:%3 (bot=%4)")
                    .arg(m_reportedServerName, m_customServerIp)
                    .arg(m_customServerPort)
                    .arg(botUser),
                0, true);
        } else {
            m_customServerIp = resolveLocalCustomServerIp();
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("⚠ [AiControl] 未读到 War3Bot.ini / botInfos，回退本机探测: %1:%2")
                    .arg(m_customServerIp).arg(m_customServerPort),
                0, true);
        }
        if (m_customServerIp.isEmpty()) {
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("❌ [AiControl] 未找到本机 IPv4，无法连接本地 War3Bot（禁止使用 127.0.0.1）"),
                0, true);
            fail(QStringLiteral("未找到本机 IPv4，无法连接本地 War3Bot"));
            return;
        }
        persistCustomServerConfig(m_customServerIp, m_customServerPort);
        SettingsManager::instance().setSelectedServer(QStringLiteral("自定义"));
        RoomManager::instance().setSelectedServer(QStringLiteral("自定义"), QStringLiteral("AiControl"));
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("🏠 [AiControl] 使用本地自定义服务器 %1:%2（目标简称=%3）")
                .arg(m_customServerIp).arg(m_customServerPort).arg(m_reportedServerName),
            0, true);
        NetworkManager::instance().handleCustomServer();
        return;
    }

    const auto serverName = static_cast<GlobalConfig::ServerName>(m_serverIndex);
    const QString serverStr = GlobalConfig::instance().serverNameToString(serverName);
    SettingsManager::instance().setSelectedServer(serverStr);
    RoomManager::instance().setSelectedServer(serverStr, QStringLiteral("AiControl"));
    NetworkManager::instance().setupServer(serverName);
}

bool AiControlManager::trySwitchServer(const QString &reason)
{
    if (m_useCustomServer) {
        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("⚠ [AiControl] 本地自定义服务器模式，跳过公网切服: %1").arg(reason),
            0, true);
        return false;
    }
    if (!m_autoSwitchServer || m_serverRetryCount >= m_maxServerRetries) {
        return false;
    }

    const int previousIndex = m_serverIndex;
    m_serverRetryCount++;
    m_serverIndex = (m_serverIndex + 1) % 3;
    if (m_serverOrder.isEmpty())
        m_serverOrder = {0, 1, 2};

    const auto serverName = static_cast<GlobalConfig::ServerName>(m_serverIndex);
    const QString serverStr = GlobalConfig::instance().serverNameToString(serverName);
    const QString tip = QStringLiteral("建房失败（%1），正在切换服务器 %2 → %3 （第 %4/%5 次）")
                            .arg(reason)
                            .arg(GlobalConfig::instance().serverNameToString(
                                static_cast<GlobalConfig::ServerName>(previousIndex)))
                            .arg(serverStr)
                            .arg(m_serverRetryCount)
                            .arg(m_maxServerRetries);

    DebugHelper::recordTreeLog(LOG_TAG, QStringLiteral("🔁 [AiControl] %1").arg(tip), 0, true);
    notifyUser(tip, 2);

    m_roomReadyHandled = false;
    SettingsManager::instance().setSelectedServer(serverStr);
    RoomManager::instance().setSelectedServer(serverStr, QStringLiteral("AiControl"));
    NetworkManager::instance().setupServer(serverName);

    setState(SwitchingServer);
    scheduleNextStep(WaitingNetwork, qMax(m_stepDelayMs, 3000));
    return true;
}

void AiControlManager::onTcpStatusChanged(bool connected, const QString &statusText)
{
    if (!m_running || m_state != WaitingNetwork || !connected)
        return;

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("✅ [AiControl] TCP 已连通: %1，准备检测机器人").arg(statusText),
        0, true);
    clearStepTimeout();
    scheduleNextStep(CheckingBots, m_stepDelayMs);
}

void AiControlManager::advanceAfterRoomReady(const QString &reason)
{
    if (m_roomReadyHandled)
        return;
    m_roomReadyHandled = true;

    clearStepTimeout();
    emit stepCompleted(QStringLiteral("createRoom"), true, reason);
    if (m_autoStartGame && !m_holdInRoomOnce)
        scheduleNextStep(StartingGame, m_startGameDelayMs);
    else
        finishSuccess(QStringLiteral("%1, %2").arg(reason, m_holdInRoomOnce ? QStringLiteral("start hold: waiting in room (swap / startgame)")
                                                                             : QStringLiteral("AutoStartGame=false")));
}

bool AiControlManager::tryRecreateAfterRoomLost(const QString &reason)
{
    if (!m_running || m_startHandled)
        return false;
    if (m_roomLostRetryCount >= m_maxRoomLostRetries)
        return false;

    ++m_roomLostRetryCount;
    m_roomReadyHandled = false;
    m_uiPreparedHandled = false;
    m_lobbyCommandHandled = false;
    m_stepDelayTimer->stop();
    clearStepTimeout();

    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("🔁 [AiControl] 进房后掉线，重建房间 (%1/%2): %3")
            .arg(m_roomLostRetryCount)
            .arg(m_maxRoomLostRetries)
            .arg(reason),
        0, true);
    notifyUser(QStringLiteral("进房后掉线，正在重建房间…"), 2);
    scheduleNextStep(PreparingUi, qMax(m_stepDelayMs, 1500));
    return true;
}

void AiControlManager::notifyUiPrepared()
{
    if (!m_running || m_state != PreparingUi || m_uiPreparedHandled)
        return;

    m_uiPreparedHandled = true;
    clearStepTimeout();
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("✅ [AiControl] UI 已准备（欢迎框已关，房间 Tab 已激活）"),
        0, true);
    emit stepCompleted(QStringLiteral("prepareUi"), true, QStringLiteral("room tab ready"));
    scheduleNextStep(CreatingRoom, m_stepDelayMs);
}

void AiControlManager::notifyLobbyCommandHandled(bool ok, const QString &detail)
{
    if (!m_running)
        return;
    if (m_state != CreatingRoom && m_state != WaitingInRoom && m_state != StartingGame)
        return;

    m_lobbyCommandHandled = true;
    DebugHelper::recordTreeLog(
        LOG_TAG,
        QStringLiteral("%1 [AiControl] QML 已模拟发送指令: %2")
            .arg(ok ? QStringLiteral("✅") : QStringLiteral("⚠"),
                 detail.isEmpty() ? QStringLiteral("(empty)") : detail),
        0, true);

    if (!ok && m_state == StartingGame) {
        clearStepTimeout();
        fail(QStringLiteral("房间内发送 /start 失败: %1").arg(detail));
    }
}

QString AiControlManager::roomMapFileName() const
{
    // [AiControl] MapFile 显式指定优先；否则按 ModeAndMap 推断（与 RoomComponent.getRealFileName 一致）
    if (!m_mapFile.isEmpty())
        return m_mapFile;
    if (m_modeAndMap.contains(QLatin1String("83")))
        return QStringLiteral("DotA v6.83d.w3x");
    return QString();
}

QString AiControlManager::buildHostCommand() const
{
    QString cmd = QStringLiteral("/host %1 %2").arg(m_modeAndMap, m_roomName);
    if (!m_roomPassword.isEmpty())
        cmd += QLatin1Char('|') + m_roomPassword;
    return cmd;
}

void AiControlManager::requestLobbyChatCommand(const QString &command, const QString &fallbackSource)
{
    m_lobbyCommandHandled = false;
    emit lobbyChatCommandRequested(command);

    // 若房间页尚未加载/未接线，短暂等待后走 C++ 聊天指令兜底（仍不提前 launchGame）
    QTimer::singleShot(qMax(m_stepDelayMs, 1200), this, [this, command, fallbackSource]() {
        if (!m_running || m_lobbyCommandHandled)
            return;
        if (m_state != CreatingRoom && m_state != WaitingInRoom && m_state != StartingGame)
            return;

        DebugHelper::recordTreeLog(
            LOG_TAG,
            QStringLiteral("⚠ [AiControl] QML 未处理聊天指令，回退直发: %1").arg(command),
            0, true);
        sendChatCommandFallback(command, fallbackSource);
    });
}

void AiControlManager::sendChatCommandFallback(const QString &command, const QString &source)
{
    const QString userName = GlobalConfig::instance().userName();
    if (command.trimmed().startsWith(QStringLiteral("/host"), Qt::CaseInsensitive)) {
        // 与大厅发送按钮对齐：声明 Launcher 来源并同步 UI 字段，但不拉起 War3
        const QString uiMode = modeFromModeAndMap(m_modeAndMap);
        const QString uiMap = mapFromModeAndMap(m_modeAndMap);
        RoomManager::instance().setJoinSource(RoomManager::Launcher, QStringLiteral("AiControl"));
        RoomManager::instance().transition(RoomManager::RoomPhase::Creating, QStringLiteral("AiControl"));
        RoomManager::instance().setSelectedMode(uiMode, QStringLiteral("AiControl"));
        if (!uiMap.isEmpty())
            RoomManager::instance().setSelectedMap(uiMap, QStringLiteral("AiControl"));
        RoomManager::instance().setSendName(m_roomName, QStringLiteral("AiControl"));
        RoomManager::instance().setSendPassword(m_roomPassword, QStringLiteral("AiControl"));
        GlobalConfig::instance().setSilentMode(true);
    }

    NetworkManager::instance().handleChatCommand(command, userName, source);
    m_lobbyCommandHandled = true;
}

QString AiControlManager::modeFromModeAndMap(const QString &modeAndMap) const
{
    // "/host AP83 name" 中 AP83 是模式+地图别名；UI selectedMode 只要 AP
    QString token = modeAndMap.trimmed().toUpper();
    if (token.endsWith(QStringLiteral("83")))
        token.chop(2);
    else if (token.endsWith(QStringLiteral("88")))
        token.chop(2);
    return token.isEmpty() ? QStringLiteral("AP") : token;
}

QString AiControlManager::mapFromModeAndMap(const QString &modeAndMap) const
{
    const QString token = modeAndMap.trimmed().toUpper();
    if (token.contains(QStringLiteral("83")))
        return QStringLiteral("DotA v6.83d.w3x");
    return QString();
}

void AiControlManager::onRoomCreatedSuccessfully(bool /*isMigration*/)
{
    if (!m_running || (m_state != CreatingRoom && m_state != WaitingInRoom))
        return;
    advanceAfterRoomReady(QStringLiteral("room created"));
}

void AiControlManager::onRoomCreatedFailed(const QString &reason, int errorCode)
{
    if (!m_running || (m_state != CreatingRoom && m_state != WaitingInRoom && m_state != CheckingBots))
        return;
    if (m_roomReadyHandled)
        return;

    clearStepTimeout();
    emit stepCompleted(QStringLiteral("createRoom"), false, reason);

    // NetworkManager 已通过 showMessage/roomCreatedFailed 弹窗；此处避免立刻再弹一次，优先尝试切服
    if (isRetryableCreateError(errorCode) && trySwitchServer(reason))
        return;

    fail(QStringLiteral("建房失败(%1): %2").arg(errorCode).arg(reason), false);
}

void AiControlManager::onIsInRoomChanged(bool inRoom)
{
    if (!m_running)
        return;

    if (inRoom) {
        if (m_state != CreatingRoom && m_state != WaitingInRoom)
            return;
        // 有些路径可能先置 isInRoom，再建房成功信号稍后到达；此处兜底推进
        advanceAfterRoomReady(QStringLiteral("isInRoom=true"));
        return;
    }

    // 进房成功后、/start 前被二次 FindRoom/CloseSocket 踢出时，尝试重建
    if (!m_roomReadyHandled || m_startHandled)
        return;
    if (m_state != WaitingInRoom && m_state != StartingGame)
        return;

    if (!tryRecreateAfterRoomLost(QStringLiteral("isInRoom=false before /start")))
        fail(QStringLiteral("进房后意外离开房间，无法执行 /start"));
}

#ifdef Q_OS_WIN
static void aiScheduleAutoBorderlessFullscreen(QObject *owner)
{
    if (SettingsManager::instance().displayMode() != 1)
        return;
    // 必须等真正进局（RoomManager::isInGame()）后再改窗口样式，避免在 D3D8 初始化期触发 War3 窗口销毁重建导致 hook 卸载
    auto attempts = std::make_shared<int>(0);
    auto settled = std::make_shared<bool>(false);
    QTimer *timer = new QTimer(owner);
    timer->setInterval(500);
    QObject::connect(timer, &QTimer::timeout, owner, [timer, attempts, settled]() {
        ++(*attempts);
        if (!RoomManager::instance().isInGame()) {
            if (*attempts >= 240) {
                timer->stop();
                timer->deleteLater();
            }
            return;
        }
        HWND hwnd = aiFindWar3Window();
        if (hwnd && IsWindow(hwnd) && IsWindowVisible(hwnd)) {
            if (!(*settled)) {
                *settled = true;
                return;
            }
            const int ws = SettingsManager::instance().windowStyle();
            const QString targetAction = (ws == 1) ? QStringLiteral("max") : QStringLiteral("borderless");
            QString desc;
            const bool ok = aiControlWar3Window(targetAction, &desc);
            DebugHelper::recordTreeLog(
                LOG_TAG,
                QStringLiteral("🖥 [AiControl] 进局后自动应用窗口形态 (%1): %2 (%3)")
                    .arg(targetAction, ok ? QStringLiteral("成功") : QStringLiteral("失败"), desc),
                0, true);
            timer->stop();
            timer->deleteLater();
            return;
        }
        if (*attempts >= 240) {
            timer->stop();
            timer->deleteLater();
        }
    });
    timer->start();
}
#endif

void AiControlManager::onIsLaunchingChanged(bool launching)
{
    if (!m_running || m_state != StartingGame || !launching)
        return;
    if (m_startHandled)
        return;
    m_startHandled = true;

#ifdef Q_OS_WIN
    aiScheduleAutoBorderlessFullscreen(this);
#endif

    clearStepTimeout();
    emit stepCompleted(QStringLiteral("startGame"), true, QStringLiteral("launching"));
    finishSuccess(QStringLiteral("game launching"));
}

void AiControlManager::onIsInGameChanged(bool inGame)
{
    if (!m_running || m_state != StartingGame || !inGame)
        return;
    if (m_startHandled)
        return;
    m_startHandled = true;

#ifdef Q_OS_WIN
    aiScheduleAutoBorderlessFullscreen(this);
#endif

    clearStepTimeout();
    emit stepCompleted(QStringLiteral("startGame"), true, QStringLiteral("in game"));
    finishSuccess(QStringLiteral("in game"));
}

void AiControlManager::onStepTimeout()
{
    if (!m_running)
        return;
    fail(QStringLiteral("步骤超时: %1").arg(stateText()));
}
