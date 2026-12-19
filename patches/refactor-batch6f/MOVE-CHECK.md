# Refactor Batch 6f — 搬移核对 (`MOVE-CHECK.md`)

- **基线**：`War3Launcher main@58e723c`
  - `hooker/war3hook_lobby.cpp`：6,150 行（含空行），5,127 非空行，34 个钩子段，146 个顶层函数定义
  - `hooker/war3hook_ui.cpp`：5,741 行（含空行），4,724 非空行，30 个钩子段，136 个顶层函数定义
- **校验脚本**：`tools/verify_batch6f.py`
- **结论**：行多重集、64/64 段连续逐字节等价、64/64 段预处理守卫栈、源函数定义、真实 COFF `dumpbin /symbols` 外部符号集合、字符串字面量多重集、UTF-8 无 BOM + CRLF 全部 PASS。

## 1. 拆分前后文件规模对照

### J1 `war3hook_lobby.cpp`

| 文件 | 物理行数（含空行） | 字节数 | 钩子段数 |
|---|---:|---:|---:|
| 基线 `hooker/war3hook_lobby.cpp` | 6,150 | 232,126 | 34 |
| `hooker/war3hook_internal_lobby.h`（新建） | 35 | 1,101 | 共享结构体与声明 |
| `hooker/war3hook_lobby.cpp`（保留） | 2,126 | 76,467 | 14 + 2 个共享辅助实现 |
| `hooker/war3hook_lobby_bnet.cpp`（新建） | 863 | 34,571 | 5 |
| `hooker/war3hook_lobby_ingame.cpp`（新建） | 1,028 | 46,846 | 4 |
| `hooker/war3hook_lobby_list.cpp`（新建） | 2,121 | 75,617 | 11 |

### J2 `war3hook_ui.cpp`

| 文件 | 物理行数（含空行） | 字节数 | 钩子段数 |
|---|---:|---:|---:|
| 基线 `hooker/war3hook_ui.cpp` | 5,741 | 249,899 | 30 |
| `hooker/war3hook_ui.cpp`（保留） | 1,041 | 40,618 | 6 |
| `hooker/war3hook_ui_bnet.cpp`（新建） | 2,269 | 107,969 | 11 |
| `hooker/war3hook_ui_ingame.cpp`（新建） | 1,228 | 51,266 | 6 |
| `hooker/war3hook_ui_mainmenu.cpp`（新建） | 1,218 | 50,473 | 7 |

## 2. 段完整映射表（段名 → 新文件 → 起止行）

### J1（34 / 34 段连续逐字节匹配）

