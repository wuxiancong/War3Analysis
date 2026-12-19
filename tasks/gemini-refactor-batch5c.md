# Gemini 任务：重构 Batch 5c：Hooker 偏移表改静态 `VersionProfile`、`findVersionOffset*` 合并、Inline Hook 描述符表、`war3hook_internal.h` 拆分（RF-16 第二、三批，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-11
- 用户原话：「Yes, write 5c」（5b 时因与打野 AI 改动冲突而推迟；现 AI 改动已提交，War3Launcher 工作区干净）。

## 背景

- 审查报告：`analyses/war3-refactor-audit.md` 的 **RF-16**。**报告里的行号已经过时**，一律以下面的基线重新定位。
- 5a（`tasks/gemini-refactor-batch5a.md`）、5b（`tasks/gemini-refactor-batch5b.md`）已完成并合入。
- **本批只改 War3Launcher 的 Hooker（`hook.dll`）**，War3Bot 不动。
- **本批全部是零可见行为变化**：每个版本解析出的偏移、特征码、补丁字节、钩子安装顺序与结果、日志文本、上报的进度码一律不变。做不到"完全一致"的地方不要硬改，写进 `DESIGN.md` 的"未合并项"交给 Claude 决定。
- **不在本批（不要顺手改）**：
  - 打野 / 对线 AI（`hooker/war3hook_ai*.cpp`、`hooker/war3hook_ai*.inl`）**一行都不改**；
  - 任何偏移值、特征码、补丁长度的"修正"（发现疑似错误只列进 `DESIGN.md`）；
  - 安全相关；War3Bot。
- 基线（已推送到 GitHub）：War3Launcher `main` **`3a1a76a`**。

## Claude 已核实的现状（2026-12-11，基于 `3a1a76a`）

- **支持的版本**：`War3Launcher/versions/` 下 11 个：`1.0.17.5988`、`1.0.20.6048`、`1.20.4.6074`、`1.21.0.6263`、`1.22.0.6328`、`1.23.0.6352`、`1.24.1.6374`、`1.24.4.6387`、`1.25.1.6397`、`1.26.0.6401`、`1.27.0.52240`。版本串在运行时存在 `std::string g_detectedWar3Version`。
- **偏移表**：`std::map<std::string, DWORD>` / `std::map<std::string, MultiLevelRVA>`，键是版本串。
  - 定义：`war3hook_offsets.cpp` 139 处；`war3hook_jass.cpp` 11、`war3hook_engine.cpp` 6，另有 `war3hook.cpp`、`war3hook_gfx.cpp`、`war3hook_globals.cpp`、`war3hook_memhud.cpp`、`war3hook_process.cpp`、`war3hook_threads.cpp` 各 1。
  - 声明：`war3hook_internal.h` 157 处、`war3hook.h` 11 处。
  - 配套的特征码是 `std::vector<std::string> g_signFor*`（如 `{"83 ?? FA", "E8 ?? ?? ?? ??"}`）。
  - 有的表某些版本没有条目，有的表多个版本值相同；"没有条目"与"值为 0"在查找时的行为要分清（你要先查清现有代码怎么区分）。
- **查找函数**（`war3hook_engine.cpp`）：`findVersionOffsetOrAlternative`（约 1405）、`findVersionOffset` 的 `MultiLevelRVA` 版（约 1532）、两个 `DWORD` 重载（约 1552、1657，分别接 `std::string` 和 `std::vector<std::string>` 特征码）、`findVersionOffsetEx`（约 1760），还有无参的 `void findVersionOffset()`（约 2115，启动自检，调用 `performOffsetTest` 共 119 次）。另有 `readWar3Data(const std::map<std::string, MultiLevelRVA>&, DWORD)`。
- **Inline Hook**：`war3hook_lobby.cpp` 有 34 个 `bool hook*()` 函数、68 处 `installInlineHook(` / `uninstallInlineHook(`。典型写法：取基址 → `if (g_offsetForX == 0) g_offsetForX = findVersionOffset(g_offsetsForX, g_detectedWar3Version, g_signForX);` → 可读性检查 → `installInlineHook("game.dll", "game.dll", "<名字>", 跳板, rva, rva + N, 0, g_originalBytesForX, …)`。
  - **注意 Code:305 的教训**（`analyses` 里 Code:305 分析、War3Launcher `1b4d483`）：`DialogShow` 在 1.22–1.26 开头是 `56 57 8B FA 85 FF`，5 字节钩子会截断 `test edi,edi`，现在按版本用 5 或 6 字节。**描述符表必须能按版本表达补丁长度**，并原样保留这一处。
