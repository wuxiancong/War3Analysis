# Grok 任务：重构 Grok Batch 1k：Launcher `managers/NetworkManager_Responses.cpp` 按职责拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6l（War3Launcher `hooker/war3hook_proto_w3gs.cpp` 拆分，见 `gemini-refactor-batch6l.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块（你在主程序 `PROJECT_SOURCES`，Gemini 在 `War3Hook` 目标），补丁上下文 3 行，互不冲突。
- 前一批：Grok 1j（`ClientManager.cpp` 拆 5 个文件）已合入 `1d562b3`；实机登录、房间、聊天测试全过。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Grok 自己的序列（1a … 1j、**1k**）；Gemini 是 6x。提交标题会写「重构 Grok Batch 1k：…」。见 `refactor-batch-numbering.md`。
- 风格同 1i / 1j：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/NetworkManager_Responses.cpp`（2,454 行）是 Launcher 处理 War3Bot 回包的地方（注册、心跳、房间 Ping、预进房、启动 War3、进度、机器人信息、消息、错误、命令）。它本身是 Batch 3 时从 `NetworkManager.cpp` 拆出来的，最近一个月只改过 2 次。只有 16 个函数，但 `handleMessageResponse`（约 850 行）和 `handleErrorResponse`（约 460 行）两个特别大，按函数分文件就能把它们各自隔开。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–46：`#include`（无条件编译）。
- 47–59：匿名命名空间，只有一个 `relayShopEvent(const std::function<void()> &)`，**只被 `handleMessageResponse` 用**（1093–1137 之间 9 处）。
- 16 个 `NetworkManager::` 成员函数，每个都以 `}` + 空行结束，函数之间没有注释块：

| 行 | 函数 |
|---|---|
| 60 | `handleRegisterResponse` |
| 151 | `handlePongResponse` |
| 199 | `handleRoomPingResponse` |
| 320 | `handleCheckMapCRCResponse` |
| 343 | `handlePreJoinRoomResponse` |
| 418 | `handleStartWar3Response` |
| 517 | `handleUpdateProgressResponse` |
| 642 | `handleDesignatedActionReceived` |
| 699 | `handleMapCommandActionReceived` |
| 741 | `handleReportBotInfoResponse` |
| 973 | `handleGamePingListResponse` |
| 1026 | `handleReadyListResponse` |
| 1079 | `handleMessageResponse`（到 1929） |
| 1930 | `handleCustomUIMessageResponse` |
| 1975 | `handleErrorResponse`（到 2437） |
| 2438 | `handleCommandResponse`（到 2454 文件末尾，CRLF 结尾） |

（提醒：数函数时正则别漏掉名字里带数字的 `handleStartWar3Response`。）

## 基线

