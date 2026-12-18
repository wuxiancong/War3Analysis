# Gemini 任务：重构 Batch 6i：Launcher `hooker/war3hook_engine.cpp` 按子系统拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1h（War3Launcher `managers/SettingsManager.cpp` 拆分，见 `grok-refactor-batch1h.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：6h（`war3hook_jass.cpp` 按钩子拆 4 个文件）已合入 `1ed779e`。你的补丁这次在 `core.autocrlf=true` 下生成，`git apply --cached` 直接可用，Claude 就是这样分批暂存提交的，**本批照旧**。
- 编号：Gemini 自己的序列（… 6g、6h、**6i**）；Grok 单独 `Grok Batch 1a…`。见 `refactor-batch-numbering.md`。
- 风格同 6f / 6h：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_engine.cpp`（4,453 行）是 hook 的底层：Inline Hook 安装 / 卸载与指令修正、IAT / 导入表查找、按版本偏移 + 特征码定位钩子地址、偏移自检，后面还挂着战网界面事件分派、聊天发送与命令动作。三个段落标记（第 7、625、1223 行）把前两个子系统分清楚了，但第三段「Hook 地址查找功能」一直写到文件末尾（3,230 行），里面混了四件不相干的事。本批把第三段按内容再分开。最近 14 天只改过 3 次，冲突风险低。

## 基线

- War3Launcher `main@bfb0875`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai_jungle_axe*.inl`、`war3hook_ai_tranquil.inl`、`war3hook_ai_treecut.inl`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive bfb0875` 只解编译需要的目录到 `C:\War3Build\b6i`），**别从主工作区复制**。C: 只剩约 3 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### I1：`war3hook_engine.cpp` 拆成 5 个文件

以函数为切点（行号是 Claude 在基线上量的，开工前自己再核；可按实际依赖微调，调整写进 `DESIGN.md`）：

| 文件 | 内容（基线行号约） |
|---|---|
| `hooker/war3hook_engine.cpp`（保留） | 文件头、「Inline Hook 核心功能」段（6–623：安装 / 卸载、`fixRelativeInstructions`、`rebuildAndFixInstructions`、`inlineHookFilter`）、「IAT 查找功能实现」段（624–1221：导入表 / 延迟导入表 / 导出表查找、`getAddressByD3dVTableIndex`、日志与内存比对辅助、`resolveFunctionAddress`） |
| `hooker/war3hook_engine_offsets.cpp` | 「Hook 地址查找功能」段首（1222）… `findVersionOffsetEx`（1793–1829）：`getHookAddressAndRVAWhenCall`、`findOffsetBySigns*`、`findVersionOffsetCore`（含 1405–1611 的匿名命名空间）、`findVersionOffset*` 各重载 |
| `hooker/war3hook_engine_offsettest.cpp` | `#ifndef DISABLED_TEST`（1831）… 对应 `#endif`（2908）**整块**：`find*Members`、`findPatternAsync`、堆特征扫描、`printSnapshotResult`、偏移自检 `findVersionOffset()` |
| `hooker/war3hook_engine_battlenet.cpp` | `destroyMainMenuFrame`（2910）… `trigerHeroIconsTextureCreation`（3461–3600）：主菜单销毁、战网主界面 / 聊天 / 加入 / 房间事件分派与 naked 跳板、`assemblyMonitor`、英雄图标贴图触发 |
| `hooker/war3hook_engine_actions.cpp` | `chatSendInternal`（3601）… 文件末尾（`sendMapCommand`，4359–4453）：聊天发送、聊天栏分派、命令动作入队与发送、目标点击、选英雄、地图命令 |

规则（同 6h）：

