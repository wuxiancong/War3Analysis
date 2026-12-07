# War3Launcher 跨线程与 QML 收尾三项（第三批）— 补丁说明与测试方案

- **分析模型**：Gemini 4 Neon (Medium)
- **分析目的**：解决 `War3Launcher` 跨线程收尾三项：(3a) 非主线程直读 `RoomManager` 槽位与 `QString` 成员；(3b) `RoomComponent.qml:0: ReferenceError: xlBanTeam is not defined` 报错根因与最小修复；(3c) 本机单人环境下 `MSG_ROOM_SETTINGS_CHANGED` 与 `MSG_ROOM_HOST_CHANGE` 的实机验证方案。
- **命名方式**：按 `war3-analysis-save.md` 规则，正文 `war3launcher-cross-thread-batch3.md`，导图 `war3launcher-cross-thread-batch3-mindmap.md`；补丁位于 `D:\Qt\workspace\War3Analysis\patches\launcher-cross-thread-batch3\`。
- **分析时间**：2026-12-07
- **红线遵守**：全程未修改 `D:\Qt\workspace\War3Launcher` 或 `D:\Qt\workspace\War3Bot` 下任何源码；两个补丁均通过 `git -C D:\Qt\workspace\War3Launcher apply --check -p2`（单打 + 叠打均 `exit=0`）。

---

## 结论置顶（Executive Summary）

| 子项 | 产出 | 核心结论 | `git apply --check -p2` |
|---|---|---|---|
| **3a** | `patches/launcher-cross-thread-batch3/3a-roomstate-reads.diff` | 选用方案 (A)：在 `RoomManager` 新增 `mutable QReadWriteLock m_stateLock`，保护 `m_gameSlots` 及全部跨线程读取的 `QString`/`QDateTime`；**零锁嵌套**（不与 `m_playerNamesMutex` 嵌套），**锁内零信号/外部调用** | ✅ `exit=0` |
| **3b** | `patches/launcher-cross-thread-batch3/3b-xlbanteam.diff` | `SequentialAnimation on xlBanPulse`（`RoomComponent.qml:12227`）作为独立子对象无权无限定访问中间父项 `heroContainer` 的 `xlBanTeam`；改为 `running: heroContainer.xlBanTeam > 0`（1 行修复），消除 `:0` 刷屏报错并恢复 XL 禁用脉冲动画 | ✅ `exit=0` |
| **3c** | 本文第 3 节测试方案 | **`MSG_ROOM_SETTINGS_CHANGED` 本机单人可直接复现**（`War3Bot` 收到 `/roomset` 会直接回发给房主本人）；**`MSG_ROOM_HOST_CHANGE` 单实例 Launcher 无法单独复现**（`SingleApplication` 硬编码无多开参数且 `War3Bot` 跳过离开的原房主），给出轻量脚本模拟房主 + 本机 Launcher 继承的最小复现路径 | — |

---

## 3a. `3a-roomstate-reads.diff` — `RoomManager` 跨线程读保护

### 1. 非主线程对 `RoomManager` getter 的全部调用清单
*(基于当前已合入 `56a0a43` 后的工作区行号)*

| 文件:行号 | 所在函数 | 运行线程 | 调用的 `RoomManager` getter |
|---|---|---|---|
| `managers/NetworkManager.cpp:1518-1519` | `executePendingServerSwitch` | `NetworkBackendThread` | `isInRoom()`, `isInGame()` |
| `managers/NetworkManager.cpp:2365, 2396, 2409` | `sendPreJoinRoom` | `NetworkBackendThread` | `roomName()`, `hostName()`, `sendPassword()` |
| `managers/NetworkManager.cpp:2642, 2668, 2673` | `sendLaunchProgress` | `NetworkBackendThread` | `isLaunching()`, `roomName()`, `hostName()` |
| `managers/NetworkManager.cpp:2730, 2761, 2767` | `sendMapLoadProgress` | `NetworkBackendThread` | `isLaunching()`, `roomName()`, `hostName()` |
| `managers/NetworkManager.cpp:2842, 2904`（经 `GameManager` 间接） | `sendHeroPickPreview` / `sendHeroPickExecuted` | `NetworkBackendThread` | `getLocalPlayerSlot()`, `effectiveMode()` |
| `managers/NetworkManager.cpp:2999, 3005, 3008` | `resolveInGameChatRecipient` | `NetworkBackendThread` / MainThread | `getGameSlots()`, `getPlayerName()`, `getPlayerSlot()` |
| `managers/NetworkManager.cpp:3039, 3061` | `sendInGameChat` | `NetworkBackendThread` | `effectiveMode()` |
| `managers/NetworkManager.cpp:5302, 5353, 5357, 5385, 5481, 5499, 5535, 5540, 5546, 5612, 5667, 5696, 5698, 5750, 5752, 5775, 5817, 5839-5840` | `handleMessageResponse` | `NetworkBackendThread` | `roomName()`, `lastRoomName()`, `joinSource()`, `myPid()`, `getPlayerName()`, `isLaunching()`, `isInRoom()`, `isInGame()` |
| `managers/NetworkManager.cpp:6016-6220` | `handleErrorResponse` | `NetworkBackendThread` | `isInRoom()`, `isInGame()`, `isLaunching()`, `isGameRunning()`, `isOnHost()`, `roomName()`, `hostName()` |
| `managers/NetworkManager.cpp:6684-6731, 7326, 7354, 7360, 7589, 7619-7620` | `handleChatCommand` | `NetworkBackendThread` | `isInRoom()`, `isInGame()`, `isLaunching()`, `roomName()`, `lastRoomName()`, `getGameSlots()` |
| `managers/NetworkManager.cpp:8066` | `onRoomStateChangedForPendingSwitch` | `NetworkBackendThread` | `isInRoom()`, `isInGame()` |
| `managers/NetworkManager.cpp:11283, 11308, 11355, 11400-11453, 11628-11631` | `isLocalOrDebugBotMode` / `currentServerShortName` / `buildUiServerLabel` / `buildBotStatusContextLines` / `buildSingleBotStatusText` / `replyBotStatusQuery` | `NetworkBackendThread` | `selectedServer()`, `isInRoom()`, `isInGame()`, `isGameRunning()`, `isLaunching()`, `isOnHost()`, `roomName()`, `hostName()`, `userName()`, `playerNames()`, `roomActiveSince()` |
| `detectors/NetworkDetector.cpp:107, 108, 151` | `detectNetworkEnvironment` | `NetworkBackendThread` | `isLaunching()`, `isInGame()` |
| `monitors/GameMonitor.cpp:269` | `onWmiProcessFinished` / 重登检查 | `GameMonitorBackendThread` | `joinSource()` |
| *(注：`IpcManager.cpp:211-214` 经 2d 后仅在 `qApp->thread()` 主线程分支内调用)* | `updateGlobalConfigToSharedMemory` | MainThread | `selectedMode()`, `roomName()`, `runtimeMode()`, `effectiveMode()` |

### 2. 方案选择：选择 (A) `mutable QReadWriteLock m_stateLock`
- **选择理由**：非主线程读点多达 60+ 处，横跨 `NetworkManager`、`NetworkDetector`、`GameMonitor` 及经 `GameManager` 间接调用的 `getLocalPlayerSlot()`；若采用方案 (B) 快照，需要在 3 个线程间同步 12 个字段并承担快照陈旧窗口，侵入面极大。方案 (A) 仅改动 `RoomManager.h`/`.cpp` 两个文件，`QReadWriteLock` 读共享、写极低频，性能开销可忽略且无陈旧读问题。
- **`getGameSlots()` 返回值确认**：`RoomManager::getGameSlots()`（`RoomManager.cpp:2062`）原本即按值返回 `QVariantList`，本次在其内部先持 `QReadLocker(&m_stateLock)` 将 `m_gameSlots` 浅拷贝（Qt 隐式共享 COW）到局部 `slotsSnapshot`，再释放读锁遍历构造 `QVariantList`。

### 3. 修改的函数与涉及第二批 setter 的写点清单
- `managers/RoomManager.h`：
  - 新增 `#include <QReadWriteLock>` 与 `mutable QReadWriteLock m_stateLock;`
  - 读锁 getter：`selectedServer()`、`selectedMode()`、`runtimeMode()`、`sendPassword()`、`roomName()`、`hostName()`、`userName()`、`roomActiveSince()`
