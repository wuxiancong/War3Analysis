# Gemini 任务：`Code:305` 连接弹窗 `ret4` 崩溃（全版本逆向 + 修复补丁），附带两个启动失败体验修复（出分析文档和补丁，不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-11
- 用户原话：「提交后写任务」（Batch 5a 复审后，用户同意先修 `Code:305` 崩溃）。

## 背景：Claude 在 Batch 5a 复审中实测到的崩溃

- 自动（静默）登录时，Hooker 把战网**连接弹窗**的渲染虚函数（vtable `+0x24`）换成 `ret4`，并上报 `LSC_MODIFY_CONNECT_DIALOG_RENDER_ADDRESS_TO_RET4`（305，进度 120）。代码在 `hooker/war3hook_ui.cpp`：
  - `doSomeThingsBeforeCallGameConnectDialogVtable_`（约 3818 行）：静默模式下调用 `modifyGameConnectDialogVtableRenderAddress(true)`；
  - `modifyGameConnectDialogVtableRenderAddress`（约 3853 行）：`*(DWORD*)g_gameConnectDialogVtable_RenderAddress = (DWORD)ret4;`
  - 虚表基址与 `+0x24` 槽位在约 3742 行取得；钩子偏移表 `g_offsetsForGameConnectDialogVtable_`（`war3hook_offsets.cpp` 约 2060 行，11 个版本）；
  - `ret4` 定义在 `hooker/war3hook_engine.cpp` 约 3405 行：只有 `ret 4`，**不设置 EAX**。
- **复现步骤**（Claude 已做两次）：Launcher 登录、War3Bot 机器人空闲后发 RemoteControl `start`；`war3.exe` 一出现就结束 bnetd，让 war3 的战网连接失败。
- **结果**：
  - war3 在 `ret4` 生效后约 **2.2 s** 崩溃：`0xC0000005`，**EIP = `0x1`**，读地址 `0x1`，ESP = `0x0019EFB8`。栈上能看到 `game.dll+0x5B714D`、`game.dll+0x62A6FD`、`game.dll+0x840A88`、`war3.exe+0x6D640`、`hook.dll+0x33C94`（1.27.0.52240，复审版 hook.dll）。
  - 用**原版** hook.dll（Batch 5a 之前）重做，崩溃完全相同（EIP、ESP 一样）。所以这是**既有 bug**，跟 Batch 5a 无关。
  - 转储（minidump，含异常记录、模块列表、栈内存）：
    - `C:\War3Run\War3Launcher\crash_20261211_055226_665.dmp`（复审版 hook.dll）
    - `C:\War3Run\War3Launcher\crash_20261211_055433_309.dmp`（原版 hook.dll）
  - Claude 读转储用的脚本：`War3Analysis/tools/mdmp.py`（用法：`python tools/mdmp.py <dmp路径>`）（Python，无第三方库；打印异常、EIP、栈上落在模块里的地址）。你可以复制后扩展，比如解出完整的线程上下文。
- **Claude 的推测（未验证，请证实或推翻）**：
  - 连接失败后，游戏会调用这个窗口的 `+0x24` 槽，而且用到了它的**返回值**，或者参数个数和 `ret 4` 不符。`ret4` 不设 EAX，调用方拿 EAX 里的残值当对象或函数指针，于是跳到 `0x1`。
  - 也可能是 `+0x24` 在不同版本里不是同一个函数，或者参数个数不同。
- Batch 5a 新增的看门狗（`hooker/war3hook_watchdog.cpp`）在卡住 15 s 后会还原这个槽位并上报 `LSC_ERR_TIMEOUT`。但崩溃发生在第 2 s，看门狗来不及。**本任务要让连接失败时不崩**；看门狗保留，作为其它卡住情况的兜底。
- 基线：War3Launcher `main` **`faad099`**（Batch 5a，**本地已提交，尚未推送**；worktree 直接从本地仓库建）。War3Bot、workspace 本任务不改。

## 硬性约束（先读）

