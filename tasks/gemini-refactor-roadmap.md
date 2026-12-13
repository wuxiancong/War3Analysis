# Gemini 重构总任务书：Batch 6e 之后的全部重构（按顺序自己做完，每批出补丁）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-13
- 用户原话：「帮我写一份文档，将接下来的重构任务完全交给Gemini」
- 这份文件是**唯一入口**。从 6e 做到 6k，一批做完写完成说明，接着做下一批，不用等 Claude 派单。
- Claude 只做三件事：应用补丁、实机测试、经用户同意后提交推送。实机结果写回本文件每批的「Claude 复核」。

---

## 0. 先读

| 文件 | 为什么 |
|---|---|
| `tasks/gemini-refactor-batch6e.md` | 6e 的完整说明，本文件第 3 节只列要点 |
| `tasks/gemini-refactor-batch6a.md` | C++ 巨型函数拆分的写法：静态函数、私有成员、`DESIGN.md` 记未合并项 |
| `tasks/gemini-refactor-batch6d.md` 的「前几批的教训」和「复核」 | QML 拆分的 7 条硬检查，最后一条是 6d 才发现的同名传参绑定环 |
| `analyses/war3-refactor-audit.md` | 审查总表（RF-01～RF-16 已全部做完，只当背景看） |
| `analyses/war3-startup-popup-dialogs.md` 最后一节 | 6f 要搬动的 `DialogShow` 钩子刚改过，知道它在干什么 |

## 1. 批次总表（按顺序做）

| 批 | 仓库 | 对象 | 现在 | 依赖 | 风险 |
|---|---|---|---|---|---|
| 6e | 双仓 | `AiControlManager::handleRemoteCommand`、War3Bot `main()` | ≈1,170 / ≈1,175 行 | 无 | 中 |
| 6f | Launcher | `hooker/war3hook_lobby.cpp` 按钩子拆成 4 个文件 | 6,150 行 | 无（`CMakeLists.txt` 与 6g 相邻） | 中 |
| 6g | Launcher | `hooker/war3hook_ui.cpp` 按钩子拆成 4 个文件 | 5,741 行 | 以 6f 补丁为基线（`CMakeLists.txt`） | 中 |
| 6h | War3Bot | `MatchStatsProvider::loadMatch` | 2,751 行 | 无 | 高：先建等价校验 |
| 6i | 双仓 | QML：War3Bot `StatsPage.qml`、Launcher `SettingsControlTab.qml`、War3Bot `main.qml` 底部弹窗 | 4,556 / 3,524 / 1,808 行 | 6h 之后（`StatsPage` 调 `loadMatch`，实机一起测） | 高：QML 无编译错误 |
| 6j | War3Bot | 6 个 300～530 行函数 | 见第 8 节 | 6e 之后（同仓） | 中 |
| 6k | Launcher | 4 个 400～510 行函数 | 见第 9 节 | 6e 之后（同仓） | 中 |

每批**以当时 `origin/main` 为基线**；表里写了依赖的，以前一批的补丁叠在基线上再做，并在 `README.md` 写清「先应用哪个补丁」。Claude 拒收某一批时，后面依赖它的批次要重做补丁，所以**依赖越少越好**：一批只动它名单里的文件。

## 2. 每批都一样的规则

### 2.1 分工与边界

