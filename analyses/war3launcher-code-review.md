# War3Launcher 非 AI 部分代码审查报告

- **分析模型**：Gemini 4 Neon (Medium)
- **分析目的**：系统性只读代码审查 `War3Launcher` 非 AI 部分（Qt 客户端 + `war3hook.dll` 网络 / IPC / 进程 / 线程 / 设置 / 本地监听端口），排查协议解析越界、IPC 与线程竞争、管理员提权滥用、资源泄漏、敏感信息暴露及核心可维护性瓶颈。
- **命名方式**：按 `war3-analysis-save.md` 规则，正文 `war3launcher-code-review.md`，导图 `war3launcher-code-review-mindmap.md`。
- **分析时间**：2026-12-07
- **审查范围**：`D:\Qt\workspace\War3Launcher` 非 AI 源码（严格排除 `hooker/war3hook_ai*.cpp` 与 `hooker/*.inl`；已阅读 `DIAGNOSIS_REPORT.md` 与 `PERFORMANCE_OPTIMIZATION.md`，不重复房间列表 QML 卡顿问题）。

---

## 结论置顶（Executive Summary）

本次审查共确认 **31 项**有明确触发条件的具体问题：**🔴 严重（会崩溃 / 可被利用）17 项**、**🟠 中等（偶发错误 / 泄漏 / 局部风险）9 项**、**🟡 可维护性建议 5 项**。

### 高优先级风险概览

| 维度 | 🔴 严重 | 🟠 中等 | 关键风险摘要 |
|---|---:|---:|---|
| **1. 网络协议解析** | 7 | 4 | BNCS/W3GS 帧长 `< 4` 越界读+死循环；`SID_STARTADVEX3` 未限定 `strlen` 致堆溢出；`WSARecv` 未判空解引用；TURN 错误码与 UDP 响应越界读 |
| **2. IPC / 共享内存** | 5 | 3 | `writeToSharedMemory` 漏锁 `g_ipcBufferMutex`；`SharedData` 无版本/大小校验且存在初始化竞争；`slot.size` 未截断；单槽 `direct_*` 撕裂读；卸载/清理 UAF |
| **3. 线程安全** | 4 | 3 | `networkThread` 跨线程直调 `GameManager::cleanup()`、`RoomManager` setter、`ReplayManager`；`g_uiMap`/`g_panelMap`/`g_textureMap` 无锁并发读写；`shared_lock` 下写 `g_nativeFuncMap` |
| **4. 本地监听端口** | 2 | 2 | `127.0.0.1:6120` 无鉴权且无读取/连接上限（Launcher 以管理员运行，存在 UIPI 绕过与提权启动/杀进程风险）；`SingleApplication` 命名管道抢注 DoS 及连接泄漏 |
| **5. 资源泄漏 / 错误处理** | 2 | 3 | `ProcessHelper` 句柄关闭后复用并双重 `CloseHandle`；`getProcessBaseAddressByWinApi` `sizeof` 写错致必现 `HeapAlloc` 泄漏；`CrashWorker` 泄漏调试事件文件句柄 |
| **6. 敏感信息** | 2 | 2 | `--ai-password` 明文写入 `War3launcher_restart.log`；`war3hook_proto.cpp` 将房间明文密码、账号密码哈希及 SRP 凭证写入磁盘日志；源码硬编码密钥 |
| **7. 可维护性** | — | — | `NetworkManager.cpp`（12,075 行）等 5 个巨型文件职责高度耦合（给出 5 条拆分建议） |

> 注：部分问题横跨多个维度（如 `SID_CHATEVENT` 兼具网络未终止字符串与 `msg.size` 未截断），正文按主要归属去重编号，总计 17 🔴 + 9 🟠 + 5 🟡 = 31 项。

---

## 🔴 严重问题（会崩溃 / 可被利用）

### 🔴-1. 本地控制端口 `127.0.0.1:6120` 无鉴权，暴露管理员权限操作与 UIPI 绕过
- **位置**：
  - `managers/AiControlManager.cpp:343-379`（绑定监听）
  - `managers/AiControlManager.cpp:632-715`（UIPI 注入、`killgame`、`quit`、`loadmap`）
  - `managers/AiControlManager.cpp:1885-1906`（仅校验回环地址，无鉴权）
  - `managers/AiControlManager.cpp:1933-1948`（`loadConfig` 在 `ENABLED_AI_CONTROL=OFF` 时仍可通过 `DebugConfig.ini` 激活）
- **代码片段**：
```cpp
// managers/AiControlManager.cpp:1885-1904
const QHostAddress peer = socket->peerAddress();
bool isLoop = peer.isLoopback()
              || peer == QHostAddress::LocalHost
              || peer == QHostAddress::LocalHostIPv6;
...
if (!isLoop) {
    socket->disconnectFromHost();
    socket->deleteLater();
    continue;
}
socket->setParent(m_remoteServer);
connect(socket, &QTcpSocket::readyRead, this, &AiControlManager::onRemoteReadyRead);
```
```cpp
// managers/AiControlManager.cpp:632-715 (节选)
if (head == QLatin1String("key")) { ... aiPostKeyToWar3(vk) ... }
if (head == QLatin1String("text") || head == QLatin1String("type")) { ... aiPostTextToWar3(text) ... }
if (head == QLatin1String("killgame")) {
    const bool ok = ProcessHelper::instance().forceTerminateAllProcesses(QStringLiteral("war3.exe"));
...
if (head == QLatin1String("loadmap") || head == QLatin1String("map")) {
    if (!MainUIFunction::instance().launchLocalMap(mapArg)) ...
```
- **触发条件**：本机任意非管理员（低/中完整性）进程在 RemoteControl 启用时连接 `127.0.0.1:6120`。即便 Release 编译关闭了 `ENABLED_AI_CONTROL`，只要程序目录（便携安装通常非只读）下 `DebugConfig.ini` 存在 `[AiControl] Enabled=true`，`loadConfig()` 仍会启动该端口。
- **后果**：由于 `War3Launcher` 强制以管理员权限运行（`main.cpp:958`），本机普通进程可借道完成：
  1. 绕过 Windows UIPI，向管理员权限的 `Warcraft III` 窗口注入按键、文本、鼠标点击与窗口样式修改；
  2. 通过 `loadmap <path>` 以管理员权限启动 `war3.exe -loadfile <任意 .w3x/.w3m 路径>` 并注入 `war3hook.dll`；
  3. 强制终止管理员 `war3.exe`（`killgame`）或退出 Launcher（`quit`）；
  4. 通过 `version` 覆写游戏版本文件、通过 `login` 覆盖会话凭证（且在 422 行打印明文命令）。
