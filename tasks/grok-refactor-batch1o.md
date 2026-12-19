# Grok 任务：重构 Grok Batch 1o：Launcher `managers/RoomManager_Receive.cpp` 按职责拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-19
- 用户原话：「继续给 Gemini  和  Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6p（War3Launcher `hooker/war3hook_lobby_list.cpp` 拆分，见 `gemini-refactor-batch6p.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块（你在主程序 `PROJECT_SOURCES`，Gemini 在 `War3Hook` 目标），补丁上下文 3 行，互不冲突。
- 前一批：Grok Batch 1n（`NetworkManager_Helpers.cpp` 拆 3 个文件）已合入 `1a15247`；房间测试全过，机器人标签日志与拆分前一致。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Grok 自己的序列（1a … 1n、**1o**）；Gemini 是 6x。提交标题会写「重构 Grok Batch 1o：…」。见 `refactor-batch-numbering.md`。
- 风格同 1i … 1n：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/RoomManager_Receive.cpp`（1,218 行）是 Grok 1g 从 `RoomManager.cpp` 拆出来的：房间 TCP 连接、W3GS 包分派、各个包的处理函数、发包、断线 / 切服，以及服务端推来的准备状态、延迟、主机指令和房间 ID 守卫。之后只改过 1 次。33 个函数、最长 94 行，按职责分 3 个文件。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–37：`#include`（无条件编译）。
- 38：`// 由 RoomManager.cpp 按方法切分。函数体保持原样。`
- 33 个 `RoomManager::` 成员函数，每个都以 `}` + 空行结束。没有匿名命名空间、没有 `static`、没有自由函数、没有条件编译。
- 文件以 `}` + CRLF + 一个空行（CRLF）结尾。

## 基线

