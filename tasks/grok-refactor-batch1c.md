# Grok 任务：重构 Grok Batch 1c：War3Bot `src/netmanager.cpp` 按职责拆分（零行为变化，出补丁，不直接改源码）

- 派发人：Gemini（Gemini 4 Neon）
- 时间：2026-12-18
- 用户原话：「现在就把 G1–G4 合入 War3Bot、编译并提交推送，同时顺手给 Grok 安排下一批」
- 前一批：Grok Batch 1b 已合入并推送（`War3Bot main@7c736e5`），`src/botmanager.cpp` 拆分质量优秀、全部门禁 0 差异通过。
- 延续 Grok Batch 1a / 1b 风格（C++ 巨型文件按职责拆实现文件）：**纯机械搬移、零可见行为变化、每步编译与脚本校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是 `War3Bot/src/netmanager.cpp`

Grok Batch 1a（`client.cpp`）和 Grok Batch 1b（`botmanager.cpp`）合入后，`src/netmanager.cpp` 已成为 `War3Bot` 体积最大的核心网络通信源文件（**4,400+ 行 / 80+ 个方法**），集成了服务启停、数据库建表、UDP/TCP 入站协议分发、业务出站消息封装、在线玩家状态机与 Presence 同步、字符串格式化工具，且由现有协议/安全/房间/匹配/商城/上传测试脚本（`Test-SessionSecurity`、`Test-MapCrcUpload`、`Test-ShopSync`、`Test-ReplaceSlot`、`Test-RoomAccess`、`Test-Matchmaking`、`Test-Party` 等）全面覆盖。

| 块 | 目标新文件 | 职责范围 | 原位置（基线近似行号） | 预计行数 |
|---|---|---|---|---|
| H1 | `src/netmanager_handlers.cpp` | 协议入站处理：注册/注销、心跳、RoomPing、PreJoin、StartWar3、加载进度、顶位、指定动作、翻译消息、命令、地图 CRC 校验与上传、`handleTcpCustomMessage` | `1086-2167`、`2276-2729` | ≈1,530 |
| H2 | `src/netmanager_send.cpp` | 业务出站消息与转发：`sendTcpPayload`、`sendCustomUIMessage`、`sendEnterRoomCommand`、`sendUpdateProgress`、`sendMapAutoCommand*`、`sendReportBotInfo*`、`sendStartWar3`、`sendMessageToClient`、`sendRoomPong`、`sendGamePings`、`sendRoomReadyStates`、`sendUploadResult`、`sendShopState` 及对应 `onNet*` 槽 | `2853-3586`、`4253-4278` | ≈760 |
| H3 | `src/netmanager_sessions.cpp` | 在线玩家查询与状态机、建房互斥锁、定时清理/广播/CRC 统计、踢人、Presence 同步、地址/文件名工具、枚举转字符串与调试 dump | `3587-4086`、`4091-4252`、`4279-末尾` | ≈820 |

（行号为基线粗量，开工前请先精确核对每段起止行与文件内 `static` 辅助函数 / 常量依赖。）

拆完后 `src/netmanager.cpp` 将瘦身至 **1,200~1,350 行左右**（仅保留构造/析构、`setupDatabase`、服务器启停与 Socket/Timer 初始化、底层 `sendUdpPacket` / `sendTcpPacket` / `onNetSendTcpPacket`、`onUDPReadyRead` / `handleIncomingDatagram`、`identifyTcpProtocol` / `onTcpReadyRead` / `onNewTcpConnection` / `onTcpDisconnected`、`getAppSecret` / `isRunning`）。

**不在本批**：
- `War3Launcher` 任何文件。
- `War3Bot` 的 `src/client*.cpp`、`src/botmanager*.cpp`、`src/matchstatsprovider.cpp`、`components/StatsPage.qml`。

## 基线

- War3Bot：`main@7c736e5`（已推送，工作区干净）。
- War3Launcher：`main@c3b00a3`（仅作只读参考，**不改**）。
- 请使用干净的 `git worktree` 或浅检出到临时目录 `C:\War3Build\b6h` 进行编辑与编译，**不要直接修改主工作区 `D:\Qt\workspace\War3Bot`**。

## 要做的

### H1：`src/netmanager_handlers.cpp`（协议入站包处理与文件上传）

