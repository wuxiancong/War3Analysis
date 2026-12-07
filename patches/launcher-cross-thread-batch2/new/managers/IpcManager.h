#ifndef IPCMANAGER_H
#define IPCMANAGER_H

#include <QTimer>
#include <QMutex>
#include <QThread>
#include <QObject>
#include <QWinEventNotifier>

#include <windows.h>
#include "../shared/SharedMemory.h"

class IpcManager : public QObject
{
    Q_OBJECT
public:
    // 禁止拷贝和赋值
    IpcManager(const IpcManager&) = delete;
    IpcManager &operator=(const IpcManager&) = delete;

    // 获取单例实例
    static IpcManager &instance();

    Q_INVOKABLE void    resetIpc();
    Q_INVOKABLE void    cleanup();
    Q_INVOKABLE QString initIpcManager();
    /** 把 GlobalConfig::bnetHostOverride 写入共享内存 bnet_server_ip（共享内存未建立时忽略） */
    void syncBnetServerIp();
    Q_INVOKABLE int     getSceneState() const;
    Q_INVOKABLE QString getSceneStateDescription(SceneState state) const;
    Q_INVOKABLE void updateGlobalConfigToSharedMemory(const QString &updateFrom = "");

    QWinEventNotifier *m_eventNotifier        = nullptr;
    SharedData        *m_pSharedData          = nullptr;
    HANDLE            m_hSharedMemory         = NULL;
    HANDLE            m_hIpcEvent             = NULL;

public slots:
    void onUiCleanupTimeout();
    void onIpcMessageReceived();

signals:
    void ipcMessageReceived();

private:
    explicit IpcManager(QObject *parent = nullptr);
    ~IpcManager();

public:
    void syncSettingsPanelTitleAndLabels();
    void setProtectionStatus(bool protect);
    void lockLaunchPlayerList(const QStringList &playerList);
    void updatePlayerStatus(const QVariantMap &readyStates);
    void updatePidMapping(quint8 pid, const QString &userName);
    void syncLoadingPanelTitle(const QString &customTitle = "");
    void syncLaunchingPanelTitle(const QString &customTitle = "");
    bool sendIpcBufferMessage(IpcMessageType type, const void* data = nullptr, quint32 size = 0);
    bool sendIpcDirectMessage(IpcMessageType type, const void *data = nullptr, quint32 size = 0);
    bool updateGamePingHud(quint32 pingMs, bool visible);

private:
    QMutex m_ipcSendMutex;
    QStringList m_lockedPlayerList;
    bool m_isLaunchProtecting = false;
    QTimer *m_uiCleanupTimer = nullptr;
    mutable QMutex m_playerListWriteMutex;
    mutable QMutex m_roomSnapshotMutex;
    mutable QMutex m_panelTitleMutex;
    QString m_cachedSelectedMode;
    QString m_cachedRoomName;
    QString m_cachedRuntimeMode;
    QString m_cachedEffectiveMode;
};

#endif // IPCMANAGER_H
