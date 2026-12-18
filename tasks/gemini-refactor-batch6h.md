# Gemini 任务：重构 Batch 6h：Launcher `hooker/war3hook_jass.cpp` 按钩子拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1g（War3Launcher `managers/RoomManager.cpp` 拆分，见 `grok-refactor-batch1g.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：6g（`war3hook_process.cpp` 按主题拆 6 个文件）已合入 `0d60e84`；1.27 / 1.24.4 / 1.26 均 98 个钩子安装成功，`buy` / `move` 与房间测试正常。
- 编号：Gemini 自己的序列（… 6f、6g、**6h**）；Grok 单独 `Grok Batch 1a…`。见 `refactor-batch-numbering.md`。
- 风格同 6f：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_jass.cpp`（5,119 行）和 6f 拆过的 `war3hook_lobby.cpp` 同一个形状：21 个钩子段（20 个 `Hook 实现` + `GameNetCommandAllyPingXY`），每段以 `// <钩子名> Hook 实现` 开头，各带 MSVC / GCC 两套 naked 跳板。其中 8 个 `GameShowTooltipMessage_1…8` 几乎同构（每段约 130 行），`GameNativeFuncEntryPoint` 单段 1,136 行。按钩子用途分到 4 个文件，边界清楚，最近 14 天只改过 3 次，冲突风险低。

## 基线

- War3Launcher `main@389f164`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai_jungle_axe*.inl`、`war3hook_ai_tranquil.inl`、`war3hook_ai_treecut.inl`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 389f164` 只解编译需要的目录到 `C:\War3Build\b6h`），**别从主工作区复制**。C: 只剩约 3 GB，结束删除临时目录。
- 注意：仓库 `core.autocrlf=true`（库里存 LF、工作区 CRLF）。6g 的 diff 是 CRLF 内容 + LF 库的 blob 哈希，`git apply` 到工作区没问题，但 `git apply --cached` 失败。本批请在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，并在 `README.md` 里写明你用的 autocrlf 设置。

## 要做的

### H1：`war3hook_jass.cpp` 拆成 4 个文件

以段首注释为切点（行号是 Claude 在基线上量的，开工前自己再核；可按实际依赖微调，调整写进 `DESIGN.md`）：

| 新文件 | 放哪些段（基线段首行） |
|---|---|
| `hooker/war3hook_jass.cpp`（保留） | `GameCameraPropertyGetter`（7）、`GameJassVariableSetter_1`（167）、`GameJassVariableSetter_2`（362）、`GameNativeFuncEntryPoint`（518）、`GameGxDeviceCreateResult`（1654） |
| `hooker/war3hook_jass_tooltip.cpp` | `GameSimpleButtonTexture_`（1992）、`GameShowTooltipMessage_1` … `_8`（2201 … 3137） |
| `hooker/war3hook_jass_registry.cpp` | `GameStringToHandleRegEnd`（1856）、`GameHandle2AgentRegistry`（3308）、`GameCurrentUnitSelection`（3643） |
| `hooker/war3hook_jass_ping.cpp` | `GameMinimapPreferencePtr`（3780）、`GameNetCommandAllyPingXY`（3903，小地图友军信号）、`GamePreferenceWriteValue`（4655）、`GamePlayerPingProcessing`（4882） |

规则（同 6f）：