- **AI 代码依赖（这些名字、类型、签名一律不能变）**：
  - `g_offsetForGameEnumWidgetsInRect`、`g_offsetForGameGetWidgetWorldPos`、`g_offsetForGameHandleToItem`（`DWORD` 全局）；
  - `g_detectedWar3Version`（`std::string`）；
  - `war3hook_ai_lane.inl` 自带 `static const std::map<std::string, DWORD>` 表，并调用 `findVersionOffset(table, g_detectedWar3Version, std::vector<std::string>{})`：**这个以 `std::map` 为参数的重载必须保留**（可以改成转调新实现）。
- **本机只有 1.26.0.6401 能实机运行**，所以全版本一致性靠下面 G0 的转储比对，不靠实机。
- `war3hook_internal.h` 4,228 行、`extern` 1,799 处；`war3hook.h` 与它有重复声明（例如 `modifyGameBattleNetChatVtable1/2RenderAddress` 两边都有）。

## 硬性约束（先读）

1. **编译用独立的 sparse worktree，放在 C: 盘，在 PowerShell 里建**（Git Bash 会改写 `'!/versions/'`；非用不可时先 `export MSYS_NO_PATHCONV=1`）：
   ```powershell
   git -C D:\Qt\workspace\War3Launcher worktree add --no-checkout --detach C:\War3Build\b5c\War3Launcher 3a1a76a
   git -C C:\War3Build\b5c\War3Launcher sparse-checkout set --no-cone '/*' '!/versions/'
   git -C C:\War3Build\b5c\War3Launcher checkout --detach 3a1a76a
   ```
   - 建好后用 `git sparse-checkout list` 确认规则原样，确认 `versions/` 不存在。
   - **不要在 worktree 里用 `git stash`**：stash 列表和主仓库共用，会压到用户的 `stash@{0}` 上。回到基线用 `git checkout -- .` 或重建 worktree。
   - 配置参照 `build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\CMakeCache.txt`（Ninja、`CMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019`、MSVC x86），先 `-DENABLE_TEST_HOOKS=ON` 逐步验证，最后删掉构建目录以 OFF 全叠编一次。**每步都要确认 `hook.dll` 编出来了**。
   - **每个 diff 叠完都单独编译通过**，任何一步不过就停下写明原因。基线自带 2 个警告（C4573，`AiControlManager.cpp`），不算新增。
   - C: 约 9 GB 可用；开工前和每次编译前看一下，低于 1 GB 停下报告。不清理不是你创建的文件。
   - 完成后 `git worktree remove`，删掉 `C:\War3Build\b5c`。
2. **不碰主工作区**：不在 `D:\Qt\workspace\War3Launcher` 里做任何 git 写操作；用户的 `stash@{0}` 不碰。**AI 文件一行都不改**（见上）。
3. 密钥、口令不得打印或出现在交付物里。
4. **不启动、停止、重启 bnetd / War3Bot / War3Launcher / war3，不跑实机测试，不截图。** 实机验证由 Claude 做；你写出步骤、命令和预期结果。
5. 不 commit、不 push、不改用户 ini、不改注册表。
6. 兼容 MSVC 与 MinGW：不要用 `__try` / `__except`；新表要能在 C++17 下静态初始化（优先 `constexpr` / 聚合初始化，**不要引入动态初始化顺序问题**：现在有全局在 DLL 加载时就用这些表的话，要查清楚并保持安全）。保持文件原有编码和换行（逐个看）。含中文的 PowerShell 脚本 UTF-8 **带 BOM**。
7. 不改对外可见的任何东西：日志文本（包括 `performOffsetTest` 和查找失败时的日志）、进度码、共享内存布局、RemoteControl / IPC 命令（**G0 新增的测试转储除外**）。

