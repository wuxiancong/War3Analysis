# Batch 6p 搬移校验报告（`MOVE-CHECK.md`）

- 任务：Gemini Batch 6p（`P1`：`hooker/war3hook_lobby_list.cpp` 按钩子拆分为 3 个 `.cpp` 文件）
- 基线：`War3Launcher main@1a15247`
- 校验脚本：`D:\Qt\workspace\War3Analysis\patches\refactor-batch6p\tools\verify_batch6p.py`
- 总体结论：**全部 5 项自动化校验 + MSVC / MinGW（含 `__GNUC__` 内联汇编分支）编译 + 干净 `git apply` / 脚本重放均 PASS**

---

## 校验门禁汇总

| 门禁 | 校验项 | 基线 | 拆分后 | 结果 |
|---|---|---:|---:|---|
| Gate 1 | 行多重集（3 个 `.cpp` 合并 vs 基线）+ UTF-8 无 BOM + CRLF | 2,121 行 | 2,131 行（-1 旧标题行，+11 新头注释/两行 `#include`/空行） | **PASS** |
| Gate 2 | 11 段横幅 + 56 个顶层定义逐字节完整（含 10 个 `kHookDesc_*`） | 11 段 / 56 定义 | 11/11 段、56/56 定义逐字节一致 | **PASS** |
| Gate 3 | `dumpbin /symbols` 非 COMDAT 外部定义符号（`/GL-`）+ `kHookDesc_*` 归属 | 33 外部 + 8 活跃 `Static`（另 2 个在 `DISABLED_HOOK` 内） | 33 并集（`dup=0`、`missing=0`、`extra=0`）；8 活跃 `kHookDesc_*` 仅在所属 obj（`core` 4 + `rooms` 4），2 个被守卫项均未错误发射 | **PASS** |
| Gate 4 | 逐行预处理守卫栈 | 2,121 行 | 2,121/2,121 行完全一致（`_host` 内各行均位于 `#ifndef DISABLED_HOOK` 下） | **PASS** |
| Gate 5 | 字符串字面量多重集（含中文、emoji、`├─ │ └─`） | 487（248 unique） | 487（248 unique），零差异 | **PASS** |

---

## 11 段横幅搬移对照表

| # | 横幅段名 | 基线行号 | 目标文件 | 目标行号 |
|---:|---|---:|---|---:|
| 1 | `// GameLobbyNewsInformation Hook 实现` | L6..186 | `war3hook_lobby_list.cpp` | L6..186 |
| 2 | `// GameLobbyHotkeyRebinding Hook 实现` | L187..339 | `war3hook_lobby_list.cpp` | L187..339 |
| 3 | `// GameLobbySendChatMessage Hook 实现` | L340..488 | `war3hook_lobby_list.cpp` | L340..488 |
| 4 | `// GameLobbyEnterCustomGame Hook 实现` | L489..587 | `war3hook_lobby_list.cpp` | L489..587 |
| 5 | `// GameCustomGameJoinMyRoom Hook 实现` | L588..774 | `war3hook_lobby_list_rooms.cpp` | L6..192 |
| 6 | `// GameCustomGameFillMyList Hook 实现` | L775..964 | `war3hook_lobby_list_rooms.cpp` | L193..382 |
| 7 | `// GameGetFirstVisibleIndex Hook 实现` | L965..1194 | `war3hook_lobby_list_rooms.cpp` | L383..612 |
| 8 | `// GameNetEventGetAdvListEx Hook 实现` | L1195..1375 | `war3hook_lobby_list_rooms.cpp` | L613..793 |
| 9 | `// GameCustomGameCreateRoom Hook 实现` | L1377..1465 | `war3hook_lobby_list_host.cpp` | L7..95 |
| 10 | `// GameCustomGameEnableHost Hook 实现` | L1466..1916 | `war3hook_lobby_list_host.cpp` | L96..546 |
| 11 | `// CompletedGamesListUpdate Hook 实现` | L1917..2120 | `war3hook_lobby_list_host.cpp` | L547..750 |

---

## 全部 56 个顶层定义搬移对照表

