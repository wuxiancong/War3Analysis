# Batch 6r 拆分设计文档（`DESIGN.md`）

- 任务：`R1` — 将 `War3Launcher/hooker/war3hook_overlay_widgets.cpp`（1,676 行）按控件类别拆分为 3 个 `.cpp` 文件
- 基线：`War3Launcher main@1c151fa`
- 原则：纯机械搬移、零可见行为变化、**不新建头文件**、不改 `war3hook_internal*.h` / `war3hook.h`、不顺手修逻辑

---

## 1. 拆分方案与规模分布

原文件 `hooker/war3hook_overlay_widgets.cpp` 全部 27 个顶层定义（25 个非 `static` 函数 + 2 个 `static` 辅助函数 `uiHasCjk` / `drawComboText`）与 1 条局部前向声明 `DWORD lerpColor(DWORD from, DWORD to, float t);` 均位于 `#ifndef DISABLED_DRAW`（L5）与 `#endif // DISABLED_DRAW`（L1676）守卫之内。

开工前已检查 `hooker/war3hook_overlay_widgets*`，仅存在原文件，新增 2 个文件零撞名。两个 `static` 辅助函数仅在 ComboBox 段落使用，连同带日期注释及 `lerpColor` 局部声明一并迁入 `_choice`；其余 25 个非 `static` 函数均已在 `hooker/war3hook*.h` 中声明，无需新建头文件。

按 2 个唯一函数签名锚点切分后，单文件体量从 1,676 行降至 410–752 行：

| 文件 | 基线行区间 | 拆分后行数 | 顶层定义数 | 职责内容 |
|---|---|---:|---:|---|
| `hooker/war3hook_overlay_widgets.cpp`（保留） | L1..525 + `#endif // DISABLED_DRAW` | 526 | 9 | `processAndDrawText`、Switch、Slider、ProgressBar、`beginClip`/`endClip` |
| `hooker/war3hook_overlay_widgets_input.cpp` | L526..929（包 `#ifndef DISABLED_DRAW` / `#endif // DISABLED_DRAW`） | 410 | 7 | 键码文字转换（`vkCodeToKeyText`、`war3BaseKey*`、`keyTextToWar3Code`、`war3CodeToKeyText`）与 Input 输入框 |
| `hooker/war3hook_overlay_widgets_choice.cpp` | L930..1676（顶部补 `#ifndef DISABLED_DRAW`） | 752 | 11（含 2 `static`）+ 1 局部声明 | ComboBox（含 `uiHasCjk`/`drawComboText`/`lerpColor` 声明与用户注释）、CheckBox、CheckBoxGroup、RadioBtn、Label |

---

## 2. 后续重构可行性建议与既有疑点记录

> 本批严格执行零行为变化，未做任何顺手修复；以下记录供后续批次参考。

1. **局部前向声明疑点**：`_choice` 文件内保留了原 L946 的 `DWORD lerpColor(DWORD from, DWORD to, float t);` 局部前向声明（本批未挪入 `war3hook_internal.h`）；后续清理头文件时可统一核对 `lerpColor` 是否已在 `war3hook_internal.h` 声明并移除冗余局部声明。
2. **`get*Preset` + `processAndDraw*` 样板抽象**：Switch / Slider / ProgressBar / Input / ComboBox / CheckBox / RadioBtn 均采用「`ColorStyle` 预设查表 + 悬停动画插值 + `drawRoundedUIRect` + 文本绘制」结构，后续可抽取统一的 `WidgetHoverState` 动画辅助函数（约可减少 20% 重复动画代码），但各控件的几何布局与交互命中细节差异较大，建议保持各控件绘制函数独立可读。

---

## 3. `CMakeLists.txt` 变更边界

- 仅修改 `War3Hook` 目标块：在 `hooker/war3hook_overlay_widgets.cpp` 正下方按字母序新增 `hooker/war3hook_overlay_widgets_choice.cpp` 与 `hooker/war3hook_overlay_widgets_input.cpp`。
- 完全不触碰 `PROJECT_SOURCES` 与 `managers/`，与同期 Grok Batch 1q（`managers/RoomManager_Players.cpp` 拆分）零上下文冲突。

---

## 4. 实机验证清单（供 Claude 合入后执行）

1. **三版本注入与钩子安装验证**：
   - 分别启动 War3 **1.27**、**1.24.4**、**1.26** 各一次；
   - 检查启动器 / `hook.dll` 日志：钩子安装段 **0 失败**，钩子个数与 `1c151fa` 基线一致。
2. **局内叠加层控件渲染回归**：
   - 运行 `Scripts\Start-AiGame.ps1 -Hero cm` 进局；
   - 验证游戏内叠加层面板上的 Switch / Slider / ComboBox / CheckBox 等控件正常绘制，使用被动截图（PrintWindow）对比拆分前后同一面板，无错位或文字裁切。
3. **房间流程与退出稳定性**：
   - 运行 `Test-RoomFlow.ps1`；
   - 正常退出 Launcher 一次，确认无崩溃转储（crash dump）。
