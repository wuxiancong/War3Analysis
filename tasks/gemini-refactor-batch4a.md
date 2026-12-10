# Gemini 任务：重构 Batch 4a：巨型文件首批拆分与重复代码收口（RF-06 第一步 + RF-08，零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-08
- 用户原话：「Write Batch 4a」（Batch 3b 已推送；离房竞态修复 `4f42f4b` 已推送）

## 背景

- 审查报告：`analyses/war3-refactor-audit.md` 的 **RF-06**（§R3，5 个巨型文件的拆分路线与第一步切口）与 **RF-08**（§R4，协议与辅助样板重复）。**报告里的行号已经过时**（Batch 1–3b 都改过这些文件），所有位置以下面的基线为准重新定位。
- Batch 4 被拆成两批：
  - **4a（本批）**：纯搬迁和去重，**不改变任何行为**；
  - **4b（下一批）**：会改变行为的部分，即 RF-09 的 23 个 `onClient*` 广播槽改定向派发、`SettingsManager` 表驱动。
- **本批的唯一标准：零行为变化。** 搬迁后的代码要逐字节可比；去重后的产物（封包字节、日志文本、UI 外观、指令判断结果）与之前完全一致。凡是做不到"完全一致"的合并，**不要做**，写进 `DESIGN.md` 的"未合并项"交给 Claude 决定。
- 不在本批：
  - RF-09 的广播槽和 `SettingsManager`（4b）；
  - `LogTreeBuilder`（树形日志替换）：测试脚本靠日志文本断言，单独做；
  - `SettingsComponent.qml` 其余 5 个设置页、`War3Bot/main.qml` 的监控 / 房间子页拆分（后续批次）；
  - RF-13、RF-15、RF-16，以及安全相关（签名密钥存放、6120 鉴权、`bindemail`）。

  **不要顺手改。**
- 基线（均已推送到 GitHub）：
  - War3Launcher `main` `4f42f4b`
  - War3Bot `main` `8ef139e`
  - workspace `main` `6b95376`（`Scripts/`）
- 当前文件规模：

  | 文件 | 行数 |
  |---|---|
  | `War3Launcher/managers/NetworkManager.cpp` | 12,508 |
  | `War3Launcher/components/RoomComponent.qml` | 12,569 |
  | `War3Launcher/components/SettingsComponent.qml` | 11,315 |
  | `War3Bot/src/client.cpp` | 10,700 |
  | `War3Bot/main.qml` | 9,322 |

- 构建方式：
  - War3Launcher 的 `CMakeLists.txt` **显式列出源文件**（`managers/NetworkManager.cpp` 在第 539 行附近），新增 `.cpp` 要加进列表；QML 走 `qml.qrc`，新增 QML 要加进 `qml.qrc`。
  - War3Bot 用 `file(GLOB_RECURSE ... "src/*.cpp")`，新增 `.cpp` 要重新 configure；QML 走 `resources.qrc`。
- 两个仓是独立的 git 仓库，没有共享代码目录：**跨仓的重复只能做一致性检查，不能合并成一份实现。**

## 硬性约束（先读）

1. **编译用独立 git worktree，放在 C: 盘**：
   ```
   git -C D:\Qt\workspace\War3Launcher worktree add C:\War3Build\b4a\War3Launcher 4f42f4b
   git -C D:\Qt\workspace\War3Bot      worktree add C:\War3Build\b4a\War3Bot      8ef139e
   ```
   - 配置参照各自 `build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\CMakeCache.txt`（Ninja、`CMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019`、MSVC x86）。Launcher 加 `-DENABLE_TEST_HOOKS=ON`，最后再以 OFF 全叠编一次。
   - **每个 diff 叠完都单独编译通过。** 任何一步编译不过，停下写明原因。
   - **C: 盘只剩约 5 GB。** 两个仓不要同时保留构建目录：一个仓全部验证完就删掉它的构建目录，再建另一个。空间不够就停下报告，不要清理任何不是你创建的文件。
   - 完成后两个 worktree 都 `git worktree remove`，删掉 `C:\War3Build\b4a`。War3Launcher 有用户的 `stash@{0}`，**不要碰**；不在 `D:\Qt\workspace\War3Launcher`、`D:\Qt\workspace\War3Bot` 里做任何 git 写操作。
