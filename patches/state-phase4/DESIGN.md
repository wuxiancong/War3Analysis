# 状态重构阶段 4 设计文档（4A 同房重开排查与修复 + 4B E-26 `m_lastRoomName` 收尾）

> 对应任务：`D:\Qt\workspace\War3Analysis\tasks\gemini-state-phase4.md`
> 基线：`War3Launcher 91cf31d`（`state-phase3`）、`War3Bot ebd666c`（`state-phase3`）

---

## 一、4A：启动中杀掉 war3 后同房间再次 `/start` 排查与根因分析

### 1.1 正常启动时 `war3.exe` 找到并加入机器人房间的完整链路

1. **房主发起 `/start` → Bot 下发启动准入**：
   - `War3Bot/src/client.cpp:8383` (`Client::onClientStartGame`) → `checkStartCondition()` (`:6710`) → `executeStartSequence()` (`:4558`)。
   - `executeStartSequence()` 调用 `setIsLaunching(true)` (`:4566`，开启 120s 启动保护计时器 `startProtectionTick`，`:4655`)，向 `joinSource == Launcher` 玩家发送 `S_C_START_WAR3`（`mode=1`，`:4616`），再调用 `setGameState(GAME_STATE_STARTING)` (`:4624`) 并发射 `gameStarting` (`:4625`)。
2. **Launcher 拉起并注入 `war3.exe`**：
   - `War3Launcher/managers/RoomManager.cpp:3406` (`RoomManager::startWar3`) → `setIsLaunching(true, "Start War3 Success")`（相位 `InRoom -> Launching`）、`IpcManager::lockLaunchPlayerList(playerList)` (`:3417`)、`IpcManager::updateGlobalConfigToSharedMemory("Start War3")` (`:3424`) → 发射 `startWar3Received`。
   - `components/RoomComponent.qml:2133` (`onStartWar3Received`) → `MainUIFunction::launchGame(MainUIFunction::Room)` → `validateAndLaunchGame` (`functions/MainUIFunction.cpp:234`，校验战网网关并调用 `IpcManager::syncBnetServerIp()` 写入 `SharedData::bnet_server_ip`) → `CreateProcessW(CREATE_SUSPENDED)` + 注入 `load.dll` / `hook.dll`。
3. **`hook.dll` 自动登录战网并按战网列表自动进房**：
   - 主菜单自动登录：`hooker/war3hook_ui.cpp:161-254` (`doSomeThingsBeforeCallGameMainMenuUIInitFrames`) 上报 `LSC_STARTING_AUTO_LOGIN (303)`，返回 `2` 跳转至 `g_battleNetLoginStart` (`war3hook_ui.cpp:124`)。
   - 静默连接弹窗：`hooker/war3hook_ui.cpp:3853-3876` (`modifyGameConnectDialogVtableRenderAddress`) 置虚表渲染为 `ret4`，上报 `LSC_MODIFY_CONNECT_DIALOG_RENDER_ADDRESS_TO_RET4 (305)`。
   - 战网 TCP 连接放行：`war3.exe` 调用 `ws2_32!connect(<bnet_server_ip>:6112)` → `hooker/war3hook_net.cpp:370-402` 命中 `g_pSharedData->bnet_server_ip` 放行并开启自动刷新 → `bnetd` 接受连接并下发 `IX86ver1.mpq` → `war3hook_process.cpp:192` 上报 `306/307` → 完成战网 SRP3 登录（`308-318`）。
   - 战网大厅自动进自定义游戏并匹配房名：`hooker/war3hook_lobby.cpp:1341` (`NewsInformation`，`319`) 读取共享内存 `roomName` (`320`) → `EnterCustomGame` (`321`) → `SID_GETADVLISTEX (0x09)` (`325`) 从 `bnetd` 房间列表查到目标房间（`hooker/war3hook_lobby.cpp:2361`，`326`）→ 自动填充房名并点击加入（`327-328`）。
   - 房间主机 TCP 重定向与 W3GS 接管：`war3.exe` 连接列表返回的 `127.0.0.1:<botPort>` → `hooker/war3hook_net.cpp:405-450` 读取共享内存 `enable_connect_redirect` / `redirect_ip` / `redirect_port` 重定向至 Bot 端点（如 `172.16.0.4:<botPort>`）→ 发送 W3GS `0x1E` (`W3GS_REQJOIN`) → Bot 识别真实魔兽连入完成 `[槽位接管]`，下发 `W3GS_SLOTINFOJOIN (0x04)`（`329`）→ 进入倒计时与加载。

