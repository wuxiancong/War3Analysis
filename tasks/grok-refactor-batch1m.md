# Grok 任务：重构 Grok Batch 1m：Launcher `managers/NetworkManager_Commands.cpp` 按职责拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6n（War3Launcher `hooker/war3hook_overlay.cpp` 拆分，见 `gemini-refactor-batch6n.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块（你在主程序 `PROJECT_SOURCES`，Gemini 在 `War3Hook` 目标），补丁上下文 3 行，互不冲突。
- 前一批：Grok 1l（`GameManager.cpp` 拆 5 个文件）已合入 `9a17f2e`；选英雄、局内战绩、房间测试全过。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Grok 自己的序列（1a … 1l、**1m**）；Gemini 是 6x。提交标题会写「重构 Grok Batch 1m：…」。见 `refactor-batch-numbering.md`。
- 风格同 1i … 1l：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/NetworkManager_Commands.cpp`（1,578 行）是 Launcher 发给 War3Bot 的所有指令：注册、心跳 Ping、通用指令、房间 Ping、预进房、商店、匹配、换位、指定动作、启动 / 读图进度、选英雄、局内聊天、地图 CRC、启动 War3、翻译消息。它是 Grok 1f 从 `NetworkManager.cpp` 拆出来的，之后只改过 1 次。30 个函数、最长 147 行，按职责分文件就够了。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–46：`#include`（无条件编译）。
- 47：`// 由 NetworkManager.cpp 按段落标记拆出。函数体保持原样。`；48：`// ==================== 业务指令实现 ====================`；49 空行。
- 30 个 `NetworkManager::` 成员函数，每个都以 `}` + 空行结束。没有匿名命名空间、没有 `static`、没有自由函数。
- 唯一的条件编译 `#ifdef ENABLED_LAUNCHER_RANDOM_CHAT_ACTION`（1322–1326）在 `launcherRandomChatActionEnabled` 函数体里。
- **文件以 `}` + CRLF + 一个空行（CRLF）结尾**，最后一个函数是 `sendTranslatedMessage`。

## 基线

