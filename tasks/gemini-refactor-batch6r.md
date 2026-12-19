# Gemini 任务：重构 Gemini Batch 6r：Launcher `hooker/war3hook_overlay_widgets.cpp` 按控件类别拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-19
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1q（War3Launcher `managers/RoomManager_Players.cpp` 拆分，见 `grok-refactor-batch1q.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：Gemini Batch 6q（`war3hook_net.cpp` 拆 3 个文件）已合入 `22bed82`；三个版本钩子全部装上，房间测试全过。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Gemini 自己的序列（… 6p、6q、**6r**）；Grok 是 `Grok Batch 1a…`。提交标题会写「重构 Gemini Batch 6r：…」。见 `refactor-batch-numbering.md`。
- 做法照 Gemini Batch 6k … 6q：纯机械搬移、零可见行为变化、每步编译校验；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_overlay_widgets.cpp`（1,676 行）是 Gemini Batch 5d 从 `war3hook_overlay.cpp` 拆出来的叠加层控件原语（D3D / OGL 上画的 Text、Switch、Slider、ProgressBar、Input、ComboBox、CheckBox、RadioBtn、Label，以及键码文字转换）；最近一个月只改过 1 次。按控件类别再分 3 个文件。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–2 头注释，3 `#include "war3hook_internal.h"`，4 空行。
- **5 `#ifndef DISABLED_DRAW`，1676 `#endif // DISABLED_DRAW`：整个文件的函数都在这一个守卫里。**（`DISABLED_DRAW` 目前没有被定义，所以这些代码参与编译。）
- 6–525：`processAndDrawText`、`getSwitchPreset`、`processAndDrawSwitch`、`getSliderPreset`、`processAndDrawSlider`、`getProgressBarPreset`、`processAndDrawProgressBar`、`beginClip`、`endClip`（9 个）。
- 526–929：键码转换 `vkCodeToKeyText`、`war3BaseKeyFromText`、`war3BaseKeyToText`、`keyTextToWar3Code`、`war3CodeToKeyText`，以及 `getInputPreset`、`processAndDrawInput`（7 个）。
- 930–1675：`getComboPreset`；942–953 有两段带日期的用户注释、**两个文件级 `static` 辅助函数 `uiHasCjk`（944）与 `drawComboText`（947）**和一行局部声明 `DWORD lerpColor(DWORD from, DWORD to, float t);`（946）；然后 `processAndDrawComboBox`、`drawComboBoxDropdown`、`getCheckBoxPreset`、`processAndDrawCheckBox`、`processAndDrawCheckBoxGroup`、`getRadioBtnPreset`、`processAndDrawRadioBtn`、`processAndDrawLabel`（共 11 个定义，含 2 个 `static`）。
- `uiHasCjk` / `drawComboText` 只在 ComboBox 那一段用（950、1110、1182 行），整个仓库别处没有引用，跟着 ComboBox 走。
- 切口：525、929 都是空行（在 `}` 之后）。
- Claude 查过：所有非 `static` 函数在 `hooker/war3hook*.h` 里都有声明，**不需要新头文件**。
- 文件以 `#endif // DISABLED_DRAW` + CRLF 结尾，最后没有空行。

## 基线

- War3Launcher `main@1c151fa`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 1c151fa` 只解编译需要的目录到 `C:\War3Build\b6r`），**别从主工作区复制**。C: 空间紧，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### R1：`war3hook_overlay_widgets.cpp` 拆成 3 个文件

| 文件 | 基线行 | 内容 |
|---|---|---|
| `hooker/war3hook_overlay_widgets.cpp`（保留） | 1–525 | Text、Switch、Slider、ProgressBar、裁剪区（9 个） |
| `hooker/war3hook_overlay_widgets_input.cpp` | 526–929 | 键码文字转换、Input 输入框（7 个） |
| `hooker/war3hook_overlay_widgets_choice.cpp` | 930–1675 | ComboBox（含 2 个 `static` 辅助、`lerpColor` 局部声明和那两段注释）、CheckBox、CheckBoxGroup、RadioBtn、Label（11 个） |

规则：

1. 每个函数**整个原样**搬走，相对顺序不变；切口处的空行归前一段。942–953 那一段（注释 + 2 个 `static` + `lerpColor` 声明）原样跟着 ComboBox 进 `_choice`。
2. **`DISABLED_DRAW` 守卫**：这是本批唯一允许新增的代码行。
   - 保留文件：5 行 `#ifndef DISABLED_DRAW` 不动；在 525 行（空行）之后补一行 `#endif // DISABLED_DRAW` 作为文件最后一行（CRLF 结尾，后面不再有空行，与原文件结尾一致）。
   - `_input`：`#include` 和一个空行之后是 `#ifndef DISABLED_DRAW`，然后 526–929，最后一行 `#endif // DISABLED_DRAW`。
   - `_choice`：`#include` 和一个空行之后是 `#ifndef DISABLED_DRAW`，然后 930–1676（原文件的 `#endif // DISABLED_DRAW` 就是这个文件的最后一行）。
   - 三个文件里每一个函数都必须仍在 `DISABLED_DRAW` 守卫之下，守卫写法与原文件逐字节一致。
