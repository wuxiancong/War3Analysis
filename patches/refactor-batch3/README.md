# Batch 3 重构补丁集（README）：RF-05 + RF-14 + RF-12 前 3 项

本目录交付 Batch 3 的 **9 份统一 git 格式（`-p1`）补丁** 与 **5 份文档**：
- [ROOMID-AUDIT.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch3/ROOMID-AUDIT.md)
- [RC-COMMANDS.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch3/RC-COMMANDS.md)
- [STATE-MAP.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch3/STATE-MAP.md)
- [DESIGN.md](file:///D:/Qt/workspace/War3Analysis/patches/refactor-batch3/DESIGN.md)

---

## 一、补丁清单与四仓库应用顺序

| 序号 | 补丁文件 | 目标仓库 | 基线 / 叠加关系 | 摘要 |
|---:|---|---|---|---|
| 1 | `d1-bot-rf05.diff` | `D:\Qt\workspace\War3Bot` | `main@b6296f4` | `CSPreJoinRoomPacket` 严格 177B、删 `kCSPreJoinRoomPacketBaseSize` 与 `clientSendTime`、在房命令 `roomId==0` 拒回 `ERR_ROOM_EXPIRED`（`/leave` 与 `Creating`/`Reserved` `/unhost` 例外） |
| 2 | `d1-launcher-rf05.diff` | `D:\Qt\workspace\War3Launcher` | `main@e12d892` | `Protocol.h` 同步清理与 `static_assert`、修复过时注释、补全 `commandNeedInRoom("/roomset")`、`sendCommandMessage` 拦截 `roomId==0` 在房命令 |
| 3 | `d1-tools-fakeplayer.diff` | `D:\Qt\workspace\War3Analysis` | `main@0826945` | `tools/fake_player.py` 新增默认 `roomid auto`（自动学习 `S_C_MESSAGE` / `S_C_PREJOINROOM` / `ENTER_ROOM` 携带的非 0 `roomId`），保留 `roomid <val>` / `roomid none` 覆盖 |
| 4 | `d1-workspace-tests.diff` | `D:\Qt\workspace` | `main@cd748b5` | `Test-StateRefactor.ps1` G1-C 适配 RF-05；`Test-Batch2Concurrency.ps1` 新增 `S8 RoomIdStrict` |
| 5 | `d2-launcher-testhooks.diff` | `D:\Qt\workspace\War3Launcher` | 叠在 #2 之上 | `CMakeLists.txt` 新增 `ENABLE_TEST_HOOKS`（默认 OFF）；6 条测试命令迁入 `managers/AiTestCommands.cpp`；隔离 4 个生产类钩子与 `RoomComponent.qml` |
| 6 | `d2-workspace-sync.diff` | `D:\Qt\workspace` | 叠在 #4 之上 | `Sync-War3Run.ps1` 检查 `ENABLE_TEST_HOOKS` 打黄字警告；`Test-StateRefactor.ps1` 预检 `probe` 遇未知命令立即 `throw` |
| 7 | `d3a-launcher-launchprotect.diff` | `D:\Qt\workspace\War3Launcher` | 叠在 #5 之上 | 双份 `m_isLaunchProtecting` 收口为 `RoomManager` 原子单一事实来源 + 单向同步 `IpcManager` |
| 8 | `d3b-launcher-createsubstate.diff` | `D:\Qt\workspace\War3Launcher` | 叠在 #7 之上 | 正交拆分为 `RoomManager::CreateSubState { Idle, Editing, Submitting }` + `NetworkManager::HostCreateValidation { None, Pending, Passed }`，QML 写权限收口为 `Q_INVOKABLE` |
| 9 | `d3c-launcher-launchsubstate.diff` | `D:\Qt\workspace\War3Launcher` | 叠在 #8 之上 | `m_launchState` 折叠为 `LaunchSubState { Idle, Launching, ReplacingSlot, HandedOver, PendingDisconnect }` + 正交 `m_lastTransitionError` 替代 `m_isLaunchFailed`，显式 `LaunchRevertPolicy` 消除 `"Revert To InRoom"` 字符串判断 |

### 应用命令（四个仓库按序执行）
```powershell
$P = 'D:\Qt\workspace\War3Analysis\patches\refactor-batch3'

# 1. War3Bot (b6296f4)
git -C D:\Qt\workspace\War3Bot apply "$P\d1-bot-rf05.diff"

# 2. War3Launcher (e12d892)
git -C D:\Qt\workspace\War3Launcher apply "$P\d1-launcher-rf05.diff"
git -C D:\Qt\workspace\War3Launcher apply "$P\d2-launcher-testhooks.diff"
git -C D:\Qt\workspace\War3Launcher apply "$P\d3a-launcher-launchprotect.diff"
git -C D:\Qt\workspace\War3Launcher apply "$P\d3b-launcher-createsubstate.diff"
git -C D:\Qt\workspace\War3Launcher apply "$P\d3c-launcher-launchsubstate.diff"

# 3. War3Analysis (0826945)
git -C D:\Qt\workspace\War3Analysis apply "$P\d1-tools-fakeplayer.diff"

# 4. workspace (cd748b5)
git -C D:\Qt\workspace apply "$P\d1-workspace-tests.diff"
git -C D:\Qt\workspace apply "$P\d2-workspace-sync.diff"
```

---

## 二、Worktree 分步编译与 OFF 字符串扫描记录（MSVC x86 Release + Ninja）

### 编译命令
```bat
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86
cmake -S C:\War3Build\b3\War3Bot -B C:\War3Build\b3\build-bot -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLED_AI_CONTROL=OFF
cmake --build C:\War3Build\b3\build-bot --parallel

cmake -S C:\War3Build\b3\War3Launcher -B C:\War3Build\b3\build-launcher -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLED_AI_CONTROL=OFF -DENABLE_TEST_HOOKS=OFF
cmake --build C:\War3Build\b3\build-launcher --target War3Launcher --parallel 4
```

### 各状态编译结果
| 阶段 | 仓库与叠加状态 | `ENABLE_TEST_HOOKS` | 新增 Warning | Error | 结果 |
|---|---|---|---:|---:|---|
| D1 (Bot) | `War3Bot` + `d1` | — | 0 | 0 | 通过 |
| D1 (Launcher) | `War3Launcher` + `d1` | — | 0 | 0 | 通过 |
| D1+D2 (OFF) | `War3Launcher` + `d1` → `d2` | `OFF` | 0 | 0 | 通过；OFF 二进制测试字符串扫描 **0 命中** |
| D1+D2 (ON) | `War3Launcher` + `d1` → `d2` | `ON` | 0 | 0 | 通过（`AiTestCommands.cpp` 正常编入） |
| +D3a | `War3Launcher` + `d1` → `d2` → `d3a` | `ON` | 0 | 0 | 通过 |
| +D3b | `War3Launcher` + `d1` → `d2` → `d3a` → `d3b` | `ON` | 0 | 0 | 通过（QML 对 `isCreateProcessing` 直接赋值 0 处） |
| +D3c | `War3Launcher` + `d1` → `d2` → `d3a` → `d3b` → `d3c` | `ON` | 0 | 0 | 通过（`"Revert To InRoom"` 字符串判断 0 处） |

### OFF 构建二进制字符串扫描命令与结果
```python
with open(r'C:\War3Build\b3\build-launcher\War3Launcher.exe', 'rb') as f:
    data = f.read()
for t in ['testfault', 'testinject', 'testlaunch', 'testdetect', 'uileave', 'preciseinject', 'precise_inject_fail']:
    print(t, 'ascii=', data.count(t.encode('ascii')), 'utf16le=', data.count(t.encode('utf-16le')))
```
- **结果**：全部 7 个关键词在 ASCII 与 UTF-16LE 下均为 `0`（`OFF scan TOTAL hits=0`）。

---

## 三、`fake_player.py` 学习 `roomId` 说明与短包预期
- **自动学习报文来源**：`S_C_MESSAGE`（`type=16`, `code=1/2/10`）、`S_C_PREJOINROOM`（`status=1`）、`S_C_COMMAND`（`ENTER_ROOM`）中携带的非 `0` `roomId`。
- **短包测试预期**：`roomid none` / `short`（发 321B `C_S_COMMAND`）及不足 177B 的 `C_S_PREJOINROOM` 在 Bot 端均按“长度非法”直接丢弃并记录告警日志。

---

## 四、实机验证步骤（由 Claude 应用补丁后执行）

1. **打开本地测试构建的 `ENABLE_TEST_HOOKS` 开关并编译同步**：
   ```powershell
   D:\Qt\Tools\CMake_64\bin\cmake.exe -DENABLE_TEST_HOOKS=ON D:\Qt\workspace\War3Launcher\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release
   D:\Qt\workspace\Scripts\Sync-War3Run.ps1 -Build -StopRunning
   ```
   - 若切回 `-DENABLE_TEST_HOOKS=OFF` 后执行 `Sync-War3Run.ps1`，预期打印一行黄色警告但不阻止同步；此时运行 `Test-StateRefactor.ps1` 预期在预检 `probe` 处立刻 `throw`（提示未以 `ENABLE_TEST_HOOKS=ON` 构建）。
2. **启动本地三件套**（`bnetd :6112` → `War3Bot :6116` 等 ≥10s → `War3Launcher :6120`）。
3. **运行状态重构与并发回归套件**：
   ```powershell
   powershell -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Test-StateRefactor.ps1
   powershell -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Test-Batch2Concurrency.ps1 -Rounds 20 -Workers 3
   ```
   - **预期**：
     - `Test-StateRefactor.ps1` 全部 PASS（0 FAIL），其中 G1-C 验证 `roomId=0` `/unhost` 被拒 + `roomid auto` `/unhost` 成功，G2 `p31leave` 验证 `Launching -> InRoom` 保留 `gameConn=1`；
     - `Test-Batch2Concurrency.ps1` S1–S8 全过并输出 `ALL PASS`（退出码 `0`），其中 S8 验证 `roomId=0` `/unhost` 收到 `ERR_ROOM_EXPIRED(37)` 且房未解散、`roomid auto` `/unhost` 成功、`roomId=0` `/leave` 放行。

---

## 五、回滚方法（未提交状态下逆序撤回）

```powershell
$P = 'D:\Qt\workspace\War3Analysis\patches\refactor-batch3'

git -C D:\Qt\workspace apply -R "$P\d2-workspace-sync.diff"
git -C D:\Qt\workspace apply -R "$P\d1-workspace-tests.diff"
git -C D:\Qt\workspace\War3Analysis apply -R "$P\d1-tools-fakeplayer.diff"

git -C D:\Qt\workspace\War3Launcher apply -R "$P\d3c-launcher-launchsubstate.diff"
git -C D:\Qt\workspace\War3Launcher apply -R "$P\d3b-launcher-createsubstate.diff"
git -C D:\Qt\workspace\War3Launcher apply -R "$P\d3a-launcher-launchprotect.diff"
git -C D:\Qt\workspace\War3Launcher apply -R "$P\d2-launcher-testhooks.diff"
git -C D:\Qt\workspace\War3Launcher apply -R "$P\d1-launcher-rf05.diff"

git -C D:\Qt\workspace\War3Bot apply -R "$P\d1-bot-rf05.diff"
```