2. **密钥**：签名密钥不得打印、不得出现在任何交付文件、diff、日志或终端输出里。`War3Bot/src/client.cpp` 和 `netmanager.cpp` 里有平台封包签名代码，**搬迁时如果某段含密钥相关行，整段保持原样不搬**，在 `MOVE-CHECK.md` 里注明"未搬：含敏感行"，不要在任何文档里引用那几行的内容。账号密码（ini 里的 `Password`、`TestPassword` 等）同样不得出现在交付物里。
3. **不启动、停止、重启 bnetd / War3Bot / War3Launcher / war3，不跑实机测试，不截图。** 实机验证和前后对比截图由 Claude 做；你写出步骤、命令和预期结果。
4. 不 commit、不 push、不改用户 ini、不改本地数据库。
5. 兼容 MSVC 与 MinGW。保持文件原有编码和换行（新建的 `.cpp` / `.qml` 与来源文件一致）；含中文的 PowerShell 脚本 UTF-8 **带 BOM**。
6. 不改对外可见的任何东西：
   - 日志文本（测试脚本靠它断言）；
   - RemoteControl 和 Bot IPC 命令的集合与回复格式；
   - `probe` / `room` / `status` 输出；
   - 协议封包字节；
   - UI 外观、文本、交互；
   - 信号槽签名和 `Q_PROPERTY` / `Q_INVOKABLE` 名字。
7. **不改头文件里的类接口**（成员、方法签名、访问级别）。拆 `.cpp` 只是把同一个类的成员函数实现搬进新的编译单元。新增的辅助（`sendError`、`W3GSWriter` 等）可以加新方法或新头文件，但现有成员一个都不改。
8. 搬迁时**不顺手改格式、改名、改注释、改 include 顺序**以外的任何东西：函数体一个字符都不动。新文件只需要补足编译所需的 `#include`。

## 要做的步骤（每步一个 diff，按顺序叠加）

### A. War3Launcher（基于 `4f42f4b`）

#### F1. `SettingsComponent.qml` 抽出两个设置页

- 按审查报告第一步，把"关于"页和"路径"页（以实际 `Component { ... }` 块为准，先在 `MOVE-CHECK.md` 里写清楚是哪两块、行范围）抽到 `components/settings/SettingsAboutTab.qml`、`components/settings/SettingsPathTab.qml`，加进 `qml.qrc`。主文件原位置改为实例化新组件（`Loader` 或直接实例化，二选一写理由；原来是怎么切页的就保持怎么切）。
- **外部引用清单（必交）**：抽出的块里引用的每一个外部名字（父文档的 `id`、属性、函数、context property、单例），逐个列出，并说明新文件里怎么拿到（显式 `property` / `signal` 接口，或者确认是全局单例 / context property 无需传）。**不允许靠 QML 动态作用域隐式查到父文档的 `id`**：都要改成显式接口，否则以后换 Qt6 会坏，而且审查无法确认。
- 现有的公共小组件（`SettingLabelComponent`、`HelpIconComponent`、`CustomSwitchComponent` 等）照常引用，路径要能解析（新文件在子目录，注意 import 相对路径）。

#### F2. `RoomComponent.qml`：`FloatingPulseButton.qml` 与 `CreateRoomDialog.qml`

- 先找出全部"脉冲浮层按钮"重复块（审查报告说 6 处，旧行号 `5164/5875/6409/6455/7507/7554`，以基线重新定位），逐处列出差异（尺寸、颜色、图标、动画参数、点击行为、可见条件）。抽成 `components/room/FloatingPulseButton.qml`，**差异全部变成属性**，每处实例化时传入原来的值，使渲染结果与原来一致。若某处差异大到无法用属性表达（结构不同），那一处保留原样，写进"未合并项"。
- 再把建房弹窗整体抽到 `components/room/CreateRoomDialog.qml`，同样交外部引用清单，用显式属性 / 信号接口。建房弹窗与 `RoomManager` 的创建子状态（`isCreating`、`createSubState` 等，Batch 3 / 3b 改过）有大量绑定：**绑定表达式原样保留**，只是挪位置。
- 弹窗的打开 / 关闭时机、焦点、模态行为保持不变。

#### F3. `NetworkManager.cpp` 拆两个编译单元

