# Gemini 任务：重构 Batch 6f：Launcher `hooker/war3hook_lobby.cpp`、`hooker/war3hook_ui.cpp` 按钩子拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-17
- 用户原话：「分别给Gemini 和Grok 写任务」
- 同时进行：Grok 做 1e（War3Bot `MatchStatsProvider::loadMatch`，见 `grok-refactor-batch1e.md`）。两批不在同一个仓库，互不影响。
- 前几批：6e（`AiRemoteCommands.cpp` / `main_commands.cpp`）、1a–1d（War3Bot `client.cpp` / `botmanager.cpp` / `netmanager.cpp` / `StatsPage.qml`）都已合入。
- 延续 6a / 6e 风格：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这两个

这两个文件原来等启动弹窗过滤做完再拆，现在已经做完了（`4f0a200`，改的是 `war3hook_lobby.cpp` 的 `GameBnetBadPassDialog__` 段）。它们是 Launcher 里除 AI、协议日志、偏移表以外最大的两个手写文件，而且每个钩子各自成段，段首都有 `// <钩子名> Hook 实现` 注释，边界清楚。

| 文件 | 行数 | 钩子段数 | 段首注释位置（基线） |
|---|---|---|---|
| `hooker/war3hook_lobby.cpp` | 6,150 | 34 | 150、271、522 … 5947（`// ... Hook 实现`） |
| `hooker/war3hook_ui.cpp` | 5,741 | 30 | 7、257、391 … 5576 |

（行号是 Claude 在基线上量的，开工前自己再核一遍。）

## 基线

- War3Launcher `main@c3b00a3`（已推送）。
- 工作区里有**用户自己的未提交改动**：`hooker/war3hook_ai_jungle_axe*.inl`、`war3hook_ai_tranquil.inl`、`war3hook_ai_treecut.inl` 等，不是你的，不要带进补丁。用干净 worktree / 浅检出从基线取文件（`C:\War3Build\b6j`），**别从主工作区复制**。

## 要做的

### J1：`war3hook_lobby.cpp` 拆成 4 个文件

按阶段分组（以段首注释为准，下面是 Claude 的建议分法，可以按实际依赖微调，调整写进 `DESIGN.md`）：

| 新文件 | 放哪些段 |
|---|---|
| `hooker/war3hook_lobby_ingame.cpp` | `GameEventDispatchInGame_`、`GameEnqueuePlayerAction_`、`GameChatRecipientInGame_`、`GameNetEventInGameAction` |
| `hooker/war3hook_lobby_bnet.cpp` | `GameBnetLoginEmailPanel_`、`GameBnetBadPassDialog__`（含 `findGameDialogKeyBeforeCall`、`isSilentSkippableGameDialogKey`、`logAutoLoginPasswordBoxState`）、`GameLogPasswordMixedCase`、`GameRegPasswordMixedCase`、`GameValidateIllegalChars` |
| `hooker/war3hook_lobby_list.cpp` | `GameLobbyNewsInformation`、`GameLobbyHotkeyRebinding`、`GameLobbySendChatMessage`、`GameLobbyEnterCustomGame`、`GameCustomGameJoinMyRoom`、`GameCustomGameFillMyList`、`GameGetFirstVisibleIndex`、`GameNetEventGetAdvListEx`、`GameCustomGameCreateRoom`、`GameCustomGameEnableHost`、`CompletedGamesListUpdate` |
| `hooker/war3hook_lobby.cpp`（保留） | 房间内与网络事件：`GameRoom_SendChatMessage`、`GameRoomPlayerJoinNotify` / `LeftNotify`、`GameNetEventSlotInfoJoin`、`GameNetEvent__PlayerInfo`、`GameNetEventPlayerLoaded`、`GameNetEvent____SlotInfo`、`GameNetEventCountdownStart` / `End`、`GameNetEventChatFromHost`、`GameUpdateSlotTextFrames`、`GameNetEventBroadcasting`、`GameNetEventCheckMapSize`、`EnterCriticalSectionWrap` |

