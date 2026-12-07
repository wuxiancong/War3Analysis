#include "IpcManager.h"
#include "../GlobalConfig.h"
#include <QCoreApplication>
#include <QHostAddress>
#include "../helpers/DebugHelper.h"
#include "../managers/RoomManager.h"
#include "../managers/ThreadManager.h"
#include "../managers/NetworkManager.h"

IpcManager &IpcManager::instance()
{
    static IpcManager instance;
    return instance;
}

IpcManager::IpcManager(QObject *parent) : QObject(parent)
{
    m_uiCleanupTimer = new QTimer(this);
    connect(m_uiCleanupTimer, &QTimer::timeout, this, &IpcManager::onUiCleanupTimeout);

    connect(&GlobalConfig::instance(), &GlobalConfig::userNameChanged, this, [this]() {
        this->updateGlobalConfigToSharedMemory();
    });
    connect(&GlobalConfig::instance(), &GlobalConfig::savedPasswordChanged, this, [this]() {
        this->updateGlobalConfigToSharedMemory();
    });
    connect(&GlobalConfig::instance(), &GlobalConfig::rememberMeChanged, this, [this]() {
        this->updateGlobalConfigToSharedMemory();
    });
    connect(&GlobalConfig::instance(), &GlobalConfig::silentModeChanged, this, [this]() {
        this->updateGlobalConfigToSharedMemory();
    });

    DebugHelper::recordTreeLog("ipc_manager", "✅ [IpcManager] 全局配置变更监听已启动", 0, true);

    setObjectName("IpcManager");
    ThreadManager::instance().registerInstance(this, "IpcManager");
}

IpcManager::~IpcManager() {
    cleanup();
}

void IpcManager::cleanup()
{
    static const QString LOG_TAG = "ipc_manager";

    DebugHelper::recordTreeLog(LOG_TAG, "🔗 [IPC 服务解绑]", 0, false);
    QString threadId = QString::number((quintptr)QThread::currentThreadId());
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 🧵 执行线程: %1").arg(threadId), 1, false);

    // 清理共享内存
    bool memReleased = false;
    if (m_pSharedData) {
        UnmapViewOfFile(m_pSharedData);
        m_pSharedData = nullptr;
        memReleased = true;
    }

    if (m_hSharedMemory) {
        CloseHandle(m_hSharedMemory);
        m_hSharedMemory = NULL;
        memReleased = true;
    }

    if (memReleased) {
        DebugHelper::recordTreeLog(LOG_TAG, "├─ ♻ 内存释放: SharedMemory 句柄已关闭", 1, false);
    }

    if (m_hIpcEvent) {
        CloseHandle(m_hIpcEvent);
        m_hIpcEvent = NULL;
    }

    if (m_uiCleanupTimer) {
        m_uiCleanupTimer->stop();
        m_uiCleanupTimer->deleteLater();
        m_uiCleanupTimer = nullptr;
    }
    DebugHelper::recordTreeLog(LOG_TAG, "└─ ✅ 最终状态: IPC 服务已完全卸载并彻底停止", 1, true);

    this->disconnect();
}

void IpcManager::syncBnetServerIp()
{
    if (!m_pSharedData)
        return;
    const QString host = GlobalConfig::instance().bnetHostOverride();
    // 只接受 IPv4 字面量（hook 侧按点分十进制字符串比较）
    const QHostAddress addr(host);
    const bool valid = !host.isEmpty() && addr.protocol() == QAbstractSocket::IPv4Protocol;
    qstrncpy(m_pSharedData->bnet_server_ip, valid ? host.toLatin1().constData() : "",
             sizeof(m_pSharedData->bnet_server_ip));
    DebugHelper::recordTreeLog(QStringLiteral("ipc_manager"), QString("🌐 [IpcManager] 共享内存 bnet_server_ip = %1")
                                            .arg(valid ? host : QStringLiteral("(空，使用官方服务器列表)")), 1, false);
}