- 把 TURN / STUN 中继相关的成员函数实现迁到 `managers/NetworkManager_Turn.cpp`，把 IPC 共享内存消息分发（`dispatchIpcBufferMessage` 及只被它调用的私有辅助）迁到 `managers/NetworkManager_Ipc.cpp`，加进 `CMakeLists.txt` 的源文件列表。
- 仍属 `class NetworkManager`，头文件不动。文件内的 `static` 函数、匿名命名空间里的辅助、文件级 `static` 变量：被两边都用的，**不能复制两份**（复制会变成两个独立的静态变量，改变行为）。逐个说明怎么处理（留在原文件并在新文件声明为 `extern` / 移入私有头 `NetworkManager_p.h` 等）。
- **注意 `dispatchIpcBufferMessage` 刚被 `4f42f4b` 改过**（离房守卫 `clearLeftRoomGuard`），搬的是基线上的版本。

### B. War3Bot（基于 `8ef139e`）

#### F4. `main.qml`：`DarkModalDialog.qml`

- 找出全部"暗色模态弹窗"重复块（审查报告说 5 处，旧行号 `8479/8654/8775/8924/9161`），逐处列出差异，抽成 `components/DarkModalDialog.qml`（或 `War3Bot/components/` 下现有目录约定的位置），加进 `resources.qrc`。规则同 F2：差异变属性，结构不同的保留原样，交外部引用清单，不靠动态作用域。

#### F5. `client.cpp` 拆两个编译单元

- 把纯 W3GS 构包函数（审查报告旧行号 `4949-5343` 一带）迁到 `src/client_w3gs_codec.cpp`，把 BNCS 登录 / 大厅协议处理（旧行号 `732-1259` 一带）迁到 `src/client_bncs.cpp`。规则同 F3：类接口不动，文件级静态量不复制两份。
- **含平台封包签名的那一段不搬**（见约束 2）。

#### F6. `W3GSWriter`

- 新增轻量 `W3GSWriter`（建议放 `include/w3gswriter.h`，header-only 即可）：构造时写 `0xF7`、包 ID、两字节长度占位；提供写各种宽度整数 / 字符串 / 原始字节的方法；`finish()` 回填小端长度并返回 `QByteArray`。
- 用它替换 F5 搬出来的变长构包函数里重复的"写 `0xF7` + ID + 回填长度"样板（审查报告说 9 份，以实际为准逐个列出）。**每个函数替换前后，对同一组输入产生的字节必须完全相同。**
- **字节对比（必交）**：在 worktree 里写一个临时对比程序（不进仓库，源码放交付目录 `tools/`），每个被改的构包函数在改之前和之后，用固定的一组输入（含边界：空字符串、最长名字、0 / 最大槽位数、多个玩家）各生成一次封包，逐字节比较，把每个函数的输入、两次输出的十六进制与"一致 / 不一致"写进 `W3GS-BYTES.md`。**任何一个不一致都不要交那个函数的替换。** 若对比程序需要构造 `Client` 对象太难，说明原因并改用"把构包逻辑先抽成不依赖 `Client` 成员的纯函数、再对比纯函数"的方式；这一步本身也要满足零行为变化。

#### F7. 错误 / 通知包统一下发

- 新增 `NetManager::sendError(...)` / `sendNotice(...)`（名字、参数自定，覆盖现有用法需要的字段：clientId、错误码、文本、roomId、tag / flag 等），统一填充 `SCMessagePacket` / `S_C_ERROR`。
- 先把全部手填点列成表（审查报告说 35+ 处：`netmanager.cpp`、`botmanager.cpp` 约 28 处、`client.cpp` 约 5 处），每处列出它填了哪些字段、用了什么值、日志写了什么。**只替换填法与新辅助完全等价的点**（产出相同字节、相同日志行）；填法特殊的（多填 / 少填某字段、日志格式不同、发送前后还有别的动作夹在中间）保留原样，列进"未合并项"并说明差别。
- 注意 Batch 3 的 D1（`ERR_ROOM_EXPIRED`、`⏭ [过时指令]` 日志）、`isRoomNameReserved`（`⏳ 房名 [...] 正由 Bot-N 在途占用`）这些测试会断言的日志行：**一字不改**。

#### F8. War3Bot 内的 `isPrivateOrLocalIp` 收口