1. 文件顶部匿名命名空间里的 `LobbyInlineHookDesc` / `installLobbyInlineHook` / `uninstallLobbyInlineHook` 被很多段共用：移到新头文件 `hooker/war3hook_internal_lobby.h`（结构体定义 + 函数声明），实现留在 `war3hook_lobby.cpp`，去掉匿名命名空间改为普通外部链接；名字不改。在 `DESIGN.md` 里说明。
2. 文件内其余 32 个 `static` 函数 / 常量：只被一个段用的跟着段走；被多个新文件用的，改成外部链接并在 `war3hook_internal_lobby.h` 声明，逐个列在 `DESIGN.md`。**不新增全局变量**，已有全局变量的定义位置不动（仍在原来的 `.cpp` 或 `war3hook_game.cpp`）。
3. 每段的 `#if defined(_MSC_VER)` / `#elif defined(__GNUC__)` naked 汇编跳板**整段原样**搬走，一个字节都不改；跳板与它调用的 `doSomeThings...` 函数必须在同一个文件里（MinGW 的 `"m"(...)` 约束依赖可见声明）。
4. `kHookDesc_*` 这类 `static const LobbyInlineHookDesc` 描述符跟着它的钩子段走。

### J2：`war3hook_ui.cpp` 拆成 4 个文件

| 新文件 | 放哪些段 |
|---|---|
| `hooker/war3hook_ui_mainmenu.cpp` | `GameMainMenuUIInitFrames`、`GameMainMenuBnetDisabled`、`GameMainMenuUIHideFrames`、`GameMainMenuUIUnregister`、`GameMainMenuLockingCount`、`GameMainMenuUIAlphaCheck`、`GameMainMenuFrameVtable_` |
| `hooker/war3hook_ui_bnet.cpp` | `GameBnetMainUIHideFrames`、`GameBnetMainUIBackground`、`GameBnetChatUIHideFrames`、`GameBnetJoinUIHideFrames`、`GameBnetLoginUIInitFocus`、`GameConnectDialogVtable_`、`GameBattleNetMainVtable_`、`GameBattleNetChatVtable1` / `2`、`GameBattleNetJoinVtable_`、`GameBattleNetRoomVtable_` |
| `hooker/war3hook_ui_ingame.cpp` | `GamePrimaryGameUIVtable_`、`GameChatEditBarUIVtable1` / `2`、`GameCamerasHandleVtable_`、`GameRoomCountdownTicking`、`GameLoadingProgressValue` |
| `hooker/war3hook_ui.cpp`（保留） | 进程与全局：`GameMasterCleanupProcess`、`GameWindowDestroyProcess`、`GameGlobalConfigFloatGet`、`GameGlobalConstStringGet`、`GameElementHitTestResult`、`GameGlobalFrameDefLookup` |

规则同 J1。`war3hook_ui.cpp` 只有 2 个 `static`，按同样办法处理。

### 两块都要

- `CMakeLists.txt`：新文件登记在 `hooker/war3hook_ui.cpp` / `hooker/war3hook_lobby.cpp` 旁边（357–358 行附近），顺序与文件名一致。
- 每个新文件开头照 `war3hook_ui.cpp` 现在的写法加两行说明注释（`// <文件名> —— <内容>`、`// 由 war3hook_lobby.cpp 按钩子拆分；共享声明见 war3hook_internal.h`），然后 `#include "war3hook_internal.h"`（需要的再 `#include "war3hook_internal_lobby.h"`）。
- 保持原文件编码与换行：UTF-8（无 BOM）+ CRLF。新文件同样。
- 函数名、全局变量名、日志字符串（含 emoji、树形前缀 `├─ │ └─`）、钩子安装 / 卸载顺序（在 `war3hook.cpp` 的任务表里，不在本批改动范围）一律不变。

## 硬性约束