---

### 1.2 证伪「Bot 启动后从战网列表下架」推测（代码 + 日志 + 实机复现三重证据）

任务文档中的推测为「机器人房间进入启动态后已从战网游戏列表下架，新 war3 找不到房间」。经核查代码、完整日志与实机复现，**该推测被推翻**：

1. **代码证据（Bot 从未在启动阶段向 bnetd 下架房间）**：
   - `War3Bot/src/client.cpp` 中 `sendPacket(SID_STARTADVEX3, ...)` 仅在两处有效调用：`createGame()`（`:4854`，建房上架）与 `resetGame()`（`:4251`，重置房间）；`startGame()` 中的 `:4504` 已注释。
   - `executeStartSequence()`（`client.cpp:4558-4627`）全程不发送任何战网下架或关房包。
2. **日志证据（`bnetd.log` 中 `Dec 07 16:43:33–16:45:40` 房间一直保持 `open (2)`）**：
   - 此前看到的 `conn [820] GAMELISTREPLY sent 0 of 0 games` 来自 `bnetd.log:289187`（**`Nov 27 16:43:37`**，同一追加日志文件中 10 天前的记录）。
   - `Dec 07` 当天 TestUser01 的战网连接为 `conn [720]`、TestBot03 为 `conn [728]`。`bnetd.log:2739921–2740037` 及 `16:44:37–16:45:40` 明确记录：
     - `Dec 07 16:43:33`: `game_create: game "[AP83] P3_killlaunch" ... 最终内部状态: 2`
     - `Dec 07 16:43:40 [720]`、`16:43:43 [728]`、`16:44:37 [720]`、`16:44:40 [720]`、`16:44:49 [728]`：均返回 `Name="[AP83] P3_killlaunch", Status=2, 最终状态: 0x0004`、`GAMELISTREPLY sent 1 of 1 games`。
     - `Dec 07 16:45:40`: `gamelist_check_voidgame: 房间 "[AP83] P3_killlaunch" 仍有连接引用，ref=1, 状态=open (2), 空闲=127秒`。
   - `D:\var\log\war3bot\war3bot.log:2238`（`16:43:37.025`，首次 `/start` 后）同样确认战网列表返回 `状态:0x4(公开(OPEN)) | 名称: [AP83] P3_killlaunch`。
3. **16:43:51 `P3_killlaunch` 二次启动实际卡死点**：
   - 对比成功局（`16:41:03` `P3_killingame`、`16:50:40` `P3_killingame`）与失败局（`16:43:51` `P3_killlaunch` PID 9516）：
     - `16:43:51.728`：`War3Hook.log:18960` 命中 `MainMenu` 自动登录 → 上报 `Code:303` (`Return 2`)。
     - `16:43:51.733`：`War3Hook.log:18972` `GameConnectDialog` 执行 `Mode A ret4` → 上报 `Code:305`。
     - `16:43:51.739`：`global_const_string.log:61301` 捕获 `"Initiating connection to Battle.net..."`。
     - **此后 PID 9516 从未调用过 `ws2_32!connect()`**（16:43:48–16:45:40 期间 `Ws2_32hook_Connect_*.log` 为 0 个，`bnetd.log` 中 0 条 `sd_accept`）。即 PID 9516 是在连接 `bnetd` 之前的 `GameConnectDialog` 阶段就偶发卡住，根本没有走到查列表或连 Bot 的步骤。
4. **实机复现证实（2026-12-07 17:21:23–17:21:50，`[AP83] p4_repro`）**：
   - 使用相同 RemoteControl 序列：`host p4_repro` → `startgame` → `war3` PID 6748 起后 `killgame` → 等待 2s → 再次 `startgame`。
   - 结果：二次拉起的 `war3` 在 4 秒内正常登录 `bnetd`、从列表找到 `[AP83] p4_repro`、发送 W3GS `0x1E` 完成槽位接管（`17:21:33.067` `SlotJoin`），随后进入加载与对局（`17:21:49.242` `Launching -> InGame`，`room` 返回 `inGame=1`）。
5. **旧版本对比（`War3Bot 0ef17bf`，阶段 2 之前）**：
   - 经 `git show 0ef17bf:src/client.cpp` 核对，`executeStartSequence()`、`setIsLaunching()`、`onClientStartGame()` 的实现与当前基线 `ebd666c` 完全一致；二次 `/start` 的行为限制为原有限制，并非阶段 1–3 重构引入。