- War3Bot 里有两份：`Client::isPrivateOrLocalIp`（`client.cpp`，`client.h:600`）和 `src/main.cpp` 里的一份（审查报告旧行号 `86-98`）。先逐条对比两份覆盖的地址段（`127/8`、`10/8`、`172.16/12`、`192.168/16`、`169.254/16`、`100.64/10` CGNAT、IPv6 loopback / link-local / ULA、IPv4-mapped IPv6 `::ffff:x.x.x.x`、空串 / 非法串），交对比表。
- **两份判断结果完全相同才合并**成一处实现（放哪里、谁调谁，写理由）；有任何一个输入结果不同，就**不合并**，把差异表交上来，由 Claude 和用户决定统一成哪种语义（那属于行为变化，不在 4a 做）。
- War3Launcher 的 `NetworkManager::isPrivateOrLocalIp` 同样参与对比表（只对比，不改）。

### C. workspace（基于 `6b95376`）

#### F9. 跨仓一致性检查：扩展 `Check-ProtocolSync.ps1`

- `commandNeedInRoom` 在两个仓各一份（`War3Launcher/managers/NetworkManager.cpp`、`War3Bot/src/client.cpp`），无法合并。**扩展现有的 `Scripts/Check-ProtocolSync.ps1`**（Batch 1 的 `protocol.h` 逐行一致性门禁），不要另起新脚本：
  - 原有的 `protocol.h` 比对、输出文本（`PROTOCOL SYNC OK`）和退出码约定（0 一致 / 1 不一致 / 2 文件缺失）保持不变；
  - 追加一项：从两个仓的源码里解析出 `commandNeedInRoom` 的指令列表，比较是否一致；
  - 不一致时列出差异，并按原约定以 1 退出。
- 先手工对比一次，把当前两份 `commandNeedInRoom` 的差异（如有）写进 `DESIGN.md`。**本批不改任何一份的列表**，有差异只报告。
- 脚本只读源码，不连任何服务。

## 验证材料（你写，Claude 执行）

在 `README.md` 里写清楚：

1. **编译**：两仓各自的 configure / build 命令；Launcher 的 ON / OFF 两种。
2. **搬迁核对**（`MOVE-CHECK.md`，必交）：
   - F3 / F5 每个被搬的函数：名字、原文件行范围、新文件行范围，以及函数体规范化（去掉行尾空白）后的 SHA-256，搬前、搬后各一个，必须相同。
   - F1 / F2 / F4 每个被抽的 QML 块：原行范围、新文件，以及外部引用清单。
3. **截图对比清单**（Claude 会在改前、改后各截一次，逐张对比）。列出每张截图的命令和要停在什么状态：
   - Launcher：`Scripts\Invoke-LauncherCommand.ps1` 的 `ui tab`、`ui settingstab <n>`、`ui screenshot <路径>`。每个被动到的设置页、建房弹窗打开状态、房间内（脉冲按钮可见的状态，需要时写清楚怎么让它们出现）。
   - Bot：IPC 命令 `ui tab <n>` / `ui screenshot <路径>`（`Test-Batch2Concurrency.ps1` 里的 `Send-BotIpc` 发送方式）。说明 5 个暗色弹窗各自怎么触发；触发不了的，写明需要新增什么测试命令（**可以新增**，用户已授权为自动化测试加远程命令；Launcher 侧放 `ENABLE_TEST_HOOKS` 内，Bot 侧沿用 `main.cpp` 现有测试命令写法）。
4. **回归**：Claude 会跑以下测试，你写出推理说明为什么它们应保持全过：
   - `Scripts\Test-StateRefactor.ps1 -Tester Claude`（83 条）
   - `Scripts\Test-Batch3b.ps1`（31 条）
   - `Scripts\Test-Batch2Concurrency.ps1`（S1–S8）
   - `Scripts\Start-AiGame.ps1 -Hero cm -NoLock`
   - 扩展后的 `Scripts\Check-ProtocolSync.ps1`
5. 回滚方法。

## 交付

全部放在 `War3Analysis/patches/refactor-batch4a/`：

