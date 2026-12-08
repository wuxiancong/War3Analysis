# 状态重构阶段 3 补丁包（Launcher `RoomPhase` 状态机 + 阶段 1/2 遗留项）

> 对应任务文档：`D:\Qt\workspace\War3Analysis\tasks\gemini-state-phase3.md`
> 详细设计文档：[DESIGN.md](file:///D:/Qt/workspace/War3Analysis/patches/state-phase3/DESIGN.md)

## 1. 基线与工作区说明

| 仓库 | 基线提交 | 基线分支 | 说明 |
|---|---|---|---|
| `D:\Qt\workspace\War3Bot` | `2d3bc40` | `state-phase2` | 工作区干净，未直接修改源仓库 |
| `D:\Qt\workspace\War3Launcher` | `8bc82ae` | `axe-jungle-double-pull-hold` | 工作区已有用户未提交改动（含 `NetworkManager.cpp` 3 处 `setIniCodec`、`Protocol.h`、`MainUIFunction.cpp`、`hooker/*` 等），**所有补丁均严格避开且不包含这些改动** |

---

## 2. 补丁清单与应用顺序（统一 `-p1`）

### War3Bot（1 个补丁）

1. **`3a/3a-bot-leftovers.diff`**（`src/botmanager.cpp`, `src/client.cpp`）
   - **N-5**：`src/botmanager.cpp` 两处 `ERR_NOT_ROOM_HOST` 响应补齐 `memberBot->currentRoomId()` / `bot->currentRoomId()`。
   - **`Client::resetGame` 跳过房主继承**：`src/client.cpp` 在 `socket->disconnectFromHost()` 前执行 `socket->disconnect(this)`，阻断同线程同步触发 `onPlayerDisconnected → handlePlayerLeave` 导致的无意义房主继承与错误事件广播。

应用命令：
```powershell
git -C D:\Qt\workspace\War3Bot apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-phase3\3a\3a-bot-leftovers.diff
git -C D:\Qt\workspace\War3Bot apply -p1 D:\Qt\workspace\War3Analysis\patches\state-phase3\3a\3a-bot-leftovers.diff
```

### War3Launcher（按序叠加 3 个补丁）

1. **`3b/3b-launcher-r4-n4.diff`**（`managers/RoomManager.h`, `managers/RoomManager.cpp`）
   - **R-4**：`setCurrentRoomId` 增加 `bool retireOld = true`；`requestPreJoin` 在房主自进刚建房间（`currentRoomId() != 0 && hostName == userName && (isCreating || isCreateProcessing)`）时保留当前 `roomId`，否则仅清 `0` 且 `retireOld = false`，避免误退役新房 `roomId` 导致 70ms 窗口丢包。
   - **N-4**：`RoomManager::cleanup()` 主动发射 `clearGameState(roomToClear)` 并补清不同的 `m_lastRoomName`，不再依赖可能被退役 `roomId` 过滤的离房回执。

2. **`3c/3c-launcher-room-phase.diff`**（`managers/RoomManager.h`, `managers/RoomManager.cpp`, `managers/NetworkManager.cpp`, `managers/AiControlManager.cpp`）
   - **核心状态机**：新增 `RoomManager::RoomPhase`（`Lobby / Creating / Joining / InRoom / Launching / InGame`）、`Q_ENUM(RoomPhase)`、`Q_PROPERTY(RoomPhase phase READ phase NOTIFY phaseChanged)`、`phaseToString()`、`isAllowedTransition()`、`phase()`、`transition(RoomPhase, QString)`。
   - **唯一真相源**：移除 `m_isCreating` / `m_isJoining` / `m_isInRoom` / `m_isInGame` 四个独立布尔字段（源码残留为 `0`），改为由 `phase()` 实时派生；`transition()` 内部由 `m_stateLock` 保护写操作、跨线程自动 `Qt::QueuedConnection` 投递至 `RoomManager` 线程、非法迁移拦截并记入 `room_phase` 树状日志、绝不持锁发信号。
   - **意图方法与 C++ 侧迁移**：新增 7 个 `Q_INVOKABLE` 意图方法（`beginCreateRoom` / `cancelCreateRoom` / `requestStartLaunch` / `notifyLaunchStopped` / `notifyEnteredGame` / `notifyExitedGame` / `confirmEnteredRoom`）；`NetworkManager::handleGameStateChange`（`INROOM / STARTING / LOADING / STARTED`）与 `AiControlManager.cpp` 改走 `transition()` / `cleanup(true)`。
   - **过渡兼容**：`3c` 暂时保留 5 个相位 `Q_PROPERTY` 的 `WRITE setIs*`（内部全部转发至 `transition()`），确保单独应用 `3b + 3c` 亦可独立编译通过（且无需改动含用户未提交修改的 `MainUIFunction.cpp`）。

3. **`3d/3d-launcher-qml-intents.diff`**（`managers/RoomManager.h`, `components/RoomComponent.qml`）
   - **只读化**：移除 `RoomManager.h` 中 `isInGame / isInRoom / isJoining / isCreating / isLaunching` 5 个 `Q_PROPERTY` 的 `WRITE` 声明，使 QML 无法再直接赋值。
   - **QML 意图化与瘦身**：将 `components/RoomComponent.qml` 中全部 28 处直接写相位属性或调用 `setIs*` 替换为对应的意图方法（剩余直接写为 `0`）；`cleanupRoomUIState()` 不再手动覆写任何业务/阶段属性，只调用 `RoomManager.cleanup(force)` 并清理 QML 侧草稿与本地 UI 状态。

应用命令：
```powershell
git -C D:\Qt\workspace\War3Launcher apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-phase3\3b\3b-launcher-r4-n4.diff
git -C D:\Qt\workspace\War3Launcher apply -p1 D:\Qt\workspace\War3Analysis\patches\state-phase3\3b\3b-launcher-r4-n4.diff

git -C D:\Qt\workspace\War3Launcher apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-phase3\3c\3c-launcher-room-phase.diff
git -C D:\Qt\workspace\War3Launcher apply -p1 D:\Qt\workspace\War3Analysis\patches\state-phase3\3c\3c-launcher-room-phase.diff

git -C D:\Qt\workspace\War3Launcher apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-phase3\3d\3d-launcher-qml-intents.diff
git -C D:\Qt\workspace\War3Launcher apply -p1 D:\Qt\workspace\War3Analysis\patches\state-phase3\3d\3d-launcher-qml-intents.diff
```

---

## 3. 自检验证结果

在独立临时目录中按序执行 `git apply --check -p1` 与 `git apply -p1`：

```text
3a_check=0
3a_apply=0
3b\3b-launcher-r4-n4.diff check=0 apply=0
3c\3c-launcher-room-phase.diff check=0 apply=0
3d\3d-launcher-qml-intents.diff check=0 apply=0
bot_dirty=0
```

静态检查确认：
- `3c` 后 `RoomManager.h` / `RoomManager.cpp` 中 `\bm_is(Creating|Joining|InRoom|InGame)\b` 残留数 = **0**。
- `3d` 后 `War3Launcher` 全部 `.qml` 中直接写 `RoomManager.(isCreating|isJoining|isInRoom|isLaunching|isInGame) =` 或调用 `RoomManager.setIs*` 残留数 = **0**。

---

## 4. 兼容性说明

- **RC 命令与 `Test-RoomFlow.ps1` 兼容**：`AiControlManager.cpp` 中的所有 RC 命令接口、JSON 字段名与语义保持不变，仅将内部对 `setIsCreating` / `setIsInRoom` 的写入切换为 `RoomManager::transition(...)` / `cleanup(true)`；`isCreating / isJoining / isInRoom / isLaunching / isInGame` 仍作为 Q_PROPERTY 暴露给 QML 与状态查询。
- **MSVC + MinGW 双编译器兼容**：全部改动仅使用标准 C++17（`enum class`、`Q_ENUM`、`Q_DECLARE_METATYPE`、`QReadLocker`/`QWriteLocker`、Qt 5.15 `QMetaObject::invokeMethod` lambda），无任何 MSVC/GCC 私有扩展。