QString IpcManager::initIpcManager()
{
    static const QString LOG_TAG = "ipc_manager";

    if (m_pSharedData) {
        return QString();
    }

    DebugHelper::recordTreeLog(LOG_TAG, "🚀 [IpcManager] 正在初始化共享内存...", 0, false);

    // 1. 创建共享内存
    m_hSharedMemory = CreateFileMappingW(
        INVALID_HANDLE_VALUE,
        NULL,
        PAGE_READWRITE,
        0,
        sizeof(SharedData),
        SHARED_MEM_NAME
        );

    if (m_hSharedMemory == NULL) {
        QString err = QString("CreateFileMapping 失败，错误码: %1").arg(GetLastError());
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ❌ [IpcManager] %1").arg(err), 1, true);
        return err;
    }

    bool alreadyExists = (GetLastError() == ERROR_ALREADY_EXISTS);

    // 2. 创建同步事件
    m_hIpcEvent = CreateEventW(NULL, FALSE, FALSE, IPC_EVENTS_NAME);
    if (m_hIpcEvent == NULL) {
        DWORD winErr = GetLastError();
        QString err = QString("CreateEvent 失败，错误码: %1").arg(winErr);
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ❌ [IpcManager] %1").arg(err), 1, true);
        cleanup();
        return err;
    }

    // 3. 映射物理内存
    m_pSharedData = (SharedData*)MapViewOfFile(m_hSharedMemory, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedData));
    if (m_pSharedData == nullptr) {
        DWORD winErr = GetLastError();
        QString err = QString("MapViewOfFile 失败，错误码: %1").arg(winErr);
        DebugHelper::recordTreeLog(LOG_TAG, QString("└─ ❌ [IpcManager] %1").arg(err), 1, true);
        cleanup();
        return err;
    }

    // 4. 初始化内存数据
    if (!alreadyExists) {
        DebugHelper::recordTreeLog(LOG_TAG, "✅ [IpcManager] 成功创建新共享内存", 1, false);
        memset(m_pSharedData, 0, sizeof(SharedData));
        m_pSharedData->currentRound       = -1;
        m_pSharedData->roomNameColor      = DEFAULT_COLOR;
        m_pSharedData->map_command_signal = MAP_CMD_IDLE;
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, "✅ [IpcManager] 成功附加到现有共享内存", 1, false);
    }

    // 同步本地战网主机（AiControl Host 覆盖），hook 的 connect 据此放行 <IP>:6112 的战网连接
    syncBnetServerIp();

    // 5. 设置 Qt 事件通知器
    if (!m_eventNotifier) {
        m_eventNotifier = new QWinEventNotifier(m_hIpcEvent, this);
        connect(m_eventNotifier, &QWinEventNotifier::activated, this, &IpcManager::onIpcMessageReceived);
    }
    m_eventNotifier->setEnabled(true);

    // 6. 更新共享数据
    updateGlobalConfigToSharedMemory("Init Ipc Manager");

    DebugHelper::recordTreeLog(LOG_TAG, "└─ ✅ [IpcManager] IPC 系统初始化完成", 1, true);
    return QString();
}

void IpcManager::resetIpc()
{
    static const QString LOG_TAG = "ipc_manager";
    if (m_pSharedData) {
        memset(m_pSharedData, 0, sizeof(SharedData));
        m_pSharedData->roomNameColor = DEFAULT_COLOR;
        DebugHelper::recordTreeLog(LOG_TAG, "🧹 [IPC] 共享内存内容已重置，映射指针保持有效", 0, true);
    }
}

int IpcManager::getSceneState() const
{
    if (!m_pSharedData) return 0;
    return static_cast<int>(m_pSharedData->sceneState);
}

