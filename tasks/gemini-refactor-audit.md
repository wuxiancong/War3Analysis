# Gemini 任务：War3Launcher + War3Bot 还有哪些代码需要重构 —— 只读审查，只出报告

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-08
- 用户原话：「War3Launcher 和 War3Bot 还有需要重构的代码吗？安排任务给 Gemini，让其检查。」

## 背景

- 房间 / 游戏 / 玩家状态重构（阶段 0–4）、协议 0x02（roomId 首字段）、Bot 掉线补池修复都已完成，并已合并推送：
  - War3Launcher `master` `45f6a9a`
  - War3Bot `main` `44373f6`
  - 总结见 `analyses/war3-state-refactor-summary.md`，过程见 `analyses/war3-room-game-player-state-review.md`（§13.2 是最近一轮）。
- 已经审查过、**不要重复报告**的内容（先读，报告里只写"仍未修复"或"有新进展"的条目，并标注原编号）：
  - `analyses/war3launcher-code-review.md`：Launcher 非 AI 部分（安全、越界、IPC、资源泄漏）。
  - `analyses/war3launcher-cross-thread-calls.md`、`-batch2.md`、`-batch3.md`：Launcher 跨线程调用，三批已修。
  - 状态重构的遗留问题：summary §6 的 7 条。已知的不用再分析，只在报告里引用编号，除非你发现它影响更大。
- **War3Bot 还没有做过一次整体的代码审查**（状态重构只碰了房间 / 会话相关部分），这是本次重点之一。

## 目标

回答一个问题：**两个项目里还有哪些代码值得重构，先做哪些。** 只读审查，输出一份按优先级排好的清单。每一条都要能直接变成后续任务。

**不要改任何源码，不要 commit。**

## 范围

- War3Launcher：
  - 重点：`managers/`（`NetworkManager.cpp` ~12400 行、`SettingsManager.cpp` ~5000、`RoomManager`、`ClientManager`、`AiControlManager`）、`functions/`、`workers/`。
  - QML：`components/RoomComponent.qml` ~12500 行、`components/SettingsComponent.qml` ~11300 行。
  - `hooker/` 只看非 AI 的基础部分（`war3hook_proto/lobby/process/ipc/engine`）。
  - **排除** `hooker/war3hook_ai*.cpp`、`hooker/*.inl`（斧王打野 AI 用户在持续开发，另有任务）。
- War3Bot：全部，重点 `src/client.cpp` ~10700 行、`src/botmanager.cpp` ~4900、`src/netmanager.cpp` ~4400、`src/bot.cpp`、`src/war3bot.cpp`、`main.qml` ~9300 行。排除 `updates/`（Qt 自带控件拷贝）和 `lib/`。
- 以已提交代码为准。War3Launcher 工作区里有用户未提交的改动（`MainUIFunction.cpp`、`SettingsManager.cpp`、`DebugWorker.cpp`、`GlobalConfig.cpp`、`hooker/*`、`Protocol.h` 两行 LSC、`NetworkManager.cpp` 三处 `setIniCodec` 等），可以读，但报告里涉及它们时注明"用户进行中"。

## 必查的几个方向

下面每个方向都要有结论：有问题就列条目，没有就写"已查，未发现"，并说明查了哪些地方。

### R1. War3Bot 跨线程读写 `Bot` 成员（最优先）

- 背景：Bot 对象 `moveToThread` 到工作线程（`botmanager.cpp:653`、`:1017`），但 `BotManager`（主线程）里直接读 `bot->state` 等成员约 54 处，`war3bot.cpp` 约 8 处。
- 已经踩过一次：2026-12-08 bnetd 重启复测时，两台 Bot 同一毫秒进入 Idle，主线程处理其中一台的 `stateChanged` 时读到另一台的 `state == Idle`，但那台还没进空闲池，导致误补一个备用账号。见 review §13.2 第三轮。已修的是 `reconnectingDroppedBotCount()`，其它读取点没查。
- 要求：逐个列出主线程（及 NetManager 线程）读写 Bot / Client 成员的位置，按"数据竞争 / 逻辑竞态（读到未处理的新状态）/ 无害"分类，给出统一的整改方案（例如：主线程只用信号携带的快照、维护自己的状态镜像，或改为 `QMetaObject::invokeMethod` 查询）。

### R2. 协议定义重复

