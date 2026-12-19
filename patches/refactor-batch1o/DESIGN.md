# Grok Batch 1o 设计说明

基线 War3Launcher `main@1a15247`。`managers/RoomManager.h` 零改动。本批不新建头文件。新文件名用 `_Events`，避开已有的 `RoomManager_State.cpp`。

## 分组

切点落在函数之间，由函数签名锚点定位，不按行号。锚点是 `RoomManager::handleSlotInfoJoin(`、`RoomManager::sendW3GSPacket(`、`RoomManager::onRoomReadyStatesReceived(`。

| 文件 | 函数 |
|---|---|
| `managers/RoomManager_Receive.cpp` | 原 include、38 行注释、`onConnected` … `processForwardedW3GSPacket`、`sendW3GSPacket` … `onNetworkDisconnected` |
| `managers/RoomManager_Receive_Handlers.cpp` | `handleSlotInfoJoin` … `handleMapCheck` |
| `managers/RoomManager_Receive_Events.cpp` | `onRoomReadyStatesReceived` … `onBotChanged` |

各文件内部保持原相对顺序。切口处的空行归前一段。原文件末尾的 `}` + CRLF + 一个空行跟着进入 Events 文件。

## include

三个实现文件都带上原文件 1–37 行的全部 `#include`。原 include 没有条件编译。`MapManager.h` 在 12、13、15 行重复出现三次，原样保留。拿不准最小集合时全带，避免漏掉 `PerformanceProbe.h`、各 Manager 和 Qt 头。新文件第一行是 `// 由 RoomManager_Receive.cpp 按职责切分。函数体保持原样。` 原 include 的第一项仍是 `"../functions/MainUIFunction.h"`。38 行注释 `// 由 RoomManager.cpp 按方法切分。函数体保持原样。` 只留在保留文件。

`PERF_FUNCTION()`、`QMutexLocker` 和 `tr()` 都写在 `RoomManager::` 成员函数里，位置不变。Qt 的翻译上下文仍是 `RoomManager`。本批没有改 `translations*/`。

## 没有顺手改的疑点

- 原 include 连续三次包含 `../managers/MapManager.h`。
- `processW3GSPacket` 与 `processForwardedW3GSPacket` 各有一套 W3GS `switch`。转发路径多了聊天、载入、倒计时和动作，并带离房守卫。后续可合并分派，本批只搬不改。
- `handleSlotInfoJoin`、`handlePlayerSlotInfo`、`handleIncomingAction`、`handleMapCheck`、`parseRoomChatPacket` 带 `PERF_FUNCTION()`。
- `parsePlayerInfo` 与 `handlePlayerLeft` 用 `QMutexLocker` 护玩家名表。

## 实机验证清单（由 Claude 执行）

- 启动 Launcher：注册成功、心跳正常。
- `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1`（进房、槽位、玩家信息、准备状态、主机指令、离房）。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局（倒计时、载入、动作）。
- 退出 Launcher 一次，没有崩溃转储。