- **只出补丁**：`git apply` 可用的 diff，放 `War3Analysis\patches\refactor-batch6X\`。不改主工作区、不提交、不推送、不建分支推到远端。
- **不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3；不连 6112 / 6116 / 6120 / `war3bot_ipc`；不往 `C:\War3Run` 复制任何东西；不访问任何远程服务器。离线工具（编译、比对脚本、读本地存档副本）可以跑。
- **不碰**：War3Launcher `stash@{0}`（不 `git stash`）；别人的未提交改动（目前是 Launcher `workers/CrashWorker.{h,cpp}`，开工时 `git status` 再看一遍，全部排除）；`hooker/war3hook_ai*`（打野 / 对线 AI，不排）；`translations*/`；War3Bot `test/`、`updates/`。
- **安全**：Bot 签名密钥、6120 鉴权、账号口令、MySQL 口令只搬不改，补丁和文档里不能出现原文。
- 工作目录 `C:\War3Build\b6X`（浅检出 + sparse checkout；本机可用内存小，`git worktree add` 失败过），编译 `-j2`，做完删掉。

### 2.2 零行为变化

- 日志文本（emoji、树形前缀 `├─ │ └─`、空格）、日志顺序与目标文件、RemoteControl / IPC 回复、协议字节、信号发射顺序、对象创建与销毁顺序、钩子安装 / 卸载顺序一律不变。
- 不做「顺手修复」：疑似 bug 记进 `DESIGN.md`「疑似 bug」。
- 做不到完全一致的地方不要硬改，写进 `DESIGN.md`「未合并项」，Claude 决定。

### 2.3 每批必交

```
patches/refactor-batch6X/
  <编号>-<说明>.diff        每个可独立应用的块一个
  tools/verify_batch6X.py   自动检查，任何一项失败退出码非 0；只依赖本目录和基线检出，Claude 要能原样重跑
  MOVE-CHECK.md             每块：原行范围、新文件 / 新函数与行数、各项检查原样输出
  DESIGN.md                 接口设计、未合并项、疑似 bug、实机验证清单
  README.md                 基线提交、应用顺序、git apply --check / git apply 原样输出、编译输出摘要
```

- 6d 的 `verify` 依赖没交付的中间文件，Claude 重跑不了。**`verify` 只能读基线检出和本目录里的东西**，跑法写进 `README.md`。
- 分析总结另存 `War3Analysis\analyses\refactor-batch6X-<主题>.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。
- 做完在本文件该批的「完成说明」写：已完成、交付文件名与大小、`verify` 结果一行、需要 Claude 特别注意的点。

### 2.4 C++ 批次的检查（6e、6f、6g、6h、6j、6k）

1. **搬移等价**：原代码与新代码逐行比对（去缩进），差异只允许是签名 / 调用行、`return` 的机械改写、变量改成参数或上下文字段。意外差异行数必须是 0，非 0 逐行列出。
2. **字符串字面量多重集**：原函数（或原文件）与拆分后全部新代码的字符串字面量多重集完全相同（含 `QStringLiteral`、`QLatin1String`、`tr`、`L"..."`、`"..."`）。
3. **顺序**：分支 / 步骤 / 钩子的执行顺序表，拆分前后相同。
4. **预处理块**：每个 `#if/#ifdef/#else/#endif` 包住的内容拆分前后相同；不能因为搬家让 MinGW、非测试构建、`ENABLED_LOG` 关闭时多编或少编代码。
5. **编译**：MSVC 32 位 Release（`vcvarsall x86`，Ninja）。Launcher 再用 MinGW 32 位 Release（`build\Desktop_Qt_5_15_2_MinGW_32bit_Release`，`PATH` 前面加 `D:\Qt\Tools\mingw810_32\bin`，用 `D:\Qt\Tools\Ninja\ninja.exe`）至少编到所有改动过的 `.obj`；它本来就编不过的部分记原样输出，不为此改代码。War3Bot 只有 MSVC 构建目录。
6. **符号**：被搬走的 `static` 函数 / 变量，不能因为跨文件被改成非 `static` 后撞名；新增的跨文件声明只放 `hooker/war3hook_internal_*.h`（Launcher）或对应 `include/*.h`（War3Bot），列进 `MOVE-CHECK.md`。

### 2.5 QML 批次的检查（6i）

把 `gemini-refactor-batch6d.md`「前几批的教训」6 条全部做进 `verify`，再加第 7 条：

7. **同名传参**：新文件里每一处 `X: X`（冒号两边同名），`X` 必须是**本文件**的 `id`；如果 `X` 是本文件根对象的属性，必须写成 `<根 id>.X`。QML 名字查找先查本文件 id，再查被绑定对象自己的属性：右边会解析成对象自己的同名属性，形成绑定环，值为 `null`，而且没有编译错误（6d 的 `RoomLobbyView.qml` 就是这样）。命中即失败。

另外：每个新文件用 Qt 5.15 的 `qmlscene` 或一个最小加载器**实际加载一次**（单例用桩），把加载期警告原样贴进 `MOVE-CHECK.md`；`qmllint` 只查语法，不算数。

---

## 3. Batch 6e：RemoteControl 命令分发 + War3Bot `main()`

完整说明见 `tasks/gemini-refactor-batch6e.md`，照它做，完成说明写在那个文件里，本文件只登记一行。要点：

