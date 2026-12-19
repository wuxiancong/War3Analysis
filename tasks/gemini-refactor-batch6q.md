# Gemini 任务：重构 Gemini Batch 6q：Launcher `hooker/war3hook_net.cpp` 按钩子拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-19
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1p（War3Launcher `managers/HookManager.cpp` 拆分，见 `grok-refactor-batch1p.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：Gemini Batch 6p（`war3hook_lobby_list.cpp` 拆 3 个文件）已合入 `78d8698`；三个版本钩子全部装上，房间测试全过。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Gemini 自己的序列（… 6o、6p、**6q**）；Grok 是 `Grok Batch 1a…`。提交标题会写「重构 Gemini Batch 6q：…」。见 `refactor-batch-numbering.md`。
- 做法照 Gemini Batch 6k … 6p：纯机械搬移、零可见行为变化、每步编译校验；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_net.cpp`（2,261 行）是从 `war3hook.cpp` 拆出来的网络钩子：CheckRevision 取地址、ws2_32 的 connect / send / WSARecv / closesocket / select / getsockname，以及 kernel32 的 GetQueuedCompletionStatus（IOCP），共 8 段；最近一个月只改过 2 次。每段都是「横幅 + `hook*` / `unhook*` / naked `jumpWhenCall*`（MSVC / GCC 两个分支）/ `doSomeThingsBeforeCall*`」。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–2 头注释，3 `#include "war3hook_internal.h"`，4–5 空行。
- 8 段，每段以 3 行横幅开头（`// ====…`、`// <名字> Hook 实现`、`// ====…`）。段起始行：6（CheckRevision GetProcAddress）、86（Connect）、465（Send）、873（WSARecv）、1160（CloseSocket）、1490（Select）、1763（GetSockname）、1987（GetQueuedCompletionStatus）。
- **注意**：1488 行是 `#ifndef DISABLED_HOOK`，1985 行是它的 `#endif`，中间是 Select 和 GetSockname 两段。`war3hook.h` 第 5 行定义了 `DISABLED_HOOK`，所以这两段当前不参与编译。本批让这一整块（1488–1985）连同守卫原样进同一个文件，不拆、不另加守卫。
- 各段里有大量 `#ifdef ENABLED_LOG` 小块，CloseSocket 段里有一处 `#ifndef DISABLED_DRAW`，全部原样搬。
- Connect 段里的 `getConnectResultDescription`（`#ifdef ENABLED_LOG` 包着，219–277）只在 Connect 段用，`war3hook.h` 里有声明，跟着 Connect 段走。
- 没有文件级 `static`、没有匿名命名空间。Claude 查过：所有非 naked 函数在 `hooker/war3hook*.h` 里都有声明，**不需要新头文件**。
- 文件以 `}` + CRLF + 一个空行（CRLF）结尾。

## 基线

- War3Launcher `main@f45da94`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive f45da94` 只解编译需要的目录到 `C:\War3Build\b6q`），**别从主工作区复制**。C: 空间紧，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### Q1：`war3hook_net.cpp` 拆成 3 个文件

| 文件 | 基线行 | 段 |
|---|---|---|
| `hooker/war3hook_net.cpp`（保留） | 1–872 | CheckRevision GetProcAddress、Connect（含 `getConnectResultDescription`）、Send——取地址、连接、发送 |
| `hooker/war3hook_net_recv.cpp` | 873–1487 | WSARecv、CloseSocket——接收、关闭套接字 |
| `hooker/war3hook_net_poll.cpp` | 1488–末尾 | `#ifndef DISABLED_HOOK` 整块（Select、GetSockname）+ GetQueuedCompletionStatus——select、取本地地址、IOCP 完成端口 |

规则：