1. **逆向必须覆盖 `War3Launcher/versions` 下全部 11 个版本**（`1.0.17.5988`、`1.0.20.6048`、`1.20.4.6074`、`1.21.0.6263`、`1.22.0.6328`、`1.23.0.6352`、`1.24.1.6374`、`1.24.4.6387`、`1.25.1.6397`、`1.26.0.6401`、`1.27.0.52240`），每版都要在文档里列出 RVA。禁止只核一两个版本。工具与路径按 `.agents/rules/war3-reverse-toolkit.md`；那里写的 x86 调试器路径 `D:\Debuggers\x86` **在本机不存在**，请用 Ghidra / 静态反汇编，或说明你用了什么。
2. **分析文档保存到 `D:\Qt\workspace\War3Analysis\analyses`**：正文 `connect-dialog-ret4-crash.md`，导图 `connect-dialog-ret4-crash-mindmap.md`。文档开头注明模型、目的、命名、时间（规则 `war3-analysis-save.md`、`war3-reverse-toolkit.md`）。
3. **编译用独立的 sparse worktree，放在 C: 盘，在 PowerShell 里建**（`'!/versions/'` 在 Git Bash 里会被改写）：
   ```powershell
   git -C D:\Qt\workspace\War3Launcher worktree add --no-checkout --detach C:\War3Build\r305\War3Launcher faad099
   git -C C:\War3Build\r305\War3Launcher sparse-checkout set --no-cone '/*' '!/versions/'
   git -C C:\War3Build\r305\War3Launcher checkout --detach faad099
   ```
   - 逆向读 `versions/` 直接读主工作区 `D:\Qt\workspace\War3Launcher\versions`（只读）。
   - 配置参照 `build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\CMakeCache.txt`（Ninja、`CMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019`、MSVC x86）。先 `-DENABLE_TEST_HOOKS=ON`，全部改完再删目录以 OFF 编一次；`hook.dll` 必须编出来。
   - C: 约 9.8 GB 可用，低于 1 GB 停下报告。不要清理不是你创建的文件。完成后 `git worktree remove` 并删掉 `C:\War3Build\r305`。
4. **不碰主工作区**：War3Launcher 主工作区有别人未提交的打野 AI 改动（`hooker/war3hook_ai*.cpp/.inl`、未跟踪的 `war3hook_ai_combat_eval.inl`）和用户的 `stash@{0}`，都不要碰；你的 diff 也**不要改这些 AI 文件**。不在主工作区做任何 git 写操作。
5. **密钥与口令**不得打印，也不得出现在任何交付文件、diff、日志或终端输出里。
6. **不启动、停止、重启 bnetd / War3Bot / War3Launcher / war3，不跑实机测试，不截图。** 实机验证由 Claude 做；你写出步骤、命令和预期结果。
7. 不 commit、不 push、不改用户 ini、不改本地数据库。兼容 MSVC 与 MinGW（Hooker 里不要用 `__try` / `__except`；naked 函数两种写法都要给）。保持文件原有编码和换行。
8. 除下面规定的修复外，不改对外可见的东西：日志文本（可以**新增**日志行）、RemoteControl / IPC 命令与回复、协议字节、UI 外观与文本（G3 规定的除外）。

## 要做的事

### G1. 逆向分析与修复：连接失败时不再崩溃（主任务）

**分析（写进 `connect-dialog-ret4-crash.md`）**：
1. 对每个版本：
   - 找到连接弹窗类的虚表（钩子位置见 `g_offsetsForGameConnectDialogVtable_` 与特征码 `g_signForGameConnectDialogVtable_`）；
   - 给出 `+0x24` 槽原函数的 RVA、调用约定（`thiscall` / `stdcall`）、参数个数（看 `ret N`）、是否有有意义的返回值、函数做了什么。
