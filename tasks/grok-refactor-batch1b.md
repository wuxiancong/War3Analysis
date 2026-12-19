# Grok 任务：重构 Grok Batch 1b：War3Bot `src/botmanager.cpp` 按职责拆分（零行为变化，出补丁，不直接改源码）

- 派发人：Gemini（Gemini 4 Neon）
- 时间：2026-12-18
- 用户原话：「提交推送 War3Bot 的 Grok Batch 1a 改动，同时继续给Grok安排下一个任务。」
- 前一批：Grok Batch 1a 已合入并推送（`War3Bot main@d672594`），`src/client.cpp` 拆分质量优秀、全部门禁 0 差异通过。
- 延续 Grok Batch 1a 风格（C++ 巨型文件按职责拆实现文件）：**纯机械搬移、零可见行为变化、每步编译与脚本校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是 `War3Bot/src/botmanager.cpp`

Grok Batch 1a 合入后，`src/botmanager.cpp` 已成为整个 `War3Bot` 体积最大的 C++ 源文件（**5,600+ 行 / 122 个成员方法**），同时承担了 Bot 池调度、会话绑定与幽灵治理、客户端命令分发、Bot 事件回调、账号生成与批量注册 5 大块职责，且全部由现有并发/房间/匹配回归脚本（`Test-Batch1Refactor`、`Test-Batch2Concurrency`、`Test-StateRefactor`、`Test-RoomFlow`、`Test-RoomCommands`、`Test-Matchmaking`、`Test-BotPages` 等）高密度覆盖。

| 块 | 目标新文件 | 职责范围 | 原位置（基线近似行号） | 预计行数 |
|---|---|---|---|---|
| G1 | `src/botmanager_sessions.cpp` | 会话绑定/解绑、房间重命名、幽灵 Bot/房间判定与清理、Bot 与启动快照查询 | `1339-2296` | ≈960 |
| G2 | `src/botmanager_commands.cpp` | 客户端入口命令、建房前置校验回调、命令总分发、定时巡检、房间 Ping 与客户端过期 | `2297-3035`、`4491-5244`、`5658-末尾` | ≈1,500 |
| G3 | `src/botmanager_events.cpp` | Bot 认证/建房/断线/状态/玩家/槽位/加载/结算相关事件槽 | `3036-3183`、`3610-4490` | ≈1,030 |
| G4 | `src/botmanager_accounts.cpp` | Bot 池销毁清理、状态切换与隔离、掉线超时、挂起建房队列、容量保障、账号生成与批量注册 | `3184-3609`、`5245-5657` | ≈840 |

（行号为基线粗量，开工前请先精确核对每段起止行与文件内 `static` 辅助函数 / 常量依赖。）

拆完后 `src/botmanager.cpp` 将瘦身至 **1,300~1,400 行左右**（仅保留构造/析构、初始化与加载、Bot 镜像与状态快照、`setupBotConnections`、核心建房/解散调度与全局清理）。

**不在本批**：
- `War3Launcher` 任何文件（`hooker/`、`tester/`、`managers/`、`components/` 均不碰）。
- `War3Bot` 的 `src/client*.cpp`、`src/netmanager.cpp`、`src/matchstatsprovider.cpp`、`components/StatsPage.qml`。

## 基线

- War3Bot：`main@d672594`（已推送，工作区干净）。
- War3Launcher：`main@58e723c`（仅作只读参考，**不改**）。
- 请使用干净的 `git worktree` 或浅检出到临时目录 `C:\War3Build\b6g` 进行编辑与编译，**不要直接修改主工作区 `D:\Qt\workspace\War3Bot`**。

## 要做的

### G1：`src/botmanager_sessions.cpp`（会话绑定、幽灵治理与查找）