void IpcManager::updateGlobalConfigToSharedMemory(const QString &updateFrom)
{
    static const QString LOG_TAG = "ipc_manager";

    if (!m_pSharedData) {
        DebugHelper::recordTreeLog(LOG_TAG, "⚠ [IPC Sync] 同步失败：共享内存指针为空", 0, true);
        return;
    }

    GlobalConfig &globalConfig = GlobalConfig::instance();

    // 1. 获取数据
    // selectedMode 字段只写建房/主机意图，供 DLL fallback 识别 AP83 等；
    // 对局真实模式走 MSG_TYPE_GAME_MODE_CHANGED → runtimeMode，勿用 effectiveMode 回写以免短暂误标 NM 盖掉 host=AP
    // 仅在主线程读取 RoomManager 并刷新快照；IpcBackendThread 等非主线程直接读取已缓存快照，禁止跨线程调 RoomManager。
    QString selectedMode;
    QString roomname;
    QString runtimeMode;
    QString effectiveMode;
    if (qApp && QThread::currentThread() == qApp->thread()) {
        selectedMode  = RoomManager::instance().selectedMode();
        roomname      = RoomManager::instance().roomName();
        runtimeMode   = RoomManager::instance().runtimeMode();
        effectiveMode = RoomManager::instance().effectiveMode();
        QMutexLocker snapLock(&m_roomSnapshotMutex);
        m_cachedSelectedMode  = selectedMode;
        m_cachedRoomName      = roomname;
        m_cachedRuntimeMode   = runtimeMode;
        m_cachedEffectiveMode = effectiveMode;
    } else {
        QMutexLocker snapLock(&m_roomSnapshotMutex);
        selectedMode  = m_cachedSelectedMode;
        roomname      = m_cachedRoomName;
        runtimeMode   = m_cachedRuntimeMode;
        effectiveMode = m_cachedEffectiveMode;
    }
    QString userName     = globalConfig.userName();
    QString clientId     = globalConfig.clientId();
    QString passWord     = globalConfig.savedPassword();
    bool remember        = globalConfig.rememberMe();
    bool silentMode      = globalConfig.silentMode();

    DebugHelper::recordTreeLog(LOG_TAG, QString("🔄 [IPC Sync] 正在同步全局配置到共享内存 (来源: %1):").arg(updateFrom), 0, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 用户名: [%1] (长度: %2)").arg(userName).arg(userName.length()), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 密  码: [%1] (长度: %2)").arg(passWord.isEmpty() ? "EMPTY" : "********").arg(passWord.length()), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 记住我: %1").arg(remember ? "True" : "False"), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 静默模式: %1").arg(silentMode ? "True" : "False"), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 地图模式(host意图): %1 (runtime=%2 effective=%3)")
                                                 .arg(selectedMode,
                                                      runtimeMode.isEmpty()
                                                          ? QStringLiteral("(空)")
                                                          : runtimeMode,
                                                      effectiveMode), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("├─ 房间名称: %1").arg(roomname), 1, false);
    DebugHelper::recordTreeLog(LOG_TAG, QString("└─ 客户端ID: %1").arg(clientId), 1, true);

    // 2. 写入数据
    // 地图模式
    if (!selectedMode.isEmpty()) {
        QByteArray modeBytes = selectedMode.toUtf8();
        strncpy_s(m_pSharedData->selectedMode, sizeof(m_pSharedData->selectedMode), modeBytes.constData(), _TRUNCATE);
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, "⚠ [IPC Sync] 警告: RoomManager 中的模式名为空，不执行覆盖动作", 0, true);
    }
    // 房间名
    if (!roomname.isEmpty()) {
        QByteArray nameBytes = roomname.toUtf8();
        strncpy_s(m_pSharedData->roomName, sizeof(m_pSharedData->roomName), nameBytes.constData(), _TRUNCATE);
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, "⚠ [IPC Sync] 警告: RoomManager 中的房间名为空，不执行覆盖动作", 0, true);
    }
    // 用户名
    if (!userName.isEmpty()) {
        QByteArray nameBytes = userName.toUtf8();
        strncpy_s(m_pSharedData->userName, sizeof(m_pSharedData->userName), nameBytes.constData(), _TRUNCATE);
    } else {
        DebugHelper::recordTreeLog(LOG_TAG, "⚠ [IPC Sync] 警告: GlobalConfig 中的用户名为空，不执行覆盖动作", 0, true);
    }

    // 密码
    if (!passWord.isEmpty()) {
        QByteArray passBytes = passWord.toUtf8();
        strncpy_s(m_pSharedData->passWord, sizeof(m_pSharedData->passWord), passBytes.constData(), _TRUNCATE);
    }

    // 标题
    QByteArray allReadyBytes = tr("全部就绪").toUtf8();
    strncpy_s(m_pSharedData->allReadyText, sizeof(m_pSharedData->allReadyText), allReadyBytes.constData(), _TRUNCATE);

    // ClientId
    if (!clientId.isEmpty()) {
        QByteArray clientIdBytes = clientId.toUtf8();
        strncpy_s(m_pSharedData->clientId, sizeof(m_pSharedData->clientId), clientIdBytes.constData(), _TRUNCATE);
    }

    {
        QMutexLocker locker(&m_playerListWriteMutex);
        m_pSharedData->isProtecting = m_isLaunchProtecting;
        if (m_isLaunchProtecting) {
            memset(m_pSharedData->player_list, 0, sizeof(m_pSharedData->player_list));
            int count = 0;
            for (const QString &name : qAsConst(m_lockedPlayerList)) {
                if (count < 12) {
                    QByteArray nameBytes = name.toUtf8();
                    strncpy_s(m_pSharedData->player_list[count], 32, nameBytes.constData(), _TRUNCATE);
                    count++;
                }
            }
            DebugHelper::recordTreeLog(LOG_TAG, QString("🔄 [IPC Sync] 自动补发白名单完成，人数: %1").arg(count), 0, true);
        }
    }

    syncLoadingPanelTitle();
    syncLaunchingPanelTitle();
    syncSettingsPanelTitleAndLabels();

    m_pSharedData->remember = remember;
    m_pSharedData->silentMode = silentMode;
}

