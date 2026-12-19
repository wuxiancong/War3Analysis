# Batch 6r 搬移校验报告（`MOVE-CHECK.md`）

- 任务：Gemini Batch 6r（`R1`：`hooker/war3hook_overlay_widgets.cpp` 按控件类别拆分为 3 个 `.cpp` 文件）
- 基线：`War3Launcher main@1c151fa`
- 校验脚本：`D:\Qt\workspace\War3Analysis\patches\refactor-batch6r\tools\verify_batch6r.py`
- 总体结论：**全部 5 项自动化校验 + MSVC / MinGW 编译 + 干净 `git apply` / 脚本重放均 PASS**

---

## 校验门禁汇总

| 门禁 | 校验项 | 基线 | 拆分后 | 结果 |
|---|---|---:|---:|---|
| Gate 1 | 行多重集（3 个 `.cpp` 合并 vs 基线）+ UTF-8 无 BOM + CRLF | 1,676 行 | 1,688 行（-1 旧标题行，+13 新头注释/`#include`/空行/2 对 `#ifndef DISABLED_DRAW` & `#endif // DISABLED_DRAW`） | **PASS** |
| Gate 2 | 27 个顶层定义（25 非 `static` + 2 `static`）+ 1 条 `lerpColor` 局部声明逐字节完整 | 27 + 1 | 27/27 + 1/1 逐字节一致 | **PASS** |
| Gate 3 | `dumpbin /symbols` 非 COMDAT 外部定义符号（`/GL-`）+ `static` 归属 | 25 外部 + 2 `Static` | 25 并集（`dup=0`、`missing=0`、`extra=0`）；`uiHasCjk` 与 `drawComboText` 均仅在 `_choice` obj 中为 `Static` | **PASS** |
| Gate 4 | 逐行预处理守卫栈与配平 | 1,676 行 | 1,676/1,676 行完全一致（全部在 `DISABLED_DRAW` 之下）且 3/3 文件 `#if`/`#endif` 配平 | **PASS** |
| Gate 5 | 字符串字面量多重集（含中文） | 170（77 unique） | 170（77 unique），零差异 | **PASS** |

---

## 全部 27 个顶层定义与 1 条局部声明搬移对照表

| # | 名称 | 类型 | 基线行号 | 目标文件 | 目标行号 |
|---:|---|---|---:|---|---:|
| 1 | `processAndDrawText` | `func` | L6..84 | `war3hook_overlay_widgets.cpp` | L6..84 |
| 2 | `getSwitchPreset` | `func` | L86..96 | `war3hook_overlay_widgets.cpp` | L86..96 |
| 3 | `processAndDrawSwitch` | `func` | L98..221 | `war3hook_overlay_widgets.cpp` | L98..221 |
| 4 | `getSliderPreset` | `func` | L223..235 | `war3hook_overlay_widgets.cpp` | L223..235 |
| 5 | `processAndDrawSlider` | `func` | L237..378 | `war3hook_overlay_widgets.cpp` | L237..378 |
| 6 | `getProgressBarPreset` | `func` | L380..391 | `war3hook_overlay_widgets.cpp` | L380..391 |
| 7 | `processAndDrawProgressBar` | `func` | L393..460 | `war3hook_overlay_widgets.cpp` | L393..460 |
| 8 | `beginClip` | `func` | L462..510 | `war3hook_overlay_widgets.cpp` | L462..510 |
| 9 | `endClip` | `func` | L512..524 | `war3hook_overlay_widgets.cpp` | L512..524 |
| 10 | `vkCodeToKeyText` | `func` | L526..587 | `war3hook_overlay_widgets_input.cpp` | L6..67 |
| 11 | `war3BaseKeyFromText` | `func` | L589..620 | `war3hook_overlay_widgets_input.cpp` | L69..100 |
| 12 | `war3BaseKeyToText` | `func` | L622..655 | `war3hook_overlay_widgets_input.cpp` | L102..135 |
| 13 | `keyTextToWar3Code` | `func` | L657..700 | `war3hook_overlay_widgets_input.cpp` | L137..180 |
| 14 | `war3CodeToKeyText` | `func` | L702..735 | `war3hook_overlay_widgets_input.cpp` | L182..215 |
| 15 | `getInputPreset` | `func` | L737..746 | `war3hook_overlay_widgets_input.cpp` | L217..226 |
| 16 | `processAndDrawInput` | `func` | L748..928 | `war3hook_overlay_widgets_input.cpp` | L228..408 |
| 17 | `getComboPreset` | `func` | L930..940 | `war3hook_overlay_widgets_choice.cpp` | L6..16 |
| 18 | `uiHasCjk` | `static_func` | L944..944 | `war3hook_overlay_widgets_choice.cpp` | L20..20 |
| 19 | `lerpColor` | `local_decl` | L946..946 | `war3hook_overlay_widgets_choice.cpp` | L22..22 |
| 20 | `drawComboText` | `static_func` | L947..952 | `war3hook_overlay_widgets_choice.cpp` | L23..28 |
| 21 | `processAndDrawComboBox` | `func` | L954..1120 | `war3hook_overlay_widgets_choice.cpp` | L30..196 |
| 22 | `drawComboBoxDropdown` | `func` | L1122..1188 | `war3hook_overlay_widgets_choice.cpp` | L198..264 |
| 23 | `getCheckBoxPreset` | `func` | L1190..1200 | `war3hook_overlay_widgets_choice.cpp` | L266..276 |
| 24 | `processAndDrawCheckBox` | `func` | L1202..1340 | `war3hook_overlay_widgets_choice.cpp` | L278..416 |
| 25 | `processAndDrawCheckBoxGroup` | `func` | L1342..1457 | `war3hook_overlay_widgets_choice.cpp` | L418..533 |
| 26 | `getRadioBtnPreset` | `func` | L1459..1470 | `war3hook_overlay_widgets_choice.cpp` | L535..546 |
| 27 | `processAndDrawRadioBtn` | `func` | L1472..1611 | `war3hook_overlay_widgets_choice.cpp` | L548..687 |
| 28 | `processAndDrawLabel` | `func` | L1613..1674 | `war3hook_overlay_widgets_choice.cpp` | L689..750 |
