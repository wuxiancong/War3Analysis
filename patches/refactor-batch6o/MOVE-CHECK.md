# Batch 6o 搬移校验报告（`MOVE-CHECK.md`）

- 任务：Gemini Refactor Batch 6o（`O1`：`hooker/war3hook_ui_bnet.cpp` 按战网界面拆分为 4 个 `.cpp` 文件）
- 基线：`War3Launcher main@4c7e4bd`
- 校验脚本：`D:\Qt\workspace\War3Analysis\patches\refactor-batch6o\tools\verify_batch6o.py`
- 总体结论：**全部 5 项自动化校验 + MSVC / MinGW（含 `__GNUC__` 内联汇编分支）编译 + 干净 `git apply` / 脚本重放均 PASS**

> [!NOTE]
> 任务书统计普通函数 40 个（39 非 `static` + 1 `static`），另加 14 个 `#if defined(_MSC_VER)` / `#elif defined(__GNUC__)` 的 naked `jump*` 跳板函数与 1 个 `static` 状态变量 `s_gameBattleNetRoomRenderFrameIsMethod`，本校验覆盖全部 **55** 个顶层定义（53 个非 `static` 外部符号 + 2 个 `static`）及全部 **11** 个完整横幅段（含双编译器内联汇编分支）。

---

## 校验门禁汇总

| 门禁 | 校验项 | 基线 | 拆分后 | 结果 |
|---|---|---:|---:|---|
| Gate 1 | 行多重集（4 个 `.cpp` 合并 vs 基线）+ UTF-8 无 BOM + CRLF | 2,269 行 | 2,284 行（-1 旧标题行，+16 新头注释/`#include`/空行） | **PASS** |
| Gate 2 | 11 段横幅 + 55 个顶层定义逐字节完整 | 11 段 / 55 定义 | 11/11 段、55/55 定义逐字节一致 | **PASS** |
| Gate 3 | `dumpbin /symbols` 非 COMDAT 外部定义符号（`/GL-`）+ `static` 归属 | 53 外部 + 2 `Static` | 53 并集（`dup=0`、`missing=0`、`extra=0`）；2 个 `Static` 仅在 `_room` obj 中 | **PASS** |
| Gate 4 | 逐行预处理守卫栈 | 2,269 行 | 2,269/2,269 行完全一致 | **PASS** |
| Gate 5 | 字符串字面量多重集（含中文、emoji、`├─ │ └─`） | 504（177 unique） | 504（177 unique），零差异 | **PASS** |

---

## 11 段横幅搬移对照表

| # | 横幅段名 | 基线行号 | 目标文件 | 目标行号 |
|---:|---|---:|---|---:|
| 1 | `// GameBnetMainUIHideFrames Hook 实现` | L6..162 | `war3hook_ui_bnet.cpp` | L6..162 |
| 2 | `// GameBnetMainUIBackground Hook 实现` | L163..302 | `war3hook_ui_bnet.cpp` | L163..302 |
| 3 | `// GameBnetChatUIHideFrames Hook 实现` | L303..459 | `war3hook_ui_bnet.cpp` | L303..459 |
| 4 | `// GameBnetJoinUIHideFrames Hook 实现` | L460..619 | `war3hook_ui_bnet.cpp` | L460..619 |
| 5 | `// GameBnetLoginUIInitFocus Hook 实现` | L620..889 | `war3hook_ui_bnet_login.cpp` | L6..275 |
| 6 | `// GameConnectDialogVtable_ Hook 实现` | L890..1082 | `war3hook_ui_bnet_login.cpp` | L276..468 |
| 7 | `// GameBattleNetMainVtable_ Hook 实现` | L1083..1339 | `war3hook_ui_bnet_chat.cpp` | L6..262 |
| 8 | `// GameBattleNetChatVtable1 Hook 实现` | L1340..1559 | `war3hook_ui_bnet_chat.cpp` | L263..482 |
| 9 | `// GameBattleNetChatVtable2 Hook 实现` | L1560..1775 | `war3hook_ui_bnet_chat.cpp` | L483..698 |
| 10 | `// GameBattleNetJoinVtable_ Hook 实现` | L1776..2000 | `war3hook_ui_bnet_room.cpp` | L6..230 |
| 11 | `// GameBattleNetRoomVtable_ Hook 实现` | L2001..2269 | `war3hook_ui_bnet_room.cpp` | L231..499 |

---

## 全部 55 个顶层定义搬移对照表

