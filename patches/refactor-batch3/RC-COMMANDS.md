# Batch 3 D2（RF-14）：`AiControlManager::handleRemoteCommand` 全部命令分类表（RC-COMMANDS）

- **基线**：`War3Launcher main@e12d892`（`managers/AiControlManager.cpp:418-1584`）
- **说明**：
  - 本表列出 `handleRemoteCommand` 中全部 **30 个** `cmd == QLatin1String(...)` 顶层分支（以及内置的 AI 单位控制块），并按任务要求分为：
    - **测试钩子（本批移入 `#ifdef ENABLE_TEST_HOOKS`）**：`probe`、`testfault`、`uileave`、`testlaunch`、`testdetect`、`testinject`（共 6 条，拆入独立文件 `managers/AiTestCommands.cpp`）；
    - **产品功能（保留）**：AI 托管登录/建房/开局、窗口控制、局内控制、查询等；
    - **建议后续由 Claude 决定的测试倾向命令（本批先保留不动）**：`testmode`、`bindemail`、`ui` 中的部分调试子命令（下表注明理由）。
  - 注：当前不存在独立 `help` 命令，仅在 `AiControlManager.cpp:1583` 存在未知命令回显列表（OFF 构建中已同步去除被隔离的 6 条测试命令名）。

---

## 一、`handleRemoteCommand` 全部命令清单

### A. `if (!m_enabled)` 门禁之前（439–1357 行，仅需 RemoteControl 启用）

| # | 行号（`e12d892`） | 命令 / 别名 | 功能说明 | 分类与本批处理 |
|---:|---|---|---|---|
| 1 | `439-440` | `ping` | 返回 `OK pong`，健康探活 | 产品功能（保留） |
| 2 | `441-442` | `status` / `state` | 返回 `statusLine()` 概览 | 产品功能（保留） |
| 3 | `443-446` | `reload` | 重载 `DebugConfig.ini` 配置 | 产品功能（保留） |
| 4 | `447-461` | `testmode` / `debugmode` `[on\|off]` | 查询/切换 `m_testMode`（联动 `--ai-testmode` / QML / Hooker） | 产品/调试共用（**本批保留**；建议后续由 Claude 评估是否仅随 `ENABLED_AI_CONTROL` 开放） |
| 5 | `463-484` | `borderless` `[on\|off\|toggle\|status]` | 控制 War3 无边框窗口 | 产品功能（保留） |
| 6 | `487-526` | `ui` `front\|max\|normal\|min\|tab\|settingstab\|screenshot\|shot\|dismiss\|closewelcome\|login` | 经 `UiRemoteOps` 控制主窗口、切页、截图、登录 | 产品功能（保留；部分测试脚本也复用 `ui screenshot`/`ui login`） |
| 7 | `528-570` | `window` / `windowmode` / `displaymode` | 控制 War3 窗口模式 | 产品功能（保留） |
| 8 | `571-574` | `stop` | 调用 `stopAutomation()` 停止 AI 自动流程 | 产品功能（保留） |
| 9 | `576-578` | `versions` | 列出支持的游戏版本 | 产品功能（保留） |
| 10 | `580-591` | `version` / `gameversion` `[ver\|auto]` | 查询或切换游戏版本 | 产品功能（保留） |
| 11 | `600-644` | `minimap` / `/minimap` / `-minimap` | 小地图移动视角/看点/信号 | 产品功能（保留） |
| 12 | `646-660` | `pick` / `/pick` / `-pick` | 选英雄 | 产品功能（保留） |
| 13 | `662-676` | `shop` / `/shop` / `-shop` | 选酒馆/商店 | 产品功能（保留） |
| 14 | `678-685` | `random` / `/random` / `-random` | 随机英雄 | 产品功能（保留） |
| 15 | `689-692` | `focus` | 聚焦 War3 窗口 | 产品功能（保留） |
| 16 | `693-705` | `key` `<key> [repeat]` | 向 War3 窗口投递按键 | 产品功能（保留） |
| 17 | `706-712` | `text` / `type` `<str>` | 向 War3 窗口投递文本 | 产品功能（保留） |
| 18 | `713-724` | `click` / `rclick` `<fx> <fy>` | 向 War3 窗口投递鼠标点击 | 产品功能（保留） |
| 19 | `725-738` | `killgame` | 强杀 `war3.exe` 并执行 `cleanupAfterGameExitOnce` | 产品功能（保留） |
| 20 | `740-744` | `quit` / `exit` | 300ms 后退出 Launcher | 产品功能（保留） |
| 21 | `747-759` | `say` / `chat` `<text>` | 局内发送聊天消息（IPC） | 产品功能（保留） |
| 22 | `762-771` | `loadmap` / `map` `[path]` | 启动本地单人地图 | 产品功能（保留） |
| 23 | `774-784` | `login` / `creds` / `credentials` `<user> <pass>` | 设置会话账号密码 | 产品功能（保留） |
| 24 | `787-802` | `bindemail` / `email` / `bindmail` | 绑定本地测试账号邮箱 | 调试/测试倾向（**本批保留**；依赖本地测试接口，建议后续由 Claude 评估是否纳入 `ENABLE_TEST_HOOKS`） |
| 25 | `805-835` | `move` / `/move` / `-move` | 单位移动/攻击移动/巡逻（IPC） | 产品功能（保留） |
| 26 | `853-1275` | AI 单位控制块（`attack`、`lasthit`、`deny`、`units`、`-stop`/`/stop`、`hold`、`lock`、`killable`、`safe`、`unsafe`、`humanmode`、`push`、`back`、`aggro`、`learn`/`skill`、`cast`、`autolearn`、`skills`、`lhparam`、`tactic`/`tac`、`tree`、`trees`、`eattree`/`tango`、`cuttree`/`quell`/`chop`、`bag`/`items bag`、`use`/`item`、`inv`） | 打包 `AiUnitCommandPayload` 发往 `war3hook` IPC | 产品功能（保留） |
| 27 | `1278-1293` | `aichat` / `showchat` | 开关局内 AI 指令聊天回显 | 产品功能（保留） |
| 28 | `1296-1355` | `buy`、`items`/`itemlist`、`heroes`/`picklist`、`taverns`/`shops` | 购买物品及查询物品/英雄/酒馆表 | 产品功能（保留） |