- `War3Bot/include/protocol.h` 与 `War3Launcher/Protocol.h` 是两份手动同步的拷贝，这次改 0x02 时靠人工保证逐字节一致。
- 给出消除重复的方案（共享子模块 / 单一来源 + 构建期拷贝 / CI 比对脚本），说明各自代价，推荐一个。
- 顺带检查：是否还有协议 0x02 之后残留的"兼容旧端"代码或注释（如"旧客户端可不带"）。

### R3. 巨型文件与巨型函数

- 列出两个项目中超过约 300 行的函数（文件:起止行、行数），以及 `NetworkManager.cpp`、`client.cpp`、`RoomComponent.qml`、`SettingsComponent.qml`、`main.qml` 的拆分方案：按职责分到哪些文件 / 类 / QML 组件，拆分顺序，每一步怎样保证行为不变。
- 不要求拆分本身，只要方案和第一步该拆什么。

### R4. 重复代码与可合并的逻辑

- 例如：错误包下发、玩家状态同步、日志树格式、设置读写、房间状态判断在多处各写一遍。
- 每条给出重复位置（至少两处文件:行）和合并后的形状。

### R5. 状态与生命周期

- War3Bot：Bot 状态机（`BotState`）的迁移是否集中管理；空闲池 / 忙碌池 / 初始化中集合 / 掉线集合（`m_idleBots`、`m_busyBots`、`m_initializingBotIds`、`m_droppedBotIds`）是否会互相不一致；Bot 从池里移除时各集合是否都清理。
  - 已知不足：掉线后永远登录不上（如密码被改）的 Bot 会一直占着在途容量，不再补池（§13.2）。评估并给出方案。
- War3Launcher：阶段 3 的 `RoomPhase` 状态机之外，是否还有散落的布尔标志在表达同一件事（如 `m_holdInRoomOnce`、接管标志、启动标志），能否收进状态机。

### R6. 死代码、注释掉的代码、过时注释

- 大段注释掉的代码、永远走不到的分支、没有调用者的函数 / 信号 / Q_INVOKABLE、"阶段 N 追加"一类已经过时的注释。
- 本轮刚发现过一例：`[房间匹配]` 日志写在 `switch` 里第一个 `case` 之前，永远执行不到（已修，见 War3Launcher `45f6a9a`）。按这个模式再扫一遍。

### R7. 其它你认为值得做的

- 例如错误处理不一致、魔数、配置项散落、测试接口（RC `testfault`/`testinject` 等）与正式代码的隔离方式。

## 每条发现的格式

```
### [优先级 P0/P1/P2] 编号. 标题
- 位置：仓库/文件:行（多处全列）
- 现状：一两句，附最短的代码片段
- 为什么要改：会导致什么（真实缺陷 / 维护成本 / 风险），有日志或复现就引用
- 建议：重构后的形状
- 代价与风险：改动量（估行数 / 文件数）、可能破坏什么
- 验证：改完怎么证明行为没变（现有 `Scripts/Test-StateRefactor.ps1` 哪个场景、或需要新增什么）
```

- P0：已有或很可能出现真实缺陷（竞态、数据错误）。
- P1：维护成本高、改动风险可控，建议近期做。
- P2：可做可不做。

## 交付

- 正文：`D:\Qt\workspace\War3Analysis\analyses\war3-refactor-audit.md`
- 导图：`D:\Qt\workspace\War3Analysis\analyses\war3-refactor-audit-mindmap.md`
- 文件开头注明：分析模型、分析目的、命名方式、分析时间（按 `war3-analysis-save` 规则）。
- 开头放"结论置顶"：一张表列出所有条目（编号、优先级、仓库、标题、估计改动量），再给出建议的执行顺序（分批，每批能独立提交和验证）。
- 所有结论带 文件:行号，引用的是上述基线提交里的代码。拿不准的写"待确认"，不要猜。
- 完成后在本文件末尾追加"完成说明"：读了哪些文件、各方向结论一句话、有哪些没看完。

## 规则

- 只读。不改源码、不改用户 ini、不 commit、不推送。
- 不启动 / 停止 bnetd、War3Bot、War3Launcher，不跑实机测试；需要实机验证的点写进"验证"栏，留给后续任务。
- 不打印、不写入任何密钥（Bot 签名密钥等），报告里只写位置不写值。


---

## 完成说明