- **建议修法**：
  1. 将整个 RemoteControl 监听及 `DebugConfig.ini` 开关严格用 `#ifdef ENABLED_AI_CONTROL` 隔离，正式版完全编出；
  2. 调试版改用带显式 `SECURITY_DESCRIPTOR` DACL（仅允许 `Administrators`/`SYSTEM`）的命名管道，或要求从仅管理员可读文件加载随机每会话 Token 并结合 `GetExtendedTcpTable` + `OpenProcessToken` 校验对端进程提权状态；
  3. 在 `AiControlManager.cpp:420-423` 记录命令日志前对 `login` 等敏感参数脱敏。

---

### 🔴-2. 本地控制端口 `127.0.0.1:6120` 无单行读取上限、无连接数上限、无空闲超时
- **位置**：`managers/AiControlManager.cpp:1902-1924`
- **代码片段**：
```cpp
socket->setParent(m_remoteServer);
connect(socket, &QTcpSocket::readyRead, this, &AiControlManager::onRemoteReadyRead);
connect(socket, &QTcpSocket::disconnected, this, &AiControlManager::onRemoteDisconnected);
...
void AiControlManager::onRemoteReadyRead()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket) return;
    while (socket->canReadLine()) {
        const QByteArray raw = socket->readLine();
```
- **触发条件**：本机任意进程连入 `127.0.0.1:6120` 后持续发送不含 `\n` 的数据（未调用 `setReadBufferSize`，`readLine()` 无 `maxlen` 限制），或批量建立空闲连接。
- **后果**：Qt 内部读缓冲区无限增长导致管理员 `War3Launcher` OOM 崩溃，或句柄耗尽拒绝服务。
- **建议修法**：对新连接调用 `socket->setReadBufferSize(4096)`；在 `onRemoteReadyRead()` 中检查 `!socket->canReadLine() && socket->bytesAvailable() > 4096` 时直接断开，并使用 `socket->readLine(4096)`；限制最大并发连接数（如 8）并附加 15~30 秒空闲断开定时器。

---

### 🔴-3. BNCS TCP 拆包未校验 `len < 4`，导致越界读与 UI 线程死循环
- **位置**：`managers/ClientManager.cpp:624-640`
- **代码片段**：
```cpp
while (m_socket->bytesAvailable() >= 4) {
    QByteArray header = m_socket->peek(4);
    if (static_cast<quint8>(header[0]) != 0xFF) {
        m_socket->read(1);
        continue;
    }
    quint16 len = static_cast<quint8>(header[2]) | (static_cast<quint8>(header[3]) << 8);
    if (m_socket->bytesAvailable() < len) {
        break;
    }
    QByteArray packet = m_socket->read(len);
    quint8 packetId = static_cast<quint8>(packet[1]);
    QByteArray payload = packet.mid(4);
```
- **触发条件**：远端 `bnetd`（或中间人）发送以 `0xFF` 开头但小端长度字段 `< 4` 的 4 字节包头（例如 `FF 00 00 00` 或 `FF 00 01 00`）。
- **后果**：`len == 0` 时 `read(0)` 返回空 `QByteArray`，`packet[1]` 越界读（Debug 断言崩溃 / Release UB），且未消费任何字节导致 `while` 死循环卡死主线程；`len == 1` 越界崩溃；`len == 2..3` 导致流同步错位。
- **建议修法**：在 `bytesAvailable() < len` 之前增加 `if (len < 4) { m_socket->read(1); continue; }`（或直接 `abort()`），并在读取后检查 `if (packet.size() < 4) break;`。

---

### 🔴-4. W3GS TCP 拆包未校验 `len < 4`，导致越界读与死循环
- **位置**：`managers/RoomManager.cpp:874-889`
- **代码片段**：
```cpp
while (m_vSocket->bytesAvailable() >= 4) {
    QByteArray header = m_vSocket->peek(4);
    if (static_cast<quint8>(header.at(0)) != 0xF7) {
        m_vSocket->read(1);
        continue;
    }
    quint16 len = static_cast<quint8>(header.at(2)) | (static_cast<quint8>(header.at(3)) << 8);
    if (m_vSocket->bytesAvailable() < len) break;

    QByteArray packet = m_vSocket->read(len);
    W3GSPacketID id = static_cast<W3GSPacketID>(static_cast<quint8>(packet.at(1)));
```
- **触发条件**：远端 `War3Bot` 或房主发送 `0xF7` 开头且 `len < 4` 的包头。
- **后果**：`len <= 1` 时 `packet.at(1)` 越界崩溃；`len == 0` 时主线程死循环；`len == 2..3` 破坏后续 W3GS 帧边界。
- **建议修法**：校验 `if (len < 4) { m_vSocket->read(1); continue; }` 并确认 `packet.size() >= 4`。

---

### 🔴-5. `SID_STARTADVEX3` 发送钩子未限定 `strlen` 长度，导致越界读与堆缓冲区溢出
- **位置**：`hooker/war3hook_net.cpp:769-826`
- **代码片段**：
```cpp
bool isCreateGamePacket = (len > 24 && (unsigned char)buf[0] == 0xFF && (unsigned char)buf[1] == 0x1C);
if (isCreateGamePacket && g_pSharedData && g_pSharedData->roomNameColor != DEFAULT_COLOR) {
    ...
    const char *pOldName = reinterpret_cast<const char*>(buf + 24);
    int oldNameLen = (int)strlen(pOldName);
    ...
    int newNameLen = copyLen + suffixLen;
    int sizeDiff = newNameLen - oldNameLen;
    int newTotalLen = len + sizeDiff;
    char *newBuf = new char[newTotalLen];
    ...
    pNewName[newNameLen] = '\0';
```
- **触发条件**：开启自定义房名颜色时，发包命中 `len > 24 && buf[0]==0xFF && buf[1]==0x1C`，且 `buf[24..len-1]` 内不含 `\0`（如 TCP 分片或畸形包）。
- **后果**：`strlen(pOldName)` 越过 `buf + len` 越界读；当 `oldNameLen >= len - 24` 时，`newTotalLen <= 24 + newNameLen`，导致 `pNewName[newNameLen] = '\0'` 堆越界写，甚至 `newTotalLen < 0` 触发 `std::bad_alloc` 令 `war3.exe` 崩溃。
- **建议修法**：使用 `size_t avail = static_cast<size_t>(len - 24); size_t oldNameLen = strnlen(pOldName, avail);`，若 `oldNameLen >= avail`（包内无 `\0`）或 `newTotalLen < 24 + newNameLen + 1 || newTotalLen > 0xFFFF`，直接放弃改包并透传原 `send()`。