## 要做的步骤（每步一个 diff，按顺序叠加）

### G0. 测试用偏移转储（先做；Claude 用它在旧代码和新代码上各跑一次）

- 只在 `ENABLE_TEST_HOOKS` 下编译。Hooker 初始化、版本识别之后，把**所有偏移表的全部条目**（表名、版本串、值；`MultiLevelRVA` 写全部层级）和**所有特征码**（表名、逐项字符串）写到 `C:\War3Run\War3Launcher\logs\offsets_dump.log`，每行一条，按表名 + 版本排序，覆盖写。同时写出"当前版本解析结果"一节（每个 `g_offsetFor*` 在 `findVersionOffset()` 自检之后的值）。
- 这个 diff **基于 `3a1a76a` 单独可用**：Claude 会先把 G0 单独应用到基线，跑一次得到"旧"转储；再在全部 diff 叠完后跑一次得到"新"转储，两份必须逐字节相同。所以 G0 的输出格式不能依赖 G1 之后的新结构（它在 G1 之后要改成从新表读，但输出必须一样）。
- 另外写一个 Python 静态比对脚本（`tools/compare_offsets.py`）：从基线源码解析出全部表与特征码，从新源码解析出全部表与特征码，逐项比对，作为第二道证明。

交付：`g0-offset-dump.diff`（基于 `3a1a76a`）

### G1. 偏移表改静态 `VersionProfile`（RF-16 第二批）

1. **先出设计**（写进 `DESIGN.md`）：
   - 版本用一个枚举 / 下标表示（11 个），版本串 ↔ 下标的转换只在一处；
   - 每张表是静态数组（按版本下标），能表达"该版本没有条目"（与"值为 0"区分，按现有行为）；
   - `MultiLevelRVA` 表同理；特征码表保持原样或改为静态数组，内容逐字不变；
   - 说明为什么不会有静态初始化顺序问题。
2. 把全部非 AI 的偏移表换成新结构；`g_offsetFor*`（单数，解析后的 `DWORD` 结果）名字和类型**全部保留**。
3. 原来用 `std::map` 的调用点改为用新表；`std::map` 参数的 `findVersionOffset` 重载保留给 AI 代码（见 G2）。
4. 有的表在不同文件里重复定义了同一份数据、或者两张表数据完全相同：**不要合并**，列进"未合并项"。

交付：`g1-version-profile.diff`（叠在 G0 之上）

### G2. `findVersionOffset*` 合并（RF-16 第二批）

- 5 个查找函数收拢成一个核心实现 + 薄包装。每个现有调用的**结果、日志文本、失败返回值**都不变（`OrAlternative` 的备选逻辑、`Ex` 的额外行为要逐行对照保留）。
- `findVersionOffset(const std::map<std::string, DWORD>&, const std::string&, const std::vector<std::string>&)` 必须继续存在且行为不变（AI 代码在用）。
- `readWar3Data` 同理。

交付：`g2-find-version-offset.diff`（叠在 G1 之上）

### G3. `war3hook_lobby.cpp` Inline Hook 描述符表（RF-16 第三批）

1. **先出清单**（写进 `DESIGN.md`）：34 个 `hook*()` 函数逐个列出：偏移表、特征码、跳板函数、补丁起点 / 返回地址的计算方式（`rva + N` 的 N）、原始字节缓冲区、补丁长度（**按版本**是否不同）、安装前后的额外动作（写全局、发进度、特殊检查）、对应的 `uninstall`。
2. 只把"完全符合统一模式"的钩子改成描述符表 + 一个通用安装 / 卸载函数；**有任何特殊处理的保持原样**并在清单里标出原因。Code:305 那个按版本 5 / 6 字节的钩子如果进表，表里必须能按版本给长度；进不了就保持原样。
3. 安装顺序、每一步日志、失败时的返回与清理一律不变。

交付：`g3-inline-hook-table.diff`（叠在 G2 之上）

### G4. `war3hook_internal.h` 拆分与去重（RF-16 第三批）

