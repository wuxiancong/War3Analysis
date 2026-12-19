# Gemini 任务：重构 Batch 6g：Launcher `hooker/war3hook_process.cpp` 按主题拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Grok 做 Grok Batch 1f（War3Launcher `managers/NetworkManager.cpp` 拆分，见 `grok-refactor-batch1f.md`）。**同一个仓库**，但文件不重叠：你只动 `hooker/`，Grok 只动 `managers/`；两人都改 `CMakeLists.txt`，但在不同的块（你在 `War3Hook` 目标 ~372 行，Grok 在主程序 ~567 行），补丁上下文只取 3 行，互不冲突。
- 前一批：6f（`war3hook_lobby.cpp` / `war3hook_ui.cpp` 按钩子拆文件）已合入 `7eb7b1b`，1.27 / 1.24.4 / 1.26 实机 98 个钩子全部安装成功。
- 编号：Gemini 用自己的序列（… 6e、6f、**6g**）；Grok 单独 `Grok Batch 1a…`。见 `refactor-batch-numbering.md`。
- 风格同 6f：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`war3hook_process.cpp`（5,112 行）文件头写的是「内存管理、Ix86ver1、进程与模块管理、魔兽争霸辅助函数」，实际后来又堆进了字符串工具、房间 / 列表框状态、Native 调用栈、英雄判定、聊天命令（`-buy` / `-move` / `-pick` …）、游戏模式同步、版本检测。主题之间几乎不互相调用，按主题拆成几个文件就能各自找得到。

6f 里说过不拆的 `war3hook_proto_bncs.cpp`、`war3hook_offsets.cpp` 本批**仍然不拆**。

## 基线

- War3Launcher `main@7eb7b1b`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai_jungle_axe*.inl`、`war3hook_ai_tranquil.inl`、`war3hook_ai_treecut.inl`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 7eb7b1b` 解到 `C:\War3Build\b6g`），**别从主工作区复制**。
- 注意：C: 盘只剩约 3 GB。只解出需要的目录（`hooker/`、`shared/`、`cmake/`、`CMakeLists.txt` 及编译需要的头），不要整仓复制；结束删除 `C:\War3Build\b6g`。

## 要做的

### G1：`war3hook_process.cpp` 拆成 6 个文件

下面是 Claude 在基线上量的分法（行号仅供参考，开工前自己再核；按实际依赖可以微调，调整写进 `DESIGN.md`）：

| 新文件 | 放哪些内容（基线行号约） |
|---|---|
| `hooker/war3hook_process.cpp`（保留） | 内存管理（`makePagesExecutable` / `restoreExecutablePages`，1–130）、Ix86ver1（131–384，含 naked 跳板 `jumpBeforeIx86ver1JumpNewPage`）、进程和模块管理（385–800：`getProcessIdByName` … `readWar3Data`） |
| `hooker/war3hook_process_room.cpp` | 房间 / 列表框 / 地图命令状态（`leaveRoomCleanup`、`resetFindRoomState`、`resetMapCommandState`、`getListBoxWar3`、`setListBoxWar3`、`findTargetNodeInListBox`、`checkRoomStateAndLog`（`DISABLED_FAST` 段）、`getGameUserName`，约 878–1513）；房间名 / 主机命令（`isTargetMapCommand` … `setJoinRoomEditBox`，约 4357–4690） |
| `hooker/war3hook_process_util.cpp` | 字符串与编码（`utf8ToWide` … `pidToSlotIndex`，约 1507–1696）；安全读写与内存探测（`safeCopyString` … `pathContainsWord`，约 2247–2549，含 `#ifndef DISABLED_HOOK` 的 `checkNetClientObject`） |
| `hooker/war3hook_process_hero.cpp` | Native 调用栈与 JASS 标签（`popNativeFuncCall` … `captureSinglePlayerHandleEvent2`、`traceHandles`，约 1697–2003）；英雄 / 队伍 / NM / CM 判定（`getDotaHeroNameByUnitId` … `processCmDraftHeroArray`，约 2004–2246；`findHeroIndexByPath`、`setTavernHandleIdToHeroes`、`findHeroIconSourceByUnitId`，约 800–877）；选人命令（`canLocalPlayerPickHeroNow` … `requestTavernSelectByIndex`，约 2779–2955）；游戏模式与 NM 队伍同步（`recordXlBanFromSync` … `updateGameModeAndNotify`，约 3927–4356） |
| `hooker/war3hook_process_commands.cpp` | 聊天命令：`handleUnhostCommand` / `handleHostCommand` / `handleLatencyCommand` / `handleMinimapCommand`（约 2550–2778）；`-buy` 商店购买（约 2956–3341，**连同 2959–2967 那组 `static` 全局**）；`-move` 点地移动与动作队列（约 3342–3630，**连同 `g_pendingUnitMove*` 那组 `static`**）；`handleShopCommand` … `isNotWord`（约 3631–3926） |
| `hooker/war3hook_process_version.cpp` | 魔兽争霸版本与窗口（`// 魔兽争霸有关` 之后：`isWar3Exe` … `detectAndSetWar3Version`，约 4691–5092）以及文件末尾的 `getMainMenuDescendantDepth` 等（如果它更贴近 UI，可留在保留文件，写进 `DESIGN.md`） |

