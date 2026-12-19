# Gemini 任务：重构 Batch 6m：Launcher `hooker/war3hook_offsets.cpp` 按子系统拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1l（War3Launcher `managers/GameManager.cpp` 拆分，见 `grok-refactor-batch1l.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：6l（`war3hook_proto_w3gs.cpp` 按包号拆 3 个文件）已合入 `92999c5`；1.27 / 1.24.4 / 1.26 钩子全部安装成功，三个文件的 W3GS 包名都出现在日志里。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Gemini 自己的序列（… 6k、6l、**6m**）；Grok 单独 `Grok Batch 1a…`。见 `refactor-batch-numbering.md`。
- 做法照 6k / 6l：纯机械搬移、零可见行为变化、每步编译校验；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_offsets.cpp`（6,038 行，`wc -l` 记 6,037）是 hook 最大的非 AI 文件，几乎全是**数据**：前一段是运行时状态与原始函数指针，后一段是 11 个版本的偏移表与特征码，最后是测试用的 `dumpAllOffsetsForTest()`。每次加 hook 都要在这里加表，冲突多、翻起来慢。最近一个月改过 9 次（用户加旧版本支持），**本批基线之后用户不会同时改它**；做完补丁要能干净地 `git apply`。

和 6k / 6l 不同：这里搬的是**全局变量定义**，不是函数。

- 所有全局在 `war3hook_internal_offsets.h`（经 `war3hook_internal.h` 引入）里都有 `extern` 声明，包括 `const` 的表（如 `extern const std::array<const char*, 4> g_allowedServerIPs;`）。所以搬到另一个包含 `war3hook_internal.h` 的 `.cpp`，链接性不变，**不需要新头文件**。
- 表类型 `VersionOffsetTable` / `makeOffset`（`constexpr`）在 `war3hook.h`。
- 文件里没有 `static`、匿名命名空间。两个 lambda 初始化的 `std::vector<std::string>`（`g_signForGameModifyInputKeyCodes_` 4287 行、`g_signForGameNetEventCheckMapSize` 4885 行）只用局部变量。
- **初始化顺序**：`std::string` / `std::vector` / `std::map` 这些全局是动态初始化，同一个 `.cpp` 里按出现顺序，不同 `.cpp` 之间顺序不定。拆开后不同文件之间的先后会变。Claude 查过：`REGISTER_CONTAINER(...)`（`war3hook_game.cpp`）在函数 `registerGlobalVariables()` 里，不在静态初始化阶段。你要再核一遍，写进 `MOVE-CHECK.md`：(a) 被搬的任何全局的初始化式都不引用别的 `g_` 全局；(b) 其他 `hooker/*.cpp` 的命名空间作用域初始化式不读这些表。任何一条不成立就停下来，写进 `DESIGN.md`，不要自己改。

## 基线

- War3Launcher `main@108ca55`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 108ca55` 只解编译需要的目录到 `C:\War3Build\b6m`），**别从主工作区复制**。C: 只剩约 1.6 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### M1：`war3hook_offsets.cpp` 拆成 5 个文件

在顶层（`#if` 深度 0、括号深度 0）的空行处切。行号是 Claude 在基线上量的，开工前自己再核：

| 文件 | 基线行 | 内容 |
|---|---|---|
| `hooker/war3hook_offsets.cpp`（保留） | 1–1677 | 各 DLL 的运行时偏移 `DWORD`、模块句柄与内存数据、日志路径、贴图 / UI 状态表、Hook 字节码、Trampoline、寄存器 / 时间 / 主机 / 游戏变量、虚表与渲染地址、原始函数指针（到 `// --- d3dx.dll ---` 那段 `#ifdef ENABLED_D3DX_HOOK … #endif` 为止） |
| `hooker/war3hook_offsets_ui.cpp` | 1678–3021 | `// 版本偏移映射` 起：`EnterCriticalSectionWrap`、`CompletedGamesListUpdate`、主菜单 / 战网主页 / 聊天 / 加入界面的跳转与隐藏、登录界面、各界面虚表与事件、局内聊天输入栏、镜头句柄、玩家动作入队、大厅新闻 / 热键 / 聊天 / 进自定义游戏、自定义游戏加入与列表（到 `g_signForGameCustomGameFillMyList` 为止） |
| `hooker/war3hook_offsets_game.cpp` | 3022–4428 | `GameGetFirstVisibleIndex` 起：房间聊天、玩家进出通知、`GameNetEvent*`（槽位、玩家信息、加载、倒计时、局内动作、广告列表、主机聊天）、镜头属性与缩放、JASS 变量、Native 入口、`GxDevice`、提示信息 1–8、`Handle2Agent`、选中单位、小地图、盟友 Ping、偏好写入、密码大小写、槽位文字、非法字符、按键码、`#ifndef DISABLED_DRAW` 的渲染钩子（到 4427 的 `#endif` 和其后空行为止） |
| `hooker/war3hook_offsets_net.cpp` | 4429–5250 | `GameMapFileSizeUnLimit_1` 起：地图大小、帧率、回放速度、光标、贴图句柄、`#ifndef DISABLED_HOOK` 的网络路由 / 建房 / 广播 / 地图校验 / 全局对象 / UI 绘制（4642–5068）、用户名基址、`EnumWidgetsInRect`、`CheckRevision`、`Ws2_32*`、`Kernel32GetQueuedCompletionStatus`、`g_allowedServerIPs` |
| `hooker/war3hook_offsets_dump.cpp` | 5251–6038 | `#ifdef ENABLE_TEST_HOOKS` 整块（含块内 3 个 `#include` 和 `dumpAllOffsetsForTest()`），到文件末尾的 `#endif` |

规则：

1. 每段**整个原样**搬走，相对顺序不变；切口处的空行归前一段。不拆任何一个 `#if … #endif`，不拆任何一张表。
2. 不加 / 删 / 改任何 `static`、`const`、`extern`；**不新建头文件**，`war3hook_internal_offsets.h` 不改。
3. 新文件开头：两行头注释 → `#include "war3hook_internal.h"` → 空行 → 原内容。头注释：`// <文件名> —— 各版本偏移表 / 特征码：<本文件内容>`、`// 由 war3hook_offsets.cpp 按子系统拆分；共享声明见 war3hook_internal_offsets.h`。`_dump.cpp` 写「测试用偏移表导出（ENABLE_TEST_HOOKS）」。保留文件第 1 行说明注释改成新的实际内容，第 2 行不动。
4. 表名、注释（包括每行后面的 `// 1.24.4.6387` 版本注释）、特征码字符串一律不变。
5. `CMakeLists.txt`：4 个新 `.cpp` 登记在 `hooker/war3hook_offsets.cpp` 下面，按文件名排序；只改 `War3Hook` 目标块。
6. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致（原文件以 CRLF 结尾）。

### 生成脚本

交付 `tools/split_batch6m.py`：输入干净的 War3Launcher 根目录，按**锚点**切分（`// 版本偏移映射`、`const VersionOffsetTable g_offsetsForGameGetFirstVisibleIndex`、`const VersionOffsetTable g_offsetsForGameMapFileSizeUnLimit_1`、`#ifdef ENABLE_TEST_HOOKS`，不按行号；锚点取到所在行，切口落在它前面），写出新文件与 diff；任一锚点找不到或出现两次就报错退出；切口处 `#if` 深度或括号深度不为 0 也报错退出。

## 硬性约束

- **只动**：`hooker/war3hook_offsets.cpp`、上面 4 个新 `.cpp`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_internal*.h`、`hooker/war3hook.h`、`hooker/war3hook.cpp`、`hooker/war3hook_game.cpp`、`hooker/war3hook_gfx.cpp`、`hooker/war3hook_engine*.cpp`、`hooker/war3hook_ai*`、`hooker/war3hook_memhud.cpp`、`hooker/war3hook_ui_ingame.cpp`、`hooker/war3hook_proto*.cpp`、`loader/`、`components/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」。偏移表里看着不对的条目（比如版本注释和位置对不上）只记进 `DESIGN.md`，**一个数字都不改**：这些表 Claude 和用户按全版本逆向核过。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6m.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行与拆分后全部行比较；只允许多出新文件头注释、`#include "war3hook_internal.h"`、新文件开头的空行，以及保留文件第 1 行的改写。
2. **段完整**：5 段在各自文件里作为连续块出现、逐字节相同；输出「段 → 新文件 → 起止行」。
3. **全局定义完整**：原文件里每个命名空间作用域的 `g_*` 定义（Claude 数到 1678–5250 之间约 264 个，加上 1–1677 的状态变量）在拆分后**恰好出现一次**，输出总数和各文件个数。
4. **符号表**：`/GL-` 单编 5 个 obj（`ENABLE_TEST_HOOKS` 开），`dumpbin /symbols`：原文件 obj 的外部定义符号集合 = 5 个新 obj 外部定义符号的并集，没有重复定义，也不多不少。
5. **预处理守卫栈**：每行所在的 `#if` 栈与原文件一致。
6. **字符串字面量多重集**：完全相同。
7. **初始化顺序**：上面「为什么是这个文件」里 (a)(b) 两条的检查结果。
8. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 全量；另在不定义 `ENABLE_TEST_HOOKS` 下单编 5 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
9. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6m.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\`：

- `M1-hook-offsets-split.diff`
- `tools/split_batch6m.py`、`tools/verify_batch6m.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段「全部成功」、0 失败、钩子个数与拆分前相同。
- `ENABLE_TEST_HOOKS` 下 `dumpAllOffsetsForTest()` 导出的偏移文件与拆分前同版本逐字节相同（三个版本各比一次）。
- `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`，局内 `say` 一句；退出 Launcher 无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6m-hook-offsets-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 把偏移表改成按版本生成、或从数据文件读：本批只搬不改。
- 1–1677 的状态变量按子系统再拆：以后再看。
- `war3hook.cpp`、`war3hook_overlay.cpp`、`war3hook_game.cpp`、`war3hook_threads.cpp`：以后再排。
- `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`：用户正在改，不排。

## 完成说明

- **状态**：已完成（2026-12-18，Gemini 4 Neon），主仓库 `D:\Qt\workspace\War3Launcher` 零改动、零提交、零推送，临时构建目录 `C:\War3Build\b6m*` 已全部清理。
- **基线**：`War3Launcher main@108ca55`（在 `core.autocrlf=true` 下生成 LF 补丁，`git apply` 与 `git apply --cached` 均直接通过）。
- **交付文件与精确字节数**：
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\M1-hook-offsets-split.diff`（445,088 字节，SHA-256 `255C75AE6B4030ED133D76025380384FDD96A8116B97DB5AA31C7D56825179C2`）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\tools\split_batch6m.py`（8,583 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\tools\verify_batch6m.py`（16,508 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\MOVE-CHECK.md`（3,666 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\DESIGN.md`（5,122 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\README.md`（8,079 字节）
  - `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6m-hook-offsets-split.md`（3,826 字节）
  - `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6m-hook-offsets-split-mindmap.md`（1,533 字节）
- **校验结果摘要**：
  - `verify_batch6m.py` 全部 7 项门禁 **PASS**：
    1. 行多重集 + 编码换行：`6,037 → 6,053`（-1 旧标题行，+17 新头注释/`#include`/开头空行）；5 个 `.cpp` 全部 UTF-8 无 BOM + CRLF；
    2. 段完整度：5/5 连续段逐字节一致；
    3. 命名空间作用域 `g_*` 定义：1,438 定义（1,433 唯一名：`core=1,173`、`ui=117`、`game=93`、`net=55`、`dump=0`）一一对应；
    4. `dumpbin /symbols`（开 `ENABLE_TEST_HOOKS`，`/GL-`）：非 COMDAT 外部定义符号基线 `1,243` == 5 个 obj 并集 `1,243`，`dup=0`、`missing=0`、`extra=0`；
    5. 预处理守卫栈：6,037/6,037 行完全一致；
    6. 字符串字面量多重集：1,600（1,053 unique）零差异；
    7. 初始化顺序 (a)(b)：被搬 263 唯一全局 `cross_g_refs=0`，其他 `hooker/*.cpp` 命名空间作用域 `other_hooker_ns_refs=0`。
  - 编译校验全部 **PASS**：
    - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`，`-j2`）全量编过 `War3Launcher` / `War3Hook` / `War3Load` / `War3Tester`，0 error、0 新增警告；
    - 不定义 `ENABLE_TEST_HOOKS` 单编 5 个 `.cpp` 通过，0 error、0 warning；
    - MinGW 32-bit Release（`-j2`）全量编过 `War3Hook`（`hook.dll`），0 error、0 新增警告。
  - 补丁与重放校验 **PASS**：干净 `108ca55` 基线（`core.autocrlf=true`）上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0；`split_batch6m.py` 重放 diff 与全部 6 个文件逐字节完全一致。


## Claude 复核（2026-12-18）

- 基线 `108ca55`，与 Grok 1l 补丁叠加：两份补丁的 `CMakeLists.txt` 改动不重叠，`git apply --cached --check` 与 `git apply` 都通过。`git apply` 报 3 处「new blank line at EOF」：`_ui`、`_game`、`_net` 末尾多一个空行，是任务里「切口处空行归前一段」造成的，不影响编译和行为。
- 搬移核对：695 个顶层块各只出现一次，丢行只有改写过的第一行标题，字符串 1602 → 1602，5 个文件都是无 BOM + CRLF。
- 切口与任务一致：保留 1–1677，`_ui` 1678–3021，`_game` 3022–4428，`_net` 4429–5250，`_dump` 5251–末尾。
- MSVC 用 compile_commands 里的真实参数（`/GL-`）单编原文件和 5 个新文件，0 警告。`dumpbin /symbols`：原文件 obj 定义的外部符号 2161 个 = 5 个新 obj 的并集，不缺不多。5 个 obj 都有的只有头文件里的内联静态成员 `TrampolineAllocator::g_pools`（每个包含该头的文件都有一份可合并副本，原文件也有），不是重复定义。
- `split_batch6m.py` 在干净基线上重跑，diff 与交付的逐字节相同。
- 交付物与分析文档里没有密码、密钥。
- 待做：合入、MinGW 编 hook、三个版本装钩子、三个版本 `dumpAllOffsetsForTest()` 导出与拆分前比对、RoomFlow / RoomCommands、退出无 dump。
- 合入与实机（13:45–14:01）：先用旧版（`108ca55`）在 1.27 / 1.26 / 1.24.4 各起一局，保存 `offsets_dump.log`；再应用两份补丁，MSVC 全量 0 警告，MinGW 编 `hook.dll` 时 5 个 offsets 文件 0 警告，同步后同样三个版本各起一局。三个版本的 `offsets_dump.log` 拆分前后**逐字节相同**。钩子个数前后一致：1.27 旧 98（1 次 `IX86ver1.dll` 超时）/ 新 99（无超时），1.26 前后都是 97（各 1 次超时），1.24.4 前后都是 98，0 失败。RoomFlow 6/6、RoomCommands 25/25，`Start-AiGame -Hero cm` 进局、英雄出生。退出顺序 MON → DATA → NET → IPC，没有 dump。