| # | 名称 | 类型 | 基线行号 | 目标文件 | 目标行号 |
|---:|---|---|---:|---|---:|
| 1 | `hookGameBnetMainUIHideFrames` | `func` | L10..75 | `war3hook_ui_bnet.cpp` | L10..75 |
| 2 | `unhookGameBnetMainUIHideFrames` | `func` | L77..81 | `war3hook_ui_bnet.cpp` | L77..81 |
| 3 | `jumpGameBnetMainUIHideFrames` | `func` (naked) | L84..89 | `war3hook_ui_bnet.cpp` | L84..89 |
| 4 | `jumpWhenCallGameBnetMainUIHideFrames` | `func` (naked) | L90..113 | `war3hook_ui_bnet.cpp` | L90..113 |
| 5 | `doSomeThingsBeforeCallGameBnetMainUIHideFrames` | `func` | L155..161 | `war3hook_ui_bnet.cpp` | L155..161 |
| 6 | `hookGameBnetMainUIBackground` | `func` | L167..230 | `war3hook_ui_bnet.cpp` | L167..230 |
| 7 | `unhookGameBnetMainUIBackground` | `func` | L232..236 | `war3hook_ui_bnet.cpp` | L232..236 |
| 8 | `jumpWhenCallGameBnetMainUIBackground` | `func` (naked) | L239..262 | `war3hook_ui_bnet.cpp` | L239..262 |
| 9 | `doSomeThingsBeforeCallGameBnetMainUIBackground` | `func` | L295..301 | `war3hook_ui_bnet.cpp` | L295..301 |
| 10 | `hookGameBnetChatUIHideFrames` | `func` | L307..372 | `war3hook_ui_bnet.cpp` | L307..372 |
| 11 | `unhookGameBnetChatUIHideFrames` | `func` | L374..378 | `war3hook_ui_bnet.cpp` | L374..378 |
| 12 | `jumpGameBnetChatUIHideFrames` | `func` (naked) | L381..386 | `war3hook_ui_bnet.cpp` | L381..386 |
| 13 | `jumpWhenCallGameBnetChatUIHideFrames` | `func` (naked) | L387..410 | `war3hook_ui_bnet.cpp` | L387..410 |
| 14 | `doSomeThingsBeforeCallGameBnetChatUIHideFrames` | `func` | L452..458 | `war3hook_ui_bnet.cpp` | L452..458 |
| 15 | `hookGameBnetJoinUIHideFrames` | `func` | L464..531 | `war3hook_ui_bnet.cpp` | L464..531 |
| 16 | `unhookGameBnetJoinUIHideFrames` | `func` | L533..538 | `war3hook_ui_bnet.cpp` | L533..538 |
| 17 | `jumpGameBnetJoinUIHideFrames` | `func` (naked) | L541..546 | `war3hook_ui_bnet.cpp` | L541..546 |
| 18 | `jumpWhenCallGameBnetJoinUIHideFrames` | `func` (naked) | L547..570 | `war3hook_ui_bnet.cpp` | L547..570 |
| 19 | `doSomeThingsBeforeCallGameBnetJoinUIHideFrames` | `func` | L612..618 | `war3hook_ui_bnet.cpp` | L612..618 |
| 20 | `hookGameBnetLoginUIInitFocus` | `func` | L624..707 | `war3hook_ui_bnet_login.cpp` | L10..93 |
| 21 | `unhookGameBnetLoginUIInitFocus` | `func` | L709..713 | `war3hook_ui_bnet_login.cpp` | L95..99 |
| 22 | `jumpWhenCallGameBnetLoginUIInitFocus` | `func` (naked) | L716..741 | `war3hook_ui_bnet_login.cpp` | L102..127 |
| 23 | `doSomeThingsBeforeCallGameBnetLoginUIInitFocus` | `func` | L777..888 | `war3hook_ui_bnet_login.cpp` | L163..274 |
| 24 | `hookGameConnectDialogVtable_` | `func` | L894..972 | `war3hook_ui_bnet_login.cpp` | L280..358 |
| 25 | `unhookGameConnectDialogVtable_` | `func` | L974..978 | `war3hook_ui_bnet_login.cpp` | L360..364 |
| 26 | `jumpWhenCallGameConnectDialogVtable_` | `func` (naked) | L981..997 | `war3hook_ui_bnet_login.cpp` | L367..383 |
| 27 | `doSomeThingsBeforeCallGameConnectDialogVtable_` | `func` | L1023..1056 | `war3hook_ui_bnet_login.cpp` | L409..442 |
| 28 | `modifyGameConnectDialogVtableRenderAddress` | `func` | L1058..1081 | `war3hook_ui_bnet_login.cpp` | L444..467 |
| 29 | `hookGameBattleNetMainVtable_` | `func` | L1087..1205 | `war3hook_ui_bnet_chat.cpp` | L10..128 |
| 30 | `unhookGameBattleNetMainVtable_` | `func` | L1207..1211 | `war3hook_ui_bnet_chat.cpp` | L130..134 |
| 31 | `jumpWhenCallGameBattleNetMainVtable_` | `func` (naked) | L1214..1230 | `war3hook_ui_bnet_chat.cpp` | L137..153 |
| 32 | `doSomeThingsBeforeCallGameBattleNetMainVtable_` | `func` | L1256..1301 | `war3hook_ui_bnet_chat.cpp` | L179..224 |
| 33 | `modifyGameBattleNetMainVtableRenderAddress` | `func` | L1303..1338 | `war3hook_ui_bnet_chat.cpp` | L226..261 |
| 34 | `hookGameBattleNetChatVtable1` | `func` | L1344..1424 | `war3hook_ui_bnet_chat.cpp` | L267..347 |
| 35 | `unhookGameBattleNetChatVtable1` | `func` | L1426..1430 | `war3hook_ui_bnet_chat.cpp` | L349..353 |
| 36 | `jumpWhenCallGameBattleNetChatVtable1` | `func` (naked) | L1433..1449 | `war3hook_ui_bnet_chat.cpp` | L356..372 |
| 37 | `doSomeThingsBeforeCallGameBattleNetChatVtable1` | `func` | L1475..1521 | `war3hook_ui_bnet_chat.cpp` | L398..444 |
| 38 | `modifyGameBattleNetChatVtable1RenderAddress` | `func` | L1523..1558 | `war3hook_ui_bnet_chat.cpp` | L446..481 |
| 39 | `hookGameBattleNetChatVtable2` | `func` | L1564..1650 | `war3hook_ui_bnet_chat.cpp` | L487..573 |
| 40 | `unhookGameBattleNetChatVtable2` | `func` | L1652..1656 | `war3hook_ui_bnet_chat.cpp` | L575..579 |
| 41 | `jumpWhenCallGameBattleNetChatVtable2` | `func` (naked) | L1659..1675 | `war3hook_ui_bnet_chat.cpp` | L582..598 |
| 42 | `doSomeThingsBeforeCallGameBattleNetChatVtable2` | `func` | L1701..1751 | `war3hook_ui_bnet_chat.cpp` | L624..674 |
| 43 | `modifyGameBattleNetChatVtable2RenderAddress` | `func` | L1753..1774 | `war3hook_ui_bnet_chat.cpp` | L676..697 |
| 44 | `hookGameBattleNetJoinVtable_` | `func` | L1780..1866 | `war3hook_ui_bnet_room.cpp` | L10..96 |
| 45 | `unhookGameBattleNetJoinVtable_` | `func` | L1868..1872 | `war3hook_ui_bnet_room.cpp` | L98..102 |
| 46 | `jumpWhenCallGameBattleNetJoinVtable_` | `func` (naked) | L1875..1891 | `war3hook_ui_bnet_room.cpp` | L105..121 |
| 47 | `doSomeThingsBeforeCallGameBattleNetJoinVtable_` | `func` | L1917..1965 | `war3hook_ui_bnet_room.cpp` | L147..195 |
| 48 | `modifyGameBattleNetJoinVtable_RenderAddress` | `func` | L1967..1999 | `war3hook_ui_bnet_room.cpp` | L197..229 |
| 49 | `s_gameBattleNetRoomRenderFrameIsMethod` | `static_var` | L2010..2010 | `war3hook_ui_bnet_room.cpp` | L240..240 |
| 50 | `isGameDllCodeAddress` | `static_func` | L2012..2025 | `war3hook_ui_bnet_room.cpp` | L242..255 |
| 51 | `hookGameBattleNetRoomVtable_` | `func` | L2027..2120 | `war3hook_ui_bnet_room.cpp` | L257..350 |
| 52 | `unhookGameBattleNetRoomVtable_` | `func` | L2122..2126 | `war3hook_ui_bnet_room.cpp` | L352..356 |
| 53 | `jumpWhenCallGameBattleNetRoomVtable_` | `func` (naked) | L2129..2145 | `war3hook_ui_bnet_room.cpp` | L359..375 |
| 54 | `doSomeThingsBeforeCallGameBattleNetRoomVtable_` | `func` | L2171..2218 | `war3hook_ui_bnet_room.cpp` | L401..448 |
| 55 | `modifyGameBattleNetRoomVtable_RenderAddress` | `func` | L2220..2268 | `war3hook_ui_bnet_room.cpp` | L450..498 |
