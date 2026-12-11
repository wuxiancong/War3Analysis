# Batch 3 重构设计说明（DESIGN）：RF-05 → RF-14 → RF-12 前 3 项

- **任务来源**：`D:\Qt\workspace\War3Analysis\tasks\gemini-refactor-batch3.md`
- **基线提交**：`War3Bot main@b6296f4`、`War3Launcher main@e12d892`、`workspace main@cd748b5`、`War3Analysis main@0826945`
- **配套全量审计表**：
  - [ROOMID-AUDIT.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch3/ROOMID-AUDIT.md)（D1：Launcher 全部 35 组 `C_S_COMMAND` 触发点与 `roomId` 窗口分析）
  - [RC-COMMANDS.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch3/RC-COMMANDS.md)（D2：`AiControlManager::handleRemoteCommand` 全部命令分类与生产钩子清单）
  - [STATE-MAP.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch3/STATE-MAP.md)（D3：涉及 bool 的 C++ 与 QML 全量读写点）

---

## 一、D1（RF-05）：协议 `0x02` 旧端兼容清理

### 1. 协议布局与静态断言
- **`CSPreJoinRoomPacket`**：两端协议头删除 `kCSPreJoinRoomPacketBaseSize`（161B），新增 `static_assert(sizeof(CSPreJoinRoomPacket) == 177)`。War3Bot 控制 TCP（`src/netmanager.cpp`）与游戏 Socket（`src/client.cpp`）统一要求 `payloadLen == sizeof(CSPreJoinRoomPacket)`，长度不符按现有日志路径丢弃；无条件读取 `packet->passWord`。
- **`CSRoomPingPacket` / `SCRoomPongPacket`**：两端全量零处引用 `clientSendTime`，删除 `union` 仅保留 `quint64 probeId;`，由既有 `static_assert(sizeof == 104 / 106)` 保证字节大小与偏移零变化。
- **过时注释清理**：`war3hook_ipc.cpp:1892`（`// 0x01` → `// 0x02`）、`RoomManager.h:293`、`NetworkManager.cpp:5836`（保留建房确认前 `roomId == 0` 房名回退逻辑，仅移除“旧端”字样）。

### 2. 在房命令严格校验 `roomId`
- **War3Bot (`src/botmanager.cpp`)**：当 `roomId == 0` 且 `Client::commandNeedInRoom(trimmedCommand)` 为真时：
  - **例外 1**：`trimmedCommand == "/leave"`（离开总是安全的，维持网开一面）；
  - **例外 2**：`trimmedCommand == "/unhost"` 且 `mirrorForBot(bot).state` 为 `Creating` 或 `Reserved`（房主在收到 `MSG_HOST_CREATED_GAME`/`ENTER_ROOM` 确认前取消建房，此时 Launcher `currentRoomId()` 合法为 `0`）；
  - **其余全部拒绝**：日志 `⏭ [过时指令] 拒绝玩家 ... | roomId=0（在房命令必须携带有效 roomId，当前会话 roomId=0x...）` 并回发 `ERR_ROOM_EXPIRED(37)`。
- **War3Launcher (`managers/NetworkManager.cpp`)**：
  - 补齐 `NetworkManager::commandNeedInRoom` 缺失的 `"/roomset"`；
  - 在 `sendCommandMessage` 出口新增 `roomId == 0` 门禁（放行 `/leave` 与建房中 `/unhost`），封堵 `JoinSource::War3Client` 异步预入房回包前与迟到 `m_swapSelfTimer` 发出无房命令的窗口。

### 3. `fake_player.py` 与测试脚本兼容性推理
- **`fake_player.py` 默认 `roomid auto`**：从以下 3 类发给本玩家的报文自动学习非 0 `roomId` 并打印 `[STATE] learned_room_id=0x...`：
  1. `S_C_MESSAGE`（`type=16`，`code` 为 `1` `MSG_HOST_CREATED_GAME` / `2` `MSG_HOST_JOINED_GAME` / `10` `MSG_ROOM_HOST_CHANGE`）；
  2. `S_C_PREJOINROOM`（`status=1` 且 `room_id != 0`）；
  3. `S_C_COMMAND`（`cmd == "ENTER_ROOM"` 且 `room_id != 0`）。
  - `auto` 模式下 `/host` 固定发 `0`，其他命令自动带 `learned_room_id`；显式 `roomid <hex|int>` / `roomid none` 仍可覆盖。