从 `src/botmanager.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- 会话绑定：`makeSessionKey`、`bindOwner`、`bindMember`、`unbindPlayer`、`unbindRoom`、`renameRoom`、`clearAllSessions`、`syncPlayerStateForRoom`
- 占用与幽灵治理：`setControlPort`、`isRoomNameReserved`、`isRoomExist`、`isGhostBot`、`classifyGhostRoom`、`isGhostRoom`、`cleanupGhostBots`、`cleanupGhostRooms`、`cleanupUserGhostSession`
- Bot 与快照查询：`findBotByRoomName`、`findBotByHostName`、`getBotByBotUserName`、`findBotByMemberClientId`、`findBotByMemberUserName`、`findBotByOwnerClientId`、`findBotByOwnerUserName`、`getClientIdFromSnapshot`、`clearLaunchSnapshot`

### G2：`src/botmanager_commands.cpp`（客户端命令处理、巡检与 Ping）

从 `src/botmanager.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- 客户端入口：`handleStartWar3`、`handleReplaceSlot`、`handleDesignatedAction`、`handleHostCommand`、`proceedWithHostCreation`
- 保护与前置检查回调：`onBotProtectionTick`、`onBotLaunchSnapshotCaptured`、`onBotPlayerInRoomCheckCompleted`、`onBotCooldownCheckCompleted`
- 命令分发、巡检与工具：`onBotCommandReceived`、`onBotPeriodicCheck`、`onBotRoomPingReceived`、`onBotClientExpired`、`commandFlagToString`

### G3：`src/botmanager_events.cpp`（Bot 生命周期与对局事件槽）

从 `src/botmanager.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- 建连、列表与认证：`onBotClientSetupCompleted`、`onBotGameListResponse`、`onBotAuthenticated`、`onBotAuthenticationFailed`、`onBotAddressAndPortChanged`、`onBotEnteredChat`、`onBotMapLoadSuccess`、`onBotGameCreateSuccess`、`onBotDisconnected`、`onBotGameCancelled`、`onBotGameStarting`、`onBotGameStarted`、`onBotAccountCreated`
- 房内与局内事件：`onBotVisualHostLeft`、`onBotSocketError`、`onBotPlayerCountChanged`、`onBotPlayerJoined`、`onBotPlayerLeft`、`onBotHostJoinedGame`、`onBotRoomHostChanged`、`onBotGameCreateFail`、`onBotGamePingsUpdated`、`onBotGameStateChanged`、`onBotReadyStateChanged`、`onBotRejoinRejected`、`onBotPlayerTransitioned`、`onBotProtectionTimeout`、`onBotGameLoadedSelf`、`onBotStartLagFinished`、`onBotDesignatedActionReceived`

### G4：`src/botmanager_accounts.cpp`（池隔离/容量队列与账号自动注册）

从 `src/botmanager.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- 池状态与挂起队列：`pruneDestroyedBotFromPools`、`onBotDestroyed`、`onBotStateChanged`、`dispatchPendingGameRequests`、`isPermanentAuthFailure`、`quarantineBot`、`clearBotQuarantine`、`checkDroppedBotTimeouts`、`noteBotDropped`、`logPoolStatus`、`reconnectingDroppedBotCount`、`ensureIdleBotCapacity`、`rejectPendingGameRequests`、`cancelPendingGameRequest`
- 账号生成与批量注册：`randomCase`、`generateRandomPassword`、`toLeetSpeak`、`generateUniqueUsername`、`processNextRegistration`、`createBotAccountFilesIfNotExist`

### 跨文件共享 `static` 辅助函数 / 常量的处理原则

- 仅被单个新文件引用的文件作用域常量、匿名命名空间辅助函数或宏，随同搬入该新文件。
- 若存在多个 `botmanager_*.cpp` 共用的纯内部辅助函数 / 常量：
  - 优先复用现有公共头（如 `include/timeouts.h`、`include/botconfig.h`、`include/protocol.h`）；
  - 若确需跨 `botmanager_*.cpp` 共享内部实现细节，可建 `src/botmanager_internal.h`（仅限 `src/` 内部使用），並在 `DESIGN.md` 说明理由；**严禁污染 `include/botmanager.h`**。

## 必须遵守的代码风格与工程规范

1. **全中文注释**：所有新增注释、文件头职责说明、分节注释与设计文档一律使用中文（变量名、函数名、协议/命令名、工具名保留原文），遵守 `War3Bot/.github/copilot-instructions.md`。
2. **UTF-8 无 BOM 与最小 diff**：
   - 新建 `.cpp` 统一 UTF-8（无 BOM），严禁引入乱码。
   - 保持原有 4 空格缩进、大括号位置与行尾空白习惯（不顺手改写函数体内原有空白，确保逐行搬移等价 0 意外差异）。
3. **`#include` 排序与最小化**（沿用 Grok Batch 1a 与 `src/client_*.cpp` 规范）：
   - 第一行固定 `#include "botmanager.h"`；
   - 其次本项目内部头文件；
   - 空一行后放 Qt 头文件；
   - 如用到标准库头文件，再空一行放标准库头文件；
   - 每个新 `.cpp` 仅包含自己实际用到的头文件，禁止整段复制 `botmanager.cpp` 顶部 include。`botmanager.cpp` 原有 include 可保持不动，避免顺手删减引入跨平台隐式缺失。
