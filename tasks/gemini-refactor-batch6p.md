# Gemini 任务：重构 Gemini Batch 6p：Launcher `hooker/war3hook_lobby_list.cpp` 按钩子拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-19
- 用户原话：「继续给 Gemini  和  Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1o（War3Launcher `managers/RoomManager_Receive.cpp` 拆分，见 `grok-refactor-batch1o.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：6o（`war3hook_ui_bnet.cpp` 拆 4 个文件）已合入 `db522e2`；三个版本钩子全部装上，房间测试全过。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Gemini 自己的序列（… 6n、6o、**6p**）；Grok 单独 `Grok Batch 1a…`。提交标题会写「重构 Gemini Batch 6p：…」。见 `refactor-batch-numbering.md`。
- 做法照 6k … 6o：纯机械搬移、零可见行为变化、每步编译校验；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_lobby_list.cpp`（2,121 行）是 Batch 6f 从 `war3hook_lobby.cpp` 拆出来的战网大厅钩子：大厅新闻、热键、发聊天、进自定义游戏、房间列表、建房 / 开主机、完成游戏列表，共 11 段，之后只改过 1 次。与 6o 一样每段都是「横幅 + `kHookDesc_*` 描述 + `hook*` / `unhook*` / `doSomeThingsBeforeCall*`」。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–2 头注释，3 `#include "war3hook_internal.h"`，4 `#include "war3hook_internal_lobby.h"`，5 空行。
- 11 段，每段以 3 行横幅开头（`// ====…`、`// <名字> Hook 实现`、`// ====…`）。段起始行：6、187、340、489、588、775、965、1195、1377、1466、1917。
- **注意**：1376 行是 `#ifndef DISABLED_HOOK`，它一直包到文件最后一行 2121 的 `#endif`，里面是最后 3 段（`GameCustomGameCreateRoom`、`GameCustomGameEnableHost`、`CompletedGamesListUpdate`）。本批让这 3 段连同这层守卫**整块**进一个文件，不用另加守卫。
- `GameCustomGameEnableHost` 段里有多层 `SET_NET_ROUTER_*` / `INI_NET_ROUTER_TO_CLIENT` / `SET_NET_CLIENT_HOST_MODE` / `DISABLED_TEST` 条件编译，`CompletedGamesListUpdate` 段里有 `DISABLED_FAST`，各段 `unhook*` 里有 `#if defined(_MSC_VER)` / `#elif defined(__GNUC__)` 内联汇编分支；全部原样搬，不拆。
- 文件级 `static`：只有 10 个 `static const LobbyInlineHookDesc kHookDesc_<段名>`，每个只在本段的 `hook*` / `unhook*` 里用，跟着本段走，保持 `static`。没有别的 `static`、没有匿名命名空间。
- Claude 查过：33 个非 `static` 函数在 `hooker/war3hook*.h` 里都有声明，naked `jump*` 函数也在各段里；**不需要新头文件**。
- 文件以 `#endif` + CRLF 结尾（没有末尾空行）。

## 基线

- War3Launcher `main@cb8cddc`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive cb8cddc` 只解编译需要的目录到 `C:\War3Build\b6p`），**别从主工作区复制**。C: 空间紧，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### P1：`war3hook_lobby_list.cpp` 拆成 3 个文件

| 文件 | 基线行 | 段 |
|---|---|---|
| `hooker/war3hook_lobby_list.cpp`（保留） | 1–587 | `GameLobbyNewsInformation`、`GameLobbyHotkeyRebinding`、`GameLobbySendChatMessage`、`GameLobbyEnterCustomGame`——大厅新闻、热键、发聊天、进自定义游戏 |
| `hooker/war3hook_lobby_list_rooms.cpp` | 588–1375 | `GameCustomGameJoinMyRoom`、`GameCustomGameFillMyList`、`GameGetFirstVisibleIndex`、`GameNetEventGetAdvListEx`——房间列表填充、可见行、房间广告 |
| `hooker/war3hook_lobby_list_host.cpp` | 1376–2121 | `#ifndef DISABLED_HOOK` 整块：`GameCustomGameCreateRoom`、`GameCustomGameEnableHost`、`CompletedGamesListUpdate`——建房、开主机、完成游戏列表 |