- **`Test-Batch2Concurrency.ps1` S1–S7 全过推理**：
  - **S1 (`MultiRoomChurn`)**：每轮 `/host` 后等 1.8s 收到 `MSG_HOST_CREATED_GAME(code=1)` 自动更新 `learned_room_id`，随后 `/unhost` 携带该轮精确 `roomId`，通过；
  - **S2 (`RoomSetPreJoinRace`)**：首房建立学到 `roomId`，后续 `RoomSetIterations` 次 `/roomset` 与末尾 `/unhost` 均携带同一房间 `roomId`，通过；
  - **S3 (`StartUnhostRace`)**：建房后学到 `roomId`，紧随 `/start`、`/unhost`、`/roomset` 与 16s 后清理 `/unhost` 均携带有效 `roomId`（拦截理由保持 `ERR_GAME_STARTED=21` 而非 `ERR_ROOM_EXPIRED=37`），通过；
  - **S4 (`PoolOpsUnderLoad`)**：每轮建房成功刷新 `learned_room_id`，随后 `/unhost` 通过；
  - **S5 (`CreateFailRecovery`)**：失败房无需 `/unhost`；后续 `B2AfterFail` 建房成功学到新 `roomId`，随后 `/unhost` 通过；
  - **S7 (`DuplicateHostRace`)**：胜出方学到 `roomId` 正常 `/unhost`，败方无房会话不影响；
  - **S6 (`MirrorConsistency`)**：纯 `poolstatus` / `mirrordump`，不受影响；
  - **新增 S8 (`RoomIdStrict`)**：验证 `roomid 0` 发 `/unhost` 被拒（`ERR_ROOM_EXPIRED=37` + `过时指令.*roomId=0` + 房未解散）、`roomid auto` 发 `/unhost` 成功、`roomid 0` 发 `/leave` 放行。
- **`Test-StateRefactor.ps1` 变更**：原 G1-C 断言“roomId=0 完整包 `/unhost` 解散房间”属旧语义，已更新为两条断言（`roomId=0` `/unhost` 被拒且房未解散 → `roomid auto` `/unhost` 正常解散）。

---

## 二、D2（RF-14）：`ENABLE_TEST_HOOKS` 隔离测试钩子

1. **构建开关**：`War3Launcher/CMakeLists.txt` 新增 `option(ENABLE_TEST_HOOKS ... OFF)`，ON 时通过 `target_sources` 编入 `managers/AiTestCommands.cpp` 并定义 `ENABLE_TEST_HOOKS`；OFF 时 `AiTestCommands.cpp` 不参与编译，未知命令回显也不含 6 条测试命令名。
2. **拆分方式选择**：`AiControlManager::handleTestRemoteCommand(cmd, rawLine)` 作为 `AiControlManager` 私有成员函数实现于 `managers/AiTestCommands.cpp`——可直接 `emit qmlExitRoomRequested()` 而不必引入 `friend` 破坏封装。
3. **QML 无预处理器隔离方案**：
   - `AiControlManager` 新增只读常量属性 `Q_PROPERTY(bool testHooksEnabled READ testHooksEnabled CONSTANT)`（ON=`true` / OFF=`false`）；`qmlExitRoomRequested()` 信号本身被 `#ifdef ENABLE_TEST_HOOKS` 包裹。
   - `RoomComponent.qml` 将 `onQmlExitRoomRequested` 拆入独立 `Connections { target: AiControlManager.testHooksEnabled ? AiControlManager : null; ignoreUnknownSignals: true; ... }`，并去掉日志里的 `uileave` 字面量（改为“收到远程退房请求”）。
   - **效果**：OFF 构建中 `target` 为 `null`（永不连接不存在的信号）、`ignoreUnknownSignals: true` 保证 QML 引擎零警告、Qt 资源内零 `uileave` 残留；ON 构建 100% 保持原行为。
4. **脚本防护**：`Sync-War3Run.ps1` 同步 Launcher 前检查 `CMakeCache.txt` 中 `ENABLE_TEST_HOOKS:BOOL=ON`，缺失/OFF 时打印黄色警告但不阻止同步；`Test-StateRefactor.ps1` 预检首条 `probe` 若收到 `ERR unknown cmd` 立即 `throw` 提示需以 `ENABLE_TEST_HOOKS=ON` 构建。

---

## 三、D3（RF-12 前 3 项）：Launcher 状态收口第一段