1. 每段**整个原样**搬走，相对顺序不变；切口处的空行归前一段。不拆任何一个 `#if … #endif`，不拆任何函数。`_poll` 从 1488 行的 `#ifndef DISABLED_HOOK` 开始。
2. 不加 / 删 / 改任何 `static`；**不新建头文件**，`war3hook_internal*.h`、`war3hook.h` 不改。编译时要是发现缺声明，**停下来写进 `DESIGN.md`**，不要自己加。
3. 新文件开头：两行头注释 → `#include "war3hook_internal.h"` → 两个空行（与原文件 4–5 行一致）→ 原内容。头注释：`// <文件名> —— ws2_32 Hook：<本文件内容>`、`// 由 war3hook_net.cpp 按钩子拆分；共享声明见 war3hook_internal.h`。保留文件第 1 行说明注释改成新的实际内容，第 2 行不动。
4. 函数名、日志字符串（含中文、emoji、`├─ │ └─`）、注释、内联汇编一律不变。
5. `CMakeLists.txt`：2 个新 `.cpp` 登记在 `War3Hook` 目标里 `hooker/war3hook_net.cpp` 下面，按文件名排序（`_poll` 在 `_recv` 前）；只改这一块。开工前 `ls hooker/war3hook_net*` 确认没有撞名。
6. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch6q.py`：输入干净的 War3Launcher 根目录，按锚点切分：`// WSARecv Hook 实现` 横幅（切口在它上面一行 `// ====` 之前）、`#ifndef DISABLED_HOOK`（文件里必须只出现一次，切口在它之前），不按行号；任一锚点找不到或出现两次就报错退出；切口处 `#if` 深度或括号深度不为 0 也报错退出。写出新文件与 diff。

## 硬性约束

- **只动**：`hooker/war3hook_net.cpp`、上面 2 个新 `.cpp`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_internal*.h`、`hooker/war3hook.h`、其他 `hooker/war3hook_*.cpp`（尤其 `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`）、`loader/`、`components/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文；日志里的 IP 原样搬，文档里不要列出。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6q.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行与拆分后全部行比较；只允许多出新文件头注释、`#include`、空行，以及保留文件第 1 行的改写。
2. **段与定义完整**：8 段与全部顶层定义（`hook*` / `unhook*` / naked `jumpWhenCall*` 两个分支 / `doSomeThingsBeforeCall*` / `getConnectResultDescription`）各在新文件里作为连续块出现一次、逐字节相同；输出「段 / 名字 → 新文件 → 起止行」。
3. **符号表**：`/GL-` 单编原文件与 3 个新文件，`dumpbin /symbols`：原文件 obj 的外部定义符号集合 = 3 个新 obj 的并集，不缺不多；除头文件内联成员外没有重复定义。
4. **预处理守卫栈**：每行所在的 `#if` 栈与原文件一致（`_poll` 里 Select / GetSockname 的每行仍在 `DISABLED_HOOK` 之下）。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 全量（走 `__GNUC__` 内联汇编分支）。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6q.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\`：

- `Q1-hook-net-split.diff`
- `tools/split_batch6q.py`、`tools/verify_batch6q.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段 0 失败、钩子个数与拆分前一致；connect / send / WSARecv / closesocket / GetQueuedCompletionStatus 这几个钩子三版都装上（Select、GetSockname 在 `DISABLED_HOOK` 下本来不装）。
- 登录战网、进大厅、建房进房（`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-ReadyColor.ps1`），`logs\Ws2_32hook_*.log` 照常写出；`Scripts\Start-AiGame.ps1 -Hero cm` 进局。
- 退出 Launcher 一次（走 `unhook*` 路径），无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6q-hook-net-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 8 段 hook / unhook / jump 样板抽成模板或宏：本批只搬不改，可在 `DESIGN.md` 写建议。
- `war3hook_overlay_widgets.cpp`：以后再排。
- `war3hook_lobby.cpp`（最近一个月改过 15 次）、`war3hook_ipc.cpp`、`war3hook_jass.cpp`：先不排。
- `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`：用户正在改，不排。

## 完成说明

- **状态**：已完成（2026-12-19，Gemini 4 Neon），主仓库 `D:\Qt\workspace\War3Launcher` 零改动、零提交、零推送，临时构建目录 `C:\War3Build\b6q*` 已全部清理。
- **基线**：`War3Launcher main@f45da94`（在 `core.autocrlf=true` 下生成 LF 补丁，`git apply` 与 `git apply --cached` 均直接通过）。
- **交付文件与精确字节数**：
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\Q1-hook-net-split.diff`（118,128 字节，SHA-256 `5CA4756B4C355DEA500521F7034AA1C15C421D9549B1E73EBA6452053509305C`）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\tools\split_batch6q.py`（7,634 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\tools\verify_batch6q.py`（14,317 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\MOVE-CHECK.md`（6,446 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\DESIGN.md`（3,843 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6q\README.md`（5,791 字节）
  - `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6q-hook-net-split.md`（3,183 字节）
  - `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6q-hook-net-split-mindmap.md`（973 字节）