从 `src/netmanager.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- 会话与心跳：`handleRegister`、`handleUnregister`、`updateSessionState`、`handleTcpPing`、`handleUdpPing`、`handleRoomPing`
- 房间与对局协议：`handlePreJoinRoom`、`handleStartWar3`、`handleUpdateProgressResponse`、`handleReplaceSlot`、`handleDesignatedAction`、`handleTranslatedMessage`、`handleCommand`、`hardwareBan`
- 地图校验与上传：`handleCheckMapCRC`、`handleTcpUploadMessage`、`updatePlayerCrcRecord`
- 自定义 TCP 业务分发：`handleTcpCustomMessage`

### H2：`src/netmanager_send.cpp`（业务出站消息发送与转发槽）

从 `src/netmanager.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- `sendTcpPayload`、`sendCustomUIMessage`、`onNetSendCustomUIMessage`、`sendEnterRoomCommand`、`sendUpdateProgress`
- `sendMapAutoCommandToHost`、`sendMapAutoCommandToMember`、`sendDesignatedActionReceived`、`sendReceivedMapCommand`、`onNetSendReceivedMapCommand`
- `resolveReportServerName`、`sendReportBotInfo`、`onNetRequestReportBotInfo`、`sendAllReportBotInfos`
- `sendRetryCommand`、`sendStartWar3`、`onNetSendStartWar3`、`sendMessageToClient`、`sendError`、`sendNotice`、`onNetSendMessageToClient`、`sendToClient`
- `sendRoomPong`、`sendGamePings`、`sendRoomReadyStates`、`sendUploadResult`、`sendShopState`

### H3：`src/netmanager_sessions.cpp`（在线玩家状态机、清理与枚举工具）

从 `src/netmanager.cpp` 完整搬移以下成员函数（及仅被它们使用的文件内 `static` 辅助函数 / 常量）：
- 玩家状态与建房锁：`getPlayerInfoByClientId`、`getPlayerInfoByUserName`、`getPlayerState`、`setPlayerState`、`lockPlayerCreating`、`unlockPlayerCreating`
- 定时清理、统计与在线管理：`onCleanupTimeout`、`onBroadcastTimeout`、`updateMostFrequentCrc`、`cleanupResources`、`cleanupExpiredClients`、`removeClientInternal`、`getOnlinePlayers`、`kickUserIfOnline`、`getHwidByUsername`
- 杂项与格式化工具：`isValidFileName`、`cleanAddress`（两个重载）、`dumpRegisterInfo`、`natTypeToString`、`packetTypeToString`、`errorCodeToString`、`messageCodeToString`、`socketErrorToString`、`socketStateToString`、`playerStateToString`、`playerStateToUserStatus`、`syncPresenceToDb`

### 跨文件共享 `static` 辅助函数 / 常量的处理原则

- 仅被单个新文件引用的文件作用域常量、匿名命名空间辅助函数或宏，随同搬入该新文件。
- 若存在多个 `netmanager_*.cpp` 共用的纯内部辅助函数 / 常量：
  - 优先复用现有公共头（如 `include/timeouts.h`、`include/protocol.h`、`include/botconfig.h`）；
  - 若确需跨 `netmanager_*.cpp` 共享内部细节，可建 `src/netmanager_internal.h`（仅限 `src/` 内部使用），并在 `DESIGN.md` 说明理由；**严禁污染 `include/netmanager.h`**。

## 必须遵守的代码风格与工程规范

1. **全中文注释**：所有新增注释、文件头职责说明、分节注释与设计文档一律使用中文（变量名、函数名、协议/命令名、工具名保留原文），遵守 `War3Bot/.github/copilot-instructions.md`。
2. **UTF-8 无 BOM 与最小 diff**：
   - 新建 `.cpp` 统一 UTF-8（无 BOM），严禁引入乱码。
   - 保持原有 4 空格缩进、大括号位置与行尾空白习惯，确保逐行搬移等价 0 意外差异。
3. **`#include` 排序与最小化**（沿用 Grok Batch 1a / 1b 规范）：
   - 第一行固定 `#include "netmanager.h"`；
   - 其次本项目内部头文件；
   - 空一行后放 Qt 头文件；
   - 如用到标准库头文件，再空一行放标准库头文件；
   - 每个新 `.cpp` 仅包含自己实际用到的头文件，禁止整段复制 `netmanager.cpp` 顶部 include。`netmanager.cpp` 原有 include 原样保留。