- `managers/RoomManager.cpp`：
  - 读锁 getter：`effectiveMode()`、`lastRoomName()`、`getPlayerSlot()`、`getLocalPlayerSlot()`、`getGameSlots()`
  - 写点加 `QWriteLocker(&m_stateLock)`：
    - 非第二批函数：`cleanup()`、`requestPreJoin()`、`handlePlayerSlotInfo()`、`setHostName()`、`clearRuntimeMode()`、`setSelectedServer()`、`createGameRoom()`、`updateGameRoomSettings()`
    - **第二批已改过但必须补写锁的 setter（单独列出）**：`updateHostByPid()`、`confirmGameConnection()`、`setIsInRoom()`、`setSendPassword()`、`setRoomName()`、`setUserName()`、`setGameMode()`、`setSelectedMode()`（仅在原有赋值语句外包 4 行短时 `QWriteLocker` 作用域，未改动第二批加入的 `QueuedConnection` 入口守卫）

### 4. 锁嵌套与死锁论证（逐项核查）
- **与第二批 `m_playerNamesMutex` 零嵌套**：
  - `cleanup()`：先 `{ QWriteLocker(&m_stateLock); ... }` 释放后，再 `{ QMutexLocker(&m_playerNamesMutex); m_playerNames.clear(); }`。
  - `requestPreJoin()`：先 `{ QWriteLocker(&m_stateLock); m_gameSlots.clear(); }` 释放后，再锁 `m_playerNamesMutex`。
  - `handlePlayerSlotInfo()`：循环内解析到局部 `QVector<GameSlot> parsedSlots` 并调 `getPlayerName()`（只锁 `m_playerNamesMutex`），**循环结束后**才 `{ QWriteLocker(&m_stateLock); m_gameSlots = parsedSlots; }`。
  - `getLocalPlayerSlot()`：先 `{ QReadLocker(&m_stateLock); rawUserName = m_userName; slotsSnapshot = m_gameSlots; }` 释放后，再调 `GlobalConfig::userName()`（锁 `m_configLock`）和 `getPlayerName()`（锁 `m_playerNamesMutex`）。