---

### 🔴-6. `WSARecv` 钩子未判空即解引用 `lpNumberOfBytesRecvd`
- **位置**：`hooker/war3hook_net.cpp:1087-1089`
- **代码片段**：
```cpp
DWORD bytesProcessed = 0;
DWORD totalBytes = *lpNumberOfBytesRecvd;
if (result == 0) {
```
- **触发条件**：进程内任何重叠 I/O（IOCP）`WSARecv` 调用按 Winsock 规范传入 `lpNumberOfBytesRecvd == nullptr`（`lpOverlapped != nullptr` 时合法）。
- **后果**：即便 `result == SOCKET_ERROR`（`WSA_IO_PENDING`），第 1088 行也会立即触发空指针解引用崩溃。
- **建议修法**：将 `DWORD totalBytes = *lpNumberOfBytesRecvd;` 移入 `if (result == 0 && lpNumberOfBytesRecvd != nullptr && lpBuffers != nullptr)` 分支内。

---

### 🔴-7. IOCP `SID_CHATEVENT` 钩子读取未终止远端字符串且 `msg.size` 未截断
- **位置**：`hooker/war3hook_net.cpp:2205-2236`
- **代码片段**：
```cpp
if (currentOffset < (int)len) {
    const char *text = buf + currentOffset;
    std::string outCmd;
    if (isTargetBotCommand(text, outCmd)) {
        WriteAsyncLogTo(logPath, L"⚡ [命令捕获] 检测到 Bot 指令: %hs", text);
        ...
        msg.size = len;
        size_t copyLen = (len > MAX_IPC_PACKET_SIZE) ? MAX_IPC_PACKET_SIZE : len;
        memcpy(msg.payload.data, buf, copyLen);
```
- **触发条件**：远端 `bnetd` 发送的 `SID_CHATEVENT`（`0xFF 0x0F`，`EID_TALK = 0x05`）中聊天文本在 `len` 范围内缺少 `\0` 结尾（构造包或 TCP 拆包）。
- **后果**：`isTargetBotCommand`（`war3hook_process.cpp:3749-3751`）检查 `text[1]` 及构造 `std::string(text)`、`WriteAsyncLogTo` 格式化 `%hs` 均会越过 `buf + len` 堆越界读；此外 `msg.size = len` 记录了未截断长度，与实际拷贝的 `copyLen` 不一致。
- **建议修法**：使用 `strnlen(buf + currentOffset, len - currentOffset)` 构造安全 `std::string` 后传入；将 `msg.size` 设为 `static_cast<DWORD>(copyLen)`。

---

### 🔴-8. TURN `STUN_ATTR_ERROR_CODE` 解析未校验 `attrLength >= 4`
- **位置**：`managers/NetworkManager.cpp:10149-10158`
- **代码片段**：
```cpp
QByteArray attrValue = response.mid(pos + 4, attrLength);

if (attrType == STUN_ATTR_ERROR_CODE) {
  quint16 errorClass = (static_cast<quint8>(attrValue[2]) & 0x07);
  quint16 errorNumber = static_cast<quint8>(attrValue[3]);
```
- **触发条件**：远端 TURN 服务器或伪造 UDP 包返回匹配事务 ID 的 `0x0111` 错误响应，且其中 `STUN_ATTR_ERROR_CODE` 属性长度 `attrLength < 4`。
- **后果**：`attrValue[2]`、`attrValue[3]` 越界访问导致断言崩溃或内存越界读。
- **建议修法**：改为 `if (attrType == STUN_ATTR_ERROR_CODE && attrLength >= 4)`。

---

### 🔴-9. `S_C_UPLOADRESULT` 与 `S_C_CHECKMAPCRC` UDP 处理器未限定定长 C 字符串长度
- **位置**：`managers/NetworkManager.cpp:3947-3953`、`4301-4305`
- **代码片段**：
```cpp
// NetworkManager.cpp:3947-3953
case S_C_UPLOADRESULT: {
  if (header->payloadLen >= sizeof(SCUploadResultPacket)) {
    const SCUploadResultPacket *packet =
        reinterpret_cast<SCUploadResultPacket *>(payload);
    QString fname = QString::fromUtf8(packet->fileName).trimmed();
    QString crc = QString::fromUtf8(packet->crcHex).trimmed();

// NetworkManager.cpp:4301-4305
void NetworkManager::handleCheckMapCRCResponse(const SCCheckMapCRCPacket *packet) {
  const QString logFile = "map_crc";
  QString crcHex = QString::fromUtf8(packet->crcHex).trimmed();
```
- **触发条件**：服务端返回 `fileName[64]` 或 `crcHex[10]` 填满非 `\0` 字节（且后续字段非零）的 UDP 响应包。
- **后果**：`QString::fromUtf8(const char*)` 内部无界 `strlen`，越过结构体及 `QByteArray` 堆尾导致越界读或崩溃。
- **建议修法**：统一改为 `QString::fromUtf8(buf, int(strnlen(buf, sizeof(buf))))`，并在 `uploadDebugScripts`（第 9726 行）使用 `crcHex` 拼路径前校验仅含十六进制字符。

---