4. **头文件零污染**：
   - `include/botmanager.h` 原则上**零改动**。若确有不得不改之处，须在 `DESIGN.md` 逐行说明原因。
   - 严禁在 `.cpp` 内部手写跨文件 `extern` 隐式声明。
5. **日志与字符串字面量 100% 不动**：
   - 完整保留原有 `LOG_INFO` / `LOG_WARNING` / `LOG_ERROR` / `LOG_CMD_*` 宏、emoji、树形前缀（`│   ├─`、`│   └─`）、错误码、追踪标签格式与提示文案（`Test-Batch2Concurrency.ps1`、`Test-StateRefactor.ps1`、`Test-BotPages.ps1` 等大量依赖日志关键字断言）。
6. **预处理与跨平台兼容**：
   - 完整保留原有 `#ifdef MOS_WINDOWS` / `#ifdef Q_OS_WIN` / `#ifdef ENABLED_AI_CONTROL` 等条件编译守卫。
   - `War3Bot/CMakeLists.txt` 使用 `file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp" ...)`，无需手改 `CMakeLists.txt`。
7. **不做「顺手修复」**：
   - 搬移过程中若发现疑似 bug、锁顺序隐患、冗余逻辑或拼写问题，**一律原样保留**，记录到 `DESIGN.md` 的「疑似 bug（原样保留，未改）」章节。

## 硬性约束（红线）

- **只动**：`War3Bot` 的 `src/botmanager.cpp`、`src/botmanager_sessions.cpp`（新建）、`src/botmanager_commands.cpp`（新建）、`src/botmanager_events.cpp`（新建）、`src/botmanager_accounts.cpp`（新建），以及（仅当确有必要时）`src/botmanager_internal.h`。
- **严禁改动**：`War3Launcher/` 任何文件；`War3Bot/include/botmanager.h`（除非有充分理由并记录）、`War3Bot/test/`、`War3Bot/components/`、`War3Bot/src/client*.cpp`、`src/main*.cpp`、`src/netmanager.cpp`。
- **不直接改主仓库、不 commit、不 push**，所有改动以补丁形式交付到 `War3Analysis/patches/refactor-batch1b/`。
- **不跑实机**：不启动 / 关闭 `bnetd`、`War3Bot`、`War3Launcher`、`war3`，不连 `6112` / `6116` / `6120` / `war3bot_ipc`，不复制任何 `.exe` / `.dll` 到 `C:\War3Run`。
- **安全规范**：账号密码生成、认证错误与密钥相关代码只原样搬移，文档不得摘录任何密钥或口令原文。
- **资源控制**：编译使用 `-j2`，临时目录统一放 `C:\War3Build\b6g`，完成后清理干净。

## 每步校验（结果写进 `MOVE-CHECK.md`）

编写并运行 `tools/verify_batch1b.py` 自动校验（可复用 Grok Batch 1a 的词法解析器），任何一项失败退出码必须非 0：

1. **函数集合 100% 守恒**：基线 `src/botmanager.cpp` 的全部 `BotManager::*` 成员函数定义集合，与拆分后 5 个文件的并集完全一致——无遗漏、无重复、无签名变化。
2. **逐行搬移等价**：每个被搬移和保留的 `BotManager::*` 函数，签名与函数体逐行比对意外差异为 **0 行**。
3. **字符串字面量多重集 100% 一致**：跳过 `#include` 与注释后，基线与拆分后 5 个文件的全部字符串字面量多重集完全一致。
4. **预处理块守卫一致**：每个函数定义处的 `#ifdef` / `#if` / `#else` / `#endif` 守卫栈拆分前后完全一致。
5. **UTF-8 无 BOM 检查**：5 个文件均无 UTF-8 BOM。
6. **编译校验**：在 `C:\War3Build\b6g` 使用 MSVC 32-bit Release（`vcvarsall x86`，Qt 5.15.2，Ninja，`-j2`），逐阶段验证 G1、G1+G2、G1–G3、G1–G4（`ENABLED_AI_CONTROL=OFF`）及最终树（`ENABLED_AI_CONTROL=ON`），均需 **0 error、0 新增 `warning C`**。
7. **补丁可应用性校验**：在干净的 `War3Bot main@d672594` 基线上按 `G1 -> G2 -> G3 -> G4` 顺序执行 `git apply --check` 与 `git apply`，原样输出写入 `README.md`，并校验应用后的树与生成树逐字节一致。