- **锁内零信号 / 零外部调用**：所有 16 个写点均严格使用最小代码块 `{ QWriteLocker locker(&m_stateLock); m_xxx = ...; }`，**释放锁之后**才执行 `emit *Changed(...)`、`updateOnHostStatus()`、`SettingsManager::setSelectedServer()`、`IpcManager::updateGlobalConfigToSharedMemory()` 或 `NetworkManager::*`。不会发生直连槽回调 getter 引发同线程写→读死锁。

- **新增 `BlockingQueuedConnection`**：无。
- **`git apply --check -p2`**：✅ `exit=0`。
- **Claude 实机测试场景**：建房/进房/频繁切换槽位时在局内发 `/bot`、`/bots`、聊天与选人预览，退出房间清理后立即再建房，确认无崩溃、无死锁、日志零 Qt 线程告警。

---

## 3b. `3b-xlbanteam.diff` — `RoomComponent.qml:0: ReferenceError: xlBanTeam is not defined`

### 1. 作用域与报错根因定位
- `xlBanTeam` 定义在 `components/RoomComponent.qml:12203`，属于 `Rectangle { id: heroContainer }`（`L12157-12158`）；`heroContainer` 并不是组件/delegate 的根对象（delegate 根对象是外层的 `heroDelegate`）。
- 全部引用点核查：
  - `L12227`：**`SequentialAnimation on xlBanPulse { running: xlBanTeam > 0 ... }`** — **报错真凶**。`SequentialAnimation` 是独立的子 `QObject`（`QQmlPropertyValueSource`），在 Qt 5.15 QML 作用域链中，子对象的无限定标识符只查自身 → `heroDelegate`（delegate 根）→ 外层组件，**不会查找中间父对象 `heroContainer`**，导致运行时抛出 `ReferenceError: xlBanTeam is not defined`，且因是属性动画值源绑定，QML 引擎报告行号 `:0`。
  - `L12243`（`heroContainer.opacity`）、`L12280-12281`（`heroContainer.border.width` / `border.color`，grouped property 作用域即 `heroContainer`）：作用域正确。
  - `L12298`（子项 `Image { id: heroImg }` 的 `opacity`）：已正确使用 `heroContainer.xlBanTeam` 与 `heroContainer.xlBanPulse`。