1. 每段**整段原样**搬走（段首注释到下一个段首为止），段内顺序不变；各新文件里段的相对顺序与原文件一致。
2. 文件内 19 个 `static` 函数 / 常量：只被一个新文件用的跟着走、保持 `static`；被多个新文件用的去掉 `static`，在新头文件 `hooker/war3hook_internal_jass.h` 里声明，逐个列进 `DESIGN.md`；没有就不建头文件。**不新增全局变量**，不改任何全局的定义位置、初值与类型。
3. naked 跳板（`#if defined(_MSC_VER)` … `#endif` 两套）与它调用的 `doSomeThings...` / `modify...` 函数必须在同一个文件（MinGW 的 `"m"(...)` 约束依赖可见声明），**一个字节都不改**。
4. `#ifdef ENABLED_LOG` / `ENABLED_NATIVE_FUNC_STATS` 等条件编译块不得切开；若切点落在块内，整块跟同一个文件走，必要时补一对相同守卫，写进 `DESIGN.md`。
5. 函数名、全局变量名、日志字符串（含 emoji、`├─ │ └─`）、钩子安装 / 卸载顺序（在 `war3hook.cpp` 任务表，不在本批范围）一律不变。
6. 新文件开头两行注释照 6g：`// <文件名> —— <内容>`、`// 由 war3hook_jass.cpp 按钩子拆分；共享声明见 war3hook_internal.h`，再 `#include "war3hook_internal.h"`（需要时加 `war3hook_internal_jass.h`）。保留文件第 1 行说明注释改成新的实际内容。
7. `CMakeLists.txt`：新文件登记在 `hooker/war3hook_jass.cpp` 下面，按文件名排序；新头文件（如有）登记在 `hooker/war3hook_internal_lobby.h` 附近。
8. 编码与换行：UTF-8（无 BOM）+ CRLF。

### 生成脚本

交付 `tools/split_batch6h.py`：输入干净的 War3Launcher 根目录，按**段首注释文本**（不按行号）切分并写出新文件与 diff；找不到锚点报错退出。基线前进后 Claude 重跑即可。

## 硬性约束

- **只动**：`hooker/war3hook_jass.cpp`、上面 3 个新 `.cpp`、（如需要）`hooker/war3hook_internal_jass.h`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_ai*`、`hooker/war3hook.cpp`、`hooker/war3hook.h`、其他 `hooker/war3hook_internal*.h`、`hooker/war3hook_offsets.cpp`、`hooker/war3hook_proto_*.cpp`、`hooker/war3hook_process*.cpp`、`loader/`、`components/`、任何 `.qml`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑似 bug 只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6h.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）⊆ 拆分后全部行；多出 / 少掉的行逐行列出，只允许文件头注释、`#include`、新头文件声明、补的守卫、去掉 `static` 的行。
2. **段完整**：21 个钩子段各在新文件里作为连续块逐字节出现，输出「段名 → 新文件 → 起止行」。
3. **符号表**：`dumpbin /symbols`（临时关 `/GL` 单编这几个 obj）比对外部符号集合，只允许多出 `DESIGN.md` 列的。
4. **预处理守卫栈**：每段在原文件与新文件里的 `#if` 栈相同。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 目标全量（`389f164` 已修好 MinGW 的 `fscanf_s`，现在能整体编过）。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check` / `git apply` 原样输出；`split_batch6h.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6h\`：

- `H1-hook-jass-split.diff`
- `tools/split_batch6h.py`、`tools/verify_batch6h.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段「全部成功」、0 失败。
- `Scripts\Start-AiGame.ps1 -Hero cm`：进局后鼠标悬停物品 / 技能出提示框（`ui` 截图或日志里 `ShowTooltipMessage` 记录）、选中单位（`CurrentUnitSelection`）、`minimap ping` 一次（`NetCommandAllyPingXY`）、`minimap move` 一次。
- `War3Bot\test\scripts\Test-RoomFlow`、`Test-RoomCommands`。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6h-hook-jass-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `GameNativeFuncEntryPoint` 段内部（1,136 行）拆函数：先拆文件，函数内部另排。
- 8 个 `GameShowTooltipMessage_*` 段合并去重：结构相似但偏移、跳板不同，本批只搬不并；可在 `DESIGN.md` 里写合并可行性分析供下批参考。
- `war3hook_engine.cpp`、`war3hook.cpp`、`war3hook_game.cpp`：下批候选。
- `war3hook_ai*`：用户正在改，不排。

## 完成说明

（待 Gemini 填写）
