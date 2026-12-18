# Grok 任务：重构 Grok Batch 1a：War3Bot `src/client.cpp` 按职责拆分（零行为变化，出补丁，不直接改源码）

- 派发人：Gemini（Gemini 4 Neon）
- 时间：2026-12-18
- 用户原话：「现在Grok很闲！你可以帮我分析War3Launcher和War3Bot然后给它安排一个任务吗？」「务必详细说明要求以及保持代码风格。」
- 前一批：Batch 6e 已合入（War3Launcher `AiRemoteCommands.cpp`、War3Bot `main_commands.cpp`），复核见 `gemini-refactor-batch6e.md`。
- 延续 Batch 6a / 6e 风格（C++ 巨型文件按职责拆实现文件）：**纯机械搬移、零可见行为变化、每步编译与脚本校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是 `War3Bot/src/client.cpp`

`War3Bot` 前期已将部分职责拆到 `src/client_bncs.cpp`（519 行）、`src/client_slots.cpp`（1,027 行）、`src/client_w3gs.cpp`（865 行）、`src/client_w3gs_join.cpp`（464 行），但主文件 `src/client.cpp` 目前仍高达 **6,444 行 / 206 个成员方法**，是整个双仓体积最大的 C++ 源文件。

其中包含 4 个边界清晰、内聚度高且已有完整实机回归脚本（`War3Bot\test\scripts\Test-*.ps1`）兜底的业务簇：

| 块 | 目标新文件 | 职责范围 | 原位置（基线近似行号） | 预计行数 |
|---|---|---|---|---|
| F1 | `src/client_match.cpp` | 玩家动作解析、对局日志落盘、实时战况 JSON / DotA 同步、对局结算 6 段流水线 | `src/client.cpp:6349-7590` | ≈1,250 |
| F2 | `src/client_auth.cpp` | BNCS 认证、SRP3 登录、旧版 Hash、建号、进频道与房间列表解析 | `src/client.cpp:1827-2495` | ≈670 |
| F3 | `src/client_chat.cpp` | 房内聊天命令、聊天消息转发/广播、欢迎/加载耗时公告、文本着色与命令提取工具 | `src/client.cpp:860-963`、`3300-3779`、`6179-6247` | ≈650 |
| F4 | `src/client_room.cpp` | 房间生命周期（建房/改房/开局/倒计时/取消/重置）、槽位初始化与序列化、玩家与槽位查询、匹配名单、白名单与开局条件检查 | `src/client.cpp:2497-3153`、`3809-4865` | ≈1,700 |

（行号是在基线上粗量的，开工前请先精确核对每段起止行与文件内 `static` 辅助函数 / 常量依赖。）

拆完后 `src/client.cpp` 将从 6,444 行瘦身至 **2,200~2,500 行左右**（仅保留构造/析构、网络连接与收发分发、地图下载、各类游戏/心跳/保护 Tick、UDP/平台包、端口与网卡工具、调试 dump 与状态工具）。

**不在本批**：
- `War3Launcher` 任何文件（`hooker/`、`tester/`、`managers/`、`components/` 均不碰）。
- `War3Bot` 的 `MatchStatsProvider::loadMatch`（2,751 行，需单独设计数据等价校验）、`components/StatsPage.qml`（4,241 行，QML 拆分另排）、`src/botmanager.cpp`（4,924 行，另排）。

## 基线

- War3Bot：`main@e9a1714`（已推送，工作区干净）。
- War3Launcher：`main@c3b00a3`（仅作只读参考，**不改**）。
- 请使用干净的 `git worktree` 或浅检出到临时目录 `C:\War3Build\b6f` 进行编辑与编译，**不要直接修改主工作区 `D:\Qt\workspace\War3Bot`**。

## 要做的

### F1：`src/client_match.cpp`（对局动作、日志、实时战况与结算）

