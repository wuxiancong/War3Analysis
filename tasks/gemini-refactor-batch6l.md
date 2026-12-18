# Gemini 任务：重构 Batch 6l：Launcher `hooker/war3hook_proto_w3gs.cpp` 按包号拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1k（War3Launcher `managers/NetworkManager_Responses.cpp` 拆分，见 `grok-refactor-batch1k.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：6k（`war3hook_proto_bncs.cpp` 按包号拆 5 个文件）已合入 `7995c7a`；1.27 / 1.24.4 / 1.26 均 98 个钩子安装成功，协议日志包名与拆分前一致。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Gemini 自己的序列（… 6j、6k、**6l**）；Grok 单独 `Grok Batch 1a…`。见 `refactor-batch-numbering.md`。
- 做法**完全照 6k**（脚本、头文件生成、校验项都可以从 `patches/refactor-batch6k/tools/` 改过来）：纯机械搬移、零可见行为变化、每步编译校验；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_proto_w3gs.cpp`（2,118 行）是 W3GS（0xF7）协议包逐类型日志解析，Batch 6a 拆出后只改过 1 次。形状和 6k 的 BNCS 文件一样：

- 第 5 行 `#ifdef ENABLED_LOG` 到第 2118 行 `#endif` 包住全文件。
- 62 个 `static void logW3GS_0xNN_<名字>(unsigned char protoId, const unsigned char *buf, int len, bool isClientToServer, const wchar_t *logPath, std::string &packetName)`，按包号升序。其中几个一个函数管多个包号（`logW3GS_0x12_to_0x13_FALLTHROUGH`、`0x15_to_0x1B_`、`0x1D_to_0x1E_`、`0x1F_to_0x20_`），所以分派器有 **71 个 `case`、62 个函数**。
- 文件末尾 `std::string logW3GSPacketDetails(...)`（2035 行起）是 `switch (protoId)` 分派器，在 `war3hook.h` 声明，被 `war3hook_proto.cpp` 调用。
- 除这 62 个函数和分派器外，没有别的 `static`、全局变量、匿名命名空间，也没有内部 `#if`。Claude 已 `grep` 过：`logW3GS_` 名字只在本文件出现。

## 基线

- War3Launcher `main@1d562b3`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 1d562b3` 只解编译需要的目录到 `C:\War3Build\b6l`），**别从主工作区复制**。C: 只剩约 1.6 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### L1：`war3hook_proto_w3gs.cpp` 拆成 3 个文件

按包号区间切（行号是函数定义所在行，Claude 在基线上量的，开工前自己再核）：

| 文件 | 放哪些函数（基线行） | 个数 |
|---|---|---:|
| `hooker/war3hook_proto_w3gs.cpp`（保留） | `logW3GS_0x01_W3GS_PING_FROM_HOST`（7）… `logW3GS_0x0B_W3GS_COUNTDOWN_END`（486–506）：房间 Ping、加入、槽位、玩家信息 / 离开 / 加载、倒计时；**加上**分派器 `logW3GSPacketDetails`（2035–2117） | 11 + 分派器 |
| `hooker/war3hook_proto_w3gs_game.cpp` | `logW3GS_0x0C_W3GS_INCOMING_ACTION`（507）… `logW3GS_0x2E_RESERVED`（1298–1312）：游戏内动作、聊天、卡顿、踢人、离开、加载完成、开始、心跳、掉线请求 | 26 |
| `hooker/war3hook_proto_w3gs_net.cpp` | `logW3GS_0x2F_W3GS_SEARCHGAME`（1313）… `logW3GS_0x48_W3GS_INCOMING_ACTION2`（1971–2034）：局域网搜索 / 建房 / 刷新、P2P Ping/Pong、客户端信息、地图校验与下载、`INCOMING_ACTION2` | 25 |

规则（同 6k）：

1. 每个函数**整个原样**搬走（定义行到 `}` 以及其后到下一个函数前的空行），相对顺序不变。
2. **链接性**：搬到新文件的 51 个函数去掉 `static`，其余一个字符都不改；留在保留文件的 11 个**保持 `static`**。被搬函数的声明由脚本生成到新头 `hooker/war3hook_internal_w3gs.h`（`#pragma once`；`#include "war3hook_internal.h"`；声明包在 `#ifdef ENABLED_LOG` 内；按包号排，分 2 组注明在哪个文件），保留文件和两个新文件都 `#include` 它。
3. 新文件结构同 6k：两行头注释 → `#include "war3hook_internal.h"` → `#include "war3hook_internal_w3gs.h"` → 空行 → `#ifdef ENABLED_LOG` → 函数 → `#endif`。头注释：`// <文件名> —— W3GS (0xF7) <区间与内容>`、`// 由 war3hook_proto_w3gs.cpp 按包号拆分；共享声明见 war3hook_internal_w3gs.h`。保留文件第 1 行说明注释改成新的实际内容。
4. 分派器一行不改（71 个 `case` 和合并的 `case` 写法照旧、`PERF_FUNCTION()` 照旧），`war3hook.h` 不改。
5. 函数名、日志字符串（含中文、emoji、`├─ │ └─`）、注释一律不变。
6. `CMakeLists.txt`：2 个新 `.cpp` 和新头登记在 `hooker/war3hook_proto_w3gs.cpp` 下面，写法照 6k 登记 `war3hook_internal_bncs.h` 的方式；只改 `War3Hook` 目标块。
7. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致（原文件以 CRLF 结尾）。