void IpcManager::updatePlayerStatus(const QVariantMap &readyStates)
{
    if (!m_pSharedData) return;

    memset(m_pSharedData->player_ready_status, 0, sizeof(m_pSharedData->player_ready_status));

    int index = 0;
    for (auto it = readyStates.begin(); it != readyStates.end(); ++it) {
        QString key = it.key();
        bool isPid;
        key.toInt(&isPid);
        if (!isPid) continue;

        if (index >= 16) break;

        QVariantMap data = it.value().toMap();
        PlayerReadyStatus &playerReadyStatus = m_pSharedData->player_ready_status[index];

        playerReadyStatus.pid = (uint8_t)data.value("pid").toUInt();
        playerReadyStatus.status = data.value("r").toBool() ? 2 : 1;

        QString name = data.value("name").toString();
        QByteArray nameBytes = name.toUtf8();

        strncpy_s(playerReadyStatus.name, sizeof(playerReadyStatus.name), nameBytes.constData(), _TRUNCATE);

        index++;
    }
    m_pSharedData->player_count = index;
}

void IpcManager::updatePidMapping(quint8 pid, const QString &userName)
{
    if (!m_pSharedData) return;

    if (pid >= MAX_SLOT) return;

    memset(m_pSharedData->pid_to_name[pid], 0, 32);
    if (!userName.isEmpty()) {
        QByteArray nameBytes = userName.toUtf8();
        qstrncpy(m_pSharedData->pid_to_name[pid], nameBytes.constData(), 31);
    }
}

void IpcManager::lockLaunchPlayerList(const QStringList &playerList)
{
    static const QString LOG_TAG = "ipc_manager";
    QMutexLocker locker(&m_playerListWriteMutex);

    // 1. 更新本地缓存
    m_lockedPlayerList = playerList;
    m_isLaunchProtecting = true;

    if (!m_pSharedData) {
        DebugHelper::recordTreeLog(LOG_TAG, "ℹ [IPC] 共享内存未就绪，白名单已暂存至 IpcManager 缓存", 0, true);
        return;
    }

    // 2. 如果共享内存可用，立即执行物理写入
    m_pSharedData->isProtecting = true;
    memset(m_pSharedData->player_list, 0, sizeof(m_pSharedData->player_list));

    quint8 count = 0;
    for (const QString &name : qAsConst(m_lockedPlayerList)) {
        if (count < 12) {
            QByteArray nameBytes = name.toUtf8();
            strncpy_s(m_pSharedData->player_list[count], 32, nameBytes.constData(), _TRUNCATE);
            count++;
        }
    }
    DebugHelper::recordTreeLog(LOG_TAG, QString("🛡 [IPC] 物理写入白名单成功，人数: %1").arg(count), 0, true);
}