### B. `if (!m_enabled)` 门禁之后（1362–1581 行）

| # | 行号（`e12d892`） | 命令 / 别名 | 功能说明 | 分类与本批处理 |
|---:|---|---|---|---|
| 29 | `1363-1378` | `start` / `run` / `autostart`（含 `start hold` / `start nostart` / `hostonly`） | 启动自动登录/建房/开局流程 | 产品功能（保留） |
| 30 | `1380-1427` | `swap`、`comps`、`comp`、`open`、`close` | 房内槽位换位、加电脑、开关槽 | 产品功能（保留） |
| 31 | `1428-1430, 1578-1581` | `startgame` / `/start` | 触发开始游戏 | 产品功能（保留） |
| 32 | `1432-1444` | `host` / `createroom` `[name]` | 创建房间并停留房内 | 产品功能（保留） |
| 33 | `1446-1455` | `room` | 只读查询 `RoomManager`（`inRoom`、`inGame`、`creating`、`host`、`name`、`roomId`） | 产品功能（**保留**，只读查询） |
| **T1** | **`1457-1469`** | **`probe`** | 输出内部状态快照（`phase`/`launching`/`gameConn`/`replacing`/`roomId`/`last`/`fault`/`connectRedirectProbe`） | **测试钩子 → `#ifdef ENABLE_TEST_HOOKS`（迁入 `AiTestCommands.cpp`）** |
| **T2** | **`1471-1481`** | **`testfault`** `<preciseinject\|off>` | 预置 `MainUIFunction::armTestFault()` 注入启动故障 | **测试钩子 → `#ifdef ENABLE_TEST_HOOKS`（迁入 `AiTestCommands.cpp`）** |
| **T3** | **`1483-1487`** | **`uileave`** | 发射 `qmlExitRoomRequested()` 触发 QML `exitRoomAction` | **测试钩子 → `#ifdef ENABLE_TEST_HOOKS`（迁入 `AiTestCommands.cpp`）** |
| **T4** | **`1489-1511`** | **`testlaunch`** `<login\|match>` | 绕过 UI 直接触发 `MainUIFunction::launchGame(Login\|Match)` | **测试钩子 → `#ifdef ENABLE_TEST_HOOKS`（迁入 `AiTestCommands.cpp`）** |
| **T5** | **`1513-1517`** | **`testdetect`** | 触发 `NetworkDetector::detectNetworkEnvironment(true)` | **测试钩子 → `#ifdef ENABLE_TEST_HOOKS`（迁入 `AiTestCommands.cpp`）** |
| **T6** | **`1519-1538`** | **`testinject`** `gamestate ...` | 伪造 `S_C_MESSAGE(MSG_GAME_STATE_CHANGE)` 喂给 `NetworkManager::injectTestGameState` | **测试钩子 → `#ifdef ENABLE_TEST_HOOKS`（迁入 `AiTestCommands.cpp`）** |
| 34 | `1542-1577` | `leave` / `unhost` | 经 `NetworkManager::handleChatCommand` 离开/解散房间并 `rm.cleanup(true)` | 产品功能（保留） |

---

## 二、生产类中的测试钩子成员清单（全部纳入 `#ifdef ENABLE_TEST_HOOKS`）

| 生产类 | 成员 / 信号 / 热路径位置（`e12d892`） | 处理方式 |
|---|---|---|
| `IpcManager` | `managers/IpcManager.h:64`、`managers/IpcManager.cpp:131-146`（`connectRedirectProbe()`） | `#ifdef ENABLE_TEST_HOOKS` 包裹声明与定义 |
| `MainUIFunction` | `functions/MainUIFunction.h:76-78, 138`（`armTestFault`/`testFault`/`m_testFault`）、`functions/MainUIFunction.cpp:746-751`（热路径 `"preciseinject"` 注入） | 全部 `#ifdef ENABLE_TEST_HOOKS` 包裹；OFF 构建启动热路径零额外字符串与分支 |
| `NetworkManager` | `managers/NetworkManager.h:190`、`managers/NetworkManager.cpp:12374-12407`（`injectTestGameState()`） | `#ifdef ENABLE_TEST_HOOKS` 包裹声明与定义 |
| `AiControlManager` | `managers/AiControlManager.h:212`（`qmlExitRoomRequested()`）、新增 `Q_PROPERTY(bool testHooksEnabled READ testHooksEnabled CONSTANT)`、`managers/AiTestCommands.cpp`（`handleTestRemoteCommand()`） | `qmlExitRoomRequested()` 与 `handleTestRemoteCommand()` 均包入 `#ifdef ENABLE_TEST_HOOKS`；`testHooksEnabled` 在 ON 时返回 `true`、OFF 时返回 `false` |
| `RoomComponent.qml` | `components/RoomComponent.qml:2696-2699`（原 `onQmlExitRoomRequested` 日志含字面量 `uileave`） | 拆为独立 `Connections { target: AiControlManager.testHooksEnabled ? AiControlManager : null; ignoreUnknownSignals: true; function onQmlExitRoomRequested() { ... } }`，并移除日志中的 `uileave` 字样（改为“收到远程退房请求”），保证 OFF 构建中 Qt 资源零残留 `uileave` 且 QML 控制台零未知信号警告 |
