# Refactor Grok Batch 1a — 搬移核对 (`MOVE-CHECK.md`)

- **基线**：`War3Bot main@ab912b7`（`src/client.cpp` 7650 行，212 个 `Client::*` 定义）
- **校验脚本**：`tools/verify_batch1a.py`
- **结果**：函数集合、函数体、字符串字面量、预处理守卫、`commandNeedInRoom` 契约全部通过

## 1. 行数

| 文件 | 行数 | `Client::*` 个数 |
|---|---:|---:|
| 基线 `src/client.cpp` | 7650 | 212 |
| 拆分后 `src/client.cpp` | 3427 | 84 |
| `src/client_match.cpp` | 1338 | 23 |
| `src/client_auth.cpp` | 693 | 15 |
| `src/client_chat.cpp` | 611 | 23 |
| `src/client_room.cpp` | 1684 | 67 |

`getColoredTextByState` 有两个重载，都在 `client_chat.cpp`，所以聊天文件是 23 个定义、22 个名字。合计仍是 212，无遗漏、无重复。

任务书里的「拆完约 2200–2500 行」按当时约 6444 行的粗算。本基线已是 7650 行，只搬走点名的成员后，主文件剩 3427 行。

## 2. 原行号与搬移清单

行号都是基线 `src/client.cpp` 的 1-based 行号。整段搬走的区段连同原有分节注释一起搬走；零散函数只搬走函数体（以及夹在同一组里的空行）。

### F1 `src/client_match.cpp`（6345–7650）

两段相邻分节，中间含匿名命名空间 `normalizeLadderMode` / `isEligibleLadderMode`，以及 `struct Client::MatchSettlementContext`。

- 6345–6715：`getActionPayloadLength`、`categorizeAction`、`getActionName`、`processPlayerActions`、`logParsedPlayerAction`
- 6716–7650：`initPlayerMatchLogs`、`recordPlayerAction`、`saveAllPlayerMatchLogs`、`savePlayerMatchLog`、`cleanupOldMatchLogs`、`isLiveMatchActive`、`currentMatchId`、`currentRoomName`、`matchStartTime`、`liveMatchPlayerPids`、`buildLiveMatchJsonObject`、`updateDotaLiveSyncData`、`settleMatchResult`、`collectMatchPlayerStats`、`calculateAndApplyMatchSettlement`、`broadcastMatchResultPacket`、`logMatchSettlementReport`、`reportMatchSettlementToApi`

### F2 `src/client_auth.cpp`（1823–2492）

- 1823–2202：`sendAuthInfo`、`handleAuthInfo`、`handleAuthCheck`、`sendLoginRequest`、`onSRPStep1Finished`、`onSRPStep2Finished`、`handleSRPLoginResponse`、`createAccount`
- 2203–2238：`calculateBrokenSHA1`、`calculateOldLogonProof`
- 2239–2319：`enterChat`、`requestChannelList`、`joinChannel`、`joinRandomChannel`
- 2320–2492：`parseGameList`

### F3 `src/client_chat.cpp`

颜色常量原在 50–55 行：`COLOR_YELLOW`、`COLOR_GREEN`、`COLOR_BLUE`、`COLOR_RED`、`COLOR_END`、`FONT_SIZE`。引用只出现在聊天函数里（`COLOR_YELLOW` / `COLOR_BLUE` 基线无调用），整组迁入 `client_chat.cpp`。

- `handleChatCommand`
- `sendChatMessage`、`sendPrivateMessageToSelf`、`sendAccessDeniedMessage`、`sendStartConditionFailedMessage`、`relayPlayerMessage`、`livingChatSenderPid`、`broadcastChatMessage`、`broadcastWelcomeMessage`、`broadcastLoadingTimes`
- `sendJoinRoomMessage`、`sendLeaveRoomMessage`
- `getColoredText`、`getColoredTextBySystem`、`getColoredTextByState`（两个重载）、`coloredGreenText`、`coloredBlueText`、`coloredRedText`、`coloredReady`、`coloredUnready`、`stripColorCode`、`extractCommand`