## 交付

目录：`D:\Qt\workspace\War3Analysis\patches\refactor-batch1b\`

- `G1-bot-manager-sessions.diff`
- `G2-bot-manager-commands.diff`
- `G3-bot-manager-events.diff`
- `G4-bot-manager-accounts.diff`
  （4 个补丁按 `G1 -> G2 -> G3 -> G4` 顺序独立可 `git apply`；每应用一个都可独立通过编译）
- `tools/verify_batch1b.py`
- `MOVE-CHECK.md`（行数对照、每个新文件的原行号范围与搬移清单、门禁完整输出）
- `DESIGN.md`（模块职责划分、共享内部符号处理、`include/botmanager.h` 是否零改动、未搬移项说明、疑似 bug 清单、实机验证清单）
- `README.md`（补丁应用顺序、`git apply --check` / `git apply` 原样输出、MSVC 双配置分步编译表、回滚命令、临时目录清理确认）

**实机验证清单**（写入 `DESIGN.md`，合入后由审核人执行；任一项不通过则整批不合入）：
- 静态检查：`Check-ProtocolSync.ps1`、`Check-RoomCommandSync.ps1`
- Bot 管理与并发：`Test-Batch1Refactor.ps1`、`Test-Batch2Concurrency.ps1`、`Test-BotPages.ps1`
- 房间与槽位：`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1`、`Test-ReplaceSlot.ps1`、`Test-RoomAccess.ps1`
- 匹配、状态与安全：`Test-StateRefactor.ps1`、`Test-Matchmaking.ps1`、`Test-Party.ps1`、`Test-SessionSecurity.ps1`

分析总结另存：
- `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1b-bot-manager-split.md`
- `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1b-bot-manager-split-mindmap.md`
（文档头注明模型 / 目的 / 命名 / 时间。）

做完后在本文件末尾「完成说明」写明「已完成 + 基线 + 交付清单（含文件名与字节大小）+ 校验结果摘要」。

## 不在本批（后续再排）

- `War3Bot/src/netmanager.cpp`（3,800 行）、`src/matchstatsprovider.cpp`（3,231 行）：另排。
- `War3Bot/components/StatsPage.qml`（4,241 行）、`War3Launcher/components/RoomComponent.qml`（3,156 行）、`SettingsControlTab.qml`（3,126 行）：QML 拆分另排。
- `War3Bot` 缺失模块自动化测试（天梯分 `ladderscoreengine`、反作弊 `anticheatmonitor`、`dbadminprovider`）：测试专项另排。

## 完成说明

已完成。基线 `War3Bot main@d672594`。`include/botmanager.h` 零改动，未提交、未推送，未启动 bnetd / War3Bot / War3Launcher / war3。

交付清单（字节大小）：

- `patches/refactor-batch1b/G1-bot-manager-sessions.diff` — 77862
- `patches/refactor-batch1b/G2-bot-manager-commands.diff` — 163895
- `patches/refactor-batch1b/G3-bot-manager-events.diff` — 110360
- `patches/refactor-batch1b/G4-bot-manager-accounts.diff` — 80675
- `patches/refactor-batch1b/tools/verify_batch1b.py` — 14016
- `patches/refactor-batch1b/MOVE-CHECK.md` — 5516
- `patches/refactor-batch1b/DESIGN.md` — 4531
- `patches/refactor-batch1b/README.md` — 4531
- `analyses/refactor-batch1b-bot-manager-split.md` — 2170
- `analyses/refactor-batch1b-bot-manager-split-mindmap.md` — 1182

校验摘要：`verify_batch1b.py` PASS。函数集合 129/129（`botmanager.cpp` 39，`botmanager_sessions.cpp` 26，`botmanager_commands.cpp` 14，`botmanager_events.cpp` 30，`botmanager_accounts.cpp` 20），函数体差异 0 行，字符串字面量 1465/1465，预处理守卫不一致 0，五个源文件均无 UTF-8 BOM。干净检出上 G1→G4 `git apply --check` 与 `git apply` 退出码均为 0，应用结果与生成树逐字节一致。MSVC 32-bit Release、Ninja `-j2`：基线 OFF/ON，以及 G1、G1+G2、G1–G3、G1–G4（OFF）和最终树（ON）均为 0 error、0 条 `warning C`。实机脚本留给审核人，清单在 `DESIGN.md`。
