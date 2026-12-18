# Refactor Grok Batch 1c — 搬移核对 (`MOVE-CHECK.md`)

- **基线**：`War3Bot main@7c736e5`（`src/netmanager.cpp` 4427 行，94 个 `NetManager::*` 定义）
- **校验脚本**：`tools/verify_batch1c.py`
- **结果**：函数集合、函数体、字符串字面量、预处理守卫、UTF-8 无 BOM 全部通过

## 1. 行数

| 文件 | 行数 | `NetManager::*` 个数 |
|---|---:|---:|
| 基线 `src/netmanager.cpp` | 4427 | 94 |
| 拆分后 `src/netmanager.cpp` | 1320 | 21 |
| `src/netmanager_handlers.cpp` | 1564 | 18 |
| `src/netmanager_send.cpp` | 778 | 27 |
| `src/netmanager_sessions.cpp` | 841 | 28 |

`cleanAddress` 有两个重载，都在 `netmanager_sessions.cpp`。合计仍是 94，无遗漏、无重复。主文件落在任务书估计的 1200–1350 行区间内。

## 2. 原行号与搬移清单

行号都是基线 `src/netmanager.cpp` 的 1-based 行号。整段搬走的区段连同夹在中间的原有分节注释一起搬走。`identifyTcpProtocol`、`onTcpReadyRead`、`onNewTcpConnection`、`onTcpDisconnected` 夹在入站函数中间，不在名单里，留在 `netmanager.cpp`。`getAppSecret` 与 `isRunning` 也留在主文件。

### H1 `src/netmanager_handlers.cpp`

- 1084–2164：`handleRegister`、`handleUnregister`、`updateSessionState`、`handleTcpPing`、`handleUdpPing`、`handleRoomPing`、`handlePreJoinRoom`、`handleStartWar3`、`handleUpdateProgressResponse`、`handleReplaceSlot`、`handleDesignatedAction`、`handleTranslatedMessage`、`handleCommand`、`hardwareBan`、`handleCheckMapCRC`，含原来的「具体业务处理器」分节注释
- 2276–2728：`handleTcpUploadMessage`、`updatePlayerCrcRecord`、`handleTcpCustomMessage`

### H2 `src/netmanager_send.cpp`

- 2853–3583：`sendTcpPayload`、`sendCustomUIMessage`、`onNetSendCustomUIMessage`、`sendEnterRoomCommand`、`sendUpdateProgress`、`sendMapAutoCommandToHost`、`sendMapAutoCommandToMember`、`sendDesignatedActionReceived`、`sendReceivedMapCommand`、`onNetSendReceivedMapCommand`、`resolveReportServerName`、`sendReportBotInfo`、`onNetRequestReportBotInfo`、`sendAllReportBotInfos`、`sendRetryCommand`、`sendStartWar3`、`onNetSendStartWar3`、`sendMessageToClient`、`sendError`、`sendNotice`、`onNetSendMessageToClient`、`sendToClient`、`sendRoomPong`、`sendGamePings`、`sendRoomReadyStates`、`sendUploadResult`
- 4253–4277：`sendShopState`

### H3 `src/netmanager_sessions.cpp`

- 3585–4085：`getPlayerInfoByClientId`、`getPlayerInfoByUserName`、`getPlayerState`、`setPlayerState`、`lockPlayerCreating`、`unlockPlayerCreating`、`onCleanupTimeout`、`onBroadcastTimeout`、`updateMostFrequentCrc`、`cleanupResources`、`cleanupExpiredClients`、`removeClientInternal`、`getOnlinePlayers`、`kickUserIfOnline`、`getHwidByUsername`、`isValidFileName`、`cleanAddress`（两个重载），含原来的玩家管理、定时任务、清理、工具分节注释
- 4091–4251：`dumpRegisterInfo`、`natTypeToString`、`packetTypeToString`、`errorCodeToString`
- 4279–4427：`messageCodeToString`、`socketErrorToString`、`socketStateToString`、`playerStateToString`、`playerStateToUserStatus`、`syncPresenceToDb`

## 3. 门禁输出

```text
[Gate 1] NetManager::* set: baseline=94 split=94 missing=0 extra=0 by_file={'netmanager.cpp': 21, 'netmanager_handlers.cpp': 18, 'netmanager_send.cpp': 27, 'netmanager_sessions.cpp': 28}
[Gate 2] Body diff lines: 0
[Gate 1] PASS
[Gate 2] PASS (0 unexpected diff lines)
[Gate 3] String literals: baseline=1117 (950 unique) split=1117 (950 unique) missing=0 extra=0
[Gate 3] PASS
[Gate 4] Preprocessor guard mismatches: 0
[Gate 4] PASS
[Gate 5] netmanager.cpp: bom=False bytes=59117
[Gate 5] netmanager_handlers.cpp: bom=False bytes=72761
[Gate 5] netmanager_send.cpp: bom=False bytes=33526
[Gate 5] netmanager_sessions.cpp: bom=False bytes=34985
[Gate 5] PASS
[Gate 6] Secret scan: docs_checked=5 hits=0
[Gate 6] PASS
[Gate 7] baseline C:\War3Build\logs6h\baseline-off.log: errors~0 warnings=0
[Gate 7] baseline C:\War3Build\logs6h\baseline-on.log: errors~0 warnings=0
[Gate 7] split C:\War3Build\logs6h\h1-off.log: errors~0 warnings=0
[Gate 7] split C:\War3Build\logs6h\split-rest.log: errors~0 warnings=0
[Gate 7] error_hits=0 new_warning_kinds=0 new_warning_count=0
[Gate 7] PASS
RESULT: PASS
```

字符串统计跳过 `#include` 行和注释。新文件自己的 include 不计入多重集。业务字符串 1117 个全等。

编译门禁对比的是基线 OFF、基线 ON，以及 H1（OFF）和其后 H2、H3、最终 ON 的成功日志。四份日志都是 0 error、0 条 `warning C`。

预处理：没有哪个被搬走的函数定义被 `#ifdef` 包住。`setupSocketOptions` 函数体内部的 `#ifdef Q_OS_WIN` 留在 `netmanager.cpp`。每个函数起点处的守卫栈拆分前后都是空的。

## 4. 逐行等价

94 个 `NetManager::*` 的签名文本与函数体逐行比较，意外差异 0 行。文件里没有需要跨 cpp 共享的文件作用域辅助函数。