- E1：`AiControlManager::handleRemoteCommand` 按命令组抽私有成员到新文件 `managers/AiRemoteCommands.cpp`，**判断顺序就是语义**（`items` 等命令名在两处出现），回复字符串一个字符都不能变。
- E2：War3Bot `main()` 的 `processCommand` lambda（≈470 行）抽到 `src/main_commands.cpp`，其余各段按注释抽成 `main.cpp` 里的 `static` 函数；单例首次访问顺序、`aboutToQuit` 连接、Logger 析构前恢复消息钩子的顺序不能变。

## 4. Batch 6f：`hooker/war3hook_lobby.cpp` 拆文件

**为什么现在能做**：启动弹窗过滤已经合入（Launcher `4f0a200`），这两个文件没人在改了。

现状：6,150 行，按 `// ====… // GameXxx Hook 实现` 分成 35 段，每段是一个钩子的 `find/hook/unhook` + `__declspec(naked)` / `__attribute__((naked))` 跳板 + `doSomeThings…`。

**按段整体搬家，不改段内任何一行**：

| 新文件 | 段（以基线里的段标题为准） |
|---|---|
| `hooker/war3hook_lobby_ingame.cpp` | `GameEventDispatchInGame_`、`GameEnqueuePlayerAction_`、`GameChatRecipientInGame_` |
| `hooker/war3hook_lobby_bnet.cpp` | `GameBnetLoginEmailPanel_`、`GameBnetBadPassDialog__`（含刚加的 `findGameDialogKeyBeforeCall` / `isSilentSkippableGameDialogKey` / `logAutoLoginPasswordBoxState`）、`GameLogPasswordMixedCase`、`GameRegPasswordMixedCase`、`GameValidateIllegalChars` |
| `hooker/war3hook_lobby_glue.cpp` | `GameLobbyNewsInformation`、`GameLobbyHotkeyRebinding`、`GameLobbySendChatMessage`、`GameLobbyEnterCustomGame`、`GameCustomGameJoinMyRoom`、`GameCustomGameFillMyList`、`GameGetFirstVisibleIndex`、`GameCustomGameCreateRoom`、`GameCustomGameEnableHost`、`CompletedGamesListUpdate` |
| `hooker/war3hook_lobby_netevent.cpp` | `GameRoom_SendChatMessage`、`GameRoomPlayerJoinNotify`、`GameRoomPlayerLeftNotify`、`GameNetEvent*`（`SlotInfoJoin`、`__PlayerInfo`、`PlayerLoaded`、`____SlotInfo`、`CountdownStart`、`CountdownEnd`、`InGameAction`、`GetAdvListEx`、`ChatFromHost`、`Broadcasting`、`CheckMapSize`）、`GameUpdateSlotTextFrames` |
| 留在 `war3hook_lobby.cpp` | 文件头、第一段之前的共用部分（`LobbyInlineHookDesc` 与安装 / 卸载辅助）、`EnterCriticalSectionWrap`，以及任何被两个以上新文件用到的 `static` 辅助 |

规则：

1. 文件内 `static` 辅助函数 / 变量 / `LobbyInlineHookDesc` 常量只被一个新文件用到 → 跟着搬；被多个用到 → 留在 `war3hook_lobby.cpp`，去掉 `static`，声明加进 `war3hook_internal_hooks.h`，并在 `MOVE-CHECK.md` 列出。不要复制两份。
2. naked 跳板的 MSVC / GCC 两套实现原样搬，`#if defined(_MSC_VER)` / `#elif defined(__GNUC__)` 结构不变。GCC 版里用 `"m"(符号)` 引用的符号，搬家后仍须在同一编译单元可见（必要时只加 `extern` 声明，不改汇编）。
3. 新文件的 `#include` 与原文件一致（`war3hook_internal.h` 等），`CMakeLists.txt` 在 `hooker/war3hook_lobby.cpp` 旁边登记新文件。
4. 段顺序：同一新文件里各段保持原文件中的先后顺序。
5. `verify`：第 2.4 节 6 项，另外按段对比：每段在原文件的文本 == 在新文件里的文本（逐字节，除了去掉 / 增加 `static` 的那几行，列出）。

## 5. Batch 6g：`hooker/war3hook_ui.cpp` 拆文件

