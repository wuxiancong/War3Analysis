# Batch 6r 重构分析：`War3Launcher/hooker/war3hook_overlay_widgets.cpp` 按控件类别拆分

- **模型**：Gemini 4 Neon
- **目的**：记录 Gemini Batch 6r（`R1`）将 `hooker/war3hook_overlay_widgets.cpp`（1,676 行）按控件类别拆分为 3 个 `.cpp` 文件的结构分析与全套自动化校验结果。
- **命名**：`refactor-batch6r-hook-overlay-widgets-split.md`（配套导图：`refactor-batch6r-hook-overlay-widgets-split-mindmap.md`）
- **时间**：2026-12-19
- **基线**：`War3Launcher main@1c151fa`

---

## 1. 背景与现状分析

`War3Launcher/hooker/war3hook_overlay_widgets.cpp`（1,676 行）包含 D3D/OGL 叠加层全部控件原语与键码文字转换逻辑，共 27 个顶层函数定义（含 2 个仅在 ComboBox 使用的 `static` 辅助函数 `uiHasCjk` 与 `drawComboText`）及 1 条 `lerpColor` 局部前向声明，全部位于 `#ifndef DISABLED_DRAW` … `#endif // DISABLED_DRAW` 守卫内。其余 25 个非 `static` 函数均已在 `hooker/war3hook*.h` 中声明，跨 `.cpp` 拆分无需新建头文件。

## 2. 拆分结构

| 文件 | 基线行区间 | 拆分后行数 | 顶层定义数 | 职责内容 |
|---|---|---:|---:|---|
| `hooker/war3hook_overlay_widgets.cpp`（保留） | L1..525 + `#endif // DISABLED_DRAW` | 526 | 9 | Text / Switch / Slider / ProgressBar / 裁剪区 |
| `hooker/war3hook_overlay_widgets_input.cpp` | L526..929（包 `DISABLED_DRAW` 守卫） | 410 | 7 | 键码文字转换与 Input 输入框 |
| `hooker/war3hook_overlay_widgets_choice.cpp` | L930..1676（顶部补 `#ifndef DISABLED_DRAW`） | 752 | 11（含 2 `static`）+ 1 局部声明 | ComboBox / CheckBox / CheckBoxGroup / RadioBtn / Label |

## 3. 自动化工具与 5 项门禁校验

交付物位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6r\`：

- **生成脚本**：`tools/split_batch6r.py`（2 个唯一函数签名锚点切分 + 切口括号深度及 `[#ifndef DISABLED_DRAW]` 栈校验 + 撞名防呆；重放 diff 与交付补丁 `R1-hook-overlay-widgets-split.diff` SHA-256 逐字节一致）。
- **校验脚本**：`tools/verify_batch6r.py` 全部 5 项门禁 PASS：
  1. 行多重集 + 编码换行：`1,676 → 1,688`（-1 旧标题行，+13 新头注释/`#include`/空行/2 对 `DISABLED_DRAW` 守卫）；3 `.cpp` 全部 UTF-8 无 BOM + CRLF；
  2. 定义完整度：27/27 顶层定义 + 1/1 `lerpColor` 局部声明逐字节一致；
  3. COFF 外部定义符号（`dumpbin /symbols`，`/GL-`）：非 COMDAT 符号基线 25 == 3 个 obj 并集 25，`dup=0`、`missing=0`、`extra=0`；`uiHasCjk` 与 `drawComboText` 均仅出现在 `_choice` obj 的 `Static` 表中；
  4. 逐行预处理守卫栈：1,676/1,676 行完全一致且 3/3 文件 `#if`/`#endif` 配平；
  5. 字符串字面量多重集：170（77 unique）零差异。

## 4. 构建与补丁兼容性

- **补丁生成环境**：`core.autocrlf=true`，导出 LF diff（100,229 字节，`crlf=0`）；干净 `1c151fa` 基线上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0（且零空白警告）。
- **编译校验**：
  - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`）全量编过 `War3Launcher` + `War3Hook` + `War3Load` + `War3Tester`，0 error、0 新增警告；
  - MinGW 32-bit Release 全量编过 `War3Hook` 目标，0 error、3 个 `war3hook_overlay_widgets*.cpp` 全部 0 警告。