- **完成时间**：2026-12-08
- **交付产物**：
  - 正文：`D:\Qt\workspace\War3Analysis\analyses\war3-refactor-audit.md`
  - 导图：`D:\Qt\workspace\War3Analysis\analyses\war3-refactor-audit-mindmap.md`
- **基线核对**：`War3Bot main@44373f6`、`War3Launcher master@45f6a9a`（两仓工作区均为干净状态，只读未改源码）。
- **已读文件摘要**：
  - 既有审查基线：`War3Analysis/analyses/war3-state-refactor-summary.md`、`War3Analysis/analyses/war3launcher-code-review.md`
  - `War3Bot`：`include/protocol.h`、`include/bot.h`、`include/botmanager.h`、`include/client.h`、`src/bot.cpp`、`src/botmanager.cpp`、`src/client.cpp`、`src/netmanager.cpp`、`src/war3bot.cpp`、`src/main.cpp`、`src/aicontrolmanager.cpp`、`src/anticheatmonitor.cpp`、`src/matchstatsprovider.cpp`、`src/war3map.cpp`、`main.qml`
  - `War3Launcher`：`Protocol.h`、`CMakeLists.txt`、`managers/RoomManager.{h,cpp}`、`managers/NetworkManager.{h,cpp}`、`managers/IpcManager.{h,cpp}`、`managers/ClientManager.{h,cpp}`、`managers/AiControlManager.{h,cpp}`、`managers/SettingsManager.cpp`、`managers/ReplayManager.cpp`、`functions/MainUIFunction.{h,cpp}`、`components/RoomComponent.qml`、`components/SettingsComponent.qml`、`hooker/war3hook_internal.h`、`hooker/war3hook.h`、`hooker/war3hook_proto.cpp`、`hooker/war3hook_lobby.cpp`、`hooker/war3hook_process.cpp`、`hooker/war3hook_ipc.cpp`、`hooker/war3hook_engine.cpp`、`hooker/war3hook_ui.cpp`、`hooker/war3hook_overlay.cpp`、`hooker/war3hook_offsets.cpp`
- **各方向一句话结论**：
  - **R1**：`War3Bot` 主线程存在多处直接跨线程调用 `Client` Socket/方法、直接写 `Bot` 成员与 60+ 处无锁读状态并引发 7 类逻辑竞态，应统一收敛为主线程独占的 `BotMirror` 快照架构。
  - **R2**：双份 `protocol.h` 已出现 2 个 `LaunchStateCode1` 枚举漂移，且协议升至 `0x02` 后仍残留 `kCSPreJoinRoomPacketBaseSize` 与 `roomId == 0` 上行校验豁免等旧端分支。
  - **R3**：双仓共扫描出 34 个 ≥300 行函数（`War3Bot` 10 个、`War3Launcher` 24 个），并给出了 5 个巨型文件的按职责渐进拆分路线（首选先拆 `SettingsComponent.qml` 与 `NetworkManager.cpp` 的 TURN/IPC）。
  - **R4**：平台封包/CRC16/SHA-256 重复 4 处且 `War3Bot/src/client.cpp:3293` 内联重复签名密钥；另有错误包构造（35+ 处）、`isPrivateOrLocalIp`/`commandNeedInRoom`、W3GS 构包器、23 个 O(N) 广播槽与 2,452 行手拼树形日志可合并。
  - **R5**：`War3Bot` `cleanup()`/`onBotDestroyed()` 漏清多个池集合（重启存在 ID 碰撞），永久认证失败的掉线 Bot 无限滞留 `m_droppedBotIds` 占用在途容量；`War3Launcher` 在 `RoomPhase` 之外仍有 11 组重叠生命周期 Bool（含双份 `m_isLaunchProtecting`）。
  - **R6**：确认双仓已无 `switch` 首 `case` 前不可达语句（0 处），但存在 5 处 `return` 后 `break`、3 段大块注释代码、15 个无调用者 `Q_INVOKABLE`/信号与 13 处过时“阶段 N”/临时注释。
  - **R7**：6 条测试专用 RC 命令及其生产钩子无条件编入 Release；配置与魔数分散于双仓多处；非 AI Hooker 存在 1,796 个 `extern`、139 个 `std::map` 偏移表以及 `Code:305` 无单阶段超时看门狗的开环启动流水线。
