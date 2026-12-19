# Gemini 任务：重构 Batch 6k：Launcher `hooker/war3hook_proto_bncs.cpp` 按协议段拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1j（War3Launcher `managers/ClientManager.cpp` 拆分，见 `grok-refactor-batch1j.md`）。**同一个仓库**，文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；`CMakeLists.txt` 各改各的块（你在 `War3Hook` 目标，Grok 在主程序 `PROJECT_SOURCES`），补丁上下文 3 行，互不冲突。
- 前一批：6j（`war3hook_gfx.cpp` 按钩子拆 3 个文件）已合入 `abe3e86`；1.27 / 1.24.4 / 1.26 均 98 个钩子安装成功。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Gemini 自己的序列（… 6i、6j、**6k**）；Grok 单独 `Grok Batch 1a…`。见 `refactor-batch-numbering.md`。
- 风格同 6h / 6j：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_proto_bncs.cpp`（6,477 行）是现存最大的 `.cpp`：BNCS（0xFF）协议包逐类型日志解析，Batch 6a 从 `war3hook_proto.cpp` 拆出来后只改过 1 次，冲突风险最低。形状非常规整：

- 第 5 行 `#ifdef ENABLED_LOG` 到第 6477 行 `#endif` 包住全文件。
- 106 个 `static void logBNCS_0xNN_<名字>(unsigned char protoId, const unsigned char *buf, int len, bool isClientToServer, const wchar_t *logPath, std::string &packetName)`，每个包一个函数，按包号升序排列。
- 文件末尾 `std::string logBNCSPacketDetails(...)`（6362 行起）是 `switch (protoId)` 分派器，106 个 `case` 一一调用上面的函数；它在 `war3hook.h:3064` 声明，被 `war3hook_proto.cpp` 调用。
- 函数内部有 3 处 `#ifdef ENABLED_LOG … #endif`（516、548、1497 附近），属于所在函数体，跟函数走，不动。
- 除了这 106 个函数和分派器，没有别的 `static`、全局变量或匿名命名空间。

## 基线