规则：

1. 每个函数 / 注释块**整段原样**搬走，前面紧贴的说明注释跟着走（如 2779–2783 的「选人放行判定」、3077–3079 的动作串说明）。
2. 文件内 25 个 `static`（函数和全局）：只被一个新文件用的跟着走、保持 `static`；被多个新文件用的，去掉 `static` 并在新头文件 `hooker/war3hook_internal_process.h` 里声明，逐个列进 `DESIGN.md`。**不新增全局变量**，不改任何全局的初值与类型。
3. `#ifdef ENABLED_LOG` / `DISABLED_FAST` / `DISABLED_HOOK` / `DISABLED_DRAW` / `ENABLED_TRACE_HANDLES` / `_MSC_VER` 这类条件编译块不得切开；切点落在块内部时，整个块跟着同一个文件走，必要时在新文件里补一对相同的 `#ifdef` / `#endif`（像 6f 的 `DISABLED_HOOK` 那样），写进 `DESIGN.md`。
4. naked 汇编跳板 `jumpBeforeIx86ver1JumpNewPage` 与它调用的 `modifyBeforeIx86ver1JumpNewPage` 必须同在保留文件（MinGW 的 `"m"(...)` 约束依赖可见声明）。
5. 函数名、全局变量名、日志字符串（含 emoji、树形前缀 `├─ │ └─`）、函数顺序（在各自新文件内保持原相对顺序）一律不变。
6. 每个新文件开头照 6f 的写法加两行注释：`// <文件名> —— <内容>`、`// 由 war3hook_process.cpp 按主题拆分；共享声明见 war3hook_internal.h`，然后 `#include "war3hook_internal.h"`（需要的再 `#include "war3hook_internal_process.h"`）。保留文件的第 1 行说明注释改成新的实际内容。
7. `CMakeLists.txt`：新文件登记在 `hooker/war3hook_process.cpp` 下面（~372 行），按文件名排序；新头文件登记在 `hooker/war3hook_internal_lobby.h` 附近。
8. 编码与换行：UTF-8（无 BOM）+ CRLF，新文件同样。

### 生成脚本（便于重放）

用户在频繁提交，合入前基线可能前进。交付 `tools/split_batch6g.py`：输入一个干净的 `war3hook_process.cpp` + `CMakeLists.txt`，按**函数名 / 段首注释**（不按行号）切分并写出全部新文件和 diff。这样基线变了 Claude 只要重跑脚本，不用再找你。脚本找不到某个锚点时报错退出，不要猜。

## 硬性约束