- **同组属性顺查**：
  - `isXlBanPending`（`L12219`）：仅在 `heroContainer` 的 `border.width`/`border.color`（`L12280-12281`）引用，无子对象无限定引用。
  - `xlBanPulse`（`L12225`）：在 `heroContainer` 的 `opacity`/`border.color` 引用，在 `heroImg`（`L12298`）已限定为 `heroContainer.xlBanPulse`，无作用域问题。
  - 同级 `sdLocalCandidatePulse`（`L12346`）已正确写成 `running: sdLocalCandidatePulse.visible`。

### 2. 最小修复与行为变化说明
- **补丁改动**（`components/RoomComponent.qml:12227`，1 行）：
  ```diff
   property real xlBanPulse: 1.0
   SequentialAnimation on xlBanPulse {
  -    running: xlBanTeam > 0
  +    running: heroContainer.xlBanTeam > 0
       loops: Animation.Infinite
  ```
- **修复前后表现变化**：
  - **非 XL 模式（AP/RD/CM/SD/NM/AR）**：`heroContainer.xlBanTeam` 恒为 `0`，`running` 仍为 `false`，**显示效果完全不变**，但选人界面打开时 110+ 个英雄 delegate 不再刷屏报 `ReferenceError: xlBanTeam is not defined`。
  - **XL 模式**：修复前由于 `ReferenceError`，`running` 始终停留在默认值 `false`，`xlBanPulse` 固定为 `1.0`（静态红框，脉冲动画从未真正运行）；修复后被 XL Ban 掉的英雄（`xlBanTeam === 1` 或 `2`）会按原设计以 420ms 周期在 `0.28 ~ 1.0` 之间呼吸脉冲闪烁。

- **`git apply --check -p2`**：✅ `exit=0`。
- **Claude 实机测试场景**：开启 `EnableCustomDebug=true` 进入选人阶段（AP 与 XL 模式），确认 `logs/War3launcher.log` 中 `ReferenceError: xlBanTeam is not defined` 彻底归零；XL 模式 Ban 英雄时红色呼吸边框正常闪烁。

---

## 3c. `MSG_ROOM_SETTINGS_CHANGED` 与 `MSG_ROOM_HOST_CHANGE` 本地测试方案

### 场景 1：`MSG_ROOM_SETTINGS_CHANGED` — ✅ 本机单人可直接复现（无需第二名真人）

- **War3Bot 源码依据**（`D:\Qt\workspace\War3Bot\src\botmanager.cpp:2485-2572`）：
  - 房主在房间等待阶段（`!bot->isUnderway()` 且状态非 `Starting`/`Started`/`Loading`）发送 `/roomset <模式> <新房名>[|<密码>]`；
  - `L2560-2570`：`War3Bot` 收集 `memberIds = bot->client->getClientIdsInRoom()`，并**强制保证包含发起 `/roomset` 的房主 `clientId` 本人**（`if (!memberIds.contains(clientId)) memberIds.append(clientId);`），随即向所有 `memberIds` 发送 `S_C_MESSAGE`（`MSG_ROOM_SETTINGS_CHANGED`，`msgData = hasPassword ? 1 : 0`，`tag = "ROOM:<base64url(finalGameName)>"`）。
- **可执行测试步骤**：
  1. 启动本地 `bnetd` → `War3Bot` → `War3Launcher`（确保 `DebugConfig.ini` 已开 `EnableCustomDebug=true`、`EnableFileLogging=true`）。
  2. 建房并停留在房间大厅（不要点「开始游戏」，可用手动建房或 RemoteControl `start hold`）。
  3. 触发 `/roomset`（二选一）：
     - **方式 A（推荐，走完整 UI 路径）**：点击房间页「编辑房间设置」弹窗，修改房名（如 `RenameTest`）、切换模式（如 `AP83` → `RD83`）并设置/清空密码，点保存（触发 `RoomManager::updateGameRoomSettings` → 发送 `/roomset RD83 RenameTest|123`）。
     - **方式 B（RemoteControl 快捷）**：向 `127.0.0.1:6120` 发 `chat /roomset RD83 RenameTest|123`，再发 `chat /roomset AP83 RenameTest2|`（测试有密码 → 清空密码）。
