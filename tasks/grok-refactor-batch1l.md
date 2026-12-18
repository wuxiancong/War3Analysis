# Grok 任务：重构 Grok Batch 1l：Launcher `managers/GameManager.cpp` 按职责拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6m（War3Launcher `hooker/war3hook_offsets.cpp` 拆分，见 `gemini-refactor-batch6m.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块（你在主程序 `PROJECT_SOURCES`，Gemini 在 `War3Hook` 目标），补丁上下文 3 行，互不冲突。
- 前一批：Grok 1k（`NetworkManager_Responses.cpp` 拆 4 个文件）已合入 `d904e68`；注册、心跳、房间测试全过。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Grok 自己的序列（1a … 1k、**1l**）；Gemini 是 6x。提交标题会写「重构 Grok Batch 1l：…」。见 `refactor-batch-numbering.md`。
- 风格同 1i / 1j / 1k：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/GameManager.cpp`（1,829 行）是 Launcher 给 QML 提供对局数据的单例：选英雄流程（全阵营 / CM / XL / SD / AR 模式）、每个玩家的战绩、英雄名字与图标。121 个成员函数大多很短，几类混在一起，找起来要翻很久。最近一个月只改过 4 次，用户现在不在改它。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–15：`#include`（无条件编译、没有 `#if`）。
- 17–42：静态成员 `const char *GameManager::ZH_HERO_NAMES[MAX_HERO]`（`QT_TR_NOOP` 列表），在 1737 行 `getHeroName` 里用。
- 没有匿名命名空间、没有文件级 `static`、没有自由函数。函数之间只有空行，没有注释块。函数体里有几行注释掉的代码（如 355–357），那是函数体的一部分，原样搬。
- 文件以 `}` + CRLF 结尾。

## 基线