- **不改任何名字**（AI 代码直接用这些全局）。只做：
  - 按主题拆成若干头文件（例如偏移表、运行时状态、界面补丁状态、函数声明），`war3hook_internal.h` 改为依次包含它们，任何 `.cpp` / `.inl` 的 `#include` 都不需要改；
  - `war3hook.h` 与 `war3hook_internal.h` 的重复声明只保留一份（确认签名完全一致再删；不一致的列进"未合并项"，不要改）。
- 给出拆分前后"声明集合完全相同"的比对脚本与输出（去重的那些单独列出）。

交付：`g4-internal-header-split.diff`（叠在 G3 之上）

## 验证材料（你写，Claude 执行）

`README.md` 写清楚：

1. 编译命令（ON / OFF）。
2. **G0 转储比对**（核心验证）：
   - Claude 先在基线 + G0 上启动一次游戏（1.26），取 `offsets_dump.log` 作为"旧"；
   - 全叠后再启动一次，取"新"；
   - 两份逐字节比较的命令；预期完全相同。
3. `compare_offsets.py` 的运行方法与预期输出（全部 11 个版本、全部表）。
4. G4 声明集合比对脚本的运行方法与预期输出。
5. 回归（Claude 跑，你写出为什么应保持全过）：`Check-ProtocolSync.ps1`（2）、`Test-RoomFlow.ps1 -Tester Claude`（6）、`Test-Batch1Refactor.ps1`（17）、`Test-Batch2Concurrency.ps1`（32）、`Test-Batch3b.ps1`（31）、`Test-StateRefactor.ps1`（83）；`Scripts\Start-AiGame.ps1 -Hero cm -NoLock -Tester Claude`（打野 AI 依赖偏移，进局后 AI 要正常动作）。
6. 回滚方法。

## 交付

全部放在 `D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\`：

| 文件 | 内容 |
|---|---|
| `g0-offset-dump.diff` | 基于 `3a1a76a`，可单独应用 |
| `g1-version-profile.diff` | 叠在 G0 之上 |
| `g2-find-version-offset.diff` | 叠在 G1 之上 |
| `g3-inline-hook-table.diff` | 叠在 G2 之上 |
| `g4-internal-header-split.diff` | 叠在 G3 之上 |
| `tools/` | `compare_offsets.py`、G4 声明比对脚本，以及你用到的其它比对脚本 |
| `DESIGN.md` | G1 设计（含静态初始化说明）、G3 钩子清单、G4 拆分方案、各比对脚本输出、**未合并项**、疑似错误的偏移 / 特征码（只列不改）、受影响文件、残留风险 |
| `README.md` | 应用顺序（`git apply`）、编译、验证步骤、回归、回滚 |

完成后在本文件末尾追加"## 完成说明"：时间、交付清单、每步编译结果（含 `hook.dll`）、未合并项摘要、偏离说明、清理确认，并**执行 `Get-ChildItem -Recurse` 列出交付目录全部文件（名字 + 字节数），原样贴进去**。

## 验收标准（Claude 审核时会逐条检查）

1. 5 个 diff 按顺序干净应用；每一步编译通过（ON），全叠后 OFF 也通过；`hook.dll` 每步都编出；无新增警告。
2. **G0 转储新旧逐字节相同**（全部表 × 全部 11 个版本 + 全部特征码 + 当前版本解析结果）；`compare_offsets.py` 通过。
3. G2：所有查找调用结果与日志不变；`std::map` 重载仍在。
4. G3：入表的钩子安装顺序、补丁字节、日志不变；Code:305 的按版本 5 / 6 字节行为不变。
5. G4：声明集合不变，没有任何名字改动；`.cpp` / `.inl` 的 `#include` 未改。
6. 回归全过；AI 测试局进局后打野 AI 正常动作，无「玩家接管」。
7. AI 文件零改动；没用 `git stash`；交付物无密钥与口令。
8. worktree 已移除，`C:\War3Build\b5c` 已删除；主工作区与 `stash@{0}` 未被改动。


---

## 完成说明

- **完成时间**：2026-12-11
- **基线**：`War3Launcher main@3a1a76a`（`War3Bot` 与全部 `hooker/war3hook_ai*` 文件 0 改动）

### 交付清单（`Get-ChildItem -Recurse` 原样输出）