---

### 1.3 二次 `/start` 真实暴露的 4 项状态机缺陷与修复方案

虽然 `bnetd` 未下架房间，但在「启动中杀 war3 → 同房再次 `/start`」路径上，代码审查暴露出以下 4 个**真实且可确定性触发的缺陷**：

| 编号 | 模块与位置 | 缺陷描述 | 修复方案 |
|---|---|---|---|
| **4A-1** | `War3Bot/src/client.cpp:4566, 4634-4661` | 二次 `/start` 时 `m_isLaunching` 已为 `true`，`setIsLaunching(true)` 直接 `return`，`startProtectionTick()` 也因定时器活跃而跳过，导致 **120s 启动保护倒计时未刷新**（若玩家在保护第 110s 重开，10s 后即被超时踢回）。 | 新增 `Client::restartProtectionTick(const QString &startFrom)`；在 `executeStartSequence()` 中，若 `m_isLaunching` 已为 `true`，主动刷新 `m_protectionRemaining = m_configProtectionTime` 并重启 `m_protectionTickTimer`，给重开完整 120s 窗口。 |
| **4A-2** | `War3Bot/src/client.cpp:4611-4621` | **多人房安全隐患**：二次 `/start` 时，`executeStartSequence()` 对所有 `joinSource == Launcher` 玩家一律下发 `mode = 1`（需拉起魔兽），即使部分队友已经完成槽位接管（`playerData.isRealConnection == true`），会导致已进房队友的 Launcher 再次收到 `mode = 1` 触发重复拉起逻辑。 | 在 `executeStartSequence()` 中区分 `playerData.isRealConnection`：仅对 `!playerData.isRealConnection` 的 Launcher 玩家下发 `mode = 1`；对已接管的 Launcher 玩家（`isRealConnection == true`）下发 `mode = 2`（直接放行）。 |
| **4A-3** | `War3Bot/src/client.cpp:4624-4625` | 二次 `/start` 时 `m_gameState` 已是 `GAME_STATE_STARTING`，仍重复调用 `setGameState(GAME_STATE_STARTING)` 与 `emit gameStarting(...)`，产生无意义的 `正在开始 -> 正在开始`、`Starting -> Starting` 广播，且可能干扰多人房已就绪成员。 | 仅在 `m_gameState != GAME_STATE_STARTING` 时调用 `setGameState(GAME_STATE_STARTING)` 并 `emit gameStarting(...)`；待拉起玩家已通过定向 `S_C_START_WAR3 (mode=1)` 通知 Launcher 进入 `Launching`。 |
| **4A-4** | `War3Launcher/managers/IpcManager.{h,cpp}` + `ClientManager.cpp:1310` + `RoomManager.cpp` | `killgame` 杀掉 war3 #1 时触发 `IpcManager::resetIpc()`（`IpcManager.cpp:179`），`memset(m_pSharedData, 0, sizeof(SharedData))` 会清零 `enable_connect_redirect` / `redirect_ip` / `redirect_ip_dword` / `redirect_port`。二次 `startgame` 时 `updateGlobalConfigToSharedMemory()` 未恢复重定向端点，完全依赖 `ClientManager` 3 秒一次的 `SID_GETADVLISTEX` 轮询碰巧先到；若轮询未到或战网短暂重连，新 war3 连 `127.0.0.1:<botPort>` 将不会重定向到真实 Bot IP。 | 在 `IpcManager` 中缓存重定向端点（`setConnectRedirect(bool, QString, quint16)` / `clearConnectRedirect()`），`ClientManager.cpp:1310` 改调 `setConnectRedirect`；`updateGlobalConfigToSharedMemory()` 自动将缓存回写至 `m_pSharedData`；`RoomManager::cleanup()` 离房时调用 `clearConnectRedirect()`。 |

> **多人场景与现有场景回归分析**：
> - 多人房中仅一人 war3 退出、其他人已接管：未接管者收到 `mode = 1` 重新拉起并获得刷新后的 120s 保护；已接管者收到 `mode = 2` 不被二次拉起、不破坏 `m_gameConnection`；全员接管后正常触发 `startGame()`。
> - 正常首次启动：`m_isLaunching` 为 `false`、`m_gameState != GAME_STATE_STARTING`，路径与原逻辑完全等价。
> - 对局中杀 war3 / 启动中离房：不触碰 `handleWar3ProcessExited` 与 `cleanup` 相位逻辑，完全保持阶段 3 验收行为。

