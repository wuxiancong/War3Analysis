# Batch 6q 搬移校验报告（`MOVE-CHECK.md`）

- 任务：Gemini Batch 6q（`Q1`：`hooker/war3hook_net.cpp` 按钩子拆分为 3 个 `.cpp` 文件）
- 基线：`War3Launcher main@f45da94`
- 校验脚本：`D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\tools\verify_batch6q.py`
- 总体结论：**全部 5 项自动化校验 + MSVC / MinGW（含 `__GNUC__` 内联汇编分支）编译 + 干净 `git apply` / 脚本重放均 PASS**

---

## 校验门禁汇总

| 门禁 | 校验项 | 基线 | 拆分后 | 结果 |
|---|---|---:|---:|---|
| Gate 1 | 行多重集（3 个 `.cpp` 合并 vs 基线）+ UTF-8 无 BOM + CRLF | 2,261 行 | 2,271 行（-1 旧标题行，+11 新头注释/`#include`/空行） | **PASS** |
| Gate 2 | 8 段横幅 + 38 个顶层定义逐字节完整（含 7 组 MSVC/GNUC naked 双分支） | 8 段 / 38 定义 | 8/8 段、38/38 定义逐字节一致 | **PASS** |
| Gate 3 | `dumpbin /symbols` 非 COMDAT 外部定义符号（`/GL-`） | 23 | 23 并集（`dup=0`、`missing=0`、`extra=0`；另 8 个在 `DISABLED_HOOK` 内未编入） | **PASS** |
| Gate 4 | 逐行预处理守卫栈 | 2,261 行 | 2,261/2,261 行完全一致（`Select` / `GetSockname` 仍在 `#ifndef DISABLED_HOOK` 之下） | **PASS** |
| Gate 5 | 字符串字面量多重集（含中文、emoji、`├─ │ └─`） | 433（228 unique） | 433（228 unique），零差异 | **PASS** |

---

## 8 段横幅搬移对照表

| # | 横幅段名 | 基线行号 | 目标文件 | 目标行号 |
|---:|---|---:|---|---:|
| 1 | `// CheckRevision GetProcAddress Hook 实现` | L6..85 | `war3hook_net.cpp` | L6..85 |
| 2 | `// Connect Hook 实现` | L86..464 | `war3hook_net.cpp` | L86..464 |
| 3 | `// Send Hook 实现` | L465..872 | `war3hook_net.cpp` | L465..872 |
| 4 | `// WSARecv Hook 实现` | L873..1159 | `war3hook_net_recv.cpp` | L6..292 |
| 5 | `// CloseSocket Hook 实现` | L1160..1487 | `war3hook_net_recv.cpp` | L293..620 |
| 6 | `// Select Hook 实现`（`#ifndef DISABLED_HOOK`） | L1490..1762 | `war3hook_net_poll.cpp` | L8..280 |
| 7 | `// GetSockname Hook 实现`（`#ifndef DISABLED_HOOK`） | L1763..1986 | `war3hook_net_poll.cpp` | L281..504 |
| 8 | `// GetQueuedCompletionStatus Hook 实现` | L1987..2261 | `war3hook_net_poll.cpp` | L505..779 |

---

## 全部 38 个顶层定义搬移对照表（含 MSVC / GNUC 双分支）