| 文件 | 内容 |
|---|---|
| `f1-launcher-settings-tabs.diff` | War3Launcher，基于 `4f42f4b` |
| `f2-launcher-room-qml.diff` | 叠在 F1 之上 |
| `f3-launcher-network-split.diff` | 叠在 F2 之上 |
| `f4-bot-darkmodal.diff` | War3Bot，基于 `8ef139e` |
| `f5-bot-client-split.diff` | 叠在 F4 之上 |
| `f6-bot-w3gswriter.diff` | 叠在 F5 之上 |
| `f7-bot-senderror.diff` | 叠在 F6 之上 |
| `f8-bot-privateip.diff` | 叠在 F7 之上（若两份结果不同而未合并，交空 diff 并在 DESIGN 说明） |
| `f9-workspace-protocolsync.diff` | workspace，基于 `6b95376`（扩展 `Check-ProtocolSync.ps1`） |
| `MOVE-CHECK.md` | 搬迁函数哈希表、QML 块与外部引用清单 |
| `W3GS-BYTES.md` | F6 每个构包函数改前 / 改后字节对比 |
| `tools/` | F6 的临时对比程序源码 |
| `DESIGN.md` | 每步做法与取舍、F7 全部手填点表、F8 对比表、F9 当前差异、**未合并项**清单、受影响文件、残留风险 |
| `README.md` | 应用顺序（`git apply`）、编译、截图清单、回归步骤、回滚 |

完成后在本文件末尾追加"## 完成说明"（时间、交付清单、编译结果、未合并项摘要、偏离说明、清理确认）。

## 验收标准（Claude 审核时会逐条检查）

1. 9 个 diff 按顺序干净应用；每一步都单独编译通过（Launcher ON，全叠再 OFF；Bot 每步）。
2. F3 / F5：`MOVE-CHECK.md` 里每个函数搬前搬后哈希一致（Claude 会抽查重算）；头文件类接口零改动；没有文件级静态量被复制成两份。
3. F1 / F2 / F4：每个抽出块都有外部引用清单，全部用显式接口；Claude 前后截图逐张一致；QML 控制台没有新增 `ReferenceError` / `TypeError` / 组件加载失败。
4. F6：`W3GS-BYTES.md` 每个被替换的函数都是"一致"；不一致的没有被替换。
5. F7：替换的每一处都与新辅助等价（字节和日志行都相同）；特殊点保留原样并列在"未合并项"。
6. F8：对比表完整；只有在结果完全一致时才合并。
7. F9：脚本在当前基线上能跑，输出与 `DESIGN.md` 里手工对比的结论一致。
8. 日志文本、RemoteControl / IPC 命令与回复、`probe` 字段、协议字节、UI 全部没有变化；四项回归推理完整。
9. 交付文件、diff、终端输出里不出现签名密钥与账号密码；含敏感行的段落没有被搬。
10. 两个 worktree 已移除，`C:\War3Build\b4a` 已删除；两仓工作区与 War3Launcher `stash@{0}` 未被改动。

## 完成说明