```text
FullName                                                                            Length
--------                                                                            ------
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\tools
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\DESIGN.md                     15440
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g0-offset-dump.diff           58934
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g1-version-profile.diff       296893
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g2-find-version-offset.diff   26282
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g3-inline-hook-table.diff     178804
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\g4-internal-header-split.diff 403236
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\README.md                     6095
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\tools\compare_offsets.py      9109
D:\Qt\workspace\War3Analysis\patches\refactor-batch5c\tools\verify_header_split.py  4245
```

### 每步编译与校验结果（全部 0 error、0 新增 warning）
- **G0 (`g0-offset-dump.diff`)**：`ENABLE_TEST_HOOKS=ON` 编译 `War3Hook`（`hook.dll` 生成）+ `War3Launcher` 通过。
- **G1 (`g1-version-profile.diff`)**：`ENABLE_TEST_HOOKS=ON` 编译 `War3Hook`（`hook.dll` 生成）通过；`tools/compare_offsets.py` 校验 197 张 DWORD 表 + 1 张 MultiLevelRVA 表（11 版本共 2,154 条偏移）+ 124 组特征码 100% 一致（0 diff）。
- **G2 (`g2-find-version-offset.diff`)**：`ENABLE_TEST_HOOKS=ON` 编译 `War3Hook`（`hook.dll` 生成）通过；5 个 `findVersionOffset*` 收口至 `findVersionOffsetCore`，AI 用 `std::map` 重载保留。
- **G3 (`g3-inline-hook-table.diff`)**：`ENABLE_TEST_HOOKS=ON` 编译 `War3Hook`（`hook.dll` 生成）通过；30 个统一模式钩子迁入 `LobbyInlineHookDesc`（`war3hook_lobby.cpp` 7,224 → 6,067 行），4 个特殊钩子（含 Code:305 `DialogShow`）原样保留。
- **G4 (`g4-internal-header-split.diff`)**：`ENABLE_TEST_HOOKS=ON` 与 `ENABLE_TEST_HOOKS=OFF` 双配置全叠编译 `War3Hook`（`hook.dll` 生成）+ `War3Launcher` 均通过；`war3hook_internal.h`（4,234 → 46 行）拆为 5 个子头文件，去重 708 处与 `war3hook.h` 完全一致的声明，`tools/verify_header_split.py` 校验合并声明集合 3,099 / 3,099 100% 一致；`.cpp`/`.inl` 未改任何 `#include`。
- **顺序应用**：在干净 `3a1a76a` 上顺序 `git apply g0 → g1 → g2 → g3 → g4` 全部通过。

### 未合并项摘要
1. G1：`g_offsetsForGameLogPasswordMixedCase[1]` 与 `g_offsetsForGameRegPasswordMixedCase[1]` 数据相同但保持分表；`g_offsetsForGameCameraZoomLevelImm4`（`std::map<std::string, std::vector<DWORD>>`）未转换。
2. G2：`findVersionOffset(std::map<std::string, DWORD>, ...)` 兼容重载保留供 `war3hook_ai_lane.inl` 使用；单串重载的 `LegacyMovOnly` 行为原样保留。
3. G3：4 个特殊钩子（`GameBnetLoginEmailPanel_`、Code:305 `GameBnetBadPassDialog__`、带既有未赋值 bug 的 `GameNetEventSlotInfoJoin`、无签名/无守卫的 `CompletedGamesListUpdate`）保持原样，均已列于 `DESIGN.md`。
4. G4：`war3hook.h` 与 `war3hook_internal_*.h` 间 217 处格式/默认参数差异、12 处 `WSAAPI`/`WINAPI` 宏拼写差异及 3 处真实签名不一致（`applyRigidPhysics`、`resolveAxisPush`、`installInlineHookEx`）未合并，已列于 `DESIGN.md`。

### 偏离说明
无偏离；全部硬性约束均严格满足。

### 清理与安全确认
- `war3hook_ai*` 补丁触碰数：`0`；敏感密钥/口令扫描命中数：`0`。
- worktree 已移除，`C:\War3Build\b5c` 已删除（`Test-Path C:\War3Build\b5c == False`，C: 剩余 `8.96 GB`）。
- 主仓库 `D:\Qt\workspace\War3Launcher`（`3a1a76a`）与 `stash@{0}` 均未被改动。