1. 切点只能落在两个顶层定义之间；函数前紧贴的说明注释跟着函数走。每段**整段原样**搬走，各新文件内保持原相对顺序。三个 `// ====` 段落标记跟着它后面的段走（第三个标记进 `war3hook_engine_offsets.cpp`）。
2. 本文件**没有 `static`**；匿名命名空间（1405–1611）只能整块跟 `findVersionOffsetCore` 走。若它的内容被其他新文件用到，停下来写进 `DESIGN.md`，不要改成外部链接。
3. `#ifndef DISABLED_TEST` 块（1831–2908）**整块**进 `war3hook_engine_offsettest.cpp`，块内一行都不改；新文件除头注释与 `#include` 外全部内容都在这个守卫里。其他 `#ifdef ENABLED_LOG` / `#if defined(_MSC_VER)` 块一律不得切开。
4. naked 跳板与它调用的函数必须在同一个文件（MinGW 的 `"m"(...)` 约束依赖可见声明），**一个字节都不改**。
5. 跨文件共享的声明：先看 `war3hook_internal.h` 与已有的 `war3hook_internal_engine.h` 是否已经声明；缺的只加进 `war3hook_internal_engine.h`，逐个列进 `DESIGN.md`。**不新增全局变量**，不改任何全局的定义位置、初值与类型。
6. 函数名、全局变量名、日志字符串（含 emoji、`├─ │ └─`）、`PERF_FUNCTION()` 位置一律不变。
7. 新文件开头两行注释照 6h：`// <文件名> —— <内容>`、`// 由 war3hook_engine.cpp 按子系统拆分；共享声明见 war3hook_internal.h`，再 `#include "war3hook_internal.h"`（需要时加 `war3hook_internal_engine.h`）。保留文件第 1 行说明注释改成新的实际内容。
8. `CMakeLists.txt`：新文件登记在 `hooker/war3hook_engine.cpp` 下面，按文件名排序；只改 `War3Hook` 目标块。
9. 编码与换行：UTF-8（无 BOM）+ CRLF。

### 生成脚本

交付 `tools/split_batch6i.py`：输入干净的 War3Launcher 根目录，按**函数签名与段落标记文本**（不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出。

## 硬性约束

- **只动**：`hooker/war3hook_engine.cpp`、上面 4 个新 `.cpp`、（如需要）`hooker/war3hook_internal_engine.h`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_ai*`、`hooker/war3hook.cpp`、`hooker/war3hook.h`、其他 `hooker/war3hook_internal*.h`、`hooker/war3hook_offsets.cpp`、`hooker/war3hook_proto_*.cpp`、`hooker/war3hook_jass*.cpp`、`hooker/war3hook_process*.cpp`、`loader/`、`components/`、任何 `.qml`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」（例如 `trigerHeroIconsTextureCreation`、`battleNetChatEventsDispatch3EWraper` 的拼写也不改），疑似 bug 只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6i.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）⊆ 拆分后全部行；多出 / 少掉的行逐行列出，只允许文件头注释、`#include`、新增声明、保留文件第 1 行。
2. **块完整**：每个顶层定义（函数、匿名命名空间、`#ifndef DISABLED_TEST` 整块）在新文件里作为连续块逐字节出现，输出「定义 → 新文件 → 起止行」。
3. **符号表**：`dumpbin /symbols`（临时关 `/GL` 单编这几个 obj）比对外部符号集合，只允许多出 `DESIGN.md` 列的；匿名命名空间里的符号不得变成外部符号。
4. **预处理守卫栈**：每个定义在原文件与新文件里的 `#if` 栈相同。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 目标全量。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6i.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6i\`：

- `I1-hook-engine-split.diff`
- `tools/split_batch6i.py`、`tools/verify_batch6i.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段「全部成功」、0 失败（验证 Inline Hook 核心、IAT 查找、偏移定位）。
- `Scripts\Start-AiGame.ps1 -Hero cm`：战网大厅 → 建房 → 进局（验证战网事件分派、`sendMapCommand`、`sendHeroPickAction`）；进局后 `say` 一句（验证 `chatSendGeneral`）。
- `War3Bot\test\scripts\Test-RoomCommands`、`Test-ChatTranslateSend`（聊天发送链路）。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6i-hook-engine-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 偏移自检 `findVersionOffset()`（约 810 行，逐个 `performOffsetTest`）改成表驱动：先拆文件，另排。
- 8 个 `GameShowTooltipMessage_*` 合并（6h `DESIGN.md` 第 5 节的分析）：另排。
- `war3hook.cpp`、`war3hook_game.cpp`、`war3hook_threads.cpp`：下批候选。
- `war3hook_ai*`：用户正在改，不排。

## 完成说明