### 🔴-10. DLL 侧 `writeToSharedMemory` 漏加 `g_ipcBufferMutex`，与 `sendIpcBufferMessage` 并发写同一环形缓冲
- **位置**：`hooker/war3hook_ipc.cpp:146-181`（无锁）vs `1509-1589`（有锁）；调用点 `hooker/war3hook_net.cpp:442, 742, 2236`
- **代码片段**：
```cpp
// hooker/war3hook_ipc.cpp:155-178
volatile LONG *pWriteIdx = isFast ? &g_pSharedData->fast_write_index_d2l : &g_pSharedData->slow_write_index_d2l;
...
LONG current_write = *pWriteIdx;
LONG next_write = (current_write + 1) % MAX_IPC_PACKET_SIZE;
if (next_write == *pReadIdx) { return false; }

MessageSlot &destSlot = pBuffer[current_write];
memcpy(&destSlot, &message, sizeof(MessageSlot));
destSlot.isFast = isFast;
InterlockedExchange(pWriteIdx, next_write);
```
- **触发条件**：`war3hook_net.cpp` 中的 Winsock 钩子调用 `writeToSharedMemory()` 时，与另一 Winsock 线程或 War3 主线程/`gameJassVariableDataThread`/`ipcMessageThread` 中的 `sendIpcBufferMessage()` 并发写入 `fast_buffer_d2l` 或 `slow_buffer_d2l`。
- **后果**：两线程读到相同 `current_write` 并同时 `memcpy` 到同一 `MessageSlot`，造成 IPC 数据撕裂损坏与消息静默丢失。
- **建议修法**：在 `writeToSharedMemory()` 入口加 `std::lock_guard<std::mutex> lock(g_ipcBufferMutex);`，或直接复用 `sendIpcBufferMessage()`。

---

### 🔴-11. `SharedData` 缺少魔数 / 版本 / 结构体大小校验，且双端初始化存在清零竞争
- **位置**：`shared/SharedMemory.h:856-1043`、`hooker/war3hook_ipc.cpp:45-115`、`managers/IpcManager.cpp:109-155`
- **代码片段**：
```cpp
// managers/IpcManager.cpp:109-155
m_hSharedMemory = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(SharedData), SHARED_MEM_NAME);
bool alreadyExists = (GetLastError() == ERROR_ALREADY_EXISTS);
m_pSharedData = (SharedData*)MapViewOfFile(m_hSharedMemory, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedData));
if (!alreadyExists) {
    memset(m_pSharedData, 0, sizeof(SharedData));
    ...
}
```
- **触发条件**：(1) Launcher 与 `war3hook.dll` 编译自不同版本的 `SharedMemory.h`（例如仅同步了 Launcher 未重编 `war3hook.dll`）；(2) 双进程几乎同时初始化，A 刚 `CreateFileMappingW` 尚未完成 `memset`，B 打开已存在映射并开始写入。
- **后果**：版本/布局不一致时静默按错误偏移读写环形索引，引发越界访问；并发初始化时 A 的 `memset` 抹掉 B 已写入的配置和 IPC 槽位。
- **建议修法**：在 `SharedData` 偏移 0 增加 `uint32_t magic; uint32_t version; uint32_t structSize; volatile LONG initReady;`；用命名互斥量（如 `Global\War3Launcher_SharedMemory_InitMutex`）包裹映射与零初始化流程，版本/大小不匹配时显式报错拒连。

---

### 🔴-12. `MessageSlot::size` 未按缓冲区上限截断 + `direct_d2l`/`direct_l2d` 单槽撕裂读 + 清理期 UAF
- **位置**：
  - `size` 未截断：`hooker/war3hook_ipc.cpp:1557-1568`、`managers/IpcManager.cpp:530-544`
  - 单槽竞争：`hooker/war3hook_ipc.cpp:1592-1619`、`managers/IpcManager.cpp:559-596`、`managers/NetworkManager.cpp:6387-6425`
  - 清理期 UAF：`hooker/war3hook_ipc.cpp:122-144`、`managers/IpcManager.cpp:43-82`
- **代码片段**：
```cpp
// hooker/war3hook_ipc.cpp:1559-1564
slot.size = (DWORD)dataSize; // 未截断！
size_t copyLen = (dataSize > sizeof(slot.payload.data)) ? sizeof(slot.payload.data) : dataSize;
memcpy(slot.payload.data, data, copyLen);

// managers/NetworkManager.cpp:6387-6392
LONG directType = InterlockedExchange(&sharedData->direct_type_d2l, MSG_TYPE_EMPTY);
if (directType == MSG_TYPE_EMPTY) { return; }
const char *data = sharedData->direct_d2l; // 清空标志后原地读取，无保护
```
- **触发条件**：(1) 转发超过 2048 字节的包；(2) 启动期多线程连续发送 `sendLaunchProgress()`；(3) 退出清理 `UnmapViewOfFile`/`CloseHandle(m_hIpcEvent)` 时其他线程仍在读写共享内存或 `QWinEventNotifier` 仍处于启用状态。
- **后果**：DLL 侧 `dispatchIpcBufferMessage` 未校验 `slot.size <= MAX_IPC_PACKET_SIZE` 存在越界读风险；单槽通道在清空类型标记后原地读取易读到写端覆盖中的撕裂数据；清理期并发访问触发 Access Violation。
- **建议修法**：超长消息直接拒绝或令 `slot.size = (DWORD)copyLen`，并在 DLL 分发入口校验 `slot.size <= MAX_IPC_PACKET_SIZE`；将进度同步改走 `fast_buffer_d2l` 环形队列；`IpcManager::cleanup()` 中先停用并销毁 `m_eventNotifier`、停止依赖定时器并持锁后再 `UnmapViewOfFile` / `CloseHandle`，DLL 侧先 join 所有工作线程再 `cleanupSharedMemory(true)`。

---

### 🔴-13. `NetworkManager`（`networkThread`）跨线程直接操作 `GameManager`、`RoomManager`、`ReplayManager`
- **位置**：
  - `managers/NetworkManager.cpp:8284` → `managers/GameManager.cpp:71-158`（`cleanup()`）
  - `managers/NetworkManager.cpp:2615, 5517, 5608-5625, 5752-5795, 8341-8345, 8378, 8399, 8918, 8986, 9006` → `managers/RoomManager.cpp:2248, 2288, 2460, 2582, 2678, 2720`
  - `managers/ReplayManager.cpp:2040-2049`（`rememberSessionLocalHero`）
  - 跨线程读取：`managers/IpcManager.cpp:204-222`（`ipcThread` 直接读 `RoomManager` `QString`）