2. 找出连接**成功**和连接**失败**两条路径上，谁会调用这个槽（调用点 RVA），各自怎么用返回值。重点解释 1.27.0.52240 上 EIP 为什么会是 `0x1`：用转储里的栈地址（`game.dll+0x5B714D`、`+0x62A6FD`、`+0x840A88`，game.dll 基址见转储模块列表）对上反汇编。
3. 顺带检查另外 4 个被 `ret4` 的界面是否有同样的风险。它们是：战网主界面 150、聊天室 175、加入 210、房间 245，都在 `war3hook_ui.cpp`，同为 `+0x24` 槽。每个给出结论：安全 / 有风险及触发条件。
4. 列一张全版本表：版本、虚表 RVA、`+0x24` 原函数 RVA、`ret N`、返回值用途、各调用点 RVA。

**修复（`g1-launcher-connect-dialog.diff`）**，按分析结果二选一或组合，在 `DESIGN.md` 说明为什么：
- **方案 A**：给连接弹窗换一个签名匹配的空渲染函数（正确的 `ret N`，按调用方需要设置 EAX），代替通用 `ret4`。不同版本签名不同时按版本选。
- **方案 B**：钩住连接失败的入口（或错误弹窗出现的时机），在游戏调用这个槽之前把虚表还原成原函数，让玩家看到真实的连接错误；同时上报一个能区分的错误。
  - 优先复用已有状态码；没有合适的，就在 `shared/SharedMemory.h` 末尾新增，并同步 `NetworkManager.cpp` 的状态码文本映射（约 9766 行一带）。新增状态码不能和现有值冲突。
- 不论哪种方案：
  - 连接**成功**的正常流程行为不变（进度序列 100→…→250 不变）；
  - 看门狗（`war3hook_watchdog.cpp`）不改语义，只在必要时适配（例如方案 B 已上报错误，看门狗应已因 `isError` 停止监视）；
  - 只改连接弹窗；另外 4 个界面如有风险，只写分析，不改，交给 Claude 决定。

### G2. Launcher 收到启动错误后停止转圈

- **现状**：`components/RoomComponent.qml` 约 5201 行 `animationType`，在 `isLaunching` 时返回 5（转圈），不看 `RoomManager.isLaunchFailed`。Hooker 上报错误后按钮文字已变成红色「重新启动」，但动画还在转。
- **要的行为**：`RoomManager.isLaunchFailed` 为真时 `animationType` 返回 0。启动保护等其它状态不变。
- 先确认 `isLaunchFailed` 何时复位（下一次启动、离房、war3 退出），保证下一次正常启动时转圈照常出现。写进 `DESIGN.md`。

交付：`g2-launcher-launch-failed-spinner.diff`（叠在 G1 之上）。

### G3. 匹配中服务器报错时停止匹配

- **现状**：`components/MatchComponent.qml` 约 1749 行的 `onServerErrorReceived(code, msg)` 收到特定错误码会调用 `stopMatchingLocal()`。它连到 `RoomManager::serverErrorReceived` ← `NetworkManager::errorReceived`，但 `errorReceived` **从未被 `emit`**，所以这段从没执行过。
- 服务器错误在 `NetworkManager.cpp` 的 `case S_C_ERROR`（约 3748 行）/ `handleErrorResponse`（约 6244 行）处理。
- **要做**：
  1. 先查清楚：`MatchComponent.qml` 判断的那些错误码，是否确实是匹配期间服务器会发来的 `S_C_ERROR` 码（对照 War3Bot 发错误的地方）。
  2. 在 `handleErrorResponse` 里适当的位置 `emit errorReceived(code, msg)`。
     - 只影响这一条信号链；
     - 不改现有日志与弹窗；
     - 注意线程：`RoomManager` 的连接已是 `Qt::QueuedConnection`。
  3. 写清楚有哪些错误码会让匹配停止、为什么合理。如果某些码不该停止匹配，列出来交给 Claude，不要改 QML 里的列表。

交付：`g3-launcher-match-server-error.diff`（叠在 G2 之上）。

## 验证材料（你写，Claude 执行）

`README.md` 写清楚：