- War3Launcher `main@9a17f2e`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 9a17f2e` 到 `C:\War3Build\b1m`），**别从主工作区复制**。C: 只剩约 1.6 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### M1：`NetworkManager_Commands.cpp` 拆成 4 个文件

| 文件 | 放哪些（基线行） | 个数 |
|---|---|---:|
| `managers/NetworkManager_Commands.cpp`（保留） | includes 与 47–48 两行注释；`registerToServer`、`unregisterToServer`、`pingServer`、`pingServerByUdp`、`pingServerByTcp`、`recordCommandTiming`、`sendCommandMessage`（50–468）——注册、心跳、通用指令 | 7 |
| `managers/NetworkManager_Commands_Room.cpp` | `sendRoomPing`、`setExpectedHostRoomName`、`sendPreJoinRoom`（469–721）；`sendReplaceSlot`、`sendDesignatedAction`（865–973）；`sendCheckCRCMessage`、`sendStartWar3`（1426–1516）——房间 Ping、预进房、换位、指定动作、地图 CRC、启动 War3 | 7 |
| `managers/NetworkManager_Commands_Shop.cpp` | `requestShop`、`rechargeShop`、`buyShopItem`、`useShopItem`、`prepareAvatarUpload`、`enqueueMatch`、`cancelMatch`、`acceptMatch`（722–864）——商店、头像上传、匹配 | 8 |
| `managers/NetworkManager_Commands_Game.cpp` | `sendLaunchProgress`、`sendMapLoadProgress`、`sendHeroPickPreview`、`sendHeroPickExecuted`（974–1319）；`launcherRandomChatActionEnabled`、`resolveInGameChatRecipient`、`sendInGameChat`（1320–1425）；`sendTranslatedMessage`（1517–1578）——启动 / 读图进度、选英雄、局内聊天、翻译消息 | 8 |

（合计 30 个。）

规则：

1. 函数体一字不改；各文件内函数相对顺序与原文件一致；切口处的空行归前一段。原文件末尾的空行跟着 `sendTranslatedMessage` 进 `_Game.cpp`。
2. 不需要任何共享声明：所有函数都是 `NetworkManager` 成员（声明在 `NetworkManager.h`）。**不新建头文件**，`NetworkManager.h` 不改。
3. 新文件开头一行注释 `// 由 NetworkManager_Commands.cpp 按职责切分。函数体保持原样。`（同 1i … 1l），然后放该文件需要的 `#include`。拿不准就把原 1–46 全带上，在 `DESIGN.md` 写清楚每个文件带了哪些、为什么。47–48 两行注释留在保留文件，不复制。
4. 函数名、日志文件名、日志字符串（含 emoji、`├─ │ └─`）、`PERF_FUNCTION()` 位置一律不变。
5. `CMakeLists.txt`：3 个新 `.cpp` 登记在主程序 `PROJECT_SOURCES` 里 `managers/NetworkManager_Commands.cpp` 下面，按文件名排序；只改这一处。
6. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch1m.py`：输入干净的 War3Launcher 根目录，按**函数签名锚点**（`NetworkManager::sendRoomPing(`、`NetworkManager::requestShop(`、`NetworkManager::sendReplaceSlot(`、`NetworkManager::sendLaunchProgress(`、`NetworkManager::sendCheckCRCMessage(`、`NetworkManager::sendTranslatedMessage(`，不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出。

## 硬性约束

- **只动**：`managers/NetworkManager_Commands.cpp`、上面 3 个新 `.cpp`、`CMakeLists.txt`（只改主程序源文件列表）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/NetworkManager.h`、其他 `managers/NetworkManager*.cpp`、`managers/GameManager*`、`ClientManager*`、`RoomManager*`、`SettingsManager*`、`ReplayManager*`、`AiControlManager*`、`AiRemoteCommands.cpp`、`main.cpp`、`helpers/`、`functions/`、`shared/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点（长度检查、重复的打包代码等）只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文，不贴报文样本、签名值。`registerToServer` 附近如有签名 / 密钥相关代码，原样搬，文档里不要引用其中的值。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1m.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；只允许多出文件头注释、`#include` 和新文件开头的空行，不允许少任何行。
2. **定义完整**：30 个 `NetworkManager::` 定义各在新文件里出现一次、逐字节相同，输出「函数名 → 新文件 → 起止行」。
3. **头文件**：`NetworkManager.h` 字节不变；`git diff --stat` 只列允许的文件。
4. **字符串字面量多重集**：完全相同。
5. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher` 并链接；MinGW 32-bit Release 单编 4 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
6. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1m.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1m\`：

- `M1-launcher-netmgr-commands-split.diff`
- `tools/split_batch1m.py`、`tools/verify_batch1m.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动 Launcher：注册成功、TCP / UDP 心跳正常。
- `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1`（房间 Ping、预进房、换位、指定动作、CRC、启动 War3）。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局（启动 / 读图进度、选英雄预览与确选）；`Test-ChatTranslateSend.ps1`（局内聊天、翻译消息）。
- 退出 Launcher 一次，无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1m-launcher-netmgr-commands-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 各 `send*` 函数里重复的打包 / 日志样板抽成辅助函数：本批只搬不改，可在 `DESIGN.md` 写建议。
- `NetworkManager_Chat.cpp`（一个函数约 1,150 行）、`NetworkManager_Ipc.cpp`（一个函数约 1,570 行）：要先拆函数内部，以后再排。
- `SettingsManager.cpp`（最近一个月改过 11 次）、`NetworkManager.cpp`（26 次）：用户常改，先不排。
- `AiControlManager.cpp`、`AiRemoteCommands.cpp`：用户正在改 AI，不排。

## 完成说明

已完成。基线 War3Launcher `main@9a17f2e`。主仓库没有改，没有提交，没有推送。

交付：

- `M1-launcher-netmgr-commands-split.diff` 92686
- `tools/split_batch1m.py` 12167
- `tools/verify_batch1m.py` 13237
- `MOVE-CHECK.md` 3084
- `DESIGN.md` 2971
- `README.md` 5593

分析文档：`analyses/refactor-batch1m-launcher-netmgr-commands-split.md` 1184，`analyses/refactor-batch1m-launcher-netmgr-commands-split-mindmap.md` 1006。

校验摘要：基线 30 个 `NetworkManager::` 定义，拆分后数量不变，函数体差异 0，字符串字面量 248 条不变。`NetworkManager.h` 未改。MSVC 32-bit Release 编出 `War3Launcher.exe`，本批文件新增警告 0。四个动过的 `.cpp` 用 MinGW 编成 `.obj`，退出码 0。干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 都成功，重跑 `split_batch1m.py` 得到同一份 diff。实机清单在 `DESIGN.md`，留给审核人。

## Claude 复核（2026-12-18）

- 基线 `9a17f2e`，与 Gemini 6n 补丁叠加后 `git apply --cached --check` 与 `git apply` 都通过。`git apply` 报 3 处「new blank line at EOF」：3 个新文件末尾多一个空行，是任务里「切口处空行归前一段」造成的（原文件本身也以空行结尾），不影响编译和行为。
- 搬移核对：30 个函数各只出现一次，没有丢行；多出来的只有 3 个新文件的说明注释、空行和 `#include`。字符串 248 → 248，4 个文件都是无 BOM + CRLF。
- 放置与任务一致：保留 7 个（注册 / 心跳 / 通用指令），`_Room` 7 个，`_Shop` 8 个，`_Game` 8 个。没有新头文件，`NetworkManager.h` 未改。
- MSVC 用 compile_commands 里的真实参数单编原文件和 4 个新文件，0 警告；原文件定义的外部符号 78 个 = 4 个新 obj 的并集，没有 `NetworkManager` 成员在两个文件里定义。
- `split_batch1m.py` 在干净基线上重跑，diff 与交付的逐字节相同。
- 交付物与分析文档里没有密码、密钥。
- 待做：合入、MinGW 编译、注册 / 心跳、RoomFlow / RoomCommands / HoldSlot / ReadyColor、`Start-AiGame`、ChatTranslateSend、退出无 dump。
- 合入与实机（15:10–15:45）：两份补丁一起应用，MSVC 全量 0 警告，MinGW 4 个 `.obj` 0 警告。启动后注册成功（3 个 SessionID）。RoomFlow 6/6、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7（房间 Ping、预进房、换位、指定动作、CRC、启动 War3）；`Start-AiGame -Hero cm` 两次进局（启动 / 读图进度、选英雄）；ChatTranslateSend 10/10（局内聊天、翻译消息）。退出无 dump。