- **只动**：`hooker/war3hook_lobby.cpp`、`hooker/war3hook_ui.cpp`、上面列的新 `.cpp`、新头文件 `hooker/war3hook_internal_lobby.h`、`CMakeLists.txt`。
- **严禁改动**：`hooker/war3hook_ai*`、`hooker/war3hook.cpp`、`hooker/war3hook.h`、`hooker/war3hook_offsets.cpp`、`hooker/war3hook_engine.cpp`、`hooker/war3hook_game.cpp`、`loader/`、`managers/`、`components/`、任何 `.qml`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**：生成的机器码之外，钩子跳板字节、`ret 0x14` 之类的返回约定、日志文本与顺序都不变。做不到完全一致的地方不要硬改，写进 `DESIGN.md` 的「未合并项」交给 Claude。
- 不做「顺手修复」：疑似 bug 只记进 `DESIGN.md`。
- 安全相关（自动登录密码处理、`logAutoLoginPasswordBoxState` 只记长度不记内容）只搬不改；补丁与文档里不得出现任何密码 / 密钥原文。
- 本机内存小：编译 `-j2`，sparse checkout；临时目录 `C:\War3Build\b6j`，结束删除。
- **不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。实机由 Claude 做。

## 每步校验（J1、J2 各自做，结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6f.py` 自动检查，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去掉行尾空白）的多重集 ⊆ 拆分后全部文件行的多重集；多出来的行只允许是新文件头注释、`#include`、新头文件里的声明、去掉的 `namespace {` / `}`、`static` 关键字被去掉的那几行（逐行列出，应能一一对上 `DESIGN.md`）。
2. **段完整**：原文件里每个 `// ... Hook 实现` 段（到下一个段首为止）在新文件里作为连续块原样出现（逐字节相同），输出「段名 → 新文件 → 起止行」表。
3. **符号表**：原文件定义的每个函数 / 变量（含 naked 跳板 `jumpWhenCall...`、`doSomeThings...`、`hook...` / `unhook...`、`find...`）在拆分后恰好定义一次；用 `dumpbin /symbols`（MSVC 目标文件）比对拆分前后外部符号集合，只允许多出 `DESIGN.md` 里列的那几个由 `static` 改成外部链接的。
4. **字符串字面量多重集**：拆分前后完全相同。
5. **编译**：MSVC 32-bit Release（`vcvarsall x86`，Ninja，`-j2`）编整个 `War3Launcher`（含 `hook.dll`）；MinGW 32-bit Release 至少把所有动过的 `.cpp` 单独编成 `.obj`（`ninja CMakeFiles/War3Hook.dir/hooker/<文件>.cpp.obj`，构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`），原样输出写进 `README.md`。
6. 在干净基线上按顺序 `git apply --check` 再 `git apply`，原样输出写进 `README.md`。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6f\`：

- `J1-hook-lobby-split.diff`、`J2-hook-ui-split.diff`（J2 以 J1 应用后为基线，因为都改 `CMakeLists.txt`）
- `tools/verify_batch6f.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`（内容同 6e）

**实机验证清单**（写进 `DESIGN.md`，Claude 照做；任何一项不过就整批不合入）：

- `Scripts\Start-AiGame.ps1 -Hero cm`（启动、自动登录、建房、进局把这些钩子全走一遍）。
- `War3Bot\test\scripts\` 下 `Test-RoomFlow`、`Test-RoomCommands`、`Test-HoldSlot`、`Test-ReadyColor`、`Test-ChatTranslate`、`Test-ChatTranslateSend`。
- `War3Hook.log` 安装段每个钩子都是 `[OK ✅]`，卸载段同样，与改前一局逐行对比钩子列表。
- 1.24.4、1.26 各起一次看安装段（这两版钩 6 字节入口）。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6f-hook-lobby-ui-split.md` + `refactor-batch6f-hook-lobby-ui-split-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `hooker/war3hook_proto_bncs.cpp`（6,477 行）、`war3hook_offsets.cpp`（6,037 行）：基本是协议日志 / 偏移表，长但简单，不拆。
- `registerGlobalVariables`（1,926 行）、`gameJassVariableDataThread_1`（1,588 行）、`findVersionOffset`（810 行）：另排。
- `war3hook_ai*`：不排。

## 完成说明

已完成（Gemini 4 Neon）。基线 `War3Launcher main@c3b00a3`。零可见行为变化，未改主仓库，未提交、未推送，未启动 bnetd / War3Bot / War3Launcher / war3，主工作区原有的 `hooker/war3hook_ai_*.inl` 未提交改动未带入补丁，临时目录 `C:\War3Build\b6j*` 已全部清理。

交付清单（字节大小）：

- `patches/refactor-batch6f/J1-hook-lobby-split.diff` — 425622
- `patches/refactor-batch6f/J2-hook-ui-split.diff` — 432579
- `patches/refactor-batch6f/tools/verify_batch6f.py` — 16855
- `patches/refactor-batch6f/MOVE-CHECK.md` — 9650
- `patches/refactor-batch6f/DESIGN.md` — 6739
- `patches/refactor-batch6f/README.md` — 5447
- `analyses/refactor-batch6f-hook-lobby-ui-split.md` — 3691
- `analyses/refactor-batch6f-hook-lobby-ui-split-mindmap.md` — 1717

校验结果摘要：
- `verify_batch6f.py` 全门禁 PASS：
  - J1 `war3hook_lobby.cpp`（6,150 → 2,126 行 + 3 个新 `.cpp` + `war3hook_internal_lobby.h`）：行多重集 PASS（仅移出 `namespace {` / `} // namespace`）、34/34 段连续逐字节匹配、34/34 段预处理守卫栈一致（含跨 6 段的 `#ifndef DISABLED_HOOK` 双文件完整包裹）、146/146 源函数定义一致、真实 COFF `dumpbin /symbols` 外部符号 `143 -> 145`（仅多出 `installLobbyInlineHook` 与 `uninstallLobbyInlineHook`）、字符串字面量 `1212/1212`、全部 UTF-8 无 BOM + CRLF。
  - J2 `war3hook_ui.cpp`（5,741 → 1,041 行 + 3 个新 `.cpp`）：行多重集 PASS、30/30 段连续逐字节匹配、30/30 段预处理守卫栈一致、136/136 源函数定义一致、真实 COFF `dumpbin /symbols` 外部符号 `154 -> 154`（0 增量）、字符串字面量 `1238/1238`、全部 UTF-8 无 BOM + CRLF。
