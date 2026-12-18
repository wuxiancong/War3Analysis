# Grok Batch 1g 设计说明

基线 War3Launcher `main@389f164`。`managers/RoomManager.h` 零改动。没有新建 `managers/RoomManager_p.h`。

## 分组

`RoomManager.cpp` 没有段落标记。切点落在方法之间，按任务表的首尾方法名切开。没有调整分组。

| 文件 | 方法 |
|---|---|
| `managers/RoomManager.cpp` | 文件头、`instance`、构造、析构，直到 `onAppQuitCleanup` |
| `managers/RoomManager_Requests.cpp` | `requestPreJoin` … `isRoomInCooldown`，以及 `sendCreateRoomCommand` … `verifyMapCrc` |
| `managers/RoomManager_Receive.cpp` | `onConnected` … `onBotChanged` |
| `managers/RoomManager_Players.cpp` | `onStatsReplyFinished` … `setIsChatPopupVisible`，以及 `logReadyStatesTree` … `onLeaderboardReplyFinished` |
| `managers/RoomManager_State.cpp` | `createSubStateToString` … `expireLaunchProtection` |
| `managers/RoomManager_Properties.cpp` | `setIsCreating` … `lastRoomName` |

请求和玩家两段在原文件里不相邻，搬进同一个新文件时仍按原文件中的先后顺序排列。

基线没有文件级 `static`、匿名命名空间或条件编译块。跨文件调用的都是 `RoomManager.h` 里已经声明的成员。

## include

新文件照抄原文件的 include 块，顺序与原文相同。原文件第一行不是 `RoomManager.h`，任务允许保持原文件写法。原文件把 `../managers/MapManager.h` 写了三次，这次不删。清单：

- `"../functions/MainUIFunction.h"`
- `"../managers/SettingsManager.h"`
- `"../shared/Timeouts.h"`
- `"../managers/NetworkManager.h"`
- `"../managers/VersionManager.h"`
- `"../managers/ThreadManager.h"`
- `"../managers/ClientManager.h"`
- `"../managers/RoomManager.h"`
- `"../managers/ChatManager.h"`
- `"../monitors/GameMonitor.h"`
- `"../helpers/DebugHelper.h"`
- `"../managers/MapManager.h"`
- `"../managers/MapManager.h"`
- `"../managers/IpcManager.h"`
- `"../managers/MapManager.h"`
- `"../managers/GameManager.h"`
- `"../helpers/pinghelper.h"`
- `"../PerformanceProbe.h"`
- `"../MessageType.h"`
- `<QRegularExpression>`
- `<QCoreApplication>`
- `<QSignalBlocker>`
- `<QNetworkProxy>`
- `<QCryptographicHash>`
- `<QJsonDocument>`
- `<QJsonObject>`
- `<QDataStream>`
- `<QJsonArray>`
- `<QUrlQuery>`
- `<QNetworkReply>`
- `<QNetworkRequest>`
- `<QDateTime>`
- `<QSettings>`
- `<QFileInfo>`
- `<QtEndian>`
- `<QDir>`
- `<QTimer>`

`CMakeLists.txt` 只在主程序 `PROJECT_SOURCES` 里、`managers/RoomManager.cpp` 下面登记五个新文件。

## 未合并项

- `onReadyRead`、`transition` 只随文件搬走，函数内部不拆。
- 构造函数里的 `connect` 不抽成 `setupConnections()`。
- `setSendPassword`、`clearPendingRoomSettingsPassword` 只搬位置。

## 没有顺手改的疑点

- 原文件连续三次包含 `MapManager.h`。
- 任务粗量 142 个方法，基线实际定义 155 个。拆分按实际定义走。

## 实机验证清单（由 Claude 执行）

- `War3Bot\test\scripts\` 下 `Test-RoomFlow`、`Test-RoomCommands`、`Test-HoldSlot`、`Test-ReadyColor`、`Test-ChatTranslate`。
- `Scripts\Start-AiGame.ps1 -Hero cm`：建房、倒计时、进局、退出。
- 启动器战绩 / 天梯界面打开一次（`Scripts\Show-LauncherPage.ps1 -Tab stats`），确认排位称号与战绩正常。