从 `src/client.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量 / 局部结构体）：
- 动作解析与分类：`getActionPayloadLength`、`categorizeAction`、`getActionName`、`processPlayerActions`、`logParsedPlayerAction`
- 对局动作日志：`initPlayerMatchLogs`、`recordPlayerAction`、`saveAllPlayerMatchLogs`、`savePlayerMatchLog`、`cleanupOldMatchLogs`
- 实时战况与 DotA 同步：`isLiveMatchActive`、`currentMatchId`、`currentRoomName`、`matchStartTime`、`liveMatchPlayerPids`、`buildLiveMatchJsonObject`、`updateDotaLiveSyncData`
- 对局结算流水线：`settleMatchResult`、`collectMatchPlayerStats`、`calculateAndApplyMatchSettlement`、`broadcastMatchResultPacket`、`logMatchSettlementReport`、`reportMatchSettlementToApi`

### F2：`src/client_auth.cpp`（BNCS 认证、SRP3 与频道/大厅列表）

从 `src/client.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- 认证与登录：`sendAuthInfo`、`handleAuthInfo`、`handleAuthCheck`、`sendLoginRequest`、`onSRPStep1Finished`、`onSRPStep2Finished`、`handleSRPLoginResponse`、`createAccount`
- 哈希工具：`calculateBrokenSHA1`、`calculateOldLogonProof`
- 频道与列表：`enterChat`、`requestChannelList`、`joinChannel`、`joinRandomChannel`、`parseGameList`

### F3：`src/client_chat.cpp`（聊天命令、广播与颜色格式化）

从 `src/client.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- 聊天指令与转发：`handleChatCommand`、`sendChatMessage`、`sendPrivateMessageToSelf`、`sendAccessDeniedMessage`、`sendStartConditionFailedMessage`、`relayPlayerMessage`
- 广播与公告：`livingChatSenderPid`、`broadcastChatMessage`、`broadcastWelcomeMessage`、`broadcastLoadingTimes`、`sendJoinRoomMessage`、`sendLeaveRoomMessage`
- 文本着色与解析：`getColoredText`、`getColoredTextBySystem`、`getColoredTextByState`（两重载）、`coloredGreenText`、`coloredBlueText`、`coloredRedText`、`coloredReady`、`coloredUnready`、`stripColorCode`、`extractCommand`

### F4：`src/client_room.cpp`（房间控制、槽位、玩家查询与开局校验）

从 `src/client.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- 房间生命周期与开局：`stopAdv`、`updateRoomSettings`、`updateAdv`、`resetGame`、`cancelGame`、`createGame`、`startGame`、`startGameCountdown`、`abortGame`、`startLoadGame`、`executeStartSequence`、`isLaunching`、`setIsLaunching`、`setIsLocal`、`startProtectionTick`、`restartProtectionTick`、`stopProtectionTick`、`getProtectionRemaining`、`setBotDisplayName`、`setBotFlag`、`setSoloMode`、`setGameCreator`、`setGameState`、`changeGameCreateInfo`
- 槽位与名单：`broadcastSlotInfo`、`initSlots`、`initSlotsFromMap`、`serializeSlotData`、`swapSlots`、`setMatchRoster`、`clearMatchRoster`、`matchSlotIndexFor`、`initBotPlayerData`、`checkAllPlayersLoaded`、`checkStartCondition`、`generatePlayerWhitelist`
- 槽位与玩家只读查询：`getTotalSlots`、`getMaxPlayers`、`getGameSlots`、`getOccupiedSlots`、`getSlotIndexByPid`、`getHumanCount`、`findFreePid`、`getPidBySocket`、`getPidByClientId`、`getPidByUserName`、`getPidByClientIdAndUserName`、`getClientIdsInRoom`、`getUserNameBySocket`、`getPlayerNameByPid`、`getCodecBySocket`、`getClientIdByPid`、`getCodecByPid`、`getHostPid`、`isSlotOccupied`、`getSlotInfoString`、`getBotPid`、`getHostName`、`isSoloMode`、`isGameUnderway`、`isEveryoneReadyInGame`、`isStartSequenceLocked`、`isLocal`、`isHostJoined`、`isVisualHostSend`、`isMapCommand`、`isOwner`