- **代码片段**：
```cpp
// managers/NetworkManager.cpp:8282-8284 (运行在 networkThread)
case MSG_TYPE_CMD_LEAVE: {
    ...
    GameManager::instance().cleanup(); // GameManager 归属 Qt 主线程

// managers/GameManager.cpp:76-85 (无线程校验)
if (m_waitingHeroTimer && m_waitingHeroTimer->isActive()) {
    m_waitingHeroTimer->stop(); // 跨线程停 QTimer
}
m_confirmedPickedHeroIndices.clear(); // 与主线程 QML 并发修改 QSet
```
- **触发条件**：正常离房（`MSG_TYPE_CMD_LEAVE`）、进房、切模式、选人同步时在 `networkThread` 上处理消息。
- **后果**：跨线程调用 `QTimer::stop()` 触发 Qt 线程亲和错误与定时器状态损坏；无锁并发读写 `QString`/`QSet`（如 `m_roomName`、`m_runtimeMode`、`m_sessionLocalHeroName`、`m_confirmedPickedHeroIndices`）可破坏引用计数并崩溃；在工作线程直接发射十余个 QML `NOTIFY` 信号。
- **建议修法**：为 `GameManager::cleanup()`、`RoomManager` 所有非线程安全 setter 以及 `ReplayManager::rememberSessionLocalHero()` 统一添加 `QThread::currentThread() != this->thread()` → `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` 守卫；向 `IpcManager::updateGlobalConfigToSharedMemory()` 传值快照，避免 `ipcThread` 跨线程读 `RoomManager`。

---

### 🔴-14. Hook 侧 `g_uiMap`、`g_panelMap`、`g_textureMap` 无锁跨线程修改 + `shared_lock` 下写 `g_nativeFuncMap`
- **位置**：
  - `hooker/war3hook_ipc.cpp:659-660, 1118-1195, 1225`（`ipcMessageThread` 写 `g_uiMap`/`g_panelMap`）
  - `hooker/war3hook_threads.cpp:2177-2181`（`memoryMonitorThread` 清空 `g_textureMap`）
  - `hooker/war3hook_threads.cpp:14-20`（`nativeFuncThread` 持 `std::shared_lock` 写 `recentCallCount`）
- **代码片段**：
```cpp
// hooker/war3hook_ipc.cpp:1158-1169 (ipcMessageThread，无锁)
if (cat == "inventory" && key == "Enabled")
    g_uiMap[L"EnableModifyInventorySwitch"].isOn = payload->enabled;
...
PanelState &panelState = g_panelMap[g_launchingProgressPanelString];
panelState.visible = true;

// hooker/war3hook_threads.cpp:14-20
std::shared_lock<std::shared_mutex> lock(g_nativeFuncMutex);
for (auto &pair : g_nativeFuncMap) {
    snapshot.push_back(pair.second);
    pair.second.recentCallCount = 0; // 读锁下写入！
}
```
- **触发条件**：游戏渲染期间在 Launcher 切换改键/开关、触发 `MSG_TYPE_START_WAR3_RECIVED`、内存低阈值触发 `g_textureMap.clear()`，或 `nativeFuncThread` 每 30 秒清零计数与其他读线程并发。
- **后果**：`std::map` 并发插入/清空与渲染线程遍历红黑树冲突，直接引发迭代器失效与 Access Violation；`shared_lock` 下写数据构成数据竞争（UB）。
- **建议修法**：为 `g_uiMap`、`g_panelMap`、`g_textureMap` 统一加锁（或改由渲染主线程队列消费更新）；将 `war3hook_threads.cpp:14` 的 `std::shared_lock` 改为 `std::unique_lock`。

---

### 🔴-15. `ProcessHelper::getProcessNameById` 句柄关闭后继续使用并双重 `CloseHandle`
- **位置**：`helpers/ProcessHelper.cpp:167-189`
- **代码片段**：
```cpp
HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, processId);
if (hProcess) {
    ...
    if (QueryFullProcessImageNameW(hProcess, 0, processPath, &pathSize)) {
        CloseHandle(hProcess);
        ...
        return fileInfo.fileName();
    }
    CloseHandle(hProcess); // 已关闭但未置 NULL
}
if (hProcess) {            // 必定进入！使用已关闭句柄
    if (GetModuleFileNameExW(hProcess, NULL, processPath, MAX_PATH)) {
        CloseHandle(hProcess);
        ...
        return fileInfo.fileName();
    }
    CloseHandle(hProcess); // 双重关闭
}
```
- **触发条件**：Toolhelp32 快照未命中目标进程、`OpenProcess` 成功且 `QueryFullProcessImageNameW` 失败。
- **后果**：对已关闭句柄调用 `GetModuleFileNameExW` 并再次 `CloseHandle`；在调试器/Verifier 下直接触发 `STATUS_INVALID_HANDLE` 异常，多线程下可能误关被内核复用的其他线程句柄。
- **建议修法**：使用文件内已有的 `ScopeHandle` RAII 包装 `hProcess`，移除手动 `CloseHandle`。

---

### 🔴-16. `ProcessHelper::getProcessBaseAddressByWinApi` `sizeof` 写错致必现 `HeapAlloc` 泄漏及空函数指针风险
- **位置**：`helpers/ProcessHelper.cpp:542-581`
- **代码片段**：
```cpp
if (hProcess == INVALID_HANDLE_VALUE) { // OpenProcess 失败返回 NULL，未判 NULL
    return baseAddress;
}
hHeap = GetProcessHeap();
dwSize = sizeof(PPROCESS_BASIC_INFORMATION); // 指针大小 4 字节，应为 sizeof(PROCESS_BASIC_INFORMATION)
pbi = (PPROCESS_BASIC_INFORMATION)HeapAlloc(hHeap, HEAP_ZERO_MEMORY, dwSize);
...
NTSTATUS dwStatus = g_pNtQueryInformationProcess(hProcess, ProcessBasicInformation, pbi, dwSize, &dwSizeNeeded);
if (dwStatus >= 0 && dwSize < dwSizeNeeded) { ... } // 失败时 dwStatus < 0，永远不进入
if (dwStatus >= 0) {
    ...
    if (pbi) HeapFree(hHeap, 0, pbi); // 失败路径永不释放！
```
- **触发条件**：每次调用 `ProcessHelper::getProcessBaseAddress()`（精确注入启动游戏 `MainUIFunction.cpp:791` 必经路径）。
- **后果**：`sizeof(PPROCESS_BASIC_INFORMATION)` 仅分配 4 字节，`NtQueryInformationProcess` 必返 `STATUS_INFO_LENGTH_MISMATCH`（`< 0`），导致 `HeapFree` 永不执行（每次调用必泄漏堆内存）且 WinAPI 路径恒失败；若未先初始化 `g_pNtQueryInformationProcess` 还会空指针崩溃。
- **建议修法**：校验 `if (!hProcess || hProcess == INVALID_HANDLE_VALUE)` 及 `getNtQueryInformationProcess()` 非空，改用栈变量 `PROCESS_BASIC_INFORMATION pbi = {};` 与 `sizeof(PROCESS_BASIC_INFORMATION)`，删除 `HeapAlloc`/`HeapFree`。