void IpcManager::syncSettingsPanelTitleAndLabels()
{
    static const QString LOG_TAG = "ipc_manager";

    if (!m_pSharedData) {
        DebugHelper::recordTreeLog(LOG_TAG, "❌ [IpcManager] 同步国际化文本失败: 共享内存未初始化", 0, true);
        return;
    }

    auto safeSync = [](char* dest, const QString& text, size_t destSize) {
        QByteArray utf8 = text.toUtf8();
        strncpy_s(dest, destSize, utf8.constData(), _TRUNCATE);
    };

    DebugHelper::recordTreeLog(LOG_TAG, "🌍 [IPC] 正在同步国际化语言包到共享内存...", 0, false);

    safeSync(m_pSharedData->i18n_settings_title,        tr("设置"),            64);
    safeSync(m_pSharedData->i18n_inventory_remap,       tr("物品改键"),         64);
    safeSync(m_pSharedData->i18n_skill_remap,           tr("技能改键"),         64);
    safeSync(m_pSharedData->i18n_camera_distance,       tr("相机视距"),         64);

    safeSync(m_pSharedData->i18n_options1_1,            tr("改键方案1"),        64);
    safeSync(m_pSharedData->i18n_options1_2,            tr("改键方案2"),        64);
    safeSync(m_pSharedData->i18n_options1_3,            tr("改键方案3"),        64);

    safeSync(m_pSharedData->i18n_options2_1,            tr("智能改键"),         64);
    safeSync(m_pSharedData->i18n_options2_2,            tr("智能施法"),         64);

    safeSync(m_pSharedData->i18n_unbinding_in_progress, tr("正在解绑..."),      64);
    safeSync(m_pSharedData->i18n_move_to_confirm,       tr("请移动确认绑定"),    64);
    safeSync(m_pSharedData->i18n_bound,                 tr("已绑定"),           64);
    safeSync(m_pSharedData->i18n_binding_in_progress,   tr("正在绑定..."),      64);

    DebugHelper::recordTreeLog(LOG_TAG, "└─ ✅ 国际化文本同步完成", 1, true);
}

void IpcManager::syncLoadingPanelTitle(const QString &customTitle)
{
    static const QString LOG_TAG = "ipc_manager";

    QMutexLocker locker(&m_panelTitleMutex);
    if (!m_pSharedData) {
        DebugHelper::recordTreeLog(LOG_TAG, "❌ [IpcManager] 同步地图加载标题失败: 共享内存未初始化", 0, true);
        return;
    }

    QString finalTitle = customTitle.isEmpty() ? tr("地图加载进度") : customTitle;
    QByteArray titleBytes = finalTitle.toUtf8();

    if (strcmp(m_pSharedData->loadingPanelTitle, titleBytes.constData()) == 0) {
        return;
    }

    qstrncpy(m_pSharedData->loadingPanelTitle, titleBytes.constData(), sizeof(m_pSharedData->loadingPanelTitle));
    DebugHelper::recordTreeLog(LOG_TAG, QString("🗺 [IPC] 地图加载面板标题同步完成: %1").arg(finalTitle), 0, true);
}

void IpcManager::syncLaunchingPanelTitle(const QString &customTitle)
{
    static const QString LOG_TAG = "ipc_manager";

    QMutexLocker locker(&m_panelTitleMutex);
    if (!m_pSharedData) {
        DebugHelper::recordTreeLog(LOG_TAG, "❌ [IpcManager] 同步游戏启动标题失败: 共享内存未初始化", 0, true);
        return;
    }

    if (customTitle.isEmpty() && m_pSharedData->sceneState == SceneState::GameCountdown) {
        return;
    }

    QString finalTitle = customTitle.isEmpty() ? tr("游戏启动进度") : customTitle;
    QByteArray titleBytes = finalTitle.toUtf8();

    if (strcmp(m_pSharedData->launchingPanelTitle, titleBytes.constData()) == 0) {
        return;
    }

    qstrncpy(m_pSharedData->launchingPanelTitle, titleBytes.constData(), sizeof(m_pSharedData->launchingPanelTitle));
    DebugHelper::recordTreeLog(LOG_TAG, QString("📝 [IPC] 游戏启动面板标题同步完成: %1").arg(finalTitle), 0, true);
}

