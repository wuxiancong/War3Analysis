# Gemini 任务：War3Launcher 收尾三项 —— 写补丁 + 测试方案（不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-07
- 用户原话：「把剩下的小问题也派给 Gemini」

## 背景

第一批（提交 `11e1777`）、第二批（提交 `56a0a43`，你写的 `patches/launcher-cross-thread-batch2`，Claude 审查后已应用并实机通过）都已提交，分支 `axe-jungle-double-pull-hold`。**这两批改过的函数不要再动**，除非本任务明确要求。

剩下三项：

1. **跨线程读 RoomManager 的残留**（你第二批说明「另发现」第 2 条）：`NetworkManager`（networkThread）仍直接读 `RoomManager` 的 `m_gameSlots`（`getGameSlots()` / `getPlayerSlot()` 等）和 `QString` getter（`roomName()`、`lastRoomName()`、`hostName()`、`sendPassword()`、`effectiveMode()`、`selectedServer()` 等）。主线程 W3GS 收包和 `cleanup()` 会同时改写它们。
2. **QML 报错**：实机日志（开 `EnableCustomDebug` 时）反复出现
   `qrc:/components/RoomComponent.qml:0: ReferenceError: xlBanTeam is not defined`
   （2026-12-07 10:09:44，选人阶段）。`xlBanTeam` 在 `components/RoomComponent.qml` 约 12203 行定义为 `readonly property int xlBanTeam`。
3. **两个场景本地测不了**：第二批改到的 `MSG_ROOM_SETTINGS_CHANGED`（房主改房名 / 密码 / 模式）和 `MSG_ROOM_HOST_CHANGE`（房主退出、别人继承）需要第二个真人玩家，至今没实机跑到。

## 为什么只交补丁

`NetworkManager.cpp` 工作区有**别的 agent 未提交的改动**。与第二批同样的做法：

- **不准修改 `D:\Qt\workspace\War3Launcher` 下任何文件**。
- 从**当前工作区**复制要改的文件到 `D:\Qt\workspace\War3Analysis\patches\launcher-cross-thread-batch3\orig\<相对路径>` 与 `new\<相对路径>`，只改 `new\`，
  生成 `git diff --no-index orig new > <补丁名>.diff`，再用 `git -C D:\Qt\workspace\War3Launcher apply --check -p2 <补丁>` 验证（只准 `--check`）。
- UTF-8，保留原文件换行符。

## 子项

### 3a `3a-roomstate-reads.diff` —— RoomManager 跨线程读
1. 列出 `NetworkManager.cpp`、`IpcManager.cpp`、`NetworkDetector.cpp`、`GameMonitor.cpp` 等**非主线程**代码里所有对 `RoomManager` getter 的调用（文件:行号 + 所在函数 + 运行线程）。
2. 方案二选一并说明理由：
   - (A) `RoomManager` 加一把 `mutable QReadWriteLock m_stateLock`，保护 `m_gameSlots` 和这些 `QString` 成员的**所有**读写（getter 读锁、所有写点写锁）；**注意第二批已加的 `m_playerNamesMutex`**：不要嵌套两把锁，或写明固定加锁顺序；锁内不准发信号、不准调其他会加锁的函数。
   - (B) 调用点改为用快照：主线程在状态变化时把需要的字段打包成值结构体排队给 NetworkManager 缓存。
3. `getGameSlots()` 若返回 `const&`，改为按值返回（与 `playerNames()` 一样）。
4. 逐条说明：每个写点在主线程，加锁后有没有在锁内调用了会回调 getter 的函数（直连信号槽、`updateGlobalConfigToSharedMemory()` 等）→ 必须在锁外。

### 3b `3b-xlbanteam.diff` —— QML ReferenceError
1. 找出 `xlBanTeam` 在哪个作用域定义、在哪些地方被引用（尤其作用域外的引用：兄弟 delegate、`Connections`、函数、`Behavior`/`Animation` 等），确定报错的确切来源（`:0` 行号通常说明来自绑定表达式或动态创建的组件）。
2. 最小修复：让引用方拿得到（用 `id` 限定、把属性上移到共同父级，或改成传参），不改变显示效果。说明 XL 禁用高亮在修复前后是否表现一致（修复前这个绑定是 `undefined`，可能导致边框 / 动画一直不生效——写清修复后行为会不会变化）。
3. 顺带检查同文件内 `xlBanPulse`、`isXlBanPending` 等同组属性有没有同样的作用域问题。

### 3c 测试方案（不写补丁，写进说明文档）
本地只有一个真人账号 + War3Bot（机器人房主）。研究能否在本机触发这两条消息：
1. 读 `War3Bot` 源码（`D:\Qt\workspace\War3Bot`）和服务端发 `MSG_ROOM_SETTINGS_CHANGED` / `MSG_ROOM_HOST_CHANGE` 的条件（War3Bot 侧发送点、触发命令）。
2. 能否用 Bot 控制指令、第二个 Launcher 实例（`TestUser02`，`SingleApplication` 会拦第二实例——看有无绕过参数）、或 RemoteControl 现有命令（`swap`、`start hold`、`/host` 等）在本机复现。
3. 给出可执行的步骤（命令 + 预期日志关键字），或明确说明「本地无法复现，原因 …」。

## 输出

- 补丁：`D:\Qt\workspace\War3Analysis\patches\launcher-cross-thread-batch3\3a-roomstate-reads.diff`、`3b-xlbanteam.diff`
- 说明：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-batch3.md`（+ `-mindmap.md`，开头注明模型 / 目的 / 命名 / 时间）。每个补丁一节：改了哪些函数、锁/顺序/死锁论证、`apply --check -p2` 结果、Claude 实机要测的场景；3c 一节写测试方案。
- 做完在本任务文件末尾追加「已完成 + 文件列表」。

## 红线

- **不修改 `D:\Qt\workspace\War3Launcher`、`D:\Qt\workspace\War3Bot` 下任何文件**，不真正 `git apply`，不 `checkout` / `stash` / `commit` / 切分支。
- 不编译，不启动 / 关闭 war3、Launcher、War3Bot、bnetd，不连 RemoteControl 6120 或 Bot 控制端口。3c 只读代码、写方案，实机由 Claude 做。
- 不改第一、二批已提交的函数（3a 若必须给第二批的 setter 加锁写点，单独列出并说明）。
- 不访问远程服务器；补丁里不出现密码 / token。

---

## 完成记录

- **已完成**（2026-12-07，Gemini 4 Neon (Medium)）：
  - 说明与测试方案正文：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-batch3.md`
  - 导图：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-batch3-mindmap.md`
  - 补丁列表（`D:\Qt\workspace\War3Analysis\patches\launcher-cross-thread-batch3\`，单打与叠打 `git apply --check -p2` 均 `exit=0`）：
    1. `3a-roomstate-reads.diff`
    2. `3b-xlbanteam.diff`