| # | 段名 | 目标文件 | 目标行号 | 基线行号 |
|---:|---|---|---|---|
| 1 | `GameEventDispatchInGame_` | `war3hook_lobby_ingame.cpp` | L6–126 | L149–269 |
| 2 | `GameEnqueuePlayerAction_` | `war3hook_lobby_ingame.cpp` | L127–377 | L270–520 |
| 3 | `GameChatRecipientInGame_` | `war3hook_lobby_ingame.cpp` | L378–648 | L521–791 |
| 4 | `GameBnetLoginEmailPanel_` | `war3hook_lobby_bnet.cpp` | L6–175 | L792–961 |
| 5 | `GameBnetBadPassDialog__` | `war3hook_lobby_bnet.cpp` | L176–524 | L962–1310 |
| 6 | `GameLobbyNewsInformation` | `war3hook_lobby_list.cpp` | L6–186 | L1311–1491 |
| 7 | `GameLobbyHotkeyRebinding` | `war3hook_lobby_list.cpp` | L187–339 | L1492–1644 |
| 8 | `GameLobbySendChatMessage` | `war3hook_lobby_list.cpp` | L340–488 | L1645–1793 |
| 9 | `GameLobbyEnterCustomGame` | `war3hook_lobby_list.cpp` | L489–587 | L1794–1892 |
| 10 | `GameCustomGameJoinMyRoom` | `war3hook_lobby_list.cpp` | L588–774 | L1893–2079 |
| 11 | `GameCustomGameFillMyList` | `war3hook_lobby_list.cpp` | L775–964 | L2080–2269 |
| 12 | `GameGetFirstVisibleIndex` | `war3hook_lobby_list.cpp` | L965–1194 | L2270–2499 |
| 13 | `GameRoom_SendChatMessage` | `war3hook_lobby.cpp` | L120–299 | L2500–2679 |
| 14 | `GameRoomPlayerJoinNotify` | `war3hook_lobby.cpp` | L300–462 | L2680–2842 |
| 15 | `GameRoomPlayerLeftNotify` | `war3hook_lobby.cpp` | L463–573 | L2843–2953 |
| 16 | `GameNetEventSlotInfoJoin` | `war3hook_lobby.cpp` | L574–728 | L2954–3108 |
| 17 | `GameNetEvent__PlayerInfo` | `war3hook_lobby.cpp` | L729–863 | L3109–3243 |
| 18 | `GameNetEventPlayerLoaded` | `war3hook_lobby.cpp` | L864–1000 | L3244–3380 |
| 19 | `GameNetEvent____SlotInfo` | `war3hook_lobby.cpp` | L1001–1099 | L3381–3479 |
| 20 | `GameNetEventCountdownStart` | `war3hook_lobby.cpp` | L1100–1218 | L3480–3598 |
| 21 | `GameNetEventCountdownEnd` | `war3hook_lobby.cpp` | L1219–1354 | L3599–3734 |
| 22 | `GameNetEventInGameAction` | `war3hook_lobby_ingame.cpp` | L649–1028 | L3735–4114 |
| 23 | `GameNetEventGetAdvListEx` | `war3hook_lobby_list.cpp` | L1195–1375 | L4115–4295 |
| 24 | `GameNetEventChatFromHost` | `war3hook_lobby.cpp` | L1355–1592 | L4296–4533 |
| 25 | `GameLogPasswordMixedCase` | `war3hook_lobby_bnet.cpp` | L525–622 | L4534–4631 |
| 26 | `GameRegPasswordMixedCase` | `war3hook_lobby_bnet.cpp` | L623–720 | L4632–4729 |
| 27 | `GameUpdateSlotTextFrames` | `war3hook_lobby.cpp` | L1593–1749 | L4730–4886 |
| 28 | `GameValidateIllegalChars` | `war3hook_lobby_bnet.cpp` | L721–863 | L4887–5029 |
| 29 | `GameCustomGameCreateRoom` | `war3hook_lobby_list.cpp` | L1377–1465 | L5030–5119 |
| 30 | `GameCustomGameEnableHost` | `war3hook_lobby_list.cpp` | L1466–1916 | L5120–5570 |
| 31 | `GameNetEventBroadcasting` | `war3hook_lobby.cpp` | L1751–1878 | L5571–5698 |
| 32 | `GameNetEventCheckMapSize` | `war3hook_lobby.cpp` | L1879–2039 | L5699–5859 |
| 33 | `EnterCriticalSectionWrap` | `war3hook_lobby.cpp` | L2040–2125 | L5860–5945 |
| 34 | `CompletedGamesListUpdate` | `war3hook_lobby_list.cpp` | L1917–2120 | L5946–6150 |

### J2（30 / 30 段连续逐字节匹配）