- 干净基线 `c3b00a3` 按 `J1 -> J2` 执行 `git apply --check` 与 `git apply` 均 exit 0，应用后的 10 个文件与生成树逐字节 100% 一致。
- MSVC 32-bit Release（Ninja `-j2`，`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）全量编过整个 `War3Launcher`（含 `War3Hook` / `War3Load`），0 error、0 新增 `warning C`。
- MinGW 32-bit Release（Ninja `-j2`）单独编译全部 8 个改动 `.cpp.obj`，全部 0 error、0 warning 通过。
- 实机回归清单已写入 `DESIGN.md`，留待 Claude 合入后执行。

## Claude 复核与合入（2026-12-17）

- 复核：J1、J2 在 `c3b00a3` 上干净应用；自写脚本核对 34 + 30 段各出现一次且逐字节一致，丢失行只有 `namespace {` / `} // namespace`，字符串 0 丢失；8 个改动 `.cpp` 用真实 MSVC 参数编译无警告。
- 合入 War3Launcher，MSVC 全量 + MinGW 8 个文件编译通过。
- 实机：1.27、1.24.4、1.26 各启动一次，均 98 个钩子安装成功、0 失败、「全部成功」，退出时 98 个卸载成功；`Start-AiGame -Hero cm` 开局正常；RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7、ChatTranslate 8/8、ChatTranslateSend 10/10、RoomFlow 0 失败；无新崩溃转储。
- 编号：原 Batch 6j 改为 Batch 6f（见 `refactor-batch-numbering.md`）。