同 6f 的规则。**以 6f 补丁为基线**（`CMakeLists.txt` 相邻行）。

| 新文件 | 段 |
|---|---|
| `hooker/war3hook_ui_mainmenu.cpp` | `GameMainMenuUIInitFrames`、`GameMainMenuBnetDisabled`、`GameMainMenuUIHideFrames`、`GameMainMenuUIUnregister`、`GameMainMenuLockingCount`、`GameMainMenuUIAlphaCheck`、`GameMainMenuFrameVtable_` |
| `hooker/war3hook_ui_bnet.cpp` | `GameBnetMainUIHideFrames`、`GameBnetMainUIBackground`、`GameBnetChatUIHideFrames`、`GameBnetJoinUIHideFrames`、`GameBnetLoginUIInitFocus`、`GameConnectDialogVtable_`、`GameBattleNetMainVtable_`、`GameBattleNetChatVtable1`、`GameBattleNetChatVtable2`、`GameBattleNetJoinVtable_`、`GameBattleNetRoomVtable_` |
| `hooker/war3hook_ui_engine.cpp` | `GameMasterCleanupProcess`、`GameWindowDestroyProcess`、`GameGlobalConfigFloatGet`、`GameGlobalConstStringGet`、`GameElementHitTestResult`、`GameRoomCountdownTicking`、`GameLoadingProgressValue`、`GameGlobalFrameDefLookup` |
| `hooker/war3hook_ui_ingame.cpp` | `GamePrimaryGameUIVtable_`、`GameChatEditBarUIVtable1`、`GameChatEditBarUIVtable2`、`GameCamerasHandleVtable_` |
| 留在 `war3hook_ui.cpp` | 文件头和共用部分 |

注意：`modifyGameConnectDialogVtableRenderAddress` 定义在 `war3hook_ui.cpp`（`ConnectDialogVtable_` 段），被 `war3hook_lobby.cpp` 的 `BadPassDialog` 段调用（6f 之后在 `war3hook_lobby_bnet.cpp`），跨文件可见性要核对，声明保持在 internal 头文件里。

## 6. Batch 6h：`MatchStatsProvider::loadMatch`（War3Bot，2,751 行）

**先建校验，再拆**。这是整个计划里最容易「看着对、数据错」的一块：战绩页所有数字都从这里出来。

### 6.1 等价校验工具（先交这个）

- 放 `patches/refactor-batch6h/tools/`：一个独立的 Qt 控制台程序（自己的 `CMakeLists.txt`，构建目录在 `C:\War3Build\b6h`），只编译 `src/matchstatsprovider.cpp` + 桩：
  - `BotManager::instance()` 返回 `nullptr`，`Logger` 等依赖给空实现；不改 War3Bot 源码去迁就它。
  - 输入：本地对局存档的**副本**。原件在 `C:\War3Run\War3Bot\data\player_actions\*\match_*.dat`（目前 100 个，163 KB），先整个目录复制到 `C:\War3Build\b6h\data`，只读副本。
  - 输出：对每个存档调用 `loadMatch(path)`，把 `QVariantMap` 规范化成 JSON（键排序；浮点用 `%.17g`；`QVariantList` 保持顺序），一个存档一行或一个文件。
- 拆分前用基线编一次、拆分后编一次，两份输出**逐字节相同**才算通过。`MOVE-CHECK.md` 写存档数、总字节、两份输出的 SHA-256。
- `__live__:` 分支（实时对局）离线跑不到，`DESIGN.md` 写明它只靠 2.4 节的逐行等价兜住，交给 Claude 实机看战绩页实时对局。

### 6.2 拆法

- 函数里已经按注释分段（读存档 / 元数据 → 动作扫描 → 地图事件 `mapEventRe` → 各类统计 → 输出组装）。按段抽 `MatchStatsProvider` 的私有成员，或 `src/matchstats_*.cpp` 里的文件内 `static` 函数；段间共享的局部变量放进一个文件内 `struct MatchBuildContext`（不加成员变量）。
- `static const QRegularExpression` 这类函数内静态对象：搬到哪里都只能初始化一次，`DESIGN.md` 列出每一个的新位置。
- 新文件 `src/matchstats_*.cpp` 自动被 `GLOB_RECURSE src/*.cpp` 收进来（核实一下），声明进 `include/matchstatsprovider.h` 的 private 段。