- **预期日志关键字**：
  - `War3Bot` 日志：`♻ [/roomset] 房主 <user> 热更新房间: [...] -> [[RD83] RenameTest] | 模式=RD83 | 密码=有`
  - `War3Launcher` `logs/tcp_recv.log` / `logs/room_info.log`：
    - `♻ [TCP] 收到房间设置热更新 (MSG_ROOM_SETTINGS_CHANGED)`
    - `🕹 [RoomManager] 游戏模式变更为: RD`
    - `🏠 [RoomManager] 房名变更: ... -> [RD83] RenameTest`
  - `logs/War3launcher.log`：零跨线程 Qt 警告；房间 UI 标题/模式/密码图标实时刷新。

---

### 场景 2：`MSG_ROOM_HOST_CHANGE` — ❌ 单实例 Launcher + RemoteControl 无法直接复现（给出原因与脚本绕过方案）

- **War3Bot 源码依据**：
  - `D:\Qt\workspace\War3Bot\src\client.cpp:2755-2796`：原房主在 `!m_gameStarted` 时离开，`Client` 遍历 `m_players`（仅含真人玩家，不含 `/comp` 电脑槽位）寻找 `pid != m_botPid && pid != pidToRemove && !name.isEmpty()` 的继承人 `heirPid`，交换槽位后 `emit roomHostChanged(heirPid)`。
  - `D:\Qt\workspace\War3Bot\src\botmanager.cpp:3434-3447`：`onBotRoomHostChanged` 遍历 `players` 下发 `MSG_ROOM_HOST_CHANGE`，但**显式跳过离开的原房主**（`if (targetClientId == oldClientId) continue;`）。因此必须有**第二名仍在房间的真人客户端**才能收到 `MSG_ROOM_HOST_CHANGE`。
- **为何本机无法直接双开 Launcher**：
  - `main.cpp:934, 997` 硬编码 `SingleApplication(argc, argv, "CCBattlePlatform")`，`SingleApplication.cpp` 无任何多开/自定义管道名参数，第二个 `War3Launcher.exe` 启动后直接退出；
  - RemoteControl 现有命令（`swap`、`start hold`、`/host`、`/comp` 等）都只操作当前单个账号，无法产生第二个真人 `clientId`。
- **不改源码的本机最小复现路径（供 Claude 后续如需补测时使用）**：
  - **路径 A（轻量脚本伪造第一名房主，本机 Launcher 作为继承人）**：
    1. 用 50 行 Python 脚本连接本地 `War3Bot`（`127.0.0.1:6116`），以 `TestUser02`（独立 `clientId`）完成注册 → 发 `/host AP83 HostTransferTest` 建房 → 按 W3GS 加入房间占据房主位（PID 1）；
    2. 本机 `War3Launcher`（`TestUser01`）在房间列表点击加入 `[AP83] HostTransferTest`，成为第二名真人玩家；
    3. Python 脚本发 `/leave` 或断开 W3GS TCP 连接 → `War3Bot` 触发 `client.cpp:2796 emit roomHostChanged(heirPid)`，向 `TestUser01`（本机 Launcher）下发 `MSG_ROOM_HOST_CHANGE`。
  - **路径 B（双机 / 虚拟机）**：在另一台机器或 VM 启动第二个 `War3Launcher`（登录 `TestUser02`）建房，本机 Launcher 加入后对方退房。
- **预期日志关键字**（任一路径触发成功后）：
  - `War3Bot` 日志：`🔗 [映射房主] 房主已改变 -> 房间: [AP83] HostTransferTest | 旧房主: TestUser02 | 新房主: TestUser01`
  - `War3Launcher` `logs/tcp_recv.log` / `logs/room_host.log`：
    - `📣 [TCP] 收到房主变更广播 (MSG_ROOM_HOST_CHANGE)`
    - `📢 [RoomManager] 管理权限变更 (isOnHost): FALSE -> TRUE | 来源: [NetworkManager Room Host Change From Dll]`
    - `✅ 房主状态变更完毕，派发 roomHostChanged 信号`
  - `logs/War3launcher.log`：零跨线程 Qt 警告；UI 出现房主控制按钮（开始游戏/踢人/修改设置）。
