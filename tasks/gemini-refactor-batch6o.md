# Gemini 任务：重构 Batch 6o：Launcher `hooker/war3hook_ui_bnet.cpp` 按界面拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Grok 和 Gemini 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1n（War3Launcher `managers/NetworkManager_Helpers.cpp` 拆分，见 `grok-refactor-batch1n.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：6n（`war3hook_overlay.cpp` 拆 6 个文件）已合入 `02a2956`；三个版本钩子全部安装成功，局内叠加层截图与拆分前一致。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Gemini 自己的序列（… 6m、6n、**6o**）；Grok 单独 `Grok Batch 1a…`。见 `refactor-batch-numbering.md`。
- 做法照 6k … 6n：纯机械搬移、零可见行为变化、每步编译校验；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_ui_bnet.cpp`（2,269 行）是 Batch 6f 从 `war3hook_ui.cpp` 拆出来的战网界面钩子：4 个界面隐藏钩子、登录焦点、连接对话框，以及战网主界面 / 聊天 / 加入 / 房间 5 个虚表钩子。每段结构相同（`hookXxx` / `unhookXxx` / `doSomeThingsBeforeCallXxx`，虚表段再加 `modifyXxxRenderAddress`），一共 11 段、40 个函数，之后只改过 1 次。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–2 头注释，3 `#include "war3hook_internal.h"`，4–5 空行。
- 11 段，每段以 3 行横幅开头（`// ====…`、`// <名字> Hook 实现`、`// ====…`），横幅前一行是空行。段起始行：6、163、303、460、620、890、1083、1340、1560、1776、2001。
- 每段 `unhook*` 里有 `#if defined(_MSC_VER)` / `#elif defined(__GNUC__)` / `#endif` 的内联汇编分支，原样搬，不拆。`LoginUIInitFocus` 段里有一处 `#ifdef ENABLED_LOG`。
- 唯一的文件级 `static`：最后一段（`GameBattleNetRoomVtable_`）里的 `static bool s_gameBattleNetRoomRenderFrameIsMethod`（2010）和 `static bool isGameDllCodeAddress(const void *p)`（2012），**只在这一段里用**，跟着这一段走，保持 `static`。
- Claude 查过：其余 39 个非 `static` 函数在 `hooker/war3hook*.h` 里都有声明，**不需要新头文件**。
- 文件以 `}` + CRLF + 一个空行（CRLF）结尾。

## 基线

- War3Launcher `main@4c7e4bd`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 4c7e4bd` 只解编译需要的目录到 `C:\War3Build\b6o`），**别从主工作区复制**。C: 只剩约 1.6 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### O1：`war3hook_ui_bnet.cpp` 拆成 4 个文件

| 文件 | 基线行 | 段 |
|---|---|---|
| `hooker/war3hook_ui_bnet.cpp`（保留） | 1–619 | `GameBnetMainUIHideFrames`、`GameBnetMainUIBackground`、`GameBnetChatUIHideFrames`、`GameBnetJoinUIHideFrames`——4 个界面隐藏钩子 |
| `hooker/war3hook_ui_bnet_login.cpp` | 620–1082 | `GameBnetLoginUIInitFocus`、`GameConnectDialogVtable_`——登录焦点、连接对话框 |
| `hooker/war3hook_ui_bnet_chat.cpp` | 1083–1775 | `GameBattleNetMainVtable_`、`GameBattleNetChatVtable1`、`GameBattleNetChatVtable2`——战网主界面与聊天虚表 |
| `hooker/war3hook_ui_bnet_room.cpp` | 1776–末尾 | `GameBattleNetJoinVtable_`、`GameBattleNetRoomVtable_`（含两个 `static`）——加入与房间虚表 |

规则：

1. 每段**整个原样**搬走（从横幅第一行到下一段横幅前的空行），相对顺序不变；切口处的空行归前一段。不拆任何一个 `#if … #endif`，不拆任何函数。
2. 不加 / 删 / 改任何 `static`；**不新建头文件**，`war3hook_internal*.h`、`war3hook.h` 不改。编译时要是发现缺声明，**停下来写进 `DESIGN.md`**，不要自己加。
3. 新文件开头：两行头注释 → `#include "war3hook_internal.h"` → 两个空行（与原文件 4–5 行一致）→ 原内容。头注释：`// <文件名> —— 战网界面 Hook：<本文件内容>`、`// 由 war3hook_ui_bnet.cpp 按界面拆分；共享声明见 war3hook_internal.h`。保留文件第 1 行说明注释改成新的实际内容，第 2 行不动。
4. 函数名、日志字符串（含中文、emoji、`├─ │ └─`）、注释、内联汇编一律不变。
5. `CMakeLists.txt`：3 个新 `.cpp` 登记在 `hooker/war3hook_ui_bnet.cpp` 下面，按文件名排序；只改 `War3Hook` 目标块。开工前 `ls hooker/war3hook_ui_bnet*` 确认新文件名没有撞名。
6. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch6o.py`：输入干净的 War3Launcher 根目录，按**横幅锚点**切分（`// GameBnetLoginUIInitFocus Hook 实现`、`// GameBattleNetMainVtable_ Hook 实现`、`// GameBattleNetJoinVtable_ Hook 实现` 这类横幅中间行，以实际文字为准；切口落在横幅第一行 `// ====` 之前），写出新文件与 diff；任一锚点找不到或出现两次就报错退出；切口处 `#if` 深度或括号深度不为 0 也报错退出。