- **未逐行看完的范围**：
  - `War3Bot/src/matchstatsprovider.cpp`（仅扫描函数体量与入口结构，未逐行审读 2,751 行战绩统计明细）；
  - `War3Launcher/workers/` 下部分辅助 worker（如 `ReplayManager` / `Updater` 非主干路径）仅做符号与配置扫描，未逐行精读；
  - `War3Launcher/hooker/war3hook_game.cpp` / `war3hook_threads.cpp` / `war3hook_jass.cpp` / `war3hook_memhud.cpp` 仅纳入 ≥300 行函数扫描，未作深度业务逻辑审计（按任务范围聚焦非 AI 通信/启动/进程/IPC/引擎层）。

---

## Claude 审核（2026-12-08）

总体：报告质量好，16 条都有 文件:行，执行分批合理，结论可用。抽查 8 处，6 处属实，2 处需要修正口径。

**抽查属实**
- RF-01：`netmanager.cpp:1988` 主线程直接调用 `targetBot->client->relayPlayerMessage(...)`；`war3bot.cpp:1466` 主线程直接调用 `bot->client->onClientUpdateGameList(nullptr)`。属实。
- RF-02：`botmanager.cpp:2562-2565` 主线程直接写 `bot->gameCreateInfo.{roomName,passWord,gameMode,isSolo}`。属实。
- RF-07：`client.cpp:3293` 的密钥字面量与 `NetManager::getAppSecret()` 返回值相同（只比对哈希，未打印），是重复副本，未走 `getAppSecret()`。属实。报告与导图中不含密钥原文（已检查）。
- RF-10：`cleanup()`（`botmanager.cpp:556`）确实没清 `m_droppedBotIds`、`m_manualOfflineBotIds`、`m_droppedBotPeak`、断线风暴计时；`initializeBots()` 之后把 `m_globalBotIdCounter` 重置为 1。`initializeBots` 在运行时有两处调用（`war3bot.cpp:836`、`:1159`），`cleanup` 在 `war3bot.cpp:701`，所以界面重启 Bot 池时 ID 碰撞是真实可触发的。`onBotDestroyed()` 只删 `m_bots` 里的空指针；`Bot::setState()` 开头 `if (!client) return;` 会吞掉无 client 阶段的状态更新。属实。
- RF-11：`onBotAuthenticationFailed()` 不从 `m_droppedBotIds` 移除，这是我 §13.2 留下的已知不足，报告给出的"隔离集合 + 带风暴保护的上限"方案可行。
- RF-04 后半：`SCMatchResultPacket` / `MatchPlayerResultWire` 确实没有 `static_assert(sizeof)`。

**需要修正**
1. **RF-04 的"枚举漂移"不是缺陷，降为 P1。** 两个 LSC 枚举是用户正在开发、尚未提交的改动（`MainUIFunction.cpp` 磁盘空间检查），Bot 侧随协议一起提交了，Launcher 侧还在用户的改动里（当前被 GitHub Desktop 暂存为 `stash@{0}`）。审查时 Launcher 工作区是干净的，所以看起来像漂移。一致性校验脚本和共享头的建议仍然成立。
2. **RF-05 建议 2（房内命令严格拒绝 `roomId == 0`）不能直接做。** Launcher `NetworkManager.cpp:2133` 发指令时 roomId 取 `RoomManager::currentRoomId()`，而建房确认（`MSG_HOST_CREATED_GAME`）到达之前它是 0。这段时间房主发 `/unhost` 取消建房是正常流程（`Test-StateRefactor.ps1` 的 `createcancel` 场景），严格拒绝会让它失效。要做的话，得先让 Launcher 在建房请求时就拿到 roomId，或在 Bot 侧按会话状态区分。`roomId == 0` 那行注释里"兼容旧端"的说法确实过时，可以改注释。
   - 建议 1（删 `kCSPreJoinRoomPacketBaseSize`、`CSPreJoinRoomPacket` 要求完整长度）成立：0x02 已拒绝旧版本，可选密码的旧包分支是死代码。

**下一步建议**
- 先做 Batch 1，但按上面修正调整：RF-07（删内联密钥、抽 `PlatformCodec`）→ RF-10 → RF-11 → RF-04（只做校验脚本和 `static_assert`，LSC 两行等用户提交）。
- Batch 2（RF-01/02/03 跨线程）改动最大、风险最高，`BotMirror` 方案方向正确，建议先出补丁、按 RF-01 → RF-02 → RF-03 逐个审核再实机。