| # | 段名 | 目标文件 | 目标行号 | 基线行号 |
|---:|---|---|---|---|
| 1 | `GameMainMenuUIInitFrames` | `war3hook_ui_mainmenu.cpp` | L6–255 | L6–255 |
| 2 | `GameMainMenuBnetDisabled` | `war3hook_ui_mainmenu.cpp` | L256–389 | L256–389 |
| 3 | `GameMasterCleanupProcess` | `war3hook_ui.cpp` | L6–146 | L390–530 |
| 4 | `GameWindowDestroyProcess` | `war3hook_ui.cpp` | L147–338 | L531–722 |
| 5 | `GameGlobalConfigFloatGet` | `war3hook_ui.cpp` | L339–522 | L723–906 |
| 6 | `GameGlobalConstStringGet` | `war3hook_ui.cpp` | L523–707 | L907–1091 |
| 7 | `GameElementHitTestResult` | `war3hook_ui.cpp` | L708–869 | L1092–1253 |
| 8 | `GameRoomCountdownTicking` | `war3hook_ui_ingame.cpp` | L6–199 | L1254–1447 |
| 9 | `GameLoadingProgressValue` | `war3hook_ui_ingame.cpp` | L200–563 | L1448–1811 |
| 10 | `GameGlobalFrameDefLookup` | `war3hook_ui.cpp` | L870–1041 | L1812–1983 |
| 11 | `GameMainMenuUIHideFrames` | `war3hook_ui_mainmenu.cpp` | L390–554 | L1984–2148 |
| 12 | `GameMainMenuUIUnregister` | `war3hook_ui_mainmenu.cpp` | L555–773 | L2149–2367 |
| 13 | `GameMainMenuLockingCount` | `war3hook_ui_mainmenu.cpp` | L774–914 | L2368–2508 |
| 14 | `GameMainMenuUIAlphaCheck` | `war3hook_ui_mainmenu.cpp` | L915–1085 | L2509–2679 |
| 15 | `GameBnetMainUIHideFrames` | `war3hook_ui_bnet.cpp` | L6–162 | L2680–2836 |
| 16 | `GameBnetMainUIBackground` | `war3hook_ui_bnet.cpp` | L163–302 | L2837–2976 |
| 17 | `GameBnetChatUIHideFrames` | `war3hook_ui_bnet.cpp` | L303–459 | L2977–3133 |
| 18 | `GameBnetJoinUIHideFrames` | `war3hook_ui_bnet.cpp` | L460–619 | L3134–3293 |
| 19 | `GameBnetLoginUIInitFocus` | `war3hook_ui_bnet.cpp` | L620–889 | L3294–3563 |
| 20 | `GameMainMenuFrameVtable_` | `war3hook_ui_mainmenu.cpp` | L1086–1218 | L3564–3696 |
| 21 | `GameConnectDialogVtable_` | `war3hook_ui_bnet.cpp` | L890–1082 | L3697–3889 |
| 22 | `GameBattleNetMainVtable_` | `war3hook_ui_bnet.cpp` | L1083–1339 | L3890–4146 |
| 23 | `GameBattleNetChatVtable1` | `war3hook_ui_bnet.cpp` | L1340–1559 | L4147–4366 |
| 24 | `GameBattleNetChatVtable2` | `war3hook_ui_bnet.cpp` | L1560–1775 | L4367–4582 |
| 25 | `GameBattleNetJoinVtable_` | `war3hook_ui_bnet.cpp` | L1776–2000 | L4583–4807 |
| 26 | `GameBattleNetRoomVtable_` | `war3hook_ui_bnet.cpp` | L2001–2269 | L4808–5076 |
| 27 | `GamePrimaryGameUIVtable_` | `war3hook_ui_ingame.cpp` | L564–774 | L5077–5287 |
| 28 | `GameChatEditBarUIVtable1` | `war3hook_ui_ingame.cpp` | L775–909 | L5288–5422 |
| 29 | `GameChatEditBarUIVtable2` | `war3hook_ui_ingame.cpp` | L910–1061 | L5423–5574 |
| 30 | `GameCamerasHandleVtable_` | `war3hook_ui_ingame.cpp` | L1062–1228 | L5575–5741 |

## 3. 门禁实跑输出摘要（含真实 COFF `dumpbin /symbols`）

```text
================ J1 war3hook_lobby.cpp ================
[Gate 5] UTF-8 no-BOM + CRLF PASS (5 files)
[Gate 1] Non-empty lines: baseline=5127 split=5146
         Removed (expected): {'namespace {': 1, '} // namespace': 1}
         Extra (expected):   21 lines across 12 unique lines
[Gate 1] PASS
[Gate 2] Segments (34): 34/34 exact match PASS
[Gate 2b] Preprocessor guard stacks: 34/34 exact match PASS
[Gate 3] Source function definitions: 146/146 exact match
[Gate 3b] dumpbin External symbols: baseline=143 split=145 missing=0 extra=2
          + ?installLobbyInlineHook@@YA_NABULobbyInlineHookDesc@@@Z (bool __cdecl installLobbyInlineHook(struct LobbyInlineHookDesc const &))
          + ?uninstallLobbyInlineHook@@YA_NABULobbyInlineHookDesc@@@Z (bool __cdecl uninstallLobbyInlineHook(struct LobbyInlineHookDesc const &))
[Gate 3b] PASS
[Gate 4] String literals: baseline=1212 (550 unique) split=1212 PASS

================ J2 war3hook_ui.cpp ================
[Gate 5] UTF-8 no-BOM + CRLF PASS (4 files)
[Gate 1] Non-empty lines: baseline=4724 split=4733
         Removed (expected): {}
         Extra (expected):   9 lines across 5 unique lines
[Gate 1] PASS
[Gate 2] Segments (30): 30/30 exact match PASS
[Gate 2b] Preprocessor guard stacks: 30/30 exact match PASS
[Gate 3] Source function definitions: 136/136 exact match
[Gate 3b] dumpbin External symbols: baseline=154 split=154 missing=0 extra=0
[Gate 3b] PASS
[Gate 4] String literals: baseline=1238 (428 unique) split=1238 PASS
RESULT: PASS
```

说明：`War3Hook` 生产构建默认启用 `/GL`（LTCG），生成的 `.obj` 为 `ANONYMOUS OBJECT` 无法直接被 `dumpbin /symbols` 列出节符号；本批专门用相同编译宏 + `/GL-` 生成真实 COFF `.obj` 后执行 `dumpbin /symbols` 对比，验证了全部 143 / 154 个外部符号 100% 精确守恒。
