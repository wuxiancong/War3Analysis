# Batch 6p 重构分析：`War3Launcher/hooker/war3hook_lobby_list.cpp` 按钩子拆分

- **模型**：Gemini 4 Neon
- **目的**：记录 Gemini Batch 6p（`P1`）将 `hooker/war3hook_lobby_list.cpp`（2,121 行）按钩子拆分为 3 个 `.cpp` 文件的结构分析、双编译器（MSVC + MinGW `__GNUC__` 内联汇编）校验结果与后续样板评估。
- **命名**：`refactor-batch6p-hook-lobby-list-split.md`（配套导图：`refactor-batch6p-hook-lobby-list-split-mindmap.md`）
- **时间**：2026-12-19
- **基线**：`War3Launcher main@1a15247`

---

## 1. 背景与现状分析

`War3Launcher/hooker/war3hook_lobby_list.cpp`（2,121 行）包含 11 段战网大厅钩子（大厅新闻/热键/发聊天/进自定义游戏、房间列表与广告、建房/开主机/完成游戏列表），其中前 10 段各带 1 个 `static const LobbyInlineHookDesc kHookDesc_*`，最后 3 段整体位于 `#ifndef DISABLED_HOOK … #endif`（L1376..2121）之内。全部非 `static` 函数已在 `hooker/war3hook*.h` 中声明，跨 `.cpp` 拆分无需新建头文件。

## 2. 拆分结构

| 文件 | 基线行区间 | 拆分后行数 | 包含段 | 顶层定义数 |
|---|---|---:|---|---:|
| `hooker/war3hook_lobby_list.cpp`（保留） | L1..587 | 587 | 4 段：大厅新闻/热键/发聊天/进自定义游戏 | 21（17 函数 + 4 `kHookDesc_*`） |
| `hooker/war3hook_lobby_list_rooms.cpp` | L588..1375 | 793 | 4 段：房间列表填充/可见行/房间广告 | 20（16 函数 + 4 `kHookDesc_*`） |
| `hooker/war3hook_lobby_list_host.cpp` | L1376..2121 | 751 | 3 段（`#ifndef DISABLED_HOOK` 整块）：建房/开主机/完成游戏列表 | 15（13 函数 + 2 `kHookDesc_*`） |

## 3. 自动化工具与 5 项门禁校验

交付物位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6p\`：

- **生成脚本**：`tools/split_batch6p.py`（2 个唯一锚点切分 + 切口 `#if`/括号深度校验 + 撞名防呆；重放 diff 与交付补丁 `P1-hook-lobby-list-split.diff` SHA-256 逐字节一致）。
- **校验脚本**：`tools/verify_batch6p.py` 全部 5 项门禁 PASS：
  1. 行多重集 + 编码换行：`2,121 → 2,131`（-1 旧标题行，+11 新头注释/两行 `#include`/空行）；3 `.cpp` 全部 UTF-8 无 BOM + CRLF；
  2. 段与定义完整度：11/11 横幅段 + 56/56 顶层定义（46 函数 + 10 `static kHookDesc_*`）逐字节一致；
  3. COFF 外部定义符号（`dumpbin /symbols`，`/GL-`）：非 COMDAT 符号基线 33 == 3 个 obj 并集 33，`dup=0`、`missing=0`、`extra=0`；8 个活跃 `kHookDesc_*` 各自仅出现在所属 obj 的 `Static` 表中，2 个 `DISABLED_HOOK` 守卫项未错误发射；
  4. 逐行预处理守卫栈：2,121/2,121 行完全一致；
  5. 字符串字面量多重集：487（248 unique）零差异。

## 4. 构建与补丁兼容性

- **补丁生成环境**：`core.autocrlf=true`，导出 LF diff（113,438 字节，`crlf=0`）；干净 `1a15247` 基线上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0。
- **编译校验**：
  - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`）全量编过 `War3Launcher` + `War3Hook` + `War3Load` + `War3Tester`，0 error、0 新增警告；
  - MinGW 32-bit Release 全量编过 `War3Hook` 目标（覆盖 `__GNUC__` 内联汇编分支），0 error、3 个 `war3hook_lobby_list*.cpp` 全部 0 警告。