- **只动**：`hooker/war3hook_process.cpp`、上面列的 5 个新 `.cpp`、新头文件 `hooker/war3hook_internal_process.h`、`CMakeLists.txt`（只改 `War3Hook` 目标块）。
- **严禁改动**：`managers/`（Grok 的范围）、`hooker/war3hook_ai*`、`hooker/war3hook.cpp`、`hooker/war3hook.h`、`hooker/war3hook_internal*.h`（除新建的那个）、`hooker/war3hook_offsets.cpp`、`hooker/war3hook_proto_*.cpp`、`loader/`、`components/`、任何 `.qml`、`translations*/`、`tester/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**：日志文本与顺序、钩子字节、返回约定都不变。做不到完全一致的地方不要硬改，写进 `DESIGN.md` 的「未合并项」。
- 不做「顺手修复」：疑似 bug 只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 本机内存小：编译 `-j2`。
- **不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。实机由 Claude 做。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6g.py` 自动检查，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）⊆ 拆分后全部文件行；多出来的行只允许是新文件头注释、`#include`、新头文件里的声明、补的 `#ifdef` / `#endif`、去掉 `static` 的那几行（逐行列出，对得上 `DESIGN.md`）；少掉的行同样逐行列出。
2. **块完整**：原文件每个顶层函数 / 全局定义（连同紧贴的前置注释）在新文件里作为连续块逐字节出现，输出「名字 → 新文件 → 起止行」表。
3. **符号表**：原文件定义的每个函数 / 变量在拆分后恰好定义一次；`dumpbin /symbols`（MSVC 目标文件，注意 `/GL` 目标看不到符号，比对时临时关 `/GL` 单编这几个 obj）比对外部符号集合，只允许多出 `DESIGN.md` 列的由 `static` 改成外部链接的。
4. **预处理守卫**：每个块在原文件和新文件里所处的 `#if` 栈相同。
5. **字符串字面量多重集**：拆分前后完全相同。
6. **编译**：MSVC 32-bit Release（`vcvarsall x86`，Ninja，`-j2`，`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher`（含 `War3Hook` / `War3Load`）；MinGW 32-bit Release 把所有动过的 `.cpp` 单独编成 `.obj`（构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`）。0 error、0 新增警告，原样输出写进 `README.md`。
7. 在干净基线上 `git apply --check` 再 `git apply`，原样输出写进 `README.md`；再用 `split_batch6g.py` 重新生成一次，与交付的 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6g\`：

- `G1-hook-process-split.diff`
- `tools/split_batch6g.py`、`tools/verify_batch6g.py`
- `MOVE-CHECK.md`、`DESIGN.md`（分组理由、`static` 处理清单、补的守卫、未合并项、实机清单）、`README.md`（命令与原样输出）

**实机验证清单**（写进 `DESIGN.md`，Claude 照做；任何一项不过就整批不合入）：

- 1.27、1.24.4、1.26 各起一次：`War3Hook.log` 安装段「全部成功」、0 失败，卸载段同数；1.24.4 / 1.26 会走 Ix86ver1 跳板。
- `Scripts\Start-AiGame.ps1 -Hero cm`（建房、进局、选人）。
- `War3Bot\test\scripts\` 下 `Test-RoomFlow`、`Test-RoomCommands`、`Test-HoldSlot`、`Test-ReadyColor`（房间命令、`/host` `/unhost`）。
- 进局后 RemoteControl `buy` / `move` 各发一次（`-buy` / `-move` 管道），日志与改前一致。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6g-hook-process-split.md` + `refactor-batch6g-hook-process-split-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `war3hook_proto_bncs.cpp`、`war3hook_offsets.cpp`：协议日志 / 偏移表，不拆。
- `registerGlobalVariables`（`war3hook_game.cpp`，约 1,926 行）、`gameJassVariableDataThread_1`（`war3hook_threads.cpp`，约 1,600 行）：函数内部拆分，另排。
- `war3hook_ai*`：用户正在改，不排。

## 完成说明

已完成（Gemini 4 Neon）。基线 `War3Launcher main@7eb7b1b`。零可见行为变化，未改主仓库，未提交、未推送，未启动 bnetd / War3Bot / War3Launcher / war3，主工作区原有未提交改动未带入补丁，临时目录 `C:\War3Build\b6g*` 已全部清理。

交付清单（字节大小）：

- `patches/refactor-batch6g/G1-hook-process-split.diff` — 338142
- `patches/refactor-batch6g/tools/split_batch6g.py` — 8097
- `patches/refactor-batch6g/tools/verify_batch6g.py` — 15041
- `patches/refactor-batch6g/MOVE-CHECK.md` — 4572
- `patches/refactor-batch6g/DESIGN.md` — 6150
- `patches/refactor-batch6g/README.md` — 4699
- `analyses/refactor-batch6g-hook-process-split.md` — 2679
- `analyses/refactor-batch6g-hook-process-split-mindmap.md` — 1458

校验结果摘要：
- `war3hook_process.cpp`（5,112 行）拆为 6 个主题文件（`war3hook_process.cpp` 799 行、`commands` 1,206 行、`hero` 1,239 行、`room` 974 行、`util` 491 行、`version` 428 行）；全部 25 个 `static` 均落在 `war3hook_process_commands.cpp`，无需新建 `war3hook_internal_process.h`，无 `static` 改外部链接。
- `verify_batch6g.py` 全门禁 PASS：行多重集 PASS（仅更新保留文件第 1 行标题注释 + 新文件头 2 行注释与 `#include`）、156/156 函数块逐字节匹配、156/156 预处理守卫栈一致、真实 COFF `dumpbin /symbols` 外部符号 `175 -> 175`（`missing=0, extra=0`）、字符串字面量 `1,012/1,012`、全部 6 个文件 UTF-8 无 BOM + CRLF。
- 干净基线 `7eb7b1b` 上 `git apply --check` / `git apply` 均 exit 0，应用后 7 个文件与生成树逐字节一致；`split_batch6g.py` 重放产出的 diff 与交付文件（338,142 B）逐字节 100% 相同。
- MSVC 32-bit Release（Ninja `-j2`，`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）全量编过整个 `War3Launcher`（含 `War3Hook` / `War3Load` / `War3Tester`），0 error、0 新增 `warning C`。
- MinGW 32-bit Release（Ninja `-j2`）单独编译全部 6 个改动 `.cpp.obj`，0 error、0 warning 通过。
- 实机回归清单已写入 `DESIGN.md`，留待 Claude 合入后执行。

## Claude 复核与合入（2026-12-18）

- 复核：G1 在 `7eb7b1b` 上与 Grok 的 F1 依次干净应用（`CMakeLists.txt` 改不同块）。自写脚本核对：原文件行只少了被改写的第 1 行标题注释，多出的只有文件头注释、`#include` 和空行；157 个顶层块各在一个文件里逐字节出现，`#if` 守卫栈一致；字符串 1023/1023。6 个文件用真实 MSVC 参数编译 0 警告。`split_batch6g.py` 重放生成的文件与补丁结果逐字节相同（diff 文本只差 git blob 哈希）。
- 合入 War3Launcher：MSVC 全量编译 0 警告；MinGW 6 个文件编译通过（整体 MinGW 构建被 `war3hook_ai_jungle_common.inl` 的 `fscanf_s` 卡住，与本批无关）。
- 实机：1.27、1.24.4、1.26 各起一次均 98 个钩子安装成功、0 失败；`Start-AiGame -Hero cm` 正常；`move` 正常，`buy` 在商店范围内购买成功（125 金，栏位 1 艾西菲的远古祭祀 ×4）；RoomFlow 0 失败、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7。
- 未验到：卸载段（只在 war3 正常退出时写，本次都是 killgame / Launcher 退出带走 war3）。卸载代码在 `war3hook.cpp`，本批未动。
