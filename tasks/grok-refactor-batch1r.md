# Grok 任务：重构 Grok Batch 1r：Launcher `managers/SettingsManager_Paths.cpp` 按职责拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-19
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Gemini Batch 6s（War3Launcher `hooker/war3hook_overlay_panels.cpp` 拆分，见 `gemini-refactor-batch6s.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块（你在主程序 `PROJECT_SOURCES`，Gemini 在 `War3Hook` 目标），补丁上下文 3 行，互不冲突。
- 前一批：Grok Batch 1q（`RoomManager_Players.cpp` 拆 3 个文件）已合入 `b499617`；房间测试全过，战绩页照常。**本批做法与 1q 完全相同**，补丁在 `core.autocrlf=true` 下生成。
- 编号：Grok 自己的序列（1a … 1q、**1r**）；Gemini 是 `Gemini Batch 6x`。提交标题会写「重构 Grok Batch 1r：…」。见 `refactor-batch-numbering.md`。
- 风格同 Grok Batch 1i … 1q：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/SettingsManager_Paths.cpp`（965 行）是之前从 `SettingsManager.cpp` 切出来的：语言与翻译、游戏路径与录像设置的 getter / setter、游戏路径在配置文件 / 注册表 / AppData 三处的保存与读取、加载状态、存储类型与状态、清除 / 备份 / 迁移设置、地图 CRC 预加载；最近一个月只改过 1 次。41 个函数，按职责分 3 个文件。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–29：`#include`（无条件编译），30：`// 由 SettingsManager.cpp 按方法切分。函数体保持原样。`，31 直接开始第一个函数（中间没有空行）。
- 31–207：`languageCode`、`setLanguageCode`、`loadTranslator`、`setQmlEngine`、`getGamePath`、`setGamePath`、`setReplayPath`、`setAutoSaveReplay`、`setReplaySaveIntervalMinutes`、`setOpenReplayFolderAfterGame`、`setReplayNameMode`、`replayNameTemplate`、`setUnlockReplaySpeed`、`setMaxReplaySpeed`（14 个）。
- 208–430：`saveGamePath`、`saveToConfigFileWithPath`、`loadFromConfigFilePath`、`savePathToConfigFile`、`savePathToRegistry`、`savePathToAppData`、`loadGamePath`、`loadPathFromConfigFile`、`loadPathFromRegistry`、`loadPathFromAppData`（10 个）。
- 431–965：`isLoading`、`isDefaultDisplay`、`loadSettingsAsync`、`getCurrentStorageType`、`validateGamePath`、`resolveShortcut`、`isGamePathValid`、`getStorageStatus`、`getStorageLocation`、`clearAllSettings`、`backupSettings`、`migrateSettings`、`initializeStorage`、`testStoragePermissions`、`updateStorageStatus`、`emitError`、`preloadMapCRCs`（17 个）。
- 切口：207、430 都是空行（在 `}` 之后）。
- 没有条件编译、没有文件级 `static`、没有匿名命名空间、没有自由函数。函数里的 `static const QString LOG_TAG = ...` 都是**函数内**的（例如 38 行 `"settings_manager"`、82 行 `"settings_load"`），跟着各自的函数走，不需要复制。
- **注意撞名**：`managers/SettingsManager_Storage.cpp` 已经存在，所以新文件不能叫 `_Storage`，用下表的名字。
- 文件以 `}` + CRLF + 一个空行（CRLF）结尾。

## 基线

