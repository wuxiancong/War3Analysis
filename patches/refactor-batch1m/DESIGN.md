# Grok Batch 1m 设计说明

基线 War3Launcher `main@b06a5dc`。`managers/NetworkManager.h` 零改动。本批不新建头文件。

## 分组

切点落在函数之间，由函数签名锚点定位，不按行号。原文件函数之间只有空行。

| 文件 | 函数 |
|---|---|
| `managers/NetworkManager_Commands.cpp` | 原 include、47–48 两行注释、`registerToServer`、`unregisterToServer`、`pingServer`、`pingServerByUdp`、`pingServerByTcp`、`recordCommandTiming`、`sendCommandMessage` |
| `managers/NetworkManager_Commands_Room.cpp` | `sendRoomPing`、`setExpectedHostRoomName`、`sendPreJoinRoom`、`sendReplaceSlot`、`sendDesignatedAction`、`sendCheckCRCMessage`、`sendStartWar3` |
| `managers/NetworkManager_Commands_Shop.cpp` | `requestShop`、`rechargeShop`、`buyShopItem`、`useShopItem`、`prepareAvatarUpload`、`enqueueMatch`、`cancelMatch`、`acceptMatch` |
| `managers/NetworkManager_Commands_Game.cpp` | `sendLaunchProgress`、`sendMapLoadProgress`、`sendHeroPickPreview`、`sendHeroPickExecuted`、`launcherRandomChatActionEnabled`、`resolveInGameChatRecipient`、`sendInGameChat`、`sendTranslatedMessage` |

同一新文件里不相邻的原函数，仍按原文件中的先后顺序排列。`#ifdef ENABLED_LAUNCHER_RANDOM_CHAT_ACTION` 留在 `launcherRandomChatActionEnabled` 函数体内，随 Game 文件一起搬。

## include

四个实现文件都带上原文件 1–46 行的全部 `#include`。原 include 没有条件编译。拿不准最小集合时全带，避免漏掉 `PerformanceProbe.h`、各 Manager、共享内存头和 Qt 头。新文件第一行是 `// 由 NetworkManager_Commands.cpp 按职责切分。函数体保持原样。` 原 include 的第一项仍是 `"../managers/NetworkManager.h"`。47–48 两行注释只留在保留文件。

本文件没有 `PERF_FUNCTION()`，也没有 `tr()`。

## 没有顺手改的疑点

- `registerToServer` 在打包前检查注册包字段容量，容量不足时只打日志，流程继续。附近的签名相关代码原样搬到保留文件。
- 各 `send*` 函数重复 `memset`、`qstrncpy`、树状日志和 `sendTcpPacket` / `sendUdpPacket`。本批只搬不改。后续可抽成辅助函数。
- `sendPreJoinRoom` 在对应参数为空时改用房间管理器里保存的值，再写入数据包。
- `sendCheckCRCMessage` 把校验码写入日志。
- `sendLaunchProgress` 与 `sendMapLoadProgress` 的打包字段相近，本批保持两份原函数。

## 实机验证清单（由 Claude 执行）

- 启动 Launcher：注册成功、TCP / UDP 心跳正常。
- `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1`（房间 Ping、预进房、换位、指定动作、CRC、启动 War3）。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局（启动 / 读图进度、选英雄预览与确选）。
- `Test-ChatTranslateSend.ps1`（局内聊天、翻译消息）。
- 退出 Launcher 一次，没有崩溃转储。