- War3Launcher `main@d904e68`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive d904e68` 到 `C:\War3Build\b1l`），**别从主工作区复制**。C: 只剩约 1.6 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### L1：`GameManager.cpp` 拆成 5 个文件

| 文件 | 放哪些（基线行） | 个数 |
|---|---|---:|
| `managers/GameManager.cpp`（保留） | includes；`ZH_HERO_NAMES`；`instance`、构造、析构、`cleanup`、`ensureDirectoriesExist`、`getLastHeroIconUpdatedIndex` … `heroPickChangedTrigger`（1–228）；`refreshDataTrigger`、`onRefreshTimeout`、`onWaitingHeroTimerTimeout`（661–768）——单例、生命周期、刷新与等待计时器 | 14 |
| `managers/GameManager_Notify.cpp` | `notifyHeroIconConverted`（229）… `notifyAiHeroPickRequested`（552–559）：DLL 通知进来、更新状态并发信号（含夹在中间的 `nmTeamHeroPoolTrigger`） | 23 |
| `managers/GameManager_Pick.cpp` | `getLastPickedHeroIndex`（560）… `setPreviewHeroIndex`（650–660）；`isHeroWaiting`（769）… `getFirstPickTeam`（1188–1202）：选英雄状态、CM / XL / SD / AR 查询、轮次、倒计时文字、首选阵营 | 45 |
| `managers/GameManager_Stats.cpp` | `getKills`（1203）… `getHeroLevel`（1438–1446）；`getItem`（1562）… `getApm`（1706–1713）：每个玩家的战绩、金钱、物品、死亡 / 离开时间、APM | 27 |
| `managers/GameManager_Heroes.cpp` | `getHeroTeam`、`getLocalPlayerTeam`、`isHeroAllowedForLocalPlayer`、`getHeroAttribute`（1447–1561）；`getAllHeroIconSource`（1714）… `getMatchup`（1809–1829）：英雄阵营、属性、名字、图标、对位 | 12 |

（合计 121 个定义，加上 `ZH_HERO_NAMES`。）

规则：

1. 函数体一字不改；各文件内函数相对顺序与原文件一致；切口处的空行归前一段。
2. 不需要任何共享声明：所有函数都是 `GameManager` 成员（声明在 `GameManager.h`），`ZH_HERO_NAMES` 是静态成员。**不新建头文件**，`GameManager.h` 不改。
3. 新文件开头一行注释 `// 由 GameManager.cpp 按职责切分。函数体保持原样。`（同 1i / 1j / 1k），然后放该文件需要的 `#include`。拿不准就把原 1–15 全带上，在 `DESIGN.md` 写清楚每个文件带了哪些、为什么。
4. 函数名、日志文件名（如 `hero_pick_first_team`）、日志字符串（含 emoji、`├─ │ └─`）、`tr()` / `QT_TR_NOOP` 文本、`PERF_FUNCTION()` 位置一律不变。`tr()` 的上下文仍是 `GameManager`。
5. `CMakeLists.txt`：4 个新 `.cpp` 登记在主程序 `PROJECT_SOURCES` 里 `managers/GameManager.cpp` 下面，按文件名排序；只改这一处。
6. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch1l.py`：输入干净的 War3Launcher 根目录，按**函数签名锚点**（`GameManager::notifyHeroIconConverted(`、`GameManager::getLastPickedHeroIndex(`、`GameManager::refreshDataTrigger(`、`GameManager::isHeroWaiting(`、`GameManager::getKills(`、`GameManager::getHeroTeam(`、`GameManager::getItem(`、`GameManager::getAllHeroIconSource(`，不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出。（`getHeroTeam` 别和 `getLocalPlayerTeam` 混了，锚点要带 `GameManager::`。）

## 硬性约束

- **只动**：`managers/GameManager.cpp`、上面 4 个新 `.cpp`、`CMakeLists.txt`（只改主程序源文件列表）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/GameManager.h`、其他 `managers/*.cpp`（含 `NetworkManager*`、`ClientManager*`、`RoomManager*`、`SettingsManager*`、`ReplayManager*`、`AiControlManager*`、`AiRemoteCommands.cpp`）、`main.cpp`、`helpers/`、`functions/`、`shared/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点（越界检查、`notifTurnRoundChanged` 这种拼写、重复代码等）只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文，不贴玩家名。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1l.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；只允许多出文件头注释、`#include` 和新文件开头的空行，不允许少任何行。
2. **定义完整**：121 个 `GameManager::` 定义与 `ZH_HERO_NAMES` 各在新文件里出现一次、逐字节相同，输出「函数名 → 新文件 → 起止行」。正则要能认出构造 / 析构（`GameManager::GameManager(`、`GameManager::~GameManager(`）和返回引用的 `GameManager &GameManager::instance()`。
3. **头文件**：`GameManager.h` 字节不变；`git diff --stat` 只列允许的文件。
4. **字符串字面量多重集**：完全相同。
5. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher` 并链接；MinGW 32-bit Release 单编 5 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
6. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1l.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1l\`：

- `L1-launcher-gamemanager-split.diff`
- `tools/split_batch1l.py`、`tools/verify_batch1l.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动 Launcher，统计页 / 对局页正常显示（`Scripts\Show-LauncherPage.ps1 -Tab stats`）。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局：选英雄流程走完（`notifyHeroPicked`、`notifyHeroPickCompleted`）、英雄图标和名字显示、局内战绩数字在变。
- `Test-RoomFlow.ps1` 全过；退出 Launcher 一次，无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1l-launcher-gamemanager-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 战绩 getter 里重复的越界检查 / 共享内存读取抽成辅助函数：本批只搬不改，可在 `DESIGN.md` 写建议。
- `NetworkManager_Ipc.cpp`（2,540 行，其中 `dispatchIpcBufferMessage` 一个函数就有约 1,570 行，要先拆函数内部，不是搬文件）：以后再排。
- `AiControlManager.cpp`、`AiRemoteCommands.cpp`：用户正在改 AI，不排。

## 完成说明

已完成。基线 War3Launcher `main@d904e68`。主仓库没有改，没有提交，没有推送。

交付：

- `L1-launcher-gamemanager-split.diff` 121390
- `tools/split_batch1l.py` 11821
- `tools/verify_batch1l.py` 14979
- `MOVE-CHECK.md` 3142
- `DESIGN.md` 3199
- `README.md` 3797

分析文档：`analyses/refactor-batch1l-launcher-gamemanager-split.md` 1238，`analyses/refactor-batch1l-launcher-gamemanager-split-mindmap.md` 995。

校验摘要：基线 121 个 `GameManager::` 定义和 1 个 `ZH_HERO_NAMES`，拆分后数量不变，函数体差异 0，字符串字面量 352 条不变。`GameManager.h` 未改。MSVC 32-bit Release 编出 `War3Launcher.exe`，本批文件新增警告 0。五个动过的 `.cpp` 用 MinGW 编成 `.obj`，退出码 0。干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 都成功，重跑 `split_batch1l.py` 得到同一份 diff。实机清单在 `DESIGN.md`，留给审核人。


## Claude 复核（2026-12-18）

- 基线 `d904e68`，与 Gemini 6m 补丁叠加后 `git apply --cached --check` 与 `git apply` 都通过。
- 搬移核对：122 个顶层块（121 个函数加 `ZH_HERO_NAMES`）各只出现一次，没有丢行；多出来的只有 4 个新文件的说明注释、空行和 `#include`。字符串 352 → 352，5 个文件都是无 BOM + CRLF。
- 放置与任务一致：保留单例 / 生命周期 / 计时器；`_Notify` 23 个（`notifyHeroIconConverted` … `notifyAiHeroPickRequested`）；`_Pick` 45 个（`getLastPickedHeroIndex` … `getFirstPickTeam`）；`_Stats` 27 个（`getKills` … `getApm`）；`_Heroes` 12 个（`getHeroTeam` … `getMatchup`）。没有新头文件，`GameManager.h` 未改。
- MSVC 用 compile_commands 里的真实参数单编原文件和 5 个新文件，0 警告；原文件 obj 定义的外部符号 172 个 = 5 个新 obj 的并集。
- `split_batch1l.py` 在干净基线上重跑，diff 与交付的逐字节相同。
- 交付物与分析文档里没有密码、密钥。
- 待做：合入、MinGW 编译、统计页显示、选英雄与局内战绩（`Start-AiGame` 目前因用户未提交的日志文字改动跑不通，见 1k 复核）、RoomFlow、退出无 dump。
- 合入与实机（13:45–14:01）：两份补丁一起应用，MSVC 全量 0 警告，MinGW 5 个 `.obj` 0 警告。统计页能打开（顶部「战绩请求失败 (Connection refused)」是本地没有战绩服务，今天每次启动都有，包括旧版那次）。`Start-AiGame -Hero cm`（用户已把脚本改成两种日志文字都认）进局：选英雄流程走完（`hero_pick_completed.log` 记到英雄确选）、局内金钱与英雄图标更新（`game_stats.log`）。RoomFlow 6/6、RoomCommands 25/25。退出无 dump。