- War3Launcher `main@1d562b3`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 1d562b3` 到 `C:\War3Build\b1k`），**别从主工作区复制**。C: 只剩约 1.6 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### K1：`NetworkManager_Responses.cpp` 拆成 4 个文件

| 文件 | 放哪些 |
|---|---|
| `managers/NetworkManager_Responses.cpp`（保留） | includes；`handleRegisterResponse`、`handlePongResponse`、`handleRoomPingResponse`（60–319）；`handleUpdateProgressResponse`（517–641）；`handleReportBotInfoResponse`（741–972）——注册、心跳、Ping、更新进度、机器人信息 |
| `managers/NetworkManager_Responses_Room.cpp` | `handleCheckMapCRCResponse`、`handlePreJoinRoomResponse`、`handleStartWar3Response`（320–516）；`handleDesignatedActionReceived`、`handleMapCommandActionReceived`（642–740）；`handleGamePingListResponse`、`handleReadyListResponse`（973–1078）——进房、启动 War3、房间内动作、Ping 列表、准备列表 |
| `managers/NetworkManager_Responses_Message.cpp` | 匿名命名空间 `relayShopEvent`（47–59，**整块、保持匿名**）；`handleMessageResponse`、`handleCustomUIMessageResponse`（1079–1974） |
| `managers/NetworkManager_Responses_Error.cpp` | `handleErrorResponse`、`handleCommandResponse`（1975–2454） |

规则：

1. 函数体一字不改；各文件内函数相对顺序与原文件一致。
2. 不需要任何共享声明：所有函数都是 `NetworkManager` 成员（声明在 `NetworkManager.h`），`relayShopEvent` 只有一个文件用。**不新建头文件**，`NetworkManager.h` 不改。
3. 新文件开头一行注释 `// 由 NetworkManager_Responses.cpp 按职责切分。函数体保持原样。`（同 1i / 1j），然后放该文件需要的 `#include`。拿不准就把原 1–46 全带上，在 `DESIGN.md` 写清楚每个文件带了哪些、为什么；**不要**带进与本文件无关的注释掉的代码。
4. 函数名、日志文件名、日志字符串（含 emoji、`├─ │ └─`）、`tr()` 文本、`PERF_FUNCTION()` 位置一律不变。`tr()` 的上下文仍是 `NetworkManager`。
5. `CMakeLists.txt`：3 个新 `.cpp` 登记在主程序 `PROJECT_SOURCES` 里 `managers/NetworkManager_Responses.cpp` 下面，按文件名排序；只改这一处。
6. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch1k.py`：输入干净的 War3Launcher 根目录，按**函数签名锚点**（`void NetworkManager::handleXxx(` 与 `namespace {`，不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出。

## 硬性约束

- **只动**：`managers/NetworkManager_Responses.cpp`、上面 3 个新 `.cpp`、`CMakeLists.txt`（只改主程序源文件列表）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/NetworkManager.h`、其他 `managers/NetworkManager*.cpp`、`managers/ClientManager*`、`RoomManager*`、`SettingsManager*`、`ReplayManager*`、`AiControlManager*`、`AiRemoteCommands.cpp`、`main.cpp`、`helpers/`、`functions/`、`shared/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点（长度检查、越界读、重复日志等）只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文，不贴报文样本、签名值。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1k.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；只允许多出文件头注释和 `#include`，不允许少任何行。
2. **定义完整**：16 个 `NetworkManager::` 定义与匿名命名空间块各在新文件里出现一次、逐字节相同，输出「函数名 → 新文件 → 起止行」。
3. **头文件**：`NetworkManager.h` 字节不变；`git diff --stat` 只列允许的文件。
4. **字符串字面量多重集**：完全相同。
5. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher` 并链接；MinGW 32-bit Release 单编 4 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
6. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1k.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1k\`：

- `K1-launcher-netmgr-responses-split.diff`
- `tools/split_batch1k.py`、`tools/verify_batch1k.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动 Launcher：向 War3Bot 注册成功、心跳正常（`server_register.log`）、机器人列表刷新（`handleReportBotInfoResponse`）。
- `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1` 全过（预进房、启动 War3、准备列表、房间内命令、错误回包）。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局（`handleStartWar3Response`、进度）。
- 退出 Launcher 一次，无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1k-launcher-netmgr-responses-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `handleMessageResponse`（约 850 行）、`handleErrorResponse`（约 460 行）内部拆小函数：本批只搬不拆，可在 `DESIGN.md` 写按消息类型 / 错误码拆分的建议。
- `NetworkManager_Ipc.cpp`（2,540 行）、`GameManager.cpp`（1,829 行）：下批候选。
- `AiControlManager.cpp`：用户正在改，不排。

## 完成说明

已完成。基线 War3Launcher `main@1d562b3`。本批没有改主仓库、没有提交、没有推送。工作区里原有的未提交改动没有带进补丁。

交付目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1k\`：

- `K1-launcher-netmgr-responses-split.diff` 155216
- `tools/split_batch1k.py` 12403
- `tools/verify_batch1k.py` 14668
- `MOVE-CHECK.md` 3178
- `DESIGN.md` 3058
- `README.md` 3864

分析文档：`analyses/refactor-batch1k-launcher-netmgr-responses-split.md` 1376，`analyses/refactor-batch1k-launcher-netmgr-responses-split-mindmap.md` 1026。

校验摘要：基线 16 个 `NetworkManager::` 定义和 1 个匿名命名空间，拆分后数量不变，函数体差异 0，字符串字面量 404 条不变。`relayShopEvent` 仍是匿名，只留在 Message 文件。`NetworkManager.h` 未改。MSVC 32-bit Release 编出 `War3Launcher.exe`，本批文件新增警告 0。四个动过的 `.cpp` 用 MinGW 编成 `.obj`，退出码 0。干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 都成功，重跑 `split_batch1k.py` 得到同一份 diff。实机清单在 `DESIGN.md`，留给审核人。

## Claude 复核（2026-12-18）

- 基线 `1d562b3`，与 Gemini 6l 补丁叠加后 `git apply --cached --check` 与 `git apply` 都通过。
- 搬移核对：17 个顶层块（16 个函数加匿名命名空间）各只出现一次，没有丢行；多出来的只有 3 个新文件的说明注释、空行和 `#include`。字符串 404 → 404，4 个文件都是无 BOM + CRLF。
- 放置与任务一致：保留注册 / 心跳 / Ping / 更新进度 / 机器人信息 5 个；`_Room` 7 个；`_Message` 是匿名命名空间（`relayShopEvent`）加 `handleMessageResponse`、`handleCustomUIMessageResponse`；`_Error` 是 `handleErrorResponse`、`handleCommandResponse`。没有新头文件，`NetworkManager.h` 未改。
- MSVC 用compile_commands 里的真实参数单编 4 个文件，0 警告。
- `split_batch1k.py` 在干净基线上重跑，diff 与交付的逐字节相同。脚本要求检出里有 `managers/NetworkManager.h`。
- 交付物与分析文档里没有密码、密钥。
- 待做：合入、MinGW 编译、实机注册 / 心跳 / 机器人列表，RoomFlow、RoomCommands、HoldSlot、ReadyColor、Start-AiGame，退出无 dump。
- 合入与实机（11:26–11:42）：两份补丁一起应用。MSVC 全量 0 警告，MinGW 4 个 `.obj` 0 警告。启动后注册成功（3 个 SessionID）、TCP/UDP 心跳正常、机器人信息回包已写 `bot_report_info.log`（这些回包由保留文件处理）。RoomFlow 6/6、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7（这些走 Room / Message 文件里的回包）。ChatTranslateSend 两次都只差翻译那一项（9/10、8/10）：Google 一次返回 HTTP 500、一次超时，都正确回退百度；翻译不在本批文件里。退出顺序 MON → DATA → NET → IPC，没有 dump。`Start-AiGame` 没跑，原因同 6l。
