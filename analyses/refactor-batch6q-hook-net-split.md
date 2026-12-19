# Batch 6q 重构分析：`War3Launcher/hooker/war3hook_net.cpp` 按钩子拆分

- **模型**：Gemini 4 Neon
- **目的**：记录 Gemini Batch 6q（`Q1`）将 `hooker/war3hook_net.cpp`（2,261 行）按网络钩子拆分为 3 个 `.cpp` 文件的结构分析与双编译器（MSVC + MinGW `__GNUC__` 内联汇编）校验结果。
- **命名**：`refactor-batch6q-hook-net-split.md`（配套导图：`refactor-batch6q-hook-net-split-mindmap.md`）
- **时间**：2026-12-19
- **基线**：`War3Launcher main@f45da94`

---

## 1. 背景与现状分析

`War3Launcher/hooker/war3hook_net.cpp`（2,261 行）集中存放 8 段网络层钩子（CheckRevision `GetProcAddress`、`ws2_32` 的 `connect`/`send`/`WSARecv`/`closesocket`/`select`/`getsockname` 及 `kernel32` 的 `GetQueuedCompletionStatus`），其中 `Select` 与 `GetSockname` 两段位于 `#ifndef DISABLED_HOOK … #endif` 守卫内。全文件无文件级 `static` 或匿名命名空间，全部非 naked 函数已在 `hooker/war3hook*.h` 中声明，跨 `.cpp` 拆分无需新建头文件。

## 2. 拆分结构

| 文件 | 基线行区间 | 拆分后行数 | 包含段 | 顶层定义数（含双分支） |
|---|---|---:|---|---:|
| `hooker/war3hook_net.cpp`（保留） | L1..872 | 872 | CheckRevision、`Connect`、`Send` | 13（9 普通 + 2 MSVC + 2 GNUC） |
| `hooker/war3hook_net_recv.cpp` | L873..1487 | 620 | `WSARecv`、`CloseSocket` | 10（6 普通 + 2 MSVC + 2 GNUC） |
| `hooker/war3hook_net_poll.cpp` | L1488..2261 | 779 | `#ifndef DISABLED_HOOK`（`Select`、`GetSockname`）+ `GetQueuedCompletionStatus` | 15（9 普通 + 3 MSVC + 3 GNUC） |

## 3. 自动化工具与 5 项门禁校验

交付物位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\`：

- **生成脚本**：`tools/split_batch6q.py`（2 个唯一锚点切分 + 切口 `#if`/括号深度校验 + 撞名防呆；重放 diff 与交付补丁 `Q1-hook-net-split.diff` SHA-256 逐字节一致）。
- **校验脚本**：`tools/verify_batch6q.py` 全部 5 项门禁 PASS：
  1. 行多重集 + 编码换行：`2,261 → 2,271`（-1 旧标题行，+11 新头注释/`#include`/空行）；3 `.cpp` 全部 UTF-8 无 BOM + CRLF；
  2. 段与定义完整度：8/8 横幅段 + 38/38 顶层定义（24 普通 + 7 MSVC naked + 7 GNUC naked）逐字节一致；
  3. COFF 外部定义符号（`dumpbin /symbols`，`/GL-`）：非 COMDAT 符号基线 23 == 3 个 obj 并集 23，`dup=0`、`missing=0`、`extra=0`；
  4. 逐行预处理守卫栈：2,261/2,261 行完全一致；
  5. 字符串字面量多重集：433（228 unique）零差异。

## 4. 构建与补丁兼容性

- **补丁生成环境**：`core.autocrlf=true`，导出 LF diff（118,128 字节，`crlf=0`）；干净 `f45da94` 基线上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0。
- **编译校验**：
  - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`）全量编过 `War3Launcher` + `War3Hook` + `War3Load` + `War3Tester`，0 error、0 新增警告；
  - MinGW 32-bit Release 全量编过 `War3Hook` 目标（覆盖 `__GNUC__` 内联汇编分支），0 error、3 个 `war3hook_net*.cpp` 全部 0 警告。
