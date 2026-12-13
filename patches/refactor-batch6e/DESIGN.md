# Refactor Batch 6e — 接口设计、未合并项与实机验证清单 (`DESIGN.md`)

- **批次**：Refactor Batch 6e（`AiControlManager::handleRemoteCommand` 与 `War3Bot main()` 拆分，零可见行为变化）
- **基线**：
  - `War3Launcher`：`main@307d92b`（`E1-launcher-remote-commands.diff`）
  - `War3Bot`：`main@e0cf9bb`（`E2-bot-main.diff`）

---

## 1. E1 接口设计（`War3Launcher`）

- **分组签名**：在 `managers/AiControlManager.h` private 段新增 5 个成员函数：
  - `bool handleRcSystemAndUi(const QString &line, const QString &cmd, QString &reply);`
  - `bool handleRcGameAndWindow(const QString &line, const QString &head, const QStringList &parts, QString &reply);`
  - `bool handleRcAiUnitCommand(const QString &line, const QString &head, const QStringList &parts, QString &reply);`
  - `bool handleRcCatalogAndBuy(const QString &line, const QString &head, const QStringList &parts, QString &reply);`
  - `bool handleRcRoomAndAutomation(const QString &line, const QString &cmd, QString &reply);`
- **共享 `static` 辅助函数处理**：
  - `aiControlWar3Window` 内部持有进程级静态状态（`s_savedHwnd` / `s_savedStyle` / `s_savedExStyle` / `s_savedRect` / `s_isBorderless`），同时被 `AiControlManager.cpp` 里的 `aiScheduleAutoBorderlessFullscreen` 和 `AiRemoteCommands.cpp` 里的 `borderless` / `window` 命令调用。为避免跨 TU 复制静态状态，将 `aiControlWar3Window` 留在 `AiControlManager.cpp`，在 `AiControlManager.h` 暴露 `#ifdef Q_OS_WIN static bool controlWar3Window(const QString &action, QString *outDesc); #endif` 供 `AiRemoteCommands.cpp` 调用。
  - 仅被 RemoteControl 窗口输入分支调用的 `aiFocusWar3Window`、`aiParseVirtualKey`、`aiPostKeyToWar3`、`aiPostTextToWar3`、`aiPostClickToWar3` 随分支整体迁入 `managers/AiRemoteCommands.cpp`（文件内配 6 行 `static HWND aiFindWar3Window()`，不向头文件暴露 `<windows.h>`）。

---

## 2. E2 接口设计与生命周期保全（`War3Bot`）

### `MainCommandContext` 字段说明（`include/main_commands.h`）
| 字段 | 类型 | 说明 |
|---|---|---|
| `configFile` | `QString` | `BotConfig::initIniPath` 冻结后的全局配置文件路径（供 `connect` 读默认战网地址/端口） |
| `logger` | `Logger *` | 非拥有指针，指向 `Logger::instance()`（供 `log on\|off` 切换控制台输出） |
| `war3bot` | `War3Bot *` | 非拥有指针，指向 `War3Bot::instance()`（供 `local`、`botlogin`/`botlogout`、`reconnectdropped`、`service`、`ui tab`） |
| `testResultsProvider` | `TestResultsProvider *` | 非拥有指针，GUI 模式下挂在 `engine` 下，CLI 模式为 `nullptr`（供 `ui testrun/teststop/testpause/testresume/testdelete/teststate`） |

### 对象生命周期与顺序保证
- `QScopedPointer<SingleApplication> app` 与 `#ifdef Q_OS_WIN QQmlApplicationEngine engine;` 均保持在 `main()` 栈上，析构顺序与基线 100% 一致；
- `BotConfig::initIniPath(...)` 仍严格先于 `Logger::instance()` / `War3Bot::instance()`；
- `s_prevQtMessageHandler = qInstallMessageHandler(qtMessageToLogger)` 仍在 `registerMetaTypes` 末尾安装，并在 `main()` 退出时 `Logger::destroyInstance()` 之前恢复；
- 所有提前 `return`（`--exec`、多开拦截、客户端模式、QML 加载/取消、端口耗尽、AiControl 环境失败）均通过 `bool &shouldReturn` + 返回码透传，语义 100% 等价。

---

## 3. 未合并项与疑似 Bug 记录（不顺手修复）

### 未合并项
1. **War3Bot `src/main.cpp` 默认配置文件生成段（基线 L535–610，`if (!configFound)`）**：
   - 该段包含历史硬编码默认 `[mysql]` 配置行，为严格遵守「补丁与文档里不得出现任何密钥 / 口令原文」，将其原位保留在 `main()` 内（0 diff 触碰）。
2. **War3Bot `src/main.cpp` Linux 交互式身份输入段（基线 L620–666）与尾部退出清理段（L1541–1556）**：
   - 体量小且紧耦合 `main()` 栈对象退出顺序，原位保留最稳妥。

### 疑似 Bug（原样保留，未修复）
1. **`War3Bot/src/main.cpp:1030-1036`（现 `src/main_commands.cpp` `action == "create"`）**：
   - `if (parts.size() < 2) return;` 之后直接访问 `parts[2]`（`parts.size() == 2` 时越界）及 `(parts.size() > 2) ? parts[3] : "Admin"`（`parts.size() == 3` 时 `parts[3]` 越界）。本批保持原样未改。

---

## 4. 需要 Claude 执行的实机验证清单（任一项不过则整批不合入）

- **E1（War3Launcher RemoteControl）**：
  1. 跑 `War3Bot\test\scripts\` 全部实机测试：`Test-RoomFlow`、`Test-RoomCommands`、`Test-HoldSlot`、`Test-ReadyColor`、`Test-RoomViews`、`Test-ChatTranslate`、`Test-ChatTranslateSend`、`Test-BotPages`。
  2. 跑 `Scripts\Start-AiGame.ps1 -Hero cm`（覆盖 `pick` / `say` / `move` 等游戏内命令）。
  3. 手动经 6120 发 `status`、`room`、`ui ...`、`key`、`items`、`items bag`、`heroes`、`taverns`，核对回复文本与改前逐字符一致。
- **E2（War3Bot `main()` / IPC）**：
  1. 通过 `Scripts\Start-LocalServers.ps1` 正常启动 War3Bot。
  2. 客户端模式（`-x`）发送命令后正常退出且返回码正确。
  3. 用 `Invoke-BotCommand.ps1` 发 `debugmode on|off|reset`、`poolstatus`、`ui inipath` 等 IPC 命令，核对日志与回复不变。
  4. 观察 30 秒定时状态报告正常输出，正常退出时无崩溃（消息钩子恢复顺序正常）。