### 生成脚本

交付 `tools/split_batch6l.py`：输入干净的 War3Launcher 根目录，按**函数名锚点**（`static void logW3GS_0x0C_`、`static void logW3GS_0x2F_`、`std::string logW3GSPacketDetails(`，不按行号）切分，写出新文件、新头与 diff；任一锚点找不到或出现两次就报错退出。头文件声明由脚本从定义行自动生成。

## 硬性约束

- **只动**：`hooker/war3hook_proto_w3gs.cpp`、上面 2 个新 `.cpp`、新头 `hooker/war3hook_internal_w3gs.h`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_ai*`、`hooker/war3hook_memhud.cpp`、`hooker/war3hook_ui_ingame.cpp`、`hooker/war3hook.cpp`、`hooker/war3hook.h`、其他 `hooker/war3hook_internal*.h`（含 6k 的 `war3hook_internal_bncs.h`）、`hooker/war3hook_proto.cpp`、`hooker/war3hook_proto_bncs*.cpp`、`loader/`、`components/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文，也不要贴抓包样本、玩家名。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6l.py`，任何一项失败退出码非 0（同 6k 的 6 项）：

1. **行多重集**：只允许文件头注释、`#include`、新文件的 `#ifdef ENABLED_LOG` / `#endif`、新头内容、51 行定义行去掉 `static`、保留文件第 1 行。
2. **函数完整**：62 个函数与分派器各在新文件里作为连续块出现（除定义行 `static` 外逐字节相同），输出「函数名 → 新文件 → 起止行」；71 个 `case` 调用的每个函数都只有一处定义。
3. **符号表**：开 `ENABLED_LOG`、`/GL-` 单编 3 个 obj，`dumpbin /symbols`：保留文件 `UNDEF` 引用 51 个 `logW3GS_*`，两个新文件定义 26 + 25 个，一一对应，不少任何别的外部符号。
4. **预处理守卫栈**：每个函数都在 `ENABLED_LOG` 内，原文件与新文件一致。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 全量；另在不定义 `ENABLED_LOG` 下单编 3 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6l.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\`：

- `L1-hook-proto-w3gs-split.diff`
- `tools/split_batch6l.py`、`tools/verify_batch6l.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段「全部成功」、0 失败。
- 建房、进房、开局（`Test-RoomFlow.ps1`、`Scripts\Start-AiGame.ps1 -Hero cm`）、局内 `say` 一句：hook 协议日志里能看到 `W3GS_SLOTINFOJOIN`、`W3GS_SLOTINFO`、`W3GS_COUNTDOWN_*`、`W3GS_INCOMING_ACTION`、`W3GS_OUTGOING_KEEPALIVE`、`W3GS_CHAT_TO_HOST`、`W3GS_MAPCHECK` 等包名，三个文件的包都出现；包名集合与拆分前同一流程一致（只比包名，不贴字段值）。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6l-hook-proto-w3gs-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 把 BNCS / W3GS 两套的 `(void)` 样板与 `do { … } while (false)` 结构抽成宏：本批只搬不改。
- `war3hook_offsets.cpp`（6,037 行）、`war3hook.cpp`、`war3hook_overlay.cpp`、`war3hook_game.cpp`、`war3hook_threads.cpp`：以后再排。
- `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`：用户正在改，不排。

## 完成说明

- **状态**：已完成（2026-12-18，Gemini 4 Neon），主仓库 `D:\Qt\workspace\War3Launcher` 零改动、零提交、零推送，临时构建目录 `C:\War3Build\b6l*` 已全部清理。
- **基线**：`War3Launcher main@1d562b3`（在 `core.autocrlf=true` 下生成 LF 补丁，`git apply` 与 `git apply --cached` 均直接通过）。
- **交付文件与精确字节数**：
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\L1-hook-proto-w3gs-split.diff`（128,910 字节，SHA-256 `B96A844F12584FFF9C8D8ACE71020499A22EDF3CC8232B8038BC91EFFB60BE0D`）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\tools\split_batch6l.py`（8,743 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\tools\verify_batch6l.py`（15,491 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\MOVE-CHECK.md`（10,914 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\DESIGN.md`（3,962 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\README.md`（6,078 字节）
  - `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6l-hook-proto-w3gs-split.md`（3,621 字节）
  - `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6l-hook-proto-w3gs-split-mindmap.md`（1,039 字节）
