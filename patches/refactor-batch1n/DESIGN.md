# Grok Batch 1n 设计说明

基线 War3Launcher `main@26889a3`。`managers/NetworkManager.h` 零改动。本批不新建头文件。

## 分组

切点落在函数之间，由函数签名锚点定位，不按行号。`getRegistrationStateString` 的切口落在上一行 `QString` 之前。

| 文件 | 函数 |
|---|---|
| `managers/NetworkManager_Helpers.cpp` | 原 include、47–48 两行注释、`calculateCRC16` … `getLastCustomUIMessageTime`、`onSocketError` … `injectTestGameState` |
| `managers/NetworkManager_Helpers_Strings.cpp` | `getRegistrationStateString` … `botStateToString`、`gameModeToString` … `getErrorMessage` |
| `managers/NetworkManager_Helpers_BotStatus.cpp` | `isLocalOrDebugBotMode` … `replyBotStatusQuery` |

同一新文件里不相邻的原函数，仍按原文件中的先后顺序排列。`#ifdef ENABLE_TEST_HOOKS` … `#endif` 整块留在保留文件，包着 `injectTestGameState`。

## include

三个实现文件都带上原文件 1–46 行的全部 `#include`。原 include 没有条件编译。拿不准最小集合时全带，避免漏掉 `PerformanceProbe.h`、各 Manager、共享内存头和 Qt 头。新文件第一行是 `// 由 NetworkManager_Helpers.cpp 按职责切分。函数体保持原样。` 原 include 的第一项仍是 `"../managers/NetworkManager.h"`。47–48 两行注释只留在保留文件。

本文件没有 `PERF_FUNCTION()`。`tr()` 写在 `NetworkManager::` 成员函数里，Qt 的翻译上下文仍是 `NetworkManager`。本批没有改 `translations*/`。

## 没有顺手改的疑点

- `getRegistrationStateString` 的返回类型单独占一行。
- 各 `*ToString` 用 `switch` 返回文字。后续可改成表驱动，本批只搬不改。
- `getErrorMessage` 用 `tr()` 返回错误码文字，未知码走带占位符的译文。
- `isLocalOrDebugBotMode` 读取运行目录下的调试配置来判断是否处于调试模式。
- `currentServerShortName`、`reportedBotServerLabel`、`buildUiServerLabel` 按选中服务器、机器人上报标签和本地机器人名依次回退。服务器地址与标签里的地址原样搬，文档不列出。
- `getCurrentServerAddress` 直接返回当前服务器地址字符串。

## 实机验证清单（由 Claude 执行）

- 启动 Launcher：注册成功、心跳正常，机器人信息日志（`bot_report_info.log`）里的服务器标签与拆分前一致。
- `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`（房间游戏状态、`commandNeedInRoom`、错误码文字）。
- 局内机器人状态查询：`Scripts\Start-AiGame.ps1 -Hero cm` 进局后用 RemoteControl 触发一次机器人状态回复（`replyBotStatusQuery` / `pushBotStatusToGameUi`），文字与拆分前一致。
- 退出 Launcher 一次，没有崩溃转储。