规则：

1. 每段**整个原样**搬走，相对顺序不变；切口处的空行归前一段。不拆任何一个 `#if … #endif`，不拆任何函数。`_host` 文件从 1376 行的 `#ifndef DISABLED_HOOK` 开始、到 2121 行的 `#endif` 结束。
2. 不加 / 删 / 改任何 `static`；**不新建头文件**，`war3hook_internal*.h`、`war3hook.h` 不改。编译时要是发现缺声明，**停下来写进 `DESIGN.md`**，不要自己加。
3. 新文件开头：两行头注释 → `#include "war3hook_internal.h"` → `#include "war3hook_internal_lobby.h"` → 一个空行（与原文件 3–5 行一致）→ 原内容。头注释：`// <文件名> —— 战网大厅 Hook：<本文件内容>`、`// 由 war3hook_lobby_list.cpp 按钩子拆分；共享声明见 war3hook_internal.h`。保留文件第 1 行说明注释改成新的实际内容，第 2 行不动。
4. 函数名、日志字符串（含中文、emoji、`├─ │ └─`）、注释、内联汇编一律不变。
5. `CMakeLists.txt`：2 个新 `.cpp` 登记在 `War3Hook` 目标里 `hooker/war3hook_lobby_list.cpp` 下面，按文件名排序（`_host` 在 `_rooms` 前）；只改这一块。
6. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch6p.py`：输入干净的 War3Launcher 根目录，按锚点切分：`// GameCustomGameJoinMyRoom Hook 实现` 横幅（切口在它上面一行 `// ====` 之前）、`#ifndef DISABLED_HOOK`（文件里必须只出现一次，切口在它之前），不按行号；任一锚点找不到或出现两次就报错退出；切口处 `#if` 深度或括号深度不为 0 也报错退出。写出新文件与 diff。

## 硬性约束

- **只动**：`hooker/war3hook_lobby_list.cpp`、上面 2 个新 `.cpp`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_internal*.h`、`hooker/war3hook.h`、`hooker/war3hook_lobby.cpp`、`war3hook_lobby_bnet.cpp`、`war3hook_lobby_ingame.cpp`、`hooker/war3hook_ui*.cpp`、`hooker/war3hook_ai*`、`hooker/war3hook_memhud.cpp`、`loader/`、`components/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6p.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行与拆分后全部行比较；只允许多出新文件头注释、两行 `#include`、空行，以及保留文件第 1 行的改写。
2. **段与定义完整**：11 段与全部顶层定义（33 个非 `static` 函数、naked `jump*` 函数、10 个 `kHookDesc_*`）各在新文件里作为连续块出现一次、逐字节相同；输出「段 / 名字 → 新文件 → 起止行」。
3. **符号表**：`/GL-` 单编原文件与 3 个新文件，`dumpbin /symbols`：原文件 obj 的外部定义符号集合 = 3 个新 obj 的并集，不缺不多；除头文件内联成员外没有重复定义；每个 `kHookDesc_*` 只在它那一段所在的 obj 里（`Static`）。
4. **预处理守卫栈**：每行所在的 `#if` 栈与原文件一致（`_host` 里每行仍在 `DISABLED_HOOK` 之下）。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 全量（走 `__GNUC__` 内联汇编分支）。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6p.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6p\`：

- `P1-hook-lobby-list-split.diff`
- `tools/split_batch6p.py`、`tools/verify_batch6p.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段 0 失败、钩子个数与拆分前一致，本文件 11 个钩子都装上。
- 进战网大厅、自定义游戏列表、建房进房（`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`），房间列表与建房正常；`Scripts\Start-AiGame.ps1 -Hero cm` 进局。
- 退出 Launcher 一次（走 `unhook*` 路径），无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6p-hook-lobby-list-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 11 段 hook / unhook 样板抽成模板或宏：本批只搬不改，可在 `DESIGN.md` 写建议。
- `war3hook_net.cpp`、`war3hook_overlay_widgets.cpp`：以后再排。
- `war3hook_lobby.cpp`（最近一个月改过 15 次）、`war3hook_ipc.cpp`、`war3hook_jass.cpp`：先不排。
- `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`：用户正在改，不排。
