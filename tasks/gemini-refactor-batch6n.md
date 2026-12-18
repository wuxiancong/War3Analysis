# Gemini 任务：重构 Batch 6n：Launcher `hooker/war3hook_overlay.cpp` 按子系统拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1m（War3Launcher `managers/NetworkManager_Commands.cpp` 拆分，见 `grok-refactor-batch1m.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：6m（`war3hook_offsets.cpp` 拆 5 个文件）已合入 `133cf61`；三个版本的 `offsets_dump.log` 拆分前后逐字节相同。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Gemini 自己的序列（… 6l、6m、**6n**）；Grok 单独 `Grok Batch 1a…`。见 `refactor-batch-numbering.md`。
- 做法照 6k / 6l / 6m：纯机械搬移、零可见行为变化、每步编译校验；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_overlay.cpp`（3,528 行）是 hook 的 D3D / OpenGL 叠加层：控件初始化、OpenGL 模拟 D3D 接口、圆角矩形与文字绘制、贴图加载、资源扫描与贴图导出。Batch 5d 拆过一次，还剩 3,500 行、89 个函数、5 个子系统混在一起。最近一个月改过 10 次，**本批基线之后用户不会同时改它**。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–2 头注释，3 `#include "war3hook_internal.h"`，4–5 空行。
- **6 行 `#ifndef DISABLED_DRAW` 到 3514 行 `#else`** 包住全部真实实现；3515–3527 是 `#else` 分支的 13 个空桩（`startupGDIPlus`、`shutdownGDIPlus`、`forceConstrainUI` …），3528 `#endif`。
- 没有 `static` 函数、文件级变量、匿名命名空间。Claude 查过：`DISABLED_DRAW` 分支里的 89 个函数名在 `hooker/war3hook*.h` 里**都有声明**，所以分到不同文件后互相调用不需要新声明，**不需要新头文件**。
- 内部条件编译：`ENABLED_LOG`、`ENABLED_TEST_DRAW`（函数体内）、`ENABLED_TEST_DRAW_FIRST`，以及 4 段资源扫描 `#ifdef GET_TEXTURE_LIST`（2180–2415）、`GET_GEOSET_LIST`（2815–2978）、`GET_OPAQUELAYER_LIST`（2979–3093）、`GET_MATERIAL_LIST`（3094–3361）、`GET_MODEL_LIST`（3362–3513）。

## 基线

- War3Launcher `main@9a17f2e`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 9a17f2e` 只解编译需要的目录到 `C:\War3Build\b6n`），**别从主工作区复制**。C: 只剩约 1.6 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### N1：`war3hook_overlay.cpp` 拆成 6 个文件

| 文件 | 基线行 | 内容 |
|---|---|---|
| `hooker/war3hook_overlay.cpp`（保留） | 1–261；695–1183；2016–2179；3514–3528 | `initD3DGlobals`、`initClassicPanel` / `initTextureButton` / `initClassicButton` / `initDangerButton`、`initD3DContext`；`logD3DError` … `getTransformedUV`（D3D 日志、渲染类型、状态保护、文字定位、UI 约束、颜色插值、鼠标锁）；`initOverlayUILayout`、`drawOverlayAllItems`；`#else` 空桩与结尾 `#endif` |
| `hooker/war3hook_overlay_ogl.cpp` | 262–694 | `oglHasContext` … `oglApplyStateProtection`：OpenGL 模拟 D3D 渲染状态、纹理对象、`oglLoadApi`、`initOGLGlobals` / `initOGLContext` / `releaseOGLResources` |
| `hooker/war3hook_overlay_draw.cpp` | 1184–1627 | `drawMultiLayerRoundedRect`、`drawRoundedUIRect`、`drawUIRect`、`drawUIText`、`drawRoundedUIText`、`measureText` |
| `hooker/war3hook_overlay_texture.cpp` | 1628–2015 | `isValidD3DAddress`、`loadAllTextures`、`loadTexture`、`getTexture`、`safeReleaseResource`、`releaseAllTextures`、`releaseD3DResources`、GDI+ 启停、`loadTextureUsingGDIPlus`、`createTextTexture` |
| `hooker/war3hook_overlay_export.cpp` | 2416–2814 | `normalizePath`、`getSafeFileName`、`getEncoderClsid`、`findRealD3DTextureByPath`、`pushTextureToSaveQueue`、`enqueueIconConvertRequest`、`saveTextureAsPng`、`saveTextureAsBmp` |
| `hooker/war3hook_overlay_scan.cpp` | 2180–2415；2815–3513 | 5 段 `GET_*_LIST` 资源扫描整段（各自的 `#ifdef … #endif` 原样带上） |

规则：