4. **头文件零污染**：
   - `include/netmanager.h` 原则上**零改动**。若确有不得不改之处，须在 `DESIGN.md` 逐行说明原因。
   - 严禁在 `.cpp` 内部手写跨文件 `extern` 隐式声明。
5. **日志、SQL 与字符串字面量 100% 不动**：
   - 完整保留原有 `LOG_INFO` / `LOG_WARNING` / `LOG_ERROR` / 宏、emoji、树形前缀、SQL 语句、JSON 字段名与错误文案。
6. **预处理与跨平台兼容**：
   - 完整保留原有 `#ifdef MOS_WINDOWS` / `#ifdef Q_OS_WIN` / `#ifdef ENABLED_AI_CONTROL` 等条件编译守卫。
   - `War3Bot/CMakeLists.txt` 使用 `file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp" ...)`，无需手改 `CMakeLists.txt`。
7. **不做「顺手修复」**：
   - 搬移过程中如发现疑似 bug、安全隐患、线程问题或重复代码，**一律原样保留**，记录到 `DESIGN.md` 的「疑似 bug（原样保留，未改）」章节。

## 硬性约束（红线）

- **只动**：`War3Bot` 的 `src/netmanager.cpp`、`src/netmanager_handlers.cpp`（新建）、`src/netmanager_send.cpp`（新建）、`src/netmanager_sessions.cpp`（新建），以及（仅当确有必要时）`src/netmanager_internal.h`。
- **严禁改动**：`War3Launcher/` 任何文件；`War3Bot/include/netmanager.h`（除非有充分理由并记录）、`War3Bot/test/`、`War3Bot/components/`、`War3Bot/src/client*.cpp`、`src/botmanager*.cpp`、`src/main*.cpp`。
- **不直接改主仓库、不 commit、不 push**，所有改动以补丁形式交付到 `War3Analysis/patches/refactor-batch1c/`。
- **不跑实机**：不启动 / 关闭 `bnetd`、`War3Bot`、`War3Launcher`、`war3`，不连 `6112` / `6116` / `6120` / `war3bot_ipc`，不复制任何 `.exe` / `.dll` 到 `C:\War3Run`。
- **安全规范**：`getAppSecret`、会话签名、鉴权与硬件封禁逻辑只原样保留/搬移，**文档（`DESIGN.md` / `MOVE-CHECK.md` / `README.md` / `analyses/*.md`）中严禁出现任何密钥或口令原文**。
- **资源控制**：编译使用 `-j2`，临时目录统一放 `C:\War3Build\b6h`，完成后清理干净。

## 每步校验（结果写进 `MOVE-CHECK.md`）

编写并运行 `tools/verify_batch1c.py` 自动校验（可复用 Grok Batch 1a / 1b 词法解析器），任何一项失败退出码必须非 0：

1. **函数集合 100% 守恒**：基线 `src/netmanager.cpp` 的全部 `NetManager::*` 成员函数定义集合，与拆分后 4 个文件的并集完全一致——无遗漏、无重复、无签名变化。
2. **逐行搬移等价**：每个被搬移和保留的 `NetManager::*` 函数，签名与函数体逐行比对意外差异为 **0 行**。
3. **字符串字面量多重集 100% 一致**：跳过 `#include` 与注释后，基线与拆分后 4 个文件的全部字符串字面量多重集完全一致。
4. **预处理块守卫一致**：每个函数定义处的 `#ifdef` / `#if` / `#else` / `#endif` 守卫栈拆分前后完全一致。
5. **UTF-8 无 BOM 检查**：4 个文件均无 UTF-8 BOM。
6. **敏感串扫描**：确保交付文档（`DESIGN.md`、`MOVE-CHECK.md`、`README.md`、`analyses/*.md`）不含密钥原文。
7. **编译校验**：在 `C:\War3Build\b6h` 使用 MSVC 32-bit Release（`vcvarsall x86`，Qt 5.15.2，Ninja，`-j2`），逐阶段验证 H1、H1+H2、H1–H3（`ENABLED_AI_CONTROL=OFF`）及最终树（`ENABLED_AI_CONTROL=ON`），均需 **0 error、0 新增 `warning C`**。
8. **补丁可应用性校验**：在干净的 `War3Bot main@7c736e5` 基线上按 `H1 -> H2 -> H3` 顺序执行 `git apply --check` 与 `git apply`，原样输出写入 `README.md`，并校验应用后的树与生成树逐字节一致。

## 交付

