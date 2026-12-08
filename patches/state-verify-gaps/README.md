# 状态重构自动验证补齐补丁包（G1–G5）

> 对应任务文档：`D:\Qt\workspace\War3Analysis\tasks\gemini-state-verify-gaps.md`
> 详细设计文档：[DESIGN.md](file:///D:/Qt/workspace/War3Analysis/patches/state-verify-gaps/DESIGN.md)

## 1. 基线与拆包说明

| 仓库 | 基线提交 | 基线分支 | 说明 |
|---|---|---|---|
| `D:\Qt\workspace\War3Launcher` | `9e5a579` | `state-phase3` | 仅在编译验证时临时叠加并已干净还原；保留用户原有未提交改动 |
| `D:\Qt\workspace\War3Bot` | `50e9585` | `state-phase3` | 本次零改动 |
| `D:\Qt\workspace`（workspace） | `5a763e0` | `room-flow-test` | `Scripts/Test-StateRefactor.ps1` 以 diff 交付，未直接修改源仓库 |

> **关于 `g1` 单独拆包的说明**：`War3Launcher/managers/NetworkManager.cpp` 工作区存在用户未提交的 3 处 `setIniCodec`，按任务规则将新增的测试注入接口 `NetworkManager::injectTestGameState` 单独拆为 `g1`，且严格不带入用户的 `setIniCodec` 改动。

---

## 2. 补丁清单与应用顺序（统一 `-p1`，仅含 `.diff`）

### War3Launcher（按序叠加 2 个补丁）

1. **`g1/g1-launcher-nm-testinject.diff`**（对应 **G2、G4**，`managers/NetworkManager.h`, `managers/NetworkManager.cpp`）
   - 新增仅测试用 `NetworkManager::injectTestGameState(roomName, roomId, gameState)`：跨线程自动投递至 `NetworkManager` 线程，构造真实 `SCMessagePacket(MSG_GAME_STATE_CHANGE)`（`roomId == 0` 时按 `kSCMessagePacketBaseSize` 74B 模拟旧包）送入 `handleMessageResponse` 全链路，并写入 `🧪 [测试注入]` 日志。

2. **`g2/g2-launcher-rc-uileave-launch-inject.diff`**（对应 **G2、G3、G4**，`managers/AiControlManager.h`, `managers/AiControlManager.cpp`, `components/RoomComponent.qml`）
   - **G2（`uileave`）**：新增 `AiControlManager::qmlExitRoomRequested()` 信号与 RC `uileave` 命令；在 `RoomComponent.qml` 的 `Connections { target: AiControlManager }` 中调用 `roomComponent.exitRoomAction(NetworkManager.Flag_QmlLeave, true)`，走与界面按钮 100% 一致的 QML 离房路径。
   - **G3（`testlaunch`、`testdetect`）**：新增 RC `testlaunch <login|match>`（大厅且无 war3 时调用 `MainUIFunction::launchGame(Login / Match)`）与 RC `testdetect`（触发 `NetworkDetector::detectNetworkEnvironment(true)` 验证虚拟化扫描抑制）。
   - **G2 + G4（`testinject`）**：新增 RC `testinject gamestate <roomIdHex> <stateInt> <roomName...>`。
   - 更新 `AiControlManager.cpp` 末尾 `ERR unknown cmd` 帮助串。

```powershell
git -C D:\Qt\workspace\War3Launcher apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-verify-gaps\g1\g1-launcher-nm-testinject.diff
git -C D:\Qt\workspace\War3Launcher apply -p1 D:\Qt\workspace\War3Analysis\patches\state-verify-gaps\g1\g1-launcher-nm-testinject.diff

git -C D:\Qt\workspace\War3Launcher apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-verify-gaps\g2\g2-launcher-rc-uileave-launch-inject.diff
git -C D:\Qt\workspace\War3Launcher apply -p1 D:\Qt\workspace\War3Analysis\patches\state-verify-gaps\g2\g2-launcher-rc-uileave-launch-inject.diff
```

### workspace（1 个补丁）

3. **`g3/g3-workspace-test-staterefactor-gaps.diff`**（对应 **G1–G5**，`Scripts/Test-StateRefactor.ps1`）
   - **G1（`botperm`）**：新增 `Get-LocalBotSecret` / `Invoke-FakePlayer`（未设置 `$env:WAR3BOT_APP_SECRET` 时从本地 `War3Bot/src/netmanager.cpp` 读取并仅通过子进程环境变量传递，不打印、不落盘）；补齐 §9 A（房外伪造房名）、B（房主错误 `roomId` 回 `ERR_ROOM_EXPIRED(37)`）、C（`roomId=0` 旧包兼容解散）全部断言。
   - **G2（`p31leave`）**：进局（`phase=InGame, gameConn=1`）→ `testinject gamestate <roomId> 1 <roomName>` 回房（`phase=InRoom, gameConn=1`）→ `uileave` 走 QML `exitRoomAction` → `Assert-LobbyClean`。
   - **G3（`nonroomlaunch`）**：覆盖 `login` 与 `match` 两种来源，断言启动期间 `phase=Lobby` 且 `launching=1`、`vm_detect.log` 抑制虚拟化扫描、`room_phase.log` 无 🚫、退出后 `launching=0`。
   - **G4（`roomisolation`）**：Bot 双房实机隔离 + 旧端异房状态包触发 `[多房间隔离]` + 同名不同 `roomId` 状态包触发 `[过时消息] 丢弃旧房间 S_C_MESSAGE`，本房 `probe` 均不变。
   - **G5（`bnetdreconnect` / `-WithBnetdRestart`）**：显式开关（默认不跑）；建房并由 `fake_player.py` 模拟第二成员进房，提示用户在自己终端重启 `bnetd`，自动检测 `:6112` 断开再恢复后断言 `InRoom -> Lobby`、`Assert-LobbyClean`、Bot 日志 `[房间解绑]` 以及 60s 内重新建房成功。

```powershell
git -C D:\Qt\workspace apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-verify-gaps\g3\g3-workspace-test-staterefactor-gaps.diff
git -C D:\Qt\workspace apply -p1 D:\Qt\workspace\War3Analysis\patches\state-verify-gaps\g3\g3-workspace-test-staterefactor-gaps.diff
```

---

## 3. 编译与语法验证记录

- **War3Launcher**（MSVC 2026 BuildTools x86 + Qt 5.15.2 + CMake/Ninja）：
  - 命令：`cmd /c "call \"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat\" x86 >nul && \"D:\Qt\Tools\CMake_64\bin\cmake.exe\" --build \"D:\Qt\workspace\War3Launcher\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\" --target War3Launcher"`
  - `g1`：`g1_check=0`、`g1_apply=0`、`[18/18] Linking CXX executable War3Launcher.exe` → **`g1_build=0`**
  - `g1 + g2`：`g2_check=0`、`g2_apply=0`、`[7/7] Linking CXX executable War3Launcher.exe` → **`g2_build=0`**
  - 全部代码仅使用标准 C++17 / Qt 5.15 API，兼容 MSVC 与 MinGW。
- **workspace (`g3`)**：
  - `git -C D:\Qt\workspace apply --check -p1` → **`g3_check=0`**
  - PowerShell AST 语法解析：`ps1_syntax_errors=0`

---

## 4. 运行方式与实机状态说明

### 4.1 本次交付时本机实机环境状态
- 经核查，本机交付时刻仅 `bnetd (PID 9992, :6112)` 在运行，**`War3Bot (:6116)` 与 `War3Launcher (:6120)` 均未启动**。
- 按任务规则「`bnetd` 和 `War3Bot` 由用户在自己的终端启动和重启，不要启动、停止或重启它们」，未代启 `War3Bot`，因此未能在本机完成实机全量跑批。

### 4.2 应用补丁后的实机运行命令
应用 `g1`、`g2`、`g3`，执行 `scripts\Sync-War3Run.ps1 -Build -Component Launcher` 同步并启动 `War3Bot`（用户终端）与 `C:\War3Run\War3Launcher\War3Launcher.exe` 后：

```powershell
# 1. 默认全量运行（包含全部既有场景 + G1 botperm + G2 p31leave + G3 nonroomlaunch + G4 roomisolation；不含 G5）
powershell -File D:\Qt\workspace\Scripts\Test-StateRefactor.ps1

# 2. 单独运行新增场景
powershell -File D:\Qt\workspace\Scripts\Test-StateRefactor.ps1 -Only botperm
powershell -File D:\Qt\workspace\Scripts\Test-StateRefactor.ps1 -Only p31leave
powershell -File D:\Qt\workspace\Scripts\Test-StateRefactor.ps1 -Only nonroomlaunch
powershell -File D:\Qt\workspace\Scripts\Test-StateRefactor.ps1 -Only roomisolation

# 3. G5 半自动验证（脚本会提示用户在自己终端重启 bnetd）
powershell -File D:\Qt\workspace\Scripts\Test-StateRefactor.ps1 -Only bnetdreconnect -WithBnetdRestart
```