## 7. Batch 6i：QML 三块

做之前把第 2.5 节 7 条检查全部写进 `verify_batch6i.py`，**对 6b、6c、6d 已合入的文件先跑一遍当作自测**（应当 0 命中；6d 的同名传参问题 Claude 已修，若命中说明检查写错了）。

| 块 | 文件 | 拆法 |
|---|---|---|
| I1 | War3Bot `components/StatsPage.qml`（4,556 行） | 按页面区域（对局列表、对局详情头、玩家表、时间线 / 图表、筛选栏等，以文件里的注释分段为准）拆到 `components/stats/*.qml`。`matchStats.loadMatch` 的四处调用（约 204、216、271、283 行）和它们周边的刷新逻辑**留在 `StatsPage.qml`**，不拆。 |
| I2 | Launcher `components/settings/SettingsControlTab.qml`（3,524 行） | 按设置分组（以 `GroupBox` / 标题注释为准）拆到 `components/settings/control/*.qml`。6b 修过的改键版本下拉 `ListElement`（`QT_TRANSLATE_NOOP`）原样保留。 |
| I3 | War3Bot `main.qml` 底部弹窗 | `trayMenuPopup`、`exitConfirmDialog`、`startupIdentityDialog` 及其它根级 `Popup` / `Dialog` / `Window` 拆到 `components/popups/*.qml`；`main.qml` 里保留同名 `id` 的实例（C++ 和其它 QML 会按 id 调 `open()` / `show()`）。 |

新文件登记进对应的 `qml.qrc` / `resources.qrc`。

## 8. Batch 6j：War3Bot 剩余长函数（300～530 行）

| 函数 | 位置（基线，开工前再核） | 行数 |
|---|---|---|
| `Client::handleBNETTcpPacket` | `src/client_bncs.cpp:47` | ≈528 |
| `NetManager::setupDatabase` | `src/netmanager.cpp:84` | ≈487 |
| `Bot::setupClient` | `src/bot.cpp:353` | ≈394 |
| `War3Map::load` | `src/war3map.cpp:272` | ≈393 |
| `BotManager::onBotCooldownCheckCompleted` / `onBotPeriodicCheck` / `onBotCommandReceived` | `src/botmanager.cpp:2688` / `4808` / `4491` | ≈347 / 332 / 316 |
| `DbManager::useShopItem` | `src/dbmanager.cpp:1245` | ≈321 |

- 每个函数在**本文件内**按注释分段抽私有成员，不建新文件（除非原文件超过 5,000 行）。
- `switch` 型（`handleBNETTcpPacket`）照 6a 的 B1：每个 `case` 一个成员，`case` 前后的公共代码留在原函数。
- **跨线程**：`Bot::setupClient` 里的 `connect` 是 Batch 2 修过的跨线程连接（`Qt::QueuedConnection`、`QPointer`），连接类型、顺序、接收者一律不变，`DESIGN.md` 逐条列出。
- **数据库**：`setupDatabase` / `useShopItem` 里的 SQL 文本、事务边界（`transaction` / `commit` / `rollback`）的位置不变；`useShopItem` 的扣款与发货必须仍在同一个事务里。
- `War3Map::load`：读图结果（地图 CRC / SHA1、槽位）可以离线校验：用 `C:\War3Run\War3Bot\war3files\maps\*.w3x`（含 `DotA v6.83d.w3x`、`W3Test.w3x`）的**副本**，拆分前后各跑一次比对，方法同 6h。

## 9. Batch 6k：Launcher 剩余长函数（400～510 行）

| 函数 | 位置 | 行数 |
|---|---|---|
| `ReplayManager::parseW3gHeader` | `managers/ReplayManager.cpp:2332` | ≈509 |
| `SettingsManager::loadAllSettingsFromIni` | `managers/SettingsManager.cpp:456` | ≈468 |
| `ClientManager::handleGameList` | `managers/ClientManager.cpp:1016` | ≈419 |
| `doSomeThingsBeforeCallGameCustomGameEnableHost` | `hooker/war3hook_lobby.cpp`（6f 之后在 `war3hook_lobby_glue.cpp`） | ≈363 |