- War3Launcher `main@4099613`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 4099613` 只解编译需要的目录到 `C:\War3Build\b6k`），**别从主工作区复制**。C: 只剩约 2.5 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### K1：`war3hook_proto_bncs.cpp` 拆成 5 个文件

按包号区间切（行号是函数定义所在行，Claude 在基线上量的，开工前自己再核）：

| 文件 | 放哪些函数（基线行） | 个数 |
|---|---|---:|
| `hooker/war3hook_proto_bncs.cpp`（保留） | `logBNCS_0x00_SID_NULL`（7）… `logBNCS_0x1C_SID_STARTADVEX3`（1394–1528）：心跳、广播、游戏列表、聊天、频道、广告；**加上**分派器 `logBNCSPacketDetails`（6362–6476） | 24 + 分派器 |
| `hooker/war3hook_proto_bncs_logon.cpp` | `logBNCS_0x1D_SID_LOGONCHALLENGEEX`（1529）… `logBNCS_0x36_SID_CDKEY2`（2874–2947）：旧版登录、Cookie、用户数据、天梯、CD-Key、文件时间、Realm 查询 | 26 |
| `hooker/war3hook_proto_bncs_realm.cpp` | `logBNCS_0x37_SID_unknown_37`（2948）… `logBNCS_0x4E_SID_TOURNAMENT`（4048–4132）：`LOGONRESPONSE2`、`LOGONREALMEX`、`WARCRAFTGENERAL`、新闻、Work 系列 | 18 |
| `hooker/war3hook_proto_bncs_auth.cpp` | `logBNCS_0x50_SID_AUTH_INFO`（4133）… `logBNCS_0x60_SID_GAMEPLAYERSEARCH`（5132–5172）：`AUTH_*`、邮箱 / 密码、换产品、崩溃报告、Warden | 16 |
| `hooker/war3hook_proto_bncs_social.cpp` | `logBNCS_0x65_SID_FRIENDSLIST`（5173）… `logBNCS_0x81_SID_CLANMEMBERRANKCHANGE`（6312–6361）：好友、战队 | 22 |

规则：

1. 每个函数**整个原样**搬走（从 `static void logBNCS_…` 行到它的 `}` 以及其后到下一个函数前的空行），函数之间的相对顺序不变。
2. **链接性**：搬到新文件的 84 个函数去掉 `static`（分派器要跨文件调用），其余一个字符都不改；留在保留文件的 24 个函数**保持 `static`**。被搬函数的声明放进新头 `hooker/war3hook_internal_bncs.h`（`#pragma once`；声明也包在 `#ifdef ENABLED_LOG` 内；按包号排，分 4 组注明在哪个文件），保留文件 `#include` 它。先 `grep` 全仓库确认 `logBNCS_` 名字在别处没有出现（Claude 已核：只在本文件）。
3. 新文件结构：两行头注释 → `#include "war3hook_internal.h"` → `#include "war3hook_internal_bncs.h"` → 空行 → `#ifdef ENABLED_LOG` → 函数 → `#endif`，与保留文件一致。头注释照 6j：`// <文件名> —— BNCS (0xFF) <区间与内容>`、`// 由 war3hook_proto_bncs.cpp 按包号拆分；共享声明见 war3hook_internal_bncs.h`。保留文件第 1 行说明注释改成新的实际内容。
4. 分派器 `logBNCSPacketDetails` 一行不改（106 个 `case` 照旧、`PERF_FUNCTION()` 照旧），`war3hook.h` 不改。
5. 函数名、日志字符串（含中文、emoji、`├─ │ └─`）、注释里的 bnetdocs 链接一律不变。
6. `CMakeLists.txt`：4 个新文件登记在 `hooker/war3hook_proto_bncs.cpp` 下面，按文件名排序；只改 `War3Hook` 目标块。新头文件如该目标有头文件列表就照样登记，没有就不加。
7. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch6k.py`：输入干净的 War3Launcher 根目录，按**函数名锚点**（`static void logBNCS_0x1D_`、`0x37_`、`0x50_`、`0x65_`、`std::string logBNCSPacketDetails(`，不按行号）切分，写出新文件、新头与 diff；任一锚点找不到或出现两次就报错退出。头文件里的声明由脚本从函数定义行自动生成（去掉 `static`、末尾 `{` 换成 `;`），不手写。

## 硬性约束

- **只动**：`hooker/war3hook_proto_bncs.cpp`、上面 4 个新 `.cpp`、新头 `hooker/war3hook_internal_bncs.h`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_ai*`、`hooker/war3hook_memhud.cpp`、`hooker/war3hook_ui_ingame.cpp`、`hooker/war3hook.cpp`、`hooker/war3hook.h`、其他 `hooker/war3hook_internal*.h`、`hooker/war3hook_proto.cpp`、`hooker/war3hook_proto_w3gs.cpp`、`hooker/war3hook_offsets.cpp`、`loader/`、`components/`、任何 `.qml`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」（越界读、长度判断之类的疑点只记进 `DESIGN.md`）。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文，也不要贴抓包样本。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6k.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；多出 / 少掉的行逐行列出，只允许：文件头注释、`#include`、新文件的 `#ifdef ENABLED_LOG` / `#endif`、新头的内容、84 行定义行去掉 `static` 前后各一行、保留文件第 1 行。
2. **函数完整**：106 个函数与分派器各在新文件里作为连续块出现（除定义行的 `static` 外逐字节相同），输出「函数名 → 新文件 → 起止行」；分派器的 106 个 `case` 每个都能在某个文件里找到定义、且只有一处定义。
3. **符号表**：开 `ENABLED_LOG` 单编这几个 obj，`dumpbin /symbols` 比对：外部符号只多出被搬的 84 个 `logBNCS_*`，不少任何符号。
4. **预处理守卫栈**：每个函数在原文件与新文件里的 `#if` 栈相同（都在 `ENABLED_LOG` 内）；函数内部 3 处 `#ifdef ENABLED_LOG` 原样在。
5. **字符串字面量多重集**：完全相同。
6. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`；MinGW 32-bit Release 编 `War3Hook` 目标全量。0 error、0 新增警告；再在**不定义** `ENABLED_LOG` 的配置下单编 5 个文件确认能编过（全文件被守卫掉）。原样输出写进 `README.md`。
7. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch6k.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\`：

- `K1-hook-proto-bncs-split.diff`
- `tools/split_batch6k.py`、`tools/verify_batch6k.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 1.27、1.24.4、1.26 各起一次：安装段「全部成功」、0 失败。
- 登录、进大厅、建房 / 进房、聊天各一次（`War3Bot\test\scripts\Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`），BNCS 协议日志里能看到 `SID_AUTH_INFO`、`SID_ENTERCHAT`、`SID_CHATEVENT`、`SID_GETADVLISTEX`、`SID_FRIENDSLIST` 等包名与解析行，与拆分前同一流程的日志逐行比对（只比包名与字段名，不贴字段值）。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6k-hook-proto-bncs-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 把 106 个函数的公共参数检查 / `(void)` 样板抽成宏或改成表驱动：本批只搬不改，可在 `DESIGN.md` 里写可行性分析。
- `war3hook_proto_w3gs.cpp`（2,118 行，W3GS 协议，同样形状）：下批候选。
- `war3hook_offsets.cpp`、`war3hook.cpp`、`war3hook_overlay.cpp`、`war3hook_game.cpp`、`war3hook_threads.cpp`：以后再排。
- `war3hook_ai*`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`：用户正在改，不排。

## 完成说明

- **状态**：已完成（2026-12-18，Gemini 4 Neon），主仓库 `D:\Qt\workspace\War3Launcher` 零改动、零提交、零推送，临时构建目录 `C:\War3Build\b6k*` 已全部清理。
- **基线**：`War3Launcher main@4099613`（在 `core.autocrlf=true` 下生成 LF 补丁，`git apply` 与 `git apply --cached` 均直接通过）。
- **交付文件与精确字节数**：
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\K1-hook-proto-bncs-split.diff`（431,029 字节，SHA-256 `A80068FB3E180E7C5A3B915A4EE26856DF35989C5A6CE7AF1578E70D4895CD8B`）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\tools\split_batch6k.py`（10,204 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\tools\verify_batch6k.py`（14,176 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\MOVE-CHECK.md`（17,640 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\DESIGN.md`（6,985 字节）
  - `D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\README.md`（6,550 字节）
  - `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6k-hook-proto-bncs-split.md`（4,340 字节）
  - `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6k-hook-proto-bncs-split-mindmap.md`（1,260 字节）
- **校验结果摘要**：
  - `verify_batch6k.py` 全部 6 项门禁 **PASS**：
    1. 行多重集：`5,501 → 5,526` 非空行（仅白名单内标题/头文件/守卫及 82 行去 `static` 变更）；
    2. 函数完整度：106 个 `logBNCS_*`（24 保留 `static` + 82 搬移去 `static`；注：任务正文笔误「84」，表内实际 `26+18+16+22=82`）+ 1 个分派器 `logBNCSPacketDetails` 逐字节无损，106/106 `case` 唯一解析；
    3. `dumpbin /symbols`（开 `ENABLED_LOG`，`/GL-`）：外部符号 `40 → 122`，`missing=0`、`extra=82`（82/82 精确匹配搬移函数）；
    4. 预处理守卫栈：107/107 完全一致，函数内部 3 处 `#ifdef ENABLED_LOG` 原样保留；
    5. 字符串字面量多重集：1,165（814 unique）零差异；
    6. 编码与换行：5 `.cpp` + 1 `.h` 全部 UTF-8 无 BOM + CRLF。
  - 编译校验全部 **PASS**：
    - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`，`-j2`）全量构建 `War3Launcher` / `War3Hook` / `War3Load` / `War3Tester` 通过，0 error、0 新增警告；
    - 禁用 `ENABLED_LOG` 单编 5 个 `.cpp` 通过，0 error、0 warning；
    - MinGW 32-bit Release（`-j2`）全量构建 `War3Hook`（`hook.dll`）通过，0 error、5 个 BNCS `.cpp` 0 警告。
  - 补丁与重放校验 **PASS**：干净 `4099613` 基线（`core.autocrlf=true`）上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0；`split_batch6k.py` 重放产物与交付补丁及全部 7 个文件逐字节完全一致。


## Claude 复核与合入（2026-12-18）

- 复核：基线 `4099613`（CRLF、`core.autocrlf=true`）上 `git apply --cached --check` 与 `git apply` 都通过，与 Grok 1j 依次应用不冲突。把原文件 82 个被搬函数定义行的 `static` 去掉后，107 个块（106 个函数 + 分派器）逐字节各在一个文件，`ENABLED_LOG` 守卫一致（唯一差异是改写的第 1 行标题），1,185 条字符串不变，无 BOM、全 CRLF；`split_batch6k.py` 重放与交付补丁逐字节相同。
- 任务书更正：搬走的是 82 个（106 − 24），不是 84，Gemini 已在完成说明里指出。
- 编译：5 个文件用真实 MSVC 参数单编 0 警告；另加 `/GL-` 单编读符号表：保留文件引用 82 个 `logBNCS_*`，4 个新文件定义 26 + 18 + 16 + 22 = 82 个，一一对应。MSVC 全量通过，MinGW `War3Hook` 0 警告。
- 实机：1.27 / 1.24.4 / 1.26 各 98 个钩子、0 失败（1.24.4 第一次 97 个，又是 `IX86ver1.dll` 等待超时，重跑 98）。登录、建房、聊天后 hook 协议日志出现的 13 种包名（`SID_AUTH_*`、`SID_ENTERCHAT`、`SID_GETADVLISTEX`、`SID_WARCRAFTGENERAL`、`SID_NEWS_INFO`、`SID_GETFILETIME` 等）与拆分前一致，覆盖保留、logon、realm、auth 四个文件。
- 未覆盖：好友 / 战队包（`_social`）在这些流程里不出现；逐字段对比没做成（新日志复用了旧日志文件名，旧的完整样本不够），以函数体逐字节相同为准。
- 合入：War3Launcher `9baad70`。
