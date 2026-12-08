#include "../managers/NetworkManager.h"
#include "../PerformanceProbe.h"
#include "../helpers/DebugHelper.h"
#include "../helpers/FileHelper.h"
#include "../helpers/KeyboardHelper.h"
#include "../helpers/ProcessHelper.h"
#include "../managers/ChatManager.h"
#include "../managers/ClientManager.h"
#include "../managers/GameManager.h"
#include "../managers/IpcManager.h"
#include "../managers/ReplayManager.h"
#include "../managers/SettingsManager.h"
#include "../managers/ThreadManager.h"
#include "../managers/TranslateManager.h"
#include "../shared/SharedMemory.h"
#include "../shared/DotaActiveItemAbbrev.h"
#include "../shared/DotaHeroAbbrev.h"
#include "../shared/DotaTavernAbbrev.h"
#include "../monitors/DataMonitor.h"
#include "../helpers/DotaHeroHelper.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QHostInfo>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QtConcurrentRun>
#include <QtEndian>
#include <cstddef>
#include <limits>
#include <vector>

NetworkManager &NetworkManager::instance() {
  static NetworkManager instance;
  return instance;
}

NetworkManager::NetworkManager(QObject *parent) : QObject(parent) {
  setObjectName("NetworkManager");
  ThreadManager::instance().registerInstance(this, "NetworkManager");
}

static QHostAddress normalizedProbeAddress(const QHostAddress &address) {
  bool isIpv4Address = false;
  const quint32 ipv4Address = address.toIPv4Address(&isIpv4Address);
  if (isIpv4Address) {
    return QHostAddress(ipv4Address);
  }
  return address;
}

NetworkManager::~NetworkManager() {
  stopListening();
  if (m_hSharedMemory) {
    UnmapViewOfFile(IpcManager::instance().m_pSharedData);
    CloseHandle(m_hSharedMemory);
  }
}

// ==================== 初始化函数 ====================

void NetworkManager::initializeServer() {
  const QString logFile = "server_init";

  DebugHelper::recordTreeLog(logFile, "┌─ 🚀 开始初始化服务器网络配置", 0);

  // 1. 定义优先级路径
  QStringList paths = {GlobalConfig::instance().getConfigFilePath(),
                       GlobalConfig::instance().getRegistryPath(),
                       GlobalConfig::instance().getAppDataConfigPath()};

  QString savedServerName;
  QString customIp;      // 用于在循环外存储读取到的 IP
  int customPort = 6116; // 用于在循环外存储读取到的端口
  bool found = false;

  // 2. 依次尝试读取
  for (int i = 0; i < paths.size(); ++i) {
    bool isReg = (i == 1);
    QSettings settings(paths[i],
                       isReg ? QSettings::NativeFormat : QSettings::IniFormat);
    if (!isReg)
      settings.setIniCodec("UTF-8");

    savedServerName = settings.value("Bot/name").toString();
    if (!savedServerName.isEmpty()) {
      found = true;

      if (savedServerName == "自定义" || savedServerName == "Custom" ||
          savedServerName == "Unknow" || savedServerName == "---") {
        customIp = settings.value("Bot/custom_ip").toString();
        customPort = settings.value("Bot/custom_port", 6116).toInt();
      }

      QString storageLabel = isReg
                                 ? "Windows 注册表"
                                 : (i == 0 ? "本地 INI 配置" : "AppData 备份");
      DebugHelper::recordTreeLog(logFile,
                                 QString("├─ 🔍 从 [%1] 成功读取配置: %2")
                                     .arg(storageLabel, savedServerName),
                                 1);
      break;
    }
  }

  // 3. 兜底与初始化
  if (!found) {
    savedServerName = "CN1";
    DebugHelper::recordTreeLog(
        logFile, "├─ ⚠ 未找到持久化配置，已回退至默认节点: CN1", 1);
  }

  // 4. 应用地址逻辑
  if (savedServerName == "自定义" || savedServerName == "Custom" ||
      savedServerName == "Unknow" || savedServerName == "---") {
    if (!customIp.isEmpty()) {
      m_serverAddress = QHostAddress(customIp);
      m_serverPort = static_cast<quint16>(customPort);
      QMetaObject::invokeMethod(
          &RoomManager::instance(), "setSelectedServer", Qt::QueuedConnection,
          Q_ARG(QString, tr("自定义")),
          Q_ARG(QString, QStringLiteral("Initialize Server Custom")));
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ 🔄 恢复自定义节点: %1:%2").arg(customIp).arg(customPort),
          1);
    } else {
      savedServerName = "CN1";
      DebugHelper::recordTreeLog(
          logFile, "├─ ⚠ 自定义 IP 为空，已回退至默认节点: CN1", 1);
    }
  }

  if (savedServerName != "自定义" && savedServerName != "Custom" &&
      savedServerName != "Unknow" && savedServerName != "---") {
    GlobalConfig::ServerName serverName =
        GlobalConfig::instance().stringToServerName(savedServerName);
    m_serverAddress =
        QHostAddress(GlobalConfig::instance().serverAddresses(serverName));
    m_serverPort = GlobalConfig::instance().serverPort();
    QMetaObject::invokeMethod(
        &RoomManager::instance(), "setSelectedServer", Qt::QueuedConnection,
        Q_ARG(QString, savedServerName),
        Q_ARG(QString, QStringLiteral("Initialize Server Defined")));
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 📌 解析节点目标: %1 (%2:%3)")
            .arg(savedServerName, m_serverAddress.toString())
            .arg(m_serverPort),
        1);
  }

  if (!m_tcpSocket) {
    m_tcpSocket = new QTcpSocket(this);
    m_tcpSocket->setProxy(QNetworkProxy::NoProxy);
    DebugHelper::recordTreeLog(logFile, "├─ 🔌 创建 TCP Socket 并禁用系统代理",
                               1);
  }

  DebugHelper::recordTreeLog(logFile,
                             QString("└─ ✅ 服务器初始化完成: %1:%2")
                                 .arg(m_serverAddress.toString())
                                 .arg(m_serverPort),
                             0, true);

  // 5. 触发后续探测
  NetworkDetector::instance().detectNetworkEnvironment(true);
  QTimer::singleShot(
      200, this, [this]() { NetworkDetector::instance().testNATBehavior(); });
}

void NetworkManager::initializeTimers() {
  m_udpHeartbeatTimer = new QTimer(this);
  m_udpHeartbeatTimer->setSingleShot(false);
  m_udpHeartbeatTimer->setInterval(5000); // 5秒
  m_tcpHeartbeatTimer = new QTimer(this);
  m_tcpHeartbeatTimer->setSingleShot(false);
  m_tcpHeartbeatTimer->setInterval(15000); // 15秒
  m_tcpReconnectTimer = new QTimer(this);
  m_tcpReconnectTimer->setSingleShot(true);
  m_registrationTimer = new QTimer(this);
  m_registrationTimer->setSingleShot(true);
  m_networkCheckTimer = new QTimer(this);
  m_networkCheckTimer->setInterval(60000); // 60秒
  m_globalConstStringDumpTimer = new QTimer(this);
  m_globalConstStringDumpTimer->setInterval(60000);
  m_globalConstStringDumpTimer->start();
}

void NetworkManager::setupServer(GlobalConfig::ServerName serverName) {
  // 1. 跨线程同步返回值处理
  if (QThread::currentThread() != this->thread()) {
    QMetaObject::invokeMethod(this, "setupServer", Qt::QueuedConnection,
                              Q_ARG(GlobalConfig::ServerName, serverName));
    return;
  }

  const QString logFile = "server_change";

  if (serverName == GlobalConfig::UNKNOWN) {
    DebugHelper::recordTreeLog(
        logFile, "🔍 节点参数为 UNKNOWN，准备从配置文件解析目标...", 0);

    // 尝试从三端读取保存的 name 标签
    QString savedName;
    QStringList paths = {GlobalConfig::instance().getConfigFilePath(),
                         GlobalConfig::instance().getRegistryPath(),
                         GlobalConfig::instance().getAppDataConfigPath()};

    for (const QString &path : paths) {
      const bool isReg = path.contains("HKEY_");
      QSettings s(path, isReg ? QSettings::NativeFormat : QSettings::IniFormat);
      if (!isReg)
        s.setIniCodec("UTF-8");
      savedName = s.value("Bot/name").toString();
      if (!savedName.isEmpty())
        break;
    }

    // --- 分支判断 ---
    if (savedName == "自定义" || savedName == "Custom" ||
        savedName == "Unknow" || savedName == "---") {
      // A. 如果记录的是自定义模式，交由 handleCustomServer 处理
      DebugHelper::recordTreeLog(
          logFile, "├─ 📍 配置记录为 [自定义模式]，跳转 handleCustomServer", 1);
      handleCustomServer();
      return;
    } else if (!savedName.isEmpty()) {
      // B. 如果记录的是预设名称（如 CN1），将其转回枚举继续执行
      serverName = GlobalConfig::instance().stringToServerName(savedName);
      DebugHelper::recordTreeLog(
          logFile, QString("├─ 📍 配置记录为预设 [%1]").arg(savedName), 1);
    } else {
      // C. 两者都没有设置：默认回退到 CN1
      serverName = GlobalConfig::CN1;
      DebugHelper::recordTreeLog(logFile,
                                 "└─ ⚠ 无配置记录，回退至默认节点: CN1", 1);
    }
  }

  // 2. 获取预设目标信息
  QString nameStr = GlobalConfig::instance().serverNameToString(serverName);
  QHostAddress newAddress =
      QHostAddress(GlobalConfig::instance().serverAddresses(serverName));
  quint16 newPort = GlobalConfig::instance().serverPort();

  DebugHelper::recordTreeLog(
      logFile, QString("┌─ 🌐 启动预设服务器切换流程: [%1]").arg(nameStr), 0);

  // 3. 检查是否已经连接到相同的目标
  if (m_tcpSocket) {
    bool isSameTarget = (m_tcpSocket->peerAddress() == newAddress &&
                         m_tcpSocket->peerPort() == newPort);
    bool isConnected =
        (m_tcpSocket->state() == QAbstractSocket::ConnectedState ||
         m_tcpSocket->state() == QAbstractSocket::ConnectingState);

    if (isConnected && isSameTarget) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("│  ℹ 当前已连接或正在连接至 %1:%2，且目标未变，跳过重连")
              .arg(newAddress.toString())
              .arg(newPort),
          1);

      // 如果已经物理连接但业务未注册，补发注册
      if (m_tcpSocket->state() == QAbstractSocket::ConnectedState &&
          m_registrationState == Unregistered) {
        registerToServer();
      }
      DebugHelper::recordTreeLog(logFile, "└─ ✅ 节点保持不变", 0, true);
      return;
    }
  }

  // 4. 更新内部变量
  m_serverAddress = newAddress;
  m_serverPort = newPort;
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 📍 物理目标更新: %1:%2")
                                 .arg(m_serverAddress.toString())
                                 .arg(m_serverPort),
                             1);

  // 5. 持久化同步
  auto syncServerSetting = [&](const QString &path, bool isReg) {
    QString storageLabel =
        isReg ? "Windows 注册表"
              : (path.contains("Roaming") ? "AppData 备份" : "本地 INI 配置");
    QSettings s(path, isReg ? QSettings::NativeFormat : QSettings::IniFormat);
    if (!isReg)
      s.setIniCodec("UTF-8");
    s.setValue("Bot/name", nameStr);
    s.remove("Bot/custom_ip");
    s.remove("Bot/custom_port");
    s.sync();
    DebugHelper::recordTreeLog(
        logFile, QString("│  ├─ 💾 持久化同步: [%1]").arg(storageLabel), 2);
  };

  syncServerSetting(GlobalConfig::instance().getConfigFilePath(), false);
  syncServerSetting(GlobalConfig::instance().getRegistryPath(), true);
  syncServerSetting(GlobalConfig::instance().getAppDataConfigPath(), false);

  // 6. 执行物理切换
  DebugHelper::recordTreeLog(logFile, "├─ 🔌 强制回收当前链路 (Abort)...", 1);
  if (m_tcpSocket) {
    m_tcpSocket->abort();
  }

  DebugHelper::recordTreeLog(logFile, "├─ 🔄 发起新 TCP 握手阶段...", 1);
  connectToTcpServer();
  DebugHelper::recordTreeLog(logFile, "└─ ✅ 切换指令下发完毕", 0, true);
  emit botChanged(serverName);
}

void NetworkManager::switchServerForRoom(const QString &serverName,
                                         const QString &fallbackIp,
                                         int fallbackControlPort) {
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "switchServerForRoom", Qt::QueuedConnection,
                              Q_ARG(QString, serverName),
                              Q_ARG(QString, fallbackIp),
                              Q_ARG(int, fallbackControlPort));
    return;
  }

  const QString label = serverName.trimmed();
  if (m_roomServerSwitchPending) {
    // emit roomServerSwitchCompleted(false, label,
    // tr("另一个服务器切换仍在进行"));
    DebugHelper::recordTreeLog(
        "server_change",
        QString("⏳ [房间自动切服] 正有请求等待注册，忽略重复请求: "
                "[%1]，当前目标: [%2]")
            .arg(label, m_roomServerSwitchTarget),
        0, true);
    return;
  }

  GlobalConfig::ServerName presetServer =
      label.isEmpty() || label == QStringLiteral("—")
          ? GlobalConfig::UNKNOWN
          : GlobalConfig::instance().stringToServerName(label);
  if (presetServer != GlobalConfig::UNKNOWN) {
    const QHostAddress targetAddress(
        GlobalConfig::instance().serverAddresses(presetServer));
    const quint16 targetPort = GlobalConfig::instance().serverPort();
    m_roomServerSwitchTarget =
        GlobalConfig::instance().serverNameToString(presetServer);

    if (m_serverAddress == targetAddress && m_serverPort == targetPort &&
        m_tcpSocket &&
        m_tcpSocket->state() == QAbstractSocket::ConnectedState &&
        m_registrationState == Registered) {
      emit botChanged(presetServer);
      emit roomServerSwitchCompleted(true, m_roomServerSwitchTarget, QString());
      return;
    }

    m_roomServerSwitchPending = true;
    if (m_serverAddress == targetAddress && m_serverPort == targetPort &&
        m_tcpSocket &&
        m_tcpSocket->state() == QAbstractSocket::ConnectedState) {
      if (m_registrationState != Registering) {
        m_registrationState = Unregistered;
        m_sessionId = 0;
        registerToServer();
      }
    } else {
      m_registrationState = Unregistered;
      m_sessionId = 0;
      setupServer(presetServer);
    }
    return;
  }

  static const QRegularExpression customLabel(
      QStringLiteral("^(?:自定义|Custom)\\s*(?:[（(]\\s*([^）)]+)\\s*[）)])?$"),
      QRegularExpression::CaseInsensitiveOption);
  const QRegularExpressionMatch customMatch = customLabel.match(label);
  if (!label.isEmpty() && label != QStringLiteral("—") &&
      !customMatch.hasMatch()) {
    emit roomServerSwitchCompleted(false, label,
                                   tr("无法识别房间服务器：%1").arg(label));
    return;
  }

  QString endpoint =
      customMatch.hasMatch() ? customMatch.captured(1).trimmed() : QString();
  if (endpoint.isEmpty()) {
    QHostAddress fallbackAddress;
    if (!fallbackAddress.setAddress(fallbackIp.trimmed()) ||
        fallbackControlPort < 1 || fallbackControlPort > 65535) {
      emit roomServerSwitchCompleted(
          false, label, tr("房间未提供有效的服务器名称或 IP/端口"));
      return;
    }
    endpoint = QString("%1:%2")
                   .arg(fallbackAddress.toString())
                   .arg(fallbackControlPort);
  }

  {
    static const QRegularExpression endpointPattern(
        QStringLiteral("^([0-9.]+)(?::([0-9]{1,5}))?$"));
    const QRegularExpressionMatch endpointMatch =
        endpointPattern.match(endpoint);
    QHostAddress parsedAddress;
    bool portOk = false;
    const int parsedPort =
        endpointMatch.hasMatch() && !endpointMatch.captured(2).isEmpty()
            ? endpointMatch.captured(2).toInt(&portOk)
            : GlobalConfig::instance().serverPort();
    if (endpointMatch.hasMatch() && endpointMatch.captured(2).isEmpty()) {
      portOk = true;
    }
    if (!endpointMatch.hasMatch() ||
        !parsedAddress.setAddress(endpointMatch.captured(1)) || !portOk ||
        parsedPort < 1 || parsedPort > 65535) {
      emit roomServerSwitchCompleted(
          false, label, tr("房间自定义服务器地址无效：%1").arg(endpoint));
      return;
    }

    const quint16 targetPort = static_cast<quint16>(parsedPort);
    if (m_serverAddress == parsedAddress && m_serverPort == targetPort &&
        m_tcpSocket &&
        m_tcpSocket->state() == QAbstractSocket::ConnectedState &&
        m_registrationState == Registered) {
      m_roomServerSwitchTarget = QString("Custom (%1:%2)")
                                     .arg(parsedAddress.toString())
                                     .arg(targetPort);
      emit botChanged(GlobalConfig::UNKNOWN);
      emit roomServerSwitchCompleted(true, m_roomServerSwitchTarget, QString());
      return;
    }

    QSettings settings(GlobalConfig::instance().getConfigFilePath(),
                       QSettings::IniFormat);
    settings.setIniCodec("UTF-8");
    settings.setValue("Bot/name", "Custom");
    settings.setValue("Bot/custom_ip", parsedAddress.toString());
    settings.setValue("Bot/custom_port", parsedPort);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
      emit roomServerSwitchCompleted(false, label,
                                     tr("无法保存自定义服务器配置"));
      return;
    }
  }

  m_roomServerSwitchTarget = QString("Custom (%1)").arg(endpoint);
  m_roomServerSwitchPending = true;
  m_registrationState = Unregistered;
  m_sessionId = 0;
  handleCustomServer();

  if (m_tcpSocket && m_tcpSocket->state() == QAbstractSocket::ConnectedState &&
      m_registrationState == Registered &&
      m_tcpSocket->peerAddress() == m_serverAddress &&
      m_tcpSocket->peerPort() == m_serverPort) {
    m_roomServerSwitchPending = false;
    emit botChanged(GlobalConfig::UNKNOWN);
    emit roomServerSwitchCompleted(true, m_roomServerSwitchTarget, QString());
  }
}

void NetworkManager::setupConnections() {
  const QString logFile = "network_connections";

  DebugHelper::recordTreeLog(
      logFile, "┌─ 🔗 启动系统信号链路组装 (Signal-Slot Connections)", 0);

  bool allSuccess = true;

  // ==================== 1. DataMonitor (监测模块) ====================
  bool c0 = connect(
      &NetworkManager::instance(), &NetworkManager::requestMonitorCheckType,
      &DataMonitor::instance(), &DataMonitor::onRequestMonitorCheckType);

  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 📡 [监测模块] MonitorCheck(%1)").arg(c0 ? "✅" : "❌"), 1);

  // ==================== 2. NetworkDetector & IPC (探测与跨进程模块)
  // ====================
  bool c1 = connect(&NetworkDetector::instance(),
                    &NetworkDetector::publicAddressDetected, this,
                    &NetworkManager::handlePublicAddressDetected);
  bool c2 =
      connect(&NetworkDetector::instance(), &NetworkDetector::natTestCompleted,
              this, &NetworkManager::handleNATTestCompleted);
  bool c3 =
      connect(&NetworkDetector::instance(), &NetworkDetector::stunRequestReady,
              this, &NetworkManager::handleSTUNRequestReady);
  bool c4 = connect(&IpcManager::instance(), &IpcManager::ipcMessageReceived,
                    this, &NetworkManager::onIpcMessageReceived);

  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 📡 [探测模块] PublicAddr(%1) | "
                                     "NatTest(%2) | StunReq(%3) | Ipc(%4)")
                                 .arg(c1 ? "✅" : "❌", c2 ? "✅" : "❌",
                                      c3 ? "✅" : "❌", c4 ? "✅" : "❌"),
                             1);

  // ==================== 3. TranslateManager (翻译模块) ====================
  bool c5 = connect(&TranslateManager::instance(),
                    &TranslateManager::translationTaskFinished, this,
                    &NetworkManager::onTranslationFinished);

  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🌐 [翻译模块] TranslateTask(%1)").arg(c5 ? "✅" : "❌"), 1);

  // ==================== 4. Servers Change (服务器切换) ====================
  bool c6 = connect(&RoomManager::instance(), &RoomManager::isInRoomChanged,
                    this, &NetworkManager::onRoomStateChangedForPendingSwitch,
                    Qt::QueuedConnection);
  bool c7 = connect(&RoomManager::instance(), &RoomManager::isInGameChanged,
                    this, &NetworkManager::onRoomStateChangedForPendingSwitch,
                    Qt::QueuedConnection);
  bool c8 =
      connect(&RoomManager::instance(), &RoomManager::clearGameState, this,
              &NetworkManager::clearGameState, Qt::QueuedConnection);

  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🌐 [服务切换] Server Change In Room(%1) | Server Change In "
              "Game(%2) | Game State Change(%3)")
          .arg(c6 ? "✅" : "❌", c7 ? "✅" : "❌", c8 ? "✅" : "❌"),
      1);

  // ==================== 4. Timers (定时任务) ====================
  bool t1 = connect(m_tcpHeartbeatTimer, &QTimer::timeout, this,
                    &NetworkManager::onTcpHeartbeatTimeout);
  bool t2 = connect(m_udpHeartbeatTimer, &QTimer::timeout, this,
                    &NetworkManager::onUdpHeartbeatTimeout);
  bool t3 = connect(m_registrationTimer, &QTimer::timeout, this,
                    &NetworkManager::onRegistrationTimeout);
  bool t4 = connect(m_networkCheckTimer, &QTimer::timeout, this,
                    &NetworkManager::onNetworkCheckTimeout);
  bool t5 = connect(m_globalConstStringDumpTimer, &QTimer::timeout, this,
                    &NetworkManager::onGlobalConstStringDumpTimeout);
  bool t6 = connect(m_tcpReconnectTimer, &QTimer::timeout, this,
                    &NetworkManager::connectToTcpServer);

  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ ⏰ [定时任务] TCP心跳(%1) | UDP心跳(%2) | 注册超时(%3) | "
              "网络检测(%4) | 全局字符串(%5) | TCP重连(%6)")
          .arg(t1 ? "✅" : "❌", t2 ? "✅" : "❌", t3 ? "✅" : "❌",
               t4 ? "✅" : "❌", t5 ? "✅" : "❌", t6 ? "✅" : "❌"),
      1);

  // ==================== 5. TCP Socket (传输层) ====================
  bool s1 = connect(m_tcpSocket, &QTcpSocket::connected, this,
                    &NetworkManager::onTcpConnected);
  bool s2 = connect(m_tcpSocket, &QTcpSocket::disconnected, this,
                    &NetworkManager::onTcpDisconnected);
  bool s3 = connect(m_tcpSocket, &QTcpSocket::readyRead, this,
                    &NetworkManager::onTcpReadyRead);
  bool s4 = connect(m_tcpSocket, &QTcpSocket::stateChanged, this,
                    &NetworkManager::onTcpStateChanged);
  bool s5 = connect(m_tcpSocket, &QAbstractSocket::errorOccurred, this,
                    &NetworkManager::onTcpError);

  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🔌 [TCP 链路] Connect(%1) | Disconnect(%2) | ReadyRead(%3) | "
              "StateChanged(%4) | Error(%5)")
          .arg(s1 ? "✅" : "❌", s2 ? "✅" : "❌", s3 ? "✅" : "❌",
               s4 ? "✅" : "❌", s5 ? "✅" : "❌"),
      1);

  // ==================== 6. Internal Logic (内部逻辑与监控)
  // ====================
  bool i1 = connect(this, &NetworkManager::unregisteredStateDetected, this,
                    &NetworkManager::onUnregisteredStateDetected);
  bool i2 = connect(this, &NetworkManager::udpConnectionStatusChanged, this,
                    &NetworkManager::onUdpConnectionStatusChanged);

  bool i3 = false;
  if (m_udpHeartbeatTimer) {
    i3 = connect(m_udpHeartbeatTimer, &QObject::destroyed, this, [logFile]() {
      DebugHelper::recordTreeLog(
          logFile, "💀 [严重告警] m_udpHeartbeatTimer 对象被意外销毁！", 0);
    });
  }

  DebugHelper::recordTreeLog(
      logFile,
      QString(
          "├─ 🔄 [内部状态] 注册拦截(%1) | UDP状态同步(%2) | 资源销毁监控(%3)")
          .arg(i1 ? "✅" : "❌", i2 ? "✅" : "❌", i3 ? "✅" : "❌"),
      1);

  // ==================== 7. 汇总检测结果 ====================
  allSuccess = c0 && c1 && c2 && c3 && c4 && c5 && t1 && t2 && t3 && t4 && t5 &&
               t6 && s1 && s2 && s3 && s4 && s5 && i1 && i2 && i3;

  if (allSuccess) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ✅ 所有核心信号槽链路组装完毕 (全链路畅通)", 0, true);
  } else {
    DebugHelper::recordTreeLog(
        logFile, "└─ ⚠️ 部分信号槽链路组装失败，请核对上述模块状态！", 0, true);
  }
}

// ==================== Socket管理 ====================

bool NetworkManager::createAndBindGameSocket() {
  // 如果已经处于绑定状态，直接跳过，避免日志冗余刷屏
  if (m_gameSocket && m_gameSocket->state() == QAbstractSocket::BoundState) {
    return true;
  }

  const QString logFile = "network_socket";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 🎮 开始创建并绑定 GameSocket (游戏本地代理通道)", 0);

  cleanupExistingGameSocket();
  DebugHelper::recordTreeLog(logFile, "├─ 🧹 已执行旧 GameSocket 资源回收", 1);

  m_gameSocket = new QUdpSocket(this);
  setupGameSocketConnections();
  configureGameSocketOptions();
  DebugHelper::recordTreeLog(logFile, "├─ ⚙️ 完成信号槽关联与 Socket 选项配置",
                             1);

  // 尝试绑定本地端口
  if (m_gameSocket->bind(QHostAddress::LocalHost, 0,
                         QUdpSocket::ShareAddress |
                             QUdpSocket::ReuseAddressHint)) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ✅ 游戏代理 Socket 成功监听在端口: %1")
            .arg(m_gameSocket->localPort()),
        0, true);
    return true;
  }

  DebugHelper::recordTreeLog(logFile,
                             QString("└─ ❌ 游戏代理 Socket 监听失败: %1")
                                 .arg(m_gameSocket->errorString()),
                             0, true);
  cleanupExistingGameSocket();
  return false;
}

bool NetworkManager::createAndBindPublicSocket() {
  QMutexLocker locker(&m_socketMutex);

  // 如果 Socket 存在且有效，直接跳过
  if (m_publicSocket && m_publicSocket->isValid()) {
    return true;
  }

  const QString logFile = "network_socket";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 🌐 开始创建并绑定 PublicSocket (公网通信通道)", 0);

  cleanupExistingPublicSocket();
  DebugHelper::recordTreeLog(logFile, "├─ 🧹 已执行旧 PublicSocket 资源回收",
                             1);

  m_publicSocket = new QUdpSocket(this);
  setupPublicSocketConnections();
  configurePublicSocketOptions();
  DebugHelper::recordTreeLog(logFile, "├─ ⚙️ 完成信号槽关联与 Socket 选项配置",
                             1);

  // 尝试绑定公网监听端口
  if (m_publicSocket->bind(QHostAddress::AnyIPv4, 0,
                           QUdpSocket::ShareAddress |
                               QUdpSocket::ReuseAddressHint)) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ✅ PublicSocket 创建并成功绑定到端口: %1")
            .arg(m_publicSocket->localPort()),
        0, true);
    return true;
  }

  DebugHelper::recordTreeLog(logFile,
                             QString("└─ ❌ PublicSocket 绑定失败: %1")
                                 .arg(m_publicSocket->errorString()),
                             0, true);
  cleanupExistingPublicSocket();
  return false;
}

bool NetworkManager::isGameSocketValid() const {
  return m_gameSocket && m_gameSocket->isValid() &&
         m_gameSocket->state() == QAbstractSocket::BoundState;
}

bool NetworkManager::isPublicSocketValid() const {
  return m_publicSocket && m_publicSocket->isValid() &&
         m_publicSocket->state() == QAbstractSocket::BoundState;
}

void NetworkManager::cleanupExistingGameSocket() {
  if (m_gameSocket) {
    m_gameSocket->close();
    m_gameSocket->deleteLater();
    m_gameSocket = nullptr;
  }
}

void NetworkManager::cleanupExistingPublicSocket() {
  if (m_publicSocket) {
    m_publicSocket->close();
    m_publicSocket->deleteLater();
    m_publicSocket = nullptr;
  }
}

void NetworkManager::setupGameSocketConnections() {
  if (!m_gameSocket)
    return;
  connect(m_gameSocket, &QUdpSocket::readyRead, this,
          &NetworkManager::onGameSocketReadyRead);
  connect(m_gameSocket, &QAbstractSocket::errorOccurred, this,
          &NetworkManager::onSocketError);
}

void NetworkManager::setupPublicSocketConnections() {
  if (!m_publicSocket)
    return;
  connect(m_publicSocket, &QUdpSocket::readyRead, this,
          &NetworkManager::onPublicSocketReadyRead);
  connect(m_publicSocket, &QAbstractSocket::errorOccurred, this,
          &NetworkManager::onSocketError);
}

void NetworkManager::configureGameSocketOptions() {
  if (!m_gameSocket)
    return;
  m_gameSocket->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption,
                                1024 * 1024);
  m_gameSocket->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption,
                                1024 * 1024);
  m_gameSocket->setSocketOption(QAbstractSocket::MulticastTtlOption, 1);
}

void NetworkManager::configurePublicSocketOptions() {
  if (!m_publicSocket)
    return;
  m_publicSocket->setSocketOption(
      QAbstractSocket::ReceiveBufferSizeSocketOption, 1024 * 1024);
  m_publicSocket->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption,
                                  1024 * 1024);
  m_publicSocket->setSocketOption(QAbstractSocket::MulticastTtlOption, 1);
}

bool NetworkManager::ensureGameSocketCreated() {
  return isGameSocketValid() ? true : createAndBindGameSocket();
}

bool NetworkManager::ensurePublicSocketCreated() {
  return isPublicSocketValid() ? true : createAndBindPublicSocket();
}

// ==================== 核心网络功能 ====================

void NetworkManager::changeServerAddress(const QString &newIp,
                                         quint16 newPort) {
  // 线程安全重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "changeServerAddress", Qt::QueuedConnection,
                              Q_ARG(QString, newIp), Q_ARG(quint16, newPort));
    return;
  }

  const QString logFile = "server_change";
  DebugHelper::recordTreeLog(
      logFile, QString("🔄 收到地址修改请求: %1:%2").arg(newIp).arg(newPort),
      0);

  if (!m_tcpSocket)
    return;

  m_remoteHostClosedRetryCount.store(0, std::memory_order_relaxed);
  m_isConnectionReportedBroken.store(false, std::memory_order_relaxed);

  // 1. 停止当前的所有心跳，防止干扰
  m_tcpHeartbeatTimer->stop();

  // 2. 强行中断旧连接
  // abort() 比 disconnectFromHost() 更适合立即切换场景，因为它不等待缓冲区刷新
  m_tcpSocket->abort();
  DebugHelper::recordTreeLog(logFile, "│   ├─ 🔌 旧链路已强制释放 (Abort)", 1);

  // 3. 更新内部存储的地址和端口
  m_serverAddress = QHostAddress(newIp);
  m_serverPort = newPort;

  // 4. 发起新连接
  DebugHelper::recordTreeLog(logFile, "│   └─ 📡 正在向新地址发起握手...", 1,
                             true);

  // 直接调用你写好的连接函数
  connectToTcpServer();
}

void NetworkManager::connectToTcpServer() {
  // 线程安全重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "connectToTcpServer", Qt::QueuedConnection);
    return;
  }

  const QString logFile = "server_change";

  // 1. Socket 实例存在性检查
  if (!m_tcpSocket) {
    DebugHelper::recordTreeLog(logFile, "└─ ❌ 连接中止: TCP Socket 实例不存在",
                               0, true);
    return;
  }

  // 2. 状态检查
  if (m_tcpSocket->state() == QAbstractSocket::ConnectedState ||
      m_tcpSocket->state() == QAbstractSocket::ConnectingState) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ℹ 连接跳过: 检测到当前链路已处于 Connected 状态", 0, true);
    return;
  }

  // 3. 记录建连动作并输出目标端点
  DebugHelper::recordTreeLog(
      logFile, "├─ 📡 物理层动作: 启动异步连接程序 (connectToHost)", 1);
  DebugHelper::recordTreeLog(logFile,
                             QString("│  └─ 🎯 目标端点: %1:%2")
                                 .arg(m_serverAddress.toString())
                                 .arg(m_serverPort),
                             2);

  // 4. 发起物理握手
  m_tcpSocket->connectToHost(m_serverAddress, m_serverPort);
}

bool NetworkManager::initNetworkManager() {
  // 如果已经处于监听运行状态，直接跳过
  if (m_isListening.loadRelaxed()) {
    return true;
  }

  const QString logFile = "network_init";

  DebugHelper::recordTreeLog(
      logFile, "┌─ 🚀 启动网络管理器全局初始化流程 (initNetworkManager)", 0);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🧵 当前宿主执行线程: %1")
          .arg(QString::asprintf("%p", QThread::currentThread())),
      1);

  // 1. 初始化基础配置、定时器与信号链路
  DebugHelper::recordTreeLog(
      logFile, "├─ ⚙️ 正在推进子系统初始化 (Server / Timers / Connections)...",
      1);
  initializeServer();
  initializeTimers();
  setupConnections();

  // 2. 检查并绑定 Socket 通道
  if (!ensureGameSocketCreated() || !ensurePublicSocketCreated()) {
    DebugHelper::recordTreeLog(logFile,
                               "└─ ❌ 网络 Socket 资源初始化失败 (GameSocket "
                               "或 PublicSocket 校验未通过)",
                               0, true);
    emit networkError("Socket 创建失败");
    return false;
  }
  DebugHelper::recordTreeLog(logFile, "├─ 🔌 双向 UDP Socket 链路已就绪", 1);

  // 3. 启动定时轮询并切换原子状态
  startNetworkTimers();
  m_isListening.storeRelaxed(true);
  m_heartbeatRunning.storeRelaxed(true);

  DebugHelper::recordTreeLog(
      logFile, "└─ ✅ 网络管理器初始化全流程完毕，正式进入监听与心跳状态", 0,
      true);
  return true;
}

bool NetworkManager::sendIpcBufferMessage(IpcMessageType type,
                                          const QString &data) {
  const QString &logFile = "send_ipc_buffer_1";
  IpcManager &ipc = IpcManager::instance();

  // 1. 检查共享内存指针（限流记录，防止未就绪时刷屏）
  if (!ipc.m_pSharedData) {
    static qint64 lastIpcWarn = 0;
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - lastIpcWarn > 2000) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("❌ [IPC 严重错误] 共享内存尚未初始化 | 业务: %1")
              .arg(ipcMessageTypeToString(type)),
          1, true);
      lastIpcWarn = now;
    }
    return false;
  }

  auto *sharedData = ipc.m_pSharedData;

  // 2. 准备数据并校验长度
  QByteArray dataBytes = data.toUtf8();
  if (dataBytes.size() >= MAX_IPC_PACKET_SIZE) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ IPC 失败: 指令过长 (%1 bytes, 上限: %2) | 类型: %3")
            .arg(dataBytes.size())
            .arg(MAX_IPC_PACKET_SIZE)
            .arg(ipcMessageTypeToString(type)),
        1, true);
    return false;
  }

  // 3. 三通道路由分流逻辑 (STRING / FAST / SLOW)
  bool isString = isStringMessage(type);
  bool isFast = isFastMessage(type);

  QString channelName = "SLOW";
  volatile LONG *pWriteIdx = nullptr;
  volatile LONG *pReadIdx = nullptr;
  MessageSlot *pBuffer = nullptr;

  if (isString) {
    channelName = "STRING";
    pWriteIdx = &sharedData->string_write_index_l2d;
    pReadIdx = &sharedData->string_read_index_l2d;
    pBuffer = sharedData->string_buffer_l2d;
  } else if (isFast) {
    channelName = "FAST";
    pWriteIdx = &sharedData->fast_write_index_l2d;
    pReadIdx = &sharedData->fast_read_index_l2d;
    pBuffer = sharedData->fast_buffer_l2d;
  } else {
    channelName = "SLOW";
    pWriteIdx = &sharedData->slow_write_index_l2d;
    pReadIdx = &sharedData->slow_read_index_l2d;
    pBuffer = sharedData->slow_buffer_l2d;
  }

  // 4. 负载监控与满位检查
  LONG r = *pReadIdx;
  LONG w = *pWriteIdx;

  int currentUsage = (w >= r) ? (w - r) : (MAX_IPC_PACKET_SIZE - r + w);
  int usagePercent = (currentUsage * 100) / MAX_IPC_PACKET_SIZE;

  if (usagePercent >= 80) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("⚠ [IPC %1 Load] 负载过高! %2/%3 (%4%) | 类型: %5")
            .arg(channelName)
            .arg(currentUsage)
            .arg(MAX_IPC_PACKET_SIZE)
            .arg(usagePercent)
            .arg(ipcMessageTypeToString(type)),
        1);
  }

  LONG next_write = (w + 1) % MAX_IPC_PACKET_SIZE;
  if (next_write == r) {
    // 2026-11-24：没有游戏 / hook 不在读时缓冲区会被状态消息写满，之后的 CMD_ENTER_ROOM
    // 被丢弃 → 建房被自己 /unhost 回滚。改为丢掉最旧的一条，保证新消息（尤其是进房指令）能写进去。
    // 用 CAS 推进读指针：消费者若同时读完这一条，CAS 失败也无妨（它已经推进了）；
    // 我们写的是 w 槽，和消费者正在读的 r 槽不是同一个。
    InterlockedCompareExchange(pReadIdx, (r + 1) % MAX_IPC_PACKET_SIZE, r);
    static qint64 lastDropLog = 0;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (nowMs - lastDropLog > 5000) {
      lastDropLog = nowMs;
      DebugHelper::recordTreeLog(
          logFile,
          QString("🔥 [IPC %1 Overload] 缓冲区满（DLL 未读取）：丢弃最旧消息后写入 | 类型: %2")
              .arg(channelName, ipcMessageTypeToString(type)),
          1, true);
    }
    if (*pReadIdx == r) return false;   // 理论上不会：CAS 失败说明消费者已推进
  }

  // 5. 执行写入
  MessageSlot &slot = pBuffer[w];
  slot.type = type;
  slot.size = dataBytes.size();
  slot.isFast = isFast;
  slot.socket = 0;

  if (!dataBytes.isEmpty()) {
    memcpy(slot.payload.data, dataBytes.constData(), dataBytes.size());
  }
  // 确保以 Null 结尾
  if (slot.size < MAX_IPC_PACKET_SIZE) {
    slot.payload.data[slot.size] = '\0';
  }

  // 6. 原子提交索引
  InterlockedExchange(pWriteIdx, next_write);

  // 7. 触发内核对象信号，通知 DLL
  if (ipc.m_hIpcEvent) {
    SetEvent(ipc.m_hIpcEvent);
  }

  DebugHelper::recordTreeLog(
      logFile,
      QString("✅ IPC [%1] 转发成功 | 类型: %2")
          .arg(channelName, ipcMessageTypeToString(type)),
      1, true);
  return true;
}

bool NetworkManager::sendIpcBufferMessage(IpcMessageType type,
                                          const void *pData, size_t dataSize) {
  const QString &logFile = "send_ipc_buffer_2";

  QMutexLocker locker(&m_ipcSendMutex);
  IpcManager &ipc = IpcManager::instance();

  // 1. 检查共享内存指针（限流记录）
  if (!ipc.m_pSharedData) {
    static qint64 lastIpcWarn = 0;
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - lastIpcWarn > 2000) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("❌ [IPC 严重错误] 共享内存尚未初始化 | 业务: %1")
              .arg(ipcMessageTypeToString(type)),
          1, true);
      lastIpcWarn = now;
    }
    return false;
  }

  // 2. 检查输入数据指针
  if (!pData && dataSize > 0) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ IPC 失败: 数据指针 pData 为空 | 类型: %1")
            .arg(ipcMessageTypeToString(type)),
        1, true);
    return false;
  }

  auto *sharedData = ipc.m_pSharedData;

  // 3. 长度检查
  if (dataSize > MAX_IPC_PACKET_SIZE) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ IPC 失败: 载荷过长 (%1 bytes, 上限: %2) | 类型: %3")
            .arg(dataSize)
            .arg(MAX_IPC_PACKET_SIZE)
            .arg(ipcMessageTypeToString(type)),
        1, true);
    return false;
  }

  // 4. 三通道路由分流逻辑 (STRING / FAST / SLOW)
  bool isString = isStringMessage(type);
  bool isFast = isFastMessage(type);

  QString channelName = "SLOW";
  volatile LONG *pWriteIdx = nullptr;
  volatile LONG *pReadIdx = nullptr;
  MessageSlot *pBuffer = nullptr;

  if (isString) {
    channelName = "STRING";
    pWriteIdx = &sharedData->string_write_index_l2d;
    pReadIdx = &sharedData->string_read_index_l2d;
    pBuffer = sharedData->string_buffer_l2d;
  } else if (isFast) {
    channelName = "FAST";
    pWriteIdx = &sharedData->fast_write_index_l2d;
    pReadIdx = &sharedData->fast_read_index_l2d;
    pBuffer = sharedData->fast_buffer_l2d;
  } else {
    channelName = "SLOW";
    pWriteIdx = &sharedData->slow_write_index_l2d;
    pReadIdx = &sharedData->slow_read_index_l2d;
    pBuffer = sharedData->slow_buffer_l2d;
  }

  // 5. 负载监控逻辑
  LONG r = *pReadIdx;
  LONG w = *pWriteIdx;

  int currentUsage = (w >= r) ? (w - r) : (MAX_IPC_PACKET_SIZE - r + w);
  int usagePercent = (currentUsage * 100) / MAX_IPC_PACKET_SIZE;

  if (usagePercent >= 80) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("⚠ [IPC %1 Load] 负载过高! %2/%3 (%4%) | 类型: %5")
            .arg(channelName)
            .arg(currentUsage)
            .arg(MAX_IPC_PACKET_SIZE)
            .arg(usagePercent)
            .arg(ipcMessageTypeToString(type)),
        1);
  }

  // 6. 写入位置计算与满位检查
  LONG next_write = (w + 1) % MAX_IPC_PACKET_SIZE;
  if (next_write == r) {
    // 2026-11-24：没有游戏 / hook 不在读时缓冲区会被状态消息写满，之后的 CMD_ENTER_ROOM
    // 被丢弃 → 建房被自己 /unhost 回滚。改为丢掉最旧的一条，保证新消息（尤其是进房指令）能写进去。
    // 用 CAS 推进读指针：消费者若同时读完这一条，CAS 失败也无妨（它已经推进了）；
    // 我们写的是 w 槽，和消费者正在读的 r 槽不是同一个。
    InterlockedCompareExchange(pReadIdx, (r + 1) % MAX_IPC_PACKET_SIZE, r);
    static qint64 lastDropLog = 0;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (nowMs - lastDropLog > 5000) {
      lastDropLog = nowMs;
      DebugHelper::recordTreeLog(
          logFile,
          QString("🔥 [IPC %1 Overload] 缓冲区满（DLL 未读取）：丢弃最旧消息后写入 | 类型: %2")
              .arg(channelName, ipcMessageTypeToString(type)),
          1, true);
    }
    if (*pReadIdx == r) return false;   // 理论上不会：CAS 失败说明消费者已推进
  }

  // 7. 获取槽位并填充
  MessageSlot &slot = pBuffer[w];
  slot.type = type;
  slot.size = static_cast<DWORD>(dataSize);
  slot.isFast = isFast;
  slot.socket = 0;

  if (pData && dataSize > 0) {
    memcpy(slot.payload.data, pData, dataSize);
  }

  // 如果空间允许，在末尾补一个零
  if (dataSize < MAX_IPC_PACKET_SIZE) {
    slot.payload.data[dataSize] = '\0';
  }

  // 8. 原子提交索引
  InterlockedExchange(pWriteIdx, next_write);

  // 9. 触发内核事件通知 DLL
  if (ipc.m_hIpcEvent) {
    SetEvent(ipc.m_hIpcEvent);
  }

  DebugHelper::recordTreeLog(
      logFile,
      QString("✅ IPC [%1] 转发成功 | 类型: %2 | 长度: %3 字节")
          .arg(channelName, ipcMessageTypeToString(type))
          .arg(dataSize),
      1, true);

  return true;
}

bool NetworkManager::sendIpcDirectMessage(IpcMessageType type,
                                          const QString &data) {
  const QString &logFile = "send_ipc_direct_1";

  // 1. 检查共享内存指针（限流记录）
  if (!IpcManager::instance().m_pSharedData) {
    static qint64 lastIpcWarn = 0;
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - lastIpcWarn > 1000) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("❌ Direct 失败: 共享内存尚未初始化 (%1)")
              .arg(ipcMessageTypeToString(type)),
          1, true);
      lastIpcWarn = now;
    }
    return false;
  }

  auto *sharedData = IpcManager::instance().m_pSharedData;

  // 2. 准备数据
  QByteArray dataBytes = data.toUtf8();
  if (dataBytes.size() >= MAX_IPC_PACKET_SIZE) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ Direct 失败: 数据过长 (%1 bytes, 上限: %2) | 业务: %3")
            .arg(dataBytes.size())
            .arg(MAX_IPC_PACKET_SIZE)
            .arg(ipcMessageTypeToString(type)),
        1, true);
    return false;
  }

  // 3. 执行物理写入
  memset(sharedData->direct_l2d, 0, MAX_IPC_PACKET_SIZE);
  if (!dataBytes.isEmpty()) {
    memcpy(sharedData->direct_l2d, dataBytes.constData(), dataBytes.size());
  }

  // 4. 原子提交类型
  InterlockedExchange(&sharedData->direct_type_l2d, (LONG)type);

  // 5. 触发事件信号唤醒 DLL 线程
  if (IpcManager::instance().m_hIpcEvent) {
    SetEvent(IpcManager::instance().m_hIpcEvent);
  }

  DebugHelper::recordTreeLog(
      logFile,
      QString("⚡ [Direct] 提交成功 | 业务: %1 | 长度: %2 字节")
          .arg(ipcMessageTypeToString(type))
          .arg(dataBytes.size()),
      1, true);
  return true;
}

bool NetworkManager::sendIpcDirectMessage(IpcMessageType type,
                                          const void *pData, size_t dataSize) {
  const QString &logFile = "send_ipc_direct_2";

  // 1. 检查共享内存指针（限流记录）
  if (!IpcManager::instance().m_pSharedData) {
    static qint64 lastIpcWarn = 0;
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - lastIpcWarn > 1000) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("❌ Direct 失败: 共享内存尚未初始化 (%1)")
              .arg(ipcMessageTypeToString(type)),
          1, true);
      lastIpcWarn = now;
    }
    return false;
  }

  // 2. 检查输入数据指针
  if (!pData && dataSize > 0) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ Direct 失败: 数据指针 pData 为空 | 业务: %1")
            .arg(ipcMessageTypeToString(type)),
        1, true);
    return false;
  }

  auto *sharedData = IpcManager::instance().m_pSharedData;

  // 3. 长度检查
  if (dataSize >= MAX_IPC_PACKET_SIZE) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ Direct 失败: 载荷过长 (%1 bytes, 上限: %2) | 业务: %3")
            .arg(dataSize)
            .arg(MAX_IPC_PACKET_SIZE)
            .arg(ipcMessageTypeToString(type)),
        1, true);
    return false;
  }

  // 4. 执行写入
  memset(sharedData->direct_l2d, 0, MAX_IPC_PACKET_SIZE);
  if (pData && dataSize > 0) {
    memcpy(sharedData->direct_l2d, pData, dataSize);
  }

  // 5. 原子提交类型
  InterlockedExchange(&sharedData->direct_type_l2d, (LONG)type);

  // 6. 触发事件信号
  if (IpcManager::instance().m_hIpcEvent) {
    SetEvent(IpcManager::instance().m_hIpcEvent);
  }

  DebugHelper::recordTreeLog(
      logFile,
      QString("⚡ [Direct] 提交成功 | 业务: %1 | 大小: %2 字节")
          .arg(ipcMessageTypeToString(type))
          .arg(dataSize),
      1, true);

  return true;
}

void NetworkManager::startNetworkTimers() {
  const QString logFile = "network_lifecycle";
  DebugHelper::recordTreeLog(logFile, "┌─ ⏰ 启动核心网络定时任务群", 0);

  startHeartbeat();
  DebugHelper::recordTreeLog(logFile, "├─ 💓 心跳定时器组已启动 (TCP/UDP)", 1);

  if (m_networkCheckTimer) {
    m_networkCheckTimer->start();
    DebugHelper::recordTreeLog(logFile, "└─ ✅ 网络环境检测定时器已激活", 0,
                               true);
  } else {
    DebugHelper::recordTreeLog(
        logFile, "└─ ⚠️ m_networkCheckTimer 为空，跳过激活", 0, true);
  }
}

void NetworkManager::stopListening() {
  // 1. 跨线程重定向处理
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "stopListening", Qt::QueuedConnection);
    return;
  }

  const QString logFile = "network_lifecycle";

  if (!m_isListening.loadRelaxed()) {
    return;
  }

  DebugHelper::recordTreeLog(
      logFile, "┌─ 🧊 开始停止所有网络监听服务 (stopListening)", 0);

  // 2. 状态复位
  m_isListening.storeRelaxed(false);
  m_heartbeatRunning.storeRelaxed(false);
  DebugHelper::recordTreeLog(
      logFile, "├─ 🛑 已复位监听与心跳原子状态标志 (Atomic: false)", 1);

  // 3. 回收定时器与 Socket
  cleanupTimers();
  DebugHelper::recordTreeLog(logFile, "├─ ⏰ 业务定时器集群已全部停止", 1);

  cleanupSockets();
  DebugHelper::recordTreeLog(logFile,
                             "├─ 🔌 底层通信 Socket 与会话状态已彻底清理", 1);

  DebugHelper::recordTreeLog(logFile, "└─ ✅ 网络层监听服务彻底停运", 0, true);
}

void NetworkManager::cleanupSockets() {
  const QString logFile = "network_lifecycle";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 🧹 执行网络套接字深度清理流程 (cleanupSockets)", 0);

  cleanupExistingPublicSocket();
  DebugHelper::recordTreeLog(logFile, "├─ 🌐 公网 PublicSocket 资源已回收", 1);

  cleanupExistingGameSocket();
  DebugHelper::recordTreeLog(logFile, "├─ 🎮 游戏代理 GameSocket 资源已回收",
                             1);

  cleanupExistingTcpSocket();
  DebugHelper::recordTreeLog(logFile, "├─ 🔌 控制通道 TcpSocket 链路已中断注销",
                             1);

  resetConnectionState();
  DebugHelper::recordTreeLog(logFile, "├─ 🔄 会话状态与 Ping/Pong 统计已清零",
                             1);

  resetLaunchingState();
  DebugHelper::recordTreeLog(logFile, "└─ ✅ 启动保护与防重状态已同步清除", 0,
                             true);
}

void NetworkManager::cleanupTimers() {
  if (m_udpHeartbeatTimer)
    m_udpHeartbeatTimer->stop();
  if (m_tcpHeartbeatTimer)
    m_tcpHeartbeatTimer->stop();
  if (m_tcpReconnectTimer)
    m_tcpReconnectTimer->stop();
  if (m_networkCheckTimer)
    m_networkCheckTimer->stop();
  if (m_registrationTimer)
    m_registrationTimer->stop();
  if (m_globalConstStringDumpTimer)
    m_globalConstStringDumpTimer->stop();
}

void NetworkManager::cleanupExistingTcpSocket() {
  if (m_tcpSocket) {
    const QString logFile = "network_lifecycle";
    DebugHelper::recordTreeLog(
        logFile, "│   ├─ 🔌 正在强制中断 TCP 控制通道链路 (Abort)...", 2);

    m_tcpSocket->disconnect();
    if (m_tcpSocket->isOpen()) {
      m_tcpSocket->abort();
    }
    m_tcpSocket->deleteLater();
    m_tcpSocket = nullptr;
  }
}

void NetworkManager::resetConnectionState() {
  if (IpcManager::instance().m_pSharedData) {
    IpcManager::instance().m_pSharedData->sessionId = 0;
  }

  // 清理所有房间的状态与房主映射
  {
    QMutexLocker locker(&m_stateMutex);
    m_roomGameStates.clear();
    m_roomHostMap.clear();
  }

  m_registrationState = Unregistered;
  m_udpConsecutiveFailures = 0;
  m_udpLastPongTime.store(0);
  m_udpLastPingTime.store(0);
  m_sessionId = 0;
  m_localSeq = 0;
}

void NetworkManager::resetLaunchingState() {
  m_isLaunchProtecting = false;
  m_maxProgressMap.clear();
  m_lastStateCodeMap.clear();
  m_lockedPlayerList.clear();
  IpcManager::instance().setProtectionStatus(false);
  DebugHelper::recordTreeLog("launch_progress",
                             "💀 [Process] 游戏进程已结束，清理玩家启动状态", 0,
                             true);
}

void NetworkManager::resetLaunchProtection() {
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(
        this, [this]() { resetLaunchingState(); }, Qt::QueuedConnection);
    return;
  }
  resetLaunchingState();
}

void NetworkManager::resetGameExitCleanupGuard() {
  m_gameExitCleanupDone.storeRelease(false);
}

void NetworkManager::cleanupAfterGameExitOnce(const QString &source) {
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(
        this, [this, source]() { cleanupAfterGameExitOnce(source); },
        Qt::QueuedConnection);
    return;
  }

  if (!m_gameExitCleanupDone.testAndSetOrdered(0, 1)) {
    DebugHelper::recordTreeLog(
        "launch_progress",
        QString("⏭ [GameExit] %1 触发的清理已跳过：本轮游戏已完成清理")
            .arg(source),
        0, true);
    return;
  }

  DebugHelper::recordTreeLog(
      "launch_progress",
      QString("🧹 [GameExit] 由 %1 触发统一房间退出处理").arg(source), 0,
      true);

  // 异步投递至主线程执行 handleWar3ProcessExited，彻底避免 networkThread -> MainThread 的 BlockingQueuedConnection AB-BA 死锁。
  // 主线程算出结果后再排队回 networkThread 完成 finishGameExitCleanup。
  QMetaObject::invokeMethod(
      &RoomManager::instance(),
      [this, source]() {
        const bool leftRoom =
            RoomManager::instance().handleWar3ProcessExited(source);
        const bool stayedForRelaunch =
            !leftRoom && RoomManager::instance().isInRoom()
            && RoomManager::instance().isLaunchFailed();
        QMetaObject::invokeMethod(
            this,
            [this, source, stayedForRelaunch]() {
              finishGameExitCleanup(source, stayedForRelaunch);
            },
            Qt::QueuedConnection);
      },
      Qt::QueuedConnection);
}

void NetworkManager::finishGameExitCleanup(const QString &source,
                                           bool stayedForRelaunch) {
  if (stayedForRelaunch) {
    // 留房重开：放行下一轮 GameExit 去重；120s 保护仍由 m_isLaunchProtecting 维持。
    m_gameExitCleanupDone.storeRelease(0);
    DebugHelper::recordTreeLog(
        "launch_progress",
        QString("🔄 [GameExit] %1：启动阶段保留房间，等待重新启动").arg(source),
        0, true);
  } else {
    resetLaunchingState();
  }
}

void NetworkManager::executePendingServerSwitch() {
  // 线程安全重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "executePendingServerSwitch",
                              Qt::QueuedConnection);
    return;
  }

  if (!m_hasPendingBotSwitch)
    return;

  if (RoomManager::instance().isInRoom() ||
      RoomManager::instance().isInGame()) {
    return;
  }

  const QString logFile = "server_change";
  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 🚀 [预约切服执行] 检测到已离开房间，开始执行服务器切换 ➔ %1")
          .arg(m_pendingServerDisplayName),
      0);

  m_hasPendingBotSwitch = false;
  m_isBotSwitching = true;
  m_isConnectionReportedBroken.store(false, std::memory_order_relaxed);

  if (m_isPendingCustom) {
    QSettings s(GlobalConfig::instance().getConfigFilePath(),
                QSettings::IniFormat);
    s.setIniCodec("UTF-8");
    s.setValue("Bot/custom_ip", m_pendingCustomIp);
    s.setValue("Bot/custom_port", m_pendingCustomPort);
    s.sync();

    handleCustomServer();
  } else {
    setupServer(m_pendingServerName);
  }
}

void NetworkManager::gracefulExit() {
  const QString logFile = "network_lifecycle";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 🛑 收到应用程序退出信号，执行平滑下线流程 (gracefulExit)",
      0);

  if (m_registrationState == Registered) {
    DebugHelper::recordTreeLog(
        logFile, "├─ 📤 检测到在线身份，向中心服务器发送注销报文...", 1);
    unregisterToServer();
  }

  DebugHelper::recordTreeLog(
      logFile, "├─ 🧊 进入停运收尾，注销底层链路与定时任务...", 1);
  stopListening();

  DebugHelper::recordTreeLog(logFile, "└─ ✅ 平滑下线流程执行完毕", 0, true);
}

// ==================== 二进制协议核心发送逻辑 ====================

QByteArray NetworkManager::preparePacket(PacketType type,
                                         const void *payloadData,
                                         quint16 payloadSize) {
  const QString logFile = "packet_build";

  // --- 1. 开始构建 ---
  DebugHelper::recordTreeLog(logFile, "┌─ 📦 [构建数据包] 开始封装协议报文...",
                             0);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 🏷️ 类型(Type): %1 | 负载长度: %2 字节")
                                 .arg(static_cast<int>(type))
                                 .arg(payloadSize),
                             1);

  int headerSize = sizeof(PacketHeader);
  QByteArray buffer(headerSize + payloadSize, '\0');

  PacketHeader *header = reinterpret_cast<PacketHeader *>(buffer.data());
  header->magic = PROTOCOL_MAGIC;
  header->version = PROTOCOL_VERSION;
  header->command = static_cast<quint8>(type);
  header->sessionId = m_sessionId;
  header->seq = ++m_localSeq;
  header->payloadLen = payloadSize;

  // 清空校验位与签名字段
  header->checksum = 0;
  memset(header->signature, 0, 16);

  // --- 2. 写入包头详情 ---
  DebugHelper::recordTreeLog(logFile, "├─ 📋 [包头字段]", 1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("│  ├─ 魔数(Magic): 0x%1").arg(header->magic, 0, 16).toUpper(),
      2);
  DebugHelper::recordTreeLog(
      logFile, QString("│  ├─ 序列号(Seq): %1").arg(header->seq), 2);
  DebugHelper::recordTreeLog(
      logFile, QString("│  └─ 会话ID(SID): %1").arg(header->sessionId), 2);

  // --- 3. 填充负载 ---
  if (payloadSize > 0 && payloadData != nullptr) {
    memcpy(buffer.data() + headerSize, payloadData, payloadSize);
    if (payloadSize <= 32) {
      QString hexStr =
          QString(QByteArray((const char *)payloadData, payloadSize)
                      .toHex(' ')
                      .toUpper());
      DebugHelper::recordTreeLog(
          logFile, QString("├─ 📑 [负载内容] 十六进制: %1").arg(hexStr), 1);
    } else {
      DebugHelper::recordTreeLog(
          logFile, "├─ 📑 [负载内容] 长度较大，跳过十六进制打印", 1);
    }
  } else {
    DebugHelper::recordTreeLog(logFile, "├─ 📑 [负载内容] 无 (空包)", 1);
  }

  // --- 4. 签名计算 ---
  QCryptographicHash hasher(QCryptographicHash::Sha256);
  hasher.addData(buffer);
  QString secret = GlobalConfig::instance().appSecret();
  hasher.addData(secret.toUtf8());
  QByteArray fullHash = hasher.result();

  memcpy(header->signature, fullHash.constData(), 16);

  DebugHelper::recordTreeLog(logFile, "├─ 🔐 [安全签名]", 1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("│  ├─ 通信密钥状态: %1")
          .arg(!secret.isEmpty() ? "已配置" : "⚠️ 未配置 (警告)"),
      2);
  DebugHelper::recordTreeLog(
      logFile,
      QString("│  └─ 签名摘要(16B): %1")
          .arg(QString(QByteArray((const char *)header->signature, 16)
                           .toHex()
                           .toUpper())),
      2);

  // --- 5. CRC 校验 ---
  header->checksum = calculateCRC16(buffer);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 🛡️ [CRC校验] 结果: 0x%1")
                                 .arg(header->checksum, 4, 16, QChar('0'))
                                 .toUpper(),
                             1);

  // --- 6. 结束 ---
  DebugHelper::recordTreeLog(
      logFile,
      QString("└─ ✅ [构建数据包] 成功，报文总长度: %1 字节")
          .arg(buffer.size()),
      0, true);

  return buffer;
}

quint64 NetworkManager::sendTcpPacket(PacketType type, const void *payloadData,
                                      quint16 payloadSize) {
  return sendTcpRaw(preparePacket(type, payloadData, payloadSize));
}

quint64 NetworkManager::sendUdpPacket(PacketType type, const void *payloadData,
                                      quint16 payloadSize) {
  return sendUdpRaw(preparePacket(type, payloadData, payloadSize),
                    m_serverAddress, m_serverPort);
}

quint64 NetworkManager::sendTcpRaw(const QByteArray &data) {
  const QString logFile = "tcp_send";

  // 1. 检查 Socket
  if (!m_tcpSocket) {
    DebugHelper::recordTreeLog(logFile, "┌─ 📤 [TCP 传输层]", 0);
    DebugHelper::recordTreeLog(logFile, "└─ ❌ 错误: TCP Socket 未初始化", 0,
                               true);
    return -1;
  }

  if (m_tcpSocket->state() != QAbstractSocket::ConnectedState) {
    DebugHelper::recordTreeLog(logFile, "┌─ 📤 [TCP 传输层]", 0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ❌ 错误: TCP 处于非连接态 (State: %1)")
            .arg(m_tcpSocket->state()),
        0, true);
    return -1;
  }

  DebugHelper::recordTreeLog(logFile, "┌─ 📤 [TCP 传输层] 正在推送控制报文...",
                             0);
  DebugHelper::recordTreeLog(logFile, "├─ 🎯 目标: 服务端控制通道", 1);

  // 2. 执行发送
  quint64 written = m_tcpSocket->write(data);

  // 3. 处理发送结果
  if (written == static_cast<quint64>(-1)) {
    DebugHelper::recordTreeLog(
        logFile, QString("└─ ❌ 发送失败: %1").arg(m_tcpSocket->errorString()),
        0, true);
    return -1;
  }

  DebugHelper::recordTreeLog(
      logFile, QString("└─ ✅ 状态: 发送成功 (%1 字节)").arg(written), 0, true);
  return written;
}

quint64 NetworkManager::sendUdpRaw(const QByteArray &data,
                                   const QHostAddress &address, quint16 port) {
  const QString logFile = "udp_send";

  // 1. 检查 Socket
  if (!ensurePublicSocketCreated()) {
    DebugHelper::recordTreeLog(logFile, "┌─ 📤 [UDP 传输层]", 0);
    DebugHelper::recordTreeLog(logFile,
                               "├─ ❌ 错误: PublicSocket 创建或绑定失败", 1);
    DebugHelper::recordTreeLog(logFile, "└─ 🚫 结果: 放弃发送", 0, true);
    return -1;
  }

  // 2. 检查地址
  if (address.isNull() || port == 0) {
    DebugHelper::recordTreeLog(logFile, "┌─ 📤 [UDP 传输层]", 0);
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ ❌ 错误: 无效目标地址 %1:%2")
                                   .arg(address.toString())
                                   .arg(port),
                               1);
    DebugHelper::recordTreeLog(logFile, "└─ 🚫 结果: 放弃发送", 0, true);
    return -1;
  }

  QString targetStr = QString("%1:%2").arg(address.toString()).arg(port);
  DebugHelper::recordTreeLog(logFile, "┌─ 📤 [UDP 传输层] 正在投递数据报...",
                             0);
  DebugHelper::recordTreeLog(logFile, QString("├─ 🎯 目标: %1").arg(targetStr),
                             1);

  // 3. 执行发送
  quint64 written = m_publicSocket->writeDatagram(data, address, port);

  // 4. 处理结果日志
  if (written == static_cast<quint64>(-1)) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ❌ 发送失败: %1").arg(m_publicSocket->errorString()), 0,
        true);
    return -1;
  }

  // 更新统计
  if (written > 0) {
    m_totalBytesSent += written;
    m_totalPacketsSent++;
  }

  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 📡 载荷: %1 字节").arg(written), 1);
  DebugHelper::recordTreeLog(logFile,
                             QString("└─ ✅ 状态: 发送成功 (累计已发包数: %1)")
                                 .arg(m_totalPacketsSent),
                             0, true);

  return written;
}

// ==================== 业务指令实现 ====================

void NetworkManager::registerToServer() {
  const QString logFile = "server_register";

  // 0. 线程安全检查
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "registerToServer", Qt::QueuedConnection);
    return;
  }

  DebugHelper::recordTreeLog(logFile,
                             "┌─ 📝 [用户注册预检] 发起注册流程 (TCP 模式)", 0);

  // 1. 身份与凭证校验
  const QString &userName = GlobalConfig::instance().userName();
  const QString &clientId = GlobalConfig::instance().clientId();
  const QString &hardwareId = GlobalConfig::instance().hardwareId();
  if (userName.isEmpty() || hardwareId.isEmpty()) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ❌ 身份凭证缺失 (UserName 或 HardwareId 为空)，终止流程",
        0, true);
    return;
  }

  // 2. 状态校验
  if (m_registrationState == Registering) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ⚠ 正在注册中，等待服务器应答，跳过重复请求", 0, true);
    return;
  }

  // 3. TCP 连接预检
  if (!m_tcpSocket) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ❌ 错误: TCP Socket 尚未初始化，注册中断", 0, true);
    return;
  }

  if (m_tcpSocket->state() != QAbstractSocket::ConnectedState) {
    DebugHelper::recordTreeLog(
        logFile, "└─ 🔌 TCP 控制连接未建立，正在发起建连并等待握手...", 0,
        true);
    connectToTcpServer();
    return;
  }

  // 4. UDP 端口与网络探测预备
  ensurePublicSocketCreated();
  LocalAddressInfo localInfo = getLocalAddressInfo();

  // 5. 校验结构体容量！
  CSRegisterPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  if (sizeof(pkt.userName) < 32) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("🚨 [协议告警] CSRegisterPacket::userName 空间仅为 %1 "
                "字节！请检查 protocol.h 改为 32 字节！")
            .arg(sizeof(pkt.userName)),
        1);
  }

  // 6. 安全安全的局部字节数组拷贝
  QByteArray userBa = userName.toUtf8();
  QByteArray cidBa = clientId.toUtf8();
  QByteArray hwidBa = hardwareId.toUtf8();
  QByteArray lIpBa = localInfo.ip.toUtf8();
  QByteArray pIpBa = m_detectedPublicIp.toUtf8();

  qstrncpy(pkt.userName, userBa.constData(), sizeof(pkt.userName));
  qstrncpy(pkt.clientId, cidBa.constData(), sizeof(pkt.clientId));
  qstrncpy(pkt.hardwareId, hwidBa.constData(), sizeof(pkt.hardwareId));
  qstrncpy(pkt.localIp, lIpBa.constData(), sizeof(pkt.localIp));
  qstrncpy(pkt.publicIp, pIpBa.constData(), sizeof(pkt.publicIp));

  pkt.localPort = localInfo.port;
  pkt.publicPort = m_detectedPublicPort;
  pkt.natType = static_cast<quint8>(m_natType);

  // 7. 信息汇总记录
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 👤 凭据信息: 用户: %1 (有效拷入: %2 "
                                     "字节) | 客户端ID: %3 | HWID: %4")
                                 .arg(userName)
                                 .arg(qstrlen(pkt.userName))
                                 .arg(clientId, hardwareId),
                             1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🌐 网络映射: 本地 %1:%2 | 公网 %3:%4 | NAT: %5")
          .arg(localInfo.ip)
          .arg(localInfo.port)
          .arg(m_detectedPublicIp.isEmpty() ? "未探测" : m_detectedPublicIp)
          .arg(m_detectedPublicPort)
          .arg(static_cast<int>(m_natType)),
      1);

  // 8. 状态流转并发送
  m_registrationState = Registering;
  m_localSeq = 0;
  m_sessionId = 0;

  quint64 bytesSent = sendTcpPacket(C_S_REGISTER, &pkt, sizeof(pkt));

  if (bytesSent > 0) {
    DebugHelper::recordTreeLog(
        logFile,
        "└─ ✅ 发送成功: 注册报文已推送至 TCP 链路，启动 15s 超时定时器", 0,
        true);
    if (m_registrationTimer) {
      m_registrationTimer->start(15000);
    }
  } else {
    DebugHelper::recordTreeLog(
        logFile, "└─ ❌ 发送失败: TCP 链路异常，未能写入报文", 0, true);
    m_registrationState = Failed;
  }
}

void NetworkManager::unregisterToServer() {
  const QString logFile = "server_register";

  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "unregisterToServer", Qt::QueuedConnection);
    return;
  }

  if (m_registrationState == Unregistered) {
    return;
  }

  quint32 oldSession = m_sessionId;

  DebugHelper::recordTreeLog(logFile,
                             "┌─ 👋 [用户注销流程] 开始执行注销与状态回退", 0);

  // 1. 优先通过 TCP 发送注销指令
  if (m_tcpSocket && m_tcpSocket->state() == QAbstractSocket::ConnectedState) {
    DebugHelper::recordTreeLog(
        logFile, "├─ 📤 发送指令: 通过 TCP 控制链路下发 C_S_UNREGISTER", 1);
    sendTcpPacket(C_S_UNREGISTER, nullptr, 0);
  } else {
    DebugHelper::recordTreeLog(
        logFile,
        "├─ 📤 发送指令: TCP 链路未就绪，使用 UDP 兜底广播 C_S_UNREGISTER", 1);
    sendUdpPacket(C_S_UNREGISTER);
  }

  // 2. 停止所有相关定时器
  stopHeartbeat();
  if (m_registrationTimer && m_registrationTimer->isActive()) {
    m_registrationTimer->stop();
  }
  if (m_tcpHeartbeatTimer && m_tcpHeartbeatTimer->isActive()) {
    m_tcpHeartbeatTimer->stop();
  }
  DebugHelper::recordTreeLog(logFile, "├─ ⏰ 已停用注册与心跳定时器", 1);

  // 3. 重置本地状态
  m_registrationState = Unregistered;
  m_sessionId = 0;
  m_localSeq = 0;

  // 4. 重置计数器
  m_udpConsecutiveFailures.store(0);
  m_udpLastPongTime.store(0);
  m_tcpLastPongTime.store(0);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ ♻️ 会话与计数器清零: Session(%1 -> 0)").arg(oldSession), 1);

  // 5. 主动关闭物理连接
  if (m_tcpSocket) {
    DebugHelper::recordTreeLog(
        logFile,
        "├─ 🔌 物理链路: 主动请求断开 TCP 控制连接 (disconnectFromHost)", 1);
    m_tcpSocket->disconnectFromHost();
  }

  DebugHelper::recordTreeLog(logFile, "└─ ✅ 本地状态已彻底离线 (Unregistered)",
                             0, true);

  emit unregistrationStatus(true);
  emit udpConnectionStatusChanged(Unregistered);
}

bool NetworkManager::pingServer(bool isTcp, bool isUdp) {
  if (!isTcp && !isUdp) {
    return false;
  }

  bool allSuccess = true;

  if (isTcp) {
    bool tcpOk = pingServerByTcp();
    allSuccess = allSuccess && tcpOk;
  }

  if (isUdp) {
    bool udpOk = pingServerByUdp();
    allSuccess = allSuccess && udpOk;
  }

  return allSuccess;
}

bool NetworkManager::pingServerByUdp() {
  if (thread() != QThread::currentThread()) {
    bool result = false;
    QMetaObject::invokeMethod(this, "pingServerByUdp",
                              Qt::BlockingQueuedConnection,
                              Q_RETURN_ARG(bool, result));
    return result;
  }

  if (!ensurePublicSocketCreated()) {
    return false;
  }

  m_udpLastPingTime.store(QDateTime::currentMSecsSinceEpoch(),
                          std::memory_order_relaxed);

  return sendUdpPacket(PacketType::C_S_PING) > 0;
}

bool NetworkManager::pingServerByTcp() {
  if (thread() != QThread::currentThread()) {
    bool result = false;
    QMetaObject::invokeMethod(this, "pingServerByTcp",
                              Qt::BlockingQueuedConnection,
                              Q_RETURN_ARG(bool, result));
    return result;
  }

  if (!m_tcpSocket || m_tcpSocket->state() != QAbstractSocket::ConnectedState) {
    return false;
  }

  m_tcpLastPingTime.store(QDateTime::currentMSecsSinceEpoch(),
                          std::memory_order_relaxed);

  return sendTcpPacket(PacketType::C_S_PING, nullptr, 0) > 0;
}

quint64 NetworkManager::getTcpLatency() const {
  quint64 ping = m_tcpLastPingTime.load(std::memory_order_relaxed);
  quint64 pong = m_tcpLastPongTime.load(std::memory_order_relaxed);
  return (pong >= ping && ping > 0) ? (pong - ping) : 0;
}

quint64 NetworkManager::getUdpLatency() const {
  quint64 ping = m_udpLastPingTime.load(std::memory_order_relaxed);
  quint64 pong = m_udpLastPongTime.load(std::memory_order_relaxed);
  return (pong >= ping && ping > 0) ? (pong - ping) : 0;
}

void NetworkManager::recordCommandTiming(CommandTimingEvent event,
                                         const QString &eventName,
                                         qint64 timestampMs) {
  if (timestampMs <= 0) {
    timestampMs = QDateTime::currentMSecsSinceEpoch();
  }

  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(
        this,
        [this, event, eventName, timestampMs]() {
          recordCommandTiming(event, eventName, timestampMs);
        },
        Qt::QueuedConnection);
    return;
  }

  m_commandTimingMs.insert(event, timestampMs);

  DebugHelper::recordTreeLog(
      "room_command_timing",
      QString("🕒 [房间命令时序] %1 | UTC=%2 | epoch_ms=%3")
          .arg(eventName, QDateTime::fromMSecsSinceEpoch(timestampMs, Qt::UTC)
                              .toString(Qt::ISODateWithMs))
          .arg(timestampMs),
      0, true);
}

void NetworkManager::sendCommandMessage(const QString &userName,
                                        const QString &roomName,
                                        const QString &command,
                                        const QString &text, quint8 flag) {
  // 1. 线程重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendCommandMessage", Qt::QueuedConnection,
                              Q_ARG(QString, userName),
                              Q_ARG(QString, roomName), Q_ARG(QString, command),
                              Q_ARG(QString, text), Q_ARG(quint8, flag));
    return;
  }

  const QString logFile = "command_message";

  // 2. 状态检查
  if (m_registrationState != Registered) {
    DebugHelper::recordTreeLog(
        logFile, "❌ 拦截指令: 客户端未注册，无法发送 Bot 指令", 0, true);
    emit unregisteredStateDetected();
    return;
  }

  // 3. TCP 连接检查
  if (!m_tcpSocket) {
    DebugHelper::recordTreeLog(
        logFile, "❌ 错误: TCP Socket 尚未初始化，放弃发送指令", 0, true);
    return;
  }
  if (m_tcpSocket->state() != QAbstractSocket::ConnectedState) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ 错误: TCP 处于非连接态 (State: %1)，无法发送指令")
            .arg(m_tcpSocket->state()),
        0, true);
    return;
  }

  const QString &clientId = GlobalConfig::instance().clientId();
  QString effectiveUserName = userName.trimmed();
  QString userNameSource = "命令调用方";
  if (effectiveUserName.isEmpty()) {
    effectiveUserName = GlobalConfig::instance().userName().trimmed();
    userNameSource = "全局登录配置";
  }
  if (effectiveUserName.isEmpty()) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ [指令发送中止] 用户名为空，拒绝发送无效命令 | 命令: %1 | "
                "内容: %2")
            .arg(command, text),
        0, true);
    return;
  }
  DebugHelper::recordTreeLog(
      logFile,
      QString("👤 [指令身份确认] 用户名: %1 | 来源: %2 | 命令: %3")
          .arg(effectiveUserName, userNameSource, command),
      0, false);

  // 4. 构建数据包
  CSCommandPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  qstrncpy(pkt.clientId, clientId.toUtf8().constData(), sizeof(pkt.clientId));
  qstrncpy(pkt.userName, effectiveUserName.toUtf8().constData(),
           sizeof(pkt.userName));
  qstrncpy(pkt.roomName, roomName.toUtf8().constData(), sizeof(pkt.roomName));
  qstrncpy(pkt.command, command.toUtf8().constData(), sizeof(pkt.command));
  qstrncpy(pkt.text, text.toUtf8().constData(), sizeof(pkt.text));
  pkt.flag = flag;
  pkt.roomId = (command.compare("/host", Qt::CaseInsensitive) == 0)
                   ? 0
                   : RoomManager::instance().currentRoomId();

  // 5. 树状日志记录
  DebugHelper::recordTreeLog(
      logFile, QString("┌─ 📤 [Bot 指令] 发送 C_S_COMMAND: %1").arg(command),
      0);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 👤 玩家: %1 | 房间: %2")
          .arg(effectiveUserName, roomName.isEmpty() ? "空" : roomName),
      1);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 💬 内容: %1").arg(text.isEmpty() ? "空" : text), 1);
  DebugHelper::recordTreeLog(
      logFile, QString("└─ 🏷 标识: %1").arg(commandFlagToString(flag)), 0,
      true);

  if (command.compare("/host", Qt::CaseInsensitive) == 0) {
    ++m_hostCreateValidationToken;
    m_hostCreateValidationPending = true;
    m_hostCreateValidationPassed = false;
    m_validatedHostRoomName.clear();
    m_pendingServerEnterRoomName.clear();
    m_commandTimingMs.clear();
    recordCommandTiming(CommandTimingEvent::HostCommandSent,
                        "客户端发送 /host");
  } else if (command.compare("/unhost", Qt::CaseInsensitive) == 0) {
    recordCommandTiming(CommandTimingEvent::UnhostCommandSent,
                        "客户端发送 /unhost");
  }
  const quint64 sequence =
      sendTcpPacket(PacketType::C_S_COMMAND, &pkt, sizeof(pkt));
  if (command.compare("/host", Qt::CaseInsensitive) == 0 ||
      command.compare("/unhost", Qt::CaseInsensitive) == 0) {
    const qint64 commandSentAtMs = m_commandTimingMs.value(
        command.compare("/host", Qt::CaseInsensitive) == 0
            ? CommandTimingEvent::HostCommandSent
            : CommandTimingEvent::UnhostCommandSent);
    DebugHelper::recordTreeLog(
        logFile,
        QString("🕒 [房间命令时序] cmd=%1 | 客户端发送时间UTC=%2 | epoch_ms=%3 "
                "| TCP序号=%4")
            .arg(command,
                 QDateTime::fromMSecsSinceEpoch(commandSentAtMs, Qt::UTC)
                     .toString(Qt::ISODateWithMs))
            .arg(commandSentAtMs)
            .arg(sequence),
        0, true);
  }
}

void NetworkManager::sendRoomPing(const QString &hostName,
                                  const QString &clientId, const QString &ip,
                                  quint16 port, const QString &roomName) {
  const QString logFile = "room_ping";

  // 1. 线程安全重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendRoomPing", Qt::QueuedConnection,
                              Q_ARG(QString, hostName),
                              Q_ARG(QString, clientId), Q_ARG(QString, ip),
                              Q_ARG(quint16, port), Q_ARG(QString, roomName));
    return;
  }

  // 2. 基础有效性校验
  const QHostAddress targetAddress = normalizedProbeAddress(QHostAddress(ip));
  if (ip.isEmpty() || targetAddress.isNull() || port == 0) {
    DebugHelper::recordTreeLog(logFile, "❌ 拦截探测: 目标 IP 或端口无效", 0,
                               true);
    return;
  }

  if (!ensurePublicSocketCreated()) {
    DebugHelper::recordTreeLog(
        logFile, "❌ 拦截探测: Public UDP Socket 初始化失败", 0, true);
    return;
  }

  // 3. 清除过期请求并避免相同目标的在途探测堆积
  const PingHelper::TimePoint now = PingHelper::Clock::now();
  for (auto it = m_pendingRoomPingProbes.begin();
       it != m_pendingRoomPingProbes.end();) {
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - it->sentAt)
            .count() > PingHelper::PROBE_TIMEOUT_MS) {
      PingHelper::instance().recordProbeResult(
          PingHelper::instance().makeRoomKey(it->roomName, it->hostName),
          false);
      it = m_pendingRoomPingProbes.erase(it);
    } else {
      ++it;
    }
  }

  for (auto it = m_pendingRoomPingProbes.constBegin();
       it != m_pendingRoomPingProbes.constEnd(); ++it) {
    if (it->address == targetAddress && it->port == port &&
        it->roomName.compare(roomName, Qt::CaseInsensitive) == 0 &&
        it->hostName.compare(hostName, Qt::CaseInsensitive) == 0 &&
        it->clientId == clientId) {
      return;
    }
  }

  constexpr int MAX_PENDING_ROOM_PINGS = 2048;
  if (m_pendingRoomPingProbes.size() >= MAX_PENDING_ROOM_PINGS) {
    DebugHelper::recordTreeLog(
        logFile, "⚠ [RoomPing] 在途探测达到上限，跳过本次请求", 0, true);
    return;
  }

  quint64 probeId = PingHelper::createProbeId();
  while (m_pendingRoomPingProbes.contains(probeId)) {
    probeId = PingHelper::createProbeId();
  }

  // 4. 构建标准 CSRoomPingPacket；ID 在两端之间原样回显，不携带本地墙上时钟
  CSRoomPingPacket pkt;
  memset(&pkt, 0, sizeof(pkt));
  pkt.probeId = probeId;

  // 安全拷贝房主名
  if (!hostName.isEmpty()) {
    QByteArray nameBytes = hostName.toUtf8();
    qstrncpy(pkt.targetHostName, nameBytes.constData(),
             sizeof(pkt.targetHostName));
  }

  // 安全拷贝客户端 ClientId
  if (!clientId.isEmpty()) {
    QByteArray idBytes = clientId.toUtf8();
    qstrncpy(pkt.targetClientId, idBytes.constData(),
             sizeof(pkt.targetClientId));
  }

  PendingRoomPingProbe pendingProbe;
  pendingProbe.address = targetAddress;
  pendingProbe.port = port;
  pendingProbe.roomName = roomName;
  pendingProbe.hostName = hostName;
  pendingProbe.clientId = clientId;
  pendingProbe.sentAt = PingHelper::Clock::now();
  m_pendingRoomPingProbes.insert(probeId, pendingProbe);

  // 5. 封装协议头并使用统一的 sendUdpRaw 发送
  QByteArray packetData =
      preparePacket(PacketType::C_S_ROOM_PING, &pkt, sizeof(pkt));
  quint64 bytesSent = sendUdpRaw(packetData, targetAddress, port);

  if (bytesSent > 0 && bytesSent != static_cast<quint64>(-1)) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("📡 [RoomPing] UDP RTT 探测已发出 -> %1:%2 (房间: %3 | Host: "
                "%4 | CID: %5 | Probe: %6)")
            .arg(targetAddress.toString())
            .arg(port)
            .arg(roomName.isEmpty() ? "N/A" : roomName,
                 hostName.isEmpty() ? "N/A" : hostName,
                 clientId.isEmpty() ? "N/A" : clientId)
            .arg(probeId, 0, 16),
        0, true);
  } else {
    m_pendingRoomPingProbes.remove(probeId);
    DebugHelper::recordTreeLog(logFile,
                               QString("❌ [RoomPing] 探测发送失败: %1")
                                   .arg(m_publicSocket->errorString()),
                               0, true);
  }
}

void NetworkManager::setExpectedHostRoomName(const QString &roomName) {
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(
        this, [this, roomName]() { setExpectedHostRoomName(roomName); },
        Qt::QueuedConnection);
    return;
  }

  m_expectedHostRoomName = roomName.trimmed();
  DebugHelper::recordTreeLog("create_room",
                             "┌─ 📌 [创建校验] 已保存客户端预期房间信息", 0);
  DebugHelper::recordTreeLog("create_room",
                             QString("🏠 完整房名: [%1]")
                                 .arg(m_expectedHostRoomName.isEmpty()
                                          ? "空"
                                          : m_expectedHostRoomName),
                             1);
  DebugHelper::recordTreeLog("create_room",
                             QString("📏 UTF-8 长度: %1 字节")
                                 .arg(m_expectedHostRoomName.toUtf8().size()),
                             1);
  DebugHelper::recordTreeLog(
      "create_room",
      QString("🧵 NetworkManager 线程: %1")
          .arg(QThread::currentThread()->objectName().isEmpty()
                   ? QString::number(
                         reinterpret_cast<quintptr>(QThread::currentThread()),
                         16)
                   : QThread::currentThread()->objectName()),
      1, true);
}

void NetworkManager::sendPreJoinRoom(
    const QString &userName, const QString &roomName, const QString &hostName,
    const QString &clientId, RoomManager::JoinSource joinSource,
    const QString &callFrom, const QString &passWord) {
  const QString logFile = "pre_join_room";

  // 1. 线程重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(
        this, "sendPreJoinRoom", Qt::QueuedConnection, Q_ARG(QString, userName),
        Q_ARG(QString, roomName), Q_ARG(QString, hostName),
        Q_ARG(QString, clientId), Q_ARG(RoomManager::JoinSource, joinSource),
        Q_ARG(QString, callFrom), Q_ARG(QString, passWord));
    return;
  }

  // 2. 注册状态检查
  if (m_registrationState != Registered) {
    DebugHelper::recordTreeLog(
        logFile, "❌ 未注册，无法发送 JoinRoomInfo (报备已拦截)", 0);
    emit unregisteredStateDetected();
    return;
  }

  qint64 now = QDateTime::currentMSecsSinceEpoch();
  QString finalUserName =
      userName.isEmpty() ? GlobalConfig::instance().userName() : userName;
  QString finalRoomName =
      roomName.isEmpty() ? RoomManager::instance().roomName() : roomName;

  // 判定是否为完全重复的申报
  bool isDuplicate =
      (finalUserName == m_lastPreJoinUser &&
       joinSource == m_lastPreJoinSource && now - m_lastPreJoinTime < 1000);

  // 特殊处理：如果上次房名为空，这次有房名，则允许发送
  if (isDuplicate && !finalRoomName.isEmpty() && m_lastPreJoinRoom.isEmpty()) {
    isDuplicate = false;
  }

  if (isDuplicate) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("ℹ [身份申报] 拦截重复请求 (1秒内已申报过): %1")
            .arg(finalUserName),
        0);
    return;
  }

  m_lastPreJoinUser = finalUserName;
  m_lastPreJoinRoom = finalRoomName;
  m_lastPreJoinSource = joinSource;
  m_lastPreJoinTime = now;

  // 3. 构建数据包
  CSPreJoinRoomPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  QString finalHostName =
      hostName.isEmpty() ? RoomManager::instance().hostName() : hostName;
  QString finalClientId =
      clientId.isEmpty() ? GlobalConfig::instance().clientId() : clientId;

  qstrncpy(pkt.roomName, finalRoomName.toUtf8().constData(),
           sizeof(pkt.roomName));
  qstrncpy(pkt.hostName, finalHostName.toUtf8().constData(),
           sizeof(pkt.hostName));
  qstrncpy(pkt.clientId, finalClientId.toUtf8().constData(),
           sizeof(pkt.clientId));
  qstrncpy(pkt.userName, finalUserName.toUtf8().constData(),
           sizeof(pkt.userName));
  const QString finalPassWord =
      passWord.isEmpty() ? RoomManager::instance().sendPassword() : passWord;
  qstrncpy(pkt.passWord, finalPassWord.toUtf8().constData(),
           sizeof(pkt.passWord));
  pkt.joinSource = static_cast<quint8>(joinSource);

  // 4. 树状日志记录
  QString sourceStr = (joinSource == RoomManager::War3Client)
                          ? "魔兽争霸3客户端"
                          : "平台客户端";
  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 📤 [身份申报] %1 发起 C_S_PREJOINROOM 请求").arg(callFrom),
      0);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🏠 房间: %1")
          .arg(finalRoomName.isEmpty() ? "(Empty)" : finalRoomName),
      1);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 👤 玩家: %1").arg(finalUserName), 1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🔐 密码: %1").arg(finalPassWord.isEmpty() ? "无" : "有"), 1);
  DebugHelper::recordTreeLog(logFile, QString("└─ 🕵 来源: %1").arg(sourceStr),
                             1, true);

  // 5. TCP 发送
  sendTcpPacket(PacketType::C_S_PREJOINROOM, &pkt, sizeof(pkt));
}

void NetworkManager::enqueueMatch(const QString &mode) {
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(
        this, [this, mode]() { enqueueMatch(mode); }, Qt::QueuedConnection);
    return;
  }

  const QString logFile = "match";
  if (m_registrationState != Registered || !m_tcpSocket ||
      m_tcpSocket->state() != QAbstractSocket::ConnectedState) {
    DebugHelper::recordTreeLog(logFile, "匹配入队失败：尚未连上控制服务器", 0,
                               true);
    emit matchCancelled(0, MATCH_CANCEL_NONE);
    return;
  }

  CSMatchEnqueuePacket pkt;
  memset(&pkt, 0, sizeof(pkt));
  qstrncpy(pkt.clientId,
           GlobalConfig::instance().clientId().toUtf8().constData(),
           sizeof(pkt.clientId));
  qstrncpy(pkt.userName,
           GlobalConfig::instance().userName().toUtf8().constData(),
           sizeof(pkt.userName));
  qstrncpy(pkt.mode, mode.trimmed().toUtf8().constData(), sizeof(pkt.mode));
  pkt.partyId = 0;
  sendTcpPacket(PacketType::C_S_MATCH_ENQUEUE, &pkt, sizeof(pkt));
  DebugHelper::recordTreeLog(
      logFile, QString("已发送匹配入队，模式 %1").arg(mode), 0, true);
}

void NetworkManager::cancelMatch() {
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(
        this, [this]() { cancelMatch(); }, Qt::QueuedConnection);
    return;
  }
  if (m_registrationState != Registered || !m_tcpSocket ||
      m_tcpSocket->state() != QAbstractSocket::ConnectedState) {
    return;
  }
  CSMatchCancelPacket pkt;
  memset(&pkt, 0, sizeof(pkt));
  qstrncpy(pkt.clientId,
           GlobalConfig::instance().clientId().toUtf8().constData(),
           sizeof(pkt.clientId));
  sendTcpPacket(PacketType::C_S_MATCH_CANCEL, &pkt, sizeof(pkt));
}

void NetworkManager::acceptMatch(int matchId, bool accept) {
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(
        this, [this, matchId, accept]() { acceptMatch(matchId, accept); },
        Qt::QueuedConnection);
    return;
  }
  if (m_registrationState != Registered || !m_tcpSocket ||
      m_tcpSocket->state() != QAbstractSocket::ConnectedState) {
    return;
  }
  CSMatchAcceptPacket pkt;
  memset(&pkt, 0, sizeof(pkt));
  qstrncpy(pkt.clientId,
           GlobalConfig::instance().clientId().toUtf8().constData(),
           sizeof(pkt.clientId));
  pkt.matchId = quint32(matchId);
  pkt.accept = accept ? 1 : 0;
  sendTcpPacket(PacketType::C_S_MATCH_ACCEPT, &pkt, sizeof(pkt));
}

void NetworkManager::sendReplaceSlot(const QString &userName,
                                     const QString &clientId) {
  const QString logFile = "replace_slot";

  // 1. 线程重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendReplaceSlot", Qt::QueuedConnection,
                              Q_ARG(QString, userName),
                              Q_ARG(QString, clientId));
    return;
  }

  // 2. 注册状态检查
  if (m_registrationState != Registered) {
    DebugHelper::recordTreeLog(
        logFile, "❌ [REPLACE] 拦截槽位替换请求: 客户端未注册", 0, true);
    return;
  }

  // 3. 构建专有的二进制数据包
  CSReplaceSlotPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  QString finalName =
      userName.isEmpty() ? GlobalConfig::instance().userName() : userName;
  QString finalId =
      clientId.isEmpty() ? GlobalConfig::instance().clientId() : clientId;

  qstrncpy(pkt.userName, finalName.toUtf8().constData(), sizeof(pkt.userName));
  qstrncpy(pkt.clientId, finalId.toUtf8().constData(), sizeof(pkt.clientId));

  // 4. 树状日志记录
  DebugHelper::recordTreeLog(logFile, "┌─ 🔄 [状态接管] 发起 C_S_REPLACE_SLOT",
                             0);
  DebugHelper::recordTreeLog(logFile, QString("├─ 👤 玩家: %1").arg(finalName),
                             1);
  DebugHelper::recordTreeLog(logFile, QString("├─ 🆔 客户端: %1").arg(finalId),
                             1);
  DebugHelper::recordTreeLog(
      logFile, "└─ 🚀 状态: 真实魔兽争霸3已进场，申请物理替换虚拟槽位", 0,
      true);

  // 5. TCP 发送
  sendTcpPacket(PacketType::C_S_REPLACE_SLOT, &pkt, sizeof(pkt));
}

void NetworkManager::sendDesignatedAction(quint8 actionId,
                                          const QString &userName,
                                          const QString &data,
                                          quint32 dataSize) {
  const QString logFile = "designated_action";

  // 1. 线程安全重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendDesignatedAction",
                              Qt::QueuedConnection, Q_ARG(quint8, actionId),
                              Q_ARG(QString, userName), Q_ARG(QString, data),
                              Q_ARG(quint32, dataSize));
    return;
  }

  // 2. 状态检查
  if (m_registrationState != Registered) {
    DebugHelper::recordTreeLog(
        logFile,
        "❌ 拦截动作上报: 客户端未注册，放弃发送 C_S_DESIGNATED_ACTION", 0,
        true);
    return;
  }

  // 3. 构建二进制数据包
  CSDesignatedActionPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  pkt.actionType = actionId;
  pkt.dataSize = dataSize;

  // 安全拷贝用户名 (32字节)
  QByteArray nameBytes = userName.toUtf8();
  qstrncpy(pkt.userName, nameBytes.constData(), sizeof(pkt.userName));

  // 安全拷贝指令内容 (64字节)
  QByteArray contentBytes = data.toUtf8();
  qstrncpy(pkt.data, contentBytes.constData(), sizeof(pkt.data));

  // 4. 树状日志记录
  QString actName =
      (actionId == 0x60) ? "CHAT" : (actionId == 0x6B ? "SYNC" : "OTHER");

  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 📡 [动作上报] 发起 C_S_DESIGNATED_ACTION | 玩家: %1")
          .arg(userName),
      0);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🆔 动作类型: 0x%1 [%2]")
          .arg(QString::number(actionId, 16).toUpper(), actName),
      1);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 📝 指令内容: %1").arg(data.isEmpty() ? "空" : data),
      1);
  DebugHelper::recordTreeLog(
      logFile, QString("└─ 📏 载荷大小: %1 bytes").arg(dataSize), 0, true);

  // 5. 执行物理发送
  sendTcpPacket(PacketType::C_S_DESIGNATED_ACTION, &pkt, sizeof(pkt));
}

void NetworkManager::sendLaunchProgress(int progress, quint16 stateCode,
                                        bool isError, const QString &userName,
                                        const QString &roomName) {
  // 1. 线程安全重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendLaunchProgress", Qt::QueuedConnection,
                              Q_ARG(int, progress), Q_ARG(quint16, stateCode),
                              Q_ARG(bool, isError), Q_ARG(QString, userName),
                              Q_ARG(QString, roomName));
    return;
  }

  const QString logFile = "launch_progress_local";

  if (isError) {
    // 如果是本人的启动过程出错
    QString myName = GlobalConfig::instance().userName();
    if (userName.isEmpty() || userName == myName) {
      RoomManager::instance().setIsLaunchFailed(true,
                                                "IPC Progress Error Reported");
    }
  }

  // 2. 启动状态检查
  if (!RoomManager::instance().isLaunching()) {
    DebugHelper::recordTreeLog(
        logFile, "❌ [发送拦截] 当前处于非启动状态，丢弃同步信号", 0, true);
    return;
  }

  // 判断是否为游戏启动进度码 (stateCode >= 500)
  if (stateCode >= 500) {
    DebugHelper::recordTreeLog(logFile,
                               QString("❌ [发送拦截] 当前不是游戏启动进度 "
                                       "(stateCode >= 500)，丢弃游戏进度"),
                               0, true);
    return;
  }

  // 3. 注册状态检查
  if (m_registrationState != Registered) {
    DebugHelper::recordTreeLog(
        logFile, "❌ [发送拦截] 客户端尚未注册，拦截同步信号", 0, true);
    return;
  }

  // 4. 构建数据包
  QString finalUserName =
      userName.isEmpty() ? GlobalConfig::instance().userName() : userName;
  QString finalRoomName =
      roomName.isEmpty() ? RoomManager::instance().roomName() : roomName;

  CSUpdateProgressPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  QString hostName = RoomManager::instance().hostName();
  QString clientId = GlobalConfig::instance().clientId();
  qstrncpy(pkt.clientId, clientId.toUtf8().constData(), sizeof(pkt.clientId));
  qstrncpy(pkt.hostName, hostName.toUtf8().constData(), sizeof(pkt.hostName));
  qstrncpy(pkt.roomName, finalRoomName.toUtf8().constData(),
           sizeof(pkt.roomName));
  qstrncpy(pkt.userName, finalUserName.toUtf8().constData(),
           sizeof(pkt.userName));

  pkt.progress = static_cast<quint8>(qBound(0, progress, 255));
  pkt.stateCode = stateCode;
  pkt.isError = isError ? 1 : 0;

  // 5. 树状日志记录
  QString title =
      isError ? "┌─ 🚨 [启动报错] 发起启动进度异常上报 (C_S_UPDATE_PROGRESS)"
              : "┌─ 📊 [进度同步] 发起游戏启动进度上报 (C_S_UPDATE_PROGRESS)";

  DebugHelper::recordTreeLog(logFile, title, 0);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 👤 玩家: %1 | 🏠 房间: %2")
          .arg(finalUserName.isEmpty() ? "(Empty)" : finalUserName,
               finalRoomName.isEmpty() ? "(Empty)" : finalRoomName),
      1);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 📈 进度: %1% | 🏷 状态码: %2 (0x%3)")
                                 .arg(pkt.progress)
                                 .arg(stateCode)
                                 .arg(stateCode, 4, 16, QLatin1Char('0'))
                                 .toUpper(),
                             1);
  DebugHelper::recordTreeLog(logFile,
                             QString("└─ 🎯 房主: %1 | 异常标记: %2")
                                 .arg(hostName.isEmpty() ? "(无)" : hostName,
                                      isError ? "true (异常)" : "false (正常)"),
                             0, true);

  // 6. 通过 TCP 发送到服务端
  sendTcpPacket(PacketType::C_S_UPDATE_PROGRESS, &pkt, sizeof(pkt));
}

void NetworkManager::sendMapLoadProgress(int progress, quint16 stateCode,
                                         bool isError, const QString &userName,
                                         const QString &roomName) {
  // 1. 线程安全重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendMapLoadProgress", Qt::QueuedConnection,
                              Q_ARG(int, progress), Q_ARG(quint16, stateCode),
                              Q_ARG(bool, isError), Q_ARG(QString, userName),
                              Q_ARG(QString, roomName));
    return;
  }

  const QString logFile = "mapload_progress_local";

  // 2. 启动状态检查
  if (!RoomManager::instance().isLaunching()) {
    DebugHelper::recordTreeLog(
        logFile, "❌ [发送拦截] 当前处于非启动状态，丢弃同步信号", 0, true);
    return;
  }

  // 判断是否为地图加载进度码 (stateCode < 500)
  if (stateCode < 500) {
    DebugHelper::recordTreeLog(logFile,
                               QString("❌ [发送拦截] 当前不是地图加载进度 "
                                       "(stateCode != 500)，丢弃地图进度"),
                               0, true);
    return;
  }

  // 3. 注册状态检查
  if (m_registrationState != Registered) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ [发送拦截] 客户端尚未注册，状态=%1，玩家=%2，房间=%3")
            .arg(static_cast<int>(m_registrationState))
            .arg(userName.isEmpty() ? "(空)" : userName,
                 roomName.isEmpty() ? "(空)" : roomName),
        0, true);
    return;
  }

  // 4. 构建数据包
  QString finalUserName =
      userName.isEmpty() ? GlobalConfig::instance().userName() : userName;
  QString finalRoomName =
      roomName.isEmpty() ? RoomManager::instance().roomName() : roomName;

  CSUpdateProgressPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  QString clientId = GlobalConfig::instance().clientId();
  QString hostName = RoomManager::instance().hostName();
  qstrncpy(pkt.clientId, clientId.toUtf8().constData(), sizeof(pkt.clientId));
  qstrncpy(pkt.hostName, hostName.toUtf8().constData(), sizeof(pkt.hostName));
  qstrncpy(pkt.roomName, finalRoomName.toUtf8().constData(),
           sizeof(pkt.roomName));
  qstrncpy(pkt.userName, finalUserName.toUtf8().constData(),
           sizeof(pkt.userName));

  pkt.progress = static_cast<quint8>(qBound(0, progress, 100));
  pkt.stateCode = stateCode;
  pkt.isError = isError ? 1 : 0;
  pkt.protectionCountdown = 0;

  // 5. 树状日志记录
  QString title =
      isError
          ? "┌─ 🚨 [地图加载报错] 发起异常中断上报 (C_S_UPDATE_PROGRESS)"
          : "┌─ 🗺 [地图进度同步] 发起地图加载进度上报 (C_S_UPDATE_PROGRESS)";

  DebugHelper::recordTreeLog(logFile, title, 0);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 👤 玩家: %1 | 🏠 房间: %2")
          .arg(finalUserName.isEmpty() ? "(Empty)" : finalUserName,
               finalRoomName.isEmpty() ? "(Empty)" : finalRoomName),
      1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 📈 加载进度: %1% | 🏷 状态码: %2 (0x%3)")
          .arg(pkt.progress)
          .arg(stateCode)
          .arg(stateCode, 4, 16, QLatin1Char('0'))
          .toUpper(),
      1);
  DebugHelper::recordTreeLog(logFile,
                             QString("└─ 🎯 房主: %1 | 异常标记: %2")
                                 .arg(hostName.isEmpty() ? "(无)" : hostName,
                                      isError ? "true (异常)" : "false (正常)"),
                             0, true);

  // 6. 通过 TCP 发送到服务端
  const quint64 sentBytes =
      sendTcpPacket(PacketType::C_S_UPDATE_PROGRESS, &pkt, sizeof(pkt));
  const bool sendSucceeded =
      sentBytes != static_cast<quint64>(-1) && sentBytes > 0;
  const QString sendResult = sentBytes == static_cast<quint64>(-1)
                                 ? "失败(-1)"
                                 : QString("%1 字节").arg(sentBytes);
  DebugHelper::recordTreeLog(
      logFile,
      QString("%1 [TCP发送] 玩家=%2 | ClientId=%3 | 房间=%4 | 房主=%5 | "
              "进度=%6%% | 状态码=%7")
          .arg(sendSucceeded ? "✅" : "❌",
               finalUserName.isEmpty() ? "(空)" : finalUserName,
               clientId.isEmpty() ? "(空)" : clientId,
               finalRoomName.isEmpty() ? "(空)" : finalRoomName,
               hostName.isEmpty() ? "(空)" : hostName)
          .arg(pkt.progress)
          .arg(pkt.stateCode),
      0, true);
  DebugHelper::recordTreeLog(
      logFile, QString("└─ TCP 写入结果: %1").arg(sendResult), 0, true);
}

void NetworkManager::sendHeroPickPreview(int heroIndex) {
  // 1. 跨线程重定向处理
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendHeroPickPreview", Qt::QueuedConnection,
                              Q_ARG(int, heroIndex));
    return;
  }

  const QString logFile = "hero_pick";

  // 2. 状态放宽校验：只要处于选人阶段或对局中即允许
  auto &game = GameManager::instance();
  auto &room = RoomManager::instance();
  bool isPickingOrGame =
      game.isHeroPicking() || game.isHeroWaiting() || room.isInGame();

  if (!isPickingOrGame) {
    DebugHelper::recordTreeLog(
        logFile, "[选人拦截] 当前没有有效对局，不发送预选请求", 0, true);
    return;
  }

  if (game.isHeroPickCompleted()) {
    DebugHelper::recordTreeLog(
        logFile, "[选人拦截] 已完成选择，不再发送预选请求", 0, true);
    return;
  }

  if (!game.isHeroAllowedForLocalPlayer(heroIndex)) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("[NM选人拦截] 预选阵营不匹配 | hero=%1 localTeam=%2 heroTeam=%3")
            .arg(heroIndex)
            .arg(game.getLocalPlayerTeam())
            .arg(game.getHeroTeam(heroIndex)),
        0, true);
    return;
  }

  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 🎭 [英雄预选] 触发预选指令 (PREVIEW) | 英雄 ID: %1")
          .arg(heroIndex),
      0);

  // 3. 构建载荷并推入 IPC 共享内存缓冲区
  HeroPickPayload payload;
  memset(&payload, 0, sizeof(payload));
  payload.heroIndex = static_cast<uint32_t>(heroIndex);

  bool ok = sendIpcBufferMessage(MSG_TYPE_HERO_PICK_PREVIEW, &payload,
                                 sizeof(payload));

  if (ok) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ✅ 成功写入 IPC 缓冲区并唤醒 DLL 响应", 0, true);
  } else {
    DebugHelper::recordTreeLog(
        logFile, "└─ ❌ 发送失败: IPC 缓冲区可能已满或共享内存未就绪", 0, true);
  }
}

void NetworkManager::sendHeroPickExecuted(int heroIndex) {
  // 1. 跨线程重定向处理
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendHeroPickExecuted",
                              Qt::QueuedConnection, Q_ARG(int, heroIndex));
    return;
  }

  const QString logFile = "hero_pick";

  // 2. 状态放宽校验：信任 QML 已经通过 isPlayerTurn 的判断
  auto &game = GameManager::instance();
  auto &room = RoomManager::instance();
  bool isPickingOrGame =
      game.isHeroPicking() || game.isHeroWaiting() || room.isInGame();

  if (!isPickingOrGame) {
    DebugHelper::recordTreeLog(
        logFile, "[选人拦截] 当前没有有效对局，不发送确认请求", 0, true);
    return;
  }

  // 选人阶段结束后（倒计时归零/号角吹响）完成标志会被统一置位，
  // 但 AP/NM 下没有英雄的玩家仍可随时进酒馆选人：此时交给 DLL
  // canLocalPlayerPickHeroNow 按模式与 K1 英雄句柄做最终判定。
  if (game.isHeroPickCompleted()) {
    if (game.isHeroPicking() || game.localPlayerHasHero()) {
      DebugHelper::recordTreeLog(
          logFile, "[选人拦截] 已完成选择，不再发送确认请求", 0, true);
      return;
    }
    DebugHelper::recordTreeLog(
        logFile,
        "[选人放行] 选人阶段已结束但本地玩家尚无英雄，交由 DLL 按模式判定", 0,
        true);
  }

  if (!game.isHeroAllowedForLocalPlayer(heroIndex)) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("[NM选人拦截] 确选阵营不匹配 | hero=%1 localTeam=%2 heroTeam=%3")
            .arg(heroIndex)
            .arg(game.getLocalPlayerTeam())
            .arg(game.getHeroTeam(heroIndex)),
        0, true);
    return;
  }

  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 🎯 [英雄确选] 触发最终选人指令 (EXECUTED) | 英雄 ID: %1")
          .arg(heroIndex),
      0);

  // 3. 构建载荷并推入 IPC 共享内存缓冲区
  HeroPickPayload payload;
  memset(&payload, 0, sizeof(payload));
  payload.heroIndex = static_cast<uint32_t>(heroIndex);

  bool ok = sendIpcBufferMessage(MSG_TYPE_HERO_PICK_EXECUTED, &payload,
                                 sizeof(payload));

  if (ok) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ✅ 成功写入 IPC 缓冲区并唤醒 DLL 锁定英雄", 0, true);
  } else {
    DebugHelper::recordTreeLog(
        logFile, "└─ ❌ 发送失败: IPC 缓冲区可能已满或共享内存未就绪", 0, true);
  }
}

bool NetworkManager::launcherRandomChatActionEnabled() const
{
#ifdef ENABLED_LAUNCHER_RANDOM_CHAT_ACTION
    return true;
#else
    return false;
#endif
}

quint32 NetworkManager::resolveInGameChatRecipient(const QString &target) const
{
    const QString t = target.trimmed();
    if (t.isEmpty()
        || t == QStringLiteral("__anyone__")
        || t == QStringLiteral("任何人")
        || t.compare(QStringLiteral("anyone"), Qt::CaseInsensitive) == 0
        || t.compare(QStringLiteral("all"), Qt::CaseInsensitive) == 0) {
        return 0; // 任何人
    }
    if (t == QStringLiteral("__allies__")
        || t == QStringLiteral("盟军")
        || t.compare(QStringLiteral("allies"), Qt::CaseInsensitive) == 0
        || t.compare(QStringLiteral("ally"), Qt::CaseInsensitive) == 0) {
        return 1; // 盟军
    }
    if (t == QStringLiteral("__observers__")
        || t == QStringLiteral("观察者")
        || t.compare(QStringLiteral("observers"), Qt::CaseInsensitive) == 0
        || t.compare(QStringLiteral("observer"), Qt::CaseInsensitive) == 0) {
        return 2; // 观察者
    }

    // 玩家名 → 逻辑楼层 → 与 Fn 喊话相同的私聊 recipient
    // 注意：不可用变量名 slots（Qt 宏）
    RoomManager &room = RoomManager::instance();
    const QVariantList gameSlots = room.getGameSlots();
    for (int i = 0; i < gameSlots.size(); ++i) {
        const QVariantMap slotMap = gameSlots.at(i).toMap();
        const int pid = slotMap.value(QStringLiteral("pid")).toInt();
        if (pid <= 0)
            continue;
        const QString name = room.getPlayerName(pid);
        if (name.isEmpty() || name.compare(t, Qt::CaseInsensitive) != 0)
            continue;
        const int floor = room.getPlayerSlot(pid);
        if (floor <= 0)
            break;
        // 与 war3hook.cpp Shout 一致：楼层 n → (n<=5 ? n+3 : n+4)；10 楼 = 0xE
        if (floor == 10)
            return 0x0Eu;
        return static_cast<quint32>((floor <= 5) ? (floor + 3) : (floor + 4));
    }
    return 0;
}

bool NetworkManager::sendInGameChat(const QString &message, const QString &target)
{
    const QString logFile = QStringLiteral("ingame_chat_sync");
    const QString text = message.trimmed();
    if (text.isEmpty())
        return false;

    if (thread() != QThread::currentThread()) {
        QMetaObject::invokeMethod(this, "sendInGameChat", Qt::QueuedConnection,
                                  Q_ARG(QString, text),
                                  Q_ARG(QString, target));
        return true;
    }

    InGameChatPayload payload;
    memset(&payload, 0, sizeof(payload));
    // GENERAL → 游戏线程 chatSendGeneral；ACTION(-random) → 0x60
    payload.injectMode = INGAME_CHAT_INJECT_GENERAL;
    payload.recipient = static_cast<uint8_t>(resolveInGameChatRecipient(target));

    const QString mode = RoomManager::instance().effectiveMode().trimmed().toUpper();
    const bool isApOrNm = mode.startsWith(QStringLiteral("AP")) || mode.startsWith(QStringLiteral("NM"))
            || mode.isEmpty();
    const QString low = text.toLower();

    // AP/NM：-random|/random 走 0x60 动作包（与 AiControl pickRandom 一致）
    if (isApOrNm
        && (low == QLatin1String("-random") || low == QLatin1String("/random"))) {
        payload.injectMode = INGAME_CHAT_INJECT_ACTION;
        qstrncpy(payload.message, "-random", sizeof(payload.message) - 1);
    }

    const QByteArray utf8 = text.toUtf8();
    qstrncpy(payload.message, utf8.constData(), sizeof(payload.message) - 1);

    const bool ok = sendIpcBufferMessage(MSG_TYPE_INGAME_CHAT_TO_GAME, &payload, sizeof(payload));
    DebugHelper::recordTreeLog(
                logFile,
                QStringLiteral("┌─ 💬 [Launcher→游戏] \"%1\" | target=%2 | recipient=0x%3 | mode=%4 | tag=%5 | ok=%6")
                    .arg(text,
                         target.isEmpty() ? QStringLiteral("任何人") : target,
                         QString::number(payload.recipient, 16).toUpper(),
                         RoomManager::instance().effectiveMode())
                    .arg(payload.injectMode == INGAME_CHAT_INJECT_ACTION
                         ? QStringLiteral("ACTION")
                         : QStringLiteral("GENERAL"))
                    .arg(ok ? QStringLiteral("是") : QStringLiteral("否")),
                0, true);
    return ok;
}

void NetworkManager::sendCheckCRCMessage(const QString &crcHex) {
  const QString logFile = "map_crc";

  // 1. 线程重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendCheckCRCMessage", Qt::QueuedConnection,
                              Q_ARG(QString, crcHex));
    return;
  }

  // 2. 状态检查
  if (m_registrationState != Registered) {
    DebugHelper::recordTreeLog(
        logFile, "❌ 拦截 CRC 校验: 客户端未注册，无法发送 C_S_CHECKMAPCRC", 0,
        true);
    emit unregisteredStateDetected();
    return;
  }

  // 3. 构建数据包
  CSCheckMapCRCPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  qstrncpy(pkt.crcHex, crcHex.toUtf8().constData(), sizeof(pkt.crcHex));

  // 4. 树状日志记录
  DebugHelper::recordTreeLog(
      logFile, "┌─ 🛡 [地图校验] 发起 C_S_CHECKMAPCRC (UDP 模式)", 0);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 🔑 校验码 (CRC Hex): %1")
                                 .arg(crcHex.isEmpty() ? "空" : crcHex),
                             1);
  DebugHelper::recordTreeLog(logFile, "└─ 🚀 校验数据报已提交至 UDP 传输层", 0,
                             true);

  // 5. 执行物理发送
  sendUdpPacket(PacketType::C_S_CHECKMAPCRC, &pkt, sizeof(pkt));
}

void NetworkManager::sendStartWar3(const QString &roomName) {
  const QString logFile = "start_war3";

  // 1. 线程重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendStartWar3", Qt::QueuedConnection,
                              Q_ARG(QString, roomName));
    return;
  }

  // 2. 状态检查
  if (m_registrationState != Registered) {
    DebugHelper::recordTreeLog(
        logFile, "❌ 拦截启动申请: 客户端未注册，无法发起 War3 准入申请", 0,
        true);
    emit unregisteredStateDetected();
    return;
  }

  // 3. 基础参数校验
  if (roomName.isEmpty()) {
    DebugHelper::recordTreeLog(
        logFile, "⚠ 拦截启动申请: 目标房间名为空，放弃发送准入请求", 0, true);
    return;
  }

  // 4. 构建数据包
  CSStartWar3Packet pkt;
  memset(&pkt, 0, sizeof(pkt));

  const QString &clientId = GlobalConfig::instance().clientId();
  const QString &userName = GlobalConfig::instance().userName();

  qstrncpy(pkt.clientId, clientId.toUtf8().constData(), sizeof(pkt.clientId));
  qstrncpy(pkt.userName, userName.toUtf8().constData(), sizeof(pkt.userName));
  qstrncpy(pkt.roomName, roomName.toUtf8().constData(), sizeof(pkt.roomName));

  // 5. 树状日志记录
  DebugHelper::recordTreeLog(
      logFile, "┌─ ⚔ [游戏启动] 发起 War3 准入申请 (C_S_START_WAR3 via TCP)",
      0);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 🏠 目标房间: %1").arg(roomName), 1);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 👤 玩家名称: %1").arg(userName), 1);
  DebugHelper::recordTreeLog(
      logFile, QString("└─ 🆔 客户端ID: %1").arg(clientId), 0, true);

  // 6. 执行 TCP 发送
  sendTcpPacket(PacketType::C_S_START_WAR3, &pkt, sizeof(pkt));
}

void NetworkManager::sendTranslatedMessage(quint32 pid, quint32 flag,
                                           quint32 extraScope,
                                           const QString &translatedMessage) {
  // 1. 线程重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "sendTranslatedMessage",
                              Qt::QueuedConnection, Q_ARG(quint32, pid),
                              Q_ARG(quint32, flag), Q_ARG(quint32, extraScope),
                              Q_ARG(QString, translatedMessage));
    return;
  }

  const QString logFile = "chat_translate";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 📤 [TCP] 准备向服务器同步译文 (C_S_TRANSLATED_MESSAGE)", 0);

  // 2. 状态检查
  if (m_registrationState != Registered) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ❌ 发送失败: 客户端未注册到服务器，拦截同步请求", 0, true);
    emit unregisteredStateDetected();
    return;
  }

  // 3. 基础参数校验
  if (translatedMessage.isEmpty()) {
    DebugHelper::recordTreeLog(logFile, "└─ ⚠️ 发送中止: 译文内容为空", 0, true);
    return;
  }

  // 4. 构建数据包
  CSTranslatedMessagePacket pkt;
  memset(&pkt, 0, sizeof(pkt));
  pkt.pid = pid;
  pkt.flag = flag;
  pkt.extraScope = extraScope;

  QByteArray ba = translatedMessage.toUtf8();
  qstrncpy(pkt.message, ba.constData(), sizeof(pkt.message));

  // 5. 树状详细字段展开
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 👤 来源 PID: %1 | 标识: 0x%2 | 广播范围: %3")
          .arg(pid)
          .arg(flag, 0, 16)
          .arg(extraScope),
      1);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 📝 译文内容: %1").arg(translatedMessage), 1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 📦 封包详情: 指令=0x25 | 载荷长度=%1 字节").arg(ba.size()),
      1);

  // 6. 执行 TCP 发送
  sendTcpPacket(PacketType::C_S_TRANSLATED_MESSAGE, &pkt, sizeof(pkt));

  DebugHelper::recordTreeLog(logFile, "└─ ✅ 译文数据包已物理写入网络缓冲区", 0,
                             true);
}

// ==================== 接收与处理 ====================

void NetworkManager::onTcpConnected() {
  const QString logFile = "server_change";
  DebugHelper::recordTreeLog(logFile, "┌─ 🎊 [TCP 握手成功]", 0);

  if (m_tcpReconnectTimer) {
    m_tcpReconnectTimer->stop();
  }
  m_remoteHostClosedRetryCount.store(0, std::memory_order_relaxed);
  m_tcpLastPongTime.store(QDateTime::currentMSecsSinceEpoch());
  m_tcpConsecutiveFailures.store(0);
  pingServerByTcp();
  m_sessionId = 0;

  if (m_isConnectionReportedBroken.load(std::memory_order_relaxed)) {
    m_isConnectionReportedBroken.store(false, std::memory_order_relaxed);
    DebugHelper::recordTreeLog(
        logFile, "💚 [网络恢复] 已成功重新连上服务器，解除静默状态", 0, true);
    if (!m_roomServerSwitchPending) {
      emit RoomManager::instance().showMessage(
          tr("网络已恢复，成功连接至服务器！"), 1, false);
    }
  }

  DebugHelper::recordTreeLog(
      logFile, "├─ 🔐 发起全新身份准入申请 (registerToServer)", 1);
  if (m_registrationState != Registered) {
    registerToServer();
  }

  m_tcpHeartbeatTimer->start();
  DebugHelper::recordTreeLog(logFile, "└─ ✅ TCP 链路就绪", 0, true);
  emit networkConnectionStateChanged(true);
}

void NetworkManager::onTcpDisconnected() {
  const QString logFile = "server_change";

  DebugHelper::recordTreeLog(
      logFile, "┌─ ❌ [TCP] 物理链路已断开 (onTcpDisconnected)", 0);
  DebugHelper::recordTreeLog(logFile, "├─ 🛑 TCP 心跳定时器已停用", 1);

  m_registrationState = Unregistered;
  m_tcpHeartbeatTimer->stop();

  // QTimer::singleShot(3000, this, &NetworkManager::connectToTcpServer);
  if (m_tcpReconnectTimer && !m_tcpReconnectTimer->isActive()) {
    m_tcpReconnectTimer->start(3000);
  }
  DebugHelper::recordTreeLog(
      logFile, "└─ ❌ TCP 链路断开，安排 3 秒后发起静默重连", 0, true);
  emit networkConnectionStateChanged(false);

  if (m_remoteHostClosedRetryCount.load(std::memory_order_relaxed) >= 15) {
    emit networkDisconnected();
  }
}

void NetworkManager::onTcpError(QAbstractSocket::SocketError socketError) {
  const QString logFile = "server_change";
  QString errDesc = m_tcpSocket ? m_tcpSocket->errorString() : "Unknown Error";

  DebugHelper::recordTreeLog(logFile,
                             "┌─ ❌ [Error] TCP 控制链路发生套接字故障", 0);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 错误枚举代码: %1").arg(socketError), 1);
  DebugHelper::recordTreeLog(
      logFile, QString("└─ 具体错误描述: %1").arg(errDesc), 0, true);

  if (socketError == QAbstractSocket::OperationError) {
    DebugHelper::recordTreeLog(logFile, "└─ ℹ 主动操作引发的错误，跳过弹窗", 0,
                               true);
    return;
  }

  if (m_tcpReconnectTimer) {
    if (socketError == QAbstractSocket::ConnectionRefusedError) {
      m_tcpReconnectTimer->start(1000);
      DebugHelper::recordTreeLog(logFile,
                                 "🔄 [TCP自动恢复] 目标拒绝连接，安排 1 "
                                 "秒后重试；服务恢复后将自动重新连接",
                                 0, true);
    } else if (!m_tcpReconnectTimer->isActive()) {
      m_tcpReconnectTimer->start(3000);
      DebugHelper::recordTreeLog(
          logFile, "🔄 [TCP自动恢复] 连接异常，安排 3 秒后重试", 0, true);
    }
  }

  emit networkConnectionStateChanged(false);

  // 1. 如果已经报备过，保持静默
  if (m_isConnectionReportedBroken.load(std::memory_order_relaxed)) {
    DebugHelper::recordTreeLog(
        logFile, "ℹ [静默重连] 当前处于重连锁定状态，跳过界面弹窗", 0, true);
    return;
  }

  // 2. 针对 RemoteHostClosedError 进行 15 次原子累加
  if (socketError == QAbstractSocket::RemoteHostClosedError) {
    int currentCount = ++m_remoteHostClosedRetryCount;
    DebugHelper::recordTreeLog(
        logFile,
        QString("ℹ [RemoteHostClosed] 远端中断累计: %1/15 次")
            .arg(currentCount),
        0, true);

    // 未满 15 次：直接 return 保持静默，不上锁，允许下一次继续重试与累加！
    if (currentCount < 15) {
      return;
    }

    DebugHelper::recordTreeLog(
        logFile, "🚨 [重试耗尽] 连续 15 次重连失败，正式触发界面报警！", 0,
        true);
  } else {
    // 其他错误（如 ConnectionRefused）清零计数器，直接报警
    m_remoteHostClosedRetryCount.store(0, std::memory_order_relaxed);
  }

  // 3. 满 15 次或严重错误：正式上锁并弹窗
  m_isConnectionReportedBroken.store(true, std::memory_order_relaxed);

  QString message;
  switch (socketError) {
  case QAbstractSocket::RemoteHostClosedError:
    message = tr("连接已中断，尝试重新连接服务器失败 (已尝试15次)...");
    break;
  case QAbstractSocket::ConnectionRefusedError:
    message = tr("无法连接服务器：目标服务器拒绝连接，节点可能未开启或维护中");
    break;
  case QAbstractSocket::HostNotFoundError:
    message = tr("无法连接服务器：未找到服务器地址，请检查节点配置或网络连接");
    break;
  case QAbstractSocket::SocketTimeoutError:
    message = tr("连接服务器超时，请检查您的网络是否正常");
    break;
  case QAbstractSocket::NetworkError:
    message = tr("网络不可达，请检查本地网络连接");
    break;
  default:
    message = tr("无法连接到服务器 (%1)").arg(errDesc);
    break;
  }

  emit registrationStatus(false, message);
  emit RoomManager::instance().showMessage(message, 3, false);
}

void NetworkManager::onTcpReadyRead() {
  const QString logFile = "tcp_recv";

  while (m_tcpSocket->bytesAvailable() > 0) {

    // 1. 检查头部是否完整
    if (m_tcpSocket->bytesAvailable() <
        static_cast<qint64>(sizeof(PacketHeader)))
      return;

    // 2. 预读头部，获取 payload 长度
    PacketHeader header;
    m_tcpSocket->peek(reinterpret_cast<char *>(&header), sizeof(PacketHeader));

    // 3. 校验魔数
    if (header.magic != PROTOCOL_MAGIC) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("❌ [TCP 致命] 协议头魔数不匹配 (0x%1 != 0x%2)，强制断开")
              .arg(header.magic, 0, 16)
              .arg(PROTOCOL_MAGIC, 0, 16),
          0, true);
      m_tcpSocket->disconnectFromHost();
      return;
    }

    // 4. 等待完整包
    qint64 totalPacketSize = sizeof(PacketHeader) + header.payloadLen;
    if (m_tcpSocket->bytesAvailable() < totalPacketSize) {
      return; // 等待更多数据到达
    }

    // 5. 完整读取数据包
    QByteArray data = m_tcpSocket->read(totalPacketSize);

    // 6. TCP 安全签名校验
    PacketHeader *pRawHeader = reinterpret_cast<PacketHeader *>(data.data());
    PacketType type = static_cast<PacketType>(header.command);

    // 心跳包快速路径
    if (type == S_C_PONG && pRawHeader->sessionId == 0) {
      m_tcpLastPongTime.store(QDateTime::currentMSecsSinceEpoch());
      m_tcpConsecutiveFailures.store(0);
      DebugHelper::recordTreeLog(
          logFile, "📥 [TCP] 收到 Pong (心跳回包 S_C_PONG)", 0, true);
      continue; // 不能 return：同一次读到的后续粘包要继续处理
    }

    char receivedSign[16];
    memcpy(receivedSign, pRawHeader->signature, 16);
    memset(pRawHeader->signature, 0, 16);

    // 使用客户端 Secret 重新计算 Hash
    QByteArray secret = GlobalConfig::instance().appSecret();
    QByteArray signSource = data + secret;
    QByteArray expectedHash =
        QCryptographicHash::hash(signSource, QCryptographicHash::Sha256);

    // 比对签名
    if (memcmp(receivedSign, expectedHash.constData(), 16) != 0) {
      DebugHelper::recordTreeLog(
          logFile, "⚠ [TCP安全拦截] 服务端 SHA256 签名校验失败，强制断开连接！",
          0, true);
      m_tcpSocket->disconnectFromHost();
      return;
    }

    // 7. 执行 CRC 校验
    quint16 recvChecksum = pRawHeader->checksum;
    pRawHeader->checksum = 0;
    if (calculateCRC16(data) != recvChecksum) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("❌ [TCP] 报文 CRC16 校验失败 (Recv: 0x%1)，已丢弃")
              .arg(recvChecksum, 4, 16, QLatin1Char('0'))
              .toUpper(),
          0, true);
      continue;
    }

    const char *payload = data.constData() + sizeof(PacketHeader);

    // 8. 分发指令业务
    switch (type) {
    case S_C_REGISTER: {
      if (header.payloadLen >= sizeof(SCRegisterPacket)) {
        handleRegisterResponse(
            reinterpret_cast<const SCRegisterPacket *>(payload));
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] 收到 S_C_REGISTER 但载荷长度不足", 1, true);
      }
      break;
    }

    case S_C_UNREGISTER: {
      DebugHelper::recordTreeLog(
          logFile, "📥 [TCP] 收到服务端注销确认 (S_C_UNREGISTER)", 0, true);
      break;
    }

    case S_C_GAME_PING_LIST: {
      handleGamePingListResponse(payload, header.payloadLen);
      break;
    }

    case S_C_READY_LIST: {
      handleReadyListResponse(payload, header.payloadLen);
      break;
    }

    case S_C_PREJOINROOM: {
      if (header.payloadLen >= kSCPreJoinRoomPacketBaseSize) {
        handlePreJoinRoomResponse(
            reinterpret_cast<const SCPreJoinRoomPacket *>(payload),
            header.payloadLen);
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_PREJOINROOM 载荷长度不足，丢弃", 1, true);
      }
      break;
    }

    case S_C_START_WAR3: {
      if (header.payloadLen >= sizeof(SCStartWar3Packet)) {
        handleStartWar3Response(payload, header.payloadLen);
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_START_WAR3 载荷长度不足，丢弃", 1, true);
      }
      break;
    }

    case S_C_UPDATE_PROGRESS: {
      if (header.payloadLen >= sizeof(SCUpdateProgressPacket)) {
        handleUpdateProgressResponse(
            reinterpret_cast<const SCUpdateProgressPacket *>(payload));
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_UPDATE_PROGRESS 载荷长度不足，丢弃", 1,
            true);
      }
      break;
    }

    case S_C_DESIGNATED_ACTION: {
      if (header.payloadLen >= sizeof(SCDesignatedActionPacket)) {
        handleDesignatedActionReceived(
            reinterpret_cast<const SCDesignatedActionPacket *>(payload));
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_DESIGNATED_ACTION 载荷长度不足，丢弃", 1,
            true);
      }
      break;
    }

    case S_C_MAPCOMMAND_ACTION: {
      if (header.payloadLen >= sizeof(SCSendSyncMapCommandPacket)) {
        handleMapCommandActionReceived(
            reinterpret_cast<const SCSendSyncMapCommandPacket *>(payload));
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_MAPCOMMAND_ACTION 载荷长度不足，丢弃", 1,
            true);
      }
      break;
    }

    case S_C_REPORT_BOT_INFO: {
      // if (header.payloadLen >= sizeof(SCReportBotInfoPacket)) {
      //     handleReportBotInfoResponse(reinterpret_cast<const
      //     SCReportBotInfoPacket*>(payload));
      // }
      if (header.payloadLen >= offsetof(SCReportBotInfoPacket, serverName)) {
        handleReportBotInfoResponse(
            reinterpret_cast<const SCReportBotInfoPacket *>(payload),
            header.payloadLen);
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_REPORT_BOT_INFO 载荷长度不足，丢弃", 1,
            true);
      }
      break;
    }

    case S_C_MESSAGE: {
      if (header.payloadLen >= kSCMessagePacketBaseSize) {
        handleMessageResponse(
            reinterpret_cast<const SCMessagePacket *>(payload),
            header.payloadLen);
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_MESSAGE 载荷长度不足，丢弃", 1, true);
      }
      break;
    }

    case S_C_CUSTOM_UI_MESSAGE: {
      if (header.payloadLen >= sizeof(SCCustomUIMessagePacket)) {
        handleCustomUIMessageResponse(
            reinterpret_cast<const SCCustomUIMessagePacket *>(payload));
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_CUSTOM_UI_MESSAGE 载荷长度不足，丢弃", 1,
            true);
      }
      break;
    }

    case S_C_ERROR: {
      if (header.payloadLen >= kSCMessagePacketBaseSize) {
        handleErrorResponse(reinterpret_cast<const SCMessagePacket *>(payload),
                            header.payloadLen);
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_ERROR 载荷长度不足，丢弃", 1, true);
      }
      break;
    }

    case S_C_COMMAND: {
      if (header.payloadLen >= kSCCommandPacketBaseSize) {
        handleCommandResponse(
            reinterpret_cast<const SCCommandPacket *>(payload),
            header.payloadLen);
      } else {
        DebugHelper::recordTreeLog(
            logFile, "❌ [TCP] S_C_COMMAND 载荷长度不足，丢弃", 1, true);
      }
      break;
    }

    case S_C_MATCH_STATUS: {
      if (header.payloadLen >= sizeof(SCMatchStatusPacket)) {
        const SCMatchStatusPacket *pkt =
            reinterpret_cast<const SCMatchStatusPacket *>(payload);
        emit matchStatus(int(pkt->elapsedSec), int(pkt->searchRadius),
                         int(pkt->score));
      }
      break;
    }

    case S_C_MATCH_FOUND: {
      if (header.payloadLen >= sizeof(SCMatchFoundPacket)) {
        const SCMatchFoundPacket *pkt =
            reinterpret_cast<const SCMatchFoundPacket *>(payload);
        QStringList names;
        const int count = qMin(int(pkt->playerCount), 10);
        for (int i = 0; i < count; ++i) {
          const QString name =
              QString::fromUtf8(pkt->players[i].userName,
                                int(strnlen(pkt->players[i].userName,
                                            sizeof(pkt->players[i].userName))))
                  .trimmed();
          if (!name.isEmpty()) {
            names.append(name);
          }
        }
        const quint32 nowSec = quint32(QDateTime::currentSecsSinceEpoch());
        int remain = int(pkt->acceptDeadlineUnix > nowSec
                             ? pkt->acceptDeadlineUnix - nowSec
                             : 20);
        const QString mode =
            QString::fromUtf8(pkt->mode,
                              int(strnlen(pkt->mode, sizeof(pkt->mode))))
                .trimmed();
        emit matchFound(int(pkt->matchId), mode,
                        names.join(QStringLiteral("、")), remain);
      }
      break;
    }

    case S_C_MATCH_ASSIGN: {
      if (header.payloadLen >= sizeof(SCMatchAssignPacket)) {
        const SCMatchAssignPacket *pkt =
            reinterpret_cast<const SCMatchAssignPacket *>(payload);
        auto field = [](const char *src, int size) {
          return QString::fromUtf8(src, int(strnlen(src, size))).trimmed();
        };
        emit matchAssigned(field(pkt->roomName, sizeof(pkt->roomName)),
                           field(pkt->password, sizeof(pkt->password)),
                           field(pkt->hostAddress, sizeof(pkt->hostAddress)),
                           int(pkt->hostPort),
                           field(pkt->mode, sizeof(pkt->mode)));
      }
      break;
    }

    case S_C_MATCH_CANCELLED: {
      if (header.payloadLen >= sizeof(SCMatchCancelledPacket)) {
        const SCMatchCancelledPacket *pkt =
            reinterpret_cast<const SCMatchCancelledPacket *>(payload);
        emit matchCancelled(int(pkt->matchId), int(pkt->reason));
      }
      break;
    }

    // 接收与分发天梯比赛结算包，支持 MVP/SVP/弃赛状态
    case S_C_MATCH_RESULT: {
      if (header.payloadLen >= sizeof(SCMatchResultPacket)) {
        const SCMatchResultPacket *pkt =
            reinterpret_cast<const SCMatchResultPacket *>(payload);
        QVariantList playersList;
        const int count = qMin(int(pkt->playerCount), 10);
        for (int i = 0; i < count; ++i) {
          const MatchPlayerResultWire &wire = pkt->players[i];
          QVariantMap pMap;
          pMap["userName"]   = QString::fromUtf8(wire.userName, int(strnlen(wire.userName, sizeof(wire.userName)))).trimmed();
          pMap["clientId"]   = QString::fromUtf8(wire.clientId, int(strnlen(wire.clientId, sizeof(wire.clientId)))).trimmed();
          pMap["heroCode"]   = QString::fromUtf8(wire.heroCode, int(strnlen(wire.heroCode, sizeof(wire.heroCode)))).trimmed();
          pMap["oldScore"]   = int(wire.oldScore);
          pMap["deltaScore"] = int(wire.deltaScore);
          pMap["newScore"]   = int(wire.newScore);
          pMap["team"]       = int(wire.team);
          pMap["slot"]       = int(wire.slot);
          pMap["kills"]      = int(wire.kills);
          pMap["deaths"]     = int(wire.deaths);
          pMap["assists"]    = int(wire.assists);
          pMap["lastHits"]   = int(wire.lastHits);
          pMap["denies"]     = int(wire.denies);
          pMap["isWinner"]   = bool(wire.isWinner);
          pMap["isMvp"]      = bool(wire.isMvp);
          pMap["isAbandon"]  = bool(wire.isAbandon);
          pMap["isSvp"]      = bool(wire.isSvp);
          playersList.append(pMap);
        }
        emit matchResultReceived(int(pkt->matchId), int(pkt->winnerTeam), int(pkt->durationSec), playersList);
      }
      break;
    }

    default:
      DebugHelper::recordTreeLog(
          logFile,
          QString("⚠ [TCP] 收到未知或未处理的数据包类型: 0x%1 (%2)")
              .arg(header.command, 2, 16, QLatin1Char('0'))
              .toUpper()
              .arg(header.command),
          0, true);
      break;
    }
  }
}

void NetworkManager::onTcpStateChanged(
    QAbstractSocket::SocketState socketState) {
  QString stateStr;
  bool isConnected = false;

  switch (socketState) {
  case QAbstractSocket::UnconnectedState:
    stateStr = "Unconnected (已断开/未连接)";
    isConnected = false;
    break;
  case QAbstractSocket::HostLookupState:
    stateStr = "HostLookup (正在解析服务器地址...)";
    break;
  case QAbstractSocket::ConnectingState:
    stateStr = "Connecting (正在建立 TCP 握手...)";
    break;
  case QAbstractSocket::ConnectedState:
    stateStr = "Connected (✅ 物理链路已就绪)";
    isConnected = true;
    break;
  case QAbstractSocket::BoundState:
    stateStr = "Bound (本地端口已绑定)";
    break;
  case QAbstractSocket::ClosingState:
    stateStr = "Closing (正在关闭连接...)";
    isConnected = false;
    break;
  default:
    stateStr = QString("Unknown (%1)").arg(static_cast<int>(socketState));
    break;
  }

  const QString logFile = "server_change";
  DebugHelper::recordTreeLog(
      logFile, QString("┌─ 🔌 [TCP 状态监测] 状态变更 -> %1").arg(stateStr), 0);

  emit tcpStatusChanged(isConnected, stateStr);

  if (socketState == QAbstractSocket::UnconnectedState &&
      m_registrationState == Registered) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ⚠ 检测到物理链路断开，业务状态自动回滚至 Unregistered", 0,
        true);
  } else {
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ 状态枚举码: %1").arg(static_cast<int>(socketState)), 0,
        true);
  }
}

void NetworkManager::onGameSocketReadyRead() {
  if (!m_gameSocket)
    return;
  while (m_gameSocket->hasPendingDatagrams()) {
    QByteArray datagram;
    datagram.resize(m_gameSocket->pendingDatagramSize());
    m_gameSocket->readDatagram(datagram.data(), datagram.size());
  }
}

void NetworkManager::onPublicSocketReadyRead() {
  if (!m_publicSocket)
    return;

  while (m_publicSocket->hasPendingDatagrams()) {
    QNetworkDatagram datagram = m_publicSocket->receiveDatagram();
    m_totalBytesReceived += datagram.data().size();
    m_totalPacketsReceived++;
    handleIncomingDatagram(datagram);
  }
}

void NetworkManager::onTranslationFinished(quint32 msgId, quint32 pid,
                                           quint32 flag, quint32 extraScope,
                                           quint32 direction,
                                           QString originalMessage,
                                           QString translatedMessage,
                                           QString language) {
  const QString logFile = "chat_translate";

  DebugHelper::recordTreeLog(logFile,
                             QString("┌─ 🔔 [任务完成] ID: %1 | 目标语言: %2")
                                 .arg(msgId)
                                 .arg(language),
                             0);

  // 如果翻译失败则回退原文
  QString standardTranslated = translatedMessage;
  bool isFallback = false;
  if (standardTranslated.isEmpty()) {
    standardTranslated = originalMessage;
    isFallback = true;
  }

  // 生成唯一标识符标签 (|c + AARRGGBB + 空格 + |r)
  QString hexId = QString("%1").arg(msgId, 8, 16, QChar('0')).toUpper();
  QString tag = QString("|c%1 |r").arg(hexId);

  // 生成带标签的译文
  QString taggedMessage = tag + standardTranslated;
  QString dirStr = (direction == 1) ? "Outgoing (发送)" : "Incoming (接收)";
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 🚩 状态: %1 | 来自 PID: %2").arg(dirStr).arg(pid),
      1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🛠 协议: Flag=0x%1 | Scope=0x%2")
          .arg(QString::number(flag, 16).toUpper(),
               QString::number(extraScope, 16).toUpper()),
      1);

  if (isFallback) {
    DebugHelper::recordTreeLog(logFile,
                               "├─ ⚠ 策略: 翻译结果为空，已自动回退至原文", 1);
  }

  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 📝 原文: %1").arg(originalMessage), 1);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ ⚙ 译文: %1").arg(standardTranslated), 1);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 🏷 最终: %1").arg(taggedMessage), 1);

  TranslatedResultPayload payload;
  memset(&payload, 0, sizeof(payload));

  payload.msgId = msgId;
  payload.pid = pid;
  payload.flag = flag;
  payload.extraScope = extraScope;
  payload.direction = direction;

  QByteArray srcBa = originalMessage.toUtf8();
  QByteArray dstBa = standardTranslated.toUtf8();
  QByteArray tagBa = taggedMessage.toUtf8();

  qstrncpy(payload.originalMessage, srcBa.constData(),
           sizeof(payload.originalMessage));
  qstrncpy(payload.translatedMessage, dstBa.constData(),
           sizeof(payload.translatedMessage));
  qstrncpy(payload.taggedMessage, tagBa.constData(),
           sizeof(payload.taggedMessage));

  IpcManager::instance().sendIpcBufferMessage(MSG_TYPE_TRANSLATE_RESPONSE,
                                              &payload, sizeof(payload));

  DebugHelper::recordTreeLog(
      logFile,
      QString("└─ 🚀 译文(ID:%1) 复合载荷已推送到 IPC 队列").arg(msgId), 0,
      true);
}

void NetworkManager::handleIncomingDatagram(const QNetworkDatagram &datagram) {
  const QString logFile = "udp_recv";

  QByteArray data = datagram.data();
  QHostAddress sender = datagram.senderAddress();
  quint16 port = datagram.senderPort();

  // 0. STUN / TURN NAT 穿透协议分发
  if (isSTUNResponse(data)) {
    DebugHelper::recordTreeLog(
        logFile, "┌─ ⚙ [UDP 分发决策] 检测到 NAT 穿透响应报文", 0);

    if (isTURNResponse(data)) {
      // TURN 分支
      DebugHelper::recordTreeLog(
          logFile, "├─ 🔄 协议细分: TURN (中继分配 / Relay Allocation)", 1);
      DebugHelper::recordTreeLog(
          logFile, "└─ 🚀 执行动作: 内部接管处理 (handleTURNResponse)", 0,
          true);

      handleTURNResponse(data, sender, port);
    } else {
      // STUN 分支
      DebugHelper::recordTreeLog(
          logFile, "├─ 📡 协议细分: STUN (公网映射 / Binding Mapping)", 1);
      DebugHelper::recordTreeLog(
          logFile, "└─ 🚀 执行动作: 转发至 NetworkDetector 探测模块", 0, true);

      NetworkDetector::instance().handleSTUNResponse(
          data, sender, port, QDateTime::currentMSecsSinceEpoch());
    }
    return;
  }

  // 1. 报文头部长度检查
  if (data.size() < static_cast<int>(sizeof(PacketHeader))) {
    return;
  }

  // 2. 映射 Header
  PacketHeader *header = reinterpret_cast<PacketHeader *>(data.data());

  // 3. 魔数与版本检查
  if (header->magic != PROTOCOL_MAGIC || header->version != PROTOCOL_VERSION) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("🗑 [UDP] 协议不匹配，丢弃数据包 (Magic: 0x%1, Ver: %2)")
            .arg(header->magic, 0, 16)
            .arg(header->version),
        0, true);
    return;
  }

  // 安全签名校验 (HMAC)
  char receivedSign[16];
  memcpy(receivedSign, header->signature, 16); // 提取服务器发来的签名
  memset(header->signature, 0, 16);            // 计算前清零

  QByteArray secret = GlobalConfig::instance().appSecret();
  QByteArray signSource = data + secret;
  QByteArray expectedHash =
      QCryptographicHash::hash(signSource, QCryptographicHash::Sha256);

  if (memcmp(receivedSign, expectedHash.constData(), 16) != 0) {
    DebugHelper::recordTreeLog(
        logFile,
        "🚫 [UDP安全拦截] 服务器响应 SHA256 签名校验失败，可能是伪造报文！", 0,
        true);
    return;
  }

  // 4. 长度一致性检查
  if (data.size() !=
      static_cast<int>(sizeof(PacketHeader) + header->payloadLen)) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("🗑 [UDP] 数据包长度异常 (实际: %1, 标称: %2)，已丢弃")
            .arg(data.size())
            .arg(sizeof(PacketHeader) + header->payloadLen),
        0, true);
    return;
  }

  // 5. CRC 校验
  quint16 recvChecksum = header->checksum;
  header->checksum = 0; // 清零以计算
  if (calculateCRC16(data) != recvChecksum) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("❌ [UDP] CRC16 校验失败 (Recv: 0x%1)，丢弃")
            .arg(recvChecksum, 4, 16, QLatin1Char('0'))
            .toUpper(),
        0, true);
    return;
  }

  // 6. 分发业务处理
  char *payload = data.data() + sizeof(PacketHeader);
  PacketType cmd = static_cast<PacketType>(header->command);

  switch (cmd) {
  case S_C_UPLOADRESULT: {
    if (header->payloadLen >= sizeof(SCUploadResultPacket)) {
      const SCUploadResultPacket *packet =
          reinterpret_cast<SCUploadResultPacket *>(payload);
      QString fname = QString::fromUtf8(packet->fileName, int(qstrnlen(packet->fileName, sizeof(packet->fileName)))).trimmed();
      QString crc = QString::fromUtf8(packet->crcHex, int(qstrnlen(packet->crcHex, sizeof(packet->crcHex)))).trimmed();

      if (packet->status == 1) {
        DebugHelper::recordTreeLog(
            logFile,
            QString("✅ [上传完成] 文件: %1 | CRC: %2").arg(fname, crc), 0,
            true);
      } else {
        DebugHelper::recordTreeLog(
            logFile,
            QString("❌ [上传失败] 文件: %1 | 错误码: %2")
                .arg(fname)
                .arg(packet->reason),
            0, true);
      }
    }
    break;
  }

  case S_C_REGISTER: {
    if (header->payloadLen >= sizeof(SCRegisterPacket)) {
      handleRegisterResponse(reinterpret_cast<SCRegisterPacket *>(payload));
    }
    break;
  }

  case S_C_PONG:
  case C_S_HEARTBEAT: {
    if (header->payloadLen >= sizeof(SCPongPacket)) {
      handlePongResponse(reinterpret_cast<SCPongPacket *>(payload));
    } else {
      SCPongPacket packet;
      packet.status = 0;
      handlePongResponse(&packet);
    }
    break;
  }

  case S_C_ROOM_PONG: {
    const QString logFile = "room_pong";

    if (header->payloadLen != sizeof(SCRoomPongPacket)) {
      DebugHelper::recordTreeLog(logFile,
                                 QString("❌ [RoomPong 异常] 回执包被拒绝: "
                                         "收到包长 %1 字节，与协议长度 %2 不符")
                                     .arg(header->payloadLen)
                                     .arg(sizeof(SCRoomPongPacket)),
                                 0, true);
      break;
    }

    const SCRoomPongPacket *packet =
        reinterpret_cast<const SCRoomPongPacket *>(payload);
    handleRoomPingResponse(sender, port, packet);
    break;
  }

  case S_C_CHECKMAPCRC: {
    if (header->payloadLen >= sizeof(SCCheckMapCRCPacket)) {
      handleCheckMapCRCResponse(
          reinterpret_cast<SCCheckMapCRCPacket *>(payload));
    } else {
      DebugHelper::recordTreeLog(
          logFile, "❌ [UDP] CHECKMAPCRC 载荷长度不足，丢弃", 1, true);
    }
    break;
  }

  case S_C_START_WAR3: {
    if (header->payloadLen >= sizeof(SCStartWar3Packet)) {
      DebugHelper::recordTreeLog(
          logFile, "📥 [UDP] 收到 War3 启动回执 (UDP 兜底通道)", 0, true);
      handleStartWar3Response(payload, header->payloadLen);
    } else {
      DebugHelper::recordTreeLog(
          logFile, "❌ [UDP] START_WAR3 载荷长度不足，丢弃", 1, true);
    }
    break;
  }

  default:
    DebugHelper::recordTreeLog(
        logFile,
        QString("❓ [UDP] 收到未知指令类型: 0x%1 (%2)")
            .arg(static_cast<int>(cmd), 2, 16, QLatin1Char('0'))
            .toUpper()
            .arg(static_cast<int>(cmd)),
        0, true);
    break;
  }
}

// ==================== 响应处理具体实现 ====================

void NetworkManager::handleRegisterResponse(const SCRegisterPacket *packet) {
  const QString logFile = "server_change";

  if (packet->status == 2) { // 2 为成功状态
    m_sessionId = packet->sessionId;
    m_registrationState = Registered;
    m_remoteHostClosedRetryCount.store(0, std::memory_order_relaxed);
    m_isConnectionReportedBroken.store(false, std::memory_order_relaxed);

    if (m_registrationTimer) {
      m_registrationTimer->stop();
    }

    if (IpcManager::instance().m_pSharedData) {
      IpcManager::instance().m_pSharedData->sessionId = packet->sessionId;
    }

    if (m_isBotSwitching) {
      m_isBotSwitching = false;
      QString currentTarget = m_pendingServerDisplayName.isEmpty()
                                  ? m_serverAddress.toString()
                                  : m_pendingServerDisplayName;
      DebugHelper::recordTreeLog(
          logFile,
          QString("🎉 [切服成功] 新服务器准入完成: %1").arg(currentTarget), 0,
          true);
      if (!m_roomServerSwitchPending) {
        emit RoomManager::instance().showMessage(
            tr("服务器切换成功！当前节点: %1").arg(currentTarget), 1, false);
      }
    }

    m_udpLastPongTime.store(QDateTime::currentMSecsSinceEpoch());
    m_udpConsecutiveFailures.store(0);

    // 1. 闭环服务器切换流程 (Step 4)
    DebugHelper::recordTreeLog(
        logFile, "┌─ 🔑 [Step 4] 服务器准入注册成功 (身份已确认)", 0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🆔 分配会话 (SessionID): %1").arg(packet->sessionId), 1);
    DebugHelper::recordTreeLog(
        logFile, "└─ 📡 发起 UDP 端口绑定与连通性探测 (C_S_HEARTBEAT)", 0,
        true);

    // 2. 同步登记到注册专有日志中
    DebugHelper::recordTreeLog(
        "server_register",
        QString("✅ [注册成功] 服务器已确认准入 | 分配 SessionID: %1")
            .arg(packet->sessionId),
        0, true);

    // 3. 发送探测包并更新全局状态
    startHeartbeat();
    pingServerByUdp();

    emit registrationStatus(true, "注册成功");
    if (m_roomServerSwitchPending) {
      const QString target = m_roomServerSwitchTarget;
      m_roomServerSwitchPending = false;
      emit roomServerSwitchCompleted(true, target, QString());
    }
    emit udpConnectionStatusChanged(Registered);
  } else {
    m_registrationState = Failed;

    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ❌ [Step 4] 注册失败: 服务器拒绝准入 (Status: %1)")
            .arg(packet->status),
        0, true);
    DebugHelper::recordTreeLog(
        "server_register",
        QString("❌ [注册失败] 服务器拒绝准入 (Status: %1)")
            .arg(packet->status),
        0, true);

    emit registrationStatus(false, "服务器拒绝");
    if (m_roomServerSwitchPending) {
      const QString target = m_roomServerSwitchTarget;
      m_roomServerSwitchPending = false;
      emit roomServerSwitchCompleted(false, target, tr("目标服务器拒绝注册"));
    }
  }
}

void NetworkManager::handlePongResponse(const SCPongPacket *packet) {
  const QString logFile = "heartbeat";

  // 1. 检查服务端返回的状态
  if (packet->status == Unregistered) {
    if (m_registrationState == Registered) {
      DebugHelper::recordTreeLog(
          logFile,
          "🚨 [状态同步] 服务端报告 Session 失效，重置本地状态并立即触发重连",
          0, true);
      DebugHelper::recordTreeLog(
          "server_register",
          "🚨 [Session失效] 心跳检测到服务端未注册状态，已回滚本地身份", 0,
          true);

      // 强制重置本地状态
      m_registrationState = Unregistered;
      m_sessionId = 0;
      m_udpConsecutiveFailures.store(0);
      m_udpLastPongTime.store(0);
    }
    // 立即发起注册
    emit unregisteredStateDetected();
    return; // 结束，不要更新心跳时间
  }

  // 2. 状态正常 (status == 2)，更新心跳时间
  quint64 now = QDateTime::currentMSecsSinceEpoch();
  int oldFailures = m_udpConsecutiveFailures.load();

  m_udpLastPongTime.store(now);
  m_tcpLastPongTime.store(now);
  m_udpConsecutiveFailures.store(0);
  m_tcpConsecutiveFailures.store(0);

  // 仅在断线恢复时记录日志，避免常规毫秒级心跳高频刷盘
  if (oldFailures > 0) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("💚 [网络恢复] 收到 Pong 响应，心跳链路恢复健康 (此前连续失败: "
                "%1 次)")
            .arg(oldFailures),
        0, true);
  }

  emit udpConnectionStatusChanged(RegistrationState(packet->status));
}

void NetworkManager::handleRoomPingResponse(const QHostAddress &sender,
                                            quint16 port,
                                            const SCRoomPongPacket *packet) {
  const QString logFile = "room_ping";

  if (!packet || packet->probeId == 0) {
    DebugHelper::recordTreeLog(logFile, "⚠ [RoomPong] 拒绝空包或空探测 ID", 0,
                               true);
    return;
  }

  auto probeIt = m_pendingRoomPingProbes.find(packet->probeId);
  if (probeIt == m_pendingRoomPingProbes.end()) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("⚠ [RoomPong] 拒绝未知、重复或已过期探测 ID: %1")
            .arg(packet->probeId, 0, 16),
        0, true);
    return;
  }

  const PendingRoomPingProbe probe = probeIt.value();
  const qint64 latency = PingHelper::elapsedMilliseconds(probe.sentAt);
  if (latency < 0 || latency > PingHelper::PROBE_TIMEOUT_MS) {
    PingHelper::instance().recordProbeResult(
        PingHelper::instance().makeRoomKey(probe.roomName, probe.hostName),
        false);
    m_pendingRoomPingProbes.erase(probeIt);
    DebugHelper::recordTreeLog(
        logFile,
        QString("⌛ [RoomPong] 探测超时，丢弃回包 (Probe: %1 | RTT: %2 ms)")
            .arg(packet->probeId, 0, 16)
            .arg(latency),
        0, true);
    return;
  }

  if (normalizedProbeAddress(sender) != probe.address || port != probe.port) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("🚫 [RoomPong] 回包来源与目标端点不符，拒绝 (来源: %1:%2 | "
                "预期: %3:%4)")
            .arg(sender.toString())
            .arg(port)
            .arg(probe.address.toString())
            .arg(probe.port),
        0, true);
    return;
  }

  const QString responseHost =
      QString::fromUtf8(
          packet->targetHostName,
          strnlen(packet->targetHostName, sizeof(packet->targetHostName)))
          .trimmed();
  const QString responseClientId =
      QString::fromUtf8(
          packet->targetClientId,
          strnlen(packet->targetClientId, sizeof(packet->targetClientId)))
          .trimmed();
  const bool hostMatches =
      probe.hostName.isEmpty() ||
      (!responseHost.isEmpty() &&
       responseHost.compare(probe.hostName, Qt::CaseInsensitive) == 0);
  const bool clientIdMatches =
      probe.clientId.isEmpty() ||
      (!responseClientId.isEmpty() && responseClientId == probe.clientId);
  if (!hostMatches || !clientIdMatches) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("🚫 [RoomPong] 房间身份与探测目标不符 (Probe: %1)")
            .arg(packet->probeId, 0, 16),
        0, true);
    return;
  }

  if (packet->maxPlayers == 0 || packet->currentPlayers > packet->maxPlayers) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("⚠ [RoomPong] 房间人数载荷无效 (当前: %1 | 上限: %2)")
            .arg(packet->currentPlayers)
            .arg(packet->maxPlayers),
        0, true);
    return;
  }

  PingHelper::instance().recordProbeResult(
      PingHelper::instance().makeRoomKey(probe.roomName, probe.hostName), true);
  m_pendingRoomPingProbes.erase(probeIt);
  const int displayLatency = qMax(1, static_cast<int>(latency));
  const QString displayHost =
      probe.hostName.isEmpty() ? responseHost : probe.hostName;
  const QString displayClientId =
      probe.clientId.isEmpty() ? responseClientId : probe.clientId;

  DebugHelper::recordTreeLog(logFile, "┌─ 📥 [RoomPong] 探测回包通过校验", 0);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 📍 节点来源: %1:%2 | 房间: %3")
          .arg(probe.address.toString())
          .arg(port)
          .arg(probe.roomName.isEmpty() ? "未知" : probe.roomName),
      1);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 🆔 探测 ID: %1 | ⚡ RTT: %2 ms")
                                 .arg(packet->probeId, 0, 16)
                                 .arg(displayLatency),
                             1);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 👥 实时人数: %1/%2")
                                 .arg(packet->currentPlayers)
                                 .arg(packet->maxPlayers),
                             1);
  DebugHelper::recordTreeLog(logFile, "└─ ✅ 回包已消费，重复响应将被拒绝", 0,
                             true);

  emit roomPingUpdated(probe.address.toString(), port, displayLatency,
                       packet->currentPlayers, displayHost, displayClientId,
                       probe.roomName);
}

void NetworkManager::handleCheckMapCRCResponse(
    const SCCheckMapCRCPacket *packet) {
  const QString logFile = "map_crc";
  QString crcHex = QString::fromUtf8(packet->crcHex, int(qstrnlen(packet->crcHex, sizeof(packet->crcHex)))).trimmed();
  bool exists = (packet->exists == 1);

  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 📥 [CRC 响应] 收到地图 CRC 校验回执 | CRC: %1").arg(crcHex),
      0);

  if (exists) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ✅ 服务端已缓存该地图校验文件，跳过上传流程", 0, true);
  } else {
    DebugHelper::recordTreeLog(
        logFile,
        "└─ 📤 服务端缺失该文件，立即启动脚本上传 (uploadDebugScripts)", 0,
        true);
    uploadDebugScripts(crcHex);
  }
}

void NetworkManager::handlePreJoinRoomResponse(
    const SCPreJoinRoomPacket *packet, quint16 payloadLen) {
  if (!packet)
    return;

  const QString logFile = "pre_join_room";
  quint32 serverCrc = packet->mapCRC;
  const quint32 packetRoomId =
      (payloadLen >= sizeof(SCPreJoinRoomPacket)) ? packet->roomId : 0;
  QString crcHex =
      QString("0x%1").arg(QString::number(serverCrc, 16).toUpper());

  if (packet->status == 1) {
    if (packetRoomId != 0) {
      RoomManager::instance().setCurrentRoomId(packetRoomId,
                                               QStringLiteral("PreJoinSuccess"));
    }
    // 1. 成功分支树状记录
    DebugHelper::recordTreeLog(
        logFile, "┌─ 📥 [身份申报成功] 收到 PreJoin ACK 确认回执", 0);
    DebugHelper::recordTreeLog(
        logFile, QString("├─ 🔑 房间下发地图校验码: %1").arg(crcHex), 1);
    DebugHelper::recordTreeLog(
        logFile,
        "└─ 🚀 准入确认通过，通知 RoomManager 发起 TCP 建连 (requestJoin)", 0,
        true);

    // 同步通知地图验证专有日志
    DebugHelper::recordTreeLog(
        "map_verify",
        QString("📥 PreJoin 申报通过 | 房间下发 CRC: %1 | 发起 TCP 连接")
            .arg(crcHex),
        0, true);

    QMetaObject::invokeMethod(
        &RoomManager::instance(), "setServerMapCrc", Qt::QueuedConnection,
        Q_ARG(quint32, serverCrc),
        Q_ARG(QString,
              QStringLiteral("Handle Pre Join Room Response Success")));

    QMetaObject::invokeMethod(&RoomManager::instance(), "requestJoin",
                              Qt::QueuedConnection);
  } else {
    // 2. 失败分支树状记录
    ErrorCode code = static_cast<ErrorCode>(packet->errorCode);
    QString errorMsg = getErrorMessage(code);

    DebugHelper::recordTreeLog(logFile,
                               "┌─ ❌ [身份申报被拒] 收到 PreJoin 拒绝响应", 0);
    DebugHelper::recordTreeLog(
        logFile, QString("├─ 🏷 错误代码: %1").arg(static_cast<int>(code)), 1);
    DebugHelper::recordTreeLog(
        logFile, QString("└─ 🛑 拒绝原因: %1").arg(errorMsg), 0, true);

    // 同步记录至地图验证专有日志
    DebugHelper::recordTreeLog(
        "map_verify",
        QString("❌ PreJoin 申报被拒 | 错误码: %1 | 原因: %2")
            .arg(static_cast<int>(code))
            .arg(errorMsg),
        0, true);

    QMetaObject::invokeMethod(
        &RoomManager::instance(), "setServerMapCrc", Qt::QueuedConnection,
        Q_ARG(quint32, serverCrc),
        Q_ARG(QString, QStringLiteral("Handle Pre Join Room Response Fail")));

    const QString failMsg = tr("无法加入房间: ") + errorMsg;
    QMetaObject::invokeMethod(
        &RoomManager::instance(),
        [failMsg]() { emit RoomManager::instance().showMessage(failMsg, 3); },
        Qt::QueuedConnection);
    RoomManager::instance().cleanup();
  }
}

void NetworkManager::handleStartWar3Response(const char *payload,
                                             quint16 length) {
  if (length < sizeof(SCStartWar3Packet))
    return;

  const QString logFile = "start_war3";
  const SCStartWar3Packet *packet =
      reinterpret_cast<const SCStartWar3Packet *>(payload);

  // 1. 解析白名单
  QStringList playerList;
  if (length > sizeof(SCStartWar3Packet)) {
    QByteArray jsonBytes(payload + sizeof(SCStartWar3Packet),
                         length - sizeof(SCStartWar3Packet));
    QJsonDocument doc = QJsonDocument::fromJson(jsonBytes);
    if (doc.isArray()) {
      QJsonArray jsonArray = doc.array();
      for (const QJsonValue &v : qAsConst(jsonArray)) {
        playerList << v.toString();
      }
    }
  }

  // 2. 状态判定
  quint8 status = packet->status;
  bool success = (status == 1 || status == 2);
  ErrorCode code = static_cast<ErrorCode>(packet->errorCode);
  QString errorMsg = getErrorMessage(code);

  // 3. 增强版树状日志记录
  DebugHelper::recordTreeLog(
      logFile, "┌─ 📥 收到 War3 启动准入回执 (SCStartWar3Packet)", 0);

  if (success) {
    QString modeStr = (status == 1) ? "物理启动" : "状态同步";
    DebugHelper::recordTreeLog(
        logFile, QString("├─ 🏁 准入状态: ✅ 准入通过 [%1]").arg(modeStr), 1);

    if (!playerList.isEmpty()) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ ️ 锁定白名单成员 (共 %1 人):").arg(playerList.size()), 1);
      for (int i = 0; i < playerList.size(); ++i) {
        QString branch = (i == playerList.size() - 1) ? "│  └─ " : "│  ├─ ";
        DebugHelper::recordTreeLog(
            logFile, QString("%1👤 %2").arg(branch, playerList[i]), 2);
      }
    } else {
      DebugHelper::recordTreeLog(logFile, "├─ 🛡 锁定白名单: (空)", 1);
    }
  } else {
    DebugHelper::recordTreeLog(logFile, "├─ 🛑 准入状态: ❌ 准入拒绝", 1);
    DebugHelper::recordTreeLog(logFile,
                               QString("└─ 📝 拒绝原因: [%1] %2")
                                   .arg(static_cast<int>(code))
                                   .arg(errorMsg),
                               0, true);
  }

  // 4. 调用 RoomManager 业务逻辑
  QMetaObject::invokeMethod(&RoomManager::instance(), "startWar3",
                            Qt::QueuedConnection, Q_ARG(bool, success),
                            Q_ARG(QString, errorMsg),
                            Q_ARG(QStringList, playerList));

  // 5. 状态清理与初始化
  resetLaunchingState();

  // 6. 通知 DLL 处理
  if (success) {
    m_isLaunchProtecting = true;
    m_lockedPlayerList = playerList;
    int initialProgress = (status == 2) ? 255 : 5;
    sendLaunchProgress(initialProgress, LSC_IDLE, false);
    IpcManager::instance().lockLaunchPlayerList(playerList);

    PlayerListPayload payload;
    memset(&payload, 0, sizeof(payload));
    payload.count = qMin(playerList.size(), 12);

    for (int i = 0; i < payload.count; ++i) {
      strncpy_s(payload.names[i], 32, playerList[i].toUtf8().constData(),
                _TRUNCATE);
    }

    DebugHelper::recordTreeLog(
        logFile,
        "├─ 🔄 正在向 DLL 注入准入名单 (MSG_TYPE_START_WAR3_RECIVED)...", 1);

    if (sendIpcBufferMessage(MSG_TYPE_START_WAR3_RECIVED, &payload,
                             sizeof(payload))) {
      DebugHelper::recordTreeLog(
          logFile, "└─ ✅ IPC 准入名单已成功送达 DLL 并激活启动保护", 0, true);
    } else {
      DebugHelper::recordTreeLog(
          logFile, "└─ ❌ IPC 提交失败 (共享内存积压或未就绪)", 0, true);
    }
  }
}

void NetworkManager::handleUpdateProgressResponse(
    const SCUpdateProgressPacket *packet) {
  auto *sharedData = IpcManager::instance().m_pSharedData;
  if (!sharedData)
    return;

  QString userName =
      QString::fromUtf8(packet->userName, strnlen(packet->userName, 32))
          .trimmed();
  QString recipientClientId =
      QString::fromUtf8(packet->clientId,
                        strnlen(packet->clientId, sizeof(packet->clientId)))
          .trimmed();
  QString localClientId = GlobalConfig::instance().clientId();
  bool isMapLoading = (packet->stateCode == 500);

  QString logFile = isMapLoading ? "map_load_progress_" + userName
                                 : "launch_progress_" + userName;
  QString stageName = isMapLoading ? "🗺 地图加载" : "📈 游戏启动";

  // 1. 树状根节点展开
  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 🛰️ 收到广播 [%1] | 玩家: %2").arg(stageName, userName), 0);
  DebugHelper::recordTreeLog(
      logFile,
      QString(
          "├─ 🪪 广播目标 ClientId: %1 | 本机 ClientId: %2 | 是否发给本机: %3")
          .arg(recipientClientId.isEmpty() ? "(空)" : recipientClientId,
               localClientId.isEmpty() ? "(空)" : localClientId,
               recipientClientId == localClientId ? "是" : "否"),
      1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 📊 进度: %1% | 🏷 状态码: %2 | 倒计时: %3s | 异常: %4")
          .arg(packet->progress)
          .arg(packet->stateCode)
          .arg(packet->protectionCountdown)
          .arg(packet->isError ? "YES" : "NO"),
      1);

  // 2. 更新全局保护倒计时
  sharedData->protectionCountdown = packet->protectionCountdown;

  // 3. 识别当前阶段并通知 UI 面板
  if (isMapLoading) {
    IpcManager::instance().syncLoadingPanelTitle();
    if (sharedData->isLaunching)
      sharedData->isLaunching = false;
  } else {
    IpcManager::instance().syncLaunchingPanelTitle();
  }

  // 4. 核心分流逻辑
  PlayerProgressStatus *targetArray = isMapLoading
                                          ? sharedData->player_progress_status2
                                          : sharedData->player_progress_status1;

  // 5. 遍历目标数组寻找匹配槽位
  bool slotFound = false;
  for (int i = 0; i < MAX_PROGRESS_PLAYERS; ++i) {
    auto &current = targetArray[i];

    // 匹配逻辑：空槽位 或者 名字相同
    if (current.active == 0 ||
        strncmp(current.userName, packet->userName, 32) == 0) {
      bool isNewUser = (current.active == 0);

      if (isNewUser) {
        qstrncpy(current.userName, packet->userName, 32);
        current.active = 1;
        current.progress = 0;
        current.stateCode = 0;
        current.isError = 0;
        DebugHelper::recordTreeLog(
            logFile,
            QString("├─ 🆕 分配新共享槽位 [%1] 给玩家: %2")
                .arg(i)
                .arg(userName),
            1);
      }

      bool isNewError = (packet->isError != 0);
      bool shouldUpdate = isNewUser || isNewError ||
                          (packet->progress > current.progress) ||
                          (packet->progress == current.progress &&
                           packet->stateCode > current.stateCode);

      if (shouldUpdate) {
        current.progress = packet->progress;
        current.stateCode = packet->stateCode;
        current.isError = packet->isError;

        DebugHelper::recordTreeLog(
            logFile,
            QString("└─ ✅ 槽位 [%1] 数据已同步写入共享内存: %2%")
                .arg(i)
                .arg(current.progress),
            0, true);
      } else {
        DebugHelper::recordTreeLog(
            logFile,
            QString("└─ ℹ 槽位 [%1] 维持现状跳过写入 (当前:%2% >= 收到:%3%)")
                .arg(i)
                .arg(current.progress)
                .arg(packet->progress),
            0, true);
      }

      slotFound = true;
      break;
    }
  }

  // 6. 异常边界闭环
  if (!slotFound) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ❌ 错误: 槽位耗尽，无法为玩家 %1 分配槽位 (上限: %2)")
            .arg(userName)
            .arg(MAX_PROGRESS_PLAYERS),
        0, true);
  }
}

void NetworkManager::handleDesignatedActionReceived(
    const SCDesignatedActionPacket *packet) {
  // 1. 数据解析
  QString userName =
      QString::fromUtf8(packet->userName, strnlen(packet->userName, 32))
          .trimmed();
  QString data =
      QString::fromUtf8(packet->data, strnlen(packet->data, 64)).trimmed();

  quint8 actionId = packet->actionId;
  quint32 interval = packet->interval;
  quint32 pid = packet->pid;

  // 2. 日志文件准备
  QString logFile = "action_report";
  QString actionName =
      (actionId == 0x60)
          ? "💬 聊天动作 (0x60)"
          : (actionId == 0x6B ? "⚙ 同步动作 (0x6B)" : "❓ 未知动作");

  // 3. 记录树状日志
  DebugHelper::recordTreeLog(
      logFile, QString("📡 收到服务器动作回执 | 动作: %1").arg(actionName), 0,
      false);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 👤 来源玩家: %1 (PID: %2)").arg(userName).arg(pid),
      1, false);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 📝 指令内容: [%1]").arg(data.isEmpty() ? "无文本载荷" : data),
      1, false);

  if (actionId == 0x60) {
    DebugHelper::recordTreeLog(
        logFile,
        "└─ ⏱ 状态: 阶段 1 (因) 已触发，正在等待全员确认及地图脚本响应...", 1,
        true);
  } else if (actionId == 0x6B) {
    if (interval > 0) {
      // 这里体现了从 0x60 到 0x6B 的真实全链路耗时
      QString timingStatus =
          (interval > 1500) ? "⚠ [响应较慢 - 10人局风险]" : "✅ [响应迅速]";
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ ⏱ 物理间隔: %1 ms %2").arg(interval).arg(timingStatus), 1,
          false);
      DebugHelper::recordTreeLog(
          logFile, "└─ 🏁 结论: 触发链条闭环，地图命令已触发", 1, true);
    } else {
      DebugHelper::recordTreeLog(
          logFile, "└─ ⏱ 状态: 收到系统/地图自动产生的同步包", 1, true);
    }
  } else {
    DebugHelper::recordTreeLog(logFile, "└─ ⏱ 状态: 收到未知动作指令", 1, true);
  }
}

void NetworkManager::handleMapCommandActionReceived(
    const SCSendSyncMapCommandPacket *packet) {
  const QString logFile = "action_report";

  // 1. 数据解析
  QString receivedMapCommand =
      QString::fromUtf8(packet->receivedMapCommand,
                        strnlen(packet->receivedMapCommand, 32))
          .trimmed();

  // 2. 展开树状记录
  DebugHelper::recordTreeLog(
      logFile,
      "┌─ 🚀 [同步控制] 收到服务端下发的 0x6B 补发指令 (S_C_MAPCOMMAND_ACTION)",
      0);
  DebugHelper::recordTreeLog(
      logFile, "├─ ℹ 触发条件: 服务端已确认房间内全员收到 0x60 数据包", 1);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 🎯 模式指令: [%1]").arg(receivedMapCommand), 1);
  DebugHelper::recordTreeLog(
      logFile, "├─ 📡 正在通过快速 IPC 通道派发至游戏 DLL 同步钩子...", 1);

  // 3. 通过高速 IPC 通道通知 DLL 内部的同步钩子逻辑
  QByteArray cmdData = receivedMapCommand.toUtf8();
  bool ok = sendIpcBufferMessage(MSG_TYPE_MAPCOMMAND_ACTION_RECEIVED,
                                 cmdData.constData(),
                                 static_cast<quint32>(cmdData.size()));

  // 4. 根据实际投递结果严谨闭环
  if (ok) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ✅ 全员确认完成，指令已成功送达 DLL -> [%1]")
            .arg(receivedMapCommand),
        0, true);
  } else {
    DebugHelper::recordTreeLog(
        logFile, "└─ ❌ 指令下发失败: IPC 缓冲区溢出或共享内存未初始化", 0,
        true);
  }
}

// void NetworkManager::handleReportBotInfoResponse(const SCReportBotInfoPacket
// *packet)
void NetworkManager::handleReportBotInfoResponse(
    const SCReportBotInfoPacket *packet, quint16 payloadLength) {
  if (!packet)
    return;

  const QString logFile = "bot_report_info";

  // 1. 安全提取与字符串清洗
  QString roomName =
      QString::fromUtf8(packet->roomName,
                        strnlen(packet->roomName, sizeof(packet->roomName)))
          .trimmed();
  QString hostName =
      QString::fromUtf8(packet->hostName,
                        strnlen(packet->hostName, sizeof(packet->hostName)))
          .trimmed();
  QString userName =
      QString::fromUtf8(packet->userName,
                        strnlen(packet->userName, sizeof(packet->userName)))
          .trimmed();
  QString address =
      QString::fromUtf8(packet->address,
                        strnlen(packet->address, sizeof(packet->address)))
          .trimmed();
  quint16 port = packet->port;
  bool isLocal = packet->isLocal;
  BotState botState = static_cast<BotState>(packet->botState);
  QString packetServerName;
  if (payloadLength >= offsetof(SCReportBotInfoPacket, serverName) +
                           sizeof(packet->serverName)) {
    packetServerName = QString::fromUtf8(packet->serverName,
                                         strnlen(packet->serverName,
                                                 sizeof(packet->serverName)))
                           .trimmed();
  }

  // 参数基本有效性校验
  if (userName.isEmpty() || port == 0) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("⚠ [TCP] 收到无效的机器人信息: 用户名为空或端口为0 (Bot: %1, "
                "Port: %2)")
            .arg(userName.isEmpty() ? "空" : userName)
            .arg(port),
        0, true);
    return;
  }

  if (address.isEmpty()) {
    // 优先使用新 getLocalAddress() 算出的最佳 IP（192.168.x.x）
    QHostAddress bestIp = getLocalAddress();
    address =
        (bestIp != QHostAddress::LocalHost) ? bestIp.toString() : "127.0.0.1";
  }

  // 2. 更新/保存至本地内存表
  bool isNew = !m_cachedBotInfos.contains(userName);

  BotInfo botinfo;
  botinfo.roomName = roomName;
  botinfo.hostName = hostName;
  botinfo.userName = userName;
  botinfo.address = address;
  botinfo.port = port;
  botinfo.botState = botState;
  botinfo.isLocal = isLocal;
  const QHostAddress &sourceAddress = m_serverAddress;
  const QString mappedServerName =
      GlobalConfig::instance().serverNameForAddress(sourceAddress.toString());
  botinfo.serverName =
      mappedServerName.isEmpty() ? packetServerName : mappedServerName;
  const QString normalizedPacketServerName = packetServerName.trimmed();
  const bool genericServerReport =
      normalizedPacketServerName.isEmpty() ||
      normalizedPacketServerName.startsWith("Custom", Qt::CaseInsensitive) ||
      normalizedPacketServerName.startsWith("自定义", Qt::CaseInsensitive);
  if (!normalizedPacketServerName.isEmpty() &&
      (!genericServerReport || mappedServerName.isEmpty())) {
    botinfo.serverName = packetServerName;
  }
  const BotInfo previousBotInfo = m_cachedBotInfos.value(userName);
  const bool botInfoChanged = isNew ||
                              previousBotInfo.roomName != botinfo.roomName ||
                              previousBotInfo.hostName != botinfo.hostName ||
                              previousBotInfo.address != botinfo.address ||
                              previousBotInfo.port != botinfo.port ||
                              previousBotInfo.botState != botinfo.botState ||
                              previousBotInfo.isLocal != botinfo.isLocal ||
                              previousBotInfo.serverName != botinfo.serverName;
  if (botInfoChanged) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("🧭 [服务器标签诊断] Bot=%1 房间=%2 房主=%3 端口=%4")
            .arg(userName, roomName, hostName)
            .arg(port),
        0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 报文长度=%1 字节 | 标签字段有效=%2 | 服务端原始标签=[%3]")
            .arg(payloadLength)
            .arg(payloadLength >= offsetof(SCReportBotInfoPacket, serverName) +
                                      sizeof(packet->serverName)
                     ? "是"
                     : "否")
            .arg(packetServerName.isEmpty() ? QStringLiteral("<空>")
                                            : packetServerName),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 本地连接地址=[%1:%2] | IP 映射结果=[%3]")
            .arg(sourceAddress.toString())
            .arg(m_serverPort)
            .arg(mappedServerName.isEmpty() ? QStringLiteral("<未命中>")
                                            : mappedServerName),
        1);
    DebugHelper::recordTreeLog(logFile,
                               QString("└─ 最终缓存服务器标签=[%1]")
                                   .arg(botinfo.serverName.isEmpty()
                                            ? QStringLiteral("<空>")
                                            : botinfo.serverName),
                               0, true);
  }
  botinfo.updateTime = QDateTime::currentDateTime();
  // 房间创建时间：首次挂上房间、或换到新房间名时打戳；无房则清空
  if (botinfo.roomName.trimmed().isEmpty()) {
    botinfo.roomCreatedTime = QDateTime();
  } else if (isNew || previousBotInfo.roomName.trimmed().isEmpty()
             || previousBotInfo.roomName.compare(botinfo.roomName,
                                                 Qt::CaseInsensitive) != 0) {
    botinfo.roomCreatedTime = botinfo.updateTime;
  } else {
    botinfo.roomCreatedTime = previousBotInfo.roomCreatedTime.isValid()
                                  ? previousBotInfo.roomCreatedTime
                                  : botinfo.updateTime;
  }

  m_cachedBotInfos.insert(userName, botinfo);

  // 如果是局域网且有房间名，登记到共享内存的 roomRedirectMap 中
  if ((isLocal || isPrivateOrLocalIp(address)) && !roomName.isEmpty()) {
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData) {
      int targetIdx = -1;
      QByteArray roomNameBytes = roomName.toUtf8();

      // 查找是否已有同名房间或同端口的旧条目，优先复用，否则找空槽位
      for (int i = 0; i < MAX_ROOM_REDIRECT_SIZE; ++i) {
        if (sharedData->roomRedirectMap[i].active) {
          if (strncmp(sharedData->roomRedirectMap[i].roomName,
                      roomNameBytes.constData(), 64) == 0 ||
              sharedData->roomRedirectMap[i].redirect_port == port) {
            targetIdx = i;
            break;
          }
        } else if (targetIdx == -1) {
          targetIdx = i;
        }
      }

      if (targetIdx != -1) {
        RoomRedirectEntry &entry = sharedData->roomRedirectMap[targetIdx];
        entry.active = true;
        entry.isLocal = true;
        entry.redirect_port = port;

        // 拷贝房间名与内网字符串 IP
        qstrncpy(entry.roomName, roomNameBytes.constData(),
                 sizeof(entry.roomName));
        qstrncpy(entry.redirect_ip, address.toUtf8().constData(),
                 sizeof(entry.redirect_ip));

        // 计算网络大端序 DWORD IP
        QHostAddress hostAddr(address);
        entry.redirect_ip_dword = qToBigEndian(hostAddr.toIPv4Address());

        if (botInfoChanged) {
          DebugHelper::recordTreeLog(
              logFile,
              QString(
                  "│   ├─ 🔗 [共享内存路由登记] 槽位[%1]: 房间=\"%2\" ➔ %3:%4")
                  .arg(targetIdx)
                  .arg(roomName, address)
                  .arg(port),
              1);
        }
      }
    }
  }

  if (botInfoChanged) {
    // 3. 使用 DebugHelper 记录规范树状日志
    DebugHelper::recordTreeLog(
        logFile,
        QString("┌─ 🤖 [节点同步] 收到服务端下发的机器人端点 %1")
            .arg(isNew ? "🆕 (新发现)" : "🔁 (已更新)"),
        0);
    DebugHelper::recordTreeLog(
        logFile, QString("├─ 👤 机器人账号: %1").arg(userName), 1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 👑 绑定房主  : %1")
            .arg(hostName.isEmpty() ? "(空/无)" : hostName),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🏠 绑定房间  : %1")
            .arg(roomName.isEmpty() ? "(空/无)" : roomName),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ ⏳ 机器人状态: %1").arg(botStateToString(botState)), 1);
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ 🌐 物理端点  : %1:%2 (%3)")
                                   .arg(address)
                                   .arg(port)
                                   .arg(isLocal ? "局域网/内网" : "公网"),
                               1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ ⏰ 记录时间  : %1")
            .arg(botinfo.updateTime.toString("yyyy-MM-dd HH:mm:ss.zzz")),
        1);
    DebugHelper::recordTreeLog(logFile,
                               QString("└─ 📊 本地缓存总数: %1 个可用节点")
                                   .arg(m_cachedBotInfos.size()),
                               0, true);
  }

  // 4. 对外派发信号通知 UI 或 RoomManager
  emit botInfosUpdated(m_cachedBotInfos);
}

void NetworkManager::handleGamePingListResponse(const char *payload,
                                                quint16 length) {
  const QString logFile = "room_ping";

  // 1. 基础长度检查
  if (!payload || length == 0) {
    DebugHelper::recordTreeLog(
        logFile, "⚠ [TCP] 收到空的 Ping 列表数据包，已忽略", 0, true);
    return;
  }

  // 2. 将原始二进制转为 QByteArray
  QByteArray jsonData(payload, length);

  // 3. 执行 JSON 解析
  QJsonParseError parseError;
  QJsonDocument doc = QJsonDocument::fromJson(jsonData, &parseError);

  if (parseError.error != QJsonParseError::NoError) {
    DebugHelper::recordTreeLog(logFile,
                               "┌─ ❌ [TCP] 解析 Game Ping 列表 JSON 失败", 0);
    DebugHelper::recordTreeLog(
        logFile, QString("├─ 错误详情: %1").arg(parseError.errorString()), 1);
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ 原始十六进制: %1")
                                   .arg(QString(jsonData.toHex(' ').toUpper())),
                               1);
    DebugHelper::recordTreeLog(
        logFile, QString("└─ 原始明文: %1").arg(QString::fromUtf8(jsonData)), 0,
        true);
    return;
  }

  // 4. 转换并向外发射信号
  if (doc.isObject()) {
    QVariantMap pingMap = doc.object().toVariantMap();
    DebugHelper::recordTreeLog(logFile,
                               QString("┌─ 📶 [TCP] 收到玩家 Game Ping 列表 "
                                       "(S_C_GAME_PING_LIST | 包含 %1 项)")
                                   .arg(pingMap.size()),
                               0);
    DebugHelper::recordTreeLog(
        logFile, "└─ ✅ Game Ping 列表已成功解析并派发 gamePingsReceived 信号",
        0, true);

    emit gamePingsReceived(pingMap);
  } else {
    DebugHelper::recordTreeLog(
        logFile, "❌ [TCP] Ping 列表格式异常: 期望根节点为 JSON Object", 0,
        true);
  }
}

void NetworkManager::handleReadyListResponse(const char *payload,
                                             quint16 length) {
  const QString logFile = "room_ready";

  // 1. 基础长度检查
  if (!payload || length == 0) {
    DebugHelper::recordTreeLog(
        logFile, "⚠ [TCP] 收到空的 Ready 状态列表包，已忽略", 0, true);
    return;
  }

  // 2. 将原始二进制转为 QByteArray
  QByteArray jsonData(payload, length);

  // 3. 执行 JSON 解析
  QJsonParseError parseError;
  QJsonDocument doc = QJsonDocument::fromJson(jsonData, &parseError);

  if (parseError.error != QJsonParseError::NoError) {
    DebugHelper::recordTreeLog(logFile, "┌─ ❌ [TCP] 解析 Ready 列表 JSON 失败",
                               0);
    DebugHelper::recordTreeLog(
        logFile, QString("├─ 错误详情: %1").arg(parseError.errorString()), 1);
    DebugHelper::recordTreeLog(
        logFile, QString("└─ 原始明文: %1").arg(QString::fromUtf8(jsonData)), 0,
        true);
    return;
  }

  // 4. 校验格式并处理
  if (doc.isObject()) {
    QVariantMap readyMap = doc.object().toVariantMap();
    DebugHelper::recordTreeLog(logFile,
                               QString("┌─ 📥 [TCP] 收到房间准备状态同步 "
                                       "(S_C_READY_LIST | 包含 %1 位玩家)")
                                   .arg(readyMap.size()),
                               0);
    DebugHelper::recordTreeLog(
        logFile, QString("├─ 📄 原始数据: %1").arg(QString::fromUtf8(jsonData)),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        "└─ ✅ 准备状态表已成功解析并派发 roomReadyStatesReceived 信号", 0,
        true);

    emit roomReadyStatesReceived(readyMap);
  } else {
    DebugHelper::recordTreeLog(
        logFile, "❌ [TCP] Ready 列表格式错误: 期望根节点为 JSON Object", 0,
        true);
  }
}

bool NetworkManager::compareCreatedRoomInfo(
    const QString &localRoomName, const QString &serverRoomName) const {
  const QString localIdentity = localRoomName.trimmed();
  const QString serverIdentity = serverRoomName.trimmed();
  return !localIdentity.isEmpty() && !serverIdentity.isEmpty() &&
         localIdentity.compare(serverIdentity, Qt::CaseInsensitive) == 0;
}

void NetworkManager::rollbackMismatchedRoomCreation(
    const QString &localRoomName, const QString &serverRoomName) {
  const bool roomNamesMatch =
      compareCreatedRoomInfo(localRoomName, serverRoomName);
  const QString trimmedLocalRoomName = localRoomName.trimmed();
  const QString trimmedServerRoomName = serverRoomName.trimmed();
  const QString failureReason =
      roomNamesMatch ? tr("进房初始化失败")
                     : (trimmedLocalRoomName.isEmpty()
                            ? tr("缺少客户端预期房名")
                            : (trimmedServerRoomName.isEmpty()
                                   ? tr("服务器建房回执未提供有效房名")
                                   : tr("本地与服务器房名不匹配")));
  const QString rollbackRoomName = serverRoomName.trimmed().isEmpty()
                                       ? localRoomName.trimmed()
                                       : serverRoomName.trimmed();

  DebugHelper::recordTreeLog(
      "create_room", QString("┌─ 🚫 [创建校验失败] %1").arg(failureReason), 0);
  DebugHelper::recordTreeLog(
      "create_room",
      QString("🏠 客户端预期: [%1] (%2 字节)")
          .arg(trimmedLocalRoomName.isEmpty() ? "空" : trimmedLocalRoomName)
          .arg(trimmedLocalRoomName.toUtf8().size()),
      1);
  DebugHelper::recordTreeLog(
      "create_room",
      QString("🏠 服务器回传: [%1] (%2 字节)")
          .arg(trimmedServerRoomName.isEmpty() ? "空" : trimmedServerRoomName)
          .arg(trimmedServerRoomName.toUtf8().size()),
      1);
  DebugHelper::recordTreeLog(
      "create_room",
      QString("🧹 决策: 禁止进房，使用 [%1] 请求 /unhost，然后清理本地状态")
          .arg(rollbackRoomName.isEmpty() ? "无有效房名" : rollbackRoomName),
      1, true);

  if (!rollbackRoomName.isEmpty()) {
    sendCommandMessage(GlobalConfig::instance().userName(), rollbackRoomName,
                       "/unhost", QString(), Flag_Unknown);
  } else {
    DebugHelper::recordTreeLog(
        "create_room",
        "❌ [创建回滚失败] 没有可用的房间名，无法向服务器发送解散请求", 0,
        true);
  }

  m_expectedHostRoomName.clear();
  m_validatedHostRoomName.clear();
  m_pendingServerEnterRoomName.clear();
  ++m_hostCreateValidationToken;
  m_hostCreateValidationPending = false;
  m_hostCreateValidationPassed = false;

  emit RoomManager::instance().showMessage(tr("房间创建失败，请稍后重试。"), 3);
  RoomManager::instance().cleanup();
}

bool NetworkManager::dispatchValidatedHostEnterRoom(const QString &roomName) {
  if (!m_hostCreateValidationPassed ||
      !compareCreatedRoomInfo(m_validatedHostRoomName, roomName)) {
    rollbackMismatchedRoomCreation(m_validatedHostRoomName, roomName);
    return false;
  }

  const QString validatedRoomName = m_validatedHostRoomName;
  ++m_hostCreateValidationToken;
  m_hostCreateValidationPassed = false;
  m_validatedHostRoomName.clear();

  if (sendIpcBufferMessage(MSG_TYPE_CMD_ENTER_ROOM, validatedRoomName)) {
    DebugHelper::recordTreeLog(
        "server_command",
        QString("✅ [进房校验通过] 已向 DLL 派发服务器确认房间 [%1]")
            .arg(validatedRoomName),
        0, true);
    return true;
  } else {
    DebugHelper::recordTreeLog(
        "server_command",
        QString("❌ [进房派发失败] 房间 [%1] 无法送达 DLL，回滚服务器建房")
            .arg(validatedRoomName),
        0, true);
    rollbackMismatchedRoomCreation(validatedRoomName, validatedRoomName);
    return false;
  }
}

void NetworkManager::handleMessageResponse(const SCMessagePacket *packet,
                                           quint16 payloadLen) {
  if (!packet)
    return;

  const QString logFile = "server_message";
  quint8 msgCode = packet->code;
  quint64 msgData = packet->data;
  const quint32 packetRoomId =
      (payloadLen >= sizeof(SCMessagePacket)) ? packet->roomId : 0;

  // 阶段 2：房间范围下行消息过滤（MSG_HOST_CREATED_GAME 仅在建房流程中或无当前房间时置位 currentRoomId）
  if (msgCode == MSG_HOST_CREATED_GAME) {
    if (packetRoomId != 0) {
      if (RoomManager::instance().isRetiredRoomId(packetRoomId)) {
        DebugHelper::recordTreeLog(
            logFile,
            QString("⏭ [已退役房间] 丢弃旧房间 MSG_HOST_CREATED_GAME (packetRoomId=0x%1)")
                .arg(QString::number(packetRoomId, 16).toUpper()),
            0, true);
        return;
      }
      // N-1：仅在本地正处于建房流程（或当前无房间，如匹配建房）时才置位 currentRoomId
      if (m_hostCreateValidationPending || RoomManager::instance().isCreating() ||
          RoomManager::instance().currentRoomId() == 0) {
        RoomManager::instance().setCurrentRoomId(
            packetRoomId, QStringLiteral("HostCreatedGame"));
      }
    }
  } else {
    const bool isRoomScopedMessage =
        (msgCode == MSG_HOST_JOINED_GAME ||
         msgCode == MSG_CHECK_MAP_CRC ||
         msgCode == MSG_HOST_LEAVE_GAME ||
         msgCode == MSG_PLAYER_LEAVE_GAME ||
         msgCode == MSG_HOST_UNHOST_GAME ||
         msgCode == MSG_ROOM_HOST_CHANGE ||
         msgCode == MSG_REJECT_REJOIN ||
         msgCode == MSG_GAME_STATE_CHANGE ||
         msgCode == MSG_NOT_IN_ROOM ||
         msgCode == MSG_STOP_PROTECTION ||
         msgCode == MSG_PLAYER_REPLACE_OK ||
         msgCode == MSG_SYNC_PROTECTION_TIME ||
         msgCode == MSG_ROOM_SETTINGS_CHANGED);
    if (isRoomScopedMessage && packetRoomId != 0) {
      // R-2：已退役房间消息无论 currentRoomId 是否为 0 一律丢弃，堵住离房后至进新房前的空窗期
      if (RoomManager::instance().isRetiredRoomId(packetRoomId)) {
        DebugHelper::recordTreeLog(
            logFile,
            QString("⏭ [已退役房间] 丢弃旧房间 S_C_MESSAGE (code=%1, packetRoomId=0x%2)")
                .arg(msgCode)
                .arg(QString::number(packetRoomId, 16).toUpper()),
            0, true);
        return;
      }
      const quint32 currentRoomId = RoomManager::instance().currentRoomId();
      if (currentRoomId != 0 && packetRoomId != currentRoomId) {
        DebugHelper::recordTreeLog(
            logFile,
            QString("⏭ [过时消息] 丢弃旧房间 S_C_MESSAGE (code=%1, packetRoomId=0x%2 != currentRoomId=0x%3)")
                .arg(msgCode)
                .arg(QString::number(packetRoomId, 16).toUpper())
                .arg(QString::number(currentRoomId, 16).toUpper()),
            0, true);
        return;
      }
      if (currentRoomId == 0 &&
          (msgCode == MSG_ROOM_HOST_CHANGE || msgCode == MSG_HOST_JOINED_GAME)) {
        RoomManager::instance().setCurrentRoomId(
            packetRoomId, QStringLiteral("RoomMsgSync"));
      }
    }
  }

  // 解析包内携带的 tag 信息（格式: roomName 或 roomName|hostName）
  QString tagInfo =
      QString::fromUtf8(packet->tag, strnlen(packet->tag, sizeof(packet->tag)))
          .trimmed();
  QString tagRoomName = tagInfo.section('|', 0, 0).trimmed();
  QString tagHostName = tagInfo.section('|', 1, 1).trimmed();

  if (msgCode == MSG_HOST_CREATED_GAME) {
    recordCommandTiming(CommandTimingEvent::HostCreatedAckReceived,
                        "客户端收到建房确认");
    const qint64 serverCreateAckAtMs =
        m_commandTimingMs.value(CommandTimingEvent::HostCreatedAckReceived);
    quint16 botPort =
        static_cast<quint16>(qFromBigEndian<quint64>(packet->data));
    if (botPort == 0 && packet->data != 0) {
      botPort = static_cast<quint16>(packet->data);
    }

    QString serverRoomName;
    const QString roomTagPrefix = "ROOM:";
    bool roomTagPresent = false;
    bool roomTagDecodeValid = false;
    QByteArray encodedRoomName;
    if (tagInfo.startsWith(roomTagPrefix)) {
      roomTagPresent = true;
      encodedRoomName = tagInfo.mid(roomTagPrefix.size()).toLatin1();
      const QByteArray decodedRoomName = QByteArray::fromBase64(
          encodedRoomName, QByteArray::Base64UrlEncoding);
      roomTagDecodeValid =
          !decodedRoomName.isEmpty() &&
          decodedRoomName.toBase64(QByteArray::Base64UrlEncoding |
                                   QByteArray::OmitTrailingEquals) ==
              encodedRoomName;
      if (roomTagDecodeValid) {
        serverRoomName = QString::fromUtf8(decodedRoomName).trimmed();
      }
    } else {
      serverRoomName = tagRoomName;
    }

    const QString localExpectedRoomName = m_expectedHostRoomName;
    const QByteArray rawTagBytes(packet->tag,
                                 strnlen(packet->tag, sizeof(packet->tag)));
    const bool namesMatch =
        compareCreatedRoomInfo(localExpectedRoomName, serverRoomName);
    DebugHelper::recordTreeLog(
        logFile, "┌─ 🧾 [建房回执诊断] 收到 MSG_HOST_CREATED_GAME", 0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("📦 协议数据: code=%1 | data=%2 | 端口=%3")
            .arg(msgCode)
            .arg(msgData)
            .arg(botPort),
        1);
    DebugHelper::recordTreeLog(logFile,
                               QString("🏷 原始 tag: [%1] | UTF-8 长度=%2")
                                   .arg(QString::fromUtf8(rawTagBytes).isEmpty()
                                            ? "空"
                                            : QString::fromUtf8(rawTagBytes))
                                   .arg(rawTagBytes.size()),
                               1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("🔐 房名字段: ROOM 标签=%1 | Base64URL=%2 | 解码结果=[%3]")
            .arg(roomTagPresent ? "存在" : "缺失")
            .arg(roomTagDecodeValid ? "有效" : "无效/未使用")
            .arg(serverRoomName.isEmpty() ? "空" : serverRoomName),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("🏠 客户端预期: [%1] | %2 字节")
            .arg(localExpectedRoomName.isEmpty() ? "空" : localExpectedRoomName)
            .arg(localExpectedRoomName.toUtf8().size()),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("🚦 校验状态: pending=%1 | token=%2 | 比较结果=%3")
            .arg(m_hostCreateValidationPending ? "true" : "false")
            .arg(m_hostCreateValidationToken)
            .arg(namesMatch ? "一致" : "不一致"),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("🧭 判定: %1")
            .arg(namesMatch ? "房名通过，继续检查端口并等待/派发 ENTER_ROOM"
                            : (localExpectedRoomName.trimmed().isEmpty()
                                   ? "没有本地预期房名，拒绝进房"
                                   : (serverRoomName.trimmed().isEmpty()
                                          ? "回执未携带可用服务器房名，拒绝进房"
                                          : "两端房名不同，拒绝进房"))),
        1, true);

    if (!m_hostCreateValidationPending ||
        !compareCreatedRoomInfo(localExpectedRoomName, serverRoomName)) {
      if (!m_hostCreateValidationPending) {
        DebugHelper::recordTreeLog(
            logFile,
            "└─ ❌ 收到建房回执但没有对应的本地待校验请求，拒绝继续进房", 0,
            true);
      }
      rollbackMismatchedRoomCreation(localExpectedRoomName, serverRoomName);
      return;
    }

    if (botPort == 0) {
      DebugHelper::recordTreeLog(
          logFile, "└─ ❌ 服务器建房回执端口无效，停止进房并回滚建房", 0, true);
      rollbackMismatchedRoomCreation(localExpectedRoomName, serverRoomName);
      return;
    }

    m_hostCreateValidationPending = false;
    m_expectedHostRoomName.clear();
    m_validatedHostRoomName = serverRoomName;
    m_hostCreateValidationPassed = !m_validatedHostRoomName.isEmpty();
    if (!m_hostCreateValidationPassed) {
      DebugHelper::recordTreeLog(
          logFile, "└─ ❌ 服务器建房回执未包含房间名，拒绝继续进房", 0, true);
      rollbackMismatchedRoomCreation(localExpectedRoomName,
                                     RoomManager::instance().roomName());
      return;
    }

    const QString pendingEnterRoomName = m_pendingServerEnterRoomName;
    m_pendingServerEnterRoomName.clear();
    if (!pendingEnterRoomName.isEmpty()) {
      if (!dispatchValidatedHostEnterRoom(pendingEnterRoomName)) {
        return;
      }
    } else {
      const quint64 validationToken = m_hostCreateValidationToken;
      QTimer::singleShot(10000, this, [this, validationToken]() {
        if (m_hostCreateValidationToken != validationToken ||
            !m_hostCreateValidationPassed) {
          return;
        }
        m_hostCreateValidationPassed = false;
        m_validatedHostRoomName.clear();
        DebugHelper::recordTreeLog(
            "server_command",
            "⌛ [进房门控] 等待 ENTER_ROOM 超时，已清除本次建房校验状态", 0,
            true);
      });
    }

    DebugHelper::recordTreeLog(
        logFile, "┌─ 📥 [TCP] 收到房间开启通知 (MSG_HOST_CREATED_GAME)", 0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🕒 [房间命令时序] 客户端收到建房确认UTC=%1 | epoch_ms=%2 | "
                "建房命令发送至确认耗时=%3 ms")
            .arg(QDateTime::fromMSecsSinceEpoch(serverCreateAckAtMs, Qt::UTC)
                     .toString(Qt::ISODateWithMs))
            .arg(serverCreateAckAtMs)
            .arg(m_commandTimingMs.value(CommandTimingEvent::HostCommandSent) >
                         0
                     ? serverCreateAckAtMs -
                           m_commandTimingMs.value(
                               CommandTimingEvent::HostCommandSent)
                     : -1),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 📄 原始数值: 0x%1 (%2)")
            .arg(QString::number(packet->data, 16).toUpper())
            .arg(packet->data),
        1);
    DebugHelper::recordTreeLog(
        logFile, QString("├─ 🔌 解析动态端口: %1").arg(botPort), 1);

    QString roomName = RoomManager::instance().roomName();
    QString finalRoomName = serverRoomName;
    if (finalRoomName.isEmpty()) {
      finalRoomName = roomName.isEmpty()
                          ? RoomManager::instance().lastRoomName()
                          : roomName;
    }

    // 记录该房间在映射表中的初始状态
    {
      QMutexLocker locker(&m_stateMutex);
      if (!finalRoomName.isEmpty()) {
        m_roomGameStates[finalRoomName.toLower()] = GAME_STATE_INROOM;
      }
    }

    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🏠 目标房间: %1 (当前: %2)")
            .arg(finalRoomName, roomName.isEmpty() ? "空" : roomName),
        1);
    DebugHelper::recordTreeLog(
        logFile, "└─ 🚀 通知 RoomManager 发起进房连接 (joinGameRoom)", 0, true);

    QMetaObject::invokeMethod(
        &RoomManager::instance(), "joinGameRoom", Qt::QueuedConnection,
        Q_ARG(QString, finalRoomName), Q_ARG(quint16, botPort));
  } else if (msgCode == MSG_CHECK_MAP_CRC) {
    quint32 serverCrc = static_cast<quint32>(msgData & 0xFFFFFFFF);
    QString crcHex =
        QString("0x%1").arg(QString::number(serverCrc, 16).toUpper());
    RoomManager::JoinSource currentSource =
        RoomManager::instance().joinSource();

    DebugHelper::recordTreeLog(
        logFile,
        QString("┌─ 📥 [TCP] 收到服务端地图校验值广播 (MSG_CHECK_MAP_CRC): %1")
            .arg(crcHex),
        0);

    if (currentSource == RoomManager::JoinSource::War3Client ||
        currentSource == RoomManager::JoinSource::Unknown) {
      DebugHelper::recordTreeLog(
          logFile,
          "└─ ⏭ 当前来源为 War3Client 或未知来源，跳过 Launcher 地图校验", 0,
          true);
      return;
    }

    DebugHelper::recordTreeLog(
        logFile,
        QString(
            "└─ ✅ 当前来源 [%1] 需要校验，通知 RoomManager 执行 verifyMapCrc")
            .arg(static_cast<int>(currentSource)),
        0, true);

    QMetaObject::invokeMethod(&RoomManager::instance(), "verifyMapCrc",
                              Qt::QueuedConnection, Q_ARG(quint32, serverCrc));
  } else if (msgCode == MSG_HOST_JOINED_GAME) {
    recordCommandTiming(CommandTimingEvent::HostJoinedNoticeReceived,
                        "客户端收到房主进房通知");
    const qint64 hostJoinedAtMs =
        m_commandTimingMs.value(CommandTimingEvent::HostJoinedNoticeReceived);
    bool isMigration = (msgData == 1);
    IpcMessageType type =
        isMigration ? MSG_TYPE_ROOM_HOT_REFRESH : MSG_TYPE_HOST_JOINED_GAME;
    QString actionLabel =
        isMigration ? "房主交接完成 (热更新模式)" : "房主已进入游戏 (常规模式)";

    DebugHelper::recordTreeLog(
        logFile, QString("┌─ 📥 [TCP] 收到房主进房通知: %1").arg(actionLabel),
        0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🕒 [房间命令时序] 客户端收到房主进房通知UTC=%1 | "
                "epoch_ms=%2 | 距建房确认=%3 ms")
            .arg(QDateTime::fromMSecsSinceEpoch(hostJoinedAtMs, Qt::UTC)
                     .toString(Qt::ISODateWithMs))
            .arg(hostJoinedAtMs)
            .arg(m_commandTimingMs.value(
                     CommandTimingEvent::HostCreatedAckReceived) > 0
                     ? hostJoinedAtMs -
                           m_commandTimingMs.value(
                               CommandTimingEvent::HostCreatedAckReceived)
                     : -1),
        1);
    DebugHelper::recordTreeLog(
        logFile, QString("├─ ⏰ 关联时间戳/状态: %1").arg(msgData), 1);

    emit RoomManager::instance().roomCreatedSuccessfully(isMigration);

    bool success = sendIpcBufferMessage(type, &msgData, sizeof(uint64_t));

    if (success) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("└─ ✅ [IPC Buffer] %1 事件已同步至 DLL 队列")
              .arg(isMigration ? "房主交接" : "房主进入"),
          0, true);
    } else {
      DebugHelper::recordTreeLog(
          logFile,
          "└─ ❌ [IPC Buffer] 房主进房消息转发失败 (缓冲区积压或内存未就绪)", 0,
          true);
    }
  } else if (msgCode == MSG_HOST_UNHOST_GAME) {
    m_expectedHostRoomName.clear();
    m_validatedHostRoomName.clear();
    m_pendingServerEnterRoomName.clear();
    ++m_hostCreateValidationToken;
    m_hostCreateValidationPending = false;
    m_hostCreateValidationPassed = false;
    DebugHelper::recordTreeLog(
        logFile, "┌─ 📥 [TCP] 收到取消房间确认 (MSG_HOST_UNHOST_GAME)", 0);
    bool success = sendIpcBufferMessage(MSG_TYPE_HOST_UNHOST_GAME, nullptr, 0);

    if (success) {
      DebugHelper::recordTreeLog(
          logFile, "└─ ✅ [IPC Buffer] 取消房间事件已成功派发至 DLL 队列", 0,
          true);
    } else {
      DebugHelper::recordTreeLog(
          logFile, "└─ ❌ [IPC Buffer] 转发取消房间消息失败 (共享内存未就绪)",
          0, true);
    }

    // 清理当前房间的状态映射
    QString targetRoom = tagRoomName.isEmpty()
                             ? RoomManager::instance().roomName()
                             : tagRoomName;
    clearGameState(targetRoom);

    emit unhostResponseReceived();
  } else if (msgCode == MSG_HOST_LEAVE_GAME) {
    quint8 newHostPid = static_cast<quint8>(msgData & 0xFF);
    DebugHelper::recordTreeLog(
        logFile, "┌─ 📥 [TCP] 收到房主离开通知 (MSG_HOST_LEAVE_GAME)", 0);
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ 📄 原始数值: %1").arg(msgData), 1);
    DebugHelper::recordTreeLog(
        logFile, QString("└─ 👑 继承新房主 PID: %1").arg(newHostPid), 0, true);

    // 重置房间的房主信息
    RoomManager::instance().updateHostByPid(newHostPid);

    // 仅清理当前房间的状态记录
    QString curRoom = tagRoomName.isEmpty() ? RoomManager::instance().roomName()
                                            : tagRoomName;
    clearGameState(curRoom);
  } else if (msgCode == MSG_PLAYER_LEAVE_GAME) {
    quint64 leaveTimestamp = msgData >> 8;
    quint8 reasonCode = static_cast<quint8>(msgData & 0xFF);
    DisconnectFlag disconnectFlag = static_cast<DisconnectFlag>(reasonCode);

    QString timeStr = QDateTime::fromMSecsSinceEpoch(leaveTimestamp)
                          .toString("yyyy-MM-dd hh:mm:ss.zzz");
    QString reasonStr = "未知原因";
    if (disconnectFlag == Flag_UserKicked) {
      reasonStr = "被房主踢出房间 (Flag_UserKicked)";
    } else if (disconnectFlag == Flag_UserLeft) {
      reasonStr = "正常主动离开房间 (Flag_UserLeft)";
    } else if (disconnectFlag == Flag_GhostSession) {
      reasonStr = "幽灵残留会话清理 (Flag_GhostSession)";
    }

    DebugHelper::recordTreeLog(
        logFile, "┌─ 📥 [TCP] 收到玩家/房主离开通知 (MSG_PLAYER_LEAVE_GAME)",
        0);
    DebugHelper::recordTreeLog(
        logFile, QString("├─ 📄 原始打包数值: %1").arg(msgData), 1);
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ ⏰ 离开绝对时间: %1 (原始戳: %2)")
                                   .arg(timeStr)
                                   .arg(leaveTimestamp),
                               1);
    DebugHelper::recordTreeLog(logFile,
                               QString("└─ 🎯 判定断开原因: [%1] (代码: %2)")
                                   .arg(reasonStr)
                                   .arg(reasonCode),
                               0, true);

    // 仅清理指定房间状态
    QString curRoom = tagRoomName.isEmpty() ? RoomManager::instance().roomName()
                                            : tagRoomName;
    clearGameState(curRoom);
  } else if (msgCode == MSG_ROOM_HOST_CHANGE) {
    quint8 newHostPid = static_cast<quint8>(msgData & 0xFF);
    bool amIHeir = (newHostPid == RoomManager::instance().myPid());
    RoomManager::instance().setIsOnHost(
        amIHeir, "NetworkManager Room Host Change From Dll");

    QString newHostName =
        amIHeir ? GlobalConfig::instance().userName()
                : RoomManager::instance().getPlayerName(newHostPid);

    DebugHelper::recordTreeLog(
        logFile, "┌─ 📣 [TCP] 收到房主变更广播 (MSG_ROOM_HOST_CHANGE)", 0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🎯 继承 PID: %1 | 身份判别: %2")
            .arg(newHostPid)
            .arg(amIHeir ? "👑 成为新房主" : "👤 普通成员"),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 👤 解析房主名称: %1")
            .arg(newHostName.isEmpty() ? "空" : newHostName),
        1);

    QMetaObject::invokeMethod(
        &RoomManager::instance(),
        []() { emit RoomManager::instance().slotUpdated(); },
        Qt::QueuedConnection);
    if (newHostName.isEmpty()) {
      DebugHelper::recordTreeLog(
          logFile, "└─ ❌ 获取新房主名称失败，中止变更派发", 0, true);
      return;
    }

    DebugHelper::recordTreeLog(
        logFile, "└─ ✅ 房主状态变更完毕，派发 roomHostChanged 信号", 0, true);
    QMetaObject::invokeMethod(
        &RoomManager::instance(),
        [amIHeir, newHostName]() {
          emit RoomManager::instance().roomHostChanged(amIHeir, newHostName);
        },
        Qt::QueuedConnection);
  } else if (msgCode == MSG_ROOM_SETTINGS_CHANGED) {
    QString serverRoomName;
    const QString roomTagPrefix = "ROOM:";
    if (tagInfo.startsWith(roomTagPrefix)) {
      const QByteArray encodedRoomName =
          tagInfo.mid(roomTagPrefix.size()).toLatin1();
      const QByteArray decodedRoomName = QByteArray::fromBase64(
          encodedRoomName, QByteArray::Base64UrlEncoding);
      if (!decodedRoomName.isEmpty()) {
        serverRoomName = QString::fromUtf8(decodedRoomName).trimmed();
      }
    } else if (!tagRoomName.isEmpty()) {
      serverRoomName = tagRoomName;
    }

    const bool hasPassword = (msgData != 0);
    DebugHelper::recordTreeLog(
        logFile, "┌─ ♻ [TCP] 收到房间设置热更新 (MSG_ROOM_SETTINGS_CHANGED)",
        0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🏠 新房名: [%1]")
            .arg(serverRoomName.isEmpty() ? "空" : serverRoomName),
        1);
    DebugHelper::recordTreeLog(
        logFile, QString("└─ 🔐 是否有密码: %1").arg(hasPassword ? "是" : "否"),
        0, true);

    if (serverRoomName.isEmpty()) {
      return;
    }

    const QString oldRoomName = RoomManager::instance().roomName();
    if (!oldRoomName.isEmpty() &&
        oldRoomName.compare(serverRoomName, Qt::CaseInsensitive) != 0) {
      clearGameState(oldRoomName);
    }
    setGameState(serverRoomName, GAME_STATE_INROOM);
    setExpectedHostRoomName(serverRoomName);

    QString bracketToken;
    QString customName = serverRoomName;
    if (serverRoomName.startsWith(QLatin1Char('['))) {
      const int closeIdx = serverRoomName.indexOf(QLatin1Char(']'));
      if (closeIdx > 1) {
        bracketToken = serverRoomName.mid(1, closeIdx - 1).trimmed();
        customName = serverRoomName.mid(closeIdx + 1).trimmed();
      }
    }

    // bracketToken 形如 AP83 / APTB83 / SOLO83，需拆成 selectedMode +
    // selectedMap
    if (!bracketToken.isEmpty()) {
      static QRegularExpression modeRegex(
          QStringLiteral("^([a-zA-Z]+)(\\d*)([a-zA-Z]*)$"),
          QRegularExpression::CaseInsensitiveOption);
      const QRegularExpressionMatch modeMatch = modeRegex.match(bracketToken);
      if (modeMatch.hasMatch()) {
        const QString prefixMode = modeMatch.captured(1).toUpper();
        const QString mapAlias = modeMatch.captured(2);
        const QString suffixMode = modeMatch.captured(3).toUpper();
        RoomManager::instance().setSelectedMode(
            prefixMode + suffixMode, "NetworkManager Room Settings Changed");
        if (mapAlias == QLatin1String("83")) {
          RoomManager::instance().setSelectedMap(
              QStringLiteral("DotA v6.83d.w3x"),
              "NetworkManager Room Settings Changed");
        }
      }
    }
    if (!customName.isEmpty()) {
      RoomManager::instance().setSendName(
          customName, "NetworkManager Room Settings Changed");
    }
    if (!hasPassword) {
      RoomManager::instance().setSendPassword(
          QString(), "NetworkManager Room Settings Changed");
    }
    RoomManager::instance().setRoomName(serverRoomName,
                                        "NetworkManager Room Settings Changed");
    RoomManager::instance().syncConfirmedRoomSettings(serverRoomName,
                                                      hasPassword);
    QMetaObject::invokeMethod(
        &RoomManager::instance(),
        [serverRoomName, hasPassword]() {
          emit RoomManager::instance().roomSettingsUpdated(serverRoomName,
                                                           hasPassword);
        },
        Qt::QueuedConnection);
  } else if (msgCode == MSG_PLAYER_REPLACE_OK) {
    if (!RoomManager::instance().isLaunching())
      return;
    DebugHelper::recordTreeLog(logFile,
                               "📣 [TCP] 收到虚拟槽位替换确认 "
                               "(MSG_PLAYER_REPLACE_OK)，更新启动进度为 255%",
                               0, true);
    sendLaunchProgress(255, LSC_PLAYER_AUTO_READY_AND_REPLACE_SLOT_WAS_SUCCESS,
                       false);
    RoomManager::instance().confirmGameConnection();
  } else if (msgCode == MSG_SYNC_PROTECTION_TIME) {
    uint8_t remaining = static_cast<uint8_t>(msgData & 0xFF);

    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (!sharedData)
      return;

    sharedData->protectionCountdown = remaining;
    DebugHelper::recordTreeLog(
        "launch_process_tick",
        QString("⏱ [SHM同步] 更新启动保护倒计时: %1s").arg(remaining), 0, true);
  } else if (msgCode == MSG_GAME_STATE_CHANGE) {
    GameState newState = static_cast<GameState>(msgData & 0xFF);

    // 1. 提取包头/tag 中携带的权威房间与房主标识
    QString syncRoomName = tagRoomName;
    QString syncHostName = tagHostName;

    // 如果服务端未附带房间名，回退使用本地当前房间名
    if (syncRoomName.isEmpty()) {
      syncRoomName = RoomManager::instance().roomName();
      if (syncRoomName.isEmpty()) {
        syncRoomName = RoomManager::instance().lastRoomName();
      }
    }

    // 2. 线程安全写入本地房间状态哈希表
    {
      QMutexLocker locker(&m_stateMutex);
      if (!syncRoomName.isEmpty()) {
        m_roomGameStates[syncRoomName.toLower()] = newState;
        if (!syncHostName.isEmpty()) {
          m_roomHostMap[syncRoomName.toLower()] = syncHostName;
        }
      }
    }

    QString stateName;
    switch (newState) {
    case GAME_STATE_IDLE:
      stateName = "IDLE (空闲大厅)";
      break;
    case GAME_STATE_INROOM:
      stateName = "INROOM (房间等待)";
      break;
    case GAME_STATE_STARTING:
      stateName = "STARTING (启动拉起)";
      break;
    case GAME_STATE_LOADING:
      stateName = "LOADING (地图加载)";
      break;
    case GAME_STATE_STARTED:
      stateName = "STARTED (对局进行中)";
      break;
    case GAME_STATE_FINISHED:
      stateName = "FINISHED (对局结算)";
      break;
    default:
      stateName = QString("UNKNOWN (%1)").arg(static_cast<int>(newState));
      break;
    }

    DebugHelper::recordTreeLog(
        logFile,
        QString("┌─ 📣 [TCP] 收到房间 [%1] 状态变更 -> %2 (房主: %3)")
            .arg(syncRoomName.isEmpty() ? "未知房间" : syncRoomName, stateName,
                 syncHostName.isEmpty() ? "未知" : syncHostName),
        0);

    // 3.
    // 无论是否为本地房间，均派发携带房间与房主信息的全量信号供外界/QML独立监听
    emit gameStateChanged(newState, syncRoomName, syncHostName);

    // 4. 【多机器人隔离核心】：判断当前状态包是否属于我所在的房间
    QString myCurrentRoom = RoomManager::instance().roomName();
    if (myCurrentRoom.isEmpty()) {
      myCurrentRoom = RoomManager::instance().lastRoomName();
    }

    bool isTargetingMyRoom =
        !myCurrentRoom.isEmpty() &&
        (syncRoomName.compare(myCurrentRoom, Qt::CaseInsensitive) == 0);

    // 如果变动的不是我所在的房间，直接结束，严禁干扰本地 RoomManager 的 UI
    // 及进程状态！
    if (!isTargetingMyRoom) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("└─ ℹ [多房间隔离] 状态变更属于房间 [%1]，当前本地房间为 "
                  "[%2]，跳过本端流程干预")
              .arg(syncRoomName,
                   myCurrentRoom.isEmpty() ? "大厅" : myCurrentRoom),
          0, true);
      return;
    }

    // 5. 命中本地房间，驱动 RoomManager 进行状态流转
    switch (newState) {
    case GAME_STATE_INROOM:
      if (!RoomManager::instance().isInRoom()) {
        DebugHelper::recordTreeLog(
            logFile,
            "└─ 🛰 [状态自动修正] 检测到魔兽已物理进房，同步开启 Launcher 房间 "
            "UI",
            0, true);
        RoomManager::instance().setIsInRoom(
            true, "NetworkManager Change Game State In Room");
      } else {
        DebugHelper::recordTreeLog(
            logFile, "└─ ✅ 本地已在房间内，状态保持同步", 0, true);
      }
      RoomManager::instance().setIsInGame(
          false, "NetworkManager Change Game State Out Room");
      RoomManager::instance().setIsLaunching(false,
                                             "NetworkManager Revert To InRoom");
      break;

    case GAME_STATE_STARTING:
      DebugHelper::recordTreeLog(
          logFile, "└─ 🎬 游戏进程状态: 正在唤醒拉起游戏客户端...", 0, true);
      RoomManager::instance().setIsLaunching(
          true, "NetworkManager Change Game State Starting");
      RoomManager::instance().setIsInGame(
          false, "NetworkManager Change Game State Starting");
      RoomManager::instance().setIsEditingSettings(
          false, "NetworkManager Change Game State Starting");
      break;

    case GAME_STATE_LOADING:
      DebugHelper::recordTreeLog(
          logFile, "└─ 🎮 游戏进程状态: 正在读取地图数据...", 0, true);
      RoomManager::instance().setIsLaunching(
          true, "NetworkManager Change Game State Loading");
      RoomManager::instance().setIsInGame(
          false, "NetworkManager Change Game State Loading");
      RoomManager::instance().setIsEditingSettings(
          false, "NetworkManager Change Game State Loading");
      break;

    case GAME_STATE_STARTED:
      if (!RoomManager::instance().isInRoom()) {
        DebugHelper::recordTreeLog(
            logFile, "[状态同步] 房间已清理，忽略迟到的开局通知", 0, true);
        break;
      }
      DebugHelper::recordTreeLog(
          logFile, "└─ ⚔ 游戏进程状态: 战斗正式打响，切换至对局状态", 0, true);
      RoomManager::instance().confirmGameConnection();
      RoomManager::instance().finishLaunch(
          "NetworkManager Game Started Launch Finished");
      RoomManager::instance().setIsInGame(
          true, "NetworkManager Change Game State Started");
      RoomManager::instance().setIsEditingSettings(
          false, "NetworkManager Change Game State Started");
      RoomManager::instance().setIsChatPopupVisible(
          false, "NetworkManager Change Game State Started");
      RoomManager::instance().setIsScorePopupVisible(
          false, "NetworkManager Change Game State Started");
      break;

    case GAME_STATE_FINISHED:
    case GAME_STATE_IDLE:
      if (RoomManager::instance().isInRoom() ||
          RoomManager::instance().isInGame()) {
        DebugHelper::recordTreeLog(
            logFile, "└─ 🏠 状态回归: 对局结束或处于空闲，执行本地房间数据清理",
            0, true);
        RoomManager::instance().cleanup();
        clearGameState(syncRoomName);
      } else {
        DebugHelper::recordTreeLog(
            logFile, "└─ 🏠 状态回归: 当前已处于空闲大厅", 0, true);
      }
      break;

    default:
      DebugHelper::recordTreeLog(
          logFile,
          QString("└─ ⚠ 捕获未定义的未知游戏状态码: %1，保持当前状态不变")
              .arg(static_cast<int>(newState)),
          0, true);
      break;
    }
  } else if (msgCode == MSG_REJECT_REJOIN) {
    quint32 remainingMs = static_cast<quint32>(msgData & 0xFFFFFFFF);
    DebugHelper::recordTreeLog(logFile,
                               QString("📣 [TCP] 收到拒绝重入房间消息 "
                                       "(MSG_REJECT_REJOIN) | 冷却剩余: %1 ms")
                                   .arg(remainingMs),
                               0, true);
    emit RoomManager::instance().rejoinRejected(remainingMs);
  } else if (msgCode == MSG_STOP_PROTECTION) {
    DebugHelper::recordTreeLog(
        logFile, "🛡 [服务端指令] 120s 启动保护期已过，已解除本地 DLL 拦截状态",
        0, true);
    IpcManager::instance().setProtectionStatus(false);
    m_isLaunchProtecting = false;
    m_lockedPlayerList.clear();
    RoomManager::instance().expireLaunchProtection();
  }
}

void NetworkManager::handleCustomUIMessageResponse(
    const SCCustomUIMessagePacket *packet) {
  QString id =
      QString::fromUtf8(packet->id, strnlen(packet->id, sizeof(packet->id)))
          .trimmed();
  QString text = QString::fromUtf8(packet->text,
                                   strnlen(packet->text, sizeof(packet->text)))
                     .trimmed();

  quint32 color = packet->color;
  quint32 duration = packet->duration;
  quint8 effects = packet->effects;
  int fontSize = packet->fontSize;

  QString logFile = "custom_ui_message";

  DebugHelper::recordTreeLog(logFile, "📥 [TCP] 收到自定义 UI 消息", 0, false);
  DebugHelper::recordTreeLog(logFile, QString("标识 ID  : %1").arg(id), 1,
                             false);
  DebugHelper::recordTreeLog(logFile, QString("消息内容 : %1").arg(text), 1,
                             false);
  DebugHelper::recordTreeLog(
      logFile,
      QString("颜色数值 : 0x%1")
          .arg(QString::number(color, 16).toUpper().rightJustified(8, '0')),
      1, false);
  DebugHelper::recordTreeLog(logFile, QString("显示时长 : %1 ms").arg(duration),
                             1, false);
  DebugHelper::recordTreeLog(logFile, QString("特效掩码 : %1").arg(effects), 1,
                             false);
  DebugHelper::recordTreeLog(logFile, QString("字体大小 : %1 pt").arg(fontSize),
                             1, false);

  DebugHelper::recordTreeLog(
      logFile,
      "IPC 动作 : 已投递到共享内存缓冲区 (MSG_TYPE_SHOW_CUSTOM_UI_MSG)", 1,
      true);

  sendIpcBufferMessage(MSG_TYPE_SHOW_CUSTOM_UI_MSG, packet,
                       sizeof(SCCustomUIMessagePacket));

  m_lastCustomUIMessageTime =
      QDateTime::currentMSecsSinceEpoch() + packet->duration + 3000;
}

void NetworkManager::handleErrorResponse(const SCMessagePacket *packet,
                                         quint16 payloadLen) {
  if (!packet)
    return;

  const QString logFile = "server_error";
  ErrorCode code = static_cast<ErrorCode>(packet->code);
  const quint32 packetRoomId =
      (payloadLen >= sizeof(SCMessagePacket)) ? packet->roomId : 0;

  // 0. 操作成功直接快速闭环
  if (code == ERR_OK) {
    DebugHelper::recordTreeLog(
        logFile, "✅ [TCP] 服务端响应: 操作成功 (ERR_OK)", 0, true);
    return;
  }

  // 阶段 2：房间范围错误码过滤（ERR_ROOM_EXPIRED 及全局错误不丢弃）
  const bool isGlobalError =
      (code == ERR_ROOM_EXPIRED ||
       code == ERR_DUPLICATE_CLIENTID ||
       code == ERR_INVALID_SESSION ||
       code == ERR_ALREADY_IN_QUEUE ||
       code == ERR_NOT_IN_QUEUE ||
       code == ERR_MATCH_PROPOSAL_INVALID ||
       code == ERR_PARTY_NOT_SUPPORTED ||
       code == ERR_MATCH_COOLDOWN ||
       code == ERR_NO_BOTS_AVAILABLE ||
       code == ERR_VERSION_SWITCH_FAILED ||
       code == ERR_BANNED_USER);
  if (!isGlobalError && packetRoomId != 0) {
    // R-2：已退役房间的错误包无论 currentRoomId 是否为 0 一律丢弃
    if (RoomManager::instance().isRetiredRoomId(packetRoomId)) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("⏭ [已退役房间] 丢弃旧房间 S_C_ERROR (code=%1, packetRoomId=0x%2)")
              .arg(static_cast<int>(code))
              .arg(QString::number(packetRoomId, 16).toUpper()),
          0, true);
      return;
    }
    const quint32 currentRoomId = RoomManager::instance().currentRoomId();
    if (currentRoomId != 0 && packetRoomId != currentRoomId) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("⏭ [过时错误] 丢弃旧房间 S_C_ERROR (code=%1, packetRoomId=0x%2 != currentRoomId=0x%3)")
              .arg(static_cast<int>(code))
              .arg(QString::number(packetRoomId, 16).toUpper())
              .arg(QString::number(currentRoomId, 16).toUpper()),
          0, true);
      return;
    }
  }

  // 提取标签
  QString tag =
      QString::fromUtf8(packet->tag, strnlen(packet->tag, sizeof(packet->tag)))
          .trimmed();
  QString typeHex =
      QString("0x%1").arg(packet->type, 2, 16, QLatin1Char('0')).toUpper();
  QString codeEnumName = errorCodeToString(code);
  QString errorMsg = getErrorMessage(code);

  if (m_hostCreateValidationPending &&
      tag.contains("cmd=/host", Qt::CaseInsensitive)) {
    m_expectedHostRoomName.clear();
    m_pendingServerEnterRoomName.clear();
    ++m_hostCreateValidationToken;
    m_hostCreateValidationPending = false;
    m_hostCreateValidationPassed = false;
    m_validatedHostRoomName.clear();
  }

  const bool isRoomsetError = tag.contains("cmd=/roomset", Qt::CaseInsensitive);
  if (isRoomsetError) {
    RoomManager::instance().clearPendingRoomSettingsPassword();
    QMetaObject::invokeMethod(
        &RoomManager::instance(),
        [errorMsg, code]() {
          emit RoomManager::instance().roomSettingsUpdateFailed(
              errorMsg, static_cast<int>(code));
        },
        Qt::QueuedConnection);
  }

  // 阶段 2（R-3）：区分“无会话”与“实际在另一房间”两种 ERR_ROOM_EXPIRED 场景
  if (code == ERR_ROOM_EXPIRED) {
    const quint32 localRoomId = RoomManager::instance().currentRoomId();
    // 仅当本地确在某个房间、且 Bot 回报的是另一个尚未退役的房间时才重同步；
    // 本地已离房（roomId=0）或回报的是刚离开的旧房（已退役），都按“无会话”处理，避免离房后又认回旧房
    const bool hasNoSession = (packetRoomId == 0 || packetRoomId == localRoomId || localRoomId == 0 ||
                               RoomManager::instance().isRetiredRoomId(packetRoomId));
    DebugHelper::recordTreeLog(
        logFile,
        QString("⏭ [ERR_ROOM_EXPIRED] 房间已变更，指令未执行 (tag=%1, packetRoomId=0x%2, localRoomId=0x%3, mode=%4)")
            .arg(tag.isEmpty() ? "空" : tag,
                 QString::number(packetRoomId, 16).toUpper(),
                 QString::number(localRoomId, 16).toUpper(),
                 hasNoSession ? QStringLiteral("无会话-清理") : QStringLiteral("重同步-不清场")),
        0, true);
    if (!hasNoSession) {
      RoomManager::instance().setCurrentRoomId(
          packetRoomId, QStringLiteral("ErrRoomExpiredResync"));
    }
    QMetaObject::invokeMethod(
        &RoomManager::instance(),
        [errorMsg, hasNoSession]() {
          RoomManager &rm = RoomManager::instance();
          if (hasNoSession) {
            // 已不在房间（如刚离房后的迟到回包）：静默收尾，不再弹“房间已变更”
            if (!rm.isInRoom()) {
              return;
            }
            rm.setCurrentRoomId(0, QStringLiteral("ErrRoomExpired"));
            if (!rm.isInGame()) {
              rm.cleanup(true);
            }
          }
          emit rm.showMessage(errorMsg, 3);
        },
        Qt::QueuedConnection);
    return;
  }

  // 1. 致命异常捕获与会话重置
  if (code == ERR_DUPLICATE_CLIENTID) {
    DebugHelper::recordTreeLog(logFile,
                               "┌─ 🚨 [ERR_DUPLICATE_CLIENTID] 硬件客户端标识 "
                               "(ClientId) 与服务端记录冲突！",
                               0);
    DebugHelper::recordTreeLog(
        logFile, "├─ 动作处理: 正在重置本地 ClientId 并重新向服务端发起注册...",
        1);
    DebugHelper::recordTreeLog(
        logFile,
        "└─ 上下文说明: 服务端因检测到设备唯一标识重复而拒绝了本次会话", 0,
        true);

    DebugHelper::recordTreeLog(
        "server_register",
        "🚨 [冲突拦截] 收到 ERR_DUPLICATE_CLIENTID，重新生成 ClientId "
        "并重新注册",
        0, true);
    GlobalConfig::instance().resetClientId();
    m_registrationState = Unregistered;
    registerToServer();
    return;
  } else if (code == ERR_INVALID_SESSION) {
    DebugHelper::recordTreeLog(
        logFile, "┌─ 🚨 [ERR_INVALID_SESSION] 会话凭据无效或已在服务端过期", 0);
    DebugHelper::recordTreeLog(
        logFile,
        "└─ 动作处理: 清空本地 SessionId，状态回退至 Unregistered 并重新注册",
        0, true);
    m_sessionId = 0;
    m_registrationState = Unregistered;
    registerToServer();
    return;
  }

  // 2. 格式化日志树根节点
  DebugHelper::recordTreeLog(logFile, "┌─ ❌ [TCP 服务端报错]", 0);
  DebugHelper::recordTreeLog(logFile, QString("├─ 报文类型 : %1").arg(typeHex),
                             1);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 错误编码 : %1 (%2)")
                                 .arg(codeEnumName)
                                 .arg(static_cast<int>(code)),
                             1);
  DebugHelper::recordTreeLog(logFile, QString("├─ 错误文本 : %1").arg(errorMsg),
                             1);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 附加标签 : [%1]").arg(tag.isEmpty() ? "空" : tag),
      1);

  // 3. 结构化错误分发处理
  switch (code) {

  // A. 房间内交互与玩家槽位状态错误
  case ERR_NOT_IN_ROOM: {
    QString triggerCmd = tag.isEmpty() ? "未知指令" : ("/" + tag);
    bool localInRoom = RoomManager::instance().isInRoom();
    QString currentRoom = RoomManager::instance().roomName();

    DebugHelper::recordTreeLog(
        logFile,
        "├─ 🚫 [ERR_NOT_IN_ROOM] 服务端拒绝执行房间内操作: "
        "客户端或玩家未在房间槽位列表中！",
        1);
    DebugHelper::recordTreeLog(
        logFile, QString("│   ├─ 触发指令 : %1").arg(triggerCmd), 1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("│   ├─ 本地处于房间 : %1").arg(localInRoom ? "是" : "否"), 1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("│   └─ 本地房间名称 : [%1]")
            .arg(currentRoom.isEmpty() ? "无" : currentRoom),
        1);

    // 如果客户端本地还认为自己在房间里，但服务端坚称不在房间：执行自愈同步，防止状态卡死
    if (localInRoom && commandNeedInRoom(tag)) {
      DebugHelper::recordTreeLog(
          logFile,
          "├─ 🩹 [状态自愈] 检测到本地状态与服务端失步，正在重置 RoomManager "
          "回到大厅...",
          1);
      RoomManager::instance().cleanup();
    }

    QMetaObject::invokeMethod(
        &RoomManager::instance(),
        [errorMsg]() { emit RoomManager::instance().showMessage(errorMsg, 2); },
        Qt::QueuedConnection); // 警告级别（排队在 cleanup 之后）
    break;
  }

  case ERR_NOT_ROOM_HOST: {
    QString triggerCmd = tag.isEmpty() ? "管理指令" : ("/" + tag);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🛡 [ERR_NOT_ROOM_HOST] 执行指令 [%1] 失败: "
                "该操作需要房主权限，普通成员无法执行")
            .arg(triggerCmd),
        1);
    emit RoomManager::instance().showMessage(errorMsg, 2);
    break;
  }

  case ERR_ALREADY_IN_ROOM:
  case ERR_ALREADY_IN_GAME: {
    DebugHelper::recordTreeLog(
        logFile,
        "├─ ℹ [ERR_ALREADY_IN_ROOM] "
        "玩家当前已在活跃房间或对局中，仅提示警告，保持本地房间状态不变",
        1);
    emit RoomManager::instance().showMessage(errorMsg, 2);
    break;
  }

  case ERR_COOLDOWN: {
    quint32 remaining = static_cast<quint32>(packet->data);
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ ⏳ [ERR_COOLDOWN] 指令触发频率限制 "
                                       "| 目标动作: [%1] | 剩余冷却: %2 毫秒")
                                   .arg(tag.isEmpty() ? "常规指令" : tag)
                                   .arg(remaining),
                               1);

    if (tag == "host") {
      emit RoomManager::instance().roomCreatedFailed(errorMsg,
                                                     static_cast<int>(code));
    } else {
      emit RoomManager::instance().showMessage(errorMsg, 2);
    }
    break;
  }

  case ERR_PERMISSION_DENIED: {
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🚫 [ERR_PERMISSION_DENIED] 服务端拒绝操作: 权限不足 | "
                "附加标签: [%1]")
            .arg(tag),
        1);
    if (tag.contains("cmd=/unhost", Qt::CaseInsensitive)) {
      recordCommandTiming(CommandTimingEvent::PermissionDeniedReceived,
                          "客户端收到 /unhost 权限拒绝");
      const qint64 deniedAtMs =
          m_commandTimingMs.value(CommandTimingEvent::PermissionDeniedReceived);
      RoomManager &roomManager = RoomManager::instance();
      const qint64 unhostSentAtMs =
          m_commandTimingMs.value(CommandTimingEvent::UnhostCommandSent);
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ 🕒 [/unhost 时序诊断] 客户端收到拒绝UTC=%1 | epoch_ms=%2 "
                  "| 最近一次/unhost发送至拒绝耗时=%3 ms")
              .arg(QDateTime::fromMSecsSinceEpoch(deniedAtMs, Qt::UTC)
                       .toString(Qt::ISODateWithMs))
              .arg(deniedAtMs)
              .arg(unhostSentAtMs > 0 ? deniedAtMs - unhostSentAtMs : -1),
          1);
      DebugHelper::recordTreeLog(logFile,
                                 QString("│   ├─ 最近建房命令发送epoch_ms: %1")
                                     .arg(m_commandTimingMs.value(
                                         CommandTimingEvent::HostCommandSent)),
                                 1);
      DebugHelper::recordTreeLog(
          logFile,
          QString("│   ├─ 收到服务端建房确认epoch_ms: %1")
              .arg(m_commandTimingMs.value(
                  CommandTimingEvent::HostCreatedAckReceived)),
          1);
      DebugHelper::recordTreeLog(
          logFile,
          QString("│   ├─ 收到房主进房通知epoch_ms: %1")
              .arg(m_commandTimingMs.value(
                  CommandTimingEvent::HostJoinedNoticeReceived)),
          1);
      DebugHelper::recordTreeLog(logFile,
                                 QString("│   ├─ 本地预置房主状态epoch_ms: %1")
                                     .arg(m_commandTimingMs.value(
                                         CommandTimingEvent::LocalHostFlagSet)),
                                 1);
      DebugHelper::recordTreeLog(
          logFile,
          QString("│   └─ 收到拒绝时客户端状态: isInRoom=%1 | isOnHost=%2 | "
                  "roomName=[%3] | hostName=[%4]")
              .arg(roomManager.isInRoom() ? "true" : "false",
                   roomManager.isOnHost() ? "true" : "false",
                   roomManager.roomName(), roomManager.hostName()),
          1);
    }
    emit RoomManager::instance().showMessage(errorMsg, 2);
    break;
  }

  case ERR_PLAYERS_NOT_READY: {
    DebugHelper::recordTreeLog(
        logFile,
        "├─ ⏳ [ERR_PLAYERS_NOT_READY] 游戏启动中止: 房间内仍有玩家未准备就绪",
        1);
    emit RoomManager::instance().showMessage(errorMsg, 2);
    break;
  }

  case ERR_NOT_ENOUGH_PLAYERS: {
    DebugHelper::recordTreeLog(
        logFile,
        "├─ 👥 [ERR_NOT_ENOUGH_PLAYERS] 游戏启动中止: 房间有效玩家人数不足", 1);
    emit RoomManager::instance().showMessage(errorMsg, 2);
    break;
  }

    // B. 创建房间失败
  case ERR_NO_BOTS_AVAILABLE:
  case ERR_WAIT_HOST_TIMEOUT:
  case ERR_CREATE_ERROR:
  case ERR_TASK_TIMEOUT:
  case ERR_CREATE_INTERRUPTED:
  case ERR_TASK_INTERRUPTED:
  case ERR_BANNED_USER: {
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🏠 [建房失败] 服务端建房流程异常中断 (%1)，正在重置并清理 "
                "RoomManager")
            .arg(getErrorMessage(code)),
        1);
    // 同时发 showMessage：即使 RoomComponent 尚未激活/未收到 roomCreatedFailed，也能弹出提示
    emit RoomManager::instance().showMessage(errorMsg, 3);
    emit RoomManager::instance().roomCreatedFailed(errorMsg,
                                                   static_cast<int>(code));
    break;
  }

  case ERR_MAP_NOT_SUPPORTED:
  case ERR_NAME_TOO_LONG:
  case ERR_GAME_NAME_EXISTS: {
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 📝 [参数校验失败] 房间参数被服务端拒绝 "
                "(地图不支持/名称过长/重名: %1)")
            .arg(getErrorMessage(code)),
        1);
    if (!isRoomsetError) {
      emit RoomManager::instance().roomCreatedFailed(errorMsg,
                                                     static_cast<int>(code));
    }
    break;
  }

    // C. 加入房间失败
  case ERR_GAME_NOT_FOUND:
  case ERR_GAME_FULL:
  case ERR_DUPLICATE_NAME: {
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🚪 [加房失败] 加入目标房间失败 "
                "(未找到/已满员/重名: %1)，清理进房状态")
            .arg(getErrorMessage(code)),
        1);
    emit RoomManager::instance().roomJoinedFailed(errorMsg,
                                                  static_cast<int>(code));
    break;
  }

  case ERR_GAME_STARTED: {
    const bool stayInRoom = RoomManager::instance().isInRoom() ||
                            RoomManager::instance().isInGame() ||
                            RoomManager::instance().isLaunching() ||
                            RoomManager::instance().isGameRunning();
    if (stayInRoom) {
      DebugHelper::recordTreeLog(
          logFile,
          "├─ 🛡 [ERR_GAME_STARTED] 游戏已经开始，离开被服务器拦截，保留当前房间",
          1);
      emit RoomManager::instance().showMessage(errorMsg, 2);
    } else {
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ 🚪 [加房失败] 加入目标房间失败 (对局已开始: %1)，清理进房状态")
              .arg(errorMsg),
          1);
      emit RoomManager::instance().roomJoinedFailed(errorMsg,
                                                    static_cast<int>(code));
    }
    break;
  }

    // D. 机器人状态异常
  case ERR_BOT_NOT_ACTIVE:
  case ERR_BOT_STATE_NOT_RIGHT:
  case ERR_HOST_DATA_NOT_FOUND: {
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🤖 [节点异常] 分配的机器人节点未就绪或状态异常 (%1)")
            .arg(getErrorMessage(code)),
        1);
    emit RoomManager::instance().showMessage(errorMsg, 3);
    break;
  }

    // E. 参数错误 / 版本切换失败 / 未知错误
  case ERR_PARAM_ERROR: {
    DebugHelper::recordTreeLog(
        logFile, "├─ ⚠ [ERR_PARAM_ERROR] 请求数据包参数错误或格式异常", 1);
    emit RoomManager::instance().showMessage(errorMsg, 3);
    break;
  }

  case ERR_VERSION_SWITCH_FAILED: {
    DebugHelper::recordTreeLog(
        logFile, "├─ 🔧 [ERR_VERSION_SWITCH_FAILED] 主机魔兽版本/补丁切换失败",
        1);
    emit RoomManager::instance().showMessage(errorMsg, 3);
    break;
  }

  case ERR_UNKNOWN:
  default: {
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ ❓ [未分类错误] 错误码 %1 尚无专用分支，弹出默认提示气泡")
            .arg(static_cast<int>(code)),
        1);
    emit RoomManager::instance().showMessage(errorMsg, 3);
    break;
  }
  }

  // 4. 将错误文本写入共享内存供游戏内
  if (sendIpcBufferMessage(MSG_TYPE_SHOW_ERROR_MSG, errorMsg)) {
    DebugHelper::recordTreeLog(
        logFile,
        "└─ ✅ 错误文本已成功注入 IPC 共享内存，同步至游戏内 HUD 弹出提示", 0,
        true);
  } else {
    DebugHelper::recordTreeLog(
        logFile, "└─ ⚠ IPC 错误同步失败: 缓冲区积压或共享内存未就绪", 0, true);
  }
}

void NetworkManager::handleCommandResponse(const SCCommandPacket *packet,
                                           quint16 payloadLen) {
  if (!packet)
    return;

  // 安全获取命令与负载文本，防止越界
  QString command =
      QString::fromUtf8(packet->command,
                        strnlen(packet->command, sizeof(packet->command)))
          .trimmed();
  QString text = QString::fromUtf8(packet->text,
                                   strnlen(packet->text, sizeof(packet->text)))
                     .trimmed();
  const quint32 packetRoomId =
      (payloadLen >= sizeof(SCCommandPacket)) ? packet->roomId : 0;

  handleServerCommand(command, text, packetRoomId);
}

void NetworkManager::handleServerCommand(const QString &type,
                                         const QString &data,
                                         quint32 roomId) {
  const QString logFile = "server_command";

  // 1. 树状根节点展开
  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 📥 [TCP 指令] 收到服务端控制指令 (S_C_COMMAND) | 类型: %1")
          .arg(type),
      0);
  if (!data.isEmpty()) {
    DebugHelper::recordTreeLog(logFile, QString("├─ 📄 负载数据: %1").arg(data),
                               1);
  }

  // 2. 核心分流处理与动作闭环
  if (type == "ENTER_ROOM") {
    if (roomId != 0) {
      RoomManager::instance().setCurrentRoomId(roomId,
                                               QStringLiteral("EnterRoom"));
    }
    if (!m_hostCreateValidationPassed) {
      if (!m_hostCreateValidationPending) {
        DebugHelper::recordTreeLog(
            logFile,
            QString("🚫 [进房门控] 丢弃无待校验请求的服务器进房指令 [%1]")
                .arg(data.isEmpty() ? "空" : data),
            0, true);
        return;
      }
      m_pendingServerEnterRoomName = data;
      DebugHelper::recordTreeLog(
          logFile,
          QString("⏸ [进房门控] 暂存服务器房间 [%1]，等待建房房名校验")
              .arg(data.isEmpty() ? "空" : data),
          0, true);
      return;
    }

    if (!dispatchValidatedHostEnterRoom(data))
      return;
  } else if (type == "MAP_CMD_TO_HOST") {
    if (roomId != 0 && RoomManager::instance().isRetiredRoomId(roomId)) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("⏭ [已退役房间] 丢弃旧房间 MAP_CMD_TO_HOST (packetRoomId=0x%1)")
              .arg(QString::number(roomId, 16).toUpper()),
          0, true);
      return;
    }
    const quint32 currentRoomId = RoomManager::instance().currentRoomId();
    if (roomId != 0 && currentRoomId != 0 && roomId != currentRoomId) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("⏭ [过时指令] 丢弃旧房间 MAP_CMD_TO_HOST (packetRoomId=0x%1 != currentRoomId=0x%2)")
              .arg(QString::number(roomId, 16).toUpper())
              .arg(QString::number(currentRoomId, 16).toUpper()),
          0, true);
      return;
    }
    MapCommandPayload payload;
    memset(&payload, 0, sizeof(payload));
    qstrncpy(payload.command, data.toUtf8().constData(),
             sizeof(payload.command));
    payload.isHost = true; // 明确标明为房主

    // 发送 IPC 专有消息通知 DLL 准备注入
    bool ok = sendIpcBufferMessage(MSG_TYPE_CMD_MAP_COMMAND_TO_HOST,
                                   reinterpret_cast<const char *>(&payload),
                                   sizeof(payload));

    // 写入共享内存供轮询线程备用
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData) {
      memset(sharedData->map_command_string, 0, MAX_MAP_COMMAND_SIZE);
      qstrncpy(sharedData->map_command_string, data.toUtf8().constData(),
               MAX_MAP_COMMAND_SIZE);
      InterlockedExchange(&sharedData->map_command_signal, MAP_CMD_PENDING);
    }

    if (ok) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("└─ ✅ [动作] 房主专属命令已载入并下发至 DLL "
                  "(MSG_TYPE_CMD_MAP_COMMAND_TO_HOST) -> [%1]")
              .arg(data),
          0, true);
    } else {
      DebugHelper::recordTreeLog(
          logFile, "└─ ❌ [动作] 房主命令派发失败: IPC 通道阻塞", 0, true);
    }
  } else if (type == "MAP_CMD") {
    if (roomId != 0 && RoomManager::instance().isRetiredRoomId(roomId)) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("⏭ [已退役房间] 丢弃旧房间 MAP_CMD (packetRoomId=0x%1)")
              .arg(QString::number(roomId, 16).toUpper()),
          0, true);
      return;
    }
    const quint32 currentRoomId = RoomManager::instance().currentRoomId();
    if (roomId != 0 && currentRoomId != 0 && roomId != currentRoomId) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("⏭ [过时指令] 丢弃旧房间 MAP_CMD (packetRoomId=0x%1 != currentRoomId=0x%2)")
              .arg(QString::number(roomId, 16).toUpper())
              .arg(QString::number(currentRoomId, 16).toUpper()),
          0, true);
      return;
    }
    MapCommandPayload payload;
    memset(&payload, 0, sizeof(payload));
    qstrncpy(payload.command, data.toUtf8().constData(),
             sizeof(payload.command));
    payload.isHost = false; // 普通成员

    // 普通成员只记录/备用，绝不执行注入
    bool ok = sendIpcBufferMessage(MSG_TYPE_CMD_MAP_COMMAND_RECIVED,
                                   reinterpret_cast<const char *>(&payload),
                                   sizeof(payload));

    if (ok) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("└─ ℹ [动作] 成员模式同步包已派发 "
                  "(MSG_TYPE_CMD_MAP_COMMAND_RECIVED) -> [%1]")
              .arg(data),
          0, true);
    } else {
      DebugHelper::recordTreeLog(
          logFile, "└─ ❌ [动作] 成员命令派发失败: IPC 通道阻塞", 0, true);
    }
  } else if (type == "RETRY_HOST") {
    DebugHelper::recordTreeLog(
        logFile, "├─ ⚠ [动作] 触发重试机制: 服务端要求重新下发建主指令", 1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ⏰ 已安排 1000ms 后自动重试: [%1] (用户: %2)")
            .arg(m_lastHostCommand, m_lastHostUserName),
        0, true);

    QTimer::singleShot(1000, this, [this]() {
      // 来源：服务端要求重新建房
      handleChatCommand(m_lastHostCommand, m_lastHostUserName,
                        "Server Triggered Retry Host");
    });
  } else {
    DebugHelper::recordTreeLog(
        logFile, "└─ ❓ [未处理] 该指令类型当前无对应的本地业务处理逻辑", 0,
        true);
  }
}

void NetworkManager::handleIpcDirectMessage(SharedData *sharedData,
                                            QString &userName,
                                            QString &clientId) {
  if (!sharedData)
    return;

  LONG directType =
      InterlockedExchange(&sharedData->direct_type_d2l, MSG_TYPE_EMPTY);
  if (directType == MSG_TYPE_EMPTY) {
    return;
  }

  IpcMessageType type = static_cast<IpcMessageType>(directType);
  const char *data = sharedData->direct_d2l;

  const QString logFile = "ipc_direct_message";
  QString typeName = ipcMessageTypeToString(type);

  // 1. 树状根节点展开，并登记外部传入的上下文参数
  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 📩 [IPC Direct] 收到 DLL 极速直传指令: %1").arg(typeName), 0);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 🪪 调用上下文: 用户: %1 | 客户端: %2")
                                 .arg(userName.isEmpty() ? "空" : userName,
                                      clientId.isEmpty() ? "空" : clientId),
                             1);

  switch (type) {
  case MSG_TYPE_SYNC_LAUNCH_PROGRESS: {
    const auto *payload = reinterpret_cast<const ProgressSyncPayload *>(data);

    int progress = static_cast<int>(payload->progress);
    quint16 stateCode = static_cast<quint16>(payload->stateCode);
    bool isError = payload->isError;

    QString pUserName =
        QString::fromUtf8(payload->userName,
                          strnlen(payload->userName, sizeof(payload->userName)))
            .trimmed();
    QString pRoomName =
        QString::fromUtf8(payload->roomName,
                          strnlen(payload->roomName, sizeof(payload->roomName)))
            .trimmed();

    // 记录主通道树状分支并闭环
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ 👤 载荷玩家: %1 | 🏠 房间: %2")
                                   .arg(pUserName.isEmpty() ? "空" : pUserName,
                                        pRoomName.isEmpty() ? "空" : pRoomName),
                               1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 📈 进度: %1% | 🏷 状态码: %2 | 异常: %3")
            .arg(progress)
            .arg(stateCode)
            .arg(isError ? "YES" : "NO"),
        1);
    DebugHelper::recordTreeLog(
        logFile, "└─ 🚀 已转交 sendLaunchProgress 进行网络广播", 0, true);

    // 同步进度专用日志，保持单行闭环
    DebugHelper::recordTreeLog(
        "launch_progress_local",
        QString("📈 [IPC Direct] 收到本地启动进度: %1%").arg(progress), 0,
        true);

    sendLaunchProgress(progress, stateCode, isError, pUserName, pRoomName);
    break;
  }

  case MSG_TYPE_SYNC_MAP_LOAD_PROGRESS: {
    const auto *payload = reinterpret_cast<const ProgressSyncPayload *>(data);

    int progress = static_cast<int>(payload->progress);
    quint16 stateCode = static_cast<quint16>(payload->stateCode);
    bool isError = payload->isError;

    QString pUserName =
        QString::fromUtf8(payload->userName,
                          strnlen(payload->userName, sizeof(payload->userName)))
            .trimmed();
    QString pRoomName =
        QString::fromUtf8(payload->roomName,
                          strnlen(payload->roomName, sizeof(payload->roomName)))
            .trimmed();

    // 记录主通道树状分支并闭环
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ 👤 载荷玩家: %1 | 🏠 房间: %2")
                                   .arg(pUserName.isEmpty() ? "空" : pUserName,
                                        pRoomName.isEmpty() ? "空" : pRoomName),
                               1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🗺 地图进度: %1% | 🏷 状态码: %2 | 异常: %3")
            .arg(progress)
            .arg(stateCode)
            .arg(isError ? "YES" : "NO"),
        1);
    DebugHelper::recordTreeLog(
        logFile, "└─ 🚀 已转交 sendMapLoadProgress 进行网络广播", 0, true);

    // 同步地图进度专用日志，保持单行闭环
    DebugHelper::recordTreeLog(
        "map_load_progress_local",
        QString("🗺️ [IPC Direct] 收到本地地图加载进度: %1%").arg(progress), 0,
        true);

    sendMapLoadProgress(progress, stateCode, isError, pUserName, pRoomName);
    break;
  }

  default:
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ⚠ 未处理或未知的 Direct 指令类型: 0x%1 (%2)")
            .arg(static_cast<int>(type), 2, 16, QLatin1Char('0'))
            .toUpper()
            .arg(static_cast<int>(type)),
        0, true);
    break;
  }
}

QString NetworkManager::handleCustomServer() {
  // 1. 跨线程同步返回值处理
  if (QThread::currentThread() != this->thread()) {
    QString resultStr;
    QMetaObject::invokeMethod(this, "handleCustomServer",
                              Qt::BlockingQueuedConnection,
                              Q_RETURN_ARG(QString, resultStr));
    emit botChanged(GlobalConfig::UNKNOWN);
    return resultStr;
  }

  const QString logFile = "server_change";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 🛠 启动自定义服务器节点配置 (handleCustomServer)", 0);

  QString customIp;
  int customPort = 6116;

  auto tryReadConfig = [&](const QString &path, bool isReg,
                           const QString &storageLabel) -> bool {
    QSettings s(path, isReg ? QSettings::NativeFormat : QSettings::IniFormat);
    if (!isReg)
      s.setIniCodec("UTF-8");
    QString ip = s.value("Bot/custom_ip", "").toString().trimmed();
    if (!ip.isEmpty()) {
      customIp = ip;
      customPort = s.value("Bot/custom_port", 6116).toInt();
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ 🔍 从 [%1] 成功读取自定义端点: %2:%3")
              .arg(storageLabel, customIp)
              .arg(customPort),
          1);
      return true;
    }
    return false;
  };

  if (!tryReadConfig(GlobalConfig::instance().getConfigFilePath(), false,
                     "本地 INI 配置")) {
    if (!tryReadConfig(GlobalConfig::instance().getRegistryPath(), true,
                       "Windows 注册表")) {
      tryReadConfig(GlobalConfig::instance().getAppDataConfigPath(), false,
                    "AppData 备份");
    }
  }

  if (customIp.isEmpty()) {
    // 优先使用新 getLocalAddress() 算出的最佳 IP（192.168.x.x）
    QHostAddress bestIp = getLocalAddress();
    customIp =
        (bestIp != QHostAddress::LocalHost) ? bestIp.toString() : "127.0.0.1";
    customPort = 6116;

    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ ⚠ 未找到自定义端点，智能匹配默认端点: %1:%2")
            .arg(customIp)
            .arg(customPort),
        1);
  }

  QHostAddress targetAddr(customIp);
  quint16 targetPort = static_cast<quint16>(customPort);
  QString resultStr = QString("%1:%2").arg(customIp).arg(customPort);

  // 检查当前是否已经连接到这个地址
  if (m_tcpSocket && m_tcpSocket->state() == QAbstractSocket::ConnectedState) {
    if (m_tcpSocket->peerAddress() == targetAddr &&
        m_tcpSocket->peerPort() == targetPort) {

      DebugHelper::recordTreeLog(
          logFile, "├─ ℹ 目标地址与当前物理连接一致，跳过重连", 1);

      if (m_registrationState != Registered) {
        DebugHelper::recordTreeLog(
            logFile, "├─ 🔐 业务状态未注册，立即发起 C_S_REGISTER...", 1);
        registerToServer();
      } else {
        DebugHelper::recordTreeLog(logFile, "├─ ✅ 业务状态已是在线，无需操作",
                                   1);
      }

      DebugHelper::recordTreeLog(logFile, "└─ ✅ 自定义服务器配置检查完毕", 0,
                                 true);
      return resultStr;
    }
  }

  // 4. 地址变了，执行真正的物理切换
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🔄 目标地址变更，正在切换物理链路 -> %1").arg(resultStr), 1);
  changeServerAddress(customIp, targetPort);

  // 5. 持久化同步到三端
  auto syncCustom = [&](const QString &path, bool isReg) {
    QString storageLabel =
        isReg ? "Windows 注册表"
              : (path.contains("Roaming") ? "AppData 备份" : "本地 INI 配置");
    QSettings s(path, isReg ? QSettings::NativeFormat : QSettings::IniFormat);
    if (!isReg)
      s.setIniCodec("UTF-8");
    s.setValue("Bot/name", "Custom");
    s.setValue("Bot/custom_ip", customIp);
    s.setValue("Bot/custom_port", customPort);
    s.sync();
    DebugHelper::recordTreeLog(
        logFile, QString("│  ├─ 💾 物理同步成功: [%1]").arg(storageLabel), 2);
  };

  syncCustom(GlobalConfig::instance().getConfigFilePath(), false);
  syncCustom(GlobalConfig::instance().getRegistryPath(), true);
  syncCustom(GlobalConfig::instance().getAppDataConfigPath(), false);

  DebugHelper::recordTreeLog(
      logFile, QString("└─ ✅ 自定义服务器配置应用完毕: %1").arg(resultStr), 0,
      true);
  emit botChanged(GlobalConfig::UNKNOWN);

  return resultStr;
}

void NetworkManager::handleChatCommand(const QString &fullText,
                                       const QString &userName,
                                       const QString &cmdFrom, quint8 flag) {
  // 0. 线程重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "handleChatCommand", Qt::QueuedConnection,
                              Q_ARG(QString, fullText),
                              Q_ARG(QString, userName), Q_ARG(QString, cmdFrom),
                              Q_ARG(quint8, flag));
    return;
  }

  const QString logFile = "chat_command";

  if (flag == Flag_Unknown) {
    bool inRoomOrGame = (RoomManager::instance().isInRoom() ||
                         RoomManager::instance().isInGame());
    flag = inRoomOrGame ? Flag_UserActive : Flag_Unknown;
  }

  // 1. 基础分割与提取
  QStringList args = fullText.split(' ', Qt::SkipEmptyParts);
  if (args.isEmpty())
    return;

  QString cmd = args.value(0).trimmed().toLower();
  QString param = fullText.section(' ', 1).trimmed();
  QString finalCmd = cmd;

  // 获取当前本地客户端关联的房间名与状态
  QString roomName = RoomManager::instance().roomName();
  if (roomName.isEmpty()) {
    roomName = RoomManager::instance().lastRoomName();
  }

  // 准确获取当前房间的游戏状态（不再使用全局标量 m_gameState）
  GameState currentRoomState = gameState(roomName);

  // 提取纯命令名生成分离日志文件名
  QString cleanCmd = cmd.startsWith('/') ? cmd.mid(1) : cmd;
  if (cleanCmd.isEmpty())
    cleanCmd = "unknown";

  const QString logTarget = QString("%1_%2").arg(logFile, cleanCmd);

  DebugHelper::recordTreeLog(
      logTarget,
      QString("┌─ 💬 [聊天指令] 开始解析指令: %1 (发起者: %2 | 来源: %3 | "
              "当前房间: [%4] 状态: %5)")
          .arg(fullText, userName, cmdFrom,
               roomName.isEmpty() ? "无" : roomName)
          .arg(static_cast<int>(currentRoomState)),
      0);

  bool inRoom = RoomManager::instance().isInRoom();
  bool war3Running = ProcessHelper::instance().isProcessRunning(QStringLiteral("war3.exe"));
  bool isStartingOrLoading = war3Running &&
                             (currentRoomState == GAME_STATE_STARTING ||
                              currentRoomState == GAME_STATE_LOADING ||
                              RoomManager::instance().isLaunching());
  bool isGameStarted = war3Running &&
                       (currentRoomState == GAME_STATE_STARTED ||
                        RoomManager::instance().isInGame());

  // /pick|-pick <缩写|序号>：确选英雄（HERO_PICK_EXECUTED）
  if (cmd == QLatin1String("/pick") || cmd == QLatin1String("-pick")) {
    const QString token = param.section(QLatin1Char(' '), 0, 0).trimmed();
    if (token.isEmpty()) {
      DebugHelper::recordTreeLog(
          logTarget,
          QStringLiteral("└─ ⚠ [PickHero] 用法: /pick|-pick <缩写|序号>  例: -pick sf"),
          0, true);
      return;
    }
    unsigned idx = 0;
    if (!resolveDotaHeroToken(token.toUtf8().constData(), &idx)) {
      DebugHelper::recordTreeLog(
          logTarget,
          QStringLiteral("└─ ❌ [PickHero] 未知 token=%1（见 shared/dota_hero_abbrev.md）").arg(token),
          0, true);
      return;
    }
    sendHeroPickExecuted(static_cast<int>(idx));
    DebugHelper::recordTreeLog(
        logTarget,
        QStringLiteral("└─ ✅ [PickHero] #%1 %2 (%3)")
            .arg(idx)
            .arg(QString::fromUtf8(dotaHeroZhNameByIndex(idx)))
            .arg(token.toLower()),
        0, true);
    return;
  }

  // /shop|-shop <缩写|1-12>：选中英雄酒馆（HERO_PICK_PREVIEW → 0x1B Select）
  if (cmd == QLatin1String("/shop") || cmd == QLatin1String("-shop")) {
    const QString token = param.section(QLatin1Char(' '), 0, 0).trimmed();
    if (token.isEmpty()) {
      DebugHelper::recordTreeLog(
          logTarget,
          QStringLiteral("└─ ⚠ [Shop] 用法: /shop|-shop <缩写|1-12>  例: -shop sentinel_str"),
          0, true);
      return;
    }
    unsigned tavernIdx = 0;
    if (!resolveDotaTavernToken(token.toUtf8().constData(), &tavernIdx)) {
      DebugHelper::recordTreeLog(
          logTarget,
          QStringLiteral("└─ ❌ [Shop] 未知 token=%1（见 shared/DotaTavernAbbrev.h）").arg(token),
          0, true);
      return;
    }
    int sampleHero = 0;
    if (IpcManager::instance().m_pSharedData) {
      SharedData *shared = IpcManager::instance().m_pSharedData;
      for (int i = 1; i < MAX_HERO && i <= MAX_DOTA83_HERO; ++i) {
        if (shared->allHeroIconSource[i].belongTavernIndex == static_cast<uint8_t>(tavernIdx)) {
          sampleHero = i;
          if (shared->allHeroIconSource[i].tavernHandleId != 0)
            break;
        }
      }
    }
    if (sampleHero == 0) {
      static const int kSampleHeroByTavern[13] = {
          0, 8, 33, 82, 91, 34, 1, 80, 85, 5, 19, 94, 102};
      if (tavernIdx <= 12)
        sampleHero = kSampleHeroByTavern[tavernIdx];
    }
    if (sampleHero == 0) {
      DebugHelper::recordTreeLog(logTarget, QStringLiteral("└─ ❌ [Shop] 无样本英雄"), 0, true);
      return;
    }
    sendHeroPickPreview(sampleHero);
    DebugHelper::recordTreeLog(
        logTarget,
        QStringLiteral("└─ ✅ [Shop] tavern#%1 %2 via hero#%3")
            .arg(tavernIdx)
            .arg(QString::fromUtf8(dotaTavernZhNameByIndex(tavernIdx)))
            .arg(sampleHero),
        0, true);
    return;
  }

  // /random|-random：进局选人随机（ACTION IPC → sendCmdAction2）
  if (cmd == QLatin1String("/random") || cmd == QLatin1String("-random")) {
    InGameChatPayload payload{};
    payload.injectMode = INGAME_CHAT_INJECT_ACTION;
    qstrncpy(payload.message, "-random", sizeof(payload.message) - 1);
    const bool ok = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_INGAME_CHAT_TO_GAME, &payload, sizeof(payload));
    DebugHelper::recordTreeLog(
        logTarget,
        ok ? QStringLiteral("└─ ✅ [Random] 已发送 -random ACTION IPC")
           : QStringLiteral("└─ ❌ [Random] IPC 发送失败"),
        0, true);
    return;
  }

  // /move|-move [attack|patrol|move] <x> <y>：英雄点地移动（IPC → 0x11，不经聊天，防刷屏）
  if (cmd == QLatin1String("/move") || cmd == QLatin1String("-move")) {
    QStringList parts = param.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    uint32_t orderId = 0x000D0003u; // smart
    int coordAt = 0;
    if (!parts.isEmpty()) {
      const QString mode = parts.first().toLower();
      if (mode == QLatin1String("attack")) {
        orderId = 0x000D000Fu;
        coordAt = 1;
      } else if (mode == QLatin1String("patrol")) {
        orderId = 0x000D0016u;
        coordAt = 1;
      } else if (mode == QLatin1String("move")) {
        orderId = 0x000D0012u;
        coordAt = 1;
      }
    }
    if (parts.size() < coordAt + 2) {
      DebugHelper::recordTreeLog(
          logTarget,
          QStringLiteral("└─ ⚠ [Move] 用法: /move|-move [attack|patrol|move] <x> <y>"),
          0, true);
      return;
    }
    bool okX = false, okY = false;
    const float x = parts.at(coordAt).toFloat(&okX);
    const float y = parts.at(coordAt + 1).toFloat(&okY);
    if (!okX || !okY) {
      DebugHelper::recordTreeLog(logTarget, QStringLiteral("└─ ⚠ [Move] 坐标无效"), 0, true);
      return;
    }
    if (!war3Running) {
      DebugHelper::recordTreeLog(logTarget, QStringLiteral("└─ ⚠ [Move] war3 未运行"), 0, true);
      return;
    }
    UnitMovePayload movePayload{};
    movePayload.x = x;
    movePayload.y = y;
    movePayload.orderId = orderId;
    const bool moveOk = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_UNIT_MOVE, &movePayload, sizeof(movePayload));
    DebugHelper::recordTreeLog(
        logTarget,
        moveOk ? QStringLiteral("└─ ✅ [Move] 已发送 UNIT_MOVE IPC order=0x%1 (%2, %3)")
                     .arg(orderId, 8, 16, QLatin1Char('0')).arg(x).arg(y)
               : QStringLiteral("└─ ❌ [Move] IPC 发送失败"),
        0, true);
    return;
  }

  // /minimap|-minimap ping <x> <y> [z]：小地图信号 Alt+点击 ping（IPC → war3hook 主线程调用 CNetCommandAllyPing）
  // /minimap|-minimap move <x> <y>    ：移动本地镜头（IPC → war3hook 主线程调用 SetCameraPosition 原生）
  // 调试：进局后在大厅聊天框或 AiControl RemoteControl 发送
  if (cmd == QLatin1String("/minimap") || cmd == QLatin1String("-minimap")) {
    QStringList coords = param.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const bool isMove = !coords.isEmpty()
                        && coords.first().compare(QLatin1String("move"), Qt::CaseInsensitive) == 0;
    const bool isPing = !coords.isEmpty()
                        && coords.first().compare(QLatin1String("ping"), Qt::CaseInsensitive) == 0;
    if (!isMove && !isPing) {
      DebugHelper::recordTreeLog(
          logTarget,
          QStringLiteral("└─ ⚠ [Minimap] 用法: /minimap|-minimap ping <x> <y> [z] | move <x> <y>"), 0, true);
      return;
    }
    coords.removeFirst(); // "ping" / "move"
    if (isMove) {
      bool okX = false, okY = false;
      const float x = coords.size() >= 2 ? coords.at(0).toFloat(&okX) : 0.0f;
      const float y = coords.size() >= 2 ? coords.at(1).toFloat(&okY) : 0.0f;
      if (!okX || !okY) {
        DebugHelper::recordTreeLog(
            logTarget, QStringLiteral("└─ ⚠ [Minimap] 用法: /minimap|-minimap move <x> <y>"), 0, true);
        return;
      }
      if (!war3Running) {
        DebugHelper::recordTreeLog(logTarget, QStringLiteral("└─ ⚠ [Minimap] war3 未运行"), 0, true);
        return;
      }
      CameraPositionSetterPayload movePayload{};
      movePayload.x = x;
      movePayload.y = y;
      const bool moveOk = IpcManager::instance().sendIpcBufferMessage(
          MSG_TYPE_CAMERA_POSITION_SETTER, &movePayload, sizeof(movePayload));
      DebugHelper::recordTreeLog(
          logTarget,
          moveOk ? QStringLiteral("└─ ✅ [Minimap] 已发送镜头移动 IPC (%1, %2)").arg(x).arg(y)
                 : QStringLiteral("└─ ❌ [Minimap] IPC 发送失败"),
          0, true);
      return;
    }
    if (coords.size() < 2) {
      DebugHelper::recordTreeLog(
          logTarget,
          QStringLiteral("└─ ⚠ [Minimap] 用法: /minimap|-minimap ping <x> <y> [z]"), 0, true);
      return;
    }
    bool okX = false, okY = false, okZ = true;
    const float x = coords.at(0).toFloat(&okX);
    const float y = coords.at(1).toFloat(&okY);
    float z = 0.0f;
    if (coords.size() >= 3)
      z = coords.at(2).toFloat(&okZ);
    if (!okX || !okY || !okZ) {
      DebugHelper::recordTreeLog(logTarget, QStringLiteral("└─ ⚠ [Minimap] 坐标无效"), 0, true);
      return;
    }
    if (!war3Running) {
      DebugHelper::recordTreeLog(logTarget, QStringLiteral("└─ ⚠ [Minimap] war3 未运行"), 0, true);
      return;
    }
    NetCommandAllyPingXYPayload payload{};
    payload.x = x;
    payload.y = y;
    payload.z = z;
    const bool ok = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_NETCOMMAND_ALLY_PING_XY, &payload, sizeof(payload));
    DebugHelper::recordTreeLog(
        logTarget,
        ok ? QStringLiteral("└─ ✅ [Minimap] 已发送小地图信号 IPC (%1, %2, %3)")
                 .arg(x).arg(y).arg(z)
           : QStringLiteral("└─ ❌ [Minimap] IPC 发送失败"),
        0, true);
    return;
  }

  // /tree|-tree cut|eat|list [...] 及兼容别名：吃树/砍树/查树（IPC → MSG_TYPE_AI_UNIT_COMMAND）
  if (cmd == QLatin1String("/tree") || cmd == QLatin1String("-tree")
      || cmd == QLatin1String("/trees") || cmd == QLatin1String("-trees")
      || cmd == QLatin1String("/eattree") || cmd == QLatin1String("-eattree")
      || cmd == QLatin1String("/tango") || cmd == QLatin1String("-tango")
      || cmd == QLatin1String("/cuttree") || cmd == QLatin1String("-cuttree")
      || cmd == QLatin1String("/quell") || cmd == QLatin1String("-quell")
      || cmd == QLatin1String("/chop") || cmd == QLatin1String("-chop")) {
    const QString bare = cmd.mid(1);
    AiUnitCommandPayload treePayload{};
    QString errMsg;

    // 填充查树参数：[all|dead] [半径] 或 [半径]
    auto fillDump = [&](int startIdx) {
      treePayload.cmd = AI_UNIT_CMD_DUMP_TREES;
      const QString a1 = args.size() > startIdx ? args.at(startIdx).toLower() : QString();
      if (a1 == QLatin1String("all")) {
        treePayload.target = 2;
        if (args.size() > startIdx + 1) treePayload.p3 = args.at(startIdx + 1).toFloat();
      } else if (a1 == QLatin1String("dead")) {
        treePayload.target = 1;
        if (args.size() > startIdx + 1) treePayload.p3 = args.at(startIdx + 1).toFloat();
      } else {
        treePayload.target = 0;
        if (args.size() > startIdx) treePayload.p3 = args.at(startIdx).toFloat();
      }
    };

    // 填充吃树/砍树参数：[x y [r] | 0x<obj1>[:0x<obj2>] | r] [fallback]
    auto fillAction = [&](bool isCut, int startIdx) -> bool {
      treePayload.cmd = isCut ? AI_UNIT_CMD_CUT_TREE : AI_UNIT_CMD_EAT_TREE;
      bool allowFallback = false;
      QStringList actArgs;
      for (int i = startIdx; i < args.size(); ++i) {
        if (isCut && args.at(i).compare(QLatin1String("fallback"), Qt::CaseInsensitive) == 0) {
          allowFallback = true;
        } else {
          actArgs << args.at(i);
        }
      }
      if (actArgs.isEmpty()) {
        treePayload.target = AI_TREE_SELECT_NEAREST;
        if (allowFallback) treePayload.p1 = 1.0f;
      } else if (actArgs.at(0).startsWith(QLatin1String("0x"), Qt::CaseInsensitive)) {
        treePayload.target = AI_TREE_SELECT_BY_OBJID;
        const QStringList idParts = actArgs.at(0).split(QLatin1Char(':'));
        bool ok1 = false;
        treePayload.aux = idParts.at(0).mid(2).toUInt(&ok1, 16);
        if (!ok1 || (treePayload.aux == 0 && idParts.at(0).mid(2) != QLatin1String("0"))) {
          errMsg = QStringLiteral("树木 obj1 无效: %1").arg(actArgs.at(0));
          return false;
        }
        if (idParts.size() >= 2) {
          QString hex2 = idParts.at(1);
          if (hex2.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)) hex2 = hex2.mid(2);
          bool ok2 = false;
          const quint32 obj2 = hex2.toUInt(&ok2, 16);
          if (!ok2) {
            errMsg = QStringLiteral("树木 obj2 无效: %1").arg(idParts.at(1));
            return false;
          }
          treePayload.p1 = 1.0f;
          memcpy(&treePayload.p2, &obj2, sizeof(obj2));
          if (allowFallback) treePayload.x = 1.0f;
        } else if (allowFallback) {
          treePayload.p2 = 1.0f;
        }
      } else if (actArgs.size() >= 2) {
        bool okX = false, okY = false;
        const float tx = actArgs.at(0).toFloat(&okX);
        const float ty = actArgs.at(1).toFloat(&okY);
        if (!okX || !okY) {
          errMsg = QStringLiteral("坐标无效");
          return false;
        }
        treePayload.target = AI_TREE_SELECT_NEAR_POINT;
        treePayload.x = tx;
        treePayload.y = ty;
        if (actArgs.size() >= 3) {
          bool okR = false;
          const float r = actArgs.at(2).toFloat(&okR);
          if (!okR) {
            errMsg = QStringLiteral("半径无效: %1").arg(actArgs.at(2));
            return false;
          }
          treePayload.p3 = r;
        }
        if (allowFallback) treePayload.p1 = 1.0f;
      } else {
        bool okR = false;
        const float r = actArgs.at(0).toFloat(&okR);
        if (!okR || r <= 0.0f) {
          errMsg = QStringLiteral("半径无效: %1").arg(actArgs.at(0));
          return false;
        }
        treePayload.target = AI_TREE_SELECT_NEAREST;
        treePayload.p3 = r;
        if (allowFallback) treePayload.p1 = 1.0f;
      }
      return true;
    };

    // 将 args 从 startIdx 起转为 argv 并交由 shared 解析器生成负载
    auto fillFromTail = [&](int startIdx,
                            bool (*helper)(int, const char *const *, AiUnitCommandPayload *, const char **)) -> bool {
      std::vector<QByteArray> bufs;
      std::vector<const char *> ptrs;
      for (int i = startIdx; i < args.size(); ++i) bufs.push_back(args.at(i).toUtf8());
      for (const QByteArray &b : bufs) ptrs.push_back(b.constData());
      const char *hint = nullptr;
      if (!helper(static_cast<int>(ptrs.size()), ptrs.empty() ? nullptr : ptrs.data(), &treePayload, &hint)) {
        errMsg = QStringLiteral("用法: %1").arg(QLatin1String(hint ? hint : "参数无效"));
        return false;
      }
      return true;
    };

    bool parsedOk = true;
    if (bare == QLatin1String("tree")) {
      if (args.size() < 2) {
        errMsg = QStringLiteral("用法: /tree|-tree cut|eat|share|give|list [x y [r] | 0x<obj1> | r | ally | 0x<句柄>] [fallback]");
        parsedOk = false;
      } else {
        const QString sub = args.at(1).toLower();
        if (sub == QLatin1String("cut") || sub == QLatin1String("chop") || sub == QLatin1String("quell")) {
          parsedOk = fillAction(true, 2);
        } else if (sub == QLatin1String("eat") || sub == QLatin1String("tango")) {
          parsedOk = fillAction(false, 2);
        } else if (sub == QLatin1String("share")) {
          parsedOk = fillFromTail(2, dotaFillTreeSharePayload);
        } else if (sub == QLatin1String("give")) {
          parsedOk = fillFromTail(2, dotaFillTreeGivePayload);
        } else if (sub == QLatin1String("list") || sub == QLatin1String("scan") || sub == QLatin1String("dump")) {
          fillDump(2);
        } else {
          errMsg = QStringLiteral("用法: /tree|-tree cut|eat|share|give|list [x y [r] | 0x<obj1> | r | ally | 0x<句柄>] [fallback]");
          parsedOk = false;
        }
      }
    } else if (bare == QLatin1String("trees")) {
      fillDump(1);
    } else {
      const bool isCut = (bare == QLatin1String("cuttree")
                          || bare == QLatin1String("quell")
                          || bare == QLatin1String("chop"));
      parsedOk = fillAction(isCut, 1);
    }

    if (!parsedOk) {
      DebugHelper::recordTreeLog(
          logTarget, QStringLiteral("└─ ⚠ [Tree] %1").arg(errMsg), 0, true);
      return;
    }
    if (!war3Running) {
      DebugHelper::recordTreeLog(
          logTarget, QStringLiteral("└─ ⚠ [Tree] war3 未运行"), 0, true);
      return;
    }
    const bool treeOk = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &treePayload, sizeof(treePayload));
    DebugHelper::recordTreeLog(
        logTarget,
        treeOk ? QStringLiteral("└─ ✅ [Tree] 已发送 AI_UNIT_COMMAND cmd=%1").arg(treePayload.cmd)
               : QStringLiteral("└─ ❌ [Tree] IPC 发送失败"),
        0, true);
    return;
  }

  // /items|-items|/bag|-bag|/use|-use|/item|-item|/inv|-inv：背包查看 / 主动用物 / 换格丢弃交易
  if (cmd == QLatin1String("/items") || cmd == QLatin1String("-items")
      || cmd == QLatin1String("/bag") || cmd == QLatin1String("-bag")
      || cmd == QLatin1String("/use") || cmd == QLatin1String("-use")
      || cmd == QLatin1String("/item") || cmd == QLatin1String("-item")
      || cmd == QLatin1String("/inv") || cmd == QLatin1String("-inv")) {
    const QString bare = cmd.mid(1);
    AiUnitCommandPayload itemPayload{};
    QString errMsg;
    auto parseArgs = [&](bool (*helper)(int, const char *const *, AiUnitCommandPayload *, const char **)) -> bool {
      std::vector<QByteArray> bufs;
      std::vector<const char *> ptrs;
      for (int i = 1; i < args.size(); ++i) bufs.push_back(args.at(i).toUtf8());
      for (const QByteArray &b : bufs) ptrs.push_back(b.constData());
      const char *hint = nullptr;
      if (!helper(static_cast<int>(ptrs.size()), ptrs.empty() ? nullptr : ptrs.data(), &itemPayload, &hint)) {
        errMsg = QString::fromLatin1(hint ? hint : "参数无效");
        return false;
      }
      return true;
    };

    bool parsedOk = true;
    if (bare == QLatin1String("items") || bare == QLatin1String("bag")) {
      itemPayload.cmd = AI_UNIT_CMD_ITEMS;
    } else if (bare == QLatin1String("use") || bare == QLatin1String("item")) {
      parsedOk = parseArgs(dotaFillUseItemPayload);
    } else {
      parsedOk = parseArgs(dotaFillInvPayload);
    }

    if (!parsedOk) {
      DebugHelper::recordTreeLog(
          logTarget, QStringLiteral("└─ ⚠ [Item] 用法: %1").arg(errMsg), 0, true);
      return;
    }
    if (!war3Running) {
      DebugHelper::recordTreeLog(
          logTarget, QStringLiteral("└─ ⚠ [Item] war3 未运行"), 0, true);
      return;
    }
    const bool ipcOk = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &itemPayload, sizeof(itemPayload));
    DebugHelper::recordTreeLog(
        logTarget,
        ipcOk ? QStringLiteral("└─ ✅ [Item] 已发送 AI_UNIT_COMMAND cmd=%1 target=0x%2")
                    .arg(itemPayload.cmd)
                    .arg(itemPayload.target, 0, 16)
              : QStringLiteral("└─ ❌ [Item] IPC 发送失败"),
        0, true);
    return;
  }

  // 规则 0g：/lock 与 -lock（镜头锁定本地英雄：on / off / state / status / 切换）
  if (cmd == QLatin1String("/lock") || cmd == QLatin1String("-lock")) {
    AiUnitCommandPayload lockPayload = {};
    lockPayload.cmd = AI_UNIT_CMD_CAMERA_LOCK;
    const QString a1 = param.trimmed().split(QRegularExpression(QStringLiteral("\\s+")),
                                             Qt::SkipEmptyParts).value(0).toLower();
    if (a1 == QLatin1String("on") || a1 == QLatin1String("1")) {
      lockPayload.target = 1;
    } else if (a1 == QLatin1String("off") || a1 == QLatin1String("0")) {
      lockPayload.target = 0;
    } else if (a1 == QLatin1String("state") || a1 == QLatin1String("status") ||
               a1 == QLatin1String("info") || a1 == QLatin1String("?")) {
      lockPayload.target = 3;
    } else {
      lockPayload.target = 2;
    }
    if (lockPayload.target != 3) {
      const bool want = (lockPayload.target == 2)
                            ? !SettingsManager::instance().lockHeroCamera()
                            : (lockPayload.target == 1);
      SettingsManager::instance().notifyEnabledChanged(
          QStringLiteral("Display"), QStringLiteral("lockHeroCamera"), want);
    }
    if (!war3Running) {
      DebugHelper::recordTreeLog(
          logTarget, QStringLiteral("└─ ⚠ [Lock] war3 未运行，已仅更新 Launcher 开关"), 0, true);
      return;
    }
    const bool ipcOk = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_AI_UNIT_COMMAND, &lockPayload, sizeof(lockPayload));
    DebugHelper::recordTreeLog(
        logTarget,
        ipcOk ? QStringLiteral("└─ ✅ [Lock] 已发送 AI_UNIT_COMMAND cmd=%1 target=%2")
                    .arg(lockPayload.cmd)
                    .arg(lockPayload.target)
              : QStringLiteral("└─ ❌ [Lock] IPC 发送失败"),
        0, true);
    return;
  }

  // 规则 0h：其它由 war3hook 拦截处理的局内 AI / 面板指令（bnetd 对 /xxx 回显 EID_TALK 时转交 DLL tryHandleHookChatCommand）
  static const QSet<QString> kHookActionCommands = {
      QStringLiteral("/buy"),       QStringLiteral("-buy"),
      QStringLiteral("/attack"),    QStringLiteral("-attack"),
      QStringLiteral("/stop"),      QStringLiteral("-stop"),
      QStringLiteral("-hold"),
      QStringLiteral("/lasthit"),   QStringLiteral("-lasthit"),
      QStringLiteral("/deny"),      QStringLiteral("-deny"),
      QStringLiteral("/units"),     QStringLiteral("-units"),
      QStringLiteral("/killable"),  QStringLiteral("-killable"),
      QStringLiteral("/safe"),      QStringLiteral("-safe"),
      QStringLiteral("/unsafe"),    QStringLiteral("-unsafe"),
      QStringLiteral("/humanmode"), QStringLiteral("-humanmode"),
      QStringLiteral("/push"),      QStringLiteral("-push"),
      QStringLiteral("/back"),      QStringLiteral("-back"),
      QStringLiteral("/aggro"),     QStringLiteral("-aggro"),
      QStringLiteral("/score"),     QStringLiteral("-score"),
      QStringLiteral("/block"),     QStringLiteral("-block"),
      QStringLiteral("/mem"),       QStringLiteral("-mem"),
      QStringLiteral("/memory"),    QStringLiteral("-memory"),
      QStringLiteral("/settings"),  QStringLiteral("-settings"),
      QStringLiteral("/setting"),   QStringLiteral("-setting"),
      QStringLiteral("/hpull"),     QStringLiteral("-hpull"),
      QStringLiteral("/cpull"),     QStringLiteral("-cpull"),
      QStringLiteral("/mark"),      QStringLiteral("-mark"),
      QStringLiteral("/learn"),     QStringLiteral("-learn"),
      QStringLiteral("/skill"),     QStringLiteral("-skill"),
      QStringLiteral("/cast"),      QStringLiteral("-cast"),
      QStringLiteral("/autolearn"), QStringLiteral("-autolearn"),
      QStringLiteral("/tactic"),    QStringLiteral("-tactic"),
      QStringLiteral("/tac"),       QStringLiteral("-tac"),
      QStringLiteral("/skills"),    QStringLiteral("-skills"),
      QStringLiteral("/lhparam"),   QStringLiteral("-lhparam"),
      QStringLiteral("/ai"),        QStringLiteral("-ai"),
      QStringLiteral("/task"),      QStringLiteral("-task"),
      QStringLiteral("/rec"),       QStringLiteral("-rec"),
      QStringLiteral("/tester"),    QStringLiteral("-tester"),
      QStringLiteral("/cursor"),    QStringLiteral("-cursor"),
      QStringLiteral("/ui"),        QStringLiteral("-ui"),
      QStringLiteral("/dom"),       QStringLiteral("-dom"),
      QStringLiteral("/face"),      QStringLiteral("-face"),
  };
  if (kHookActionCommands.contains(cmd)) {
    if (!war3Running) {
      DebugHelper::recordTreeLog(
          logTarget, QStringLiteral("└─ ⚠ [HookCmd] war3 未运行，忽略 %1").arg(cmd), 0, true);
      return;
    }
    InGameChatPayload payload{};
    payload.injectMode = INGAME_CHAT_INJECT_ACTION;
    const QByteArray utf8 = fullText.toUtf8();
    qstrncpy(payload.message, utf8.constData(), sizeof(payload.message) - 1);
    const bool ipcOk = IpcManager::instance().sendIpcBufferMessage(
        MSG_TYPE_INGAME_CHAT_TO_GAME, &payload, sizeof(payload));
    DebugHelper::recordTreeLog(
        logTarget,
        ipcOk ? QStringLiteral("└─ ✅ [HookCmd] 已转发局内指令至 war3hook: %1").arg(fullText)
              : QStringLiteral("└─ ❌ [HookCmd] IPC 发送失败: %1").arg(fullText),
        0, true);
    return;
  }

  // 规则 1：游戏已在启动、加载或对局中，严禁执行房间管理类指令
  if (isStartingOrLoading || isGameStarted) {
    if (cmd == "/unhost") {
      DebugHelper::recordTreeLog(
          logTarget, "└─ 🚫 [拦截] 游戏启动或对局中，禁止解散房间", 0, true);
      emit RoomManager::instance().showMessage(
          tr("提示：游戏已在启动或进行中，无法解散房间！"), 2);
      return;
    }

    if (cmd == "/start") {
      DebugHelper::recordTreeLog(
          logTarget, "└─ 🚫 [拦截] 游戏已经处于启动流程中，忽略重复 /start", 0,
          true);
      return;
    }

    if (cmd == "/swap" || cmd == "/ready" || cmd == "/unready" ||
        cmd == "/open" || cmd == "/close" || cmd == "/hold" || cmd == "/comp" || cmd == "/kick" ||
        cmd == "/ban" || cmd == "/roomset") {
      DebugHelper::recordTreeLog(
          logTarget,
          QString("└─ 🚫 [拦截] 游戏已拉起或对局中，禁止执行房间配置指令: %1")
              .arg(cmd),
          0, true);
      emit RoomManager::instance().showMessage(
          tr("游戏进行中，无法更改房间或玩家状态！"), 2);
      return;
    }
  }

  // 规则 2：不在房间内（IDLE 状态），禁止房间内部指令
  if (!inRoom && currentRoomState == GAME_STATE_IDLE) {
    if (cmd == "/unhost" || cmd == "/start" || cmd == "/ready" ||
        cmd == "/unready" || cmd == "/swap" || cmd == "/swapself" ||
        cmd == "/kick" || cmd == "/ban" || cmd == "/open" || cmd == "/close" ||
        cmd == "/hold" || cmd == "/comp" || cmd == "/roomset") {
      DebugHelper::recordTreeLog(
          logTarget,
          QString("└─ 🚫 [拦截] 当前不在任何房间内，无法执行指令: %1").arg(cmd),
          0, true);
      return;
    }
  }

  // 规则 3：已在房间内，禁止执行 /host 创建新房间
  if (cmd == "/host" && (inRoom || currentRoomState != GAME_STATE_IDLE)) {

    QString stateDesc = gameStateToString(currentRoomState);
    QString lastRoom = RoomManager::instance().lastRoomName();

    // 分支 A: 真实在房拦截 (inRoom == true)
    if (inRoom) {
      QString rootCause;
      if (currentRoomState != GAME_STATE_IDLE) {
        rootCause =
            QString("正常拦截：本地与服务端均处于活跃房间状态 (状态: %1)")
                .arg(stateDesc);
      } else {
        rootCause = "状态异常：本地标记在房间中 "
                    "(inRoom=true)，但服务端映射显示为空闲 (IDLE)";
      }

      // 分层展开结构化树状日志
      DebugHelper::recordTreeLog(
          logTarget,
          "┌─ 🚫 [建房拦截] 拒绝执行 /host 指令 (已存在活跃会话或未完成退出)",
          0);
      DebugHelper::recordTreeLog(
          logTarget, QString("├─ 📌 拦截根因   : %1").arg(rootCause), 1);
      DebugHelper::recordTreeLog(logTarget, "├─ 🏠 本地房间状态明细:", 1);
      DebugHelper::recordTreeLog(
          logTarget, QString("│   ├─ 处于房间中 (isInRoom)     : 是 (true)"),
          1);
      DebugHelper::recordTreeLog(
          logTarget,
          QString("│   ├─ 处于游戏中 (isInGame)     : %1")
              .arg(RoomManager::instance().isInGame() ? "是 (true)"
                                                      : "否 (false)"),
          1);
      DebugHelper::recordTreeLog(
          logTarget,
          QString("│   ├─ 正在拉起中 (isLaunching)  : %1")
              .arg(RoomManager::instance().isLaunching() ? "是 (true)"
                                                         : "否 (false)"),
          1);
      DebugHelper::recordTreeLog(
          logTarget,
          QString("│   ├─ 当前房间名 (roomName)     : [%1]%2")
              .arg(roomName.isEmpty() ? "空" : roomName,
                   roomName.isEmpty() ? " ⚠ (僵尸状态)" : ""),
          1);
      DebugHelper::recordTreeLog(
          logTarget,
          QString("│   └─ 上次房间名 (lastRoomName) : [%1]")
              .arg(lastRoom.isEmpty() ? "空" : lastRoom),
          1);

      DebugHelper::recordTreeLog(logTarget, "├─ 🌐 服务端映射明细:", 1);
      DebugHelper::recordTreeLog(logTarget,
                                 QString("│   ├─ 对应房间状态: %1 (枚举值: %2)")
                                     .arg(stateDesc)
                                     .arg(static_cast<int>(currentRoomState)),
                                 1);
      DebugHelper::recordTreeLog(
          logTarget,
          QString("│   └─ 缓存中活跃房间总数        : %1 个")
              .arg(m_roomGameStates.size()),
          1);

      DebugHelper::recordTreeLog(
          logTarget, "└─ 📢 处置结果   : 弹出警告气泡提示并终止建房命令下发", 0,
          true);

      DebugHelper::recordTreeLog(
          "server_error",
          QString("🚫 [本地拦截建房] 玩家: %1 | 根因: %2")
              .arg(userName, rootCause),
          0, true);

      emit RoomManager::instance().showMessage(
          tr("您已在房间中，无法创建新房间！"), 2);
      return;
    }
    // 分支 B: 状态撕裂自愈放行 (!inRoom && currentRoomState != IDLE)
    else {
      QString rootCause =
          QString("状态失步：本地标记已在大厅 "
                  "(inRoom=false)，但服务端映射仍保留活跃状态 (%1)")
              .arg(stateDesc);

      DebugHelper::recordTreeLog(
          logTarget,
          "┌─ 🩹 [建房状态自愈] 检测到房间残留状态与本地失步，启动自动清理修复",
          0);
      DebugHelper::recordTreeLog(
          logTarget, QString("├─ 📌 失步根因   : %1").arg(rootCause), 1);
      DebugHelper::recordTreeLog(logTarget, "├─ 🏠 本地状态确认:", 1);
      DebugHelper::recordTreeLog(
          logTarget,
          "│   ├─ 处于房间中 (isInRoom)     : 否 (false) [处于合法大厅状态]",
          1);
      DebugHelper::recordTreeLog(
          logTarget,
          QString("│   ├─ 待清理当前房名 (roomName) : [%1]")
              .arg(roomName.isEmpty() ? "空" : roomName),
          1);
      DebugHelper::recordTreeLog(
          logTarget,
          QString("│   └─ 待清理上次房名 (lastRoom) : [%1]")
              .arg(lastRoom.isEmpty() ? "空" : lastRoom),
          1);

      // 1. 清理当前房间与上次房间在哈希表中的残留记录
      if (!roomName.isEmpty()) {
        clearGameState(roomName);
        DebugHelper::recordTreeLog(
            logTarget, QString("├─ 🧹 已清除房间状态映射: [%1]").arg(roomName),
            1);
      }
      if (!lastRoom.isEmpty() &&
          lastRoom.compare(roomName, Qt::CaseInsensitive) != 0) {
        clearGameState(lastRoom);
        DebugHelper::recordTreeLog(
            logTarget, QString("├─ 🧹 已清除上次房间映射: [%1]").arg(lastRoom),
            1);
      }

      // 2. 状态纠偏复位，使后续逻辑判定通过
      GameState oldState = currentRoomState;
      currentRoomState = GAME_STATE_IDLE;

      DebugHelper::recordTreeLog(logTarget,
                                 "└─ ✅ 自愈完成: 状态已强制校准为 "
                                 "IDLE，放行建房流程（继续执行参数校验与创建）",
                                 0, true);
      DebugHelper::recordTreeLog(
          "server_error",
          QString("🩹 [状态自愈恢复] 玩家: %1 | 历史房间 [%2] "
                  "残留已清除，已放行 /host | 状态: %3->%4")
              .arg(userName, roomName, gameStateToString(oldState),
                   gameStateToString(currentRoomState)),
          0, true);
    }
  }

  if (cmd == "/host" || cmd == "/roomset") {
    // A. 检查参数数量
    if (args.size() < 3) {
      DebugHelper::recordTreeLog(
          logTarget,
          QString("└─ ⚠ [%1校验失败] 参数不足，用法: %1 <模式> <房名>[|密码]")
              .arg(cmd),
          0, true);
      return;
    }

    const QString currentRoomName = roomName;
    QString mode = args.value(1);

    // B. 提取房名（可选 |密码）
    QString roomPayload = fullText.section(' ', 2).trimmed();
    const int pipeIdx = roomPayload.indexOf(QLatin1Char('|'));
    QString roomPass;
    if (pipeIdx >= 0) {
      roomPass = roomPayload.mid(pipeIdx + 1);
      roomPayload = roomPayload.left(pipeIdx).trimmed();
    }
    roomName = roomPayload.trimmed();
    if (roomName.isEmpty()) {
      DebugHelper::recordTreeLog(
          logTarget, QString("└─ ⚠ [%1校验失败] 房名不能为空").arg(cmd), 0,
          true);
      return;
    }
    if (roomName.contains(QLatin1Char('|'))) {
      DebugHelper::recordTreeLog(
          logTarget, QString("└─ ⚠ [%1校验失败] 房名不能包含 | 字符").arg(cmd),
          0, true);
      return;
    }

    // C. 校验目标房间名是否在本地已被标记为占用（仅创建时，使用与 m_roomGameStates 一致的完整键 [MODE] name）
    if (cmd == "/host") {
      const QString targetFullRoomName =
          QString("[%1] %2").arg(mode.toUpper(), roomName);
      if (gameState(targetFullRoomName) != GAME_STATE_IDLE) {
        if (!RoomManager::instance().isInRoom() &&
            !RoomManager::instance().isInGame()) {
          // 玩家已不在任何房间/对局（如 killgame 刚清理完毕，旧房间状态映射尚未清掉），自动清除陈旧条目放行重建
          clearGameState(targetFullRoomName);
          DebugHelper::recordTreeLog(
              logTarget,
              QString("├─ 🧹 [Host自愈] 目标房间 [%1] 残留非空闲映射但本地已不在房/局，已清除并放行")
                  .arg(targetFullRoomName),
              1);
        } else {
          DebugHelper::recordTreeLog(
              logTarget,
              QString("└─ 🚫 [Host拦截] 房间 [%1] 当前处于非空闲状态，拒绝重复创建")
                  .arg(targetFullRoomName),
              0, true);
          emit RoomManager::instance().showMessage(
              tr("该房间名当前正在使用中，无法重复创建！"), 2);
          return;
        }
      }
    }

    // D. 校验长度 (>15)
    if (roomName.length() > 15) {
      DebugHelper::recordTreeLog(
          logTarget,
          QString("└─ ⚠ [%1校验失败] 房名过长 (%2 > 15 字符)")
              .arg(cmd)
              .arg(roomName.length()),
          0, true);
      return;
    }

    // E. 校验纯英文 (ASCII 32-126)
    static QRegularExpression asciiRegex("^[\\x20-\\x7E]+$");
    QRegularExpressionMatch match = asciiRegex.match(roomName);
    if (!match.hasMatch()) {
      DebugHelper::recordTreeLog(
          logTarget,
          QString("└─ ⚠ [%1校验失败] 房名包含非 ASCII 英文字符").arg(cmd), 0,
          true);
      return;
    }

    if (!roomPass.isEmpty()) {
      QRegularExpressionMatch passMatch = asciiRegex.match(roomPass);
      if (!passMatch.hasMatch() || roomPass.length() > 16) {
        DebugHelper::recordTreeLog(
            logTarget,
            QString("└─ ⚠ [%1校验失败] 密码仅支持 ASCII 且最长 16 字符")
                .arg(cmd),
            0, true);
        return;
      }
    }

    const QString expectedRoomName =
        QString("[%1] %2").arg(mode.toUpper(), roomName);
    if (cmd == "/host") {
      setExpectedHostRoomName(expectedRoomName);
    }
    DebugHelper::recordTreeLog(
        logTarget,
        QString("├─ 🧾 [%1一致性校验] 来源: %2 | 本地预期房名: [%3] | 密码: %4")
            .arg(cmd, cmdFrom, expectedRoomName,
                 roomPass.isEmpty() ? "无" : "有"),
        1);

    DebugHelper::recordTreeLog(
        logTarget,
        QString("✅ [%1校验通过] 模式: [%2] | 房名: [%3]")
            .arg(cmd, mode, roomName),
        1);
    if (cmd == "/host") {
      emit hostCommandReceived(fullText);
    } else if (cmd == "/roomset") {
      // /roomset 的 C_S_COMMAND 包必须携带当前（旧）房名供服务端精准路由
      roomName = currentRoomName;
    }
  } else if (cmd == "/unhost") {
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    static qint64 lastUnhostTime = 0;
    if (now - lastUnhostTime < 1000) {
      DebugHelper::recordTreeLog(logTarget,
                                 "├─ ⚠ [Unhost] 拦截短时间内重复的解散请求", 1);
      return;
    }
    lastUnhostTime = now;
    DebugHelper::recordTreeLog(logTarget,
                               "├─ 📤 [Unhost] 房主请求撤销/解散当前房间", 1);
  } else if (cmd == "/leave") {
    DebugHelper::recordTreeLog(
        logTarget,
        QString("├─ 🚪 [Leave] 玩家 %1 申请离开当前房间 [%2]")
            .arg(userName, roomName),
        1);
  } else if (cmd == "/ready" || cmd == "/unready") {
    DebugHelper::recordTreeLog(
        logTarget, QString("├─ ⚙ [%1] 玩家申请更改准备状态").arg(cmd), 1);
  } else if (cmd == "/swap") {
    if (args.size() < 3) {
      DebugHelper::recordTreeLog(
          logTarget,
          "└─ ⚠ [Swap校验失败] 参数不足，用法: /swap <槽位1> <槽位2>", 0, true);
      return;
    }
    const QVariantList gameSlots = RoomManager::instance().getGameSlots();
    for (int argumentIndex = 1; argumentIndex <= 2; ++argumentIndex) {
      const int slotIndex = args.value(argumentIndex).toInt() - 1;
      if (slotIndex >= 0 && slotIndex < gameSlots.size() &&
          gameSlots.at(slotIndex).toMap().value("computer").toUInt() != 0) {
        DebugHelper::recordTreeLog(
            logTarget, "└─ [Swap校验失败] 电脑槽位不能参与换位", 0, true);
        return;
      }
    }
    DebugHelper::recordTreeLog(logTarget,
                               QString("├─ 🔄 [Swap] 申请交换槽位: %1 <-> %2")
                                   .arg(args.value(1), args.value(2)),
                               1);
  } else if (cmd == "/swapself") {
    DebugHelper::recordTreeLog(
        logTarget, "├─ 🔄 [Slot刷新] 准备状态改变，请求更新玩家名字颜色", 1);
  } else if (cmd == "/bots" || cmd == "/bot") {
    QString botParam = fullText.section(' ', 1).trimmed();

    // --- 0. 裸查询：/bot=当前机器人；/bots=全部机器人（不切服） ---
    if (botParam.isEmpty()) {
      replyBotStatusQuery(cmdFrom, cmd == "/bots");
      return;
    }

    QRegularExpression ipRegex(
        R"(^(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})(?::(\d+))?$)");
    QRegularExpressionMatch match = ipRegex.match(botParam);

    bool inRoomOrGame = RoomManager::instance().isInRoom() ||
                        RoomManager::instance().isInGame();

    // --- A. 自定义 IP 模式 (/bots 127.0.0.1:6116) ---
    if (match.hasMatch()) {
      QString customIp = match.captured(1);
      int customPort =
          match.captured(2).isEmpty() ? 6116 : match.captured(2).toInt();
      QString displayName = QString("%1:%2").arg(customIp).arg(customPort);

      if (inRoomOrGame) {
        m_hasPendingBotSwitch = true;
        m_isPendingCustom = true;
        m_pendingCustomIp = customIp;
        m_pendingCustomPort = customPort;
        m_pendingServerDisplayName = displayName;

        DebugHelper::recordTreeLog(
            logTarget,
            QString("⏳ [预约切服] 房间内拦截: 记录目标 %1，等待离开房间后执行")
                .arg(displayName),
            0, true);
        emit RoomManager::instance().showMessage(
            tr("当前正在房间中，已预约切换至 [%1]，将在离开房间后自动切换")
                .arg(displayName),
            2, false);
      } else {
        m_isBotSwitching = true;
        m_pendingServerDisplayName = displayName;

        QSettings s(GlobalConfig::instance().getConfigFilePath(),
                    QSettings::IniFormat);
        s.setIniCodec("UTF-8");
        s.setValue("Bot/custom_ip", customIp);
        s.setValue("Bot/custom_port", customPort);
        s.sync();

        handleCustomServer();
      }
    }
    // --- B. 预设服务器模式 (/bots CN1, /bots US1) ---
    else {
      GlobalConfig::ServerName serverName =
          GlobalConfig::instance().stringToServerName(botParam);
      if (serverName != GlobalConfig::UNKNOWN) {
        QString displayName =
            GlobalConfig::instance().serverNameToString(serverName);

        if (inRoomOrGame) {
          m_hasPendingBotSwitch = true;
          m_isPendingCustom = false;
          m_pendingServerName = serverName;
          m_pendingServerDisplayName = displayName;

          DebugHelper::recordTreeLog(
              logTarget,
              QString(
                  "⏳ [预约切服] 房间内拦截: 记录目标 %1，等待离开房间后执行")
                  .arg(displayName),
              0, true);
          emit RoomManager::instance().showMessage(
              tr("当前正在房间中，已预约切换至 [%1]，将在离开房间后自动切换")
                  .arg(displayName),
              2, false);
        } else {
          m_isBotSwitching = true;
          m_pendingServerDisplayName = displayName;

          setupServer(serverName);
        }
      }
    }
    return;
  } else if (cmd == "/kick") {
    if (param.isEmpty()) {
      DebugHelper::recordTreeLog(
          logTarget,
          "└─ ⚠ [Kick校验失败] 缺失参数，用法: /kick <槽位号/玩家名>", 0, true);
      return;
    }
    finalCmd = "/rkick";
    DebugHelper::recordTreeLog(
        logTarget,
        QString("├─ 👢 [Kick] 房主请求踢出玩家: %1 (内部指令: %2)")
            .arg(param, finalCmd),
        1);
  } else if (cmd == "/ban") {
    if (param.isEmpty()) {
      DebugHelper::recordTreeLog(
          logTarget, "└─ ⚠ [Ban校验失败] 缺失参数，用法: /ban <槽位号/玩家名>",
          0, true);
      return;
    }
    finalCmd = "/rban";
    DebugHelper::recordTreeLog(
        logTarget,
        QString("├─ 🚫 [Ban] 房主请求封禁玩家: %1 (内部指令: %2)")
            .arg(param, finalCmd),
        1);
  } else if (cmd == "/close" || cmd == "/open" || cmd == "/hold" || cmd == "/comp") {
    // /comp <槽位号> [easy|normal|insane]：添加电脑（2026-11-25，仅调试 / 测试模式；War3Bot 非调试模式会拒绝）
    if (param.isEmpty()) {
      DebugHelper::recordTreeLog(
          logTarget, QString("└─ ⚠ [%1校验失败] 缺失目标槽位号").arg(cmd), 0,
          true);
      return;
    }
    DebugHelper::recordTreeLog(
        logTarget, QString("├─ 🚪 [%1] 目标槽位: %2").arg(cmd, param), 1);
  } else if (cmd == "/start") {
    DebugHelper::recordTreeLog(logTarget, "├─ ⚔ [Start] 房主发起启动对局请求",
                               1);
  } else if (cmd == "/latency" || cmd == "/lat" || cmd == "/l") {
    finalCmd = "/latency";
    if (param.trimmed().isEmpty()) {
      param.clear();
      DebugHelper::recordTreeLog(logTarget,
                                 "├─ 🔍 [Latency] 请求查询当前游戏延迟", 1);
    } else {
      bool ok = false;
      const int value = param.toInt(&ok);
      if (!ok) {
        DebugHelper::recordTreeLog(
            logTarget,
            "└─ ⚠ [Latency] 用法: -latency/-lat/-l <10-100>，单位毫秒", 0,
            true);
        return;
      }
      const int applied = qBound(10, value, 100);
      param = QString::number(applied);
      if (applied != value) {
        DebugHelper::recordTreeLog(
            logTarget,
            QString("├─ ⏱ [Latency] 请求 %1 ms 超出 10-100，按 %2 ms 发送")
                .arg(value)
                .arg(applied),
            1);
      } else {
        DebugHelper::recordTreeLog(
            logTarget,
            QString("├─ ⏱ [Latency] 请求把游戏发包间隔调整为 %1 ms")
                .arg(applied),
            1);
      }
    }
  }

  m_remoteHostClosedRetryCount.store(0, std::memory_order_relaxed);
  m_isConnectionReportedBroken.store(false, std::memory_order_relaxed);

  // 2. 统一执行发送并闭环
  DebugHelper::recordTreeLog(
      logTarget,
      QString("└─ 🚀 校验通过，转交 sendCommandMessage 派发指令: %1")
          .arg(finalCmd),
      0, true);
  sendCommandMessage(userName, roomName, finalCmd, param, flag);
}

// ==================== 定时器与心跳 ====================

void NetworkManager::startHeartbeat() {
  // 线程安全重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "startHeartbeat", Qt::QueuedConnection);
    return;
  }

  const QString logFile = "network_connection_state";

  if (!m_udpHeartbeatTimer->isActive()) {
    m_udpHeartbeatTimer->start();
    DebugHelper::recordTreeLog(
        logFile, "⏰ [UDP心跳] 心跳定时器已激活启动 (周期: 10s)", 0, true);
  }
  m_heartbeatRunning.storeRelaxed(true);
}

void NetworkManager::stopHeartbeat() {
  // 线程安全重定向
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "stopHeartbeat", Qt::QueuedConnection);
    return;
  }

  if (m_udpHeartbeatTimer) {
    m_udpHeartbeatTimer->stop();
  }
}

void NetworkManager::onTcpHeartbeatTimeout() {
  const QString logFile = "network_connection_state";

  // 1. 基础状态检查
  bool isConnected =
      (m_tcpSocket && m_tcpSocket->state() == QAbstractSocket::ConnectedState);

  if (!m_heartbeatRunning.loadRelaxed() || !isConnected) {
    static int tcpSkipCount = 0;
    // 每隔约 1 分钟打印一次温和提示，避免日志刷屏
    if (++tcpSkipCount % 6 == 0) {
      DebugHelper::recordTreeLog(logFile,
                                 "┌─ ⏳ [TCP心跳跳过] 当前运行状态不满足", 0);
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ 开关标志: %1")
              .arg(m_heartbeatRunning.loadRelaxed() ? "✅ On" : "❌ Off"),
          1);
      DebugHelper::recordTreeLog(
          logFile,
          QString("└─ 连接状态: %1")
              .arg(isConnected ? "✅ Connected" : "❌ Disconnected"),
          0, true);
    }

    if (!isConnected) {
      DebugHelper::recordTreeLog(
          logFile, "┌─ ⏳ [TCP心跳] 检测到控制链路处于物理断开态", 0);
      DebugHelper::recordTreeLog(
          logFile, "└─ 🔄 执行动作: 正在触发 connectToTcpServer 重新发起握手",
          0, true);
      connectToTcpServer();
    }

    return;
  }

  quint64 now = QDateTime::currentMSecsSinceEpoch();
  quint64 lastPong = m_tcpLastPongTime.load();

  // 2. 初始化检查 (首次运行)
  if (lastPong == 0) {
    m_tcpLastPongTime.store(now);
    DebugHelper::recordTreeLog(
        logFile, "💓 [TCP心跳] 首次运行监测完成，已校准基准时钟", 0, true);
    return;
  }

  // 3. 计算静默时间
  quint64 timeSinceLastPong = now - lastPong;

  // ==================== 场景 A: 严重超时断开 (> 60s) ====================
  if (timeSinceLastPong > 60000) {
    DebugHelper::recordTreeLog(
        logFile, "┌─ 🚨 [TCP心跳] 链路严重超时 (> 60s 无响应)", 0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ ⏱ 静默时长: %1 ms (阈值: 60000 ms)").arg(timeSinceLastPong),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 📅 最后响应: %1")
            .arg(QDateTime::fromMSecsSinceEpoch(lastPong).toString(
                "HH:mm:ss.zzz")),
        1);
    DebugHelper::recordTreeLog(
        logFile, "└─ 🛑 执行动作: 强制中断连接 (Abort) 并触发重连流程", 0,
        true);

    if (!m_isConnectionReportedBroken.load(std::memory_order_relaxed)) {
      m_isConnectionReportedBroken.store(true, std::memory_order_relaxed);
      emit RoomManager::instance().showMessage(
          tr("断开连接超过 60 秒，正在尝试重新连接服务器..."), 3, false);
    }

    // 重置状态
    m_tcpConsecutiveFailures.store(0);
    m_tcpLastPongTime.store(0); // 归零

    // TCP 特有操作：强制中断连接，触发 error 或 disconnected 信号进行重连
    if (m_tcpSocket) {
      m_tcpSocket->abort();
    }
    return;
  }

  // ==================== 场景 B: 网络波动警告 (> 15s) ====================
  if (timeSinceLastPong > 15000) {
    m_tcpConsecutiveFailures++;
    DebugHelper::recordTreeLog(logFile,
                               "┌─ ⚠ [TCP心跳] 检测到网络拥塞/高延迟波动", 0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🐌 静默延迟: %1 ms | 累计异常: %2 次")
            .arg(timeSinceLastPong)
            .arg(m_tcpConsecutiveFailures.load()),
        1);
    DebugHelper::recordTreeLog(
        logFile, "└─ 🚑 补救措施: 立即发送 C_S_HEARTBEAT 进行强保活探测", 0,
        true);
  }
  // ==================== 场景 C: 健康活跃状态 (<= 15s) ====================
  else {
    m_tcpConsecutiveFailures.store(0);
    static int normalTcpLogCount = 0;
    // 每 1 分钟输出一次健康汇报，避免每 10 秒无休止刷盘
    if (++normalTcpLogCount % 6 == 1) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("💓 [TCP心跳健康] 链路处于活跃保活中 (当前响应静默: %1 ms)")
              .arg(timeSinceLastPong),
          0, true);
    }
  }

  // 4. 发送 C_S_HEARTBEAT 保活报文
  sendTcpPacket(PacketType::C_S_HEARTBEAT, nullptr, 0);
}

void NetworkManager::onUdpHeartbeatTimeout() {
  const QString logFile = "network_connection_state";

  // 1. 基础状态检查
  if (!m_heartbeatRunning.loadRelaxed() || m_registrationState != Registered) {
    static int skipCount = 0;
    // 同样每隔约 1 分钟记录一次跳过状态
    if (++skipCount % 6 == 0) {
      DebugHelper::recordTreeLog(logFile, "┌─ ⏳ [UDP心跳跳过] 运行条件不满足",
                                 0);
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ 开关标志: %1")
              .arg(m_heartbeatRunning.loadRelaxed() ? "✅ On" : "❌ Off"),
          1);
      DebugHelper::recordTreeLog(
          logFile,
          QString("└─ 注册状态: %1")
              .arg(getRegistrationStateString(m_registrationState)),
          0, true);
    }

    if (m_registrationState != Registered) {
      DebugHelper::recordTreeLog(logFile,
                                 "┌─ ⏳ [UDP心跳] 当前未处于已注册状态", 0);
      DebugHelper::recordTreeLog(
          logFile,
          QString("└─ 🔄 状态为 [%1]，广播 unregisteredStateDetected "
                  "信号以请求注册")
              .arg(getRegistrationStateString(m_registrationState)),
          0, true);
      emit unregisteredStateDetected();
    }

    return;
  }

  quint64 now = QDateTime::currentMSecsSinceEpoch();
  quint64 lastPong = m_udpLastPongTime.load();

  // 2. 初始化检查 (首次运行)
  if (lastPong == 0) {
    m_udpLastPongTime.store(now);
    DebugHelper::recordTreeLog(
        logFile, "💓 [UDP心跳] 首次运行监测完成，已校准基准时钟", 0, true);
    return;
  }

  // 3. 计算静默时间
  quint64 timeSinceLastPong = now - lastPong;

  // ==================== 场景 A: 严重超时断开 (> 60s) ====================
  if (timeSinceLastPong > 60000) {
    DebugHelper::recordTreeLog(
        logFile, "┌─ 🚨 [UDP心跳] 链路严重超时 (> 60s 无响应)", 0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ ⏱ 静默时长: %1 ms (阈值: 60000 ms)").arg(timeSinceLastPong),
        1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 📅 最后响应: %1")
            .arg(QDateTime::fromMSecsSinceEpoch(lastPong).toString(
                "HH:mm:ss.zzz")),
        1);
    DebugHelper::recordTreeLog(logFile,
                               "└─ 🛑 执行动作: 强制重置 Session "
                               "与本地身份，触发重新注册 (Re-Register)",
                               0, true);

    // 重置状态
    m_registrationState = Unregistered;
    m_sessionId = 0;
    m_udpConsecutiveFailures = 0;
    m_udpLastPongTime.store(0); // 归零

    // 尝试重连
    emit unregisteredStateDetected();
    return; // 重连后直接返回，不再发送心跳包
  }

  // ==================== 场景 B: 网络波动警告 (> 15s) ====================
  if (timeSinceLastPong > 15000) {
    m_udpConsecutiveFailures++;
    DebugHelper::recordTreeLog(logFile, "┌─ ⚠ [UDP心跳] 检测到丢包或高延迟抖动",
                               0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 🐌 静默时长: %1 ms | 连续未响应: %2 次")
            .arg(timeSinceLastPong)
            .arg(m_udpConsecutiveFailures.load()),
        1);
    DebugHelper::recordTreeLog(
        logFile, "└─ 🚑 补救措施: 立即下发 C_S_HEARTBEAT 探测", 0, true);
  }
  // ==================== 场景 C: 健康活跃状态 (<= 15s) ====================
  else {
    m_udpConsecutiveFailures = 0;
    static int normalUdpLogCount = 0;
    // 每 1 分钟记录一次健康保活汇报
    if (++normalUdpLogCount % 6 == 1) {
      DebugHelper::recordTreeLog(
          logFile,
          QString("💓 [UDP心跳健康] 链路处于活跃保活中 (当前响应静默: %1 ms)")
              .arg(timeSinceLastPong),
          0, true);
    }
  }

  // 4. 发送 C_S_HEARTBEAT
  sendUdpPacket(PacketType::C_S_HEARTBEAT);
}

void NetworkManager::onRegistrationTimeout() {
  if (m_registrationState == Registering) {
    const QString logFile = "server_register";
    DebugHelper::recordTreeLog(
        logFile, "⏰ [注册超时] 等待服务器回应超过 15 秒，标记为 Failed", 0,
        true);
    m_registrationState = Failed;
    emit registrationStatus(false, "超时");
    if (m_roomServerSwitchPending) {
      const QString target = m_roomServerSwitchTarget;
      m_roomServerSwitchPending = false;
      emit roomServerSwitchCompleted(false, target, tr("连接目标服务器超时"));
    }
  }
}

void NetworkManager::onNetworkCheckTimeout() {
  NetworkDetector::instance().detectNetworkEnvironment(false);
  if (m_registrationState == Registered) {
    pingServer(true, true);
  }
}

void NetworkManager::onRoomStateChangedForPendingSwitch() {
  bool inRoomOrGame =
      RoomManager::instance().isInRoom() || RoomManager::instance().isInGame();
  if (!inRoomOrGame && m_hasPendingBotSwitch) {
    executePendingServerSwitch();
  }
}

void NetworkManager::onGlobalConstStringDumpTimeout() {
  dumpGlobalConstStringMap();
}

// ==================== IPC 复杂逻辑  ====================

void NetworkManager::dispatchIpcBufferMessage(const MessageSlot &messageSlot,
                                              const QString &userName,
                                              const QString &clientId) {
  PERF_FUNCTION();
  PERF_PARAMETER("IpcMessageType", ipcMessageTypeToString(messageSlot.type));
  PERF_PARAMETER("payloadSizeBytes", QString::number(messageSlot.size));
  PERF_PARAMETER("hasUserName", userName.isEmpty() ? QStringLiteral("false")
                                                   : QStringLiteral("true"));
  PERF_PARAMETER("hasClientId", clientId.isEmpty() ? QStringLiteral("false")
                                                   : QStringLiteral("true"));
  if (messageSlot.type == MSG_TYPE_EMPTY) {
    return;
  }

  // 基础长度校验
  if (messageSlot.size > MAX_IPC_PACKET_SIZE) {
    DebugHelper::recordTreeLog(
        "ipc_message",
        QString("❌ [IPC 错误] 非法包大小: %1 字节 | 类型: %2 (已丢弃)")
            .arg(messageSlot.size)
            .arg(ipcMessageTypeToString(messageSlot.type)),
        0, true);
    return;
  }

  // 处理消息
  switch (messageSlot.type) {
  case MSG_TYPE_CONNECT_REQUEST: {
    DebugHelper::recordTreeLog(
        "ipc_message",
        QString("┌─ 🔌 [IPC] 收到 DLL 连接握手请求 | Socket: %1")
            .arg(messageSlot.socket),
        0);
    DebugHelper::recordTreeLog(
        "ipc_message",
        QString("├─ ℹ 地址结构体长度: %1 字节").arg(messageSlot.size), 1);

    if (messageSlot.size >= sizeof(sockaddr_in)) {
      const sockaddr_in &address = messageSlot.payload.addr;
      QHostAddress targetAddress(ntohl(address.sin_addr.s_addr));
      DebugHelper::recordTreeLog("ipc_message",
                                 QString("└─ 📍 目标解析端点: %1:%2")
                                     .arg(targetAddress.toString())
                                     .arg(ntohs(address.sin_port)),
                                 0, true);
    } else {
      DebugHelper::recordTreeLog(
          "ipc_message", "└─ ⚠ 目标地址结构体长度不足，无法解析 IPv4 端点", 0,
          true);
    }
    break;
  }

  case MSG_TYPE_PACKET_TO_LAUNCHER: {
    QByteArray gameData(messageSlot.payload.data, messageSlot.size);

    DebugHelper::recordTreeLog(
        "ipc_message",
        QString("┌─ 🎮 [IPC] 收到游戏数据包 (MSG_TYPE_PACKET_TO_LAUNCHER) | "
                "Socket: %1 | 长度: %2 字节")
            .arg(messageSlot.socket)
            .arg(gameData.size()),
        0);

    // 确保包头是 0xFF，且长度至少包含 Header(4) + Fixed(24) = 28字节
    if (gameData.size() >= 28 &&
        static_cast<unsigned char>(gameData[0]) == 0xFF) {
      unsigned char packetId = static_cast<unsigned char>(gameData[1]);

      if (packetId == 0x0F) { // SID_CHATEVENT
        QDataStream stream(gameData);
        stream.setByteOrder(QDataStream::LittleEndian);
        stream.skipRawData(4);

        quint32 eventId, flags, ping, ipInt, accNum, authority;
        stream >> eventId >> flags >> ping >> ipInt >> accNum >> authority;
        QHostAddress ipAddr(ipInt);

        int offset = 28;
        auto extractString = [&](int &startOffset) -> QString {
          if (startOffset >= gameData.size())
            return QString();
          int end = gameData.indexOf('\0', startOffset);
          if (end == -1)
            return QString();
          QByteArray strBytes = gameData.mid(startOffset, end - startOffset);
          startOffset = end + 1;
          return QString::fromUtf8(strBytes);
        };

        QString user = extractString(offset);
        QString text = extractString(offset);

        DebugHelper::recordTreeLog(
            "ipc_message", "├─ 🔍 [SID_CHATEVENT] 检测到聊天事件报文", 1);
        DebugHelper::recordTreeLog(
            "ipc_message",
            QString("├─ EventID: 0x%1 | Flags: 0x%2 | Ping: %3 ms | IP: %4")
                .arg(eventId, 2, 16, QLatin1Char('0'))
                .arg(flags, 8, 16, QLatin1Char('0'))
                .arg(ping)
                .arg(ipAddr.toString()),
            1);
        DebugHelper::recordTreeLog(
            "ipc_message",
            QString("└─ 👤 发言玩家: %1 | 💬 文本: \"%2\"").arg(user, text), 0,
            true);

        if (text.startsWith("/")) {
          // 不处理，由游戏内部处理
          // handleChatCommand(text, user);
        }
      } else {
        DebugHelper::recordTreeLog("ipc_message",
                                   QString("└─ ℹ 其他类型数据包 ID: 0x%1")
                                       .arg(packetId, 2, 16, QLatin1Char('0'))
                                       .toUpper(),
                                   0, true);
      }
    } else {
      DebugHelper::recordTreeLog(
          "ipc_message",
          QString("└─ 📒 数据 Hex: %1")
              .arg(QString(gameData.left(32).toHex(' ').toUpper())),
          0, true);
    }
    break;
  }

  case MSG_TYPE_CMD_CREATE_GAME: {
    if (messageSlot.size > 0) {
      QString text =
          QString::fromUtf8(messageSlot.payload.data, messageSlot.size)
              .trimmed();
      DebugHelper::recordTreeLog(
          "room_command",
          QString("🎮 [IPC Buffer] 收到建房指令: %1 (操作者: %2)")
              .arg(text, userName),
          0, true);

      // 来源：IPC 消息触发建房
      handleChatCommand(text, userName, "IPC Message Create Game");
      m_lastHostUserName = userName;
      m_lastHostCommand = text;
    }
    break;
  }

  case MSG_TYPE_CMD_UNHOST: {
    DebugHelper::recordTreeLog(
        "room_command",
        QString("🔍 [IPC Buffer] 收到取消房间指令 (操作者: %1)").arg(userName),
        0, true);
    // 来源：IPC 消息触发解散
    handleChatCommand("/unhost", userName, "IPC Message Unhost Game",
                      Flag_IpcUnhost);
    m_lastHostCommand.clear();
    break;
  }

  case MSG_TYPE_CMD_SWAP: {
    if (messageSlot.size >= 2) {
      int s1 = static_cast<int>(messageSlot.payload.data[0]);
      int s2 = static_cast<int>(messageSlot.payload.data[1]);
      QString swapCmd = QString("/swap %1 %2").arg(s1).arg(s2);
      DebugHelper::recordTreeLog(
          "room_command",
          QString("🔄 [IPC Buffer] 收到交换位置指令: %1 (操作者: %2)")
              .arg(swapCmd, userName),
          0, true);
      // 来源：IPC 消息触发换位
      handleChatCommand(swapCmd, userName, "IPC Message Swap Slots");
    }
    break;
  }

  case MSG_TYPE_CMD_SWAPSELF: {
    DebugHelper::recordTreeLog(
        "room_command",
        QString("🔄 [IPC Buffer] 收到刷新个人状态指令 (操作者: %1)")
            .arg(userName),
        0, true);
    // 来源：IPC 消息触发刷新自身状态
    handleChatCommand("/swapself", userName, "IPC Message Swap Self");
    break;
  }

  case MSG_TYPE_CMD_READY: {
    DebugHelper::recordTreeLog(
        "room_command",
        QString("✅ [IPC Buffer] 收到准备指令 (操作者: %1)").arg(userName), 0,
        true);
    // 来源：IPC 消息触发准备
    handleChatCommand("/ready", userName, "IPC Message Ready");
    break;
  }

  case MSG_TYPE_CMD_UNREADY: {
    DebugHelper::recordTreeLog(
        "room_command",
        QString("🛑 [IPC Buffer] 收到取消准备指令 (操作者: %1)").arg(userName),
        0, true);
    // 来源：IPC 消息触发取消准备
    handleChatCommand("/unready", userName, "IPC Message Unready");
    break;
  }

  case MSG_TYPE_CMD_KICK: {
    QString target =
        QString::fromUtf8(messageSlot.payload.data, messageSlot.size).trimmed();
    if (!target.isEmpty()) {
      DebugHelper::recordTreeLog(
          "room_command",
          QString("👢 [IPC Buffer] 收到踢人指令 | 目标: %1 (操作者: %2)")
              .arg(target, userName),
          0, true);
      // 来源：IPC 消息触发踢人
      handleChatCommand("/kick " + target, userName, "IPC Message Kick Player");
    }
    break;
  }

  case MSG_TYPE_CMD_BAN: {
    QString target =
        QString::fromUtf8(messageSlot.payload.data, messageSlot.size).trimmed();
    if (!target.isEmpty()) {
      DebugHelper::recordTreeLog(
          "room_command",
          QString("🚫 [IPC Buffer] 收到封禁指令 | 目标: %1 (操作者: %2)")
              .arg(target, userName),
          0, true);
      // 来源：IPC 消息触发封禁
      handleChatCommand("/ban " + target, userName, "IPC Message Ban Player");
    }
    break;
  }

  case MSG_TYPE_CMD_LEAVE: {
    DebugHelper::recordTreeLog(
        "room_command",
        QString("🚪 [IPC Buffer] 收到离开房间指令 (操作者: %1)").arg(userName),
        0, true);

    handleChatCommand("/leave", userName, "User Clicked Leave", Flag_IpcLeave);

    RoomManager::instance().cleanup();
    GameManager::instance().cleanup();
    resetLaunchingState();
    break;
  }

  case MSG_TYPE_CMD_LATENCY: {
    QString valueText =
        QString::fromUtf8(messageSlot.payload.data, messageSlot.size).trimmed();
    QString latencyCmd = valueText.isEmpty()
                             ? QStringLiteral("/latency")
                             : QStringLiteral("/latency %1").arg(valueText);
    DebugHelper::recordTreeLog(
        "room_command",
        QString("⏱ [IPC Buffer] 收到游戏内延迟指令: %1 (操作者: %2)")
            .arg(latencyCmd, userName),
        0, true);
    handleChatCommand(latencyCmd, userName, "IPC Message Game Latency");
    break;
  }

  case MSG_TYPE_CMD_BOT: {
    DebugHelper::recordTreeLog(
        "room_command",
        QString("🤖 [IPC Buffer] 收到单独 /bot 查询 (操作者: %1)").arg(userName),
        0, true);
    replyBotStatusQuery(QStringLiteral("IPC Message Game Bot Query"), false);
    break;
  }

  case MSG_TYPE_CMD_BOTS: {
    DebugHelper::recordTreeLog(
        "room_command",
        QString("🤖 [IPC Buffer] 收到单独 /bots 查询 (操作者: %1)").arg(userName),
        0, true);
    replyBotStatusQuery(QStringLiteral("IPC Message Game Bots Query"), true);
    break;
  }

  case MSG_TYPE_CMD_START: {
    DebugHelper::recordTreeLog(
        "room_command",
        QString("⚔ [IPC Buffer] 收到开始游戏指令 (操作者: %1)").arg(userName),
        0, true);
    // 来源：IPC 消息触发开始游戏
    handleChatCommand("/start", userName, "IPC Message Start Game");
    break;
  }

  case MSG_TYPE_PRE_JOIN_ROOM: {
    if (messageSlot.size >= 128) {
      QString joinUserName =
          QString::fromUtf8(messageSlot.payload.data, 32).trimmed();
      QString joinRoomName =
          QString::fromUtf8(messageSlot.payload.data + 32, 32).trimmed();
      QString joinClientId =
          QString::fromUtf8(messageSlot.payload.data + 64, 64).trimmed();

      RoomManager::instance().setUserName(joinUserName,
                                          "Ipc Msg Pre Join Room");
      RoomManager::instance().setRoomName(joinRoomName,
                                          "Ipc Msg Pre Join Room");
      RoomManager::instance().setJoinSource(RoomManager::War3Client,
                                            "Ipc Msg Pre Join Room");

      const QString logFile = "room_pre_join";
      DebugHelper::recordTreeLog(
          logFile, "┌─ 🛡 [IPC Buffer] 触发预加入报备 (PreJoin)", 0);
      DebugHelper::recordTreeLog(logFile,
                                 QString("├─ 👤 玩家: %1 | 🏠 房间: %2")
                                     .arg(joinUserName, joinRoomName),
                                 1);
      DebugHelper::recordTreeLog(
          logFile, QString("└─ 🆔 客户端: %1").arg(joinClientId), 0, true);

      sendPreJoinRoom(joinUserName, joinRoomName, "", joinClientId,
                      RoomManager::War3Client,
                      "NetworkManager::dispatchIpcBufferMessage");
    } else {
      DebugHelper::recordTreeLog(
          "room_pre_join",
          QString("❌ [IPC Buffer] 预加入报备包长度不足: %1 字节 (需 >= 128)")
              .arg(messageSlot.size),
          0, true);
    }
    break;
  }

  case MSG_TYPE_ROOM_NAME_CHANGED: {
    if (messageSlot.size > 0) {
      QString newName =
          QString::fromUtf8(messageSlot.payload.data, messageSlot.size)
              .trimmed();

      if (!newName.isEmpty()) {
        RoomManager::instance().setRoomName(newName,
                                            "Ipc Msg Room Name Changed");
        DebugHelper::recordTreeLog(
            "room_name",
            QString("🏠 [IPC Buffer] 房名已完成校准更新: [%1]").arg(newName), 0,
            true);
      } else {
        DebugHelper::recordTreeLog(
            "room_name", "⚠ [IPC Buffer] 收到空的房名更新通知，已忽略", 0,
            true);
      }
    }
    break;
  }

  case MSG_TYPE_GAME_MODE_CHANGED: {
    if (messageSlot.size >= sizeof(GameMode)) {
      GameMode newMode = GameMode::NM;
      memcpy(&newMode, messageSlot.payload.data, sizeof(GameMode));
      QString modeShortString = gameModeToShortString(newMode);
      // 以 DLL 检测结果为准，写入 runtimeMode；ComboBox 的 selectedMode 保持建房选择
      RoomManager::instance().setGameMode(modeShortString,
                                          "Ipc Msg Game Mode Changed");
      QString modeString = gameModeToString(newMode);
      const QString normalizedMode = modeShortString.trimmed().toUpper();
      DebugHelper::recordTreeLog(
          "game_mode",
          QString("🎮 [IPC Buffer] DLL模式校准: [%1] → runtime=%2 (已排队同步至 RoomManager)")
              .arg(modeString, normalizedMode),
          0, true);
      // 非 NM 时清掉阵营英雄池，避免 AP 误闪 NM 后残留池干扰
      if (newMode != GameMode::NM) {
        QMetaObject::invokeMethod(&GameManager::instance(), "clearNmTeamHeroPool",
                                  Qt::QueuedConnection);
      }
      if (newMode == GameMode::SD) {
        QMetaObject::invokeMethod(&GameManager::instance(),
                                  "notifySdHeroPickStarted",
                                  Qt::QueuedConnection);
      } else if (newMode == GameMode::AR) {
        QMetaObject::invokeMethod(&GameManager::instance(),
                                  "notifyArHeroDisplayStarted",
                                  Qt::QueuedConnection);
      }
    } else {
      DebugHelper::recordTreeLog(
          "game_mode",
          QString("❌ [IPC 错误] 收到游戏模式更新包，但数据大小不足: %1 字节")
              .arg(messageSlot.size),
          0, true);
    }
    break;
  }

  case MSG_TYPE_REPLACE_SLOT: {
    DebugHelper::recordTreeLog(
        "replace_slot",
        QString("🔄 [IPC Buffer] 捕获到替换槽位信号 (用户: %1 | ClientId: %2)")
            .arg(userName, clientId),
        0, true);
    sendReplaceSlot(userName, clientId);
    break;
  }

  case MSG_TYPE_FIRST_PICK_TEAM_SYNC: {
    int firstPickTeam = 0;
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData) {
      firstPickTeam = static_cast<int>(sharedData->firstPickTeam);
    }

    QString teamName =
        (firstPickTeam == 1 ? "近卫"
                            : (firstPickTeam == 2 ? "天灾" : "未确定"));

    DebugHelper::recordTreeLog("hero_pick_first_team_sync",
                               QString("🛡 [IPC] 先手阵营同步 | 阵营: %1 (%2)")
                                   .arg(firstPickTeam)
                                   .arg(teamName),
                               0, true);

    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyFirstPickTeamChanged",
                              Qt::QueuedConnection, Q_ARG(int, firstPickTeam));
    break;
  }

  case MSG_TYPE_PICK_TIMER_SYNC: {
    int seconds = 0;
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData) {
      seconds = static_cast<int>(sharedData->pickHeroRemaining1);
    }

    DebugHelper::recordTreeLog(
        "hero_wait_sync", QString("⏱ [IPC] 选择剩余秒数同步: %1s").arg(seconds),
        0, true);

    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyPickHeroRemaining1Changed",
                              Qt::QueuedConnection, Q_ARG(int, seconds));
    break;
  }

  case MSG_TYPE_TURN_TIMER_SYNC: {
    int seconds = 0;
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData) {
      seconds = static_cast<int>(sharedData->pickHeroRemaining2);
    }

    DebugHelper::recordTreeLog(
        "hero_wait_sync", QString("⏱ [IPC] 轮选剩余秒数同步: %1s").arg(seconds),
        0, true);

    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyPickHeroRemaining2Changed",
                              Qt::QueuedConnection, Q_ARG(int, seconds));
    break;
  }

  case MSG_TYPE_SYNC_CM_DRAFT_TIMER: {
    if (messageSlot.size < sizeof(CmDraftTimerSyncPayload)) {
      DebugHelper::recordTreeLog("cm_draft_timer",
                                 "❌ [IPC] CM计时同步包长度不足", 0, true);
      break;
    }

    const auto *payload = reinterpret_cast<const CmDraftTimerSyncPayload *>(
        messageSlot.payload.data);
    if (payload->timerKind != CM_DRAFT_TIMER_PY0 &&
        payload->timerKind != CM_DRAFT_TIMER_PX0) {
      DebugHelper::recordTreeLog(
          "cm_draft_timer",
          QString("❌ [IPC] CM计时类型无效: %1").arg(payload->timerKind), 0,
          true);
      break;
    }
    if ((payload->timerKind == CM_DRAFT_TIMER_PY0 && payload->teamIndex != 0) ||
        (payload->timerKind == CM_DRAFT_TIMER_PX0 &&
         (payload->teamIndex == 0 || payload->teamIndex >= MAX_TEAM))) {
      DebugHelper::recordTreeLog(
          "cm_draft_timer",
          QString("❌ [IPC] CM计时队伍索引无效: %1").arg(payload->teamIndex), 0,
          true);
      break;
    }

    if (payload->remainingSeconds >
        static_cast<uint32_t>(std::numeric_limits<int>::max())) {
      DebugHelper::recordTreeLog("cm_draft_timer",
                                 QString("❌ [IPC] CM计时值超出可显示范围: %1")
                                     .arg(payload->remainingSeconds),
                                 0, true);
      break;
    }

    QMetaObject::invokeMethod(
        &GameManager::instance(), "notifyCmDraftTimerChanged",
        Qt::QueuedConnection, Q_ARG(int, static_cast<int>(payload->timerKind)),
        Q_ARG(int, static_cast<int>(payload->teamIndex)),
        Q_ARG(int, static_cast<int>(payload->remainingSeconds)));
    break;
  }

  case MSG_TYPE_SYNC_CM_DRAFT_PHASE: {
    if (messageSlot.size < sizeof(CmDraftPhaseSyncPayload)) {
      DebugHelper::recordTreeLog("cm_draft_phase",
                                 "❌ [IPC] CM阶段同步包长度不足", 0, true);
      break;
    }

    const auto *payload = reinterpret_cast<const CmDraftPhaseSyncPayload *>(
        messageSlot.payload.data);
    const bool isReset =
        payload->round == 0 && payload->phase == CM_DRAFT_PHASE_UNKNOWN;
    const bool isValidPhase = payload->phase == CM_DRAFT_PHASE_BAN ||
                              payload->phase == CM_DRAFT_PHASE_PICK;
    if (!isReset &&
        (payload->round < 1 || payload->round > 3 || !isValidPhase)) {
      DebugHelper::recordTreeLog(
          "cm_draft_phase",
          QString("❌ [IPC] CM轮次/阶段无效: round=%1, phase=%2")
              .arg(payload->round)
              .arg(payload->phase),
          0, true);
      break;
    }

    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyCmDraftPhaseChanged", Qt::QueuedConnection,
                              Q_ARG(int, static_cast<int>(payload->round)),
                              Q_ARG(int, static_cast<int>(payload->phase)));
    break;
  }

  case MSG_TYPE_SYNC_CM_DRAFT_TURN_STATE: {
    if (messageSlot.size != sizeof(CmDraftTurnStateSyncPayload)) {
      DebugHelper::recordTreeLog(
          "cm_draft_phase",
          QString("❌ [IPC] CM行动队伍通知长度无效: %1").arg(messageSlot.size),
          0, true);
      break;
    }

    const auto *payload = reinterpret_cast<const CmDraftTurnStateSyncPayload *>(
        messageSlot.payload.data);
    if (payload->turnState > 3) {
      DebugHelper::recordTreeLog(
          "cm_draft_phase",
          QString("❌ [IPC] CM行动队伍状态无效: %1").arg(payload->turnState), 0,
          true);
      break;
    }

    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyCmDraftTurnStateChanged",
                              Qt::QueuedConnection);
    break;
  }

  case MSG_TYPE_SYNC_CM_DRAFT_HERO_LIST: {
    if (messageSlot.size != 0) {
      DebugHelper::recordTreeLog(
          "cm_draft_hero_lists",
          QString("❌ [IPC] CM英雄列表通知载荷长度无效: %1")
              .arg(messageSlot.size),
          0, true);
      break;
    }

    DebugHelper::recordTreeLog(
        "cm_draft_hero_lists",
        "📋 [IPC] CM英雄禁用/选择列表已更新，通知界面刷新", 0, true);
    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyCmDraftHeroListsChanged",
                              Qt::QueuedConnection);
    break;
  }

  case MSG_TYPE_TURN_ROUND_SYNC: {
    int round = 0;
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData) {
      round = static_cast<int>(sharedData->currentRound);
    }

    DebugHelper::recordTreeLog(
        "hero_pick_turn_round_sync",
        QString("🔄 [IPC] 选人环境轮次同步 | 轮次: %1").arg(round), 0, true);

    QMetaObject::invokeMethod(&GameManager::instance(), "notifTurnRoundChanged",
                              Qt::QueuedConnection, Q_ARG(int, round));
    break;
  }

  case MSG_TYPE_HERO_POOL_RANDOM_SYNC: {
    if (messageSlot.size < sizeof(IndexOrValuePayload)) {
      DebugHelper::recordTreeLog("hero_pool_random_sync",
                                 "❌ [IPC] RD池随机英雄同步包长度不足", 0,
                                 true);
      break;
    }

    const auto *payload =
        reinterpret_cast<const IndexOrValuePayload *>(messageSlot.payload.data);
    int slotIndex = payload->index;
    int heroIndex = payload->value;

    DebugHelper::recordTreeLog(
        "hero_pool_random_sync",
        QString("📋 [IPC] RD 随机槽位映射更新 | 槽位: %1 -> 英雄序号: %2")
            .arg(slotIndex)
            .arg(heroIndex),
        0, true);

    QMetaObject::invokeMethod(
        &GameManager::instance(), "notifyHeroPoolRandomUpdated",
        Qt::QueuedConnection, Q_ARG(int, slotIndex), Q_ARG(int, heroIndex));
    break;
  }

  case MSG_TYPE_NM_TEAM_HERO_POOL_SYNC: {
    if (messageSlot.size < sizeof(IndexOrValuePayload)) {
      DebugHelper::recordTreeLog("nm_team_hero_pool_sync",
                                 "❌ [IPC] NM 阵营英雄池同步包长度不足", 0,
                                 true);
      break;
    }

    const auto *payload =
        reinterpret_cast<const IndexOrValuePayload *>(messageSlot.payload.data);
    const int team = payload->index;
    const int heroIndex = payload->value;

    DebugHelper::recordTreeLog(
        "nm_team_hero_pool_sync",
        QString("📋 [IPC] NM 阵营英雄池更新 | 阵营: %1 -> 英雄序号: %2")
            .arg(team == 1 ? QStringLiteral("近卫")
                           : (team == 2 ? QStringLiteral("天灾")
                                        : QString::number(team)))
            .arg(heroIndex),
        0, true);

    QMetaObject::invokeMethod(
        &GameManager::instance(), "notifyNmTeamHeroPoolUpdated",
        Qt::QueuedConnection, Q_ARG(int, team), Q_ARG(int, heroIndex));
    break;
  }

  case MSG_TYPE_RANDOM_HERO_STATE_CHANGED: {
    if (messageSlot.size != sizeof(RandomHeroStateChangedPayload)) {
      DebugHelper::recordTreeLog(
          "random_hero_state",
          QString("❌ [IPC] 随机英雄状态载荷长度无效: %1")
              .arg(messageSlot.size),
          0, true);
      break;
    }

    const auto *payload =
        reinterpret_cast<const RandomHeroStateChangedPayload *>(
            messageSlot.payload.data);
    if ((payload->kind == RANDOM_HERO_STATE_R_ARRAY &&
         payload->index >= MAX_HERO) ||
        (payload->kind == RANDOM_HERO_STATE_SD_CANDIDATE &&
         (payload->playerIndex >= MAX_SLOT ||
          payload->index >= MAX_SD_RANDOM_HEROES)) ||
        (payload->kind != RANDOM_HERO_STATE_R_ARRAY &&
         payload->kind != RANDOM_HERO_STATE_SD_CANDIDATE &&
         payload->kind != RANDOM_HERO_STATE_RESET)) {
      DebugHelper::recordTreeLog("random_hero_state",
                                 "❌ [IPC] 随机英雄状态载荷字段越界或类型未知",
                                 0, true);
      break;
    }

    if (payload->kind == RANDOM_HERO_STATE_RESET) {
      DebugHelper::recordTreeLog("random_hero_state",
                                 "♻️ [IPC] R数组镜像与SD候选已重置", 0, true);
    } else if (payload->kind == RANDOM_HERO_STATE_R_ARRAY) {
      DebugHelper::recordTreeLog(
          "random_hero_state",
          QString("🎲 [IPC] R[%1] 状态更新为 %2")
              .arg(payload->index)
              .arg(payload->value != 0 ? "true" : "false"),
          0, true);
    } else {
      DebugHelper::recordTreeLog(
          "random_hero_state",
          QString("🎲 [IPC] 玩家索引 %1 的 SD 候选 %2 更新 | unitId: 0x%3")
              .arg(payload->playerIndex)
              .arg(payload->index + 1)
              .arg(payload->value, 8, 16, QLatin1Char('0'))
              .toUpper(),
          0, true);
    }

    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyRandomHeroStateChanged",
                              Qt::QueuedConnection);
    break;
  }

  case MSG_TYPE_SYNC_XL_BAN:
    QMetaObject::invokeMethod(&GameManager::instance(), "notifyXlDraftChanged",
                              Qt::QueuedConnection);
    break;

  case MSG_TYPE_HERO_WAIT_TIMER_START: {
    int remainingSec = 0;
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData) {
      remainingSec = static_cast<int>(sharedData->pickHeroRemaining0);
    }

    DebugHelper::recordTreeLog(
        "hero_wait_sync",
        QString("⏱ [IPC] 选人准备倒计时启动 | 初始时长: %1s").arg(remainingSec),
        0, true);

    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyHeroWaitTimerStart", Qt::QueuedConnection);
    break;
  }

  case MSG_TYPE_HERO_WAIT_TIMER_END: {
    DebugHelper::recordTreeLog("hero_wait_sync",
                               "🏁 [IPC] 选人准备阶段结束，切入正式选人环节", 0,
                               true);

    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyHeroWaitTimerEnd", Qt::QueuedConnection);
    break;
  }

  case MSG_TYPE_HERO_ICONS_READY: {
    DebugHelper::recordTreeLog(
        "hero_icons", "🔔 [IPC] 收到 DLL 通知：英雄图标路径已就绪", 0, true);
    DotaHeroHelper::instance().syncFromSharedData();
    break;
  }

  case MSG_TYPE_HERO_ICON_CONVERTED: {
    if (messageSlot.size < sizeof(int)) {
      DebugHelper::recordTreeLog(
          "hero_icons", "❌ [IPC] 图标转换包大小异常 (size < sizeof(int))", 0,
          true);
      break;
    }

    int heroIndex = *reinterpret_cast<const int *>(messageSlot.payload.data);
    QString heroPath = QString::fromUtf8(messageSlot.payload.data + sizeof(int),
                                         messageSlot.size - sizeof(int))
                           .trimmed();

    bool isValid = false;
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData && heroIndex >= 1 && heroIndex <= MAX_DOTA83_HERO) {
      if (sharedData->allHeroIconSource[heroIndex].path1[0] != '\0') {
        isValid = true;
      }
    }

    if (isValid) {
      DebugHelper::recordTreeLog(
          "hero_icons",
          QString("✅ [图标转换] 英雄 #%1 渲染完成并存盘: %2")
              .arg(heroIndex)
              .arg(heroPath),
          0, true);

      QMetaObject::invokeMethod(&GameManager::instance(),
                                "notifyHeroIconConverted", Qt::QueuedConnection,
                                Q_ARG(int, heroIndex),
                                Q_ARG(QString, heroPath));
    } else {
      DebugHelper::recordTreeLog(
          "hero_icons",
          QString(
              "⚠ [IPC] 收到转换信号，但索引校验失败 (Idx: %1, MaxLimit: %2)")
              .arg(heroIndex)
              .arg(MAX_DOTA83_HERO),
          0, true);
    }
    break;
  }

  case MSG_TYPE_NOT_YOUR_TURN_PICK: {
    DebugHelper::recordTreeLog(
        "hero_pick_sync", "🚫 [IPC Buffer] 收到 DLL 拦截信号：没有轮到你选择",
        0, true);
    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyNotYourTurnToPick", Qt::QueuedConnection);
    break;
  }

  case MSG_TYPE_PLAYER_PICK_COMPLETED: {
    if (messageSlot.size < sizeof(PlayerPickCompletedPayload)) {
      DebugHelper::recordTreeLog("hero_pick_sync",
                                 "❌ [IPC] 玩家选人完成包长度不足", 0, true);
      break;
    }
    const auto *payload = reinterpret_cast<const PlayerPickCompletedPayload *>(
        messageSlot.payload.data);
    if (payload) {
      DebugHelper::recordTreeLog(
          "hero_pick_sync",
          QString(
              "🎯 [IPC] 玩家选人完成通知 | 序号: %1 | 槽位: %2 | 锁定状态: %3")
              .arg(payload->index)
              .arg(payload->slotIndex)
              .arg(payload->isCompleted ? "已锁定" : "未锁定"),
          0, true);

      QMetaObject::invokeMethod(
          &GameManager::instance(), "notifyPlayerPickCompleted",
          Qt::QueuedConnection, Q_ARG(int, payload->index),
          Q_ARG(int, payload->slotIndex), Q_ARG(bool, payload->isCompleted));
    }
    break;
  }

  case MSG_TYPE_DESIGNATED_ACTION_RECEIVED: {
    if (messageSlot.size < sizeof(DesignatedActionPayload)) {
      DebugHelper::recordTreeLog("action_report",
                                 "❌ [IPC] 玩家指定动作包长度不足", 0, true);
      break;
    }

    const auto *payload = reinterpret_cast<const DesignatedActionPayload *>(
        messageSlot.payload.data);

    QString actionName =
        (payload->actionType == 0x60) ? "CHAT(0x60)" : "SYNC(0x6B)";
    QString data = QString::fromUtf8(
        payload->data, strnlen(payload->data, sizeof(payload->data)));
    QString actionUserName = QString::fromUtf8(
        payload->userName,
        strnlen(payload->userName, sizeof(payload->userName)));

    DebugHelper::recordTreeLog(
        "action_report",
        QString("🎯 [DLL动作反馈] 玩家: %1 | 动作: %2 | 载荷: %3")
            .arg(actionUserName, actionName, data),
        0, true);

    sendDesignatedAction(payload->actionType, actionUserName, data,
                         payload->dataSize);
    break;
  }

  case MSG_TYPE_HERO_PICK_SYNCED: {
    PERF_FUNCTION();
    PERF_PARAMETER("IpcMessageType", ipcMessageTypeToString(messageSlot.type));
    PERF_PARAMETER("payloadSizeBytes", QString::number(messageSlot.size));

    if (messageSlot.size < sizeof(HeroIconSource)) {
      DebugHelper::recordTreeLog("hero_pick_sync",
                                 "❌ [IPC] 英雄图标资源包长度不足", 0, true);
      break;
    }

    const auto *syncHero =
        reinterpret_cast<const HeroIconSource *>(messageSlot.payload.data);

    QString heroName = QString::fromLocal8Bit(syncHero->name);
    QString heroId = QString::fromLatin1(syncHero->unitId);
    QString tavernId = QString::fromLatin1(syncHero->belongTavernId);
    QString displayId = QString::fromLatin1(syncHero->tavernId);
    QString teamStr = (syncHero->team == 1)
                          ? "🌳 近卫"
                          : (syncHero->team == 2 ? "💀 天灾" : "❓ 未知");

    DotaHeroHelper::instance().rememberUnitId(heroId, heroName);
    DotaHeroHelper::instance().rememberUnitId(displayId, heroName);
    // 同步记录会话英雄
    if (!heroName.isEmpty() && heroName != tr("未知单位")) {
      ReplayManager::instance().rememberSessionLocalHero(heroName);
    }

    int foundIndex = -1;
    auto *sharedData = IpcManager::instance().m_pSharedData;
    if (sharedData) {
      for (int i = 0; i < MAX_HERO; ++i) {
        if (strncmp(sharedData->allHeroIconSource[i].unitId, syncHero->unitId,
                    4) == 0) {
          foundIndex = i;
          break;
        }
      }
    }

    const QString logTag = "hero_pick_sync";
    DebugHelper::recordTreeLog(logTag, "┌─ 🎯 [权威同步: 选人确认]", 0);
    DebugHelper::recordTreeLog(logTag,
                               QString("├─ 🏷 英雄名称: %1").arg(heroName), 1);
    DebugHelper::recordTreeLog(logTag,
                               QString("├─ 🆔 英雄 ID : %1").arg(heroId), 1);
    DebugHelper::recordTreeLog(logTag,
                               QString("├─ 🚩 归属阵营: %1").arg(teamStr), 1);
    DebugHelper::recordTreeLog(logTag,
                               QString("├─ 🏛 来源酒馆: %1")
                                   .arg(tavernId.isEmpty() ? "未知" : tavernId),
                               1);

    if (foundIndex != -1) {
      DebugHelper::recordTreeLog(
          logTag, QString("├─ 🔢 全局序号: #%1").arg(foundIndex), 1);
      DebugHelper::recordTreeLog(
          logTag, "└─ ✅ 成功命中本地资源，正在触发 UI 刷新", 0, true);

      QMetaObject::invokeMethod(&GameManager::instance(), "notifyHeroPicked",
                                Qt::QueuedConnection, Q_ARG(int, foundIndex));
    } else {
      DebugHelper::recordTreeLog(
          logTag,
          QString("└─ ❌ 警告: ID [%1] 未在本地英雄库中备案").arg(heroId), 0,
          true);
    }
    break;
  }

  case MSG_TYPE_HERO_PICK_COMPLETED: {
    PERF_FUNCTION();
    PERF_PARAMETER("IpcMessageType", ipcMessageTypeToString(messageSlot.type));
    PERF_PARAMETER("payloadSizeBytes", QString::number(messageSlot.size));

    if (messageSlot.size < sizeof(PlayerPickCompletedPayload)) {
      DebugHelper::recordTreeLog(
          "hero_pick_sync",
          QString("❌ [IPC] 选人完成数据包长度不足: %1 字节")
              .arg(messageSlot.size),
          0, true);
      break;
    }

    const QString logTag = "hero_pick_sync";
    DebugHelper::recordTreeLog(logTag, "┌─ 🏆 [交易确认: 本地选人结束]", 0);

    if (messageSlot.size >= sizeof(HeroIconSource)) {
      const auto *syncHero =
          reinterpret_cast<const HeroIconSource *>(messageSlot.payload.data);
      QString heroName = QString::fromLocal8Bit(syncHero->name);
      DebugHelper::recordTreeLog(
          logTag, QStringLiteral("final pick: %1").arg(heroName), 1);
      ReplayManager::instance().rememberSessionLocalHero(heroName);
      DotaHeroHelper::instance().rememberUnitId(
          QString::fromLatin1(syncHero->unitId), heroName);
      DotaHeroHelper::instance().rememberUnitId(
          QString::fromLatin1(syncHero->tavernId), heroName);
    } else {
      const auto *payload =
          reinterpret_cast<const PlayerPickCompletedPayload *>(
              messageSlot.payload.data);
      DebugHelper::recordTreeLog(logTag,
                                 QString("├─ 🏷 本地槽位: %1 (Index: %2)")
                                     .arg(payload->slotIndex)
                                     .arg(payload->index),
                                 1);
    }

      // 通用选人完成同步记录会话英雄
      const int localHeroIndex = GameManager::instance().getXlLocalHeroIndex();
      const QString localHero = GameManager::instance().getHeroName(localHeroIndex);
      if (!localHero.isEmpty() && localHero != tr("未知单位")) {
        ReplayManager::instance().rememberSessionLocalHero(localHero);
      }
      DebugHelper::recordTreeLog(logTag, "└─ 🔒 动作: 已锁定本地操作面板", 0,
                               true);

    QMetaObject::invokeMethod(&GameManager::instance(),
                              "notifyHeroPickCompleted", Qt::QueuedConnection);
    break;
  }

  case MSG_TYPE_GLOBAL_CONST_STRING: {
    if (messageSlot.size < sizeof(GlobalConstStringPayload)) {
      DebugHelper::recordTreeLog(
          "global_const_string",
          QString("❌ [IPC] 全局常量字符串包长度不足: %1 字节")
              .arg(messageSlot.size),
          0, true);
      break;
    }

    const auto *payload = reinterpret_cast<const GlobalConstStringPayload *>(
        messageSlot.payload.data);

    QString keyStr = QString::fromUtf8(payload->key).trimmed();
    QString valStr = QString::fromUtf8(payload->value).trimmed();
    quint32 maxSize = payload->maxSize;

    if (keyStr.isEmpty())
      break;

    bool isNewString = !m_globalConstStringMap.contains(keyStr);
    GlobalConstString &globalConstString = m_globalConstStringMap[keyStr];

    globalConstString.key = keyStr;
    globalConstString.originalValue = valStr;
    globalConstString.bufferMaxSize = maxSize;
    globalConstString.hitCount++;
    globalConstString.lastSeenTime = QDateTime::currentDateTime();

    int utf8ByteLen = valStr.toUtf8().size();
    bool isOverflowRisk =
        (maxSize > 0 && utf8ByteLen >= static_cast<int>(maxSize));

    const QString logFile = "global_const_string";
    DebugHelper::recordTreeLog(
        logFile,
        QString("┌─ 🔤 [常量字符串捕获] Key: \"%1\" %2")
            .arg(keyStr, isNewString ? "🆕 (新发现)"
                                     : QString("🔁 (第%1次查询)")
                                           .arg(globalConstString.hitCount)),
        0);

    DebugHelper::recordTreeLog(
        logFile, QString("├─ 📝 原始内容: \"%1\"").arg(valStr), 1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 📦 缓冲区上限: %1 字节 (当前占用: %2 字节)")
            .arg(maxSize)
            .arg(utf8ByteLen),
        1);

    if (isOverflowRisk) {
      DebugHelper::recordTreeLog(
          logFile,
          QString(
              "├─ 🚨 [溢出警告] "
              "文本字节数(%1)接近/超过缓冲区容量(%2)，国际化替换时严禁超长！")
              .arg(utf8ByteLen)
              .arg(maxSize),
          1);
    }

    DebugHelper::recordTreeLog(logFile,
                               QString("└─ 📊 当前字典总词条数: %1")
                                   .arg(m_globalConstStringMap.size()),
                               0, true);

    emit globalConstStringReceived(keyStr, valStr, maxSize);
    break;
  }

  case MSG_TYPE_TRANSLATE_REQUEST: {
    if (messageSlot.size < sizeof(NotifyTranslatePayload)) {
      DebugHelper::recordTreeLog("chat_translate",
                                 "❌ [IPC] 聊天翻译请求包长度不足", 0, true);
      break;
    }

    // 1. 基础数据解析
    const auto *payload = reinterpret_cast<const NotifyTranslatePayload *>(
        messageSlot.payload.data);

    const quint32 msgId = static_cast<quint32>(payload->msgId);
    const quint32 pid = payload->pid;
    const quint32 flag = payload->flag;
    const quint32 extraScope = payload->extraScope;
    const quint32 direction = payload->direction; // 0: 接收, 1: 发送

    // 2. 文本清洗
    QString rawText =
        QString::fromUtf8(payload->message,
                          strnlen(payload->message, sizeof(payload->message)))
            .trimmed();

    // 3. 开启日志树
    QString dirStr = (direction == 1) ? "Outgoing (发送)" : "Incoming (接收)";
    DebugHelper::recordTreeLog(
        "chat_translate",
        QString("┌─ 📥 [翻译请求] %1 | ID: %2").arg(dirStr).arg(msgId), 0);
    DebugHelper::recordTreeLog(
        "chat_translate", QString("├─ 📝 原始文本: \"%1\"").arg(rawText), 1);

    // 4. 噪音拦截
    static QRegularExpression noiseRegex("[\\p{L}\\p{N}]");
    if (!rawText.contains(noiseRegex)) {
      DebugHelper::recordTreeLog("chat_translate",
                                 "└─ ⏩ [跳过] 文本为纯符号/噪音，不触发翻译",
                                 0, true);
      break;
    }

    // 5. 记录消息属性
    DebugHelper::recordTreeLog(
        "chat_translate",
        QString("├─ 🛠 属性: PID=%1 | Flag=0x%2 | Scope=0x%3")
            .arg(pid)
            .arg(QString::number(flag, 16).toUpper(),
                 QString::number(extraScope, 16).toUpper()),
        1);

    // 6. 确定发送者名称，并写入 Launcher 聊天记录（不依赖是否开启翻译）
    QString senderName;
    if (direction == 1) {
      senderName = tr("我");
    } else {
      senderName = QString("Player(%1)").arg(pid);
      if (IpcManager::instance().m_pSharedData && pid < MAX_SLOT) {
        QString nameFromMem = QString::fromLocal8Bit(
            IpcManager::instance().m_pSharedData->pid_to_name[pid]);
        if (!nameFromMem.isEmpty())
          senderName = nameFromMem;
      }
    }
    if (!rawText.isEmpty()) {
      QMetaObject::invokeMethod(&ChatManager::instance(), "sendMessage",
                                Qt::QueuedConnection,
                                Q_ARG(QString, rawText),
                                Q_ARG(QString, senderName));
    }
    DebugHelper::recordTreeLog(
        "chat_translate", QString("├─ 👤 发送者识别: %1").arg(senderName), 1);

    // 7. 更新 UI 拦截列表
    QMetaObject::invokeMethod(
        this, "incomingMessageIntercepted", Qt::QueuedConnection,
        Q_ARG(quint32, pid), Q_ARG(QString, senderName),
        Q_ARG(QString, rawText), Q_ARG(quint32, direction));

    // 8. 翻译任务分发中心
    if (direction == 0) {
      // --- 模式 A: 接收模式 (单语种翻译) ---
      QString targetLang = SettingsManager::instance().translateLanguage();
      if (targetLang.isEmpty()) {
        DebugHelper::recordTreeLog("chat_translate",
                                   "└─ ❌ 中止: 目标语言未配置", 0, true);
        break;
      }

      DebugHelper::recordTreeLog(
          "chat_translate",
          QString("├─ 🎯 接收模式: 翻译至 [%1]").arg(targetLang), 1);

      QMetaObject::invokeMethod(
          &TranslateManager::instance(), "requestTranslationWithMetadata",
          Qt::QueuedConnection, Q_ARG(quint32, msgId), Q_ARG(quint32, pid),
          Q_ARG(quint32, flag), Q_ARG(quint32, extraScope),
          Q_ARG(quint32, direction), Q_ARG(QString, rawText),
          Q_ARG(QString, targetLang));
    } else {
      // --- 模式 B: 发送模式 (多语种广播) ---
      QStringList targetLangs =
          SettingsManager::instance().translateLanguages();
      if (targetLangs.isEmpty()) {
        DebugHelper::recordTreeLog("chat_translate",
                                   "└─ ❌ 中止: 待广播语种列表为空", 0, true);
        break;
      }

      DebugHelper::recordTreeLog(
          "chat_translate",
          QString("├─ 🎯 发送模式: 广播总数 %1").arg(targetLangs.size()), 1);

      for (const QString &lang : qAsConst(targetLangs)) {
        DebugHelper::recordTreeLog(
            "chat_translate", QString("│  ├─ 🚀 分派语种: [%1]").arg(lang), 1);

        QMetaObject::invokeMethod(
            &TranslateManager::instance(), "requestTranslationWithMetadata",
            Qt::QueuedConnection, Q_ARG(quint32, msgId), Q_ARG(quint32, pid),
            Q_ARG(quint32, flag), Q_ARG(quint32, extraScope),
            Q_ARG(quint32, direction), Q_ARG(QString, rawText),
            Q_ARG(QString, lang));
      }
    }

    // 9. 任务结束
    DebugHelper::recordTreeLog("chat_translate", "└─ ✅ 翻译流水线已成功启动",
                               0, true);
    break;
  }

  case MSG_TYPE_TRANSLATE_MAPPED: {
    if (messageSlot.size < sizeof(TranslatedResultPayload)) {
      DebugHelper::recordTreeLog("ipc_mapped",
                                 "❌ [IPC] 聊天翻译结果包长度不足", 0, true);
      break;
    }

    const auto *payload = reinterpret_cast<const TranslatedResultPayload *>(
        messageSlot.payload.data);
    quint32 direction = payload->direction;
    quint32 msgId = static_cast<quint32>(payload->msgId);

    if (direction == 0) {
      QString taggedMessage =
          QString::fromUtf8(payload->taggedMessage).trimmed();
      QString cleanMessage =
          QString::fromUtf8(payload->translatedMessage).trimmed();

      DebugHelper::recordTreeLog(
          "ipc_mapped",
          QString("┌─ ✅ [Mapped] 接收到 DLL 确认 | ID: %1").arg(msgId), 0);
      DebugHelper::recordTreeLog(
          "ipc_mapped",
          QString("├─ 来源: 接收 (Incoming) | 目标 PID: %1").arg(payload->pid),
          1);
      DebugHelper::recordTreeLog(
          "ipc_mapped", QString("├─ 译文: \"%1\"").arg(cleanMessage), 1);
      DebugHelper::recordTreeLog(
          "ipc_mapped", QString("├─ 标签: \"%1\"").arg(taggedMessage), 1);

      NetworkManager::instance().sendTranslatedMessage(
          payload->pid, payload->flag, payload->extraScope, taggedMessage);

      DebugHelper::recordTreeLog(
          "ipc_mapped", "└─ 🌐 译文(带标签)已同步推送至服务端", 0, true);
    } else {
      DebugHelper::recordTreeLog(
          "ipc_mapped",
          QString("ℹ [IPC Mapped] 忽略发送端自身的映射确认 | ID: %1")
              .arg(msgId),
          0, true);
    }
    break;
  }

  case MSG_TYPE_SYNC_SWITCH_TO_LAUNCHER: {
    if (messageSlot.size < sizeof(SwitchSyncPayload)) {
      DebugHelper::recordTreeLog("keys_sync", "❌ [IPC] 开关同步包长度不足", 0,
                                 true);
      break;
    }

    const auto *payload =
        reinterpret_cast<const SwitchSyncPayload *>(messageSlot.payload.data);

    bool enabled = payload->enabled;
    QString category = QString::fromLatin1(payload->category);
    QString key = QString::fromLatin1(payload->key);
    QString enableString = enabled ? "开启" : "关闭";

    DebugHelper::recordTreeLog("keys_sync",
                               "┌─ 🔘 [IPC Buffer] 开关状态变更同步", 0);
    DebugHelper::recordTreeLog("keys_sync",
                               QString("└─ 路径: %1 -> %2 | 结果: %3")
                                   .arg(category, key, enableString),
                               0, true);

    QMetaObject::invokeMethod(
        &SettingsManager::instance(),
        [category, key, enabled]() {
          SettingsManager::instance().notifyEnabledChanged(category, key, enabled);
        },
        Qt::QueuedConnection);
    break;
  }
  case MSG_TYPE_SYNC_MAP_LOAD_PROGRESS: {
    if (messageSlot.size >= sizeof(ProgressSyncPayload) ||
        messageSlot.size >= 68) {
      const auto *payload = reinterpret_cast<const ProgressSyncPayload *>(
          messageSlot.payload.data);
      int progress = static_cast<int>(payload->progress);
      quint16 stateCode = static_cast<quint16>(payload->stateCode);
      bool isError = payload->isError;

      QString pUserName = QString::fromUtf8(payload->userName,
                                            strnlen(payload->userName,
                                                    sizeof(payload->userName)))
                              .trimmed();
      QString pRoomName = QString::fromUtf8(payload->roomName,
                                            strnlen(payload->roomName,
                                                    sizeof(payload->roomName)))
                              .trimmed();

      sendMapLoadProgress(progress, stateCode, isError, pUserName, pRoomName);
    } else {
      DebugHelper::recordTreeLog(
          "ipc_message",
          QString("❌ [IPC] 地图进度包长度不足: %1 字节 (期望至少 68 字节)")
              .arg(messageSlot.size),
          0, true);
    }
    break;
  }
  case MSG_TYPE_SYNC_KEY_TO_LAUNCHER: {
    if (messageSlot.size < sizeof(KeySyncPayload)) {
      DebugHelper::recordTreeLog("keys_sync", "❌ [IPC] 改键同步包长度不足", 0,
                                 true);
      break;
    }

    const auto *payload =
        reinterpret_cast<const KeySyncPayload *>(messageSlot.payload.data);

    QString category = QString::fromLatin1(payload->category);
    int index = payload->index;
    quint32 code = payload->war3KeyCode;

    QString keyName = KeyboardHelper::instance().vkCodeToKeyText(code);
    if (keyName.isEmpty())
      keyName = "空";

    DebugHelper::recordTreeLog("keys_sync", "┌─ ⌨ [IPC Buffer] 快捷键变更同步",
                               0);
    DebugHelper::recordTreeLog(
        "keys_sync",
        QString("└─ 分类: %1 | 索引: %2 | 新按键: %3 (0x%4)")
            .arg(category)
            .arg(index)
            .arg(keyName)
            .arg(code, 0, 16),
        0, true);

    SettingsManager::instance().notifyKeyChanged(category, index, code);
    break;
  }

  case MSG_TYPE_SYNC_CAMERA_DISTANCE: {
    if (messageSlot.size < sizeof(float)) {
      DebugHelper::recordTreeLog("display_sync", "❌ [IPC] 视距数据包长度不足",
                                 0, true);
      break;
    }

    float incomingDist =
        *reinterpret_cast<const float *>(messageSlot.payload.data);

    DebugHelper::recordTreeLog(
        "display_sync",
        QString("📸 [IPC Buffer] 视距同步信号来自游戏 | 数值: %1")
            .arg(incomingDist),
        0, true);

    // 游戏→Launcher 单向同步，禁止再 setCameraDistance 回推（会与游戏内滑条形成 IPC 风暴并踩 hook 堆）
    QMetaObject::invokeMethod(&SettingsManager::instance(), "applyCameraDistanceFromGame",
                              Qt::QueuedConnection, Q_ARG(float, incomingDist));
    break;
  }

  case MSG_TYPE_SYNC_KEY_SCHEME_TO_LAUNCHER: {
    if (messageSlot.size < sizeof(int32_t)) {
      DebugHelper::recordTreeLog("keys_sync",
                                 QStringLiteral("❌ [IPC] 改键方案同步包长度不足"),
                                 0, true);
      break;
    }

    int32_t schemeIndex =
        *reinterpret_cast<const int32_t *>(messageSlot.payload.data);

    DebugHelper::recordTreeLog(
        "keys_sync",
        QStringLiteral("🔀 [IPC Buffer] 改键方案同步自游戏 | 索引: %1")
            .arg(schemeIndex),
        0, true);

    QMetaObject::invokeMethod(&SettingsManager::instance(), "applyKeySchemeFromGame",
                              Qt::QueuedConnection, Q_ARG(int, static_cast<int>(schemeIndex)));
    break;
  }

  case MSG_TYPE_SYNC_RENDER_INFO: {
    if (messageSlot.size < sizeof(RenderInfoPayload)) {
      DebugHelper::recordTreeLog("display_sync",
                                 "❌ [IPC] 渲染信息数据包长度不足", 0, true);
      break;
    }
    RenderInfoPayload p{};
    memcpy(&p, messageSlot.payload.data, sizeof(p));

    QVariantMap info;
    info["apiCode"] = static_cast<int>(p.apiCode);
    info["apiName"] = p.apiCode == 1   ? QStringLiteral("DirectX (Direct3D)")
                      : p.apiCode == 0 ? QStringLiteral("OpenGL")
                                       : QStringLiteral("未知");
    info["hwTnl"] = p.hwTnl == 1;
    info["adapterIndex"] = p.adapterIndex;
    {
      QStringList monitors, descList;
      int primaryIdx = 0;
      int attachedIdx = 0;
      for (DWORD i = 0;; ++i) {
        DISPLAY_DEVICEW dd{};
        dd.cb = sizeof(dd);
        if (!EnumDisplayDevicesW(nullptr, i, &dd, 0))
          break;
        if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP))
          continue;

        DISPLAY_DEVICEW mon{};
        mon.cb = sizeof(mon);
        QString monName = EnumDisplayDevicesW(dd.DeviceName, 0, &mon, 0)
                              ? QString::fromWCharArray(mon.DeviceString)
                              : QStringLiteral("未知显示器");
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        QString res = QStringLiteral("未知分辨率");
        if (EnumDisplaySettingsW(dd.DeviceName, ENUM_CURRENT_SETTINGS, &dm)) {
          res = QStringLiteral("%1x%2 @%3Hz")
                    .arg(dm.dmPelsWidth)
                    .arg(dm.dmPelsHeight)
                    .arg(dm.dmDisplayFrequency);
        }
        // 枚举所有显示模式，取最大分辨率作为显示器主要描述
        DWORD maxW = 0, maxH = 0;
        for (DWORD m = 0;; ++m) {
          DEVMODEW mode{};
          mode.dmSize = sizeof(mode);
          if (!EnumDisplaySettingsW(dd.DeviceName, m, &mode))
            break;
          if (mode.dmPelsWidth * mode.dmPelsHeight > maxW * maxH) {
            maxW = mode.dmPelsWidth;
            maxH = mode.dmPelsHeight;
          }
        }
        const QString desc = QStringLiteral("%1 (最大分辨率: %2x%3)")
                                 .arg(monName)
                                 .arg(maxW)
                                 .arg(maxH);
        QString line =
            QStringLiteral("[%1] %2 | %3 | %4")
                .arg(attachedIdx)
                .arg(QString::fromWCharArray(dd.DeviceName), desc, res);
        monitors << line;
        descList << desc;
        if (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)
          primaryIdx = attachedIdx;
        ++attachedIdx;
      }
      // 游戏传入的索引超出范围时（如只有一个显示器却传入 1），回退到主显示器
      const int pick = (p.adapterIndex >= 0 && p.adapterIndex < descList.size())
                           ? p.adapterIndex
                           : primaryIdx;
      if (pick >= 0 && pick < descList.size())
        info["adapterName"] = descList.at(pick);
      info["monitors"] = monitors;
      DebugHelper::recordTreeLog(
          "display_sync",
          QString("🖥 [IPC] 显示器列表 (%1 个), 游戏适配器索引 %2:\n%3")
              .arg(monitors.size())
              .arg(p.adapterIndex)
              .arg(monitors.join("\n")),
          0, true);
    }
    info["windowProc"] = QStringLiteral("0x%1")
                             .arg(p.windowProc, 8, 16, QLatin1Char('0'))
                             .toUpper();
    info["profileIndex"] = p.profileIndex;
    info["cmdOpenGL"] = (p.cmdFlags & RENDER_CMD_OPENGL) != 0;
    info["cmdD3D"] = (p.cmdFlags & RENDER_CMD_D3D) != 0;
    info["cmdSwTnl"] = (p.cmdFlags & RENDER_CMD_SWTNL) != 0;
    info["windowed"] = (p.cmdFlags & RENDER_CMD_WINDOW) != 0;
    info["nativeFull"] = (p.cmdFlags & RENDER_CMD_NATIVE_FULL) != 0;
    info["width"] = p.cmdWidth;
    info["height"] = p.cmdHeight;
    info["pid"] = static_cast<uint>(p.processId);

    DebugHelper::recordTreeLog(
        "display_sync",
        QString("🎮 [IPC] 渲染信息 | API: %1 | T&L: %2 | PID: %3")
            .arg(info["apiName"].toString())
            .arg(p.hwTnl)
            .arg(p.processId),
        0, true);

    QMetaObject::invokeMethod(&SettingsManager::instance(), "setRenderInfo",
                              Qt::QueuedConnection, Q_ARG(QVariantMap, info));
    break;
  }

  case MSG_TYPE_SYNC_PACKET_TO_LAUNCHER: {
    if (messageSlot.size >= 4) {
      const char *data = messageSlot.payload.data;
      unsigned char header = static_cast<unsigned char>(data[0]);

      if (header == 0xF7 || header == 0xFF) {
        quint16 totalLen = static_cast<unsigned char>(data[2]) |
                           (static_cast<unsigned char>(data[3]) << 8);
        int safeLen = qMin(static_cast<int>(totalLen),
                           static_cast<int>(messageSlot.size));

        if (safeLen >= 4) {
          QByteArray rawPacket(data, safeLen);
          unsigned char packetId = static_cast<unsigned char>(data[1]);
          QByteArray payload = rawPacket.mid(4);

          if (header == 0xF7) {
            W3GSPacketID w3gsId = static_cast<W3GSPacketID>(packetId);
            QMetaObject::invokeMethod(
                &RoomManager::instance(), "processForwardedW3GSPacket",
                Qt::QueuedConnection, Q_ARG(W3GSPacketID, w3gsId),
                Q_ARG(QByteArray, payload));
          } else if (header == 0xFF) {
            BNCSPacketID bncsId = static_cast<BNCSPacketID>(packetId);
            QMetaObject::invokeMethod(
                &ClientManager::instance(), "processForwardedBNCSPacket",
                Qt::QueuedConnection, Q_ARG(BNCSPacketID, bncsId),
                Q_ARG(QByteArray, payload));
          }

          DebugHelper::recordTreeLog(
              "network_sync",
              QString("📦 [IPC Buffer] 物理链路数据包转发 | 协议: %1 | ID: "
                      "0x%2 | 长度: %3 字节")
                  .arg(header == 0xF7 ? "W3GS" : "BNCS",
                       QString::number(packetId, 16).toUpper())
                  .arg(safeLen),
              0, true);
        }
      }
    }
    break;
  }

  case MSG_TYPE_GAME_CLOSED:
  case MSG_TYPE_SOCKET_CLOSED: {
    SceneState closedScene = SceneState::MainMenu;
    if (messageSlot.type == MSG_TYPE_SOCKET_CLOSED &&
        messageSlot.size >= sizeof(SocketClosedPayload)) {
      SocketClosedPayload payload{};
      memcpy(&payload, messageSlot.payload.data, sizeof(payload));
      closedScene = payload.sceneState;
      DebugHelper::recordTreeLog("launch_progress",
                                 QString("🔌 [SocketClosed IPC] Socket: %1 | "
                                         "PID: %2 | 场景: %3，清理房间状态")
                                     .arg(static_cast<quintptr>(payload.socket))
                                     .arg(payload.processId)
                                     .arg(static_cast<int>(payload.sceneState)),
                                 0, true);
      // 对局中/局后关掉游戏主 Socket：触发局末自动保存（LastReplay 可能稍后才写出，内部有重试）
      if (payload.sceneState >= SceneState::GameLoaded) {
        QMetaObject::invokeMethod(
            &ReplayManager::instance(),
            [closedScene]() {
              ReplayManager::instance().requestAutoSaveAfterMatch(
                  QStringLiteral("CloseSocket/scene=%1")
                      .arg(static_cast<int>(closedScene)));
            },
            Qt::QueuedConnection);
      }
    } else if (messageSlot.type == MSG_TYPE_SOCKET_CLOSED) {
      DebugHelper::recordTreeLog(
          "launch_progress",
          "🔌 [SocketClosed IPC] 收到无效载荷，仍执行房间兜底清理", 0, true);
    }

    if (messageSlot.type == MSG_TYPE_GAME_CLOSED) {
      QMetaObject::invokeMethod(&SettingsManager::instance(), "clearRenderInfo",
                                Qt::QueuedConnection);
      // 窗口关闭兜底再请求一次（与 CloseSocket / 进程退出去重）
      QMetaObject::invokeMethod(
          &ReplayManager::instance(),
          []() {
            ReplayManager::instance().requestAutoSaveAfterMatch(
                QStringLiteral("GameClosed"));
          },
          Qt::QueuedConnection);
    }
    cleanupAfterGameExitOnce(
        messageSlot.type == MSG_TYPE_GAME_CLOSED
            ? QStringLiteral("Game Window Closed IPC")
            : QStringLiteral("Game Main Socket Closed IPC"));
    break;
  }

  default:
    DebugHelper::recordTreeLog(
        "ipc_message",
        QString("⚠ [IPC Buffer] 收到未处理或未知的指令类型: 0x%1 (%2)")
            .arg(static_cast<int>(messageSlot.type), 2, 16, QLatin1Char('0'))
            .toUpper()
            .arg(static_cast<int>(messageSlot.type)),
        0, true);
    break;
  }
}

void NetworkManager::onIpcMessageReceived() {
  PERF_FUNCTION();
  auto *sharedData = IpcManager::instance().m_pSharedData;
  if (!sharedData) {
    // IpcManager 属于 ipcThread：initIpcManager 会 new QWinEventNotifier(this)，
    // 不能在 networkThread 上直接调。排队到它自己的线程初始化，本次消息跳过。
    QMetaObject::invokeMethod(&IpcManager::instance(), "initIpcManager",
                              Qt::QueuedConnection);
    return;
  }

  const auto pendingIpcCount = [](LONG readIndex, LONG writeIndex) -> quint64 {
    const LONG capacity = MAX_IPC_PACKET_SIZE;
    return static_cast<quint64>((writeIndex - readIndex + capacity) % capacity);
  };
  const quint64 initialQueueDepth =
      pendingIpcCount(sharedData->fast_read_index_d2l,
                      sharedData->fast_write_index_d2l) +
      pendingIpcCount(sharedData->slow_read_index_d2l,
                      sharedData->slow_write_index_d2l) +
      pendingIpcCount(sharedData->string_read_index_d2l,
                      sharedData->string_write_index_d2l);
  PERF_PARAMETER("initialQueueDepth", QString::number(initialQueueDepth));

  int fastCount = 0;
  int slowCount = 0;
  int stringCount = 0;
  IpcMessageType lastType = MSG_TYPE_EMPTY;

  QString userName, clientId;
  getUserNameAndClientId(userName, clientId);

  // 1. 处理 Direct 紧急指令
  handleIpcDirectMessage(sharedData, userName, clientId);

  // 2. 处理快速通道 (FAST)
  while (sharedData->fast_read_index_d2l != sharedData->fast_write_index_d2l) {
    LONG currentIdx = sharedData->fast_read_index_d2l;
    const MessageSlot &messageSlot = sharedData->fast_buffer_d2l[currentIdx];

    lastType = messageSlot.type;
    dispatchIpcBufferMessage(messageSlot, userName, clientId);

    InterlockedExchange(&sharedData->fast_read_index_d2l,
                        (currentIdx + 1) % MAX_IPC_PACKET_SIZE);
    fastCount++;
  }

  // 3. 处理慢速通道 (SLOW)
  while (sharedData->slow_read_index_d2l != sharedData->slow_write_index_d2l) {
    LONG currentIdx = sharedData->slow_read_index_d2l;
    const MessageSlot &messageSlot = sharedData->slow_buffer_d2l[currentIdx];

    lastType = messageSlot.type;
    dispatchIpcBufferMessage(messageSlot, userName, clientId);

    InterlockedExchange(&sharedData->slow_read_index_d2l,
                        (currentIdx + 1) % MAX_IPC_PACKET_SIZE);
    slowCount++;
  }

  // 4. 处理字符串专属通道 (STRING)
  while (sharedData->string_read_index_d2l !=
         sharedData->string_write_index_d2l) {
    LONG currentIdx = sharedData->string_read_index_d2l;
    const MessageSlot &messageSlot = sharedData->string_buffer_d2l[currentIdx];

    lastType = messageSlot.type;
    dispatchIpcBufferMessage(messageSlot, userName, clientId);

    InterlockedExchange(&sharedData->string_read_index_d2l,
                        (currentIdx + 1) % MAX_IPC_PACKET_SIZE);
    stringCount++;
  }

  // --- 5. 记录批次总结日志 ---
  if (fastCount > 0 || slowCount > 0 || stringCount > 0) {
    DebugHelper::recordTreeLog("ipc_event",
                               QString("🏁 批次处理完成 | 数量: Fast(%1) "
                                       "Slow(%2) String(%3) | 最后类型: %4")
                                   .arg(fastCount)
                                   .arg(slowCount)
                                   .arg(stringCount)
                                   .arg(ipcMessageTypeToString(lastType)),
                               0, true);
  }

  const quint64 remainingQueueDepth =
      pendingIpcCount(sharedData->fast_read_index_d2l,
                      sharedData->fast_write_index_d2l) +
      pendingIpcCount(sharedData->slow_read_index_d2l,
                      sharedData->slow_write_index_d2l) +
      pendingIpcCount(sharedData->string_read_index_d2l,
                      sharedData->string_write_index_d2l);
  PERF_IPC_QUEUE_STATE(initialQueueDepth, remainingQueueDepth);
  PERF_PARAMETER("fastProcessed", QString::number(fastCount));
  PERF_PARAMETER("slowProcessed", QString::number(slowCount));
  PERF_PARAMETER("stringProcessed", QString::number(stringCount));
  PERF_PARAMETER("remainingQueueDepth", QString::number(remainingQueueDepth));

  // --- 6. 自动补发信号逻辑 ---
  if (sharedData->fast_read_index_d2l != sharedData->fast_write_index_d2l ||
      sharedData->slow_read_index_d2l != sharedData->slow_write_index_d2l ||
      sharedData->string_read_index_d2l != sharedData->string_write_index_d2l) {
    DebugHelper::recordTreeLog("ipc_event",
                               "🔄 检测到新积压，已申请下一次迭代处理", 1);
    QMetaObject::invokeMethod(this, "onIpcMessageReceived",
                              Qt::QueuedConnection);
  }
}

// ==================== 文件上传 ====================

void NetworkManager::uploadDebugScripts(const QString &crcHex) {
  QString baseDir =
      QCoreApplication::applicationDirPath() + "/war3files/crc/" + crcHex;
  QDir dir(baseDir);
  if (!dir.exists())
    return;

  QString serverIp = m_serverAddress.toString();
  quint16 serverPort = m_serverPort;

  QtConcurrent::run([=]() {
    QStringList files = {"common.j", "blizzard.j", "war3map.j"};
    for (const QString &fname : files) {
      QString filePath = dir.filePath(fname);
      if (QFile::exists(filePath)) {
        FileHelper::instance().uploadFile(filePath, serverIp, serverPort,
                                          crcHex, 30000);
      }
    }
  });
}

// ==================== NAT 检测 ====================

bool NetworkManager::isSTUNResponse(const QByteArray &data) const {
  // 1. 基础长度检查
  if (data.size() < 20)
    return false;

  const QString logFile = "nat_stun";

  // 2. 解析头部
  quint16 messageType =
      (static_cast<quint8>(data[0]) << 8) | static_cast<quint8>(data[1]);
  quint32 magicCookie = (static_cast<quint8>(data[4]) << 24) |
                        (static_cast<quint8>(data[5]) << 16) |
                        (static_cast<quint8>(data[6]) << 8) |
                        static_cast<quint8>(data[7]);

  bool hasMagicCookie = (magicCookie == 0x2112A442);
  QString typeHex =
      QString("0x%1").arg(messageType, 4, 16, QChar('0')).toUpper();

  // 3. Cookie 校验失败处理
  if (!hasMagicCookie) {
    // 仅当首字节看起来像 STUN 时记录警告，避免随机 UDP 噪音干扰
    if (data[0] == 0 || data[0] == 1) {
      QString cookieHex =
          QString("0x%1").arg(magicCookie, 8, 16, QChar('0')).toUpper();
      DebugHelper::recordTreeLog(logFile, "┌─ ⚠ [STUN 协议校验失败]", 0);
      DebugHelper::recordTreeLog(logFile,
                                 QString("├─ 🏷 MsgType: %1").arg(typeHex), 1);
      DebugHelper::recordTreeLog(
          logFile, QString("├─ ❌ 收到 Cookie: %1").arg(cookieHex), 1);
      DebugHelper::recordTreeLog(logFile, "└─ 💡 标准预期值: 0x2112A442", 0,
                                 true);
    }
    return false;
  }

  // 4. 判断响应类型
  bool isStunTurnResponse = (messageType >= 0x0100 && messageType <= 0x0117);
  QString resultStr = isStunTurnResponse ? "有效 STUN 响应" : "类型未知/不支持";
  QString icon = isStunTurnResponse ? "✅" : "❓";

  // 5. 树状日志闭环
  DebugHelper::recordTreeLog(logFile, "┌─ 🔍 [STUN 协议检查]", 0);
  DebugHelper::recordTreeLog(logFile, "├─ 🎫 Cookie : ✅ 有效", 1);
  DebugHelper::recordTreeLog(logFile, QString("├─ 🏷 MsgType: %1").arg(typeHex),
                             1);
  DebugHelper::recordTreeLog(
      logFile, QString("└─ %1 判定结果: %2").arg(icon, resultStr), 0, true);

  return isStunTurnResponse;
}

bool NetworkManager::isTURNResponse(const QByteArray &data) const {
  if (data.size() < 20)
    return false;

  quint16 messageType =
      (static_cast<quint8>(data[0]) << 8) | static_cast<quint8>(data[1]);
  quint32 magicCookie = (static_cast<quint8>(data[4]) << 24) |
                        (static_cast<quint8>(data[5]) << 16) |
                        (static_cast<quint8>(data[6]) << 8) |
                        static_cast<quint8>(data[7]);

  bool hasMagicCookie = (magicCookie == 0x2112A442);
  // TURN 响应范围 (0x0103 ~ 0x0117)
  bool isTurnResponse = (messageType >= 0x0103 && messageType <= 0x0117);

  // 仅在 Cookie 有效时记录日志
  if (hasMagicCookie) {
    const QString logFile = "turn_relay";
    QString typeHex =
        QString("0x%1").arg(messageType, 4, 16, QChar('0')).toUpper();

    DebugHelper::recordTreeLog(logFile, "┌─ 🔍 [TURN 协议检查]", 0);
    DebugHelper::recordTreeLog(logFile, "├─ 🎫 Cookie : ✅ 有效", 1);
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ 🏷 MsgType: %1").arg(typeHex), 1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ 🚥 判定结果: %1")
            .arg(isTurnResponse ? "是 TURN 流量 (YES)" : "非 TURN 流量 (NO)"),
        0, true);
  }

  return isTurnResponse && hasMagicCookie;
}

bool NetworkManager::createTurnAllocation() {
  // 线程安全重定向（带返回值）
  if (thread() != QThread::currentThread()) {
    bool res = false;
    QMetaObject::invokeMethod(this, "createTurnAllocation",
                              Qt::BlockingQueuedConnection,
                              Q_RETURN_ARG(bool, res));
    return res;
  }

  const QString logFile = "turn_relay";

  if (!ensurePublicSocketCreated()) {
    DebugHelper::recordTreeLog(
        logFile, "❌ 创建 Socket 失败，无法发送 TURN 分配请求", 0, true);
    return false;
  }

  QByteArray request;
  QDataStream stream(&request, QIODevice::WriteOnly);
  stream.setByteOrder(QDataStream::BigEndian);

  // 1. STUN/TURN 头部
  stream << quint16(TURN_ALLOCATE_REQUEST);
  stream << quint16(0);          // 长度占位符
  stream << quint32(0x2112A442); // Magic Cookie
  m_transactionId = generateTransactionId();
  stream.writeRawData(m_transactionId.constData(), 12);

  // USERNAME 属性
  QByteArray usernameBytes = m_turnUsername.toUtf8();
  stream << quint16(STUN_ATTR_USERNAME);
  stream << quint16(usernameBytes.size());
  stream.writeRawData(usernameBytes.constData(), usernameBytes.size());
  if (usernameBytes.size() % 4 != 0) {
    stream.writeRawData(
        QByteArray(4 - (usernameBytes.size() % 4), '\0').constData(),
        4 - (usernameBytes.size() % 4));
  }

  // REALM 属性
  QByteArray realmBytes = m_turnRealm.toUtf8();
  stream << quint16(STUN_ATTR_REALM);
  stream << quint16(realmBytes.size());
  stream.writeRawData(realmBytes.constData(), realmBytes.size());
  if (realmBytes.size() % 4 != 0) {
    stream.writeRawData(
        QByteArray(4 - (realmBytes.size() % 4), '\0').constData(),
        4 - (realmBytes.size() % 4));
  }

  // NONCE 属性
  if (!m_turnNonce.isEmpty()) {
    stream << quint16(STUN_ATTR_NONCE);
    stream << quint16(m_turnNonce.size());
    stream.writeRawData(m_turnNonce.constData(), m_turnNonce.size());
    if (m_turnNonce.size() % 4 != 0) {
      stream.writeRawData(
          QByteArray(4 - (m_turnNonce.size() % 4), '\0').constData(),
          4 - (m_turnNonce.size() % 4));
    }
  }

  // REQUESTED-TRANSPORT 属性
  stream << quint16(TURN_ATTR_REQUESTED_TRANSPORT);
  stream << quint16(4);
  stream << quint32(17); // UDP

  // MESSAGE-INTEGRITY 计算
  QByteArray requestForHmac = request;
  quint16 lengthWithIntegrity = (request.size() - 20) + 24;
  memcpy(requestForHmac.data() + 2, &lengthWithIntegrity, 2);

  QByteArray key = QCryptographicHash::hash(
      (m_turnUsername + ":" + m_turnRealm + ":" + m_turnPassword).toUtf8(),
      QCryptographicHash::Md5);
  QByteArray hmac = hmacSha1(key, requestForHmac);

  stream << quint16(STUN_ATTR_MESSAGE_INTEGRITY);
  stream << quint16(20);
  stream.writeRawData(hmac.constData(), 20);

  // 回填头部总长度
  stream.device()->seek(2);
  stream << quint16(request.size() - 20);

  // 发送请求
  DebugHelper::recordTreeLog(logFile,
                             QString("┌─ 📤 [TURN 分配] 发送认证请求至: %1:%2")
                                 .arg(m_relayAddress.toString())
                                 .arg(m_relayPort),
                             0);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 📊 请求体大小: %1 字节").arg(request.size()), 1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🔑 事务 ID: %1")
          .arg(QString(m_transactionId.toHex().toUpper())),
      1);

  quint64 bytesSent = sendUdpRaw(request, m_serverAddress, m_serverPort);

  if (bytesSent > 0) {
    DebugHelper::recordTreeLog(
        logFile,
        "└─ ✅ ALLOCATE_REQUEST 已发出，启动 10s 超时定时器等待响应...", 0,
        true);
    if (m_turnRefreshTimer) {
      m_turnRefreshTimer->start(10000);
    }
    return true;
  } else {
    QString err =
        m_publicSocket ? m_publicSocket->errorString() : "Socket 无效";
    DebugHelper::recordTreeLog(
        logFile, QString("└─ ❌ 发送 ALLOCATE_REQUEST 失败: %1").arg(err), 0,
        true);
    return false;
  }
}

QByteArray NetworkManager::generateTransactionId() {
  QByteArray id(12, 0);
  QRandomGenerator *gen = QRandomGenerator::global();

  for (int i = 0; i < 12; i += 4) {
    quint32 randomValue = gen->generate();
    id[i] = static_cast<char>((randomValue >> 24) & 0xFF);
    id[i + 1] = static_cast<char>((randomValue >> 16) & 0xFF);
    id[i + 2] = static_cast<char>((randomValue >> 8) & 0xFF);
    id[i + 3] = static_cast<char>(randomValue & 0xFF);
  }

  return id;
}

void NetworkManager::parseRelayedAddress(const QByteArray &response) {
  const QString logFile = "turn_relay";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 🔍 尝试从响应属性中解析中继端点 (XOR-RELAYED-ADDRESS)", 0);

  int pos = 20;
  while (pos + 4 <= response.size()) {
    quint16 attrType = (static_cast<quint8>(response[pos]) << 8) |
                       static_cast<quint8>(response[pos + 1]);
    quint16 attrLength = (static_cast<quint8>(response[pos + 2]) << 8) |
                         static_cast<quint8>(response[pos + 3]);

    if (pos + 4 + attrLength > response.size())
      break;

    if (attrType == 0x0016) { // XOR-RELAYED-ADDRESS
      if (attrLength >= 8) {
        quint16 xoredPort = (static_cast<quint8>(response[pos + 6]) << 8) |
                            static_cast<quint8>(response[pos + 7]);
        m_relayedPort = xoredPort ^ (0x2112A442 >> 16);

        quint32 xoredIP = (static_cast<quint8>(response[pos + 8]) << 24) |
                          (static_cast<quint8>(response[pos + 9]) << 16) |
                          (static_cast<quint8>(response[pos + 10]) << 8) |
                          static_cast<quint8>(response[pos + 11]);
        m_relayedAddress = QHostAddress(xoredIP ^ 0x2112A442);

        DebugHelper::recordTreeLog(logFile,
                                   QString("└─ ✅ 解析中继端点成功: %1:%2")
                                       .arg(m_relayedAddress.toString())
                                       .arg(m_relayedPort),
                                   0, true);
        emit turnAllocationCreated(m_relayedAddress, m_relayedPort);
        return;
      }
    }

    pos += 4 + attrLength;
    if (attrLength % 4 != 0) {
      pos += 4 - (attrLength % 4);
    }
  }

  DebugHelper::recordTreeLog(logFile, "└─ ❌ 无法从响应中检索到有效的中继地址",
                             0, true);
}

QByteArray NetworkManager::hmacSha1(const QByteArray &key,
                                    const QByteArray &message) {
  int blockSize = 64;
  QByteArray normalizedKey = key;

  if (normalizedKey.length() > blockSize) {
    normalizedKey =
        QCryptographicHash::hash(normalizedKey, QCryptographicHash::Sha1);
  }
  normalizedKey.append(QByteArray(blockSize - normalizedKey.length(), 0));

  QByteArray innerPadding(blockSize, static_cast<char>(0x36));
  QByteArray outerPadding(blockSize, static_cast<char>(0x5C));

  for (int i = 0; i < blockSize; ++i) {
    innerPadding[i] =
        static_cast<char>(static_cast<unsigned char>(innerPadding[i]) ^
                          static_cast<unsigned char>(normalizedKey[i]));
    outerPadding[i] =
        static_cast<char>(static_cast<unsigned char>(outerPadding[i]) ^
                          static_cast<unsigned char>(normalizedKey[i]));
  }

  QByteArray innerHash = QCryptographicHash::hash(innerPadding + message,
                                                  QCryptographicHash::Sha1);
  return QCryptographicHash::hash(outerPadding + innerHash,
                                  QCryptographicHash::Sha1);
}

void NetworkManager::handleTURNResponse(const QByteArray &response,
                                        const QHostAddress &sender,
                                        quint16 senderPort) {
  const QString logFile = "turn_relay";

  if (response.size() < 20) {
    DebugHelper::recordTreeLog(
        logFile, "❌ [TURN 响应错误] 报文长度过小 (< 20 字节)，已丢弃", 0,
        true);
    return;
  }

  quint16 messageType = (static_cast<quint8>(response[0]) << 8) |
                        static_cast<quint8>(response[1]);
  QByteArray transactionId = response.mid(8, 12);
  QString typeHex =
      QString("0x%1").arg(messageType, 4, 16, QLatin1Char('0')).toUpper();

  DebugHelper::recordTreeLog(
      logFile,
      QString("┌─ 🔄 [TURN 响应分流] 来源: %1:%2 | 类型: %3 | TID: %4")
          .arg(sender.toString())
          .arg(senderPort)
          .arg(typeHex, QString(transactionId.toHex().toUpper())),
      0);

  // 检查是否是分配错误响应 (0x0111)
  if (messageType == 0x0111) {
    DebugHelper::recordTreeLog(logFile,
                               "└─ ❌ 检测到 TURN 分配错误响应 (0x0111)，转交 "
                               "handleAllocateErrorResponse 处理",
                               0, true);
    handleAllocateErrorResponse(response, transactionId);
    return;
  }

  switch (messageType) {
  case 0x0103:
    DebugHelper::recordTreeLog(logFile, "└─ 🚀 匹配 Allocate 成功响应 (0x0103)",
                               0, true);
    handleAllocateResponse(response, transactionId);
    break;
  case 0x0104:
    DebugHelper::recordTreeLog(logFile, "└─ 🚀 匹配 Refresh 刷新响应 (0x0104)",
                               0, true);
    handleRefreshResponse(response, transactionId);
    break;
  case 0x0108:
    DebugHelper::recordTreeLog(
        logFile, "└─ 🚀 匹配 Create Permission 权限响应 (0x0108)", 0, true);
    handleCreatePermissionResponse(response, transactionId);
    break;
  case 0x0109:
    DebugHelper::recordTreeLog(
        logFile, "└─ 🚀 匹配 Channel Bind 通道绑定响应 (0x0109)", 0, true);
    handleChannelBindResponse(response, transactionId);
    break;
  case 0x0117:
    DebugHelper::recordTreeLog(
        logFile, "└─ 🚀 匹配 Data Indication 数据指示 (0x0117)", 0, true);
    handleDataIndication(response);
    break;
  default:
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ❓ 未知 TURN 响应类型 (%1)，尝试提取中继地址").arg(typeHex),
        0, true);
    parseRelayedAddress(response);
    break;
  }
}

void NetworkManager::handleAllocateErrorResponse(
    const QByteArray &response, const QByteArray &transactionId) {
  const QString logFile = "turn_relay";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 💥 开始处理 TURN 分配错误响应 (Allocate Error)", 0);

  if (transactionId != m_transactionId) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ❌ 事务 ID 不匹配 (预期: %1, 收到: %2)，忽略错误响应")
            .arg(QString(m_transactionId.toHex().toUpper()),
                 QString(transactionId.toHex().toUpper())),
        0, true);
    return;
  }

  quint16 errorCode = 0;
  QString errorReasonText;
  bool needsReAuthentication = false;

  int pos = 20;
  while (pos + 4 <= response.size()) {
    quint16 attrType = (static_cast<quint8>(response[pos]) << 8) |
                       static_cast<quint8>(response[pos + 1]);
    quint16 attrLength = (static_cast<quint8>(response[pos + 2]) << 8) |
                         static_cast<quint8>(response[pos + 3]);

    if (pos + 4 + attrLength > response.size())
      break;

    QByteArray attrValue = response.mid(pos + 4, attrLength);

    if (attrType == STUN_ATTR_ERROR_CODE && attrLength >= 4) {
      quint16 errorClass = (static_cast<quint8>(attrValue[2]) & 0x07);
      quint16 errorNumber = static_cast<quint8>(attrValue[3]);
      errorCode = errorClass * 100 + errorNumber;
      if (attrLength > 4) {
        errorReasonText = QString::fromUtf8(attrValue.mid(4));
      }
      if (errorCode == 401) {
        needsReAuthentication = true;
      }
    } else if (attrType == STUN_ATTR_REALM) {
      m_turnRealm = QString::fromUtf8(attrValue);
      DebugHelper::recordTreeLog(
          logFile, QString("├─ ℹ 提取到 REALM: %1").arg(m_turnRealm), 1);
    } else if (attrType == STUN_ATTR_NONCE) {
      m_turnNonce = attrValue;
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ ℹ 提取到 NONCE: %1").arg(QString(m_turnNonce.toHex())),
          1);
    }

    pos += 4 + attrLength;
    if (attrLength % 4 != 0) {
      pos += 4 - (attrLength % 4);
    }
  }

  if (needsReAuthentication) {
    DebugHelper::recordTreeLog(logFile,
                               "└─ 🔄 收到 401 Unauthorized，获取到新 REALM 与 "
                               "NONCE，重新发起认证分配...",
                               0, true);
    createTurnAllocation();
    return;
  }

  QString errorMessage;
  switch (errorCode) {
  case 400:
    errorMessage = "错误请求";
    break;
  case 401:
    errorMessage = "未授权";
    break;
  case 403:
    errorMessage = "禁止访问";
    break;
  case 437:
    errorMessage = "分配配额超出";
    break;
  case 486:
    errorMessage = "分配已存在";
    break;
  default:
    errorMessage = QString("未知错误代码: %1").arg(errorCode);
    break;
  }

  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ ❌ 错误代码: %1 (%2)").arg(errorCode).arg(errorMessage), 1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("└─ 🛑 失败详细描述: %1")
          .arg(errorReasonText.isEmpty() ? "(无)" : errorReasonText),
      0, true);

  emit turnAllocationFailed(
      QString("TURN分配失败: %1 - %2").arg(errorMessage, errorReasonText));
}

void NetworkManager::handleAllocateResponse(const QByteArray &response,
                                            const QByteArray &transactionId) {
  const QString logFile = "turn_relay";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 🔄 [TURN] 开始处理分配成功响应 (Allocate Response)", 0);

  // 1. 事务 ID 验证
  if (transactionId != m_transactionId) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ ❌ [TURN] 事务 ID 不匹配 (预期: %1, 收到: %2)，忽略")
            .arg(QString(m_transactionId.toHex().toUpper()),
                 QString(transactionId.toHex().toUpper())),
        0, true);
    return;
  }

  bool relayedAddressFound = false;
  int pos = 20;

  // 2. 循环遍历所有属性
  while (pos + 4 <= response.size()) {
    quint16 attrType = (static_cast<quint8>(response[pos]) << 8) |
                       static_cast<quint8>(response[pos + 1]);
    quint16 attrLength = (static_cast<quint8>(response[pos + 2]) << 8) |
                         static_cast<quint8>(response[pos + 3]);

    if (pos + 4 + attrLength > response.size()) {
      DebugHelper::recordTreeLog(logFile,
                                 "├─ ⚠ [TURN] 属性长度异常，中止解析循环", 1);
      break;
    }

    // XOR-MAPPED-ADDRESS
    if (attrType == 0x0020 && attrLength >= 8) {
      quint16 xoredPort = (static_cast<quint8>(response[pos + 6]) << 8) |
                          static_cast<quint8>(response[pos + 7]);
      quint32 xoredIP = (static_cast<quint8>(response[pos + 8]) << 24) |
                        (static_cast<quint8>(response[pos + 9]) << 16) |
                        (static_cast<quint8>(response[pos + 10]) << 8) |
                        static_cast<quint8>(response[pos + 11]);
      QString ip = QHostAddress(xoredIP ^ 0x2112A442).toString();
      quint16 port = xoredPort ^ (0x2112A442 >> 16);

      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ 📍 反射地址 (XOR-MAPPED): %1:%2").arg(ip).arg(port), 1);
      handlePublicAddressDetected(ip, port);
    }
    // XOR-RELAYED-ADDRESS
    else if (attrType == 0x0016 && attrLength >= 8) {
      quint16 xoredPort = (static_cast<quint8>(response[pos + 6]) << 8) |
                          static_cast<quint8>(response[pos + 7]);
      m_relayedPort = xoredPort ^ (0x2112A442 >> 16);

      quint32 xoredIP = (static_cast<quint8>(response[pos + 8]) << 24) |
                        (static_cast<quint8>(response[pos + 9]) << 16) |
                        (static_cast<quint8>(response[pos + 10]) << 8) |
                        static_cast<quint8>(response[pos + 11]);
      m_relayedAddress = QHostAddress(xoredIP ^ 0x2112A442);
      relayedAddressFound = true;

      DebugHelper::recordTreeLog(logFile,
                                 QString("├─ 🌐 中继地址 (XOR-RELAYED): %1:%2")
                                     .arg(m_relayedAddress.toString())
                                     .arg(m_relayedPort),
                                 1);
      emit turnAllocationCreated(m_relayedAddress, m_relayedPort);
    }
    // LIFETIME
    else if (attrType == 0x000D && attrLength >= 4) {
      m_turnLifetime = (static_cast<quint8>(response[pos + 4]) << 24) |
                       (static_cast<quint8>(response[pos + 5]) << 16) |
                       (static_cast<quint8>(response[pos + 6]) << 8) |
                       static_cast<quint8>(response[pos + 7]);

      quint32 refreshDelaySec =
          (m_turnLifetime > 60) ? (m_turnLifetime - 60) : (m_turnLifetime / 2);
      DebugHelper::recordTreeLog(
          logFile,
          QString("├─ ⏰ 会话时长 (LIFETIME): %1 秒 (将在 %2 秒后刷新)")
              .arg(m_turnLifetime)
              .arg(refreshDelaySec),
          1);

      if (m_turnRefreshTimer) {
        m_turnRefreshTimer->start(refreshDelaySec * 1000);
      }
    }

    pos += 4 + attrLength;
    if (attrLength % 4 != 0) {
      pos += 4 - (attrLength % 4);
    }
  }

  // 3. 结果闭环
  if (relayedAddressFound) {
    DebugHelper::recordTreeLog(
        logFile, "└─ ✅ [TURN] 资源分配完成，安排 1 秒后向主服务器注册", 0,
        true);
    QTimer::singleShot(1000, this, &NetworkManager::registerToServer);
  } else {
    DebugHelper::recordTreeLog(
        logFile, "└─ ❌ [TURN] 响应中未包含有效的中继地址属性 (0x0016)", 0,
        true);
    emit turnAllocationFailed("响应中缺少中继地址属性");
  }
}

void NetworkManager::handleRefreshResponse(const QByteArray &response,
                                           const QByteArray &transactionId) {
  const QString logFile = "turn_relay";
  DebugHelper::recordTreeLog(
      logFile, "┌─ 🔄 处理 TURN 会话刷新响应 (Refresh Response)", 0);

  if (transactionId != m_transactionId) {
    DebugHelper::recordTreeLog(logFile, "└─ ❌ 事务 ID 不匹配，忽略刷新响应", 0,
                               true);
    return;
  }

  int pos = 20;
  while (pos + 4 <= response.size()) {
    quint16 attrType = (static_cast<quint8>(response[pos]) << 8) |
                       static_cast<quint8>(response[pos + 1]);
    quint16 attrLength = (static_cast<quint8>(response[pos + 2]) << 8) |
                         static_cast<quint8>(response[pos + 3]);

    if (pos + 4 + attrLength > response.size())
      break;

    if (attrType == TURN_ATTR_LIFETIME && attrLength >= 4) {
      m_turnLifetime = (static_cast<quint8>(response[pos + 4]) << 24) |
                       (static_cast<quint8>(response[pos + 5]) << 16) |
                       (static_cast<quint8>(response[pos + 6]) << 8) |
                       static_cast<quint8>(response[pos + 7]);

      quint32 refreshTime = qMax(120000u, (m_turnLifetime - 60) * 1000u);
      if (m_turnRefreshTimer) {
        m_turnRefreshTimer->start(refreshTime);
      }

      DebugHelper::recordTreeLog(
          logFile,
          QString(
              "└─ ✅ TURN 会话刷新成功，新生命周期: %1 秒 (刷新间隔: %2 秒)")
              .arg(m_turnLifetime)
              .arg(refreshTime / 1000),
          0, true);
      return;
    }

    pos += 4 + attrLength;
    if (attrLength % 4 != 0) {
      pos += 4 - (attrLength % 4);
    }
  }

  DebugHelper::recordTreeLog(logFile, "└─ ❌ 未找到 LIFETIME 属性，刷新失败", 0,
                             true);
}

void NetworkManager::handleCreatePermissionResponse(
    const QByteArray &response, const QByteArray &transactionId) {
  const QString logFile = "turn_relay";

  if (transactionId != m_transactionId) {
    DebugHelper::recordTreeLog(
        logFile, "⚠ [TURN] 权限创建响应事务 ID 不匹配，已忽略", 0, true);
    return;
  }

  DebugHelper::recordTreeLog(
      logFile, "✅ [TURN] 对等端访问权限创建成功 (Create Permission ACK)", 0,
      true);
}

void NetworkManager::handleChannelBindResponse(
    const QByteArray &response, const QByteArray &transactionId) {
  const QString logFile = "turn_relay";

  if (transactionId != m_transactionId) {
    DebugHelper::recordTreeLog(
        logFile, "⚠ [TURN] 通道绑定响应事务 ID 不匹配，已忽略", 0, true);
    return;
  }

  DebugHelper::recordTreeLog(
      logFile, "✅ [TURN] 通道绑定成功 (Channel Bind ACK)", 0, true);
}

void NetworkManager::handleDataIndication(const QByteArray &response) {
  const QString logFile = "turn_relay";

  QHostAddress peerAddress;
  quint16 peerPort = 0;
  QByteArray data;

  int pos = 20;
  while (pos + 4 <= response.size()) {
    quint16 attrType = (static_cast<quint8>(response[pos]) << 8) |
                       static_cast<quint8>(response[pos + 1]);
    quint16 attrLength = (static_cast<quint8>(response[pos + 2]) << 8) |
                         static_cast<quint8>(response[pos + 3]);

    if (pos + 4 + attrLength > response.size())
      break;

    if (attrType == TURN_ATTR_XOR_PEER_ADDRESS && attrLength >= 8) {
      quint16 xoredPort = (static_cast<quint8>(response[pos + 6]) << 8) |
                          static_cast<quint8>(response[pos + 7]);
      peerPort = xoredPort ^ (0x2112A442 >> 16);

      quint32 xoredIP = (static_cast<quint8>(response[pos + 8]) << 24) |
                        (static_cast<quint8>(response[pos + 9]) << 16) |
                        (static_cast<quint8>(response[pos + 10]) << 8) |
                        static_cast<quint8>(response[pos + 11]);
      peerAddress = QHostAddress(xoredIP ^ 0x2112A442);
    } else if (attrType == TURN_ATTR_DATA && attrLength > 0) {
      data = response.mid(pos + 4, attrLength);
    }

    pos += 4 + attrLength;
    if (attrLength % 4 != 0) {
      pos += 4 - (attrLength % 4);
    }
  }

  if (!data.isEmpty() && !peerAddress.isNull() && peerPort > 0) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("┌─ 📦 [TURN 数据中继] 来自: %1:%2 | 大小: %3 字节")
            .arg(peerAddress.toString())
            .arg(peerPort)
            .arg(data.size()),
        0);

    if (m_gameSocket) {
      m_gameSocket->writeDatagram(data, QHostAddress::LocalHost, 6112);
      DebugHelper::recordTreeLog(
          logFile,
          "└─ 🚀 [RELAY FWD] 数据已成功转发至本地游戏 (127.0.0.1:6112)", 0,
          true);
    } else {
      DebugHelper::recordTreeLog(
          logFile,
          "└─ ⚠ [RELAY FWD] 本地游戏代理 GameSocket 未就绪，丢弃中继包", 0,
          true);
    }

    emit dataReceived(data, peerAddress, peerPort);
  }
}

void NetworkManager::handleSTUNRequestReady(const QByteArray &request,
                                            const QHostAddress &address,
                                            quint16 port,
                                            const QByteArray &transactionId) {
  const QString logFile = "nat_stun";

  QString tidDisplay = transactionId.toHex().toUpper();
  QString targetDisplay = QString("%1:%2").arg(address.toString()).arg(port);

  QString headerHex;
  int headerLen = qMin(20, request.size());
  QByteArray header = request.left(headerLen);
  QString rawHex = header.toHex().toUpper();
  for (int i = 0; i < rawHex.length(); i += 8) {
    headerHex += rawHex.mid(i, 8) + " ";
  }
  headerHex = headerHex.trimmed();

  quint64 bytesSent =
      m_publicSocket ? m_publicSocket->writeDatagram(request, address, port)
                     : 0;
  bool success = (bytesSent > 0);

  DebugHelper::recordTreeLog(logFile, "┌─ 📤 [STUN 请求分发] 发送探测数据报",
                             0);
  DebugHelper::recordTreeLog(
      logFile, QString("├─ 🎯 目标地址: %1").arg(targetDisplay), 1);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 🔑 事务标识: %1").arg(tidDisplay), 1);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 📦 载荷大小: %1 字节 (Head: %2)")
                                 .arg(request.size())
                                 .arg(headerHex),
                             1);

  if (success) {
    DebugHelper::recordTreeLog(logFile, "└─ ✅ 发送状态: 成功送出", 0, true);
  } else {
    QString err =
        m_publicSocket ? m_publicSocket->errorString() : "Socket 无效";
    DebugHelper::recordTreeLog(
        logFile, QString("└─ ❌ 发送状态: 失败 (%1)").arg(err), 0, true);
  }
}

void NetworkManager::handleNATTestCompleted(NATType natType) {
  const QString logFile = "nat_test";

  // 1. 同步探测结果到成员变量
  auto &detector = NetworkDetector::instance();
  m_natType = natType;
  m_detectedPublicIp = detector.getPublicAddress();
  m_detectedPublicPort = detector.getPublicPort();

  // 2. 准备格式化数据
  QString typeDesc = detector.getNATTypeDescription(natType);
  QString analysis =
      detector.getNatAnalyzeResult().trimmed().section('\n', 0, 0);

  QString suggestion;
  if (natType == NAT_UNKNOWN) {
    suggestion = "无法判定 (探测数据不足，请检查网络或重试)";
  } else if (natType <= NAT_FULL_CONE) {
    suggestion = "极佳 (全开放，非常适合联机)";
  } else if (natType <= NAT_PORT_RESTRICTED_CONE) {
    suggestion = "良好 (大部分情况可直连)";
  } else {
    suggestion = "受限 (P2P 穿透困难，可能需要中继)";
  }

  // 3. 打印整齐的树状日志
  DebugHelper::recordTreeLog(logFile, "┌─ 🎯 [NAT 探测任务完成]", 0);
  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 🏷 判定类型: %1").arg(typeDesc), 1);
  DebugHelper::recordTreeLog(
      logFile,
      QString("├─ 🌐 映射端点: %1:%2")
          .arg(m_detectedPublicIp.isEmpty() ? "未知" : m_detectedPublicIp)
          .arg(m_detectedPublicPort),
      1);

  if (!analysis.isEmpty()) {
    DebugHelper::recordTreeLog(logFile,
                               QString("├─ 🔬 核心结论: %1").arg(analysis), 1);
  }

  DebugHelper::recordTreeLog(logFile,
                             QString("├─ 💡 联机建议: %1").arg(suggestion), 1);
  DebugHelper::recordTreeLog(
      logFile, "└─ 🚀 执行动作: 探测数据已同步，正式发起服务器注册流程", 0,
      true);

  // 同步向注册日志报备
  DebugHelper::recordTreeLog("server_register",
                             QString("🌐 NAT 探测就绪: [%1] %2:%3，启动注册")
                                 .arg(typeDesc, m_detectedPublicIp)
                                 .arg(m_detectedPublicPort),
                             0, true);

  // 4. 辅助详细日志打印
  detector.logNATCharacteristics();

  // 5. 正式发起注册
  registerToServer();
}

// ==================== 辅助函数 ====================

quint16 NetworkManager::calculateCRC16(const QByteArray &data) {
  quint16 crc = 0xFFFF;

  // 获取数据长度
  int len = data.size();

  // 获取无符号指针
  const unsigned char *p =
      reinterpret_cast<const unsigned char *>(data.constData());

  for (int i = 0; i < len; i++) {
    // 取出字节 (再次确保是无符号)
    unsigned char byte = p[i];

    // 如果这里 byte 是负数，位运算结果会完全不同！
    unsigned char x = (unsigned char)((crc >> 8) ^ byte);
    x ^= x >> 4;
    crc = (quint16)((crc << 8) ^ (quint16)(x << 12) ^ (quint16)(x << 5) ^
                    (quint16)x);
  }

  return crc;
}

void NetworkManager::getUserNameAndClientId(QString &userName,
                                            QString &clientId) {
  auto *sharedData = IpcManager::instance().m_pSharedData;
  QString userFrom = "全局配置";
  QString idFrom = "全局配置";

  // 1. 判定优先级：获取当前有效用户名 (共享内存优先，全局配置兜底)
  if (sharedData && sharedData->userName[0] != '\0') {
    int size = strnlen(sharedData->userName, sizeof(sharedData->userName));
    userName = QString::fromUtf8(sharedData->userName, size).trimmed();
    if (!userName.isEmpty()) {
      userFrom = "共享内存";
    }
  }
  if (userName.isEmpty()) {
    userName = GlobalConfig::instance().userName().trimmed();
    if (!userName.isEmpty()) {
      userFrom = "全局配置";
    }
  }

  // 2. 判定优先级：获取当前有效 ClientId
  if (sharedData && sharedData->clientId[0] != '\0') {
    idFrom = "共享内存";
    int size = strnlen(sharedData->clientId, sizeof(sharedData->clientId));
    clientId = QString::fromUtf8(sharedData->clientId, size).trimmed();
  } else {
    clientId = GlobalConfig::instance().clientId();
  }

  // 3. 状态变更检测与树状审计日志
  if (userName != m_lastIpcUsername || userFrom != m_lastIpcUserFrom) {
    const QString logFile = "user_identity";

    DebugHelper::recordTreeLog(
        logFile, "┌─ 👤 [身份识别] 检测到用户身份或来源发生变更", 0);
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ 👤 当前玩家: %1 (来源: [%2])").arg(userName, userFrom), 1);
    DebugHelper::recordTreeLog(
        logFile,
        QString("└─ 🆔 终端设备: %1 (来源: [%2])").arg(clientId, idFrom), 0,
        true);

    // 更新历史快照
    m_lastIpcUsername = userName;
    m_lastIpcUserFrom = userFrom;
  }
}

QString NetworkManager::getCurrentServerAddress() const {
  return m_serverAddress.toString();
}

LocalAddressInfo NetworkManager::getLocalAddressInfo() {
  LocalAddressInfo info;
  info.valid = false;

  // 使用原有的获取逻辑
  if (!ensurePublicSocketCreated())
    return info;

  info.port = m_publicSocket->localPort();
  info.ip = getLocalAddress().toString(); // 调用 getLocalAddress() 遍历网卡

  if (info.ip != "127.0.0.1" && info.port > 0)
    info.valid = true;
  return info;
}

QHostAddress NetworkManager::getLocalAddress() const {
  QList<QHostAddress> candidates;

  // 1. 遍历所有网卡，筛选出所有处于活跃状态的非回环 IPv4
  QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
  for (const auto &iface : qAsConst(interfaces)) {
    if (iface.flags().testFlag(QNetworkInterface::IsUp) &&
        iface.flags().testFlag(QNetworkInterface::IsRunning) &&
        !iface.flags().testFlag(QNetworkInterface::IsLoopBack)) {
      for (const auto &entry : iface.addressEntries()) {
        if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
          QString ipStr = entry.ip().toString();
          // 排除回环和 Windows 自动分配的 169.254.x.x
          if (!ipStr.startsWith("127.") && !ipStr.startsWith("169.254.")) {
            candidates.append(entry.ip());
          }
        }
      }
    }
  }

  // 如果没有任何可用网卡，才彻底回退到 127.0.0.1
  if (candidates.isEmpty()) {
    return QHostAddress::LocalHost;
  }

  // 2. 🎯 核心权重排序：192.168.x.x 赋予最高优先级！
  std::sort(candidates.begin(), candidates.end(),
            [](const QHostAddress &a, const QHostAddress &b) {
              auto getScore = [](const QString &ip) -> int {
                if (ip.startsWith("192.168."))
                  return 100; // 最优先：192.168 网段 (Host-Only / 局域网)
                if (ip.startsWith("172."))
                  return 80; // 次优先
                if (ip.startsWith("10."))
                  return 60; // 10.x.x.x 排在 192.168 之后
                return 40;   // 其他合法公网/私网 IP
              };
              return getScore(a.toString()) > getScore(b.toString());
            });

  // 3. 返回得分最高的 IP（只要有 192.168.*，必定排在第一个被选中）
  return candidates.first();
}

bool NetworkManager::isPrivateOrLocalIp(const QString &ipString) const {
  QHostAddress addr(ipString);

  // 1. 如果格式非法，也视为无效地址并拦截
  if (addr.isNull()) {
    return true;
  }

  // 2. 拦截本地回环地址 (127.0.0.0/8)
  if (addr.isLoopback()) {
    return true;
  }

  // 3. 拦截 IPv4 的局域网地址段
  if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
    quint32 ip = addr.toIPv4Address();

    if ((ip & 0xFF000000) == 0x0A000000)
      return true; // 10.x.x.x
    if ((ip & 0xFFF00000) == 0xAC100000)
      return true; // 172.16.x.x - 172.31.x.x
    if ((ip & 0xFFFF0000) == 0xC0A80000)
      return true; // 192.168.x.x
    if ((ip & 0xFFFF0000) == 0xA9FE0000)
      return true; // 169.254.x.x (系统保留)
  }

  // 4. 拦截 IPv6 的局域网地址段
  else if (addr.protocol() == QAbstractSocket::IPv6Protocol) {
    QString ipv6Str = addr.toString().toLower();
    if (ipv6Str.startsWith("fc") || ipv6Str.startsWith("fd") ||
        ipv6Str.startsWith("fe8") || ipv6Str.startsWith("fe9") ||
        ipv6Str.startsWith("fea") || ipv6Str.startsWith("feb")) {
      return true;
    }
  }

  // 如果以上都通过，则是合法的公网 IP
  return false;
}

bool NetworkManager::commandNeedInRoom(const QString &command) {
  if (command.trimmed().isEmpty()) {
    return false;
  }

  // 1. 规整化指令：去前后空格、转小写，提取空格前的命令主体
  QString cmd = command.trimmed().toLower().section(' ', 0, 0);
  if (!cmd.startsWith('/')) {
    cmd.prepend('/');
  }

  // 2. 静态哈希表记录所有必须在房间内执行的指令
  static const QSet<QString> s_roomRequiredCommands = {
      "/unhost",   // 解散房间
      "/leave",    // 离开房间
      "/ready",    // 玩家准备
      "/unready",  // 取消准备
      "/swap",     // 交换槽位
      "/swapself", // 槽位自刷新
      "/kick",     // 踢人
      "/rkick",    // 踢人
      "/ban",      // 封禁
      "/rban",     // 封禁
      "/close",    // 关闭槽位
      "/open",     // 打开槽位
      "/hold",     // 保留槽位
      "/comp",     // 添加电脑（仅调试 / 测试模式）
      "/start",    // 开始游戏
      "/latency",  // 设置游戏延迟
      "/lat",      // 设置游戏延迟简写
      "/l",        // 设置游戏延迟简写
      "/mute",     // 房间全局/单人禁言
      "/unmute",   // 解除禁言
      "/swapall"   // 阵营一键互换/全员换位
  };

  return s_roomRequiredCommands.contains(cmd);
}

void NetworkManager::setGameState(const QString &roomName, GameState state,
                                  const QString &hostName) {
  // 1. 跨线程重定向：保证状态更新在 NetworkManager 所在的专属工作线程中执行
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "setGameState", Qt::QueuedConnection,
                              Q_ARG(QString, roomName), Q_ARG(GameState, state),
                              Q_ARG(QString, hostName));
    return;
  }

  if (roomName.trimmed().isEmpty()) {
    return;
  }

  const QString cleanRoomName = roomName.trimmed().toLower();

  // 2. 加锁更新哈希表
  {
    QMutexLocker locker(&m_stateMutex);
    m_roomGameStates[cleanRoomName] = state;
    if (!hostName.isEmpty()) {
      m_roomHostMap[cleanRoomName] = hostName.trimmed();
    }
  }

  // 3. 记录日志跟踪
  DebugHelper::recordTreeLog(
      "game_state",
      QString("🔧 [手动同步状态] 房间: [%1] -> 状态: %2 (房主: %3)")
          .arg(roomName, gameStateToString(state),
               hostName.isEmpty() ? "(不变)" : hostName),
      0, true);
}

GameState NetworkManager::gameState(const QString &roomName) const {
  QMutexLocker locker(&m_stateMutex);
  if (!roomName.isEmpty()) {
    return m_roomGameStates.value(roomName.trimmed().toLower(),
                                  GAME_STATE_IDLE);
  }
  // 未传入特定房间名时，若只有单房间则直接返回，否则返回默认空闲
  if (!m_roomGameStates.isEmpty()) {
    return m_roomGameStates.constBegin().value();
  }
  return GAME_STATE_IDLE;
}

QHash<QString, GameState> NetworkManager::getGameStates() const {
  QMutexLocker locker(&m_stateMutex);
  return m_roomGameStates;
}

void NetworkManager::clearGameState(const QString &roomName) {
  // 如果跨线程直接调用槽函数，自动切到 NetworkManager 所在线程执行
  if (thread() != QThread::currentThread()) {
    QMetaObject::invokeMethod(this, "clearGameState", Qt::QueuedConnection,
                              Q_ARG(QString, roomName));
    return;
  }

  QMutexLocker locker(&m_stateMutex);
  QString cleanName = roomName.trimmed().toLower();

  if (cleanName.isEmpty()) {
    // 如果没有传入具体房间名，说明是全局重置/清理
    m_roomGameStates.clear();
    m_roomHostMap.clear();
    DebugHelper::recordTreeLog(
        "game_state", "🧹 [clearGameState] 已清空全部房间状态映射表", 0, true);
  } else {
    m_roomGameStates.remove(cleanName);
    m_roomHostMap.remove(cleanName);
    DebugHelper::recordTreeLog(
        "game_state",
        QString("🧹 [clearGameState] 已清理指定房间状态: [%1]").arg(roomName),
        0, true);
  }
}

qint64 NetworkManager::getLastCustomUIMessageTime() const {
  return m_lastCustomUIMessageTime;
}

QString
NetworkManager::getRegistrationStateString(RegistrationState state) const {
  switch (state) {
  case Unregistered:
    return QStringLiteral("🚫 未注册 (Unregistered)");
  case Registering:
    return QStringLiteral("⏳ 注册中 (Registering)");
  case Registered:
    return QStringLiteral("✅ 已注册 (Registered)");
  case Failed:
    return QStringLiteral("❌ 注册失败 (Failed)");
  default:
    return QStringLiteral("❓ 未知状态 (%1)").arg(static_cast<int>(state));
  }
}

bool NetworkManager::isStringMessage(IpcMessageType type) const {
  return (type == MSG_TYPE_GLOBAL_CONST_STRING);
}

bool NetworkManager::isFastMessage(IpcMessageType type) const {
  switch (type) {
  case MSG_TYPE_CMD_CREATE_GAME:
  case MSG_TYPE_CMD_ENTER_ROOM:
  case MSG_TYPE_CMD_MAP_COMMAND_RECIVED:
  case MSG_TYPE_CMD_MAP_COMMAND_TO_HOST:
  case MSG_TYPE_DESIGNATED_ACTION_RECEIVED:
  case MSG_TYPE_MAPCOMMAND_ACTION_RECEIVED:
  case MSG_TYPE_CMD_UNHOST:
  case MSG_TYPE_CMD_LEAVE:
  case MSG_TYPE_CMD_KICK:
  case MSG_TYPE_CMD_BAN:
  case MSG_TYPE_CMD_START:
  case MSG_TYPE_CMD_LATENCY:
  case MSG_TYPE_CMD_BOT:
  case MSG_TYPE_CMD_BOTS:
  case MSG_TYPE_CMD_READY:
  case MSG_TYPE_CMD_UNREADY:
  case MSG_TYPE_CMD_SWAP:
  case MSG_TYPE_CMD_SWAPSELF:
  case MSG_TYPE_GAME_CLOSED:
  case MSG_TYPE_SOCKET_CLOSED:
  case MSG_TYPE_TRANSLATE_MAPPED:
  case MSG_TYPE_TRANSLATE_REQUEST:
  case MSG_TYPE_TRANSLATE_RESPONSE:
  case MSG_TYPE_ROOM_NAME_CHANGED:
  case MSG_TYPE_GAME_MODE_CHANGED:
  case MSG_TYPE_FIRST_PICK_TEAM_SYNC:
  case MSG_TYPE_PICK_TIMER_SYNC:
  case MSG_TYPE_TURN_TIMER_SYNC:
  case MSG_TYPE_SYNC_CM_DRAFT_TIMER:
  case MSG_TYPE_SYNC_CM_DRAFT_PHASE:
  case MSG_TYPE_SYNC_CM_DRAFT_HERO_LIST:
  case MSG_TYPE_TURN_ROUND_SYNC:
  case MSG_TYPE_HERO_POOL_RANDOM_SYNC:
  case MSG_TYPE_NM_TEAM_HERO_POOL_SYNC:
  case MSG_TYPE_RANDOM_HERO_STATE_CHANGED:
  case MSG_TYPE_SYNC_XL_BAN:
  case MSG_TYPE_HERO_WAIT_TIMER_START:
  case MSG_TYPE_HERO_WAIT_TIMER_END:
  case MSG_TYPE_SYNC_GAME_PING_HUD:
  case MSG_TYPE_HERO_ICON_CONVERTED:
  case MSG_TYPE_NOT_YOUR_TURN_PICK:
  case MSG_TYPE_PLAYER_PICK_COMPLETED:
  case MSG_TYPE_HERO_PICK_PREVIEW:
  case MSG_TYPE_HERO_PICK_EXECUTED:
  case MSG_TYPE_HERO_PICK_SYNCED:
  case MSG_TYPE_REPLACE_SLOT:
  case MSG_TYPE_SHOW_ERROR_MSG:
  case MSG_TYPE_HOST_JOINED_GAME:
  case MSG_TYPE_HOST_UNHOST_GAME:
  case MSG_TYPE_ROOM_HOT_REFRESH:
  case MSG_TYPE_SYNC_MAP_LOAD_PROGRESS:
  case MSG_TYPE_INGAME_CHAT_TO_GAME:
  case MSG_TYPE_NETCOMMAND_ALLY_PING_XY:
  case MSG_TYPE_CAMERA_POSITION_SETTER:
  case MSG_TYPE_ITEM_BUY:
  case MSG_TYPE_UNIT_MOVE:
  case MSG_TYPE_AI_COMMAND_SHOW_CHAT:
  case MSG_TYPE_AI_UNIT_COMMAND:
    return true;

  default:
    return false;
  }
}

QString NetworkManager::ipcMessageTypeToString(IpcMessageType type) const {
  switch (type) {
  case MSG_TYPE_EMPTY:
    return "EMPTY (缓冲区为空)";
  case MSG_TYPE_CONNECT_REQUEST:
    return "CONNECT_REQUEST (DLL请求连接新地址)";
  case MSG_TYPE_PACKET_TO_LAUNCHER:
    return "PACKET_TO_LAUNCHER (魔兽争霸3发送游戏包至Launcher)";
  case MSG_TYPE_PACKET_TO_GAME:
    return "PACKET_TO_GAME (Launcher代理转发P2P包至DLL)";
  case MSG_TYPE_CMD_CREATE_GAME:
    return "CMD_CREATE_GAME (请求服务器创建新房间)";
  case MSG_TYPE_CMD_ENTER_ROOM:
    return "CMD_ENTER_ROOM (通知DLL进入指定房间)";
  case MSG_TYPE_CMD_MAP_COMMAND_RECIVED:
    return "CMD_MAP_COMMAND_RECIVED (通知成员在游戏内记录地图命令)";
  case MSG_TYPE_CMD_MAP_COMMAND_TO_HOST:
    return "CMD_MAP_COMMAND_TO_HOST (通知房主在游戏内执行地图命令)";
  case MSG_TYPE_DESIGNATED_ACTION_RECEIVED:
    return "DESIGNATED_ACTION_RECEIVED (收到服务器指定的玩家动作)";
  case MSG_TYPE_MAPCOMMAND_ACTION_RECEIVED:
    return "MAPCOMMAND_ACTION_RECEIVED (收到服务器激活的地图命令)";
  case MSG_TYPE_CMD_UNHOST:
    return "CMD_UNHOST (请求取消/解散当前房间)";
  case MSG_TYPE_CMD_LEAVE:
    return "CMD_LEAVE (请求断开当前房间连接)";
  case MSG_TYPE_CMD_KICK:
    return "CMD_KICK (房主请求踢出指定玩家)";
  case MSG_TYPE_CMD_BAN:
    return "CMD_BAN (房主请求禁止指定玩家进入)";
  case MSG_TYPE_CMD_SWAP:
    return "CMD_SWAP (请求交换房间槽位)";
  case MSG_TYPE_CMD_SWAPSELF:
    return "CMD_SWAPSELF (请求刷新个人槽位状态)";
  case MSG_TYPE_CMD_READY:
    return "CMD_READY (玩家请求准备游戏)";
  case MSG_TYPE_CMD_UNREADY:
    return "CMD_UNREADY (玩家请求取消准备)";
  case MSG_TYPE_CMD_START:
    return "CMD_START (房主请求正式开始游戏)";
  case MSG_TYPE_CMD_LATENCY:
    return "CMD_LATENCY (游戏内调整发包间隔)";
  case MSG_TYPE_CMD_BOT:
    return "CMD_BOT (查询当前机器人/服务器信息 /bot)";
  case MSG_TYPE_CMD_BOTS:
    return "CMD_BOTS (查询全部机器人状态 /bots)";
  case MSG_TYPE_PRE_JOIN_ROOM:
    return "PRE_JOIN_ROOM (加入房间前的身份报备)";
  case MSG_TYPE_REPLACE_SLOT:
    return "REPLACE_SLOT (真实魔兽争霸3请求物理替换虚拟槽位)";
  case MSG_TYPE_GAME_CLOSED:
    return "GAME_CLOSED (魔兽争霸3窗口销毁，重置业务状态)";
  case MSG_TYPE_SOCKET_CLOSED:
    return "SOCKET_CLOSED (游戏主 Socket 关闭，清理房间状态)";
  case MSG_TYPE_SHOW_ERROR_MSG:
    return "SHOW_ERROR_MSG (通知DLL弹出错误提示窗)";
  case MSG_TYPE_HOST_JOINED_GAME:
    return "HOST_JOINED_GAME (房主已进入房间状态同步)";
  case MSG_TYPE_HOST_UNHOST_GAME:
    return "HOST_UNHOST_GAME (房主已离开房间状态同步)";
  case MSG_TYPE_ROOM_HOT_REFRESH:
    return "ROOM_HOT_REFRESH (房主平滑交接热更新)";
  case MSG_TYPE_ROOM_NAME_CHANGED:
    return "ROOM_NAME_CHANGED (房间名称变更同步)";
  case MSG_TYPE_GAME_MODE_CHANGED:
    return "GAME_MODE_CHANGED (游戏模式变更同步)";
  case MSG_TYPE_SHOW_CUSTOM_UI_MSG:
    return "SHOW_CUSTOM_UI_MSG (显示自定义 UI 消息)";
  case MSG_TYPE_CLEANUP_CUSTOM_UI_MSG:
    return "CLEANUP_CUSTOM_UI_MSG (清理自定义 UI 消息)";
  case MSG_TYPE_SYNC_GAME_PING_HUD:
    return "SYNC_GAME_PING_HUD (同步游戏内 Game Ping HUD)";
  case MSG_TYPE_START_WAR3_RECIVED:
    return "START_WAR3_RECIVED (收到准入许可与白名单)";
  case MSG_TYPE_FIRST_PICK_TEAM_SYNC:
    return "FIRST_PICK_TEAM_SYNC (轮选模式首选队伍)";
  case MSG_TYPE_PICK_TIMER_SYNC:
    return "TURN_PICK_SYNC (英雄选择实时秒数同步: 每秒跳秒)";
  case MSG_TYPE_TURN_TIMER_SYNC:
    return "TURN_TIMER_SYNC (轮选模式实时秒数同步: 每秒跳秒)";
  case MSG_TYPE_SYNC_CM_DRAFT_TIMER:
    return "CM_DRAFT_TIMER_SYNC (CM禁用/选人倒计时与队伍额外时间同步)";
  case MSG_TYPE_SYNC_CM_DRAFT_PHASE:
    return "CM_DRAFT_PHASE_SYNC (CM选人轮次与禁用/选人阶段同步)";
  case MSG_TYPE_SYNC_CM_DRAFT_HERO_LIST:
    return "CM_DRAFT_HERO_LIST_SYNC (CM禁用/选择英雄列表刷新)";
  case MSG_TYPE_TURN_ROUND_SYNC:
    return "TURN_ROUND_SYNC (轮选轮次同步: 轮次)";
  case MSG_TYPE_HERO_POOL_RANDOM_SYNC:
    return "HERO_POOL_RANDOM_SYNC (随机模式英雄选择池)";
  case MSG_TYPE_NM_TEAM_HERO_POOL_SYNC:
    return "NM_TEAM_HERO_POOL_SYNC (NM近卫/天灾英雄序号池)";
  case MSG_TYPE_RANDOM_HERO_STATE_CHANGED:
    return "RANDOM_HERO_STATE_CHANGED (R数组/SD候选状态变化)";
  case MSG_TYPE_SYNC_XL_BAN:
    return "XL_BAN_SYNC (XL禁用英雄同步)";
  case MSG_TYPE_HERO_WAIT_TIMER_START:
    return "HERO_WAIT_TIMER_START (等待英雄倒计时开始)";
  case MSG_TYPE_HERO_WAIT_TIMER_END:
    return "HERO_WAIT_TIMER_END (等待英雄倒计时结束)";
  case MSG_TYPE_HERO_PICK_PREVIEW:
    return "HERO_PICK_PREVIEW (玩家单击头像，模拟点击酒馆/预览英雄)";
  case MSG_TYPE_HERO_PICK_EXECUTED:
    return "HERO_PICK_EXECUTED (玩家双击头像，模拟确认选择该英雄)";
  case MSG_TYPE_HERO_PICK_SYNCED:
    return "HERO_PICK_SYNCED (同步流确认英雄已被选定)";
  case MSG_TYPE_HERO_ICONS_READY:
    return "HERO_ICONS_READY (DLL通知英雄图标路径填充完毕)";
  case MSG_TYPE_HERO_ICON_CONVERTED:
    return "TYPE_HERO_ICON_CONVERTED (DLL通知英雄图标路径转换完毕)";
  case MSG_TYPE_NOT_YOUR_TURN_PICK:
    return "MSG_TYPE_NOT_YOUR_TURN_PICK (DLL通知没有轮到玩家选择)";
  case MSG_TYPE_PLAYER_PICK_COMPLETED:
    return "PLAYER_PICK_COMPLETED (DLL通知玩家英雄选择完毕)";
  case MSG_TYPE_TRANSLATE_MAPPED:
    return "TRANSLATE_MAPPED (翻译映射完成确认: DLL -> Launcher)";
  case MSG_TYPE_TRANSLATE_REQUEST:
    return "TRANSLATE_REQUEST (请求文本翻译: DLL -> Launcher)";
  case MSG_TYPE_TRANSLATE_RESPONSE:
    return "TRANSLATE_RESPONSE (返回翻译译文: Launcher -> DLL)";
  case MSG_TYPE_INGAME_CHAT_TO_GAME:
    return "INGAME_CHAT_TO_GAME (Launcher 聊天同步注入游戏)";
  case MSG_TYPE_NETCOMMAND_ALLY_PING_XY:
    return "NETCOMMAND_ALLY_PING_XY (小地图友军信号 CNetCommandAllyPing 0x68: Launcher -> DLL)";
  case MSG_TYPE_CAMERA_POSITION_SETTER:
    return "CAMERA_POSITION_SETTER (移动本地镜头 SetCameraPosition: Launcher -> DLL)";
  case MSG_TYPE_ITEM_BUY:
    return "ITEM_BUY (物品商店购买: Launcher -> DLL)";
  case MSG_TYPE_UNIT_MOVE:
    return "UNIT_MOVE (英雄点地移动 0x11: Launcher -> DLL)";
  case MSG_TYPE_AI_COMMAND_SHOW_CHAT:
    return "AI_COMMAND_SHOW_CHAT (AI指令聊天回显开关: Launcher -> DLL)";
  case MSG_TYPE_AI_UNIT_COMMAND:
    return "AI_UNIT_COMMAND (AI单位指令 攻击/正补/反补: Launcher -> DLL)";
  case MSG_TYPE_GLOBAL_CONST_STRING:
    return "GLOBAL_CONST_STRING (全局常量字符串: DLL -> Launcher)";
  case MSG_TYPE_SYNC_RENDER_INFO:
    return "SYNC_RENDER_INFO (渲染信息: DLL -> Launcher)";
  case MSG_TYPE_SYNC_LAUNCH_PROGRESS:
    return "SYNC_LAUNCH_PROGRESS (同步房间内玩家加载进度)";
  case MSG_TYPE_SYNC_MAP_LOAD_PROGRESS:
    return "SYNC_MAP_LOAD_PROGRESS (同步游戏地图加载进度)";
  case MSG_TYPE_SYNC_PACKET_TO_LAUNCHER:
    return "SYNC_PACKET_TO_LAUNCHER (魔兽争霸3私有协议数据同步)";
  case MSG_TYPE_SYNC_CAMERA_DISTANCE:
    return "SYNC_CAMERA_DISTANCE (视距同步: DLL -> Launcher)";
  case MSG_TYPE_SYNC_KEY_TO_LAUNCHER:
    return "SYNC_KEY_TO_LAUNCHER (改键同步: DLL -> Launcher)";
  case MSG_TYPE_SYNC_SWITCH_TO_LAUNCHER:
    return "SYNC_SWITCH_TO_LAUNCHER (开关同步: DLL -> Launcher)";
  case MSG_TYPE_SYNC_KEY_TO_GAME:
    return "SYNC_KEY_TO_GAME (改键同步: Launcher -> DLL)";
  case MSG_TYPE_SYNC_SWITCH_TO_GAME:
    return "SYNC_SWITCH_TO_GAME (开关同步: Launcher -> DLL)";
  case MSG_TYPE_SYNC_KEY_SCHEME_TO_LAUNCHER:
    return "SYNC_KEY_SCHEME_TO_LAUNCHER (key scheme: DLL -> Launcher)";
  case MSG_TYPE_SYNC_KEY_SCHEME_TO_GAME:
    return "SYNC_KEY_SCHEME_TO_GAME (key scheme: Launcher -> DLL)";
  default:
    return QString("UNKNOWN_TYPE (%1)").arg(static_cast<DWORD>(type));
  }
}

QString NetworkManager::commandFlagToString(quint8 flag) const {
  switch (static_cast<CommandFlag>(flag)) {
  case Flag_Unknown:
    return "Flag_Unknown (未指定/默认标记)";
  case Flag_UserActive:
    return "Flag_UserActive (用户正常活跃交互)";
  case Flag_IpcLeave:
    return "Flag_IpcLeave (游戏内触发: 离开房间)";
  case Flag_QmlLeave:
    return "Flag_QmlLeave (平台UI用户点击: 离开房间)";
  case Flag_QmlLeaveKeyEsc:
    return "Flag_QmlLeaveKeyEsc (平台UI按Esc: 离开房间)";
  case Flag_IpcUnhost:
    return "Flag_IpcUnhost (游戏内触发: 解散房间)";
  case Flag_QmlUnhost:
    return "Flag_QmlUnhost (平台UI房主点击: 解散房间)";
  case Flag_QmlUnhostKeyEsc:
    return "Flag_QmlUnhostKeyEsc (平台UI房主按Esc: 解散房间)";
  case Flag_QmlCreateCancelBtn:
    return "Flag_QmlCreateCancelBtn (建房弹窗点击取消)";
  case Flag_QmlCreateCancelEsc:
    return "Flag_QmlCreateCancelEsc (建房弹窗按Esc取消)";
  case Flag_QmlTimeoutRollback:
    return "Flag_QmlTimeoutRollback (安全定时器超时自动解散)";
  case Flag_QmlNetworkDisconnect:
    return "Flag_QmlNetworkDisconnect (网络断开自动解散)";
  case Flag_QmlMapVerifyFail:
    return "Flag_QmlMapVerifyFail (地图预检失败自动退出)";
  case Flag_War3ProcessExit:
    return "Flag_War3ProcessExit (游戏进程终止: 关闭/崩溃)";
  case Flag_War3MenuBack:
    return "Flag_War3MenuBack (游戏菜单动作: ESC/F10返回)";
  case Flag_LaunchFailed:
    return "Flag_LaunchFailed (启动保护异常: 游戏拉起失败)";
  default:
    return QString("Flag_Custom(0x%1)").arg(flag, 2, 16, QChar('0')).toUpper();
  }
}

QString NetworkManager::gameStateToString(const GameState gameState) const {
  switch (gameState) {
  case GAME_STATE_IDLE:
    return "空闲的";
  case GAME_STATE_INROOM:
    return "在房间";
  case GAME_STATE_STARTING:
    return "正在开始";
  case GAME_STATE_LOADING:
    return "加载中";
  case GAME_STATE_STARTED:
    return "在游戏中";
  case GAME_STATE_FINISHED:
    return "在结算中";
  default:
    return QString("Unknown(0x%1)").arg(static_cast<quint8>(gameState), 0, 16);
  }
}

QString NetworkManager::botStateToString(const BotState botState) const {
  switch (botState) {
  case BotState::Unregistered:
    return "未注册";
  case BotState::Disconnected:
    return "已断开";
  case BotState::Connecting:
    return "连接中";
  case BotState::Connected:
    return "已连接";
  case BotState::Authenticated:
    return "已认证";
  case BotState::Idle:
    return "空闲的";
  case BotState::Creating:
    return "创建中";
  case BotState::Reserved:
    return "已预留";
  case BotState::Waiting:
    return "等待中";
  case BotState::Starting:
    return "启动中";
  case BotState::Started:
    return "游戏中";
  case BotState::Finishing:
    return "清理中";
  default:
    return QString("未知状态 (%1)").arg(static_cast<quint8>(botState));
  }
}

bool NetworkManager::isLocalOrDebugBotMode() const
{
  // Debug 模式：DebugConfig.ini 开启文件日志或自定义调试
  {
    const QString debugIni =
        QCoreApplication::applicationDirPath() + QStringLiteral("/DebugConfig.ini");
    QSettings debugSettings(debugIni, QSettings::IniFormat);
    debugSettings.setIniCodec("UTF-8");
    if (debugSettings.value(QStringLiteral("Debug/EnableFileLogging"), false).toBool()
        || debugSettings.value(QStringLiteral("Debug/EnableCustomDebug"), false).toBool()
        || debugSettings.value(QStringLiteral("Debug/DebugMode"), false).toBool()) {
      return true;
    }
  }

  // 本地/自定义模式
  const QString selected = RoomManager::instance().selectedServer().trimmed();
  if (selected.contains(QStringLiteral("自定义"), Qt::CaseInsensitive)
      || selected.compare(QStringLiteral("Custom"), Qt::CaseInsensitive) == 0) {
    return true;
  }

  QSettings s(GlobalConfig::instance().getConfigFilePath(), QSettings::IniFormat);
  s.setIniCodec("UTF-8");
  const QString botName = s.value(QStringLiteral("Bot/name")).toString().trimmed();
  if (botName.compare(QStringLiteral("Custom"), Qt::CaseInsensitive) == 0
      || botName.contains(QStringLiteral("自定义"))) {
    return true;
  }
  if (!s.value(QStringLiteral("Bot/custom_ip")).toString().trimmed().isEmpty())
    return true;

  const QString addr = m_serverAddress.toString();
  if (!addr.isEmpty() && isPrivateOrLocalIp(addr))
    return true;

  return false;
}

QString NetworkManager::currentServerShortName() const
{
  const QString selected = RoomManager::instance().selectedServer().trimmed();
  if (!selected.isEmpty()
      && !selected.contains(QStringLiteral("自定义"))
      && selected.compare(QStringLiteral("Custom"), Qt::CaseInsensitive) != 0) {
    return selected.toUpper();
  }

  // 自定义节点：优先展示 War3Bot 上报的 server_name（Test / CC.Dota.Test）
  const QString reported = reportedBotServerLabel();
  if (!reported.isEmpty())
    return reported;

  QSettings s(GlobalConfig::instance().getConfigFilePath(), QSettings::IniFormat);
  s.setIniCodec("UTF-8");
  const QString botName = s.value(QStringLiteral("Bot/name")).toString().trimmed();
  if (!botName.isEmpty()
      && botName.compare(QStringLiteral("Custom"), Qt::CaseInsensitive) != 0
      && !botName.contains(QStringLiteral("自定义"))) {
    return botName.toUpper();
  }

  // 回退：用已解析的预设服务器枚举
  const GlobalConfig::ServerName sn =
      GlobalConfig::instance().stringToServerName(selected.isEmpty() ? botName : selected);
  if (sn != GlobalConfig::UNKNOWN)
    return GlobalConfig::instance().serverNameToString(sn);

  return QStringLiteral("UNKNOWN");
}

QString NetworkManager::reportedBotServerLabel() const
{
  for (auto it = m_cachedBotInfos.constBegin(); it != m_cachedBotInfos.constEnd(); ++it) {
    const QString name = it.value().serverName.trimmed();
    if (name.isEmpty())
      continue;
    if (name.compare(QStringLiteral("Custom"), Qt::CaseInsensitive) == 0)
      continue;
    if (name.startsWith(QStringLiteral("自定义"), Qt::CaseInsensitive))
      continue;
    return name;
  }
  return QString();
}

QString NetworkManager::buildUiServerLabel() const
{
  const QString selected = RoomManager::instance().selectedServer().trimmed();
  const QString reported = reportedBotServerLabel();
  const bool selectedIsCustom =
      selected.isEmpty()
      || selected.contains(QStringLiteral("自定义"), Qt::CaseInsensitive)
      || selected.compare(QStringLiteral("Custom"), Qt::CaseInsensitive) == 0;
  if (!reported.isEmpty() && selectedIsCustom)
    return reported; // Test / CC.Dota.Test
  if (!selected.isEmpty())
    return selected;
  if (!reported.isEmpty())
    return reported;
  return QStringLiteral("(空)");
}

QString NetworkManager::formatBotInfoLine(int index, const QString &key,
                                          const BotInfo &bot) const
{
  const QString room = bot.roomName.isEmpty() ? QStringLiteral("(无)") : bot.roomName;
  const QString host = bot.hostName.isEmpty() ? QStringLiteral("(无)") : bot.hostName;
  // 创建时间：该 bot 挂上当前房间的时刻（不是 botInfos 心跳同步时间）
  const QDateTime created = bot.roomCreatedTime.isValid()
                                ? bot.roomCreatedTime
                                : (bot.roomName.isEmpty() ? QDateTime() : bot.updateTime);
  const QString createdAt = created.isValid()
                                ? created.toString(QStringLiteral("HH:mm:ss"))
                                : QStringLiteral("--:--:--");
  // 不再追加「| 本地 | 服:xxx」：本地联调时几乎每个 bot 都是 isLocal，
  // serverName 也与上方「当前服务器」重复，游戏内长行还容易被截成「本地|服」。
  return QStringLiteral("[%1] %2 | %3 | %4:%5 | 房主:%6 | 房间:%7 | 创建时间:%8")
      .arg(index)
      .arg(bot.userName.isEmpty() ? key : bot.userName)
      .arg(botStateToString(bot.botState))
      .arg(bot.address.isEmpty() ? QStringLiteral("?") : bot.address)
      .arg(bot.port)
      .arg(host)
      .arg(room)
      .arg(createdAt);
}

QStringList NetworkManager::buildBotStatusContextLines() const
{
  QStringList lines;

  // 1) 当前的房间
  if (RoomManager::instance().isInRoom() || RoomManager::instance().isInGame()) {
    const QString roomName = RoomManager::instance().roomName().trimmed();
    const QString hostName = RoomManager::instance().hostName().trimmed();
    // PID 2 为房间机器人/Host，不计入真人人数
    int players = 0;
    const QMap<quint8, QString> names = RoomManager::instance().playerNames();
    for (auto it = names.constBegin(); it != names.constEnd(); ++it) {
      if (it.key() == 2)
        continue;
      ++players;
    }
    const QDateTime since = RoomManager::instance().roomActiveSince();
    const QString createdAt = since.isValid()
                                  ? since.toString(QStringLiteral("HH:mm:ss"))
                                  : QStringLiteral("--:--:--");
    lines << QStringLiteral(
                 "当前的房间: %1 | 人数:%2 | 房主:%3 | 创建时间:%4 | 我是否为房主:%5")
                 .arg(roomName.isEmpty() ? QStringLiteral("(未知)") : roomName)
                 .arg(players)
                 .arg(hostName.isEmpty() ? QStringLiteral("(无)") : hostName)
                 .arg(createdAt)
                 .arg(RoomManager::instance().isOnHost() ? QStringLiteral("是")
                                                         : QStringLiteral("否"));
  }

  // 2) 当前的连接
  lines << QStringLiteral("当前的连接: %1:%2")
               .arg(m_serverAddress.toString())
               .arg(m_serverPort);

  // 3) 当前服务器
  const QString selected = RoomManager::instance().selectedServer().trimmed();
  const QString reported = reportedBotServerLabel();
  const bool selectedIsCustom =
      selected.isEmpty()
      || selected.contains(QStringLiteral("自定义"), Qt::CaseInsensitive)
      || selected.compare(QStringLiteral("Custom"), Qt::CaseInsensitive) == 0;
  lines << QStringLiteral("当前服务器: %1").arg(buildUiServerLabel());
  if (!reported.isEmpty() && !selectedIsCustom
      && reported.compare(selected, Qt::CaseInsensitive) != 0)
    lines << QStringLiteral("机器人服务器: %1").arg(reported);

  return lines;
}

QString NetworkManager::buildSingleBotStatusText() const
{
  QStringList lines = buildBotStatusContextLines();

  // m_serverPort 是 War3Bot 控制口（如 6116），不是各 bot 的游戏端口，
  // 不能按 address:port 匹配。应按「当前房间 / 房主 / 游戏中状态」定位实际 bot。
  const QString currentRoom = RoomManager::instance().roomName().trimmed();
  const QString currentHost = RoomManager::instance().hostName().trimmed();
  const QString currentUser = RoomManager::instance().userName().trimmed();
  const QString preferredHost =
      !currentHost.isEmpty() ? currentHost : currentUser;

  auto roomsEqual = [](const QString &a, const QString &b) {
    if (a.isEmpty() || b.isEmpty())
      return false;
    return a.compare(b, Qt::CaseInsensitive) == 0;
  };
  auto isBusyBotState = [](BotState state) {
    return state == BotState::Creating || state == BotState::Reserved
           || state == BotState::Waiting || state == BotState::Starting
           || state == BotState::Started;
  };

  auto matched = m_cachedBotInfos.cend();
  int bestScore = -1;
  for (auto it = m_cachedBotInfos.cbegin(); it != m_cachedBotInfos.cend(); ++it) {
    const BotInfo &bot = it.value();
    int score = 0;
    if (roomsEqual(bot.roomName.trimmed(), currentRoom))
      score += 100;
    if (!preferredHost.isEmpty()
        && bot.hostName.compare(preferredHost, Qt::CaseInsensitive) == 0)
      score += 40;
    if (isBusyBotState(bot.botState))
      score += 20;
    if (bot.botState == BotState::Started)
      score += 10;
    // 仅当控制口碰巧等于某 bot 游戏口时加分（极少见）
    if (!m_serverAddress.isNull() && bot.address == m_serverAddress.toString()
        && bot.port == m_serverPort)
      score += 5;
    if (score > bestScore) {
      bestScore = score;
      matched = it;
    }
  }

  // 没有房间线索时，不要随便抓第一个 isLocal（多本地 bot 会错）
  if (bestScore < 100) {
    if (!currentRoom.isEmpty()) {
      // 有房间名却没任何房间命中：宁可报未匹配，也不要误报空闲 bot
      matched = m_cachedBotInfos.cend();
      bestScore = -1;
    } else if (m_cachedBotInfos.size() == 1) {
      matched = m_cachedBotInfos.cbegin();
      bestScore = 1;
    } else {
      matched = m_cachedBotInfos.cend();
      bestScore = -1;
    }
  }

  if (matched == m_cachedBotInfos.cend() || bestScore < 0) {
    lines << QStringLiteral("当前机器人: (无匹配；请确认已在房间内且 botInfos 已同步)");
  } else {
    lines << QStringLiteral("当前机器人:");
    lines << formatBotInfoLine(1, matched.key(), matched.value());
  }

  return lines.join(QStringLiteral("\n"));
}

QString NetworkManager::buildDetailedBotStatusText() const
{
  // /bots：先上下文，全部机器人信息放最后
  QStringList lines = buildBotStatusContextLines();

  const auto bots = m_cachedBotInfos;
  if (bots.isEmpty()) {
    lines << QStringLiteral("机器人列表: (无缓存，本地节点可能未上报 botInfos)");
  } else {
    lines << QStringLiteral("机器人节点: %1 个").arg(bots.size());
    int index = 0;
    for (auto it = bots.constBegin(); it != bots.constEnd(); ++it) {
      ++index;
      lines << formatBotInfoLine(index, it.key(), it.value());
      if (index >= 8) {
        lines << QStringLiteral("... 其余 %1 个省略").arg(bots.size() - index);
        break;
      }
    }
  }

  return lines.join(QStringLiteral("\n"));
}

void NetworkManager::pushBotStatusToGameUi(const QString &text)
{
  if (text.isEmpty())
    return;

  // 自定义 UI 单条上限 255 字节；超长按行拆分
  const QStringList chunks = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
  static quint32 s_botUiSeq = 0;
  int seq = 0;
  for (const QString &chunk : chunks) {
    QString piece = chunk.trimmed();
    if (piece.isEmpty())
      continue;
    if (piece.size() > 240)
      piece = piece.left(237) + QStringLiteral("...");

    SCCustomUIMessagePacket packet;
    memset(&packet, 0, sizeof(packet));
    // 唯一 ID，避免 DLL 侧 id+text 去重导致第二次 -bots 不显示
    const quint32 uniq = ++s_botUiSeq;
    ++seq;
    const QByteArray idBytes =
        QStringLiteral("B%1")
            .arg(uniq, 8, 16, QLatin1Char('0'))
            .left(15)
            .toUtf8();
    const QByteArray textBytes = piece.toUtf8();
    strncpy(packet.id, idBytes.constData(), sizeof(packet.id) - 1);
    strncpy(packet.text, textBytes.constData(), sizeof(packet.text) - 1);
    packet.color = 0xFFFFFF00; // 黄字
    // duration 单位为 ms（DLL processAndDrawText 用 GetTickCount 比较）
    packet.duration = 20000 + static_cast<quint32>(seq) * 300;
    packet.effects = 0;
    packet.fontSize = 14;
    sendIpcBufferMessage(MSG_TYPE_SHOW_CUSTOM_UI_MSG, &packet, sizeof(packet));
  }
}

void NetworkManager::replyBotStatusQuery(const QString &source, bool allBots)
{
  const QString logFile =
      allBots ? QStringLiteral("chat_command_bots") : QStringLiteral("chat_command_bot");
  const QString cmdTag = allBots ? QStringLiteral("/bots") : QStringLiteral("/bot");
  QString message;

  if (isLocalOrDebugBotMode()) {
    message = allBots ? buildDetailedBotStatusText() : buildSingleBotStatusText();
    DebugHelper::recordTreeLog(
        logFile,
        QStringLiteral("🤖 [%1] 本地/Debug 模式，返回%2 | 来源: %3")
            .arg(cmdTag, allBots ? QStringLiteral("全部机器人") : QStringLiteral("当前机器人"),
                 source),
        0, false);
  } else {
    message = QStringLiteral("当前服务器: %1").arg(currentServerShortName());
    DebugHelper::recordTreeLog(
        logFile,
        QStringLiteral("🤖 [%1] 公网模式，返回简称 | 来源: %2 | %3")
            .arg(cmdTag, source, message),
        0, false);
  }

  DebugHelper::recordTreeLog(logFile, message, 1, true);

  // Launcher 聊天/历史（可回看）
  const QStringList historyLines =
      message.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
  if (historyLines.isEmpty()) {
    emit RoomManager::instance().systemMessageReceived(message);
    QMetaObject::invokeMethod(&ChatManager::instance(), "sendMessage",
                              Qt::QueuedConnection,
                              Q_ARG(QString, message),
                              Q_ARG(QString, QStringLiteral("Bot")));
  } else {
    for (const QString &line : historyLines) {
      const QString trimmed = line.trimmed();
      if (trimmed.isEmpty())
        continue;
      emit RoomManager::instance().systemMessageReceived(trimmed);
      QMetaObject::invokeMethod(
          &ChatManager::instance(), "sendMessage", Qt::QueuedConnection,
          Q_ARG(QString, trimmed),
          Q_ARG(QString, QStringLiteral("Bot")));
    }
  }

  // 游戏内 Custom UI 叠加显示（非模拟喊话；查询拦截只转交 IPC，本身不负责回显）
  if (RoomManager::instance().isInRoom()
      || RoomManager::instance().isInGame()
      || RoomManager::instance().isGameRunning()
      || RoomManager::instance().isLaunching()) {
    pushBotStatusToGameUi(message);
  }
}

QString NetworkManager::launchErroToString(uint16_t code) const {
  switch (code) {
  case LSC_ERR_GETAWAY_EMPTY:
    return tr("游戏网关未设置");
  case LSC_ERR_PATH_EMPTY:
    return tr("游戏路径未设置");
  case LSC_ERR_PATH_NOT_FOUND:
    return tr("找不到 War3.exe 文件");
  case LSC_ERR_INVALID_FILE:
    return tr("非法的游戏执行路径");
  case LSC_ERR_NOT_WAR3:
    return tr("文件不是有效的魔兽争霸3程序");
  case LSC_SWITCH_VERSION_FAILED:
    return tr("版本转换失败");
  case LSC_ERR_ACCESS_DENIED:
    return tr("系统权限不足 (请以管理员身份运行)");

  case LSC_ERR_KILL_FAILED:
    return tr("无法结束冲突的魔兽争霸3进程");
  case LSC_ERR_CREATE_PROC:
    return tr("魔兽争霸3进程创建失败");
  case LSC_ERR_CRASHED:
    return tr("游戏启动后意外崩溃");
  case LSC_ERR_TIMEOUT:
    return tr("游戏响应超时 (可能卡在黑屏)");

  case LSC_ERR_COPY_FAILED:
    return tr("核心组件 (Load.dll) 部署失败");
  case LSC_ERR_INJECT_FAILED:
    return tr("插件模块 (Hook.dll) 注入失败");
  case LSC_ERR_MEMORY_PATCH_FAILED:
    return tr("内存保护 (DEP) 修补失败");

  case LSC_ERR_HOOK_NOT_ALL_OK:
    return tr("钩子没有全部安装成功");
  case LSC_ERR_AUTO_LOGIN_PERFORMED:
    return tr("已执行过自动登录（重入拦截）");
  case LSC_ERR_STARTING_AUTO_LOGIN:
    return tr("无法启动自动登录（账号/密码未就绪）");
  case LSC_ERR_SHARED_DATA_ADDRESS_READABLE:
    return tr("共享内存地址不可读");
  case LSC_ERR_CHECK_REVISION_PROC_ADDRESS_READABLE:
    return tr("版本校验函数解析失败");
  case LSC_ERR_WAIT_HOOK_IX86VER1_JUMP_NEW_PAGE_TIMEOUT:
    return tr("引擎跳转 Hook 等待超时");
  case LSC_ERR_WAIT_HOOK_IX86VER1_JUMP_NEW_PAGE_FAILED:
    return tr("引擎跳转 Hook 物理写入失败");
  case LSC_ERR_MODIFY_IX86VER1_JUMP_NEW_PAGE_PROTECT:
    return tr("引擎跳转页内存保护修改失败");
  case LSC_ERR_INI_MAIN_MENU_FRAME_ADDRESS_READABLE:
    return tr("主菜单框架地址解析失败");
  case LSC_ERR_CONNECT_DIALOG_ADDRESS_READABLE:
    return tr("连接对话框地址解析失败");
  case LSC_ERR_MODIFY_CONNECT_DIALOG_RENDER_ADDRESS_PROTECT:
    return tr("连接对话框渲染补丁应用失败");
  case LSC_ERR_BATTLENET_MAIN_ADDRESS_READABLE:
    return tr("战网主界面地址解析失败");
  case LSC_ERR_BATTLENET_MAIN_EVENTS_ADDRESS_READABLE:
    return tr("战网事件监听地址解析失败");
  case LSC_ERR_MODIFY_BATTLENET_MAIN_RENDER_ADDRESS_PROTECT:
    return tr("战网界面渲染保护修改失败");
  case LSC_ERR_GLOBAL_GLUE_MGR_ADDRESS_READABLE:
    return tr("全局 GlueMgr 指针获取失败");
  case LSC_ERR_GLOBAL_FRAMEDEF_LOOKUP_TABLE_ADDRESS_READABLE:
    return tr("UI 查找表 (FrameDef) 地址错误");
  case LSC_ERR_GLOBAL_FRAMEDEF_LOOKUP_TABLE_ADDRESS_PROTECT:
    return tr("UI 查找表内存保护修改失败");
  case LSC_ERR_GLOBAL_CONFIG_USERNAME_OR_PASSWORD_IS_EMPTY:
    return tr("平台账号或密码为空");
  case LSC_ERR_USERNAME_OR_PASSWORD_EDIT_BOX_READABLE:
    return tr("文本输入框组件定位失败");
  case LSC_ERR_BATTLENET_CHAT_ROOM_ADDRESSS_READABLE:
    return tr("战网聊天室地址解析失败");
  case LSC_ERR_BATTLENET_CHAT_PANEL_ADDRESS_READABLE:
    return tr("战网聊天面板组件不可读");
  case LSC_ERR_BATTLENET_TEMP_PANEL_ADDRESSS_READABLE:
    return tr("战网临时面板地址解析失败");
  case LSC_ERR_BATTLENET_CHAT_EVENTS_ADDRESSS_READABLE:
    return tr("战网聊天事件回调解析失败");
  case LSC_ERR_BATTLENET_CUSTOM_JOIN_PANEL_ADDRESS_READABLE:
    return tr("自定义加入面板地址解析失败");
  case LSC_ERR_BATTLENET_JOIN_EVENTS_ADDRESS_READABLE:
    return tr("战网加入事件回调解析失败");
  case LSC_ERR_GLOBAL_CONFIG_ROOM_NAME_IS_EMPTY:
    return tr("配置错误：房间名为空");
  case LSC_ERR_BATTLENET_JOIN_ADDRESS_READABLE:
    return tr("战网加入逻辑基址解析失败");
  case LSC_NET_EVENT_GET_ADV_LIST_EX_ADDRESS_READABLE:
    return tr("游戏列表获取函数 (GetAdvList) 失败");
  case LSC_ERR_CUSTOM_GAME_FILL_MY_LIST_ADDRESS_READABLE:
    return tr("列表填充函数 (FillMyList) 解析失败");
  case LSC_ERR_CUSTOM_GAME_FILL_MY_LIST_ROOM_NAME_IS_EMPTY:
    return tr("列表填充：目标房间名为空");
  case LSC_ERR_CUSTOM_GAME_FILL_MY_LIST_ROOM_NAME_READABLE:
    return tr("列表填充：房间名读取内存异常");
  case LSC_CUSTOM_GAME_EDIT_BOX_ADDRESS_READABLE:
    return tr("自定义游戏编辑框地址错误");
  case LSC_ERR_CUSTOM_GAME_TARGET_ROOM_NOT_FOUND:
    return tr("匹配失败：在列表中未找到目标房间");
  case LSC_ERR_GET_FIRST_VISIBLE_INDEX_ADDRESS_READABLE:
    return tr("列表索引函数 (GetFirstVisible) 失败");
  case LSC_ERR_GET_FIRST_VISIBLE_INDEX_OBJECT_NOT_MATCH:
    return tr("列表索引：UI 对象类型不匹配");
  case LSC_ERR_CUSTOM_GAME_ROOM_COUNT_ADDRESS_READABLE:
    return tr("游戏房间计数地址解析失败");
  case LSC_ERR_CUSTOM_GAME_ROOM_COUNT_IS_EMPTY:
    return tr("当前自定义游戏列表为空");
  case LSC_ERR_SET_CUSTOM_GAME_LIST_BOX_BUFFER:
    return tr("无法写入自定义游戏列表缓冲区");
  case LSC_NET_EVENT_SLOT_INFO_JOIN_ADDRESS_READABLE:
    return tr("槽位加入事件 (SlotInfoJoin) 解析失败");

  default:
    return tr("未知错误 (代码: %1)").arg(code);
  }
}

QString NetworkManager::gameModeToString(GameMode mode) const {
  switch (mode) {
  case GameMode::NM:
    return "NM (Normal Mode / 常规模式)";
  case GameMode::AP:
    return "AP (All Pick / 全选模式)";
  case GameMode::CM:
    return "CM (Captains Mode / 队长模式)";
  case GameMode::RD:
    return "RD (Random Draft / 随机征召)";
  case GameMode::SD:
    return "SD (Single Draft / 单一征召)";
  case GameMode::AR:
    return "AR (All Random / 全随机)";
  case GameMode::XL:
    return "XL (Extended League / 扩展联赛)";
  case GameMode::SOLO:
    return "SOLO (单挑模式)";
  default:
    return "UNKNOWN (未知或未初始化)";
  }
}

QString NetworkManager::gameModeToShortString(GameMode mode) const {
  switch (mode) {
  case GameMode::NM:
    return "NM";
  case GameMode::AP:
    return "AP";
  case GameMode::CM:
    return "CM";
  case GameMode::RD:
    return "RD";
  case GameMode::SD:
    return "SD";
  case GameMode::AR:
    return "AR";
  case GameMode::XL:
    return "XL";
  case GameMode::SOLO:
    return "SOLO";
  default:
    return "none";
  }
}

QString NetworkManager::errorCodeToString(quint8 code) const {
  switch (code) {
  case ERR_OK:
    return "ERR_OK";
  case ERR_UNKNOWN:
    return "ERR_UNKNOWN";
  case ERR_PARAM_ERROR:
    return "ERR_PARAM_ERROR";
  case ERR_ALREADY_IN_GAME:
    return "ERR_ALREADY_IN_GAME";
  case ERR_ALREADY_IN_ROOM:
    return "ERR_ALREADY_IN_ROOM";
  case ERR_NOT_IN_ROOM:
    return "ERR_NOT_IN_ROOM";
  case ERR_COOLDOWN:
    return "ERR_COOLDOWN";
  case ERR_PERMISSION_DENIED:
    return "ERR_PERMISSION_DENIED";
  case ERR_MAP_NOT_SUPPORTED:
    return "ERR_MAP_NOT_SUPPORTED";
  case ERR_NAME_TOO_LONG:
    return "ERR_NAME_TOO_LONG";
  case ERR_GAME_NAME_EXISTS:
    return "ERR_GAME_NAME_EXISTS";
  case ERR_NO_BOTS_AVAILABLE:
    return "ERR_NO_BOTS_AVAILABLE";
  case ERR_NOT_ENOUGH_PLAYERS:
    return "ERR_NOT_ENOUGH_PLAYERS";
  case ERR_WAIT_HOST_TIMEOUT:
    return "ERR_WAIT_HOST_TIMEOUT";
  case ERR_CREATE_ERROR:
    return "ERR_CREATE_ERROR";
  case ERR_TASK_TIMEOUT:
    return "ERR_TASK_TIMEOUT";
  case ERR_CREATE_INTERRUPTED:
    return "ERR_CREATE_INTERRUPTED";
  case ERR_TASK_INTERRUPTED:
    return "ERR_TASK_INTERRUPTED";
  case ERR_GAME_NOT_FOUND:
    return "ERR_GAME_NOT_FOUND";
  case ERR_GAME_FULL:
    return "ERR_GAME_FULL";
  case ERR_GAME_STARTED:
    return "ERR_GAME_STARTED";
  case ERR_DUPLICATE_NAME:
    return "ERR_DUPLICATE_NAME";
  case ERR_BANNED_USER:
    return "ERR_BANNED_USER";
  case ERR_PLAYERS_NOT_READY:
    return "ERR_PLAYERS_NOT_READY";
  case ERR_HOST_DATA_NOT_FOUND:
    return "ERR_HOST_DATA_NOT_FOUND";
  case ERR_BOT_NOT_ACTIVE:
    return "ERR_BOT_NOT_ACTIVE";
  case ERR_BOT_STATE_NOT_RIGHT:
    return "ERR_BOT_STATE_NOT_RIGHT";
  case ERR_VERSION_SWITCH_FAILED:
    return "ERR_VERSION_SWITCH_FAILED";
  case ERR_DUPLICATE_CLIENTID:
    return "ERR_DUPLICATE_CLIENTID";
  case ERR_INVALID_SESSION:
    return "ERR_INVALID_SESSION";
  case ERR_ALREADY_IN_QUEUE:
    return "ERR_ALREADY_IN_QUEUE";
  case ERR_NOT_IN_QUEUE:
    return "ERR_NOT_IN_QUEUE";
  case ERR_MATCH_PROPOSAL_INVALID:
    return "ERR_MATCH_PROPOSAL_INVALID";
  case ERR_PARTY_NOT_SUPPORTED:
    return "ERR_PARTY_NOT_SUPPORTED";
  case ERR_MATCH_COOLDOWN:
    return "ERR_MATCH_COOLDOWN";
  case ERR_WRONG_PASSWORD:
    return "ERR_WRONG_PASSWORD";
  case ERR_ROOM_EXPIRED:
    return "ERR_ROOM_EXPIRED";
  default:
    return QString("UNKNOWN_ERR(0x%1)")
        .arg(static_cast<int>(code), 2, 16, QChar('0'))
        .toUpper();
  }
}

QString NetworkManager::getErrorMessage(ErrorCode code) const {
  switch (code) {
  case ERR_OK:
    return tr("操作成功");
  case ERR_UNKNOWN:
    return tr("未知指令");
  case ERR_PARAM_ERROR:
    return tr("参数错误");
  case ERR_ALREADY_IN_GAME:
    return tr("您已在游戏中，无法执行此操作");
  case ERR_ALREADY_IN_ROOM:
    return tr("您已在房间中，无法执行此操作");
  case ERR_NOT_IN_ROOM:
    return tr("您不在房间中，无法执行此操作");
  case ERR_NOT_ROOM_HOST:
    return tr("您不是房主，无法管理此房间");
  case ERR_COOLDOWN:
    return tr("操作太频繁，请稍后再试");
  case ERR_PERMISSION_DENIED:
    return tr("权限不足");
  case ERR_MAP_NOT_SUPPORTED:
    return tr("当前地图不支持此功能");
  case ERR_NAME_TOO_LONG:
    return tr("名称太长");
  case ERR_GAME_NAME_EXISTS:
    return tr("房间名已存在，请换个名字");
  case ERR_NO_BOTS_AVAILABLE:
    return tr("当前没有空闲的机器人/主机");
  case ERR_WAIT_HOST_TIMEOUT:
    return tr("等待房主进入超时 (10秒)");
  case ERR_TASK_TIMEOUT:
    return tr("创建房间超时，请尝试重新创建");
  case ERR_TASK_INTERRUPTED:
    return tr("创建房间中断，请尝试重新创建");
  case ERR_CREATE_INTERRUPTED:
    return tr("房间创建被中断（机器人掉线）");
  case ERR_CREATE_ERROR:
    return tr("创建房间错误 (内部错误)");
  case ERR_NOT_ENOUGH_PLAYERS:
    return tr("没有足够的玩家开始游戏");
  case ERR_GAME_NOT_FOUND:
    return tr("该房间已解散");
  case ERR_GAME_FULL:
    return tr("房间人数已满");
  case ERR_GAME_STARTED:
    return tr("游戏已经开始");
  case ERR_DUPLICATE_NAME:
    return tr("房间内已有相同昵称的玩家");
  case ERR_BANNED_USER:
    return tr("您已被禁止进入该房间");
  case ERR_PLAYERS_NOT_READY:
    return tr("还有玩家未准备，请催促其输入 /ready");
  case ERR_HOST_DATA_NOT_FOUND:
    return tr("无法在房间内定位您的玩家数据，请尝试重新进入房间");
  case ERR_BOT_NOT_ACTIVE:
    return tr("当前机器人处于未激活状态");
  case ERR_BOT_STATE_NOT_RIGHT:
    return tr("当前机器人处于错误的状态");
  case ERR_VERSION_SWITCH_FAILED:
    return tr("版本转换失败");
  case ERR_DUPLICATE_CLIENTID:
    return tr("客户端标识重复");
  case ERR_INVALID_SESSION:
    return tr("会话已过期，请重新登录");
  case ERR_ALREADY_IN_QUEUE:
    return tr("您已在匹配队列中");
  case ERR_NOT_IN_QUEUE:
    return tr("您不在匹配队列中");
  case ERR_MATCH_PROPOSAL_INVALID:
    return tr("这局匹配已经失效");
  case ERR_PARTY_NOT_SUPPORTED:
    return tr("当前只支持单排");
  case ERR_MATCH_COOLDOWN:
    return tr("匹配冷却中，请稍后再试");
  case ERR_WRONG_PASSWORD:
    return tr("房间密码错误");
  case ERR_ROOM_EXPIRED:
    return tr("房间已变更，指令未执行");
  default:
    // 使用 %1 作为占位符，确保翻译文件可以灵活处理数字位置
    return tr("未知错误 (Code: %1)").arg(static_cast<uint8_t>(code));
  }
}

void NetworkManager::onSocketError(QAbstractSocket::SocketError error) {
  QString errStr =
      m_publicSocket ? m_publicSocket->errorString() : "Unknown Error";

  DebugHelper::recordTreeLog("socket_error",
                             QString("└─ ❌ [套接字异常] 错误码: %1 | 描述: %2")
                                 .arg(static_cast<int>(error))
                                 .arg(errStr),
                             0, true);

  emit networkError(errStr);
}

void NetworkManager::onSocketStateChanged(
    QAbstractSocket::SocketState state) const {
  QString stateStr;
  switch (state) {
  case QAbstractSocket::UnconnectedState:
    stateStr = "未连接 (Unconnected)";
    break;
  case QAbstractSocket::HostLookupState:
    stateStr = "正在解析主机 (HostLookup)";
    break;
  case QAbstractSocket::ConnectingState:
    stateStr = "正在连接服务器 (Connecting)";
    break;
  case QAbstractSocket::ConnectedState:
    stateStr = "已建立连接 (Connected)";
    break;
  case QAbstractSocket::BoundState:
    stateStr = "已绑定地址 (Bound)";
    break;
  case QAbstractSocket::ListeningState:
    stateStr = "正在监听 (Listening)";
    break;
  case QAbstractSocket::ClosingState:
    stateStr = "正在断开连接 (Closing)";
    break;
  default:
    stateStr = QString("未知状态 (%1)").arg(static_cast<int>(state));
    break;
  }

  DebugHelper::recordTreeLog("socket_state",
                             QString("🔌 套接字状态流转: %1 [StateCode: %2]")
                                 .arg(stateStr)
                                 .arg(static_cast<int>(state)),
                             0);
}

void NetworkManager::onUdpConnectionStatusChanged(
    RegistrationState registrationState) {
  m_registrationState = registrationState;
  if (registrationState == Registered) {
    connectToTcpServer();
  }
}

void NetworkManager::handlePublicAddressDetected(const QString &ip,
                                                 quint16 port) {
  const QString logFile = "nat_stun";
  bool isChanged = (m_detectedPublicPort != port || m_detectedPublicIp != ip);

  // 1. 树状根节点与端点有效性
  DebugHelper::recordTreeLog(
      logFile, "┌─ 📡 [公网端点映射] 接收到 NetworkDetector 更新信号", 0);

  if (port > 0) {
    DebugHelper::recordTreeLog(
        logFile,
        QString("✅ 探测结果: 有效公网映射端点 %1:%2").arg(ip).arg(port), 1);
  } else {
    DebugHelper::recordTreeLog(
        logFile,
        QString("├─ ⚠ 探测警告: 接收到初始/无效端口 (Port=0) | IP: %1").arg(ip),
        1);
  }

  // 2. 状态变更判定与终态闭环
  if (isChanged) {
    QString oldIp =
        m_detectedPublicIp.isEmpty() ? "0.0.0.0" : m_detectedPublicIp;
    DebugHelper::recordTreeLog(logFile,
                               QString("└─ 🔄 端点变更: [%1:%2] -> [%3:%4]")
                                   .arg(oldIp)
                                   .arg(m_detectedPublicPort)
                                   .arg(ip)
                                   .arg(port),
                               0, true);
  } else {
    DebugHelper::recordTreeLog(logFile, "└─ ℹ 端点状态未变 (忽略重复信号)", 0,
                               true);
  }

  m_detectedPublicPort = port;
  m_detectedPublicIp = ip;
}

void NetworkManager::onUnregisteredStateDetected() {
  const QString logFile = "server_register";

  DebugHelper::recordTreeLog(logFile,
                             "🔄 [状态触发] 检测到未注册状态，立即调用 "
                             "registerToServer() 重新发起注册流程",
                             0, true);

  registerToServer();
}

void NetworkManager::dumpGlobalConstStringMap() {
  if (m_globalConstStringMap.isEmpty())
    return;

  const QString logFile = "global_const_string";

  DebugHelper::recordTreeLog(logFile,
                             "================================================="
                             "===============================",
                             0, false);
  DebugHelper::recordTreeLog(
      logFile,
      QString(
          "          📚 全局常量字符串总览表 (共 %1 条已收录词条)           ")
          .arg(m_globalConstStringMap.size()),
      0, false);
  DebugHelper::recordTreeLog(logFile,
                             "================================================="
                             "===============================",
                             0, false);

  int idx = 1;
  for (auto it = m_globalConstStringMap.constBegin();
       it != m_globalConstStringMap.constEnd(); ++it) {
    const GlobalConstString &e = it.value();
    int byteLen = e.originalValue.toUtf8().size();

    DebugHelper::recordTreeLog(
        logFile,
        QString(
            "[%1] Key: %2 | MaxBuf: %3B (Len: %4B) | Hits: %5 | Val: \"%6\"")
            .arg(idx++, 3, 10, QChar('0'))
            .arg(e.key, -32)
            .arg(e.bufferMaxSize, 4)
            .arg(byteLen, 3)
            .arg(e.hitCount, 4)
            .arg(e.originalValue),
        0, false);
  }

  DebugHelper::recordTreeLog(logFile,
                             "================================================="
                             "===============================\n",
                             0, true);
}
