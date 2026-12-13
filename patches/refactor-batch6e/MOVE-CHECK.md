# Refactor Batch 6e — 四重门禁核对表 (`MOVE-CHECK.md`)

自动化校验工具：[`tools/verify_batch6e.py`](tools/verify_batch6e.py)（逐行搬移等价、字符串字面量多重集、分支判断顺序、预处理块守卫；任何 1 项失败即非零退出）。

---

## 一、E1：`War3Launcher` — `AiControlManager::handleRemoteCommand`

- **基线**：`War3Launcher main@307d92b`
- **原函数范围**：`managers/AiControlManager.cpp:453-1623`（1,171 行）+ 仅被其调用的窗口输入辅助 `aiFocusWar3Window`（L78–95）与 `aiParseVirtualKey`..`aiPostClickToWar3`（L216–282）
- **拆分后文件与行数**：
  - `managers/AiControlManager.cpp`：4,131 → 2,930 行（`handleRemoteCommand` 仅保留前置脱敏/日志 + 按原序调用 5 组 + `m_enabled` 守卫 + 兜底错误）
  - `managers/AiRemoteCommands.cpp`（新建，1,341 行）
  - `managers/AiControlManager.h`（+8 行私有声明）
  - `CMakeLists.txt`（+1 行登记 `managers/AiRemoteCommands.cpp`）

### 新函数清单（按调用顺序）
| 序号 | 函数名 | 位置 | 覆盖命令 |
|---|---|---|---|
| 1 | `AiControlManager::handleRcSystemAndUi` | `managers/AiRemoteCommands.cpp` | `ping`, `status`/`state`, `reload`, `mode`, `testmode`/`debugmode`, `borderless` (`#ifdef Q_OS_WIN`), `ui` (`channel`/`tab`/`settingstab`/`screenshot`/`shot`/`roomview`/`dismiss`/`closewelcome`/`login`/windowAction), `window`/`windowmode`/`displaymode` (`#ifdef Q_OS_WIN`), `stop`, `versions`, `version`/`gameversion` |
| 2 | `AiControlManager::handleRcGameAndWindow` | `managers/AiRemoteCommands.cpp` | `minimap` (`move`/`ping`), `pick`, `shop`, `random`, `#ifdef Q_OS_WIN` (`focus`, `key`, `text`/`type`, `click`/`rclick`, `killgame`), `quit`/`exit`, `say`/`chat`, `launch`, `loadmap`/`map`, `login`/`creds`/`credentials`, `bindemail`/`email`/`bindmail`, `move` |
| 3 | `AiControlManager::handleRcAiUnitCommand` | `managers/AiRemoteCommands.cpp` | `bare` + `isHeroItemsCmd` (`-items`/`/items`/`items bag\|inv\|hero`) + 全部 `MSG_TYPE_AI_UNIT_COMMAND` 分支（`attack`, `lasthit`, `deny`, `units`, `stop`, `hold`, `lock`, `killable`, `safe`, `unsafe`, `humanmode`, `push`, `back`, `aggro`, `learn`, `skill`, `cast`, `autolearn`, `skills`, `lhparam`, `tactic`/`tac`, `tree`/`trees`, `eattree`/`tango`, `cuttree`/`quell`/`chop`, `bag`/`use`/`item`/`inv`） |
| 4 | `AiControlManager::handleRcCatalogAndBuy` | `managers/AiRemoteCommands.cpp` | `aichat`/`showchat`, `buy`/`/buy`/`-buy`, `items`/`itemlist`/`buylist`, `heroes`/`picklist`/`herolist`, `taverns`/`shops`/`shoplist` |
| 5 | `AiControlManager::handleRcRoomAndAutomation` | `managers/AiRemoteCommands.cpp` | `start hold`/`start nostart`/`hostonly`, `start`/`run`/`autostart`, `swap`, `comps`, `holdslot`/`unholdslot`, `comp`/`open`/`close`, `startgame`/`/start`（清 `holdInRoomOnce`）, `host`/`createroom`, `room`, `#ifdef ENABLE_TEST_HOOKS` (`handleTestRemoteCommand`), `leave`/`unhost`, `startgame`/`/start`（`stepStartGame()`） |

### 多处出现的命令名及先后顺序（完全保留）
| 命令名 | 第 1 处（先匹配） | 第 2 处（后匹配） |
|---|---|---|
| `stop` | `handleRcSystemAndUi`（原 L661：`cmd == "stop"` 停止自动化） | `handleRcAiUnitCommand`（原 L951：`bare == "stop"`，如 `/stop` 或带参数） |
| `items` | `handleRcAiUnitCommand`（原 L945：`head == "items"` 且 `parts[1]` 为 `bag\|inv\|hero`） | `handleRcCatalogAndBuy`（原 L1429：`head == "items"` 打印全量物品表） |
| `startgame` / `/start` | `handleRcRoomAndAutomation`（原 L1538：清 `m_runPolicy.holdInRoomOnce = false` 后继续向下） | `handleRcRoomAndAutomation`（原 L1613：调用 `stepStartGame()` 并返回） |

