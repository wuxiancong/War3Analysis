# Gemini 任务：重构 Batch 6e：RemoteControl 命令分发 + War3Bot main() 拆分（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-13
- 用户原话：「继续重构？Gemini现在很闲！」
- 前一批：Batch 6d 已合入并推送（Launcher `7feee17`），复核见 `gemini-refactor-batch6d.md` 末尾。
- 延续 6a 风格（C++ 巨型函数拆分）：**纯机械搬移、行为不变、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这两个

剩下 ≥ 300 行的函数里，这两个**实机测试覆盖最全**：所有 `War3Bot\test\scripts\Test-*.ps1` 都经 RemoteControl（6120）进 `handleRemoteCommand`，经本地 IPC（`war3bot_ipc`）进 War3Bot 的 `processCommand`。拆坏了马上能测出来。

| # | 仓库 | 函数 | 位置（基线） | 行数 |
|---|---|---|---|---|
| E1 | War3Launcher | `AiControlManager::handleRemoteCommand` | `managers/AiControlManager.cpp:453-1624` | ≈1,170 |
| E2 | War3Bot | `main` | `src/main.cpp:383-1558` | ≈1,175 |

（行号是 Claude 在基线上量的，开工前自己再核一遍。）

**不在本批**：`hooker/` 下任何文件（Claude 正在做启动弹窗过滤，会改 `war3hook_lobby.cpp` / `war3hook_ui.cpp` 等）；`MatchStatsProvider::loadMatch`（2,751 行，需要先设计数据等价校验，另排）；`war3hook_ai*`。

## 基线

- War3Launcher `main@8b79a69`（已推送）。
- War3Bot `main@49d2f28`（已推送）。
- Launcher 工作区里有**别人的未提交改动**：`workers/CrashWorker.{h,cpp}`，不要带进补丁。用干净 worktree / 浅检出从基线取文件，**别从主工作区复制**。

## 要做的

### E1：`AiControlManager::handleRemoteCommand` 拆分

现状：一个函数里顺序 `if (head == ...)` 判断几十个命令，结构大致是：通用 / 状态命令 → `#ifdef Q_OS_WIN` 窗口输入（`focus` / `key` / `text` / `click` / `killgame`）→ 游戏内文字命令（`say`、`launch`、`loadmap`、`login`、`bindemail`、`move`、`pick`、`shop`、`random`、`minimap`）→ AI 单位指令（933 行起，约 440 行，`MSG_TYPE_AI_UNIT_COMMAND`）→ 列表类（`items` / `heroes` / `taverns`）→ `#ifdef ENABLE_TEST_HOOKS` 转 `handleTestRemoteCommand`。

1. 按上面的主题分组，抽成 `AiControlManager` 的私有成员，形如 `bool handleRc<组名>(const QString &line, const QString &head, const QStringList &parts, QString &reply)`：命中返回 `true` 并写 `reply`，没命中返回 `false`。`handleRemoteCommand` 只剩：前置解析 → 按**原顺序**依次调用各组 → 原来的兜底。
2. **判断顺序是语义**：同一个 `head` 可能在多处出现（例如 `items` 在 944 行附近和 1429 行附近各有一处，靠参数个数区分），先匹配的先赢。拆分后各组的调用顺序、组内 `if` 顺序必须与原来一致；`MOVE-CHECK.md` 列出所有在多处出现的 `head` 及其先后。
3. 新函数放新文件 `managers/AiRemoteCommands.cpp`（照 `managers/AiTestCommands.cpp` 的方式：同一个类的成员实现、文件内 `static` 辅助函数）。原文件里只被这些分支用到的 `static` 辅助函数（`aiParseVirtualKey`、`aiPostKeyToWar3`、`aiPostTextToWar3`、`aiPostClickToWar3` 等）随之搬走；两边都用的留在原处并在 `DESIGN.md` 说明。声明进 `managers/AiControlManager.h` 的 private 段，`CMakeLists.txt` 登记新文件（照 `AiTestCommands.cpp`）。
4. `#ifdef Q_OS_WIN` / `#ifdef ENABLE_TEST_HOOKS` 块原样保留在对应函数里，不能因为搬移让 MinGW 或非测试构建多 / 少编进代码。
5. 回复字符串（`OK ...` / `ERR ...`）一个字符都不能变，所有测试脚本都靠正则匹配它们。

