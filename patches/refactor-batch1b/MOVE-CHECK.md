# Refactor Grok Batch 1b — 搬移核对 (`MOVE-CHECK.md`)

- **基线**：`War3Bot main@d672594`（`src/botmanager.cpp` 5679 行，129 个 `BotManager::*` 定义）
- **校验脚本**：`tools/verify_batch1b.py`
- **结果**：函数集合、函数体、字符串字面量、预处理守卫、UTF-8 无 BOM 全部通过

## 1. 行数

| 文件 | 行数 | `BotManager::*` 个数 |
|---|---:|---:|
| 基线 `src/botmanager.cpp` | 5679 | 129 |
| 拆分后 `src/botmanager.cpp` | 1283 | 39 |
| `src/botmanager_sessions.cpp` | 921 | 26 |
| `src/botmanager_commands.cpp` | 1534 | 14 |
| `src/botmanager_events.cpp` | 1044 | 30 |
| `src/botmanager_accounts.cpp` | 969 | 20 |

合计仍是 129，无遗漏、无重复。主文件落在任务书估计的 1300 行上下。

## 2. 原行号与搬移清单

行号都是基线 `src/botmanager.cpp` 的 1-based 行号。整段搬走的区段连同夹在中间的原有注释一起搬走。`getClientByRoomOrHost` 夹在会话函数中间，不在名单里，留在 `botmanager.cpp`。

### G1 `src/botmanager_sessions.cpp`

- 1339–1624：`makeSessionKey`、`bindOwner`、`bindMember`、`unbindPlayer`、`unbindRoom`、`renameRoom`、`clearAllSessions`、`syncPlayerStateForRoom`
- 1676–2295：`setControlPort`、`isRoomNameReserved`、`isRoomExist`、`isGhostBot`、`classifyGhostRoom`、`isGhostRoom`、`cleanupGhostBots`、`cleanupGhostRooms`、`cleanupUserGhostSession`、`findBotByRoomName`、`findBotByHostName`、`getBotByBotUserName`、`findBotByMemberClientId`、`findBotByMemberUserName`、`findBotByOwnerClientId`、`findBotByOwnerUserName`、`getClientIdFromSnapshot`、`clearLaunchSnapshot`

1626–1674 的 `getClientByRoomOrHost` 留在 `botmanager.cpp`。

### G2 `src/botmanager_commands.cpp`

- 2297–3034：`handleStartWar3`、`handleReplaceSlot`、`handleDesignatedAction`、`handleHostCommand`、`proceedWithHostCreation`、`onBotProtectionTick`、`onBotLaunchSnapshotCaptured`、`onBotPlayerInRoomCheckCompleted`、`onBotCooldownCheckCompleted`
- 这一段中间的匿名命名空间 `takeRoomPasswordFromText`、`parseRoomModeAndName` 只被建房校验使用，随这段一起搬走
- 4491–5242：`onBotCommandReceived`、`onBotPeriodicCheck`、`onBotRoomPingReceived`、`onBotClientExpired`
- 5658–5679：`commandFlagToString`

### G3 `src/botmanager_events.cpp`

- 3036–3182：`onBotClientSetupCompleted`、`onBotGameListResponse`
- 3610–4489：`onBotAuthenticated`、`onBotAuthenticationFailed`、`onBotAddressAndPortChanged`、`onBotEnteredChat`、`onBotMapLoadSuccess`、`onBotGameCreateSuccess`、`onBotDisconnected`、`onBotGameCancelled`、`onBotGameStarting`、`onBotGameStarted`、`onBotAccountCreated`、`onBotVisualHostLeft`、`onBotSocketError`、`onBotPlayerCountChanged`、`onBotPlayerJoined`、`onBotPlayerLeft`、`onBotHostJoinedGame`、`onBotRoomHostChanged`、`onBotGameCreateFail`、`onBotGamePingsUpdated`、`onBotGameStateChanged`、`onBotReadyStateChanged`、`onBotRejoinRejected`、`onBotPlayerTransitioned`、`onBotProtectionTimeout`、`onBotGameLoadedSelf`、`onBotStartLagFinished`、`onBotDesignatedActionReceived`

### G4 `src/botmanager_accounts.cpp`

- 22–125：文件作用域词库 `s_adjectives`、`s_nouns`、`s_verbs`、`s_wc3names`、`s_suffixes`、`s_prefixes`，连同原来的词库分节注释
- 3184–3608：`pruneDestroyedBotFromPools`、`onBotDestroyed`、`onBotStateChanged`、`dispatchPendingGameRequests`、`isPermanentAuthFailure`、`quarantineBot`、`clearBotQuarantine`、`checkDroppedBotTimeouts`、`noteBotDropped`、`logPoolStatus`、`reconnectingDroppedBotCount`、`ensureIdleBotCapacity`、`rejectPendingGameRequests`、`cancelPendingGameRequest`
- 5244–5656：`randomCase`、`generateRandomPassword`、`toLeetSpeak`、`generateUniqueUsername`、`processNextRegistration`、`createBotAccountFilesIfNotExist`，含原来的 `// === 辅助函数 ===`

词库只被 `generateUniqueUsername` 引用。

## 3. 门禁输出

```text
[Gate 1] BotManager::* set: baseline=129 split=129 missing=0 extra=0 by_file={'botmanager.cpp': 39, 'botmanager_sessions.cpp': 26, 'botmanager_commands.cpp': 14, 'botmanager_events.cpp': 30, 'botmanager_accounts.cpp': 20}
[Gate 2] Body diff lines: 0
[Gate 1] PASS
[Gate 2] PASS (0 unexpected diff lines)
[Gate 3] String literals: baseline=1465 (1224 unique) split=1465 (1224 unique) missing=0 extra=0
[Gate 3] PASS
[Gate 4] Preprocessor guard mismatches: 0
[Gate 4] PASS
[Gate 5] botmanager.cpp: bom=False bytes=59030
[Gate 5] botmanager_sessions.cpp: bom=False bytes=38550
[Gate 5] botmanager_commands.cpp: bom=False bytes=81882
[Gate 5] botmanager_events.cpp: bom=False bytes=55056
[Gate 5] botmanager_accounts.cpp: bom=False bytes=40412
[Gate 5] PASS
[Gate 6] baseline OFF / baseline ON / G2–G4 OFF + 最终 ON: errors=0 warnings=0 new_warning_count=0
[Gate 6] PASS
RESULT: PASS
```

字符串统计跳过 `#include` 行和注释。新文件自己的 include 不计入多重集。业务字符串 1465 个全等。

预处理：没有哪个被搬走的函数定义被 `#ifdef` 包住。`createBotAccountFilesIfNotExist` 函数体内部的 `#ifdef Q_OS_LINUX` 和 `#ifdef APP_SOURCE_DIR` 随函数原样移动，函数起点处的守卫栈拆分前后都是空的。`getCurrentOsThreadId` 体内的 `#if defined(Q_OS_WIN)` 留在 `botmanager.cpp`。

## 4. 逐行等价

129 个 `BotManager::*` 的签名文本与函数体逐行比较，意外差异 0 行。词库常量和匿名命名空间里的两个辅助函数按原文字节复制，没有改写。