| # | 名称 | 类型 | 基线行号 | 目标文件 | 目标行号 |
|---:|---|---|---:|---|---:|
| 1 | `kHookDesc_GameLobbyNewsInformation` | `static_desc` | L10..34 | `war3hook_lobby_list.cpp` | L10..34 |
| 2 | `hookGameLobbyNewsInformation` | `func` | L36..40 | `war3hook_lobby_list.cpp` | L36..40 |
| 3 | `unhookGameLobbyNewsInformation` | `func` | L42..46 | `war3hook_lobby_list.cpp` | L42..46 |
| 4 | `jumpGameBnetChatUI_EnterGame` | `func` (naked) | L49..54 | `war3hook_lobby_list.cpp` | L49..54 |
| 5 | `jumpWhenCallGameLobbyNewsInformation` | `func` (naked) | L55..80 | `war3hook_lobby_list.cpp` | L55..80 |
| 6 | `doSomeThingsBeforeCallGameLobbyNewsInformation` | `func` | L125..185 | `war3hook_lobby_list.cpp` | L125..185 |
| 7 | `kHookDesc_GameLobbyHotkeyRebinding` | `static_desc` | L191..215 | `war3hook_lobby_list.cpp` | L191..215 |
| 8 | `hookGameLobbyHotkeyRebinding` | `func` | L217..221 | `war3hook_lobby_list.cpp` | L217..221 |
| 9 | `unhookGameLobbyHotkeyRebinding` | `func` | L223..227 | `war3hook_lobby_list.cpp` | L223..227 |
| 10 | `jumpWhenCallGameLobbyHotkeyRebinding` | `func` (naked) | L230..246 | `war3hook_lobby_list.cpp` | L230..246 |
| 11 | `doSomeThingsBeforeCallGameLobbyHotkeyRebinding` | `func` | L272..338 | `war3hook_lobby_list.cpp` | L272..338 |
| 12 | `kHookDesc_GameLobbySendChatMessage` | `static_desc` | L344..368 | `war3hook_lobby_list.cpp` | L344..368 |
| 13 | `hookGameLobbySendChatMessage` | `func` | L370..374 | `war3hook_lobby_list.cpp` | L370..374 |
| 14 | `unhookGameLobbySendChatMessage` | `func` | L376..380 | `war3hook_lobby_list.cpp` | L376..380 |
| 15 | `jumpWhenCallGameLobbySendChatMessage` | `func` (naked) | L383..407 | `war3hook_lobby_list.cpp` | L383..407 |
| 16 | `doSomeThingsBeforeCallGameLobbySendChatMessage` | `func` | L443..487 | `war3hook_lobby_list.cpp` | L443..487 |
| 17 | `kHookDesc_GameLobbyEnterCustomGame` | `static_desc` | L493..517 | `war3hook_lobby_list.cpp` | L493..517 |
| 18 | `hookGameLobbyEnterCustomGame` | `func` | L519..523 | `war3hook_lobby_list.cpp` | L519..523 |
| 19 | `unhookGameLobbyEnterCustomGame` | `func` | L525..529 | `war3hook_lobby_list.cpp` | L525..529 |
| 20 | `jumpWhenCallGameLobbyEnterCustomGame` | `func` (naked) | L532..548 | `war3hook_lobby_list.cpp` | L532..548 |
| 21 | `doSomeThingsBeforeCallGameLobbyEnterCustomGame` | `func` | L574..586 | `war3hook_lobby_list.cpp` | L574..586 |
| 22 | `kHookDesc_GameCustomGameJoinMyRoom` | `static_desc` | L592..616 | `war3hook_lobby_list_rooms.cpp` | L10..34 |
| 23 | `hookGameCustomGameJoinMyRoom` | `func` | L618..622 | `war3hook_lobby_list_rooms.cpp` | L36..40 |
| 24 | `unhookGameCustomGameJoinMyRoom` | `func` | L624..628 | `war3hook_lobby_list_rooms.cpp` | L42..46 |
| 25 | `jumpWhenCallGameCustomGameJoinMyRoom` | `func` (naked) | L631..649 | `war3hook_lobby_list_rooms.cpp` | L49..67 |
| 26 | `doSomeThingsBeforeCallGameCustomGameJoinMyRoom` | `func` | L675..773 | `war3hook_lobby_list_rooms.cpp` | L93..191 |
| 27 | `kHookDesc_GameCustomGameFillMyList` | `static_desc` | L779..803 | `war3hook_lobby_list_rooms.cpp` | L197..221 |
| 28 | `hookGameCustomGameFillMyList` | `func` | L805..809 | `war3hook_lobby_list_rooms.cpp` | L223..227 |
| 29 | `unhookGameCustomGameFillMyList` | `func` | L811..815 | `war3hook_lobby_list_rooms.cpp` | L229..233 |
| 30 | `jumpWhenCallGameCustomGameFillMyList` | `func` (naked) | L818..845 | `war3hook_lobby_list_rooms.cpp` | L236..263 |
| 31 | `doSomeThingsBeforeCallGameCustomGameFillMyList` | `func` | L885..963 | `war3hook_lobby_list_rooms.cpp` | L303..381 |
| 32 | `kHookDesc_GameGetFirstVisibleIndex` | `static_desc` | L969..993 | `war3hook_lobby_list_rooms.cpp` | L387..411 |
| 33 | `hookGameGetFirstVisibleIndex` | `func` | L995..999 | `war3hook_lobby_list_rooms.cpp` | L413..417 |
| 34 | `unhookGameGetFirstVisibleIndex` | `func` | L1001..1005 | `war3hook_lobby_list_rooms.cpp` | L419..423 |
| 35 | `jumpWhenCallGameGetFirstVisibleIndex` | `func` (naked) | L1008..1035 | `war3hook_lobby_list_rooms.cpp` | L426..453 |
| 36 | `doSomeThingsBeforeCallGameGetFirstVisibleIndex` | `func` | L1076..1193 | `war3hook_lobby_list_rooms.cpp` | L494..611 |
| 37 | `kHookDesc_GameNetEventGetAdvListEx` | `static_desc` | L1199..1223 | `war3hook_lobby_list_rooms.cpp` | L617..641 |
| 38 | `hookGameNetEventGetAdvListEx` | `func` | L1225..1229 | `war3hook_lobby_list_rooms.cpp` | L643..647 |
| 39 | `unhookGameNetEventGetAdvListEx` | `func` | L1231..1235 | `war3hook_lobby_list_rooms.cpp` | L649..653 |
| 40 | `jumpWhenCallGameNetEventGetAdvListEx` | `func` (naked) | L1238..1258 | `war3hook_lobby_list_rooms.cpp` | L656..676 |
| 41 | `doSomeThingsBeforeCallGameNetEventGetAdvListEx` | `func` | L1288..1374 | `war3hook_lobby_list_rooms.cpp` | L706..792 |
| 42 | `kHookDesc_GameCustomGameCreateRoom` | `static_desc` (`DISABLED_HOOK`) | L1381..1405 | `war3hook_lobby_list_host.cpp` | L11..35 |
| 43 | `hookGameCustomGameCreateRoom` | `func` (`DISABLED_HOOK`) | L1407..1411 | `war3hook_lobby_list_host.cpp` | L37..41 |
| 44 | `unhookGameCustomGameCreateRoom` | `func` (`DISABLED_HOOK`) | L1413..1417 | `war3hook_lobby_list_host.cpp` | L43..47 |
| 45 | `jumpWhenCallGameCustomGameCreateRoom` | `func` (naked, `DISABLED_HOOK`) | L1420..1435 | `war3hook_lobby_list_host.cpp` | L50..65 |
| 46 | `doSomeThingsBeforeCallGameCustomGameCreateRoom` | `func` (`DISABLED_HOOK`) | L1460..1464 | `war3hook_lobby_list_host.cpp` | L90..94 |
| 47 | `kHookDesc_GameCustomGameEnableHost` | `static_desc` (`DISABLED_HOOK`) | L1470..1494 | `war3hook_lobby_list_host.cpp` | L100..124 |
| 48 | `hookGameCustomGameEnableHost` | `func` (`DISABLED_HOOK`) | L1496..1500 | `war3hook_lobby_list_host.cpp` | L126..130 |
| 49 | `unhookGameCustomGameEnableHost` | `func` (`DISABLED_HOOK`) | L1502..1506 | `war3hook_lobby_list_host.cpp` | L132..136 |
| 50 | `jumpWhenCallGameCustomGameEnableHost` | `func` (naked, `DISABLED_HOOK`) | L1509..1526 | `war3hook_lobby_list_host.cpp` | L139..156 |
| 51 | `doSomeThingsBeforeCallGameCustomGameEnableHost` | `func` (`DISABLED_HOOK`) | L1553..1915 | `war3hook_lobby_list_host.cpp` | L183..545 |
| 52 | `hookCompletedGamesListUpdate` | `func` (`DISABLED_HOOK`) | L1921..1977 | `war3hook_lobby_list_host.cpp` | L551..607 |
| 53 | `unhookCompletedGamesListUpdate` | `func` (`DISABLED_HOOK`) | L1979..1983 | `war3hook_lobby_list_host.cpp` | L609..613 |
| 54 | `jumpWhenCallCompletedGamesListUpdate` | `func` (naked, `DISABLED_FAST` 分支 1) | L1988..2016 | `war3hook_lobby_list_host.cpp` | L618..646 |
| 55 | `jumpWhenCallCompletedGamesListUpdate` | `func` (naked, `DISABLED_FAST` 分支 2) | L2057..2069 | `war3hook_lobby_list_host.cpp` | L687..699 |
| 56 | `doSomeThingsBeforeJumpCompletedGamesListUpdate` | `func` (`DISABLED_HOOK`) | L2091..2120 | `war3hook_lobby_list_host.cpp` | L721..750 |
