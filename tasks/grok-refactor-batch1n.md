# Grok 任务：重构 Grok Batch 1n：Launcher `managers/NetworkManager_Helpers.cpp` 按职责拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Grok 和 Gemini 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6o（War3Launcher `hooker/war3hook_ui_bnet.cpp` 拆分，见 `gemini-refactor-batch6o.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块（你在主程序 `PROJECT_SOURCES`，Gemini 在 `War3Hook` 目标），补丁上下文 3 行，互不冲突。
- 前一批：Grok 1m（`NetworkManager_Commands.cpp` 拆 4 个文件）已合入 `26889a3`；房间、选英雄、聊天翻译测试全过。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Grok 自己的序列（1a … 1m、**1n**）；Gemini 是 6x。提交标题会写「重构 Grok Batch 1n：…」。见 `refactor-batch-numbering.md`。
- 风格同 1i … 1m：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/NetworkManager_Helpers.cpp`（1,265 行）是 Grok 1f 从 `NetworkManager.cpp` 拆出来的「辅助函数」大杂烩：CRC、本机地址、房间游戏状态、各种枚举转字符串、机器人状态文本、套接字事件槽、测试注入。之后只改过 1 次。38 个函数、最长 86 行，按职责分 3 个文件。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–46：`#include`（无条件编译）。
- 47：`// 由 NetworkManager.cpp 按段落标记拆出。函数体保持原样。`；48：`// ==================== 辅助函数 ====================`；49 空行。
- 38 个 `NetworkManager::` 成员函数，每个都以 `}` + 空行结束。没有匿名命名空间、没有 `static`、没有自由函数。
- **注意** `getRegistrationStateString` 的返回类型 `QString` 单独在 354 行，定义名在 355 行；切分和正则都要把 354 行算进这个函数。
- 唯一的条件编译：`#ifdef ENABLE_TEST_HOOKS`（1230）… `#endif`（1265，文件最后一行，以 CRLF 结尾），里面是 `injectTestGameState`。
- 895–896 是两个连续空行（原样保留）。

## 基线

