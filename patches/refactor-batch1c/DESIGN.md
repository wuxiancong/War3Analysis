# Refactor Grok Batch 1c — 设计说明 (`DESIGN.md`)

- **批次**：War3Bot `src/netmanager.cpp` 按职责拆成三个实现文件，零可见行为变化
- **基线**：`War3Bot main@7c736e5`
- **不改**：`War3Launcher`、`include/netmanager.h`、`src/client*.cpp`、`src/botmanager*.cpp`

## 1. 模块划分

| 新文件 | 职责 |
|---|---|
| `src/netmanager_handlers.cpp` | 注册与注销、心跳、房间 Ping、进房与开局、加载进度、顶位、指定动作、翻译、命令、硬件封禁、地图 CRC 校验与上传、自定义 TCP 业务分发 |
| `src/netmanager_send.cpp` | 业务出站消息封装、地图指令与战报转发、错误与公告、房间 Pong / Ping / 准备状态、上传结果、商城状态下发 |
| `src/netmanager_sessions.cpp` | 在线玩家查询与状态机、建房互斥、定时清理与 CRC 统计、踢人、Presence 同步、地址与文件名工具、枚举转字符串 |

`src/netmanager.cpp` 留下构造与析构、数据库建表、服务器启停、Socket 与 Timer、底层 UDP/TCP 收发、协议识别、TCP 连接生命周期，以及 `getAppSecret`、`isRunning`。拆完 1320 行、21 个成员定义。

## 2. 共享内部符号

没有新建 `src/netmanager_internal.h`，也没有改 `include/netmanager.h`。

基线 `netmanager.cpp` 没有文件作用域的 `static` 辅助函数或匿名命名空间。跨文件调用的都是已经在 `netmanager.h` 里声明的成员。

## 3. 头文件

`include/netmanager.h` **零改动**。

每个新 cpp 第一行是 `#include "netmanager.h"`，然后只包含该文件实际用到的项目头、Qt 头和标准库头。`netmanager.cpp` 顶部原有 include，包括 `platformcodec.h`、`calculate.h` 和 `winsock2.h` 条件编译，原样保留。

新文件额外包含的头：

- `netmanager_handlers.cpp`：`dbmanager.h`、`botmanager.h`、`matchmanager.h`、`logger.h`，以及 `<QDir>`、`<QFile>`、`<QFileInfo>`、`<QDateTime>`、`<QDataStream>`、`<QRandomGenerator>`、`<QIODevice>`、`<chrono>`、`<cstring>`
- `netmanager_send.cpp`：`dbmanager.h`、`bot.h`、`logger.h`、`<QJsonDocument>`、`<cstring>`。`sendAllReportBotInfos` 调用 `Bot::botStateToString`，拆出去之后这个翻译单元不再经过 `botmanager.h`，所以直接包含 `bot.h`
- `netmanager_sessions.cpp`：`dbmanager.h`、`war3map.h`、`logger.h`、`<QDir>`、`<QFileInfo>`、`<QDateTime>`、`<QMetaEnum>`、`<cstring>`。`socketErrorToString` 使用 `QMetaEnum::fromType`，原文件靠别的头间接看见完整定义，新文件改为直接包含 `<QMetaEnum>`

`CMakeLists.txt` 已有 `file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp")`，新增 cpp 会被自动收进目标，无需手改 CMake。

## 4. 未搬移项

夹在入站处理中间、但不在本批名单里的函数留在 `netmanager.cpp`：

- `identifyTcpProtocol`、`onTcpReadyRead`
- `onNewTcpConnection`、`onTcpDisconnected`
- `getAppSecret`、`isRunning`

构造、析构、`instance`、`setupDatabase`、服务器启停、底层 `sendUdpPacket` / `sendTcpPacket` / `onNetSendTcpPacket`、`onUDPReadyRead`、`handleIncomingDatagram` 也留在主文件。

## 5. 疑似 bug（原样保留，未改）

1. **`getAppSecret` 使用源码内置常量**。函数留在 `netmanager.cpp`，本批只原样保留，文档不摘录原文。
2. **账号表保存可还原口令**。`setupDatabase` 的建表语句里有一列专门存放可还原的口令，注释写明用于 PvPGN 注册。该函数留在主文件，SQL 未改，本文不摘录语句。
3. **`lockPlayerCreating` 的自愈注释与代码不一致**。注释写明玩家处于房间或对局、但实际已无房间时应允许自愈；当前实现只要状态是这两种之一就直接拒绝，不看房间名是否为空。

## 6. 需要审核人实机验证的点

合入后执行。任一项不通过则整批不合入。本批没有启动 bnetd、War3Bot、War3Launcher 或 war3。

- 静态检查：`Check-ProtocolSync.ps1`、`Check-RoomCommandSync.ps1`
- 协议与安全：`Test-SessionSecurity.ps1`、`Test-MapCrcUpload.ps1`
- 房间与槽位：`Test-RoomFlow.ps1`、`Test-RoomAccess.ps1`、`Test-ReplaceSlot.ps1`、`Test-ReadyColor.ps1`
- 匹配、商城与翻译：`Test-Matchmaking.ps1`、`Test-Party.ps1`、`Test-ShopSync.ps1`、`Test-ChatTranslate.ps1`、`Test-ChatTranslateSend.ps1`、`Test-Batch3b.ps1`

重点看：注册与心跳、进房口令校验、地图 CRC 上传、房内命令与顶位、出站公告、商城状态、在线清理与踢人。