**重要契约避坑（必须遵守）**：
- `War3Bot/test/scripts/Check-RoomCommandSync.ps1` 硬编码了读取 `D:\Qt\workspace\War3Bot\src\client.cpp` 来解析 `commandNeedInRoom` 的 `QSet<QString>`。
- 因此 **`Client::commandNeedInRoom` 和 `Client::commandNeedIsHost` 必须保留在 `src/client.cpp` 中，不要搬移**，确保 `Check-RoomCommandSync.ps1` 零改动直接通过。

### 跨文件共享 `static` 辅助函数 / 常量的处理原则

- 如果某个文件作用域 `static` 常量或辅助函数只被某一个新文件使用，随同搬入该新文件（仍保持 `static` 或匿名命名空间）。
- 如果被多个 `client_*.cpp` 共用：
  - 优先复用现有公共头（如 `include/timeouts.h`、`include/protocol.h` 等）；
  - 确实需要跨 `client_*.cpp` 共享的纯内部常量/小工具，放在 `src/` 内部私用头（如 `src/client_internal.h`）或在 `DESIGN.md` 说明方案，**严禁把内部实现细节塞进 `include/client.h` 污染公开头**。

## 必须遵守的代码风格与工程规范

1. **全中文注释**：所有新增注释、文件头分节注释、设计说明一律使用中文（变量名、函数名、协议/命令名、工具名保留原文），严格遵守 `War3Bot/.github/copilot-instructions.md` 与项目既有注释规范。
2. **UTF-8 编码与最小 diff**：
   - 新建 `.cpp` 统一 UTF-8（无 BOM），不要引入乱码。
   - 不要顺手格式化未搬移的代码，不要改写原有缩进风格（4 空格）、大括号位置、空白行风格，确保逐行搬移等价校验能做到 0 意外差异。
3. **`#include` 排序与最小化**（严格参考现有 `src/client_slots.cpp` 与 `src/client_w3gs_join.cpp`）：
   - 第一行固定 `#include "client.h"`；
   - 紧接本项目内部头文件（如 `"timeouts.h"`、`"botmanager.h"`、`"dbmanager.h"` 等）；
   - 空一行后再放 Qt 与标准库头文件（`<QDateTime>`、`<QtEndian>` 等）；
   - 每个新 `.cpp` 仅包含自己实际用到的头文件，禁止把 `client.cpp` 顶部的全部 `#include` 盲目整段复制过去。
4. **函数组织与高内聚**：
   - 同类功能函数连续集中放置，按逻辑模块用简洁的中文分隔注释分节，严禁把辅助函数或无关方法穿插到业务段中间。
   - 所有新增或调整的函数声明（如有）必须在对应头文件按访问权限归类放置，禁止在 `.cpp` 内部随手写跨文件 `extern` 隐式声明。
5. **头文件零污染**：
   - `include/client.h` 原则上**不需要改动**（所有被搬移的成员函数本来就已经在 `client.h` 声明）。若确因结构体前置声明等必须微调，须在 `DESIGN.md` 逐行说明理由。
   - 严禁把原本只在 `.cpp` 内部使用的全局变量/常量添加到 `include/client.h`。
6. **日志与字符串字面量 100% 不动**：
   - 完整保留原有 `LOG_INFO` / `LOG_WARNING` / `LOG_ERROR` / `LOG_CMD_*` 宏调用、emoji、树形前缀（`│   ├─`、`│   └─`）、空格与标点。
   - 不修改任何回复文案、错误码、SQL 语句、JSON 字段名或协议常量。
7. **预处理与跨平台兼容**：
   - 完整保留原有的 `#ifdef MOS_WINDOWS` / `#ifdef Q_OS_WIN` / `#ifdef ENABLED_AI_CONTROL` 等条件编译守卫，不破坏 Windows MSVC 32-bit 与 Linux CLI 构建。
   - 核实 `War3Bot/CMakeLists.txt` 的 `file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp" ...)` 能够自动拾取新文件（无需手改 `CMakeLists.txt`；如需要请说明）。
8. **不做「顺手修复」**：
   - 搬移过程中如发现疑似 bug、死代码、潜在线程安全隐患或重复逻辑，**一律原样保留**，记录到 `DESIGN.md` 的「疑似 bug / 后续建议」章节，不要夹带进本批重构补丁。

