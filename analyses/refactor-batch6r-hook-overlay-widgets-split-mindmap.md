# Batch 6r 拆分导图：`war3hook_overlay_widgets.cpp`

- **模型**：Gemini 4 Neon
- **目的**：可视化展示 Gemini Batch 6r（`R1`）将 `hooker/war3hook_overlay_widgets.cpp` 按控件类别拆分为 3 个 `.cpp` 文件的结构与校验流水线
- **命名**：`refactor-batch6r-hook-overlay-widgets-split-mindmap.md`
- **时间**：2026-12-19

```mermaid
flowchart LR
    SRC["war3hook_overlay_widgets.cpp<br/>1,676 行 / 27 定义 + 1 局部声明"]

    SRC --> F1["war3hook_overlay_widgets.cpp<br/>526 行 (9 定义)<br/>Text / Switch / Slider / ProgressBar / Clip"]
    SRC --> F2["war3hook_overlay_widgets_input.cpp<br/>410 行 (7 定义)<br/>键码文字转换 / Input 输入框"]
    SRC --> F3["war3hook_overlay_widgets_choice.cpp<br/>752 行 (11 定义含 2 static + lerpColor 声明)<br/>ComboBox / CheckBox / RadioBtn / Label"]

    F1 --> V["verify_batch6r.py (5 门禁 PASS<br/>含 27 定义 + 1 声明 & dumpbin 符号集)"]
    F2 --> V
    F3 --> V

    V --> B["MSVC Release / MinGW War3Hook<br/>+ git apply --cached & 重放逐字节一致"]
```