3. 不加 / 删 / 改任何 `static`；**不新建头文件**，`war3hook_internal*.h`、`war3hook.h` 不改。编译时要是发现缺声明，**停下来写进 `DESIGN.md`**，不要自己加。
4. 新文件开头：两行头注释 → `#include "war3hook_internal.h"` → 一个空行（与原文件 4 行一致）→ `#ifndef DISABLED_DRAW`。头注释：`// <文件名> —— D3D/OGL 叠加层控件原语：<本文件内容>`、`// 由 war3hook_overlay_widgets.cpp 按控件类别拆分；共享声明见 war3hook_internal.h`。保留文件第 1 行说明注释改成新的实际内容，第 2 行不动。
5. 函数名、绘制参数、颜色常量、字符串（含中文）、注释（含带日期的用户注释）一律不变。
6. `CMakeLists.txt`：2 个新 `.cpp` 登记在 `War3Hook` 目标里 `hooker/war3hook_overlay_widgets.cpp` 正下面（`_choice` 在 `_input` 前）；只改这一块。开工前 `ls hooker/war3hook_overlay_widgets*` 确认没有撞名。
7. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch6r.py`：输入干净的 War3Launcher 根目录，按锚点切分：`std::wstring vkCodeToKeyText(WPARAM wParam)` 与 `ComboColors getComboPreset(ColorStyle style)` 两个定义行（切口在它们之前），不按行号；任一锚点找不到或出现两次就报错退出；切口处括号深度不为 0、或 `#if` 栈不是恰好 `[DISABLED_DRAW]` 也报错退出。写出新文件与 diff。

## 硬性约束

- **只动**：`hooker/war3hook_overlay_widgets.cpp`、上面 2 个新 `.cpp`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_internal*.h`、`hooker/war3hook.h`、其他 `hooker/war3hook_*.cpp`（尤其 `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、其他 `war3hook_overlay_*.cpp`）、`loader/`、`components/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」（例如 946 行的局部声明挪进头文件），疑点只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6r.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行与拆分后全部行比较；只允许多出新文件头注释、`#include`、空行、2 个新 `#ifndef DISABLED_DRAW` 与 2 个新 `#endif // DISABLED_DRAW`，以及保留文件第 1 行的改写。
2. **定义完整**：27 个顶层定义（含 2 个 `static`）与 `lerpColor` 声明行各在新文件里作为连续块出现一次、逐字节相同；输出「名字 → 新文件 → 起止行」。
3. **符号表**：`/GL-` 单编原文件与 3 个新文件，`dumpbin /symbols`：原文件 obj 的外部定义符号集合 = 3 个新 obj 的并集，不缺不多；除头文件内联成员外没有重复定义；`uiHasCjk` / `drawComboText` 只在 `_choice` 的 obj 里、且仍是 `Static`。
4. **预处理守卫栈**：每个原文件行所在的 `#if` 栈与原文件一致（全部函数仍在 `DISABLED_DRAW` 之下）；3 个文件各自 `#if` / `#endif` 配平。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 全量。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6r.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6r\`：

- `R1-hook-overlay-widgets-split.diff`
- `tools/split_batch6r.py`、`tools/verify_batch6r.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段 0 失败、钩子个数与拆分前一致。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局：游戏内叠加层面板照常画出（Switch / Slider / ComboBox / CheckBox 等控件），用被动截图（PrintWindow）对比拆分前后同一面板。
- `Test-RoomFlow.ps1`；退出 Launcher 一次，无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6r-hook-overlay-widgets-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 各控件 `get*Preset` + `processAndDraw*` 样板抽象：本批只搬不改，可在 `DESIGN.md` 写建议。
- `war3hook_overlay_panels.cpp`、`war3hook_overlay_hud.cpp`：以后再排。
- `war3hook_lobby.cpp`（最近一个月改动频繁）、`war3hook_ipc.cpp`、`war3hook_jass.cpp`：先不排。
- `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`：用户正在改，不排。