### E2：War3Bot `main()` 拆分

现状：`main` 按注释分段（1 设置编码 → 2 实例化 App / 元类型注册 → 4 解析命令行 → 5 特殊模式 → 6 配置路径 → 日志 → 多开 / 客户端模式 → 8 UI 引擎 → 端口检查 → 启动核心服务 → `processCommand` lambda（909–1381，≈470 行）→ 控制台命令 → IPC 本地服务器 → 定时状态报告 → 退出清理）。

1. **`processCommand`**：抽成新文件 `src/main_commands.cpp` 里的一个函数（或一个小类），lambda 原来按引用捕获的变量改成显式参数 / 一个 `struct MainCommandContext`（只放指针 / 引用，不复制状态）。各命令分支（含 `debugmode on|off|reset`）的判断顺序、回复文本、日志文本一律不变。
2. **其余各段**：按现有注释分段抽成 `main.cpp` 里的文件内 `static` 函数，`main` 只剩顺序调用。**对象创建顺序、`connect` 顺序、单例首次访问顺序不能变**（注释里明确写了「先于 `War3Bot::instance()`」「在 Logger 析构前恢复旧 Qt 消息钩子」这类顺序要求）；拿不准的段保持原样，写进 `DESIGN.md`。
3. 提前 `return`（客户端模式发完命令退出、`--kill` 等）的语义保留：拆出的函数用返回值告诉 `main` 是否立即返回、返回码是多少。
4. `QScopedPointer` / `deleteLater` / `aboutToQuit` 连接的生命周期不变，不把栈对象改成堆对象，反之亦然。
5. War3Bot 的 `CMakeLists.txt` 用 `GLOB_RECURSE src/*.cpp`，新文件不用登记（核实一下）。

## 硬性约束

- **只动**：Launcher `managers/AiControlManager.cpp`、`managers/AiControlManager.h`、`managers/AiRemoteCommands.cpp`（新建）、`CMakeLists.txt`；War3Bot `src/main.cpp`、`src/main_commands.cpp`（新建）、如需要的 `include/main_commands.h`（新建）。
- **严禁改动**：`hooker/`、`loader/`、`managers/AiTestCommands.cpp`、`translations_new/`、`translations/`、任何 `.qml`；War3Bot `test/`、`updates/`、`src/client*.cpp`。不碰 War3Launcher `stash@{0}`，不 `git stash`。
- **零可见行为变化**：RemoteControl / IPC 回复文本、日志文本（含 emoji、树形前缀、空格）、日志顺序、信号发射顺序、对象创建与销毁顺序一律不变。做不到完全一致的地方不要硬改，写进 `DESIGN.md` 的「未合并项」交给 Claude 决定。
- 不做「顺手修复」：疑似 bug 只记进 `DESIGN.md`。
- 安全相关（Bot 签名密钥、6120 鉴权、`login` / `bindemail` 的口令处理）只搬不改；补丁与文档里不得出现任何密钥 / 口令原文。
- 本机内存很小：编译用 `-j2`，sparse checkout；临时目录放 `C:\War3Build\b6e`，结束删除。
- **不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 RemoteControl 6120 / 6116 / `war3bot_ipc`，不复制任何 exe / dll 到 `C:\War3Run`。实机测试由 Claude 做。

## 每步校验（E1、E2 各自做，结果写进 `MOVE-CHECK.md`）

`tools/verify_batch6e.py` 自动检查，任何一项失败退出码非 0：