### D3a：单一 `m_isLaunchProtecting`
- **原失步与数据竞争时序**：
  1. `NetworkManager::m_isLaunchProtecting`（`networkThread` 无锁写）被 `RoomManager::handleWar3ProcessExited`（MainThread）无锁直读 → 存在未同步跨线程数据竞争；
  2. `IpcManager::m_isLaunchProtecting`（`m_playerListWriteMutex` 保护）与 `NetworkManager::m_isLaunchProtecting` 分别由 `lockLaunchPlayerList` / `setProtectionStatus` / `resetLaunchingState` 多点手写，若其中一处漏同步（例如 `RoomManager` 直调 `IpcManager::lockLaunchPlayerList` 而未改 `NetworkManager`），两份立即失步。
- **新设计**：唯一事实来源归属 `RoomManager::m_isLaunchProtecting`（`std::atomic<bool>`，无锁原子读写，零 `BlockingQueuedConnection`）；`RoomManager::setLaunchProtecting(bool, source)` 原子更新并单向同步给 `IpcManager::setProtectionStatus(bool)` 刷新共享内存 `m_pSharedData->isProtecting`；`IpcManager::updateGlobalConfigToSharedMemory()` 直接读 `RoomManager::instance().isLaunchProtecting()`。

### D3b：正交拆分 `CreateSubState` 与 `HostCreateValidation`（R1 返工）
- **为什么必须拆成两个正交小状态**：旧代码中 `m_isCreateProcessing`（UI/建房提交流程）与 `m_hostCreateValidationPending/Passed`（`networkThread` 房名校验门控）是相互独立的两个维度，正常建房期间两者同时为真；合并进单一互斥枚举会导致 QML `abortCreateFlow` 误清校验态、`dispatchValidatedHostEnterRoom` 提前清 `isCreateProcessing`。
- **两个单写者状态**：
  1. `RoomManager::CreateSubState { Idle, Editing, Submitting }`：仅替代 `m_isCreateProcessing`（+ `Editing`），`isCreateProcessing() == (state == Submitting)`，`isCreateActive() == (isCreating() || isCreateProcessing())`；仅主线程 `RoomManager` / QML 受校验 `Q_INVOKABLE` 写入，绝不触碰 `HostCreateValidation`。
  2. `NetworkManager::HostCreateValidation { None, Pending, Passed }`：仅替代两个校验 bool（消除 `Pending && Passed` 非法组合），仅 `NetworkManager`（`networkThread`）独占写入，绝不触碰 `CreateSubState`。
- **逐调用点等价证明表**（旧三 bool：`P=m_isCreateProcessing`, `V=Pending`, `A=Passed` → 新两状态：`CS=CreateSubState`, `HV=HostCreateValidation`）：

| 原写入点 | 旧操作 `(P, V, A)` | 新操作 `(CS, HV)` | 新状态推出的 `(P, V, A)` |
|---|---|---|---|
| `RoomManager::cleanup` | `P=0`, `(V,A)` 不变 | `CS=(preserve?Editing:Idle)`, `HV` 不变 | `(0, V, A)` — 完全等价 |
| `RoomManager::transition(Creating→Lobby)` | `P=0`, `(V,A)` 不变 | `CS=Idle`, `HV` 不变 | `(0, V, A)` — 完全等价 |
| `RoomManager::sendCreateRoomCommand` | `P=1`, `(V,A)` 不变 | `CS=Submitting`, `HV` 不变 | `(1, V, A)` — 完全等价 |
| QML `beginCreateSubmitting`（3 处） | `P=1`, `(V,A)` 不变 | `CS=Submitting`, `HV` 不变 | `(1, V, A)` — 完全等价 |
| QML `completeCreateFlow`（2 处） | `P=0`, `(V,A)` 不变 | `CS=Idle`, `HV` 不变 | `(0, V, A)` — 完全等价 |
| QML `abortCreateFlow`（7 处） | `P=0`, `(V,A)` 不变 | `CS=(Creating?Editing:Idle)`, `HV` 不变 | `(0, V, A)` — 完全等价 |
| `NetworkManager::sendCommandMessage(/host)` | `P` 不变, `V=1, A=0` | `CS` 不变, `HV=Pending` | `(P, 1, 0)` — 完全等价 |
| `NetworkManager::rollbackMismatchedRoomCreation` | `P` 不变, `V=0, A=0`（后调 `cleanup` 清 `P`） | `CS` 不变, `HV=None`（后调 `cleanup` 清 `CS`） | `(P, 0, 0)` — 完全等价 |
| `NetworkManager::dispatchValidatedHostEnterRoom` | `P` 不变, `V=0, A=0` | `CS` 不变, `HV=None` | `(P, 0, 0)` — 完全等价（`P` 保持到 QML `finishEnteringRoom`） |
| `NetworkManager::handleMessageResponse(HOST_CREATED)` | `P` 不变, `V=0, A=!empty` | `CS` 不变, `HV=(!empty?Passed:None)` | `(P, 0, !empty)` — 完全等价 |
| `NetworkManager` 10s 校验超时 | `P` 不变, `V=0, A=0` | `CS` 不变, `HV=None` | `(P, 0, 0)` — 完全等价 |
| `NetworkManager::handleMessageResponse(HOST_UNHOST)` | `P` 不变, `V=0, A=0` | `CS` 不变, `HV=None` | `(P, 0, 0)` — 完全等价 |
| `NetworkManager::handleErrorResponse(cmd=/host)` | `P` 不变, `V=0, A=0` | `CS` 不变, `HV=None` | `(P, 0, 0)` — 完全等价 |

