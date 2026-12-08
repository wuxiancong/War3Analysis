# 状态重构阶段 4 补丁包（4A 同房重开修复 + 4B E-26 `m_lastRoomName` 清理）

> 对应任务文档：`D:\Qt\workspace\War3Analysis\tasks\gemini-state-phase4.md`
> 根因分析与设计文档：[DESIGN.md](file:///D:/Qt/workspace/War3Analysis/patches/state-phase4/DESIGN.md)

## 1. 基线与工作区说明

| 仓库 | 基线提交 | 基线分支 | 说明 |
|---|---|---|---|
| `D:\Qt\workspace\War3Bot` | `ebd666c` | `state-phase3` | 仅在编译验证时临时应用并已还原，未提交 |
| `D:\Qt\workspace\War3Launcher` | `91cf31d` | `state-phase3` | 仅在编译验证时临时应用并已还原，完整保留用户工作区原有未提交改动 |

> **关于 `4d` 单独拆包的说明**：`War3Launcher/managers/NetworkManager.cpp` 工作区存在用户未提交的 3 处 `setIniCodec` 改动，而任务 4B.2 / 4B.3 明确要求改造该文件中的 `isTargetingMyRoom` 与 `handleChatCommand`。按任务规则，将 `NetworkManager.cpp` 的改动单独拆分为 `4d/4d-launcher-e26-networkmanager.diff`，且补丁严格不包含用户的 `setIniCodec` 改动。

---

## 2. 补丁清单与应用顺序（统一 `-p1`，仅含 `.diff`）

### War3Bot（1 个补丁）

1. **`4a/4a-bot-relaunch-protection.diff`**（对应 **4A**，`include/client.h`, `src/client.cpp`）
   - 新增 `Client::restartProtectionTick()`：同房二次 `/start` 时刷新 120s 启动保护倒计时，避免旧倒计时提前到期。
   - 多人房重开保护：`executeStartSequence()` 对已接管真实魔兽（`isRealConnection == true`）的 Launcher 队友改为下发 `mode = 2`（直接放行），仅对尚未接管的玩家下发 `mode = 1`（拉起魔兽）。
   - 避免重复 `GAME_STATE_STARTING -> GAME_STATE_STARTING` 状态广播与 `gameStarting` 信号重发。

```powershell
git -C D:\Qt\workspace\War3Bot apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-phase4\4a\4a-bot-relaunch-protection.diff
git -C D:\Qt\workspace\War3Bot apply -p1 D:\Qt\workspace\War3Analysis\patches\state-phase4\4a\4a-bot-relaunch-protection.diff
```

### War3Launcher（按序叠加 3 个补丁）

1. **`4b/4b-launcher-relaunch-redirect-cache.diff`**（对应 **4A**，`managers/IpcManager.h`, `managers/IpcManager.cpp`, `managers/ClientManager.cpp`, `managers/RoomManager.cpp`）
   - 在 `IpcManager` 中缓存局域网/本地房间连接重定向端点（`setConnectRedirect` / `clearConnectRedirect`），在 `updateGlobalConfigToSharedMemory()` 中自动回写至 `m_pSharedData`，防止启动中 `killgame` 触发 `resetIpc()` 后丢失 `enable_connect_redirect / redirect_ip / redirect_port`；`RoomManager::cleanup()` 离房时清除缓存。

2. **`4c/4c-launcher-e26-roommanager.diff`**（对应 **4B / E-26**，`managers/RoomManager.cpp`）
   - `RoomManager::cleanup()` 在捕获 `lastRoomToClear`（供 N-4 `clearGameState`）之后，于 `m_stateLock` 写锁内清零 `m_lastRoomName`，消除离房 / `killgame` 后的陈旧房名残留。

3. **`4d/4d-launcher-e26-networkmanager.diff`**（对应 **4B / E-26**，`managers/NetworkManager.cpp`）
   - `MSG_GAME_STATE_CHANGE` 中的 `isTargetingMyRoom`：当 `packetRoomId != 0 && myRoomId != 0` 时严格按 `packetRoomId == myRoomId` 判定；仅在任一 `roomId == 0`（旧端或建房确认前）时回退房名匹配，且仅在 `isCreating()` 时回退 `lastRoomName()`。
   - `handleChatCommand()`：仅在 `RoomManager::isCreating()` 过渡期回退 `lastRoomName()`，离房后 `/leave` 不再携带陈旧房名。

```powershell
git -C D:\Qt\workspace\War3Launcher apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-phase4\4b\4b-launcher-relaunch-redirect-cache.diff
git -C D:\Qt\workspace\War3Launcher apply -p1 D:\Qt\workspace\War3Analysis\patches\state-phase4\4b\4b-launcher-relaunch-redirect-cache.diff

git -C D:\Qt\workspace\War3Launcher apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-phase4\4c\4c-launcher-e26-roommanager.diff
git -C D:\Qt\workspace\War3Launcher apply -p1 D:\Qt\workspace\War3Analysis\patches\state-phase4\4c\4c-launcher-e26-roommanager.diff

git -C D:\Qt\workspace\War3Launcher apply --check -p1 D:\Qt\workspace\War3Analysis\patches\state-phase4\4d\4d-launcher-e26-networkmanager.diff
git -C D:\Qt\workspace\War3Launcher apply -p1 D:\Qt\workspace\War3Analysis\patches\state-phase4\4d\4d-launcher-e26-networkmanager.diff
```

---

## 3. 逐补丁编译验证记录

编译环境：`MSVC 2026 BuildTools (x86)` + `Qt 5.15.2 msvc2019` + `CMake 64 / Ninja`。

- **War3Bot**（应用 `4a`）：
  - 命令：`cmd /c "call \"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat\" x86 >nul && \"D:\Qt\Tools\CMake_64\bin\cmake.exe\" --build \"D:\Qt\workspace\War3Bot\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\""`
  - 结果：`4a_check=0`、`4a_apply=0`、`[13/14] Linking CXX executable War3Bot.exe` → **`4a_build=0`**（0 错误）。
- **War3Launcher**（依次叠加 `4b` → `4b+4c` → `4b+4c+4d`，每步单独编译）：
  - 命令：`cmd /c "call \"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat\" x86 >nul && \"D:\Qt\Tools\CMake_64\bin\cmake.exe\" --build \"D:\Qt\workspace\War3Launcher\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\" --target War3Launcher"`
  - 结果：
    - `4b`：`4b_check=0`、`4b_apply=0`、`[16/16] Linking CXX executable War3Launcher.exe` → **`4b_build=0`**
    - `4b + 4c`：`4c_check=0`、`4c_apply=0`、`[3/3] Linking CXX executable War3Launcher.exe` → **`4c_build=0`**
    - `4b + 4c + 4d`：`4d_check=0`、`4d_apply=0`、`[3/3] Linking CXX executable War3Launcher.exe` → **`4d_build=0`**
- **双编译器兼容性**：全部改动仅使用标准 C++17 与 Qt 5.15 公开 API（`QMutexLocker`、`QHostAddress`、`qToBigEndian`、`QTimer`），兼容 MSVC 与 MinGW。

---

## 4. 建议的实机验证步骤（RemoteControl + `Test-RoomFlow.ps1`）

应用上述补丁、编译并通过 `scripts\Sync-War3Run.ps1 -Build` 同步至 `C:\War3Run` 后（重启 Bot 与 Launcher）：

### 4.1 场景 4A：启动中杀 war3 → 同房二次 `startgame` 进入对局
```powershell
function Send-RC($cmd) {
    $c = New-Object System.Net.Sockets.TcpClient("127.0.0.1", 6120)
    $s = $c.GetStream(); $w = New-Object System.IO.StreamWriter($s); $w.AutoFlush = $true
    $r = New-Object System.IO.StreamReader($s); $w.WriteLine($cmd); Start-Sleep -Milliseconds 350
    $out = @(); while ($s.DataAvailable) { $out += $r.ReadLine() }; $c.Close(); return ($out -join " | ")
}
Send-RC "host p4_relaunch"
# 轮询 room 直到 inRoom=1
Send-RC "startgame"
# 等待 war3.exe 进程出现后立即：
Send-RC "killgame"
Start-Sleep -Seconds 2
Send-RC "room"           # 预期：inRoom=1 inGame=0（留在房间）
Send-RC "startgame"      # 预期：Bot 日志出现「🔄 [启动保护] 刷新保护倒计时: ... -> 120s」
# 轮询 room 约 12-15s，预期出现 inRoom=1 inGame=1
Send-RC "killgame"       # 对局中杀 war3 → 预期自动 cleanup 回到 inRoom=0 inGame=0
```

### 4.2 场景 4B（E-26）：离房后无陈旧房名残留
- 完成 4.1 末尾 `killgame` 回到大厅后，检查 `room` 为 `inRoom=0 name=- roomId=0x0`。
- 若额外发送一次 `leave`，检查 `chat_command_leave.log` 中 `当前房间: [无]`（不再带入上一局房名）。

### 4.3 回归测试
1. **3 轮房流回归**：
   ```powershell
   powershell -File D:\Qt\workspace\Scripts\Test-RoomFlow.ps1 -Rounds 3
   ```
2. **对局中杀 war3**：进入 `inGame=1` 后执行 `Send-RC "killgame"`，确认 `room_phase.log` 走 `InGame -> Lobby (cleanup)`，`room` 返回 `inRoom=0 inGame=0`。
3. **启动中离房**：`host p4_leavelaunch` → `startgame` → `war3` 起前/起后立即 `Send-RC "leave"`，确认 `room_phase.log` 走 `InRoom -> Launching -> Lobby`，无 🚫 非法迁移日志。