1. **搬移等价**：原函数体与新函数体逐行比对（去掉缩进差异后），差异只允许是：函数签名 / 调用行、`return X;` → `reply = X; return true;` 这类机械改写、捕获变量 → `ctx.xxx`。输出意外差异行数（应为 0）并逐行列出。
2. **字符串字面量多重集**：原函数与拆分后全部新代码里的字符串字面量（含 `QStringLiteral(...)`、`QLatin1String(...)`、`tr(...)` 里的）多重集完全相同。回复文本、日志文本、命令名就靠这一条兜住。
3. **分支顺序**：按出现顺序列出原函数里所有 `head == QLatin1String("...")`（E1）/ `cmd ...` 判断（E2）的命令名序列，与拆分后按调用顺序展开的序列完全相同。
4. **预处理块**：每个 `#ifdef / #if / #else / #endif` 包住的命令集合，拆分前后相同。
5. **编译**：MSVC 32-bit Release（`vcvarsall x86`，Ninja，`-j2`）编 `War3Launcher` 和 `War3Bot`；Launcher 再用 MinGW 32-bit Release 编一次（构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`，不用重新 configure 就直接 build；它要是本来就编不过，记下原样输出，不要为此改代码）。
6. 在干净基线上按顺序 `git apply --check` 再 `git apply`，原样输出写进 `README.md`。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6e\`：

- `E1-launcher-remote-commands.diff`、`E2-bot-main.diff`
- `tools/verify_batch6e.py`
- `MOVE-CHECK.md`（每块：原行范围、新函数清单与行数、等价比对结果、字符串多重集结果、分支顺序表、预处理块对照、多处出现的命令名）
- `DESIGN.md`（接口设计、`MainCommandContext` 字段说明、未合并项、疑似 bug、需要 Claude 实机验证的点）
- `README.md`（应用顺序；`git apply --check` / `git apply` 原样输出；编译结果）

**实机验证清单**（写进 `DESIGN.md`，Claude 会照做；任何一项不过就整批不合入）：

- E1：`War3Bot\test\scripts\` 下全部测试（`Test-RoomFlow`、`Test-RoomCommands`、`Test-HoldSlot`、`Test-ReadyColor`、`Test-RoomViews`、`Test-ChatTranslate`、`Test-ChatTranslateSend`、`Test-BotPages` 等）+ `Scripts\Start-AiGame.ps1 -Hero cm`（走 `pick` / `say` / `move`）+ 手动发 `status` / `room` / `ui ...` / `key` / `items` / `heroes` 核对回复与改前一致。
- E2：War3Bot 正常启动（`Scripts\Start-LocalServers.ps1`）、客户端模式发命令后退出、`Invoke-BotCommand.ps1` 发 `debugmode on|off|reset` 等 IPC 命令回复不变、30 秒状态报告照常输出、退出时无崩溃。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch6e-remote-commands-main.md` + `refactor-batch6e-remote-commands-main-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 交付文件名与大小」。

## 不在本批（后续再排）

- `MatchStatsProvider::loadMatch`（War3Bot，2,751 行）：先要一套「同一批对局 ID 拆分前后输出逐字段相同」的校验办法，单独一批。
- `war3hook_lobby.cpp`、`war3hook_ui.cpp` 拆分：启动阶段弹窗过滤做完再排。
- War3Bot `main.qml` 底部弹窗；`components/StatsPage.qml`（4,556 行）、Launcher `components/settings/SettingsControlTab.qml`（3,524 行）：QML 拆分，按 6b–6d 的检查清单另排。
- 打野 / 对线 AI 文件（`war3hook_ai*`）：不排。

## 完成说明

已完成（零可见行为变化；E1 与 E2 全部通过 `verify_batch6e.py` 四重门禁——逐行搬移等价 0 差异、字符串字面量多重集 100% 一致、分支判断顺序 `exact_match=True`、预处理块守卫 `exact_match=True`；MSVC 32-bit Release 编译 E1 双配置 `ENABLE_TEST_HOOKS=ON/OFF` 与 E2 全量均 0 error / 0 新增 warning；干净基线 `git apply --check` / `git apply` 均 exit 0；`C:\War3Build\b6e` 已删除；敏感串扫描 0 命中；主仓库工作区与 `stash@{0}` 未动）。

- **已核对基线**：`War3Launcher main@8b79a69`（E1）、`War3Bot main@49d2f28`（E2）
- **交付清单**（`D:\Qt\workspace\War3Analysis\patches\refactor-batch6e\`）：
  - `E1-launcher-remote-commands.diff`（158,161 B）
  - `E2-bot-main.diff`（86,437 B）
  - `tools/verify_batch6e.py`（8,600 B）
  - `MOVE-CHECK.md`（7,206 B）
  - `DESIGN.md`（5,480 B）
  - `README.md`（3,238 B）
- **分析文档**（`D:\Qt\workspace\War3Analysis\analyses\`）：
  - `refactor-batch6e-remote-commands-main.md`（2,645 B）
  - `refactor-batch6e-remote-commands-main-mindmap.md`（1,612 B）