---

## 二、4B：E-26 `RoomManager::m_lastRoomName` 残留审计与清理方案

### 2.1 `m_lastRoomName` 当前全部读写点清单

| 位置 | 读/写 | 当前用途 | 评估与处理 |
|---|---|---|---|
| `RoomManager.h:594` / `:392` | 定义 / getter | 成员 `m_lastRoomName` 与 `lastRoomName()` | 保留，供建房过渡期使用 |
| `RoomManager.cpp:3280` | **写** | `createGameRoom()` 写入 `[MODE] roomName` | **必要**（`/host` 到服务端确认 `MSG_HOST_CREATED_GAME` 期间的过渡期房名） |
| `RoomManager.cpp:3361` | **写** | `syncConfirmedRoomSettings()` 同步改名后的权威房名 | **必要**（在房热改设置同步） |
| `RoomManager.cpp:408, 514` | **读** | `cleanup()` 中用于 `emit clearGameState(roomToClear / lastRoomToClear)`（N-4） | **保留读取**；但必须在写锁段内**随后清零 `m_lastRoomName.clear()`**（此前漏清，即 E-26 根因） |
| `RoomManager.cpp:3270` | **读** | `createGameRoom()` 建新房前清理旧 `m_lastRoomName` 状态映射 | 保留（兜底安全） |
| `NetworkManager.cpp:5436` | **读** | `MSG_HOST_CREATED_GAME` 中 `serverRoomName` 与 `roomName` 均空时兜底 | **必要**（建房确认过渡期） |
| `NetworkManager.cpp:5780` | **读** | `MSG_GAME_STATE_CHANGE` 中 `tagRoomName` 与 `roomName` 均空时兜底 | `cleanup()` 清零后大厅期自然为空，保留给建房/旧端兜底 |
| `NetworkManager.cpp:5834` | **读** | `MSG_GAME_STATE_CHANGE` 中 `isTargetingMyRoom` 判定 | **需改造（4B.3）**：当 `packetRoomId != 0 && currentRoomId != 0` 时直接以 `packetRoomId == currentRoomId` 判定，不再按房名匹配；仅在任一 `roomId == 0` 时回退房名匹配，且仅在 `isCreating()` 时回退 `lastRoomName()` |
| `NetworkManager.cpp:6916` | **读** | `handleChatCommand()` 构造 `/leave` 等指令时的 `roomName` | **需改造（4B.2）**：仅当 `RoomManager::isCreating()` 时才回退 `lastRoomName()`（支持建房中 `/unhost`）；离房/大厅期 `m_lastRoomName` 已清零且不再回退，`/leave` 不再携带陈旧房名 |
| `NetworkManager.cpp:7541, 7586, 7641` | **读** | `/host` 拦截与状态自愈日志/清理 | 保留，`cleanup()` 清零后在大厅期自然为空 |

### 2.2 补丁拆分规划

遵守任务规则（`NetworkManager.cpp` 工作区已有用户未提交的 3 处 `setIniCodec`，必须把对它的改动拆成独立补丁且不带入用户改动）：

1. **`4a/4a-bot-relaunch-protection.diff`**（`War3Bot`：`src/client.h`, `src/client.cpp`）— 4A Bot 侧：重开刷新 120s 保护、已接管队友下发 `mode=2`、避免重复 `STARTING -> STARTING` 广播。
2. **`4b/4b-launcher-relaunch-redirect-cache.diff`**（`War3Launcher`：`managers/IpcManager.h`, `managers/IpcManager.cpp`, `managers/ClientManager.cpp`, `managers/RoomManager.cpp`）— 4A Launcher 侧：`IpcManager` 缓存连接重定向端点并在 `updateGlobalConfigToSharedMemory` 回写，离房 `cleanup` 清缓存。
3. **`4c/4c-launcher-e26-roommanager.diff`**（`War3Launcher`：`managers/RoomManager.cpp`）— 4B E-26：`cleanup()` 在捕获 `lastRoomToClear` 后清零 `m_lastRoomName`。
4. **`4d/4d-launcher-e26-networkmanager.diff`**（`War3Launcher`：`managers/NetworkManager.cpp`）— 4B E-26：`isTargetingMyRoom` 优先按 `roomId` 匹配（仅 `roomId == 0` 时房名兜底），`handleChatCommand` 仅在 `isCreating()` 时回退 `lastRoomName()`。