- War3Launcher `main@26889a3`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 26889a3` 到 `C:\War3Build\b1n`），**别从主工作区复制**。C: 只剩约 1.6 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### N1：`NetworkManager_Helpers.cpp` 拆成 3 个文件

| 文件 | 放哪些（基线行） | 个数 |
|---|---|---:|
| `managers/NetworkManager_Helpers.cpp`（保留） | includes 与 47–48 两行注释；`calculateCRC16` … `getLastCustomUIMessageTime`（50–353：CRC、用户名与客户端 ID、服务器地址、本机地址、私网判断、`commandNeedInRoom`、房间游戏状态读写清）；`onSocketError` … `injectTestGameState`（1114–1265：套接字事件槽、`dumpGlobalConstStringMap`、`ENABLE_TEST_HOOKS` 整块） | 18 |
| `managers/NetworkManager_Helpers_Strings.cpp` | `getRegistrationStateString` … `botStateToString`（354–530）；`gameModeToString` … `getErrorMessage`（897–1113）——注册状态、消息类型判断、指令标志、游戏 / 机器人状态、游戏模式、错误码转字符串 | 10 |
| `managers/NetworkManager_Helpers_BotStatus.cpp` | `isLocalOrDebugBotMode` … `replyBotStatusQuery`（531–896）——服务器标签、机器人信息行、状态文本、推到游戏界面、回复查询 | 10 |

（合计 38 个。）

规则：

1. 函数体一字不改；各文件内函数相对顺序与原文件一致；切口处的空行归前一段（895–896 两个空行跟着 `replyBotStatusQuery` 进 `_BotStatus.cpp`）。
2. 不需要任何共享声明：所有函数都是 `NetworkManager` 成员（声明在 `NetworkManager.h`）。**不新建头文件**，`NetworkManager.h` 不改。
3. 新文件开头一行注释 `// 由 NetworkManager_Helpers.cpp 按职责切分。函数体保持原样。`（同 1i … 1m），然后放该文件需要的 `#include`。拿不准就把原 1–46 全带上，在 `DESIGN.md` 写清楚每个文件带了哪些、为什么。47–48 两行注释留在保留文件，不复制。
4. 函数名、日志文件名、日志字符串（含 emoji、`├─ │ └─`）、`tr()` 文本、`PERF_FUNCTION()` 位置一律不变。`tr()` 的上下文仍是 `NetworkManager`。
5. `CMakeLists.txt`：2 个新 `.cpp` 登记在主程序 `PROJECT_SOURCES` 里 `managers/NetworkManager_Helpers.cpp` 下面，按文件名排序；只改这一处。
6. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch1n.py`：输入干净的 War3Launcher 根目录，按**函数签名锚点**（`NetworkManager::getRegistrationStateString(`、`NetworkManager::isLocalOrDebugBotMode(`、`NetworkManager::gameModeToString(`、`NetworkManager::onSocketError(`，不按行号；`getRegistrationStateString` 的切口要落在上一行 `QString` 之前）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出。

## 硬性约束

- **只动**：`managers/NetworkManager_Helpers.cpp`、上面 2 个新 `.cpp`、`CMakeLists.txt`（只改主程序源文件列表）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/NetworkManager.h`、其他 `managers/NetworkManager*.cpp`、`managers/GameManager*`、`ClientManager*`、`RoomManager*`、`SettingsManager*`、`ReplayManager*`、`AiControlManager*`、`AiRemoteCommands.cpp`、`main.cpp`、`helpers/`、`functions/`、`shared/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文；`getCurrentServerAddress` / 服务器标签里出现的 IP 原样搬，文档里不要列出。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1n.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；只允许多出文件头注释、`#include` 和新文件开头的空行，不允许少任何行。
2. **定义完整**：38 个 `NetworkManager::` 定义各在新文件里出现一次、逐字节相同（`getRegistrationStateString` 含 354 行），输出「函数名 → 新文件 → 起止行」。
3. **头文件**：`NetworkManager.h` 字节不变；`git diff --stat` 只列允许的文件。
4. **字符串字面量多重集**：完全相同。
5. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher` 并链接；MinGW 32-bit Release 单编 3 个文件；另在不定义 `ENABLE_TEST_HOOKS` 下单编保留文件。0 error、0 新增警告，原样输出写进 `README.md`。
6. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1n.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1n\`：

- `N1-launcher-netmgr-helpers-split.diff`
- `tools/split_batch1n.py`、`tools/verify_batch1n.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动 Launcher：注册成功、心跳正常，机器人信息日志（`bot_report_info.log`）里的服务器标签与拆分前一致。
- `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`（房间游戏状态、`commandNeedInRoom`、错误码文字）。
- 局内机器人状态查询：`Scripts\Start-AiGame.ps1 -Hero cm` 进局后用 RemoteControl 触发一次机器人状态回复（`replyBotStatusQuery` / `pushBotStatusToGameUi`），文字与拆分前一致。
- 退出 Launcher 一次，无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1n-launcher-netmgr-helpers-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 各 `*ToString` 用表驱动替换 `switch`：本批只搬不改，可在 `DESIGN.md` 写建议。
- `NetworkManager_Chat.cpp`、`NetworkManager_Ipc.cpp`：一个函数就上千行，要先拆函数内部，以后再排。
- `SettingsManager.cpp`、`NetworkManager.cpp`、`RoomManager.cpp`：用户常改，先不排。
- `AiControlManager.cpp`、`AiRemoteCommands.cpp`：用户正在改 AI，不排。

## 完成说明

已完成。基线 War3Launcher `main@26889a3`。主仓库没有改，没有提交，没有推送。

交付：

- `N1-launcher-netmgr-helpers-split.diff` 59782
- `tools/split_batch1n.py` 12105
- `tools/verify_batch1n.py` 13613
- `MOVE-CHECK.md` 3298
- `DESIGN.md` 2785
- `README.md` 5923

分析文档：`analyses/refactor-batch1n-launcher-netmgr-helpers-split.md` 1371，`analyses/refactor-batch1n-launcher-netmgr-helpers-split-mindmap.md` 970。

校验摘要：基线 38 个 `NetworkManager::` 定义，拆分后数量不变，函数体差异 0，字符串字面量 278 条不变。`getRegistrationStateString` 含上一行返回类型。`NetworkManager.h` 未改。MSVC 32-bit Release 编出 `War3Launcher.exe`，本批文件新增警告 0。三个动过的 `.cpp` 用 MinGW 编成 `.obj`，退出码 0。保留文件在不定义 `ENABLE_TEST_HOOKS` 下单编退出码 0。干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 都成功，重跑 `split_batch1n.py` 得到同一份 diff。实机清单在 `DESIGN.md`，留给审核人。

## Claude 复核（2026-12-18）

- 在 `26889a3` 的干净副本上 `git apply --cached --check`、`git apply` 都通过；2 个新文件末尾各有一个空行（无害）。`CMakeLists.txt` 只在主程序源文件列表 `managers/NetworkManager_Helpers.cpp` 下面加了 2 行，排序正确。
- 落位：保留文件 18 个（CRC、地址、游戏状态、套接字槽、`dumpGlobalConstStringMap`、`ENABLE_TEST_HOOKS` 整块）；`_Strings` 10 个；`_BotStatus` 10 个。与任务表一致；`getRegistrationStateString` 的 `QString` 返回类型行跟着进了 `_Strings`。
- 搬移：38 个块逐字节各在一个文件，没有丢任何行；多出的只有新文件头注释、空行和两份完整 `#include`（各 46 行）；守卫 0 处不一致；字符串 278 → 278；3 个文件无 BOM、CRLF。
- 编译：MSVC `/GL-` 单编原文件与 3 个新文件 0 警告；外部定义符号 107 = 3 个新 obj 的并集，不缺不多；没有 `NetworkManager` 成员被定义两次。MinGW 单编 3 个文件 0 警告。
- `split_batch1n.py` 在新的干净副本上重放，diff 与交付逐字节相同。扫描：只有错误码枚举名 `ERR_WRONG_PASSWORD`，没有密码、密钥或 IP。
- 结论：可以合入，待实机。
- 合入与实机（2026-12-19 00:19–00:32）：两份补丁一起应用，MSVC 全量 0 警告，MinGW 3 个 `.obj` 0 警告。先在旧版（`26889a3`）上进一局 AI 局记下 `bot_report_info.log`，再换新版同样进局：新版写出的每一行都在旧版里出现过，服务器标签都是 `[Test]`，本地连接地址那一行也一样。注册成功；RoomFlow 6/6、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7；`Start-AiGame -Hero cm` 进局。退出无 dump，GameConfig 不变。
- 没测到：`/bot`、`/bots` 的回复文字（`replyBotStatusQuery`）。钩子只拦截大厅聊天里手打的 `/bot`，RemoteControl `say` 是局内注入，不经过那里，两版都没触发。这两个函数只是原样搬移，符号表也对上了。
