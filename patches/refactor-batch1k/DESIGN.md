# Grok Batch 1k 设计说明

基线 War3Launcher `main@1d562b3`。`managers/NetworkManager.h` 零改动。本批不新建头文件。

## 分组

切点落在函数之间。原文件函数之间没有注释块。

| 文件 | 函数 |
|---|---|
| `managers/NetworkManager_Responses.cpp` | 原 include、`handleRegisterResponse`、`handlePongResponse`、`handleRoomPingResponse`、`handleUpdateProgressResponse`、`handleReportBotInfoResponse` |
| `managers/NetworkManager_Responses_Room.cpp` | `handleCheckMapCRCResponse`、`handlePreJoinRoomResponse`、`handleStartWar3Response`、`handleDesignatedActionReceived`、`handleMapCommandActionReceived`、`handleGamePingListResponse`、`handleReadyListResponse` |
| `managers/NetworkManager_Responses_Message.cpp` | 匿名命名空间、`handleMessageResponse`、`handleCustomUIMessageResponse` |
| `managers/NetworkManager_Responses_Error.cpp` | `handleErrorResponse`、`handleCommandResponse` |

同一新文件里不相邻的原函数，仍按原文件中的先后顺序排列。

## 匿名命名空间

`relayShopEvent` 只被 `handleMessageResponse` 使用，共 9 处。命名空间整块留在 Message 文件，保持匿名。

## include

四个实现文件都带上原文件 1–46 行的全部 `#include`。原 include 没有条件编译，也没有注释掉的代码。拿不准最小集合时全带，避免漏掉 `ShopEvents`、`std::function`、各 Manager 和共享内存头。新文件第一行是 `// 由 NetworkManager_Responses.cpp 按职责切分。函数体保持原样。` 原 include 的第一项仍是 `"../managers/NetworkManager.h"`。

本文件没有 `PERF_FUNCTION()`。

## 翻译

`tr()` 写在 `NetworkManager::` 成员函数里，Qt 的翻译上下文仍是 `NetworkManager`。`lupdate` 之后 `.ts` 里 `<location filename=…>` 会改到新文件名和行号，`<name>NetworkManager</name>` 不变。本批没有改 `translations*/`。

## 未合并项

- `handleMessageResponse` 约 850 行，本批只搬不拆。后续可按消息码拆：商店事件、房间消息、普通提示。
- `handleErrorResponse` 约 460 行，本批只搬不拆。后续可按错误码或房间范围过滤拆。

## 没有顺手改的疑点

- `handlePreJoinRoomResponse`、`handleMessageResponse`、`handleErrorResponse`、`handleCommandResponse` 的 `payloadLen` 参数在函数体内没有使用。
- `handleStartWar3Response` 在 `length < sizeof(SCStartWar3Packet)` 时直接返回，没有打日志。
- `handleGamePingListResponse`、`handleReadyListResponse` 在空 payload 时打日志后返回。

## 实机验证清单（由 Claude 执行）

- 启动 Launcher：向 War3Bot 注册成功、心跳正常（`server_register.log`）、机器人列表刷新（`handleReportBotInfoResponse`）。
- `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1` 全过。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局（`handleStartWar3Response`、进度）。
- 退出 Launcher 一次，没有崩溃转储。