- **校验结果摘要**：
  - `verify_batch6q.py` 全部 5 项门禁 **PASS**：
    1. 行多重集 + 编码换行：`2,261 → 2,271`（-1 旧标题行，+11 新头注释/`#include`/空行）；3 `.cpp` 全部 UTF-8 无 BOM + CRLF；
    2. 段与定义完整度：8/8 横幅段 + 38/38 顶层定义（24 普通函数 + 7 MSVC naked + 7 GNUC naked）逐字节一致；
    3. `dumpbin /symbols`（`/GL-`）：非 COMDAT 外部定义符号基线 `23` == 3 个 obj 并集 `23`，`dup=0`、`missing=0`、`extra=0`；
    4. 逐行预处理守卫栈：2,261/2,261 行完全一致（`Select` / `GetSockname` 仍在 `#ifndef DISABLED_HOOK` 之下）；
    5. 字符串字面量多重集：433（228 unique）零差异。
  - 编译校验全部 **PASS**：
    - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`，`-j2`）全量编过 `War3Launcher` / `War3Hook` / `War3Load` / `War3Tester`，0 error、0 新增警告；
    - MinGW 32-bit Release（`-j2`，覆盖 `__GNUC__` 内联汇编分支）全量编过 `War3Hook`（`hook.dll`），0 error、3 个 `war3hook_net*.cpp` 全部 0 警告。
  - 补丁与重放校验 **PASS**：干净 `f45da94` 基线（`core.autocrlf=true`）上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0；`split_batch6q.py` 重放 diff 与全部 4 个文件逐字节完全一致。


## Claude 复核（2026-12-19）

- 在 `f45da94` 的干净副本上 `git apply --cached --check`、`git apply` 都通过；3 个文件末尾各一个空行（切口空行归前一段，无害）。`CMakeLists.txt` 只在 `War3Hook` 块 `hooker/war3hook_net.cpp` 下面加了 2 行，`_poll` 在 `_recv` 前。
- 落位：保留文件 CheckRevision 取地址、Connect（含 `getConnectResultDescription`）、Send；`_recv` WSARecv、CloseSocket；`_poll` 从 `#ifndef DISABLED_HOOK` 开始（Select、GetSockname），后接 GetQueuedCompletionStatus。与任务表一致。
- 搬移：38 个块逐字节各在一个文件；丢失行只有第 1 行标题（改写）；守卫不一致 1 处（就是这行标题）；字符串 436 → 436；3 个文件无 BOM、CRLF。
- 编译：MSVC `/GL-` 单编原文件与 3 个新文件 0 警告；外部定义符号 1059 = 3 个新 obj 的并集，不缺不多，钩子函数没有重复定义。MinGW 单编 3 个文件（`__GNUC__` naked 分支）0 警告。
- `split_batch6q.py` 在新的干净副本上重放，diff 与交付逐字节相同。扫描：没有密码、密钥；只有搬移代码注释里的示例内网地址和 `0.0.0.0`，文档里没有 IP。
- 结论：可以合入，待实机。
- 合入与实机（2026-12-19 07:47–07:58）：两份补丁一起应用，MSVC 全量 0 警告；MinGW 编 `hook.dll` 时 3 个 `war3hook_net*.cpp` 0 警告。同步后：1.27 = 98、1.26 = 97（两版都有已知的 `IX86ver1.dll` 超时）、1.24.4 = 98，0 失败，三轮 `War3Hook.log` 都没有中途轮转；CheckRevision、connect、send、WSARecv、closesocket、GetQueuedCompletionStatus 三版都装上，Select / GetSockname 在 `DISABLED_HOOK` 下本来不装。测试期间写出 67 个 `Ws2_32hook_*.log`、3 个 IOCP 钩子日志。RoomFlow 6/6、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7；`Start-AiGame -Hero cm` 进局。退出顺序 MON → DATA → NET → IPC，没有 dump，GameConfig 不变。