- War3Launcher `main@1a15247`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 1a15247` 到 `C:\War3Build\b1o`），**别从主工作区复制**。C: 空间紧，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### O1：`RoomManager_Receive.cpp` 拆成 3 个文件

| 文件 | 放哪些（基线行） | 个数 |
|---|---|---:|
| `managers/RoomManager_Receive.cpp`（保留） | includes 与 38 行注释；`onConnected` … `processForwardedW3GSPacket`（39–222：连接、读包、W3GS 分派）；`sendW3GSPacket` … `onNetworkDisconnected`（645–885：发包、房间聊天、加入包、解析聊天包、断线、错误、切服、网络断开） | 12 |
| `managers/RoomManager_Receive_Handlers.cpp` | `handleSlotInfoJoin` … `handleMapCheck`（223–644：槽位信息、玩家信息、离开、载入、倒计时、动作、地图校验） | 9 |
| `managers/RoomManager_Receive_Events.cpp` | `onRoomReadyStatesReceived` … `onBotChanged`（886–末尾：准备状态、延迟、主机指令、房间 ID 退役 / 守卫 / 设置、取消主机回应、切换机器人） | 12 |

（合计 33 个。）

规则：

1. 函数体一字不改；各文件内函数相对顺序与原文件一致；切口处的空行归前一段。
2. 不需要任何共享声明：所有函数都是 `RoomManager` 成员（声明在 `RoomManager.h`）。**不新建头文件**，`RoomManager.h` 不改。`_Events` 文件名不要用 `_State`——`RoomManager_State.cpp` 已经存在。
3. 新文件开头一行注释 `// 由 RoomManager_Receive.cpp 按职责切分。函数体保持原样。`（同 1i … 1n），然后放该文件需要的 `#include`。拿不准就把原 1–37 全带上，在 `DESIGN.md` 写清楚每个文件带了哪些、为什么。38 行注释留在保留文件，不复制。
4. 函数名、日志文件名、日志字符串（含 emoji、`├─ │ └─`）、`tr()` 文本、`PERF_FUNCTION()` 位置、锁（`QMutexLocker` 等）一律不变。`tr()` 的上下文仍是 `RoomManager`。
5. `CMakeLists.txt`：2 个新 `.cpp` 登记在主程序 `PROJECT_SOURCES` 里 `managers/RoomManager_Receive.cpp` 正下面（`_Events` 在 `_Handlers` 前）；这一组原本没按字母排，**别动其他行的顺序**；只改这一处。
6. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch1o.py`：输入干净的 War3Launcher 根目录，按**函数签名锚点**（`RoomManager::handleSlotInfoJoin(`、`RoomManager::sendW3GSPacket(`、`RoomManager::onRoomReadyStatesReceived(`，不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出。

## 硬性约束

- **只动**：`managers/RoomManager_Receive.cpp`、上面 2 个新 `.cpp`、`CMakeLists.txt`（只改主程序源文件列表）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/RoomManager.h`、其他 `managers/RoomManager*.cpp`、`managers/NetworkManager*`、`GameManager*`、`ClientManager*`、`SettingsManager*`、`ReplayManager*`、`AiControlManager*`、`AiRemoteCommands.cpp`、`main.cpp`、`helpers/`、`functions/`、`shared/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1o.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；只允许多出文件头注释、`#include` 和新文件开头的空行，不允许少任何行。
2. **定义完整**：33 个 `RoomManager::` 定义各在新文件里出现一次、逐字节相同，输出「函数名 → 新文件 → 起止行」。
3. **头文件**：`RoomManager.h` 字节不变；`git diff --stat` 只列允许的文件。
4. **字符串字面量多重集**：完全相同。
5. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher` 并链接；MinGW 32-bit Release 单编 3 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
6. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1o.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1o\`：

- `O1-launcher-roommgr-receive-split.diff`
- `tools/split_batch1o.py`、`tools/verify_batch1o.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动 Launcher：注册成功、心跳正常。
- `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1`（进房、槽位、玩家信息、准备状态、主机指令、离房）。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局（倒计时、载入、动作）。
- 退出 Launcher 一次，无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1o-launcher-roommgr-receive-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `processW3GSPacket` / `processForwardedW3GSPacket` 两个分派 `switch` 合并：本批只搬不改，可在 `DESIGN.md` 写建议。
- `HookManager.cpp`、`SettingsManager_Paths.cpp`、`RoomManager_Players.cpp`：以后再排。
- `NetworkManager_Chat.cpp`、`NetworkManager_Ipc.cpp`、`NetworkManager_Responses_Message.cpp`、`ReplayManager_W3g.cpp`、`ClientManager_Rooms.cpp`：一个函数几百到上千行，要先拆函数内部，以后再排。
- `SettingsManager.cpp`、`NetworkManager.cpp`、`RoomManager.cpp`：用户常改，先不排。
- `AiControlManager.cpp`、`AiRemoteCommands.cpp`：用户正在改 AI，不排。

## Claude 复核（2026-12-19）

- 本文件没有写「完成说明」（任务要求写在末尾）；交付说明在 `patches/refactor-batch1o/README.md`。
- 基线：交付里写的 `cb8cddc` 在 2026-12-19 提交说明改写后变成 `1a15247`（树完全相同）；本批文件里的基线号已一并换成 `1a15247`。
- 在 `1a15247` 的干净副本上 `git apply --cached --check`、`git apply` 都通过；2 个新文件末尾各一个空行（无害）。`CMakeLists.txt` 只在主程序源文件列表 `managers/RoomManager_Receive.cpp` 正下面加了 2 行（`_Events` 在 `_Handlers` 前），其他行顺序没动。
- 落位：保留文件 12 个（连接、读包、两个分派、发包、房间聊天、加入包、解析聊天包、断线、错误、切服、网络断开）；`_Handlers` 9 个；`_Events` 12 个。与任务表一致。
- 搬移：33 个块逐字节各在一个文件，没有丢任何行；多出的只有新文件头注释、空行和两份完整 `#include`（各 37 行）；守卫 0 处不一致；字符串 217 → 217；3 个文件无 BOM、CRLF。
- 编译：MSVC `/GL-` 单编原文件与 3 个新文件 0 警告；外部定义符号 101 = 3 个新 obj 的并集，没有 `RoomManager` 成员被定义两次。MinGW 单编 3 个文件 0 警告。
- `split_batch1o.py` 在新的干净副本上重放，diff 与交付逐字节相同。扫描：只有房间密码的函数名 `setSendPassword`，没有任何值。
- 结论：可以合入，待实机。
- 合入与实机（2026-12-19 06:18–06:30）：两份补丁一起应用，MSVC 全量 0 警告，MinGW 3 个 `.obj` 0 警告。启动后注册正常。RoomFlow 6/6（进房、离房、房间 ID）、RoomCommands 25/25（主机指令）、HoldSlot 17/17（槽位、玩家信息）、ReadyColor 7/7（准备状态）；`Start-AiGame -Hero cm` 进局（倒计时、载入、动作）。退出无 dump，GameConfig 不变。