### 四重门禁结果（`verify_batch6e.py`）
```text
[E1] Gate 1 Move equiv:   before=967, after=967, unexpected_diff_lines=0
[E1] Gate 2 Str literals: before=572 (392 unique), after=572 (392 unique), missing=0, extra=0
[E1] Gate 3 Branch order: before=203, after=203, exact_match=True
[E1] Gate 4 Preproc blks: exact_match=True
[E1] RESULT: PASS (ALL 4 GATES PASSED)
```
- **预处理块对照**：`#ifdef Q_OS_WIN`（`borderless`、`window` 窗口控制、`focus`/`key`/`text`/`click`/`killgame`）与 `#ifdef ENABLE_TEST_HOOKS`（`handleTestRemoteCommand` 与兜底帮助串）的守卫栈 100% 一致。

---

## 二、E2：`War3Bot` — `main()` 与 `processCommand`

- **基线**：`War3Bot main@e0cf9bb`
- **原函数范围**：`src/main.cpp:383-1557`（1,175 行，其中 `processCommand` lambda 占 L909–1380 共 472 行）
- **拆分后文件与行数**：
  - `include/main_commands.h`（新建，19 行）：定义 `MainCommandContext` 与 `processMainCommand`
  - `src/main_commands.cpp`（新建，499 行）：承载完整 `processMainCommand`（CMakeLists.txt 使用 `GLOB_RECURSE src/*.cpp`，自动纳入编译）
  - `src/main.cpp`：1,557 → 1,225 行（`main()` 顺序调用 8 个文件内 `static` 阶段函数 + `processMainCommand`；原默认配置生成块 L535–610 保持原位未动）

### 新函数清单（按执行顺序）
| 序号 | 函数名 | 位置 | 对应原行号 | 说明 |
|---|---|---|---|---|
| 1 | `registerMetaTypes` | `src/main.cpp` (`static`) | L403–456 | `#ifdef Q_OS_WIN` 图标/Logger 枚举 + 全部 `qRegisterMetaType` + `qInstallMessageHandler` |
| 2 | `handleExecMode` | `src/main.cpp` (`static`) | L501–524 | `--exec` 早期发送并退出 |
| 3 | `configureLoggerFromFile` | `src/main.cpp` (`static`) | L668–702 | 读取日志配置、应用 `--log-level` / `--silent`，返回 `enableConsole` |
| 4 | `handleMultiInstanceAndClientMode` | `src/main.cpp` (`static`) | L704–741 | 场景 A/B/C 多开与客户端模式，`shouldReturn` 精确保留提前返回码 |
| 5 | `setupQmlUiAndStartupConfirm` | `src/main.cpp` (`static`, `#ifdef Q_OS_WIN`) | L749–825 | 绑定上下文、加载 `qrc:/main.qml`、AiControl 自动确认或事件循环等待；`QQmlApplicationEngine engine` 仍在 `main()` 栈上 |
| 6 | `preparePortsAndAiControl` | `src/main.cpp` (`static`) | L836–889 | 端口检查/强杀/备用端口 + `AiControlManager::prepareEnvironment` + `resolveAndSyncControlAddr` |
| 7 | `processMainCommand` | `src/main_commands.cpp` | L909–1380 | 完整保留全部 41 个命令/子命令分支及先后顺序（含 `debugmode on\|off\|reset`） |
| 8 | `startIpcCommandServer` | `src/main.cpp` (`static`) | L1391–1439 | `QLocalServer` 监听 + `#ifndef Q_OS_WIN` 0666 权限 + `newConnection`/`readyRead`/`deleteLater` |
| 9 | `startStatusReportTimer` | `src/main.cpp` (`static`) | L1441–1539 | `formatDuration` + 30 秒定时状态报告 `QTimer` |

### 四重门禁结果（`verify_batch6e.py` — `processCommand` → `src/main_commands.cpp`）
```text
[E2-commands] Gate 1 Move equiv:   before=324, after=324, unexpected_diff_lines=0
[E2-commands] Gate 2 Str literals: before=151 (114 unique), after=151 (114 unique), missing=0, extra=0
[E2-commands] Gate 3 Branch order: before=41, after=41, exact_match=True
[E2-commands] Gate 4 Preproc blks: exact_match=True
[E2-commands] RESULT: PASS (ALL 4 GATES PASSED)
```
- **口令/密钥安全核验**：`E2-bot-main.diff` 敏感串扫描 **0 命中**。