## 硬性约束（红线）

- **只动**：`War3Bot` 的 `src/client.cpp`、`src/client_match.cpp`（新建）、`src/client_auth.cpp`（新建）、`src/client_chat.cpp`（新建）、`src/client_room.cpp`（新建），以及（仅当确有必要时）`src/client_internal.h`（新建）或极小范围的 `include/client.h`。
- **严禁改动**：`War3Launcher/` 任何文件；`War3Bot/test/`、`War3Bot/components/`、`War3Bot/src/client_bncs.cpp`、`src/client_slots.cpp`、`src/client_w3gs.cpp`、`src/client_w3gs_join.cpp`、`src/main*.cpp`、`src/botmanager.cpp`。
- **不直接改主仓库、不 commit、不 push**，所有改动以补丁形式交付到 `War3Analysis/patches/refactor-batch1a/`。
- **不跑实机**：不启动 / 关闭 `bnetd`、`War3Bot`、`War3Launcher`、`war3`，不连 `6112` / `6116` / `6120` / `war3bot_ipc`，不复制任何 `.exe` / `.dll` 到 `C:\War3Run`。实机回归由审核人执行。
- **安全规范**：认证/SRP3/密钥/口令相关代码只原样搬移、不改动，补丁说明文档与分析文档中不得出现任何密钥或口令原文。
- **资源控制**：本机内存较小，编译使用 `-j2`，临时工作目录统一放 `C:\War3Build\b6f`，完成后清理干净。

## 每步校验（结果写进 `MOVE-CHECK.md`）

编写并运行 `tools/verify_batch1a.py` 自动校验，任何一项失败退出码必须非 0：

1. **函数集合 100% 守恒**：解析基线 `src/client.cpp` 的全部 `Client::*` 成员函数签名列表，与拆分后 `src/client.cpp` + `src/client_{match,auth,chat,room}.cpp` 的并集逐一核对——无遗漏、无重复、无签名变化。
2. **逐行搬移等价**：对每个被搬移的函数，原函数体与新函数体逐行比对（仅忽略文件位置移动与必要作用域前缀，如确实无改动则 0 差异）。输出意外差异行数（应为 0）并逐行列出。
3. **字符串字面量多重集 100% 一致**：统计基线 `src/client.cpp` 与拆分后 5 个文件合计的全部字符串字面量（含 `QStringLiteral` / `QLatin1String` / `tr` / 普通字面量），多重集必须完全一致。
4. **预处理块守卫一致**：每个 `#ifdef` / `#if` / `#else` / `#endif` 包住的函数集合，拆分前后完全一致。
5. **契约保底检查**：确认 `Client::commandNeedInRoom` 仍在 `src/client.cpp` 中，并在临时目录运行 `Check-RoomCommandSync.ps1 -BotClientCpp <临时client.cpp>` 验证输出 `COMMAND_NEED_IN_ROOM SYNC OK`。
6. **编译校验**：在 `C:\War3Build\b6f` 使用 MSVC 32-bit Release（`vcvarsall x86`，Qt 5.15.2，Ninja，`-j2`）分别在 `ENABLED_AI_CONTROL=OFF`（默认）与 `ENABLED_AI_CONTROL=ON` 下编译 `War3Bot`，均需 **0 error、0 新增 warning**。
7. **补丁可应用性校验**：在干净的 `War3Bot main@e9a1714` 基线上按顺序执行 `git apply --check` 与 `git apply`，将原样命令输出写入 `README.md`。

## 交付