- **对外字段对照**：`room` 命令 `creating=` 由 `isCreating() || isCreateProcessing()` 改为等价的 `isCreateActive()`；`probe` 字段 **0 变更**。

### D3c：`LaunchSubState` + 正交 `m_lastTransitionError` + `LaunchRevertPolicy`（R2 返工）
- **为什么失败必须与 `LaunchSubState` 正交**：`NetworkManager.cpp:2636`（`IPC Progress Error Reported`）会在仍处于 `Launching`（甚至 `PendingDisconnect`）时调用 `setIsLaunchFailed(true)`；若把 `Failed` 塞进 `LaunchSubState`，会覆盖掉 `PendingDisconnect` / `HandedOver`，导致后续 `Launching → InRoom` 丢失 `shouldLeave` 或在 `applyLaunchFailLocked` 中把 `Failed` 清回 `Idle`。
- **正交设计**：
  - `LaunchSubState { Idle, Launching, ReplacingSlot, HandedOver, PendingDisconnect }`（仅折叠原 4 bool，`m_stateLock` 保护，顺带消除 `NetworkManager` 跨线程无锁读竞争）；
  - `QString m_lastTransitionError`（`m_stateLock` 保护）：非空即表示 `isLaunchFailed() == true`（`setIsLaunchFailed(true, "")` 兜底填 `"Launch Failed"`），既零冗余 bool 又记录失败来源；`setIsLaunchFailed` **绝不修改** `m_launchSubState`。
- **消除字符串匹配**：`transition(...)` 与 `setIsLaunching(false, ...)` 新增显式 `LaunchRevertPolicy { ResetAll, KeepReplaceProtection }`（默认 `ResetAll`）。仅 `NetworkManager.cpp:5910`（`GAME_STATE_INROOM`）传 `KeepReplaceProtection`（日志文本保持 `"NetworkManager Revert To InRoom (GAME_STATE_INROOM)"` 以兼容 `Test-StateRefactor.ps1:387`）；其余所有 `fail()` / 回退调用点默认 `ResetAll`。
- **`ReplacingSlot` 接管确认影响分析（R2 核查）**：
  - `beginReplaceSlot()` 在基线 `e12d892` 全仓 0 调用者；若被调用，替换中 `m_launchSubState == ReplacingSlot`（`isReplacingSlot() == true`，吸收旧虚拟连接断开）。
  - `confirmGameConnection()` 将 `ReplacingSlot → HandedOver` 并立即发射 `isReplacingSlotChanged(false)`：
    - `cleanup(force=false)`（`RoomManager.cpp:402`）检查 `isLaunching() || isReplacingSlot() || hasGameConnection() || isInGame()`，因 `hasGameConnection() == true` 保护不减；
    - `virtualDisconnected()` 与 `applyLaunchFailLocked(KeepReplaceProtection)` 均检查 `HandedOver || ReplacingSlot`，保护不减；
    - `onNetworkDisconnected`（`:1688`）/`setIsLaunching`（`:2706`）/`beginReplaceSlot`（`:2732`）的 `wasReplacing` 仅用于差值发 `isReplacingSlotChanged`，因接管瞬间已发过 `false`，与 QML 绑定（`RoomComponent.qml:4919, 5018-5030, 5082`）严格同步，且避免 UI 在接管完成后仍滞留“正在替换槽位”状态。
- **三列真值表（`(RoomPhase, LaunchSubState, failed)`）**：