## 硬性约束

- **只动**：`hooker/war3hook_ui_bnet.cpp`、上面 3 个新 `.cpp`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_internal*.h`、`hooker/war3hook.h`、`hooker/war3hook_ui*.cpp` 里的其他文件、`hooker/war3hook_lobby*.cpp`、`hooker/war3hook_ai*`、`hooker/war3hook_memhud.cpp`、`hooker/war3hook_ui_ingame.cpp`、`loader/`、`components/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点（11 段里重复的 hook / unhook 样板等）只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6o.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行与拆分后全部行比较；只允许多出新文件头注释、`#include`、空行，以及保留文件第 1 行的改写。
2. **段与函数完整**：11 段与 41 个定义（39 个非 `static` 函数 + `static` 函数 `isGameDllCodeAddress` + `static` 变量 `s_gameBattleNetRoomRenderFrameIsMethod`）各在新文件里作为连续块出现一次、逐字节相同；输出「段 / 函数名 → 新文件 → 起止行」。
3. **符号表**：`/GL-` 单编原文件与 4 个新文件，`dumpbin /symbols`：原文件 obj 的外部定义符号集合 = 4 个新 obj 的并集，不缺不多；除头文件内联成员外没有重复定义；两个 `static` 只在 `_room` 的 obj 里（`Static`）。
4. **预处理守卫栈**：每行所在的 `#if` 栈与原文件一致。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 全量（走 `__GNUC__` 内联汇编分支）。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6o.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6o\`：

- `O1-hook-ui-bnet-split.diff`
- `tools/split_batch6o.py`、`tools/verify_batch6o.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段 0 失败、钩子个数与拆分前一致（这 11 段的 hook 都在里面）。
- 进战网主界面、聊天频道、自定义游戏加入界面、建房进房（`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`），这些界面的隐藏 / 渲染替换正常；`Scripts\Start-AiGame.ps1 -Hero cm` 进局。
- 退出 Launcher 一次（走 `unhook*` 路径），无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6o-hook-ui-bnet-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 11 段 hook / unhook / 虚表替换的重复样板抽成模板或宏：本批只搬不改，可在 `DESIGN.md` 写建议。
- `war3hook_lobby.cpp`（最近一个月改过 15 次）、`war3hook_ipc.cpp`（一个函数约 770 行）、`war3hook_jass.cpp`（一个函数约 580 行）：以后再看。
- `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`：用户正在改，不排。
