# Grok Batch 1j 设计说明

基线 War3Launcher `main@2411da0`。`managers/ClientManager.h` 零改动。

## 分组

切点落在方法之间。每个方法连同正上方紧贴的注释块一起搬。BNFTP 横幅跟在 `beginAccountAuthentication` 之后、`requestBnetFileTime` 之前，随 `requestBnetFileTime` 进入 Bnftp 文件。

| 文件 | 方法 |
|---|---|
| `managers/ClientManager.cpp` | 原 include、`instance`、构造、析构、`cleanup`、`applyDirectConnectForLocalHost`、`login`、`logout`、`registerAccount`、`setEmail` … `onReadyRead`、`sendPacket`、`processBNCSPacket`、`processForwardedBNCSPacket` |
| `managers/ClientManager_Rooms.cpp` | `displayedBotServerName`、`makeRoomKey`、`refreshAllRoomPings`、`setAutoRefresh` … `requestGameList`、`onBotInfosUpdated`、`onRoomPongReceived`、`publishGameList` … `handleGameList`、`decodeStatString`、`extractModeFromName`、`parseStatus`、`statusToString` |
| `managers/ClientManager_Chat.cpp` | `createChatCommandPacket`、`handleChatEvent` … `joinChannel` |
| `managers/ClientManager_Auth.cpp` | `handleAuthInfo` … `beginAccountAuthentication`、`checkRevisionFlat`、`extractMPQNumber` |
| `managers/ClientManager_Bnftp.cpp` | `handleGetIconData`、`handleGetFileTime`、BNFTP 横幅、`requestBnetFileTime` … `startBnftpDownload` |

同一新文件里不相邻的原方法，仍按原文件中的先后顺序排列。

## 跨文件共享

`applyDirectConnectForLocalHost` 去掉 `static`，声明放在 `managers/ClientManager_internal.h`：

- `#pragma once`
- `QString`、`QTcpSocket` 前置声明
- 一个函数声明

全仓库检索后，这个名字只在 `ClientManager.cpp` 定义。保留文件与 `ClientManager_Bnftp.cpp` 包含新头。`displayedBotServerName` 保持 `static`，只留在 Rooms 文件。

## include 与性能宏

四个新文件都带上原文件 1–36 行里的全部 `#include`，以及那段已经注释掉的 `ENABLE_PERFORMANCE_MONITOR` 块，块内一行未改。原因是挑最小集合容易漏掉 `PERF_FUNCTION()` / `PERF_PARAMETER()`：Rooms 文件的 `requestGameList`、`onBotInfosUpdated`、`publishGameList`、`handleGameList`，以及 Auth 文件的 `checkRevisionFlat` 都用到这些宏。实际宏来自 `PerformanceProbe.h`；`BUILD_PERFORMANCE_ANALYSIS=ON` 时还会定义 `ENABLE_PERFORMANCE_MONITOR`。

新文件第一行是 `// 由 ClientManager.cpp 按职责切分。函数体保持原样。` 原 include 的第一项仍是 `"../managers/SettingsManager.h"`。

## 翻译

`tr()` 写在 `ClientManager::` 成员函数里，Qt 的翻译上下文仍是 `ClientManager`。`lupdate` 之后 `.ts` 里 `<location filename=…>` 会改到新文件名和行号，`<name>ClientManager</name>` 不变。本批没有改 `translations*/`。

## 文件末尾换行

基线 `ClientManager.cpp` 最后一行 `}` 后面没有换行。该行属于 `statusToString`，拆分后留在 `ClientManager_Rooms.cpp` 末尾，同样不加换行。其余新文件按常规以 CRLF 结束。

## 未合并项

- `handleGameList` 约 420 行，本批只搬不拆。后续若要拆，可按截断校验、房间计数、单条房间解析、过滤与发布来切。
- `checkRevisionFlat`、`extractMPQNumber` 在 Launcher 里只有声明和定义，没有调用者。War3Bot 里有同名的 C 接口，签名不同，不是这两个成员函数的调用点。
- `handleGameList` 里 `data.startsWith("\xFF\x09")`、按 `count` 循环读字段，属于原有解析逻辑，本批不改。

## 没有顺手改的疑点

- 任务粗量约 57 个成员函数，基线实际定义 59 个（含构造与析构）。拆分按实际定义走。
- 原文件最后没有换行，按原样留在 Rooms 文件。

## 实机验证清单（由 Claude 执行）

- 启动 Launcher 自动登录本地 bnetd：`ClientManager` 日志里认证流程走完并进入聊天。
- 房间页出现房间列表、各房间 Ping 有值（`Test-RoomFlow.ps1`）；`Test-RoomCommands.ps1` 全过。
- 大厅聊天收发一句（`Test-ChatTranslateSend.ps1` 或 RemoteControl `say`）。
- BNFTP：日志里 `bncache.dat` / 图标文件检查走完，没有下载失败。
- 退出 Launcher 一次，没有崩溃转储。
