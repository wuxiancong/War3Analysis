# Gemini 任务：重构 Batch 6j：Launcher `hooker/war3hook_gfx.cpp` 按钩子拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1i（War3Launcher `managers/ReplayManager.cpp` 拆分，见 `grok-refactor-batch1i.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：6i（`war3hook_engine.cpp` 按子系统拆 5 个文件）已合入 `a8f1672`；1.27 / 1.24.4 / 1.26 均 98 个钩子安装成功。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Gemini 自己的序列（… 6h、6i、**6j**）；Grok 单独 `Grok Batch 1a…`。见 `refactor-batch-numbering.md`。
- 风格同 6f / 6h：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_gfx.cpp`（3,193 行）是渲染相关钩子：输入键码、D3D / OpenGL 场景结束与重置、设备释放、精灵批处理、地图大小 / 帧率 / 录像倍速限制解除、光标位置、UI 元素绘制、模型几何、贴图句柄。17 个钩子段，每段以 `// <钩子名> Hook 实现` 段首注释（上下各一行 `// ====`）开头，形状同 6f / 6h 拆过的文件。最近 14 天只改过 2 次，冲突风险低。

## 基线

- War3Launcher `main@d22b8b9`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai_jungle_axe*.inl`、`war3hook_ai_tranquil.inl`、`war3hook_ai_treecut.inl`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive d22b8b9` 只解编译需要的目录到 `C:\War3Build\b6j`），**别从主工作区复制**。C: 只剩约 2.5 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### J1：`war3hook_gfx.cpp` 拆成 3 个文件

以段首注释为切点（行号是段名所在行，Claude 在基线上量的，开工前自己再核；可按实际依赖微调，调整写进 `DESIGN.md`）：

| 文件 | 放哪些段（基线段名行） |
|---|---|
| `hooker/war3hook_gfx.cpp`（保留） | `GameModifyInputKeyCodes_`（7）、`GameBeforeD3DXDoEndScene`（282）、`GameBeforeD3DXReSetScene`（446）、`GameBeforeD3DXReleaseRef`（579）、`GameBeforeOGLXDoEndScene`（711）、`GameBeforeOGLXReSetScene`（850）、`GameRenderSpriteBatching`（978）、`GameCommonGxDeviceCreate`（1490） |
| `hooker/war3hook_gfx_limits.cpp` | 「地图文件大小限制解除」（1185）、`GameFramePerSecUnLimit_1`（1719）、`GameReplayPlaySpeedLimit`（1930，录像 8x 上限） |
| `hooker/war3hook_gfx_draw.cpp` | `GameGetCursorPosWhenMove`（2108）、`GameExecuteUIElementDraw`（2375）、`GamePrepareGeosetObjects`（2637）、`GameGetD3DXTextureHandle`（2831）、`D3D8__________SetTexture`（3063）到文件末尾 |

规则（同 6h）：

1. 每段**整段原样**搬走（从段首 `// ====` 到下一段 `// ====` 之前），段内顺序不变；各新文件里段的相对顺序与原文件一致。
2. 两个跨段的顶层守卫**整块**跟它包住的段走，块内一行都不改：
   - `#ifndef DISABLED_DRAW`（280）… `#endif`（1182）包住 D3D 场景结束 … 精灵批处理这 6 段，留在保留文件；注意它从第一个段首标记**之前**开始。
   - `#ifndef DISABLED_HOOK`（2372）… `#endif`（2828）包住 UI 元素绘制与模型几何两段，进 `war3hook_gfx_draw.cpp`。
   其余 `#if defined(_MSC_VER)` / `#ifdef ENABLED_LOG` 等块不得切开。
3. 本文件**没有 `static`、没有匿名命名空间**；跨文件共享的声明先看 `war3hook_internal.h` 与已有的 `war3hook_internal_*.h` 是否已声明，缺的放进新头 `hooker/war3hook_internal_gfx.h`（没有就不建），逐个列进 `DESIGN.md`。**不新增全局变量**，不改任何全局的定义位置、初值与类型。
4. naked 跳板与它调用的函数必须在同一个文件（MinGW 的 `"m"(...)` 约束依赖可见声明），**一个字节都不改**。
5. 函数名、全局变量名、日志字符串（含 emoji、`├─ │ └─`）、`PERF_FUNCTION()` 位置一律不变；`D3D8__________SetTexture` 这类名字照原样。
6. 新文件开头两行注释照 6i：`// <文件名> —— <内容>`、`// 由 war3hook_gfx.cpp 按钩子拆分；共享声明见 war3hook_internal.h`，再 `#include "war3hook_internal.h"`（需要时加新头）。保留文件第 1 行说明注释改成新的实际内容。
7. `CMakeLists.txt`：新文件登记在 `hooker/war3hook_gfx.cpp` 下面，按文件名排序；只改 `War3Hook` 目标块。
8. 编码与换行：UTF-8（无 BOM）+ CRLF。

### 生成脚本

交付 `tools/split_batch6j.py`：输入干净的 War3Launcher 根目录，按**段首注释文本与守卫行**（不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出。

## 硬性约束

- **只动**：`hooker/war3hook_gfx.cpp`、上面 2 个新 `.cpp`、（如需要）`hooker/war3hook_internal_gfx.h`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_ai*`、`hooker/war3hook.cpp`、`hooker/war3hook.h`、其他 `hooker/war3hook_internal*.h`、`hooker/war3hook_offsets.cpp`、`hooker/war3hook_proto_*.cpp`、`hooker/war3hook_engine*.cpp`、`hooker/war3hook_jass*.cpp`、`hooker/war3hook_process*.cpp`、`hooker/war3hook_overlay.cpp`、`loader/`、`components/`、任何 `.qml`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑似 bug 只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6j.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）⊆ 拆分后全部行；多出 / 少掉的行逐行列出，只允许文件头注释、`#include`、新增声明、保留文件第 1 行。
2. **段完整**：17 个钩子段与两个跨段守卫块各在新文件里作为连续块逐字节出现，输出「段名 → 新文件 → 起止行」。
3. **符号表**：`dumpbin /symbols`（临时关 `/GL` 单编这几个 obj）比对外部符号集合，只允许多出 `DESIGN.md` 列的。
4. **预处理守卫栈**：每段在原文件与新文件里的 `#if` 栈相同（特别是 `DISABLED_DRAW` / `DISABLED_HOOK`）。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 目标全量。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6j.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6j\`：

- `J1-hook-gfx-split.diff`
- `tools/split_batch6j.py`、`tools/verify_batch6j.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段「全部成功」、0 失败。
- `Scripts\Start-AiGame.ps1 -Hero cm`：读图（地图大小限制解除）、进局后画面正常（`ui` / RemoteControl 截图，D3D 场景与 UI 绘制）、`borderless on` 再 `off` 一次（设备重置 `ReSetScene`）。
- 录像设置里「解除最大播放速率」相关钩子安装成功（日志）。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6j-hook-gfx-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- D3D 与 OpenGL 两套场景钩子合并：结构相似但跳板与偏移不同，本批只搬不并；可在 `DESIGN.md` 里写合并可行性分析。
- `war3hook_overlay.cpp`（3,528 行）、`war3hook.cpp`、`war3hook_game.cpp`、`war3hook_threads.cpp`：下批候选。
- `war3hook_ai*`：用户正在改，不排。

## 完成说明

（待 Gemini 填写）