已完成（Gemini 4 Neon）。基线 `War3Launcher main@bfb0875`（`core.autocrlf=true`）。零可见行为变化，未改主仓库，未提交、未推送，未启动 bnetd / War3Bot / War3Launcher / war3，主工作区原有未提交改动未带入补丁，临时目录 `C:\War3Build\b6i*` 已全部清理。

交付清单（字节大小）：

- `patches/refactor-batch6i/I1-hook-engine-split.diff` — 254943
- `patches/refactor-batch6i/tools/split_batch6i.py` — 7216
- `patches/refactor-batch6i/tools/verify_batch6i.py` — 15280
- `patches/refactor-batch6i/MOVE-CHECK.md` — 3762
- `patches/refactor-batch6i/DESIGN.md` — 4303
- `patches/refactor-batch6i/README.md` — 5064
- `analyses/refactor-batch6i-hook-engine-split.md` — 2420
- `analyses/refactor-batch6i-hook-engine-split-mindmap.md` — 1375

校验结果摘要：
- `war3hook_engine.cpp`（4,453 行）拆为 5 个子系统文件（`war3hook_engine.cpp` 1,221 行、`offsets` 614 行、`offsettest` 1,084 行、`battlenet` 696 行、`actions` 858 行）；匿名命名空间整块迁入 `war3hook_engine_offsets.cpp`，`#ifndef DISABLED_TEST` 整块迁入 `war3hook_engine_offsettest.cpp`，`war3hook_internal_engine.h` 零改动。
- `verify_batch6i.py` 全门禁 PASS：行多重集 PASS（仅更新保留文件第 1 行标题 + 4 个新文件头 2 行注释与 `#include`）、68/68 顶层块（含匿名命名空间）与 `#ifndef DISABLED_TEST` 整块逐字节匹配、68/68 预处理守卫栈一致、真实 COFF `dumpbin /symbols` 外部符号 `288 -> 288`（`missing=0, extra=0`，匿名命名空间符号零外泄）、字符串字面量 `661/661`、全部 5 个文件 UTF-8 无 BOM + CRLF。
- 在 `core.autocrlf=true` 干净基线 `bfb0875` 上，`I1-hook-engine-split.diff`（标准 LF，`crlf=0`）同时通过 `git apply --check`、`git apply --cached --check` 与 `git apply`（均 exit 0），应用后 6 个文件与生成树逐字节一致；`split_batch6i.py` 重放产出的 diff 与交付文件（254,943 B）逐字节 100% 相同。
- MSVC 32-bit Release（Ninja `-j2`，`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）全量编过整个 `War3Launcher`，0 error、0 新增 `warning C`。
- MinGW 32-bit Release（Ninja `-j2`）全量编过整个 `War3Hook` 目标（49/49，链接生成 `hook.dll`），0 error、`war3hook_engine*.cpp` 0 warning。
- 实机回归清单已写入 `DESIGN.md`，留待 Claude 复核与合入。

## Claude 复核与合入（2026-12-18）

- 复核：干净基线 `bfb0875`（CRLF、`core.autocrlf=true`）上 `git apply --cached --check` 与 `git apply` 都通过，与 Grok 1h 依次应用不冲突。84 个顶层块逐字节各在一个文件，`#if` 守卫一致（唯一差别是改写的第 1 行标题），664 条字符串不变；匿名命名空间整块在 offsets，`#ifndef DISABLED_TEST` 整块在 offsettest；5 个文件用真实 MSVC 参数单编 0 警告；`split_batch6i.py` 重放与交付 diff 逐字节相同。
- 编译：MSVC 全量 0 警告；MinGW `War3Hook` 全量编过并链接。
- 实机：1.27 / 1.24.4 / 1.26 各 98 个钩子、0 失败、「全部成功」（1.24.4 第一次 97 个：`IX86ver1.dll` 等待 3 秒超时跳过一个钩子，那段在 `war3hook_process.cpp`、本批没动，重跑 98 个）；`Start-AiGame -Hero cm` 进局，`say` 一句经游戏聊天事件分派；Test-RoomCommands 25/25、Test-ChatTranslateSend 10/10。
- 未覆盖：卸载段只在 war3 正常退出时写，本次未核。
- 合入：War3Launcher `a8f1672`。