- **校验结果摘要**：
  - `verify_batch6l.py` 全部 6 项门禁 **PASS**：
    1. 行多重集：`1,841 → 1,854` 非空行（仅允许的头注释/`#include`/守卫与 51 行去 `static` 变更）；
    2. 函数完整度：62 个 `logW3GS_*`（11 保留 `static` + 51 搬移去 `static`：`game` 26 + `net` 25）+ 1 个分派器 `logW3GSPacketDetails` 逐字节无损，71 个 `case` / 62 次调用唯一命中；
    3. `dumpbin /symbols`（开 `ENABLED_LOG`，`/GL-`）：外部符号 `39 → 90`，`missing=0`、`extra=51`（`game` 26/26 + `net` 25/25），保留文件 `UNDEF` 引用 51/51 一一对应；
    4. 预处理守卫栈：63/63 完全一致（全在 `ENABLED_LOG` 内）；
    5. 字符串字面量多重集：295（214 unique）零差异；
    6. 编码与换行：3 `.cpp` + 1 `.h` 全部 UTF-8 无 BOM + CRLF。
  - 编译校验全部 **PASS**：
    - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`，`-j2`）全量编过 `War3Launcher` / `War3Hook` / `War3Load` / `War3Tester`，0 error、0 新增警告；
    - 禁用 `ENABLED_LOG` 单编 3 个 `.cpp` 通过，0 error、0 warning；
    - MinGW 32-bit Release（`-j2`）全量编过 `War3Hook`（`hook.dll`），0 error、3 个 W3GS `.cpp` 0 警告。
  - 补丁与重放校验 **PASS**：干净 `1d562b3` 基线（`core.autocrlf=true`）上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0；`split_batch6l.py` 重放 diff 与全部 5 个文件逐字节完全一致。


## Claude 复核（2026-12-18）

- 基线 `1d562b3`，与 Grok 1k 补丁叠加：两份补丁的 `CMakeLists.txt` 改动互不重叠，`git apply --cached --check` 与 `git apply` 都通过。
- 搬移核对（原文件里 51 个搬走的定义先去掉 `static` 再比）：63 个顶层块各只出现一次，丢行只有改写过的第一行标题，字符串 299 → 299，3 个 `.cpp` 都是无 BOM + CRLF。
- 放置与任务一致：保留文件 0x01…0x0B 共 11 个函数加分派器，`_game` 0x0C…0x2E 共 26 个，`_net` 0x2F…0x48 共 25 个；`war3hook_internal_w3gs.h` 51 条声明，全在 `#ifdef ENABLED_LOG` 里。
- MSVC 用compile_commands 里的真实参数（`/GL-`）单编 3 个文件，0 警告。`dumpbin /symbols`：保留文件 51 个 `UNDEF logW3GS_*`，与 `_game` 26 + `_net` 25 个外部定义一一对应。仓库其他源文件没有同名 `logW3GS_*`，去掉 `static` 不会撞名。
- `split_batch6l.py` 在干净基线上重跑，diff 与交付的逐字节相同。
- 交付物与分析文档里没有密码、密钥。
- 待做：合入、MinGW 编 hook、三个版本装钩子、RoomFlow / Start-AiGame / `say` 实机，检查三个文件里的 W3GS 包名都出现在日志里。
- 合入与实机（11:26–11:42）：两份补丁一起应用到工作区。MSVC 全量编译 0 警告，MinGW 编 `hook.dll` 时 3 个 W3GS 文件 0 警告。同步到 `C:\War3Run` 后装钩子：1.27 = 99、1.24.4 = 98；1.26 首次 97（`IX86ver1.dll` 加载超时，与以前 1.24.4 首次 97 是同一个老问题），重跑 98。RoomFlow 6/6、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7。11:27 以后的 W3GS 日志里，三个文件各自的包名都出现了：保留文件 `COUNTDOWN_START`；`_game` 有 `INCOMING_ACTION`、`OUTGOING_ACTION`、`OUTGOING_KEEPALIVE`、`CHAT_TO_HOST`、`REQJOIN`、`GAMELOADED_SELF`；`_net` 有 `MAPSIZE`、`PONG_TO_HOST`。退出干净，没有 dump。`Start-AiGame` 没跑：用户未提交的 `war3hook_ai.cpp` 改了脚本依赖的日志文字，与本批无关。