目录：`D:\Qt\workspace\War3Analysis\patches\refactor-batch1c\`

- `H1-bot-netmanager-handlers.diff`
- `H2-bot-netmanager-send.diff`
- `H3-bot-netmanager-sessions.diff`
  （3 个补丁按 `H1 -> H2 -> H3` 顺序独立可 `git apply`；每应用一个都可独立通过编译）
- `tools/verify_batch1c.py`
- `MOVE-CHECK.md`（行数对照、每个新文件的原行号范围与搬移清单、门禁完整输出）
- `DESIGN.md`（模块职责划分、共享内部符号处理、`include/netmanager.h` 是否零改动、未搬移项说明、疑似 bug 清单、实机验证清单）
- `README.md`（补丁应用顺序、`git apply --check` / `git apply` 原样输出、MSVC 双配置分步编译表、回滚命令、临时目录清理确认）

**实机验证清单**（写入 `DESIGN.md`，合入后由审核人执行；任一项不通过则整批不合入）：
- 静态检查：`Check-ProtocolSync.ps1`、`Check-RoomCommandSync.ps1`
- 协议与安全：`Test-SessionSecurity.ps1`、`Test-MapCrcUpload.ps1`
- 房间与槽位：`Test-RoomFlow.ps1`、`Test-RoomAccess.ps1`、`Test-ReplaceSlot.ps1`、`Test-ReadyColor.ps1`
- 匹配、商城与翻译：`Test-Matchmaking.ps1`、`Test-Party.ps1`、`Test-ShopSync.ps1`、`Test-ChatTranslate.ps1`、`Test-ChatTranslateSend.ps1`、`Test-Batch3b.ps1`

分析总结另存：
- `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1c-bot-netmanager-split.md`
- `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1c-bot-netmanager-split-mindmap.md`
（文档头注明模型 / 目的 / 命名 / 时间。）

做完后在本文件末尾「完成说明」写明「已完成 + 基线 + 交付清单（含文件名与字节大小）+ 校验结果摘要」。

## 不在本批（后续再排）

- `War3Bot/src/matchstatsprovider.cpp`（3,231 行）：需先建对局 JSON 输出逐字段等价校验工具，另排。
- `War3Bot/components/StatsPage.qml`（4,241 行）、`War3Launcher/components/RoomComponent.qml`（3,156 行）、`SettingsControlTab.qml`（3,126 行）：QML 拆分另排。
- `War3Bot` 缺失模块自动化测试（天梯分 `ladderscoreengine`、反作弊 `anticheatmonitor`、`dbadminprovider`）：测试专项另排。

## 完成说明

已完成。基线 `War3Bot main@7c736e5`。`include/netmanager.h` 零改动，未新建 `netmanager_internal.h`，未提交、未推送，未启动 bnetd / War3Bot / War3Launcher / war3。

交付清单（字节大小）：

- `patches/refactor-batch1c/H1-bot-netmanager-handlers.diff` — 145755
- `patches/refactor-batch1c/H2-bot-netmanager-send.diff` — 67215
- `patches/refactor-batch1c/H3-bot-netmanager-sessions.diff` — 69694
- `patches/refactor-batch1c/tools/verify_batch1c.py` — 15938
- `patches/refactor-batch1c/MOVE-CHECK.md` — 4998
- `patches/refactor-batch1c/DESIGN.md` — 4521
- `patches/refactor-batch1c/README.md` — 3939
- `analyses/refactor-batch1c-bot-netmanager-split.md` — 2210
- `analyses/refactor-batch1c-bot-netmanager-split-mindmap.md` — 1121

校验摘要：`verify_batch1c.py` PASS。函数集合 94/94（`netmanager.cpp` 21，`netmanager_handlers.cpp` 18，`netmanager_send.cpp` 27，`netmanager_sessions.cpp` 28），函数体差异 0 行，字符串字面量 1117/1117，预处理守卫不一致 0，四个源文件均无 UTF-8 BOM。交付文档密钥扫描 docs_checked=5、hits=0。干净检出上 H1→H3 `git apply --check` 与 `git apply` 退出码均为 0，应用结果与生成树逐字节一致。MSVC 32-bit Release、Ninja `-j2`：基线 OFF/ON，以及 H1、H1+H2、H1–H3（OFF）和最终树（ON）均为 0 error、0 条 `warning C`。实机脚本留给审核人，清单在 `DESIGN.md`。