---

### 🔴-17. 明文密码与账号哈希/SRP 凭证写入磁盘日志（重启日志 + Hook 协议日志）
- **位置**：
  - `helpers/DebugHelper.cpp:580-583`（`recordRestartEvent` 记录完整命令行）、`main.cpp:313-317, 953`、`helpers/ProcessHelper.cpp:79-87`
  - `hooker/war3hook_proto.cpp:511, 1389, 1518, 1721, 2427, 2436, 2850, 2942, 4028, 4056, 4150, 4159, 4168, 4193, 4239, 4248, 4257`
- **代码片段**：
```cpp
// helpers/DebugHelper.cpp:581-583
if (stage == "STARTUP" || stage == "RESTART") {
    entry += "│   └─ Args: " + QCoreApplication::arguments().join(" ") + "\n";
}

// hooker/war3hook_proto.cpp:1388-1389 & 2427 & 4028
std::wstring gPwd = safeReadString(buf, len, offset);
WriteAsyncLogTo(logPath, L"  Password:    %s", gPwd.c_str());
...
WriteAsyncLogTo(logPath, L"  Old Password Hash (旧密码哈希): %s", oldHashStr.c_str());
WriteAsyncLogTo(logPath, L"  Client Password Proof (M1):   %s", m1Str.c_str());
```
- **触发条件**：(1) 使用 `--ai-password <pass>` / `--ai-pass <pass>` 启动或重启 Launcher；(2) 开启异步日志时执行 Battle.net 登录、改密或建房/进加密房。
- **后果**：尽管 `main.cpp:366` 做了脱敏，但 `main.cpp:953` 与重启流程已将明文密码原样写入 `logs/War3launcher_restart.log`（且命令行对本机任意进程可见）；Hook 日志将明文房间密码、20 字节密码哈希及 SRP `M1`/`M2`/salt/verifier 持久化到磁盘，用户反馈日志时即泄露凭证。
- **建议修法**：在 `DebugHelper::recordRestartEvent()` 中脱敏 `--ai-password`/`--ai-pass` 参数值，重启时剔除敏感参数并改用环境变量（读取后立即清空）传递；在 `war3hook_proto.cpp` 中将所有密码、哈希、SRP 证明/盐值统一替换为 `L"<redacted>"`。

---

## 🟠 中等问题（偶发错误 / 泄漏 / 局部风险）

