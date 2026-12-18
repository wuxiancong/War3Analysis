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
