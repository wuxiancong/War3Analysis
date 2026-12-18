# Refactor Grok Batch 1b — 设计说明 (`DESIGN.md`)

- **批次**：War3Bot `src/botmanager.cpp` 按职责拆成四个实现文件，零可见行为变化
- **基线**：`War3Bot main@d672594`
- **不改**：`War3Launcher`、`include/botmanager.h`、`src/client*.cpp`、`src/netmanager.cpp`、`src/matchstatsprovider.cpp`

## 1. 模块划分

| 新文件 | 职责 |
|---|---|
| `src/botmanager_sessions.cpp` | 会话绑定与解绑、房间占用、幽灵 Bot/房间判定与清理、按房间/房主/成员查找 Bot、启动快照查询 |
| `src/botmanager_commands.cpp` | 客户端入口命令、建房前置校验、命令总分发、定时巡检、房间 Ping、客户端过期、命令标记说明 |
| `src/botmanager_events.cpp` | Bot 建连、房间列表、认证、建房、断线、玩家进出、槽位与加载、结算相关事件槽 |
| `src/botmanager_accounts.cpp` | Bot 池销毁与隔离、掉线超时、挂起建房队列、容量保障、账号生成与批量注册 |

`src/botmanager.cpp` 留下构造与析构、初始化与加载、Bot 镜像与状态快照、`setupBotConnections`、核心建房/解散调度、`getClientByRoomOrHost` 和全局清理。拆完 1283 行、39 个成员定义。

## 2. 共享内部符号

没有新建 `src/botmanager_internal.h`，也没有改 `include/botmanager.h`。

- 文件顶部六个 `static const QStringList` 词库只被 `generateUniqueUsername` 使用，整组进入 `botmanager_accounts.cpp`，仍是文件作用域常量。
- 匿名命名空间里的 `takeRoomPasswordFromText` 和 `parseRoomModeAndName` 只被 `proceedWithHostCreation`、`onBotCooldownCheckCompleted` 使用，随命令段进入 `botmanager_commands.cpp`。
- 跨文件调用的都是已经在 `botmanager.h` 里声明的成员，没有在 cpp 之间写 `extern`。

## 3. 头文件

`include/botmanager.h` **零改动**。

每个新 cpp 第一行是 `#include "botmanager.h"`，然后只包含该文件实际用到的项目头、Qt 头和标准库头。`botmanager.cpp` 顶部原有 include，包括 `botconfig.h`、`dbmanager.h`、`logger.h` 和 `windows.h` 条件编译，原样保留。

新文件额外包含的头：

- `botmanager_commands.cpp`、`botmanager_events.cpp`：`matchmanager.h`、`dbmanager.h`
- `botmanager_accounts.cpp`：`matchmanager.h`
- `botmanager_accounts.cpp`：`<QDir>`、`<QFile>`、`<QJsonObject>`、`<QRandomGenerator>`、`<QCoreApplication>`、`<QIODevice>`、`<algorithm>`、`<memory>`
- `botmanager_sessions.cpp` 只包含 `botmanager.h`

`CMakeLists.txt` 已有 `file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp")`，新增 cpp 会被自动收进目标，无需手改 CMake。

## 4. 未搬移项

`Client *BotManager::getClientByRoomOrHost` 位于会话函数中间（基线 1626–1674 行），不在本批名单里，留在 `botmanager.cpp`。

构造、析构、`instance`、线程号、账号文件读取、镜像与快照、`setupBotConnections`、`selectBotAndCreateGame`、`dissolveMatchRoom`、`addBotAndCreateGame`、`cleanup` 以及其他没有点名的成员都留在主文件。

## 5. 疑似 bug（原样保留，未改）

1. **`bindOwner` 的多端冲突**：注释写明先告警、不静默覆盖旧 clientId 的会话。代码确实只打日志，旧 key 上的会话对象还在，但用户名反向索引会被改指到新会话。
2. **`addBotAndCreateGame` 没有登记初始化集合**：`addBot` 会执行 `m_initializingBotIds.insert`，动态扩容这条路径把对应插入注释掉了。依赖该集合的容量和超时逻辑，看不到这条路径创建的 Bot。
3. **认证失败日志带口令**：`onBotAuthenticationFailed` 把传入口令和 Bot 当前口令写进日志做比对。本批只原样搬移，文档不摘录原文。

## 6. 需要审核人实机验证的点

合入后执行。任一项不通过则整批不合入。本批没有启动 bnetd、War3Bot、War3Launcher 或 war3。

- 静态检查：`Check-ProtocolSync.ps1`、`Check-RoomCommandSync.ps1`
- Bot 管理与并发：`Test-Batch1Refactor.ps1`、`Test-Batch2Concurrency.ps1`、`Test-BotPages.ps1`
- 房间与槽位：`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1`、`Test-ReplaceSlot.ps1`、`Test-RoomAccess.ps1`
- 匹配、状态与安全：`Test-StateRefactor.ps1`、`Test-Matchmaking.ps1`、`Test-Party.ps1`、`Test-SessionSecurity.ps1`

重点看：建房与解散、会话绑定与幽灵房清理、房内命令、定时巡检、掉线重连与隔离、账号自动生成后的登录。