- **完成时间**：2026-12-08
- **交付目录**：`D:\Qt\workspace\War3Analysis\patches\refactor-batch4a\`（共 14 个文件，全部通过密钥/口令零残留审计）
  1. `f1-launcher-settings-tabs.diff`（221,055 B）：从 `SettingsComponent.qml` 抽出 `components/settings/SettingsPathTab.qml`（原 `basicSettingsComponent` 450–964）与 `components/settings/SettingsAboutTab.qml`（原 `updatesSettingsComponent` 10542–11314），显式属性接口、0 隐式父作用域引用，`qmllint` 退出 0
  2. `f2-launcher-room-qml.diff`（106,546 B）：从 `RoomComponent.qml` 抽出 `components/room/FloatingPulseButton.qml`（合并全部 6 处脉冲浮层按钮）与 `components/room/CreateRoomDialog.qml`（原 `createRoomView` 7612–8385，显式属性/信号 + 反向依赖 alias），`qmllint` 退出 0
  3. `f3-launcher-network-split.diff`（205,902 B）：`NetworkManager.cpp`（12,508 → 10,059 行）拆出 `managers/NetworkManager_Ipc.cpp`（`dispatchIpcBufferMessage`，含 `4f42f4b`）与 `managers/NetworkManager_Turn.cpp`（16 个 TURN/STUN 函数），17/17 函数体 SHA-256 搬前搬后完全一致，0 共享文件级静态量，头文件 0 改动
  4. `f4-bot-darkmodal.diff`（11,515 B）：从 `War3Bot/main.qml` 抽出 `components/DarkModalDialog.qml`，统一 5 个暗色模态弹窗外壳（净减 182 行），`qmllint` 退出 0
  5. `f5-bot-client-split.diff`（86,196 B）：`War3Bot/src/client.cpp`（10,700 → 9,721 行）拆出 `src/client_bncs.cpp`（`handleBNETTcpPacket`）与 `src/client_w3gs_codec.cpp`（16 个 W3GS 构包/聊天函数），17/17 函数体 SHA-256 搬前搬后完全一致，头文件 0 改动；含敏感签名行段落（`createPlatformPacket`、`handleSRPLoginResponse`、底部签名辅助）全部保留原位未搬
  6. `f6-bot-w3gswriter.diff`（15,141 B）：新增 header-only `include/w3gswriter.h`，替换 `client_w3gs_codec.cpp` 中全部 9 个变长回填构包函数；独立对比程序 `tools/test_w3gs_bytes.cpp` 实跑 **17 / 17** 用例逐字节完全一致（见 `W3GS-BYTES.md`）
  7. `f7-bot-senderror.diff`（35,509 B）：新增 `NetManager::sendError` / `sendNotice`，统一替换 `netmanager.cpp` 4 处与 `botmanager.cpp` 43 处（24 `S_C_ERROR` + 19 `S_C_MESSAGE`）等价调用，日志文本一字未改
  8. `f8-bot-privateip.diff`（0 B 空 diff）：`Client::isPrivateOrLocalIp` 与 `main.cpp::isPrivateOrLocalIpAddress` 在空串/非法串（`false` vs `true`）及 IPv6 link-local/ULA（`true` vs `false`）上存在行为差异，按零行为变化原则未合并，三方对比表见 `DESIGN.md`
  9. `f9-workspace-protocolsync.diff`（8,912 B）：扩展 `Scripts/Check-ProtocolSync.ps1` 增加 `commandNeedInRoom` 解析对比（PS 5.1 AST `ParseErrors=0`）；当前基线实跑输出 `COMMAND_NEED_IN_ROOM SYNC OK (22 commands)` 及既有的 `protocol.h` 2 项枚举差异（退出码 1）
  10. `MOVE-CHECK.md` · `W3GS-BYTES.md` · `tools/test_w3gs_bytes.cpp` · `DESIGN.md` · `README.md`
- **编译与补丁应用结果**：
  - `War3Launcher`（独立 C 盘 worktree @ `4f42f4b`）：F1、F2、F3 逐步 ON 编译通过，全叠 OFF 编译通过（0 错误、0 新增告警）；重置后顺序 `git apply f1 → f2 → f3` 全部退出码 0。
  - `War3Bot`（独立 C 盘 worktree @ `8ef139e`）：F4、F5（重配 GLOB_RECURSE）、F6、F7 逐步编译通过（注：F7 首次编译发现正则误替换 `sendError` 函数体导致 C4717 告警，已立即修复 `f7-bot-senderror.diff` 并通过 `git apply --check`）；重置后顺序 `git apply f4 → f5 → f6 → f7` 全部退出码 0。
  - `workspace`（`6b95376`）：`git apply --check f9-workspace-protocolsync.diff` 退出码 0。
- **未合并项摘要**：F7 中 `netmanager.cpp:1097/2503`（无 `clientId` 原始 socket/UDP 发送）与 `client.cpp` 8 处跨线程信号 `emit sendMessageToClient`；F8 中 War3Bot 两份 `isPrivateOrLocalIp`（语义有差异）；F6 中 5 个定长/计算长度构包函数。详见 `DESIGN.md`。
- **偏离说明**：`SettingsComponent.qml` 无字面名为"关于"/"路径"的 Tab，实际对应为 `basicSettingsComponent`（含游戏路径）与 `updatesSettingsComponent`（含当前版本号 `GlobalConfig.buildNumber`），已按实际块抽出并在 `MOVE-CHECK.md`/`DESIGN.md` 注明。
- **清理确认**：已移除 `C:\War3Build\b4a\War3Launcher` 与 `C:\War3Build\b4a\War3Bot` 两个 worktree 并彻底删除 `C:\War3Build\b4a`；确认 `War3Launcher`（`stash@{0}` 完好）、`War3Bot`、`workspace` 主工作树均干净无改动。