### F4 `src/client_room.cpp`

- 2493–3150 整段：`stopAdv`、`updateRoomSettings`、`updateAdv`、`resetGame`、`cancelGame`、`createGame`、`startGame`、`startGameCountdown`、`abortGame`、`startLoadGame`、`executeStartSequence`、`isLaunching`、`setIsLaunching`、`setIsLocal`、`startProtectionTick`、`restartProtectionTick`、`stopProtectionTick`、`getProtectionRemaining`、`setBotDisplayName`、`setBotFlag`、`setSoloMode`、`setGameCreator`、`setGameState`、`changeGameCreateInfo`
- 其后按原顺序：`broadcastSlotInfo`；`initSlots`、`initSlotsFromMap`、`serializeSlotData`、`getTotalSlots`、`getMaxPlayers`、`getGameSlots`、`getOccupiedSlots`、`swapSlots`、`getSlotIndexByPid`、`getHumanCount`、`findFreePid`、`getPidBySocket`、`getPidByClientId`、`getPidByUserName`、`getPidByClientIdAndUserName`、`getClientIdsInRoom`、`getUserNameBySocket`、`getPlayerNameByPid`；`getCodecBySocket`、`getClientIdByPid`、`getCodecByPid`、`getHostPid`、`isSlotOccupied`、`getSlotInfoString`；`getBotPid`、`getHostName`；`isSoloMode`、`isGameUnderway`、`isEveryoneReadyInGame`、`isStartSequenceLocked`、`isLocal`、`isHostJoined`、`isVisualHostSend`、`isMapCommand`、`isOwner`、`setMatchRoster`、`clearMatchRoster`、`matchSlotIndexFor`、`initBotPlayerData`、`checkAllPlayersLoaded`、`checkStartCondition`、`generatePlayerWhitelist`

同一近似行号区间里**没有**搬走、仍留在 `client.cpp` 的函数：`gameVisibleName`、`playerInfoPacket`、`broadcastRenamedPlayer`、`broadcastPacket`、`sendHandshakeSequence`、`getDotaPlayerNameMap`、`getPlayers`、`captureLaunchSnapshot`。它们不在本批名单里。

`Client::commandNeedInRoom` 与 `Client::commandNeedIsHost` 留在 `src/client.cpp`。

## 3. 门禁输出

```text
[Gate 1] Client::* set: baseline=212 split=212 missing=0 extra=0
         by_file={'client.cpp': 84, 'client_match.cpp': 23, 'client_auth.cpp': 15, 'client_chat.cpp': 23, 'client_room.cpp': 67}
[Gate 2] Body diff lines: 0
[Gate 3] String literals: baseline=1382 (1093 unique) split=1382 (1093 unique) missing=0 extra=0
[Gate 4] Preprocessor guard mismatches: 0
[Gate 5] commandNeedInRoom: in client.cpp=True in other cpp=False
[Gate 5] commandNeedIsHost: in client.cpp=True in other cpp=False
COMMAND_NEED_IN_ROOM SYNC OK (23 commands)
[Gate 5] Check-RoomCommandSync exit=0
RESULT: PASS
```

字符串统计跳过 `#include` 行和注释，与 Batch 6e 的口径一致。新文件必须有自己的 include，若把 include 路径算进字面量，多重集会必然多出头文件名。业务字符串（含 `QStringLiteral` / `QLatin1String` / 普通字面量）1382 个全等。

预处理：基线 `client.cpp` 里唯一的 `#ifdef Q_OS_LINUX` / `#endif` 在 `Client::Client` 体内，没有包住任何函数定义。拆分后每个函数定义处的守卫栈仍为空，该对 `#ifdef` / `#endif` 仍留在 `client.cpp`。

## 4. 逐行等价

212 个 `Client::*` 的签名文本与函数体逐行比较，意外差异 0 行。匿名命名空间里的 `normalizeLadderMode`、`isEligibleLadderMode` 和 `MatchSettlementContext` 的定义随 F1 区段原样复制，没有改写。