| 路径 / 场景 | 旧状态组合 | 新 `(RoomPhase, LaunchSubState, failed)` | `isLaunching()` | `hasGameConnection()` | `isReplacingSlot()` | `isLaunchFailed()` |
|---|---|---|---|---|---|---|
| 大厅正常空闲 | `(Lobby, all false, fail=0)` | `(Lobby, Idle, false)` | `false` | `false` | `false` | `false` |
| 非房间启动（Login/Match） | `(Lobby, launching=1, fail=0)` | `(Lobby, Launching, false)` | `true` | `false` | `false` | `false` |
| 房内点击启动 | `(Launching, launching=1, fail=0)` | `(Launching, Launching, false)` | `true` | `false` | `false` | `false` |
| 启动中 vSocket 先断 | `(Launching, launching=1, pendingDisc=1, fail=0)` | `(Launching, PendingDisconnect, false)` | `true` | `false` | `false` | `false` |
| 启动中 IPC 进度报错（`NetworkManager.cpp:2636`） | `(Launching, launching/pendingDisc=1, fail=1)` | `(Launching, Launching/PendingDisconnect, true)` | `true` | `false` | `false` | `true`（随后回退 `InRoom` 时 `PendingDisconnect` 仍触发退房且 `failed` 保持 `true`） |
| 仍在 `Launching` 相位时确认接管（`confirmGameConnection`） | `(Launching, launching=1, gameConn=1, fail=0)` | `(Launching, HandedOver, false)` | `true` | `true` | `false` | `false` |
| 槽位替换中 | `(Launching, launching=1, replacing=1, fail=0)` | `(Launching, ReplacingSlot, false)` | `true` | `false` | `true` | `false` |
| 槽位替换后确认接管（`confirmGameConnection`） | `(Launching/InRoom, gameConn=1, replacing=1→0)` | `(Launching/InRoom, HandedOver, false)`（发 `isReplacingSlotChanged(false)`） | 随 `RoomPhase` | `true` | `false` | `false` |
| 启动成功进局（`Launching → InGame`） | `(InGame, launching=0, gameConn=1, fail=0)` | `(InGame, HandedOver, false)` | `false` | `true` | `false` | `false` |
| 接管后回房（`GAME_STATE_INROOM`, `KeepReplaceProtection`） | `(InRoom, launching=0, gameConn=1, fail=0)` | `(InRoom, HandedOver, false)` | `false` | `true` | `false` | `false` |
| 启动失败回退房内（注入失败 / IPC 报错后回退） | `(InRoom, all false, fail=1)` | `(InRoom, Idle, true)` | `false` | `false` | `false` | `true` |
| 玩家中途取消 / 保护期满未接管（`ResetAll`） | `(InRoom, all false; 若 pendingDisc 则 emit disconnected)` | `(InRoom, Idle, false)`（若原为 `PendingDisconnect` 则 emit `disconnected`） | `false` | `false` | `false` | `false` |
| War3 进程异常退出（启动保护期内） | `(InRoom, all false, fail=1)` | `(InRoom, Idle, true)` | `false` | `false` | `false` | `true` |
| War3 进程异常退出（非启动期 `cleanup(true)`） | `(Lobby, all false, fail=0)` | `(Lobby, Idle, false)` | `false` | `false` | `false` | `false` |

---

## 四、受影响的日志关键字与已知残留风险

### 1. 日志关键字与 `probe` / `room` 兼容性
- **`Test-StateRefactor.ps1` 依赖的日志关键字**：`Launching -> InRoom | 来源: [NetworkManager Revert To InRoom`、`[过时指令]`、`房间解绑`、`C_S_COMMAND 长度异常: 321`、以及 `probe` / `room` 输出的所有 `key=value` 字段 **100% 保留不变**。
- **主动更新的 1 条测试语义**：`Test-StateRefactor.ps1` G1-C（因 RF-05 不再放行 `roomId=0` 的在房 `/unhost`，已在 `d1-workspace-tests.diff` 同步更新断言）。
- **新增日志**：`⛔ [Bot 指令拦截] 在房命令 ... currentRoomId==0`、`🛡 [LaunchProtect] ON/OFF`、`🏗 [RoomManager] 创建子状态变更`。

### 2. 已知残留风险（留待 Batch 4）
- RF-12 其余 5 项（`War3ProcessState`、`ServerSwitchState`、`m_deferLaunchErrors` scope guard、`ClientManager::m_isRegistering`、`AiControlManager` 7 守卫 bool）按任务边界未在本批修改，留待 Batch 4。
- `AiControlManager::handleRemoteCommand` 中的 `testmode`、`bindemail` 本批按要求先保留，待 Claude 评估后续是否纳入 `ENABLE_TEST_HOOKS`。