1. **编译**：configure / build 命令，ON 与 OFF。
2. **G1**：
   - 复现：Launcher 登录且 War3Bot 机器人空闲后，发 RemoteControl `start`，`war3.exe` 出现就结束 bnetd（Claude 用 PowerShell 轮询 `Get-Process war3`，100 ms 间隔）。
   - 预期：war3 **不崩溃**；方案 A 是连接弹窗保持隐藏，方案 B 是玩家能看到连接错误；Hooker 日志与 `launch_progress_local.log` 中出现哪些行（写出确切文本或模式）；Launcher 侧表现。
   - 正常流程：`Scripts\Start-AiGame.ps1 -Hero cm -NoLock -Tester Claude` 正常进局，进度序列不变。
   - 若方案依赖版本差异：说明 Claude 在本机只能实测 1.27.0.52240，其它版本靠你的静态分析；把每版的关键证据列进分析文档。
3. **G2**：重复 G1 的复现步骤（或用已有的测试故障触发一次启动失败），确认转圈停止、按钮为「重新启动」；再正常启动一次，确认转圈照常出现。
4. **G3**：写出怎样让服务器在匹配中回一个 `S_C_ERROR`（RemoteControl / Bot IPC / 假玩家 `War3Analysis/tools/fake_player.py`），以及预期的 QML 表现与日志。
5. **回归**（Claude 跑，你写出推理说明为什么应保持全过）：
   - `War3Bot\test\scripts\Test-StateRefactor.ps1 -Tester Claude`（83 条）
   - `Test-Batch3b.ps1`（31）、`Test-Batch2Concurrency.ps1`（32）、`Test-RoomFlow.ps1`（6）、`Test-Batch1Refactor.ps1`（17）、`Check-ProtocolSync.ps1`（2）
6. 回滚方法。

## 交付

