# Grok Batch 1f 设计说明

基线 War3Launcher `main@7eb7b1b`。`managers/NetworkManager.h` 零改动。没有新建 `managers/NetworkManager_p.h`。

## 分组

按原文件段落标记整段搬走，标记注释跟着段走，段内函数顺序不变。没有调整分组。

| 文件 | 段落 |
|---|---|
| `managers/NetworkManager.cpp` | 文件头、`ShopEvents`、`instance()`、`normalizedProbeAddress`、构造与析构，以及初始化、Socket 管理、核心网络功能、二进制协议核心发送逻辑 |
| `managers/NetworkManager_Commands.cpp` | 业务指令实现 |
| `managers/NetworkManager_Receive.cpp` | 接收与处理、响应处理具体实现 |
| `managers/NetworkManager_Timers.cpp` | 定时器与心跳、IPC 复杂逻辑、文件上传、NAT 检测 |
| `managers/NetworkManager_Helpers.cpp` | 辅助函数，含末尾 `ENABLE_TEST_HOOKS` 块 |

`IPC 复杂逻辑` 和 `NAT 检测` 两段只有标记，没有函数，仍随定时器文件搬走。

基线 `NetworkManager.cpp` 没有文件级 `static`，也没有匿名命名空间。跨文件调用的都是 `NetworkManager.h` 里已经声明的成员。函数内的 `static` 局部量跟着原函数走。

## include

每个新文件先写 `#include "../managers/NetworkManager.h"`，其余顺序与 `NetworkManager_Responses.cpp` 相同，也就是原 `NetworkManager.cpp` 的 include 顺序。没有改成字母序，因为现有兄弟文件都保持这个顺序。清单如下，四个新文件相同：

- `"../managers/NetworkManager.h"`
- `"../PerformanceProbe.h"`
- `"../helpers/DebugHelper.h"`
- `"../helpers/FileHelper.h"`
- `"../helpers/KeyboardHelper.h"`
- `"../helpers/ProcessHelper.h"`
- `"../managers/ChatManager.h"`
- `"../managers/ClientManager.h"`
- `"../managers/GameManager.h"`
- `"../managers/IpcManager.h"`
- `"../managers/ReplayManager.h"`
- `"../managers/SettingsManager.h"`
- `"../shared/Timeouts.h"`
- `"../managers/ThreadManager.h"`
- `"../managers/TranslateManager.h"`
- `"../shared/SharedMemory.h"`
- `"../shared/DotaActiveItemAbbrev.h"`
- `"../shared/DotaHeroAbbrev.h"`
- `"../shared/DotaTavernAbbrev.h"`
- `"../monitors/DataMonitor.h"`
- `"../helpers/DotaHeroHelper.h"`
- `<QCoreApplication>`
- `<functional>`
- `<QCryptographicHash>`
- `<QDataStream>`
- `<QDateTime>`
- `<QDir>`
- `<QFileInfo>`
- `<QImage>`
- `<QUrl>`
- `<QElapsedTimer>`
- `<QHostInfo>`
- `<QNetworkDatagram>`
- `<QNetworkInterface>`
- `<QNetworkProxy>`
- `<QPointer>`
- `<QRandomGenerator>`
- `<QRegularExpression>`
- `<QSettings>`
- `<QStandardPaths>`
- `<QThread>`
- `<QtConcurrentRun>`
- `<QtEndian>`
- `<cstddef>`
- `<limits>`
- `<vector>`

`CMakeLists.txt` 只在主程序源列表里、`managers/NetworkManager_Responses.cpp` 下面登记四个新文件。

## 未合并项

- `onTcpReadyRead`、`handleIncomingDatagram` 只随文件搬走，函数内部不拆。
- 协议签名计算只搬不改。

## 没有顺手改的疑点

- `IPC 复杂逻辑`、`NAT 检测` 两段是空标记。
- `handleReportBotInfoResponse` 在响应段里仍是注释掉的旧声明。
- `preparePacket` 和收包路径读取通信密钥并计算签名，这次只搬位置。

## 实机验证清单（由 Claude 执行）

任何一项不过就整批不合入。

- `Scripts\Start-LocalServers.ps1` 起 bnetd 和 War3Bot 后启动 Launcher：注册到 Bot、心跳正常，`War3Launcher\logs` 无心跳超时。
- `Scripts\Start-AiGame.ps1 -Hero cm`：建房、进局、加载进度、选人上报。
- `War3Bot\test\scripts\` 下 `Test-RoomFlow`、`Test-RoomCommands`、`Test-HoldSlot`、`Test-ReadyColor`、`Test-ChatTranslate`、`Test-ChatTranslateSend`。
- 局内聊天 `-bots` 查询（`replyBotStatusQuery` / `pushBotStatusToGameUi`）回出的 Bot 状态文本与改前一致。