void IpcManager::setProtectionStatus(bool protect)
{
    QMutexLocker locker(&m_playerListWriteMutex);
    m_isLaunchProtecting = protect;
    if (!protect) m_lockedPlayerList.clear();

    if (m_pSharedData) {
        m_pSharedData->isProtecting = protect;
    }
}

bool IpcManager::updateGamePingHud(quint32 pingMs, bool visible)
{
    GamePingHudPayload payload{};
    payload.pingMs = pingMs;
    payload.visible = visible ? 1 : 0;
    const bool sent = sendIpcBufferMessage(MSG_TYPE_SYNC_GAME_PING_HUD, &payload, sizeof(payload));
    DebugHelper::recordTreeLog(
            "game_ping_hud",
            QString("[GamePing HUD] IPC 发送%1 | visible=%2 | ping=%3 ms | scene=%4")
                    .arg(sent ? "成功" : "失败")
                    .arg(visible ? "true" : "false")
                    .arg(pingMs)
                    .arg(m_pSharedData ? static_cast<int>(m_pSharedData->sceneState) : -1),
            0, true);
    return sent;
}

bool IpcManager::sendIpcBufferMessage(IpcMessageType type, const void *data, quint32 size)
{
    static const QString LOG_TAG = "ipc_manager";

    QMutexLocker locker(&m_ipcSendMutex);

    // 1. 检查共享内存是否就绪
    if (!m_pSharedData) {
        DebugHelper::recordTreeLog(LOG_TAG, "❌ [IPC] 共享内存未连接", 0, true);
        return false;
    }

    // 2. 判定优先级与通道路由 (STRING / FAST / SLOW)
    bool isString = (type == MSG_TYPE_GLOBAL_CONST_STRING);
    bool isFast   = !isString && NetworkManager::instance().isFastMessage(type);

    QString channelName = "SLOW";
    volatile LONG *pWriteIdx = nullptr;
    volatile LONG *pReadIdx  = nullptr;
    MessageSlot   *pBuffer   = nullptr;

    // 三通道分流支持
    if (isString) {
        channelName = "STRING";
        pWriteIdx   = &m_pSharedData->string_write_index_l2d;
        pReadIdx    = &m_pSharedData->string_read_index_l2d;
        pBuffer     = m_pSharedData->string_buffer_l2d;
    } else if (isFast) {
        channelName = "FAST";
        pWriteIdx   = &m_pSharedData->fast_write_index_l2d;
        pReadIdx    = &m_pSharedData->fast_read_index_l2d;
        pBuffer     = m_pSharedData->fast_buffer_l2d;
    } else {
        channelName = "SLOW";
        pWriteIdx   = &m_pSharedData->slow_write_index_l2d;
        pReadIdx    = &m_pSharedData->slow_read_index_l2d;
        pBuffer     = m_pSharedData->slow_buffer_l2d;
    }

    // 3. 计算索引并检查溢出
    LONG writeIdx = *pWriteIdx;
    LONG readIdx  = *pReadIdx;

    // 索引来自共享内存：越界（结构体布局不一致 / 内存被踩）时直接丢弃，避免写出映射范围导致崩溃
    if (writeIdx < 0 || writeIdx >= MAX_IPC_PACKET_SIZE || readIdx < 0 || readIdx >= MAX_IPC_PACKET_SIZE) {
        DebugHelper::recordTreeLog(LOG_TAG, QString("❌ [IPC %1] 环形缓冲区索引越界 (write=%2, read=%3)，丢弃类型: %4")
                                                .arg(channelName).arg(writeIdx).arg(readIdx).arg(type), 0, true);
        return false;
    }

    LONG nextWriteIdx = (writeIdx + 1) % MAX_IPC_PACKET_SIZE;

    if (nextWriteIdx == readIdx) {
        DebugHelper::recordTreeLog(LOG_TAG, QString("⚠ [IPC %1] 缓冲区已满！丢弃类型: %2")
                                                .arg(channelName).arg(type), 0, true);
        return false;
    }

    // 4. 获取槽位并填充数据
    MessageSlot &slot = pBuffer[writeIdx];
    slot.type = type;
    slot.size = size;
    slot.socket = 0;
    slot.isFast = isFast;

    if (data && size > 0) {
        // 限制最大长度
        quint32 copySize = qMin(size, (quint32)MAX_IPC_PACKET_SIZE);
        memcpy(slot.payload.data, data, copySize);
        // 字符串安全处理
        if (copySize < MAX_IPC_PACKET_SIZE) {
            slot.payload.data[copySize] = '\0';
        }
    }

    // 5. 原子提交写入索引
    InterlockedExchange(pWriteIdx, nextWriteIdx);

    // 6. 发送信号触发内核事件
    SetEvent(m_hIpcEvent);

    DebugHelper::recordTreeLog(LOG_TAG, QString("📤 [IPC %1] 指令入队 | 类型: %2 | 大小: %3")
                                            .arg(channelName)
                                            .arg(type)
                                            .arg(size), 0, true);
    return true;
}