全部放在 `D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\`，分析文档放在 `analyses\`：

| 文件 | 内容 |
|---|---|
| `analyses\connect-dialog-ret4-crash.md` | 全版本逆向分析（含全版本表、崩溃成因、其它 4 个 `ret4` 界面结论） |
| `analyses\connect-dialog-ret4-crash-mindmap.md` | 导图 |
| `g1-launcher-connect-dialog.diff` | 基于 `faad099` |
| `g2-launcher-launch-failed-spinner.diff` | 叠在 G1 之上 |
| `g3-launcher-match-server-error.diff` | 叠在 G2 之上 |
| `DESIGN.md` | 方案选择与理由、新增状态码（如有）、线程说明、`isLaunchFailed` 复位分析、G3 错误码对照、**未合并项**、受影响文件、残留风险 |
| `README.md` | 应用顺序（`git apply`）、编译、验证步骤、回归、回滚 |

完成后在本文件末尾追加"## 完成说明"：时间、交付清单、编译结果、未合并项摘要、偏离说明、清理确认，并**执行 `Get-ChildItem -Recurse` 列出交付目录全部文件（名字 + 字节数），原样贴进去**。

## 验收标准（Claude 审核时会逐条检查）

1. 3 个 diff 按顺序干净应用；每一步编译通过（ON），全叠后 OFF 也通过；`hook.dll` 每步都编出。
2. 分析文档覆盖全部 11 个版本，每版有 RVA 与 `ret N` 证据；EIP=`0x1` 的成因能用转储里的地址对上。
3. G1 实机：按复现步骤 war3 不再崩溃，表现与 `DESIGN.md` 一致；正常开局进度序列不变。
4. G2：启动失败后转圈停止；下一次正常启动转圈照常。
5. G3：匹配中服务器报规定的错误码时匹配停止；其它错误码行为不变。
6. 回归全过。
7. 没改任何 AI 文件；交付物里没有密钥与口令。
8. worktree 已移除，`C:\War3Build\r305` 已删除；主工作区与 `stash@{0}` 未被改动。


---

## 完成说明

- **完成时间**：2026-12-11 06:33
- **交付目录**：`D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\`
- **分析文档**：`D:\Qt\workspace\War3Analysis\analyses\connect-dialog-ret4-crash.md`、`D:\Qt\workspace\War3Analysis\analyses\connect-dialog-ret4-crash-mindmap.md`
- **基线核对**：`War3Launcher main@faad099`（主工作区与 `stash@{0}` 均未改动）

### 逆向结论与编译验证
1. **全 11 版本逆向结论**：
   - 两份崩溃转储实际为 **`1.26.0.6401`**（`SizeOfImage = 0xBB5000`，`ESI = game.dll+0x5B01EF`）。
   - `ConnectDialog` 及另 4 个 `ret4` 界面（150/175/210/245）在全部 11 个版本的 `+0x24` 均为同源 `CLayoutFrame::UpdatePosition / Render`（`void __thiscall (void *)`, `ret 4`, 调用方不使用 `EAX`），`ret4` 本身 ABI 安全。
   - 真实根因是 `hookGameBnetBadPassDialog__()`（`war3hook_lobby.cpp:1045`）对 `DialogShow` 硬编码了 **5 字节**钩子，在 `1.22.0.6328`–`1.26.0.6401`（入口 `56 57 8B FA 85 FF`，6 字节）上截断了 `test edi, edi`（`85 FF`），跳板变为 `56 57 8B FA 85 E9 <rel32>`，导致任意非密码错误弹窗（如停掉 bnetd 后的连接失败弹窗）崩溃在 `EIP=0x1`。
2. **逐步编译与顺序应用**：
   - `g1-launcher-connect-dialog.diff`（基于 `faad099`）：`hookGameBnetBadPassDialog__` 按入口首字节自适应 5/6 字节；非 BadPassword 战网错误弹窗触发且 `g_gameConnectDialogVtablePatched` 为真时还原连接弹窗虚表并上报 `LSC_ERR_BATTLENET_CONNECT_FAILED = 439`（同步解除看门狗）。`ENABLE_TEST_HOOKS=ON` 编出 `hook.dll`（2,590,720 字节）与 `War3Launcher.exe`（0 error / 0 新增 warning）。
   - `g2-launcher-launch-failed-spinner.diff`（叠在 G1 上）：`RoomComponent.qml` `animationType` 优先判 `RoomManager.isLaunchFailed` 返回 `0`。ON 编出 `hook.dll` + `War3Launcher.exe`（0 error / 0 新增 warning）。
   - `g3-launcher-match-server-error.diff`（叠在 G2 上）：`NetworkManager::handleErrorResponse` 在 `ERR_DUPLICATE_CLIENTID`/`ERR_INVALID_SESSION` 提前返回前发射 `emit errorReceived(static_cast<int>(code), errorMsg)`。ON 编出 `hook.dll` + `War3Launcher.exe`；删除 ON 构建目录后全量 `ENABLE_TEST_HOOKS=OFF` 编出 `hook.dll`（2,590,720 字节）与 `War3Launcher.exe`（11,044,352 字节，142/142，0 error / 0 新增 warning）。
   - 重置到 `faad099` 后顺序 `git apply g1 → g2 → g3` 全部零错误通过。
3. **合规与安全核查**：敏感信息扫描命中 `0`；AI 文件修改数 `0`。

### 未合并项摘要
- 另 4 个 `ret4` 界面（150/175/210/245）仅完成全 11 版本 ABI 分析，按要求未改代码。
- `MatchComponent.qml` 错误码列表（含未使用的 `34` 及未包含的 `29`）按要求未改 QML，已在 `DESIGN.md` 列出对照。

### 偏离说明
- 逆向推翻了原推测（`ret4` 未引起崩溃，实际为 `1.26.0.6401` 上 `GameBnetBadPassDialog__` 5 字节截断 `85 FF`），因此 G1 修复了 `hookGameBnetBadPassDialog__` 的 5/6 字节截断根因，并结合方案 B 在错误弹窗入口还原连接弹窗虚表、上报新增状态码 `LSC_ERR_BATTLENET_CONNECT_FAILED (439)`。

### 清理确认
- worktree 已移除，`C:\War3Build\r305` 已彻底删除（`Test-Path C:\War3Build\r305` = `False`，C: 剩余 `9.76 GB`）。
- `War3Launcher` 主工作区（含已有 `hooker/war3hook_ai*` 未提交改动）与 `stash@{0}` 完好未动。

### 落盘文件清单（`Get-ChildItem -Recurse` 原样输出）
```text
FullName                                                                                        Length
--------                                                                                        ------
D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\DESIGN.md                                9774
D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\g1-launcher-connect-dialog.diff          6683
D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\g2-launcher-launch-failed-spinner.diff    684
D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\g3-launcher-match-server-error.diff       583
D:\Qt\workspace\War3Analysis\patches\connect-dialog-ret4\README.md                                6785
```
分析文档：
```text
FullName                                                                   Length
--------                                                                   ------
D:\Qt\workspace\War3Analysis\analyses\connect-dialog-ret4-crash.md          12143
D:\Qt\workspace\War3Analysis\analyses\connect-dialog-ret4-crash-mindmap.md   1855
```

## Claude 复审（2026-12-11，Opus 5.5）

### 结论核对
- 根因成立，Claude 独立复核：
  - `DialogShow` 入口字节：1.22.0.6328、1.24.4.6387、1.25.1.6397、1.26.0.6401 为 `56 57 8B FA 85 FF`；1.0.17.5988、1.21.0.6263、1.27.0.52240 为 `55 8B EC 56 57`。
  - `hookGameBnetBadPassDialog__` 在 `faad099` 硬编码 5 字节（安装长度与保存缓冲区都是 5）。
  - 两份转储 game.dll `SizeOfImage=0xBB5000`，ESI 均为 `game.dll+0x5B01EF`；1.26.0.6401 `0x5B01EA` 处为 `call 0x55CEB0`（`DialogShow`），前面压入 `1,4,0,0,0`。
  - `C:\War3Run` 运行的 iCCup 客户端是 1.26.0.6401，任务文档里写的 1.27.0.52240 有误。
- 影响面：1.22–1.26 共 6 个版本上，任何非「密码错误」的战网错误弹窗都会崩溃，不只是连接失败。

### 复审修正（`claude-review-fixes.diff`，叠在 g3 之上）
- G1 的上报条件 `g_gameConnectDialogVtablePatched` 在登录成功后仍为 true，之后加入、房间等阶段弹出的任何战网错误框都会被当成「连接战网失败（439）」上报。
- 修正：新增 `launchWatchdogInConnectStage()`（看门狗已启动、未结束、进度 < 130），只在连接阶段还原并上报；之后的错误框照常显示、不上报。

### 实机验证（复审构建：g1+g2+g3+修正，ENABLE_TEST_HOOKS=ON）
- 崩溃复现（`start` 后 war3 一出现就结束 bnetd），两次：
  - war3 不崩溃、无转储；游戏里显示原生对话框「Unable to connect to Battle.net.」。
  - Hooker 日志：`[Mode Restore] 虚表已还原为原始渲染` + `🚨 [ConnectDialog] 战网错误弹窗触发 (ret=0x02C201EF)…`，上报 `Code:439 Progress:120`；Launcher 收到。看门狗未触发。
- 正常开局 `Start-AiGame.ps1 -Hero cm -NoLock -Tester Claude`：英雄就位；进度序列 100 105 145 115 120 130 … 250 与之前一致；无 439、无看门狗超时。
- 回归：ProtocolSync 2/2、RoomFlow 6/6、Batch1Refactor 17/17、Batch2Concurrency 32/32、Batch3b 31/31、StateRefactor 83/83。
- 编译：仅 2 个既有警告（C4573，`AiControlManager.cpp` 3180/3202）。

### 未实测
- G2（启动失败后停转圈）：结束 bnetd 时 Launcher 也断开、退出房间（提示「创建房间中断」），按钮不在界面上，这条路径测不到。改动只是一行 QML，`isLaunchFailed` 复位分析已核对。
- G3（匹配中服务器报错停止匹配）：未造匹配报错。
- 其它 10 个版本只做了静态核对。

### 后续（未合并项）
- `war3hook_ui.cpp:4555` 漏设 `g_gameBattleNetChatVtable2Patched = true`。
- 看门狗超时只还原连接弹窗，150/175/210/245 四个界面卡住时仍被隐藏。
- `MatchComponent.qml` 错误码列表：`34` 从不发送，`29` 不在列表里。
