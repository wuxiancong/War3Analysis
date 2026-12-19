# Batch 6o 重构分析：`War3Launcher/hooker/war3hook_ui_bnet.cpp` 按界面拆分

- **模型**：Gemini 4 Neon
- **目的**：记录 Gemini Refactor Batch 6o（`O1`）将 `hooker/war3hook_ui_bnet.cpp`（2,269 行）按战网界面拆分为 4 个 `.cpp` 文件的结构分析、双编译器（MSVC + MinGW `__GNUC__` 内联汇编）校验结果与后续样板去重建议。
- **命名**：`refactor-batch6o-hook-ui-bnet-split.md`（配套导图：`refactor-batch6o-hook-ui-bnet-split-mindmap.md`）
- **时间**：2026-12-18
- **基线**：`War3Launcher main@26889a3`

---

## 1. 背景与现状分析

`War3Launcher/hooker/war3hook_ui_bnet.cpp`（2,269 行）包含 11 段战网界面 Hook 实现（每段以 3 行 `// ====` 横幅分隔），共 55 个顶层定义（39 个普通非 `static` 函数 + 14 个含 MSVC/GNUC 双分支内联汇编的 naked `jump*` 函数 + 1 个 `static` 辅助函数 `isGameDllCodeAddress` + 1 个 `static` 状态变量 `s_gameBattleNetRoomRenderFrameIsMethod`）。两个 `static` 仅在 `GameBattleNetRoomVtable_` 段内使用，其余非 `static` 函数均已在 `hooker/war3hook*.h` 中声明，跨 `.cpp` 拆分无需新建头文件。

## 2. 拆分结构

| 文件 | 基线行区间 | 拆分后行数 | 包含段 | 顶层定义数 |
|---|---|---:|---|---:|
| `hooker/war3hook_ui_bnet.cpp`（保留） | L1..619 | 619 | 4 个界面隐藏与背景钩子 | 19 |
| `hooker/war3hook_ui_bnet_login.cpp` | L620..1082 | 468 | 登录焦点与连接对话框虚表 | 9 |
| `hooker/war3hook_ui_bnet_chat.cpp` | L1083..1775 | 698 | 战网主界面与聊天虚表（Vtable1/Vtable2） | 15 |
| `hooker/war3hook_ui_bnet_room.cpp` | L1776..2269 | 499 | 自定义游戏加入与房间虚表（含 2 `static`） | 12 |

## 3. 自动化工具与 5 项门禁校验

交付物位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6o\`：

- **生成脚本**：`tools/split_batch6o.py`（纯 3 横幅锚点切分 + 切口 `#if`/括号深度校验 + 撞名防呆；重放 diff 与交付补丁 `O1-hook-ui-bnet-split.diff` SHA-256 逐字节一致）。
- **校验脚本**：`tools/verify_batch6o.py` 全部 5 项门禁 PASS：
  1. 行多重集 + 编码换行：`2,269 → 2,284`（-1 旧标题行，+16 新头注释/`#include`/空行）；4 `.cpp` 全部 UTF-8 无 BOM + CRLF；
  2. 段与定义完整度：11/11 横幅段 + 55/55 顶层定义逐字节一致；
  3. COFF 外部定义符号（`dumpbin /symbols`，`/GL-`）：非 COMDAT 符号基线 53 == 4 个 obj 并集 53，`dup=0`、`missing=0`、`extra=0`；2 个 `static` 仅出现在 `_room` obj 的 `Static` 表中；
  4. 逐行预处理守卫栈：2,269/2,269 行完全一致；
  5. 字符串字面量多重集：504（177 unique）零差异。

## 4. 构建与补丁兼容性

- **补丁生成环境**：`core.autocrlf=true`，导出 LF diff（169,172 字节，`crlf=0`）；干净 `26889a3` 基线上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0。
- **编译校验**：
  - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`）全量编过 `War3Launcher` + `War3Hook` + `War3Load` + `War3Tester`，0 error、0 新增警告；
  - MinGW 32-bit Release 全量编过 `War3Hook` 目标（完整覆盖 `__GNUC__` 内联汇编分支），0 error、4 个 `war3hook_ui_bnet*.cpp` 全部 0 警告。