bool IpcManager::sendIpcDirectMessage(IpcMessageType type, const void *data, quint32 size)
{
    static const QString LOG_TAG = "ipc_manager";

    // 1. 检查共享内存是否就绪
    if (!m_pSharedData) {
        DebugHelper::recordTreeLog(LOG_TAG, "❌ [IPC Direct] 共享内存未连接，无法发送紧急指令", 0, true);
        return false;
    }

    // 2. 检查数据长度
    if (size > MAX_IPC_PACKET_SIZE) {
        DebugHelper::recordTreeLog(LOG_TAG, QString("❌ [IPC Direct] 发送失败：指令载荷过大 (%1 bytes)").arg(size), 0, true);
        return false;
    }

    // 3. 执行物理写入
    memset(m_pSharedData->direct_l2d, 0, MAX_IPC_PACKET_SIZE);

    if (data && size > 0) {
        memcpy(m_pSharedData->direct_l2d, data, size);
        if (size < MAX_IPC_PACKET_SIZE) {
            m_pSharedData->direct_l2d[size] = '\0';
        }
    }

    // 4. 原子提交指令类型
    InterlockedExchange(&m_pSharedData->direct_type_l2d, (LONG)type);

    // 5. 瞬间唤醒 DLL 的监听线程
    if (m_hIpcEvent) {
        SetEvent(m_hIpcEvent);
    }

    DebugHelper::recordTreeLog(LOG_TAG, QString("⚡ [IPC Direct] 紧急指令已下发 | 类型: %1 | 大小: %2")
                                            .arg(type).arg(size), 0, true);
    return true;
}

void IpcManager::onUiCleanupTimeout()
{
    static const QString LOG_TAG = "ipc_manager";

    if (!m_pSharedData) {
        DebugHelper::recordTreeLog(LOG_TAG, "❌ [IPC] 共享内存未连接，无法发送指令到游戏", 0, true);
    }

    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now < NetworkManager::instance().getLastCustomUIMessageTime()) {
        sendIpcBufferMessage(MSG_TYPE_CLEANUP_CUSTOM_UI_MSG, nullptr, 0);
    }
}