### 🟠-1. `SingleApplication` 命名管道抢注 DoS 及未回收连接泄漏
- **位置**：`SingleApplication.cpp:20-25, 38-74`、`main.cpp:932, 958, 995-998`
- **代码片段**：
```cpp
void SingleApplication::newLocalConnection() {
    DebugHelper::recordTreeLog("single_app", "🔔 收到新实例连接请求，发送 instanceStarted 信号激活主窗口", 0);
    emit instanceStarted(); // 从未调用 m_localServer->nextPendingConnection()
}
```
- **触发条件**：(1) 本机普通进程提前创建 `\\.\pipe\CCBattlePlatform`，Launcher 启动时连接成功即误判已有实例并退出；(2) 重复触发新实例连接超过 30 次（Qt 默认 `maxPendingConnections`）。
- **后果**：非管理员进程可永久阻止管理员 `War3Launcher` 启动；运行中连接未 `nextPendingConnection()` + `deleteLater()` 导致句柄泄漏且第 31 次起激活主窗口失效。
- **建议修法**：在 `newLocalConnection()` 中循环取出并关闭/销毁所有待处理 `QLocalSocket`；单实例判重改在 `ensureAdminRights()` 之后使用带管理员 DACL 的 `Global\` 命名 `CreateMutexW`。

---

### 🟠-2. `QUdpSocket` 使用 `ShareAddress | ReuseAddressHint` 存在本机端口劫持风险
- **位置**：`managers/NetworkManager.cpp:643-645`（`m_gameSocket`）、`685-687`（`m_publicSocket`）
- **代码片段**：
```cpp
if (m_gameSocket->bind(QHostAddress::LocalHost, 0,
                       QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
```
- **触发条件**：Windows 下 `SO_REUSEADDR` 且未启用 `SO_EXCLUSIVEADDRUSE` 时，本机非管理员进程绑定到与 `m_gameSocket` 或 `m_publicSocket` 相同的 IP 与随机端口。
- **后果**：可截获/干扰本地游戏代理及 STUN/TURN 响应 UDP 报文。
- **建议修法**：改用 `QUdpSocket::DontShareAddress` 并在 Windows 下设置 `SO_EXCLUSIVEADDRUSE`。

---

### 🟠-3. TCP `S_C_PONG` 快速路径误用 `return` 导致粘包卡死
- **位置**：`managers/NetworkManager.cpp:3391-3398`
- **代码片段**：
```cpp
if (type == S_C_PONG && pRawHeader->sessionId == 0) {
  m_tcpLastPongTime.store(QDateTime::currentMSecsSinceEpoch());
  m_tcpConsecutiveFailures.store(0);
  ...
  return; // 提前退出 while (m_tcpSocket->bytesAvailable() > 0)
}
```
- **触发条件**：服务端发送 `S_C_PONG` 与下一业务包在同一次 TCP 读取中粘包到达。
- **后果**：`return` 直接跳出接收循环，缓冲区剩余业务包在下次新数据到来前一直停滞不处理。
- **建议修法**：将第 3397 行 `return;` 改为 `continue;`。

---

### 🟠-4. TURN 刷新定时器无符号下溢与有符号溢出 + `RoomManager` 槽位数未校验 + `war3hook_proto` 1 字节越界读
- **位置**：
  - `managers/NetworkManager.cpp:10355-10364`（`m_turnLifetime < 60` 时 `(m_turnLifetime - 60) * 1000u` 下溢）
  - `managers/RoomManager.cpp:1208-1246`（`W3GS_SLOTINFO` 未校验 `payload.size() >= 3 + numSlots * 9`）
  - `hooker/war3hook_proto.cpp:5545-5548`（`len == 5` 时 `READ_U16(4)` 越界读 1 字节）
- **触发条件**：TURN 返回 `lifetime < 60`；房主发截断的 `W3GS_SLOTINFO`（如 `numSlots=255`、仅 3 字节）；`ENABLED_LOG` 下收到 5 字节 `0xF7 0x02` 包。
- **后果**：TURN 刷新定时器因负超时失效；`m_gameSlots` 被填入大量伪造零槽位破坏大厅 UI；日志解析越界读 1 字节。
- **建议修法**：对 `m_turnLifetime` 做下界保护并用 `quint64` 钳位到 `[1000, 3600000]`；在 `handlePlayerSlotInfo` 校验 `numSlots <= 24 && payload.size() >= 3 + numSlots * 9`；将 `if (len > 4)` 改为 `if (len >= 6)`。

---

### 🟠-5. 共享内存：单双向共用自动复位事件 + `pack(1)` 内非对齐原子变量 + 读端索引/载荷缺少边界校验
- **位置**：
  - `shared/SharedMemory.h:12, 837, 998-1028`
  - `managers/IpcManager.cpp:127, 616-661`、`managers/NetworkManager.cpp:9647-9684`
  - `hooker/war3hook_ipc.cpp:62, 564-578, 1010-1063, 1200-1202, 1255-1280`
- **触发条件**：Launcher 与 DLL 双向高频收发 IPC 时，共用同一个 `bManualReset=FALSE` 的 `Global\War3Launcher_L2D_Event`，发送方自身等待线程可能吞掉自己 `SetEvent` 的信号；`SharedData` 处于 `#pragma pack(push, 1)` 且 `volatile LONG` 索引前存在单字节字段导致未 4 字节对齐；读端未校验 `0 <= idx < MAX_IPC_PACKET_SIZE` 及 `slot.size >= sizeof(Payload)`。
- **后果**：Launcher 无轮询兜底，D2L 消息被吞事件后可能延迟滞留；非对齐 `InterlockedExchange` 跨缓存行触发总线锁隐患；异常索引（负数在 C++ `%` 下仍为负）导致环形缓冲区越界读。
- **建议修法**：拆分为 `Global\War3Launcher_L2D_Event` 与 `Global\War3Launcher_D2L_Event` 两个独立事件；将所有 `volatile LONG` 置于自然 4 字节对齐区域；在三处读端统一校验 `0 <= idx < MAX_IPC_PACKET_SIZE` 及各消息载荷 `slot.size` 与字符串 `\0` 边界。

---

### 🟠-6. `RoomManager`/`ClientManager` 构造时 `moveToThread` 顺序颠倒 + Hook/Replay 线程数据竞争
- **位置**：
  - `managers/RoomManager.cpp:49-79`、`managers/ClientManager.cpp:54-67`（先 `moveToThread(mainThread)` 再 `new QTimer(this)` / `new QTcpSocket(this)`）
  - `hooker/war3hook_ipc.cpp:651-656, 1033-1038`、`hooker/war3hook_threads.cpp:886-893, 2077-2079`（`g_pendingSendCommand` 无锁、`g_heroIconScannerRunning` TOCTOU 重复起线程、`g_playerProgressMap.size()` 无锁读）
  - `managers/ReplayManager.h:257`、`managers/ReplayManager.cpp:1615-1639`（非原子 `m_parseGeneration` + `QtConcurrent::run` 捕获裸 `this`）
- **触发条件**：工作线程早于主线程首次访问单例；英雄图标数达阈值时多线程并发触发扫描；快速切换录像目录或解析未结束时退出应用。
- **后果**：子 `QTimer`/`QTcpSocket` 跨线程设父对象失败并滞留在工作线程；重复拉起脱离线程竞争 D3D 纹理；析构时 `QtConcurrent` 回调悬空 `this` 触发 UAF。
- **建议修法**：先创建子 `QObject` 再 `moveToThread(mainThread)`（并在主线程启动期显式初始化单例）；`g_heroIconScannerRunning` 用 `exchange(true)` 防重入；`m_parseGeneration` 改为 `std::atomic<int>` 并用 `QPointer<ReplayManager>` 保护或析构时等待 `QFuture`。

---

### 🟠-7. `CrashWorker` 调试事件文件句柄泄漏 + `HookManager` `HMODULE` 泄漏 + `MainUIFunction` `QProcess` 泄漏
- **位置**：
  - `workers/CrashWorker.cpp:47-106`（未处理 `CREATE_PROCESS_DEBUG_EVENT` / `LOAD_DLL_DEBUG_EVENT`，漏关 `hFile`）
  - `managers/HookManager.cpp:624-642`（`LoadLibraryExW` 后未 `FreeLibrary`）
  - `functions/MainUIFunction.cpp:977, 1048-1066`（`QProcess::FailedToStart` 仅触发 `errorOccurred` 不触发 `finished`，未 `deleteLater()`）
- **触发条件**：每局游戏附加调试监听加载几十个 DLL；调用 `getFunctionAddress()`；延迟注入启动 `War3.exe` 失败。
- **后果**：每局持续泄漏数十个 Win32 文件句柄并锁定 `War3.exe`/DLL 磁盘文件（影响后续版本切换/更新）；`HMODULE` 与 `QProcess` 对象在进程生命周期内持续泄漏。
- **建议修法**：在 `CrashWorker` 中显式关闭 `CreateProcessInfo.hFile` 与 `LoadDll.hFile`；`getFunctionAddress()` 改为计算 RVA 并在返回前 `FreeLibrary(hModule)`；在 `errorOccurred` 回调中捕获 `process` 并在 `FailedToStart` 时调用 `process->deleteLater()`。

---

### 🟠-8. 源码硬编码百度翻译 API 密钥与平台签名密钥
- **位置**：`managers/TranslateManager.h:76-77`、`GlobalConfig.cpp:126-135`
- **代码片段**：
```cpp
// managers/TranslateManager.h:76-77
const QString m_appId = "20260616002632996";
const QString m_appKey = "EJUhHEj6te5ODrtjlSgC";

// GlobalConfig.cpp:126-135
QByteArray GlobalConfig::appSecret() const {
    // 拼接静态签名密钥
```
- **触发条件**：源码及任意已发布客户端二进制中常驻。
- **后果**：静态逆向即可提取百度翻译凭据（导致额度被盗刷）及平台 `appSecret`（可伪造 `NetworkManager`/`RoomManager` 的签名请求）。
- **建议修法**：轮换百度 API 密钥并改由后端代理翻译；平台签名改用登录后服务端下发的每会话临时密钥。

---

### 🟠-9. 明文密码常驻命名共享内存（默认 DACL）及 `DebugConfig.ini`
- **位置**：`managers/IpcManager.cpp:109-116, 250-253`、`managers/AiControlManager.cpp:1950, 1970, 1999`
- **触发条件**：正常登录同步全局配置至共享内存（尽管 `GlobalConfig` 落盘已用 DPAPI 加密，但同步给 DLL 时写入了明文 `m_pSharedData->passWord`）；或本地配置了 `DebugConfig.ini`。
- **后果**：共享内存创建时 `lpAttributes = NULL`，且明文密码在整局会话期间持续驻留内存；`DebugConfig.ini` 存在明文密码落盘风险。
- **建议修法**：为 `CreateFileMappingW` 设置仅限当前用户 SID 的显式 `SECURITY_ATTRIBUTES` DACL；`war3hook.dll` 自动登录消费完毕后立即用 `SecureZeroMemory` 清零共享内存中的 `passWord`。

---

## 🟡 可维护性建议（Top 5）

### 🟡-1. `managers/NetworkManager.cpp`（12,075 行）职责过载 — 建议按 6 模块拆分
当前单个类混杂 8 大子系统（套接字管理、共享内存 IPC 分发、自定义二进制协议编解码、TCP/UDP 收包与 18 个业务响应处理器、斜杠聊天命令路由、心跳状态机、STUN/TURN NAT 穿透、枚举字符串表）。建议保留 `NetworkManager` 作为约 2,000 行的薄门面（维持 QML `Q_INVOKABLE` 兼容），拆出以下 6 个独立单元：

| 拆分目标 | 建议迁出范围（当前行号） | 职责 |
|---|---|---|
| `network/ProtocolCodec.{h,cpp}` | `1548–1700` 及收包验签段 | `preparePacket`、SHA-256/CRC16 验签（消除 TCP/UDP 重复校验）、定长安全字符串读取 `readFixedString<N>` |
| `network/TurnNatClient.{h,cpp}` | `9748–10582`、`11980–12018` | STUN/TURN 分配、HMAC-SHA1、中继地址解析与刷新定时器，通过回调收发数据报 |
| `network/IpcMessageRouter.{h,cpp}` | `901–1300`、`6381–6504`、`8038–9720` | 拆分 1,570 行 `dispatchIpcBufferMessage` 为房间状态 / 选人 BP / 翻译 / 设置渲染 / 协议转发子处理器 |
| `network/ChatCommandRouter.{h,cpp}` | `6629–7736`、`10766–10803`、`11227–11594` | 表驱动斜杠命令分发器与 `/bot`、`/bots` 状态格式化 |
| `network/ServerResponseHandler.{h,cpp}` | `4046–6379` | 拆出 `handleMessageResponse`（~690 行）、`handleErrorResponse`（~365 行）及建房校验回滚状态机 |
| `network/ProtocolStrings.{h,cpp}` | `10888–11225`、`11596–11920` | 无状态枚举转字符串与错误码文案查表 |

### 🟡-2. `managers/SettingsManager.cpp`（5,023 行，111 个 `Q_PROPERTY` / 184 个方法）
- **现状**：同时承担三端配置同步（INI / 注册表 / AppData）、Windows 显示模式枚举（`EnumDisplaySettings` + `QtConcurrent`）、改键方案管理、喊话宏、编码修复、`.lnk` 解析与多语言切换。
- **建议**：拆分为 `ConfigSyncBackend`、`DisplaySettingsStore`、`KeybindSchemeManager`、`ChatShoutStore`，`SettingsManager` 仅作 QML 聚合门面。

### 🟡-3. `hooker/war3hook_overlay.cpp`（7,412 行）与 `war3hook_internal.h`（4,154 行全局状态）
- **现状**：D3D8 / D3D9 / OpenGL / GDI+ 渲染钩子、纹理字体管理、HUD 布局与输入处理全部耦合在单文件，并强依赖 4 千行全局头文件。
- **建议**：按图形后端拆分（`overlay_d3d8.cpp` / `overlay_d3d9.cpp` / `overlay_gl.cpp`），抽离后端无关的 `OverlayState`，减少全局符号暴露。

### 🟡-4. `hooker/war3hook_proto.cpp`（7,211 行）手工偏移解析 + 敏感日志耦合
- **现状**：大量重复的手工偏移读取（`READ_U32`、`while` 找 `\0`）与 `WriteAsyncLogTo` 交织，直接诱发了本次查出的 1 字节越界读与多处密码/哈希明文落盘。
- **建议**：引入统一的带边界检查 `PacketReader` 辅助类，拆分 BNCS 与 W3GS 解析单元，并由 `PacketReader` 集中提供脱敏字段读取接口。

### 🟡-5. `hooker/war3hook_lobby.cpp`（7,163 行）与 `managers/RoomManager.cpp`（3,471 行）
- **现状**：`war3hook_lobby.cpp` 混杂自动登录改密钩子、建房/进房状态机、槽位同步与弹窗拦截；`RoomManager.cpp` 混杂 W3GS TCP 协议、HTTP 战绩/天梯接口与 45 个 QML 属性。
- **建议**：`war3hook_lobby.cpp` 按认证 / 房间状态机 / 弹窗拦截三拆；`RoomManager` 将 HTTP 战绩查询抽离为独立 `PlayerStatsService`，将 W3GS 协议解析抽离为无状态解析器。