目录：`D:\Qt\workspace\War3Analysis\patches\refactor-batch1a\`

- `F1-bot-client-match.diff`
- `F2-bot-client-auth.diff`
- `F3-bot-client-chat.diff`
- `F4-bot-client-room.diff`
  （4 个补丁按 `F1 -> F2 -> F3 -> F4` 顺序独立可 `git apply`；每应用一个都可独立通过编译）
- `tools/verify_batch1a.py`
- `MOVE-CHECK.md`（每个新文件的原行号范围、搬移函数清单与行数变化、函数守恒结果、逐行等价比对结果、字符串多重集结果、预处理块对照、`Check-RoomCommandSync.ps1` 输出）
- `DESIGN.md`（模块职责划分、共享内部常量/工具处理方案、`include/client.h` 是否零改动、未搬移项与理由、搬移中顺带发现的疑似 bug 清单、需要审核人实机验证的点）
- `README.md`（补丁应用顺序、`git apply --check` / `git apply` 原样输出、MSVC 双配置编译结果、临时目录清理确认）

**实机验证清单**（写入 `DESIGN.md`，合入后由审核人执行；任意一项不通过则整批不合入）：
- 静态检查：`Check-ProtocolSync.ps1`、`Check-RoomCommandSync.ps1`
- 房间与槽位：`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1`、`Test-ReplaceSlot.ps1`、`Test-RoomAccess.ps1`
- 客户端与对局：`Test-StateRefactor.ps1`、`Test-Batch3b.ps1`、`Test-ChatTranslate.ps1`、`Test-ChatTranslateSend.ps1`
- 匹配与安全：`Test-Matchmaking.ps1`、`Test-Party.ps1`、`Test-SessionSecurity.ps1`

分析总结另存：
- `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1a-bot-client-split.md`
- `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1a-bot-client-split-mindmap.md`
（文档头注明模型 / 目的 / 命名 / 时间。）

做完后在本文件末尾「完成说明」写明「已完成 + 基线 + 交付清单（含文件名与字节大小）+ 校验结果摘要」。

## 不在本批（后续再排）

- `War3Bot/src/matchstatsprovider.cpp`（3,231 行）：需先建对局 JSON 输出逐字段等价校验工具，另排。
- `War3Bot/src/botmanager.cpp`（4,924 行）、`src/netmanager.cpp`（3,800 行）：另排。
- `War3Bot/components/StatsPage.qml`（4,241 行）、`War3Launcher/components/RoomComponent.qml`（3,156 行）、`SettingsControlTab.qml`（3,126 行）：QML 拆分另排。
- `War3Bot` 缺失模块自动化测试（天梯分 `ladderscoreengine`、反作弊 `anticheatmonitor`、`dbadminprovider`）：测试专项另排。

## 完成说明

已完成。基线 `War3Bot main@e9a1714`。`include/client.h` 零改动，未提交、未推送，未启动 bnetd / War3Bot / War3Launcher / war3。

交付清单（字节大小）：

- `patches/refactor-batch1a/F1-bot-client-match.diff` — 116647
- `patches/refactor-batch1a/F2-bot-client-auth.diff` — 53748
- `patches/refactor-batch1a/F3-bot-client-chat.diff` — 50732
- `patches/refactor-batch1a/F4-bot-client-room.diff` — 147495
- `patches/refactor-batch1a/tools/verify_batch1a.py` — 15551
- `patches/refactor-batch1a/MOVE-CHECK.md` — 6387
- `patches/refactor-batch1a/DESIGN.md` — 5296
- `patches/refactor-batch1a/README.md` — 4910
- `analyses/refactor-batch1a-bot-client-split.md` — 2280
- `analyses/refactor-batch1a-bot-client-split-mindmap.md` — 1172

校验摘要：`verify_batch1a.py` PASS。函数集合 212/212（`client.cpp` 84，`client_match.cpp` 23，`client_auth.cpp` 15，`client_chat.cpp` 23，`client_room.cpp` 67），函数体差异 0 行，字符串字面量 1382/1382，预处理守卫不一致 0。`commandNeedInRoom` / `commandNeedIsHost` 只留在 `client.cpp`，`Check-RoomCommandSync.ps1` 输出 `COMMAND_NEED_IN_ROOM SYNC OK (23 commands)`。干净检出上 F1→F4 `git apply --check` 与 `git apply` 退出码均为 0（F1 提示 3 行基线原有行尾空白），应用结果与生成树逐字节一致。MSVC 32-bit Release、Ninja `-j2`：基线 OFF/ON，以及 F1、F1+F2、F1–F3、F1–F4（OFF）和最终树（ON）均为 0 error、0 条 `warning C`。实机脚本留给审核人，清单在 `DESIGN.md`。