void IpcManager::onIpcMessageReceived()
{
    DebugHelper::recordTreeLog("ipc_event", "🔔 [Event] 监听到来自 DLL 的同步信号", 0);

    if (m_pSharedData) {
        // 1. Fast 通道
        long fastRead = m_pSharedData->fast_read_index_d2l;
        long fastWrite = m_pSharedData->fast_write_index_d2l;
        int fastPending = (fastWrite - fastRead + MAX_IPC_PACKET_SIZE) % MAX_IPC_PACKET_SIZE;

        if (fastPending > 0) {
            DebugHelper::recordTreeLog("ipc_event", QString("├─ ⚡ Fast 通道有 %1 条待处理:").arg(fastPending), 1);
            for (int i = 0; i < fastPending; ++i) {
                int idx = (fastRead + i) % MAX_IPC_PACKET_SIZE;
                IpcMessageType type = m_pSharedData->fast_buffer_d2l[idx].type;
                QString typeStr = NetworkManager::instance().ipcMessageTypeToString(type);
                DebugHelper::recordTreeLog("ipc_event", QString("│  └─ [#%1] %2").arg(i + 1).arg(typeStr), 1);
            }
        }

        // 2. Slow 通道
        long slowRead = m_pSharedData->slow_read_index_d2l;
        long slowWrite = m_pSharedData->slow_write_index_d2l;
        int slowPending = (slowWrite - slowRead + MAX_IPC_PACKET_SIZE) % MAX_IPC_PACKET_SIZE;

        if (slowPending > 0) {
            DebugHelper::recordTreeLog("ipc_event", QString("├─ 🐢 Slow 通道有 %1 条待处理:").arg(slowPending), 1);
            for (int i = 0; i < slowPending; ++i) {
                int idx = (slowRead + i) % MAX_IPC_PACKET_SIZE;
                IpcMessageType type = m_pSharedData->slow_buffer_d2l[idx].type;
                QString typeStr = NetworkManager::instance().ipcMessageTypeToString(type);
                DebugHelper::recordTreeLog("ipc_event", QString("│  └─ [#%1] %2").arg(i + 1).arg(typeStr), 1);
            }
        }

        // 3. String 专属通道待处理状态监控
        long strRead = m_pSharedData->string_read_index_d2l;
        long strWrite = m_pSharedData->string_write_index_d2l;
        int strPending = (strWrite - strRead + MAX_IPC_PACKET_SIZE) % MAX_IPC_PACKET_SIZE;

        if (strPending > 0) {
            DebugHelper::recordTreeLog("ipc_event", QString("├─ 🔤 String 通道有 %1 条待处理:").arg(strPending), 1);
            for (int i = 0; i < strPending; ++i) {
                int idx = (strRead + i) % MAX_IPC_PACKET_SIZE;
                IpcMessageType type = m_pSharedData->string_buffer_d2l[idx].type;
                QString typeStr = NetworkManager::instance().ipcMessageTypeToString(type);
                DebugHelper::recordTreeLog("ipc_event", QString("│  └─ [#%1] %2").arg(i + 1).arg(typeStr), 1);
            }
        }

        if (m_pSharedData->direct_type_d2l != MSG_TYPE_EMPTY) {
            IpcMessageType dType = static_cast<IpcMessageType>(m_pSharedData->direct_type_d2l);
            DebugHelper::recordTreeLog("ipc_event",
                                       QString("├─ 📢 紧急 Direct 消息: %1").arg(NetworkManager::instance().ipcMessageTypeToString(dType)), 1);
        }
    }

    m_eventNotifier->setEnabled(false);
    emit ipcMessageReceived();
    m_eventNotifier->setEnabled(true);

    DebugHelper::recordTreeLog("ipc_event", "└─ ✅ 事件信号处理完成", 0, true);
}

QString IpcManager::getSceneStateDescription(SceneState state) const
{
    switch (state) {
    case SceneState::MainMenu:         return "主菜单 (MainMenu)";
    case SceneState::BnetLobby_NoChat: return "战网大厅-无聊天 (BnetLobby_NoChat)";
    case SceneState::BnetLobby_Chat:   return "战网大厅-有聊天 (BnetLobby_Chat)";
    case SceneState::GameList:         return "游戏列表 (GameList)";
    case SceneState::GameRoom:         return "游戏房间 (GameRoom)";
    case SceneState::GameCountdown:    return "游戏倒计时 (GameCountdown)";
    case SceneState::GameLoading:      return "游戏加载中 (GameLoading)";
    case SceneState::GameLoaded:       return "游戏加载完成 (GameLoaded)";
    case SceneState::GamePlaying:      return "游戏进行中 (GamePlaying)";
    case SceneState::GameFinished:     return "游戏结束 (GameFinished)";
    default:                           return QString("未知状态 (%1)").arg(static_cast<int>(state));
    }
}