- War3Launcher `main@b499617`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive b499617` 到 `C:\War3Build\b1r`），**别从主工作区复制**。C: 空间紧，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### R1：`SettingsManager_Paths.cpp` 拆成 3 个文件

| 文件 | 放哪些（基线行） | 个数 |
|---|---|---:|
| `managers/SettingsManager_Paths.cpp`（保留） | 1–207：includes、切分注释、语言与翻译、游戏路径与录像设置的 getter / setter（`languageCode` … `setMaxReplaySpeed`） | 14 |
| `managers/SettingsManager_Paths_Persist.cpp` | 208–430：游戏路径在配置文件 / 注册表 / AppData 的保存与读取（`saveGamePath` … `loadPathFromAppData`） | 10 |
| `managers/SettingsManager_Paths_Status.cpp` | 431–末尾：加载状态、路径校验、存储类型与状态、清除 / 备份 / 迁移、存储初始化与权限检测、`emitError`、`preloadMapCRCs` | 17 |

（合计 41 个。）

规则：

1. 函数体一字不改；各文件内顺序与原文件一致；切口处的空行归前一段。
2. 不需要任何共享声明：所有函数都是 `SettingsManager` 成员（声明在 `SettingsManager.h`）。**不新建头文件**，`SettingsManager.h` 不改。
3. 新文件开头：该文件需要的 `#include`（拿不准就把原 1–29 全带上，在 `DESIGN.md` 写清楚每个文件带了哪些、为什么），然后一行注释 `// 由 SettingsManager_Paths.cpp 按职责切分。函数体保持原样。`，注释行后面直接开始第一个函数（与原文件一样）。
4. **文件结尾**：`_Status.cpp` 末尾就是原文件末尾（`}` + CRLF + 空行），逐字节一致；保留文件和 `_Persist.cpp` 的末尾就是切口前的内容（`}` + CRLF + 空行）。
5. 函数名、日志字符串（含 emoji、`├─ │ └─`）、函数内 `LOG_TAG`、`tr()` 文本、注册表键名、配置文件路径、`QtConcurrent` / `QFutureWatcher` 用法一律不变。
6. `CMakeLists.txt`：2 个新 `.cpp` 登记在主程序 `PROJECT_SOURCES` 里 `managers/SettingsManager_Paths.cpp` 正下面（`_Persist` 在 `_Status` 前）；只改这一处。开工前 `ls managers/SettingsManager_Paths*` 确认没有撞名。
7. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch1r.py`：输入干净的 War3Launcher 根目录，按**定义行锚点**（`void SettingsManager::saveGamePath(const QString &path)`、`bool SettingsManager::isLoading() const`，不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出；切口处括号深度不为 0 也报错退出。

## 硬性约束

- **只动**：`managers/SettingsManager_Paths.cpp`、上面 2 个新 `.cpp`、`CMakeLists.txt`（只改主程序源文件列表）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/SettingsManager.h`、`managers/SettingsManager.cpp` 和其他 `managers/SettingsManager_*.cpp`（包括已有的 `SettingsManager_Storage.cpp`）、其他 `managers/*.cpp`（尤其 `AiControlManager*`、`AiRemoteCommands.cpp`）、`main.cpp`、`helpers/`、`functions/`、`shared/`、`loader/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文；`GameConfig.ini` 里的 `[Login]` 段不要读、不要列出。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不写注册表、不改 AppData 下的设置，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1r.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；只允许多出文件头注释、`#include` 和空行，不允许少任何行。
2. **定义完整**：41 个 `SettingsManager::` 定义各在新文件里出现一次、逐字节相同，输出「函数名 → 新文件 → 起止行」。
3. **头文件**：`SettingsManager.h` 字节不变；`git diff --stat` 只列允许的文件。
4. **字符串字面量多重集**：完全相同。
5. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher` 并链接；MinGW 32-bit Release 单编 3 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
6. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1r.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1r\`：

- `R1-launcher-settingspaths-split.diff`
- `tools/split_batch1r.py`、`tools/verify_batch1r.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动 Launcher：`logs\settings_*.log` 照常写出，游戏路径照常读出（`loadGamePath`），语言照常加载（`loadTranslator`）。
- RemoteControl `version 1.27` / `1.24.4` / `1.26` 切换版本（走 `setGamePath` / `saveGamePath`），各起一次 war3。
- `Test-RoomFlow.ps1`；`Scripts\Start-AiGame.ps1 -Hero cm` 进局；退出 Launcher 一次，无崩溃转储，`GameConfig.ini` 除 `[Login]` 外与测试前一致。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1r-launcher-settingspaths-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

**做完在本文件末尾加一节「## 完成说明」**，写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 配置文件 / 注册表 / AppData 三套读写合并：本批只搬不改，可在 `DESIGN.md` 写建议。
- `NetworkManager_Chat.cpp`、`NetworkManager_Ipc.cpp`、`NetworkManager_Responses_Message.cpp`、`ReplayManager_W3g.cpp`、`ClientManager_Rooms.cpp`：一个函数几百到上千行，要先拆函数内部，以后再排。
- `SettingsManager.cpp`、`NetworkManager.cpp`、`RoomManager.cpp`：用户常改，先不排。
- `AiControlManager.cpp`、`AiRemoteCommands.cpp`：用户正在改 AI，不排。