| # | 名称 | 类型 | 基线行号 | 目标文件 | 目标行号 |
|---:|---|---|---:|---|---:|
| 1 | `hookWhenGetCheckRevisionProcAddress` | `func` | L10..78 | `war3hook_net.cpp` | L10..78 |
| 2 | `unhookWhenGetCheckRevisionProcAddress` | `func` | L80..84 | `war3hook_net.cpp` | L80..84 |
| 3 | `hookWs2_32Connect` | `func` | L90..158 | `war3hook_net.cpp` | L90..158 |
| 4 | `unhookWs2_32Connect` | `func` | L160..164 | `war3hook_net.cpp` | L160..164 |
| 5 | `jumpWhenCallWs2_32Connect` | `naked_msvc` | L167..188 | `war3hook_net.cpp` | L167..188 |
| 6 | `jumpWhenCallWs2_32Connect` | `naked_gnuc` | L190..215 | `war3hook_net.cpp` | L190..215 |
| 7 | `getConnectResultDescription` | `func` (`ENABLED_LOG`) | L219..276 | `war3hook_net.cpp` | L219..276 |
| 8 | `doSomeThingsBeforeCallWs2_32Connect` | `func` | L279..463 | `war3hook_net.cpp` | L279..463 |
| 9 | `hookWs2_32Send` | `func` | L469..537 | `war3hook_net.cpp` | L469..537 |
| 10 | `unhookWs2_32Send` | `func` | L539..543 | `war3hook_net.cpp` | L539..543 |
| 11 | `jumpWhenCallWs2_32Send` | `naked_msvc` | L546..568 | `war3hook_net.cpp` | L546..568 |
| 12 | `jumpWhenCallWs2_32Send` | `naked_gnuc` | L570..596 | `war3hook_net.cpp` | L570..596 |
| 13 | `doSomeThingsBeforeCallWs2_32Send` | `func` | L599..871 | `war3hook_net.cpp` | L599..871 |
| 14 | `hookWs2_32WSARecv` | `func` | L877..956 | `war3hook_net_recv.cpp` | L10..89 |
| 15 | `unhookWs2_32WSARecv` | `func` | L958..962 | `war3hook_net_recv.cpp` | L91..95 |
| 16 | `jumpWhenCallWs2_32WSARecv` | `naked_msvc` | L965..990 | `war3hook_net_recv.cpp` | L98..123 |
| 17 | `jumpWhenCallWs2_32WSARecv` | `naked_gnuc` | L992..1022 | `war3hook_net_recv.cpp` | L125..155 |
| 18 | `doSomeThingsBeforeCallWs2_32WSARecv` | `func` | L1025..1158 | `war3hook_net_recv.cpp` | L158..291 |
| 19 | `hookWs2_32CloseSocket` | `func` | L1164..1243 | `war3hook_net_recv.cpp` | L297..376 |
| 20 | `unhookWs2_32CloseSocket` | `func` | L1245..1249 | `war3hook_net_recv.cpp` | L378..382 |
| 21 | `jumpWhenCallWs2_32CloseSocket` | `naked_msvc` | L1252..1271 | `war3hook_net_recv.cpp` | L385..404 |
| 22 | `jumpWhenCallWs2_32CloseSocket` | `naked_gnuc` | L1273..1296 | `war3hook_net_recv.cpp` | L406..429 |
| 23 | `doSomeThingsBeforeCallWs2_32CloseSocket` | `func` | L1299..1486 | `war3hook_net_recv.cpp` | L432..619 |
| 24 | `hookWs2_32Select` | `func` (`DISABLED_HOOK`) | L1494..1573 | `war3hook_net_poll.cpp` | L12..91 |
| 25 | `unhookWs2_32Select` | `func` (`DISABLED_HOOK`) | L1575..1579 | `war3hook_net_poll.cpp` | L93..97 |
| 26 | `jumpWhenCallWs2_32Select` | `naked_msvc` (`DISABLED_HOOK`) | L1582..1605 | `war3hook_net_poll.cpp` | L100..123 |
| 27 | `jumpWhenCallWs2_32Select` | `naked_gnuc` (`DISABLED_HOOK`) | L1607..1634 | `war3hook_net_poll.cpp` | L125..152 |
| 28 | `doSomeThingsBeforeCallWs2_32Select` | `func` (`DISABLED_HOOK`) | L1637..1761 | `war3hook_net_poll.cpp` | L155..279 |
| 29 | `hookWs2_32GetSockname` | `func` (`DISABLED_HOOK`) | L1766..1842 | `war3hook_net_poll.cpp` | L284..360 |
| 30 | `unhookWs2_32GetSockname` | `func` (`DISABLED_HOOK`) | L1844..1848 | `war3hook_net_poll.cpp` | L362..366 |
| 31 | `jumpWhenCallWs2_32GetSockname` | `naked_msvc` (`DISABLED_HOOK`) | L1851..1872 | `war3hook_net_poll.cpp` | L369..390 |
| 32 | `jumpWhenCallWs2_32GetSockname` | `naked_gnuc` (`DISABLED_HOOK`) | L1874..1899 | `war3hook_net_poll.cpp` | L392..417 |
| 33 | `doSomeThingsBeforeCallWs2_32GetSockname` | `func` (`DISABLED_HOOK`) | L1902..1984 | `war3hook_net_poll.cpp` | L420..502 |
| 34 | `hookKernel32GetQueuedCompletionStatus` | `func` | L1991..2060 | `war3hook_net_poll.cpp` | L509..578 |
| 35 | `unhookKernel32GetQueuedCompletionStatus` | `func` | L2062..2066 | `war3hook_net_poll.cpp` | L580..584 |
| 36 | `jumpWhenCallKernel32GetQueuedCompletionStatus` | `naked_msvc` | L2069..2092 | `war3hook_net_poll.cpp` | L587..610 |
| 37 | `jumpWhenCallKernel32GetQueuedCompletionStatus` | `naked_gnuc` | L2094..2121 | `war3hook_net_poll.cpp` | L612..639 |
| 38 | `doSomeThingsBeforeCallKernel32GetQueuedCompletionStatus` | `func` | L2124..2260 | `war3hook_net_poll.cpp` | L642..778 |
