#ifndef GAMEMONITOR_H
#define GAMEMONITOR_H

#include <QTimer>
#include <QObject>
#include <QString>
#include <QThread>
#include <QWinEventNotifier>
#include "../workers/WmiWorker.h"

enum SetupStep {
    InitIPC = 0,    // 0. 初始化 Qt 端 IPC
    CallInit,       // 1. 调用 DLL 的 initialize
    CallHooks,      // 2. 调用 DLL 的 installAllHooks
    Finished        // 3. 完成
};

class GameMonitor : public QObject
{
    Q_OBJECT
public:
    // 禁止拷贝和赋值
    GameMonitor(const GameMonitor&) = delete;
    GameMonitor &operator=(const GameMonitor&) = delete;

    // 获取单例实例
    static GameMonitor &instance();

    Q_INVOKABLE void cleanup();
    Q_INVOKABLE bool checkGameStatus();
    Q_INVOKABLE bool checkHookStatusAndInstall(bool checkImmediately = false);

    void initGameMonitor();
    void maintainHeartbeat();
    void startMonitoring(const QString &path);

private:
    explicit GameMonitor(QObject *parent = nullptr);
    ~GameMonitor();

    enum MonitorMode { ModeTimer, ModeWmi };
    MonitorMode m_monitorMode = ModeWmi;
    void setupExitMonitoring(unsigned long pid);

private slots:
    void onDllCheckTimeout();
    void onSetupTimeout();
    void onTimerTimeout() { checkHookStatusAndInstall(false); }
    void onWmiProcessStarted(unsigned long pid);
    void onWmiProcessFinished();
    void onGamePathChanged(const QString &newPath);

signals:
    void gameStateChanged(bool isRunning, int stateFlag);

private:
    QString m_gamePath;
    QString m_targetExeName;
    SetupStep m_currentStep;
    int m_installRetryCount;
    int m_injectionDelay;
    int m_monitorInterval;
    bool m_enableMonitor = false;
    bool m_lastGameRunning;
    bool m_isFullyInitialized;
    std::atomic<bool> m_isInjecting{false};
    // 定时器
    QTimer *m_timer;
    QTimer *m_setupTimer;
    QTimer *m_gameStatusTimer;
    QTimer *m_dllCheckTimer;

    // WMI 方案
    QThread *m_wmiThread = nullptr;
    WmiWorker *m_wmiWorker = nullptr;
    HANDLE m_hProcess = nullptr;
    QWinEventNotifier *m_exitNotifier = nullptr;
};

#endif // GAMEMONITOR_H