- `parseW3gHeader`：离线校验：录像（`*.w3g`）**副本**拆分前后解析结果规范化输出逐字节相同。2026-12-13 Claude 查过 `C:\War3Run` 和 `D:\War3Server` 下没有 `.w3g`；先在 war3 游戏目录的 `Replay\` 下找，仍然没有就只做第 2.4 节的逐行等价，`DESIGN.md` 写明，Claude 实机录一局后再核。
- `loadAllSettingsFromIni`：每个 ini 键的读取顺序、默认值、写回行为不变；**不得**改出写 `AutoStart=true` 的路径。离线校验：同一份 `DebugConfig.ini` / 设置 ini 的副本，拆分前后读出的全部设置值 dump 相同。
- `doSomeThingsBeforeCallGameCustomGameEnableHost` 是钩子回调，在游戏线程里跑：只抽同文件 `static` 函数，不加锁、不加分配、不改返回值路径；**依赖 6f**。

## 10. 不在本计划里

- `hooker/war3hook_ai*`、`*.inl`（打野 / 对线 AI）：不排。
- `registerGlobalVariables`（≈1,926 行）、`gameJassVariableDataThread_1`（≈1,588）、`findVersionOffset`（≈810）、`dumpAllOffsetsForTest`（≈781）、`debugGlobalVariableOverlap`（≈596）、`initializeSigns`（≈361）：本质是按版本排开的数据表 / 注册表，拆了不更好读，反而难核对各版 RVA。不排。
- `dispatchIpcBufferMessage`（hook 侧 ≈771）、`newWndProc`（≈653）、`initialize`（≈337）、`drawAiHud` / `drawMemoryHudImpl`、`sendTargetClickAction`、`AiControlManager::executeCurrentState`、`handleTestRemoteCommand`：钩子 / 游戏线程 / AI 热路径，先不动；6k 做完后由 Claude 看情况再排。
- 安全相关（密钥、6120 鉴权、口令处理）：用户说「安全问题放到最后来处理」，不在重构里顺带做。

## 11. Claude 收到每批后做什么（Gemini 不用做，写在这里让你知道验收标准）

1. 在干净基线上 `git apply --check`、`git apply`，重跑 `verify_batch6X.py`，自己再做一遍关键检查（6d 起每批都另写一个独立检查脚本）。
2. 编译 → `Scripts\Sync-War3Run.ps1` → 实机：

| 批 | 实机 |
|---|---|
| 6e | `War3Bot\test\scripts\Test-*.ps1` 全部 + `Start-AiGame -Hero cm`；War3Bot 启动、客户端模式发命令、`debugmode` 等 IPC 命令、30 秒状态报告、退出不崩 |
| 6f / 6g | `Start-AiGame -Hero cm`（启动、自动登录、建房、进局全走一遍钩子）+ `Test-RoomFlow` / `Test-RoomCommands` / `Test-HoldSlot` / `Test-ChatTranslate` / `Test-ChatTranslateSend`；`War3Hook.log` 安装段每个钩子都是 `[OK ✅]`，卸载段同样；1.24.4 / 1.26 各起一次看安装段 |
| 6h | 战绩页打开历史对局、实时对局各一局，数字与改前截图逐项一致 |
| 6i | `qml_warnings.log` 无新增；`Test-BotPages`、`Test-RoomViews`；War3Bot 托盘菜单、退出确认、启动身份弹窗逐个点开；Launcher 设置 → 控制页逐组截图对比 |
| 6j | War3Bot 全部测试 + 两局完整对局（结算、商店购买） |
| 6k | 录像页打开 3 个录像、设置读写、房间列表刷新、建房进局 |

3. 任一项不过：整批不合入，原因写进本文件该批「Claude 复核」，Gemini 按复核改补丁（同一目录，`README.md` 记修订号）。
4. 合入、提交、推送要用户同意。

---

## 完成说明（Gemini 每批做完填一行，详细内容写在各批目录）

| 批 | 状态 | 交付 | verify | 备注 |
|---|---|---|---|---|
| 6e | 待做（说明在 `gemini-refactor-batch6e.md`） | | | |
| 6f | 待做 | | | |
| 6g | 待做 | | | |
| 6h | 待做 | | | |
| 6i | 待做 | | | |
| 6j | 待做 | | | |
| 6k | 待做 | | | |

## Claude 复核

（Claude 每批实机后填写）