1. 每段**整个原样**搬走，相对顺序不变；切口处的空行归前一段。不拆任何一个 `#if … #endif`，不拆任何函数。
2. **`DISABLED_DRAW` 守卫**：5 个新文件的内容外面各包一层 `#ifndef DISABLED_DRAW` / `#endif`（与原文件第 6 行写法相同）。保留文件保持 `#ifndef DISABLED_DRAW` … `#else` 空桩 … `#endif` 结构，空桩一个字符都不改、不搬。
3. 不加 / 删 / 改任何 `static`；**不新建头文件**，`war3hook_internal*.h`、`war3hook.h` 不改。编译时要是发现缺声明，**停下来写进 `DESIGN.md`**，不要自己加。
4. 新文件开头：两行头注释 → `#include "war3hook_internal.h"` → 空行 → `#ifndef DISABLED_DRAW` → 原内容 → `#endif`。头注释：`// <文件名> —— D3D/OGL 叠加层：<本文件内容>`、`// 由 war3hook_overlay.cpp 按子系统拆分；共享声明见 war3hook_internal.h`。保留文件第 1 行说明注释改成新的实际内容，第 2 行不动。
5. 函数名、日志字符串（含中文、emoji、`├─ │ └─`）、注释一律不变。
6. `CMakeLists.txt`：5 个新 `.cpp` 登记在 `hooker/war3hook_overlay.cpp` 下面，按文件名排序；只改 `War3Hook` 目标块。
7. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch6n.py`：输入干净的 War3Launcher 根目录，按**函数签名锚点**切分（`bool oglHasContext()`、`void logD3DError(int result)`、`void drawMultiLayerRoundedRect(`、`bool isValidD3DAddress(`、`void initOverlayUILayout()`、`#ifdef GET_TEXTURE_LIST`、`std::string normalizePath(`、`#ifdef GET_GEOSET_LIST`、`#else` 后紧跟 `void startupGDIPlus() {` 那一行，不按行号），写出新文件与 diff；任一锚点找不到或出现两次就报错退出；切口处 `DISABLED_DRAW` 以外的 `#if` 深度或括号深度不为 0 也报错退出。

## 硬性约束

- **只动**：`hooker/war3hook_overlay.cpp`、上面 5 个新 `.cpp`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_internal*.h`、`hooker/war3hook.h`、已有的 `hooker/war3hook_overlay_hud.cpp`、`war3hook_overlay_panels.cpp`、`war3hook_overlay_physics.cpp`、`war3hook_overlay_widgets.cpp`、`hooker/war3hook_ai*`、`hooker/war3hook_memhud.cpp`、`hooker/war3hook_ui_ingame.cpp`、`loader/`、`components/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。（开工前 `ls hooker/war3hook_overlay*` 确认新文件名没有和现有文件撞名，撞了就停下来报告。）
- **零可见行为变化**；不做「顺手修复」，疑点只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6n.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行与拆分后全部行比较；只允许多出新文件头注释、`#include`、空行、5 对 `#ifndef DISABLED_DRAW` / `#endif`，以及保留文件第 1 行的改写。
2. **函数完整**：89 个函数（加 13 个空桩）各在新文件里作为连续块出现一次、逐字节相同；输出「函数名 → 新文件 → 起止行」。
3. **符号表**：`/GL-` 单编原文件与 6 个新文件，`dumpbin /symbols`：原文件 obj 的外部定义符号集合 = 6 个新 obj 的并集，不缺不多；除头文件内联成员（如 6m 复核时见到的 `TrampolineAllocator::g_pools`）外没有重复定义。
4. **预处理守卫栈**：每行所在的 `#if` 栈与原文件一致（新文件外层的 `DISABLED_DRAW` 算作与原文件第 6 行对应）。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 全量；另**定义 `DISABLED_DRAW`** 单编 6 个文件（只有保留文件的空桩有内容）。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6n.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6n\`：

- `N1-hook-overlay-split.diff`
- `tools/split_batch6n.py`、`tools/verify_batch6n.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段 0 失败、钩子个数与拆分前一致。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局：局内叠加层面板、按钮、文字、贴图正常显示（截图对比拆分前），没有贴图丢失或错位。
- 窗口模式切换一次（`borderless on` / `off`），叠加层重建无崩溃；退出 Launcher 无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6n-hook-overlay-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 绘制函数里重复的顶点构造抽成辅助函数、OpenGL 模拟层改成独立类：本批只搬不改。
- `war3hook.cpp`、`war3hook_game.cpp`（`registerGlobalVariables` 一个函数约 1,900 行）、`war3hook_threads.cpp`（一个函数约 1,600 行）：要先拆函数内部，以后再排。
- `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`：用户正在改，不排。
