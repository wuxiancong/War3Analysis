# Grok 任务：重构 Grok Batch 1q：Launcher `managers/RoomManager_Players.cpp` 按职责拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-19
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Gemini Batch 6r（War3Launcher `hooker/war3hook_overlay_widgets.cpp` 拆分，见 `gemini-refactor-batch6r.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块（你在主程序 `PROJECT_SOURCES`，Gemini 在 `War3Hook` 目标），补丁上下文 3 行，互不冲突。
- 前一批：Grok Batch 1p（`HookManager.cpp` 拆 3 个文件）已合入 `1c151fa`；三个版本注入成功，房间测试全过。这次你在任务文件末尾写了「完成说明」，本批照旧。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Grok 自己的序列（1a … 1p、**1q**）；Gemini 是 `Gemini Batch 6x`。提交标题会写「重构 Grok Batch 1q：…」。见 `refactor-batch-numbering.md`。
- 风格同 Grok Batch 1i … 1p：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/RoomManager_Players.cpp`（923 行）是之前从 `RoomManager.cpp` 切出来的：房间玩家查询、主机判定、弹窗状态，以及天梯段位表和战绩 / 排行榜的 HTTP 请求与回包；最近一个月只改过 1 次。31 个函数，按职责分 3 个文件。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–37：`#include`（无条件编译），38：`// 由 RoomManager.cpp 按方法切分。函数体保持原样。`，39 直接开始第一个函数（中间没有空行）。
- 39–442：`onStatsReplyFinished`、`getPlayerStats`、`getPlayerReady`、`isPlayerHeld`、`getHeldPlayerName`、`getPlayerCountdown`、`getPlayerGamePing`、`getPlayerName`、`getPlayerSlot`、`getLocalPlayerSlot`、`getGameSlots`、`fetchPlayersStats`、`updateOnHostStatus`、`updateHostByPid`、`setIsScorePopupVisible`、`setIsChatPopupVisible`、`logReadyStatesTree`（17 个）。
- 443–597：段位表 `rankCodes`、`rankTitles`、`rankFullTitles`、`rankScoreMap`、`rankCode`、`rankTitle`、`rankFullTitle`、`scoreToRankLevel`，以及 `fetchLadderProfile`（9 个）。
- 598–923：`viewPlayerStats`、`fetchDetailedPlayerStats`、`onDetailedStatsReplyFinished`、`onUserStatusReplyFinished`、`onLeaderboardReplyFinished`（5 个）。
- 切口：442、597 都是空行（在 `}` 之后）。
- 没有条件编译、没有文件级 `static`、没有匿名命名空间、没有自由函数。函数体里有若干**函数内** `static const QString LOG_TAG = ...`（例如 41 行 `"player_stats"`），它们跟着各自的函数走，不需要复制。
- 文件以 `}` + CRLF 结尾，最后没有空行。

## 基线

- War3Launcher `main@1c151fa`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`scripts/axe_test_game.ps1`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 1c151fa` 到 `C:\War3Build\b1q`），**别从主工作区复制**。C: 空间紧，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### Q1：`RoomManager_Players.cpp` 拆成 3 个文件

| 文件 | 放哪些（基线行） | 个数 |
|---|---|---:|
| `managers/RoomManager_Players.cpp`（保留） | 1–442：includes、切分注释、玩家查询、主机判定、弹窗状态、准备状态日志（`onStatsReplyFinished` … `logReadyStatesTree`） | 17 |
| `managers/RoomManager_Players_Rank.cpp` | 443–597：天梯段位表与 `fetchLadderProfile` | 9 |
| `managers/RoomManager_Players_Stats.cpp` | 598–末尾：查看战绩、详细战绩请求与 3 个回包处理 | 5 |

（合计 31 个。）

规则：

1. 函数体一字不改；各文件内顺序与原文件一致；切口处的空行归前一段。
2. 不需要任何共享声明：所有函数都是 `RoomManager` 成员（声明在 `RoomManager.h`）。**不新建头文件**，`RoomManager.h` 不改。
3. 新文件开头一行注释 `// 由 RoomManager_Players.cpp 按职责切分。函数体保持原样。`，前面放该文件需要的 `#include`（拿不准就把原 1–37 全带上，在 `DESIGN.md` 写清楚每个文件带了哪些、为什么）；与原文件一样，注释行后面直接开始第一个函数。原 1–37 里 `#include "../managers/MapManager.h"` 出现了 3 次，原样保留，不去重（写进 `DESIGN.md`）。
4. **文件结尾**：`_Stats.cpp` 末尾就是原文件末尾（`}` + CRLF，后面没有空行），逐字节一致；保留文件和 `_Rank.cpp` 的末尾就是切口前的内容（`}` + CRLF + 空行）。
5. 函数名、日志字符串（含 emoji、`├─ │ └─`）、函数内 `LOG_TAG`、`tr()` 文本、URL 拼接、`QNetworkReply` 的 `deleteLater` 位置一律不变。
6. `CMakeLists.txt`：2 个新 `.cpp` 登记在主程序 `PROJECT_SOURCES` 里 `managers/RoomManager_Players.cpp` 正下面（`_Rank` 在 `_Stats` 前）；只改这一处。开工前 `ls managers/RoomManager_Players*` 确认没有撞名。
7. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch1q.py`：输入干净的 War3Launcher 根目录，按**定义行锚点**（`QStringList RoomManager::rankCodes() const`、`void RoomManager::viewPlayerStats(const QString &userName)`，不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出；切口处括号深度不为 0 也报错退出。

## 硬性约束

- **只动**：`managers/RoomManager_Players.cpp`、上面 2 个新 `.cpp`、`CMakeLists.txt`（只改主程序源文件列表）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/RoomManager.h`、其他 `managers/RoomManager_*.cpp` 与 `managers/*.cpp`（尤其 `AiControlManager*`、`AiRemoteCommands.cpp`）、`main.cpp`、`helpers/`、`functions/`、`shared/`、`loader/`、任何 `.qml`、`scripts/`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」（例如重复的 `#include`、回包里的错误处理），疑点只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文；代码里的统计接口 URL 原样搬，文档里不要列出。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不访问统计接口，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1q.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；只允许多出文件头注释、`#include` 和空行，不允许少任何行。
2. **定义完整**：31 个 `RoomManager::` 定义各在新文件里出现一次、逐字节相同，输出「函数名 → 新文件 → 起止行」。
3. **头文件**：`RoomManager.h` 字节不变；`git diff --stat` 只列允许的文件。
4. **字符串字面量多重集**：完全相同。
5. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher` 并链接；MinGW 32-bit Release 单编 3 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
6. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1q.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1q\`：

- `Q1-launcher-roomplayers-split.diff`
- `tools/split_batch1q.py`、`tools/verify_batch1q.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动 Launcher：`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1` 全过（走玩家查询、占位、主机判定、准备状态）。
- 启动器「战绩」页（`Scripts\Show-LauncherPage.ps1 -Tab stats`）照常显示段位与战绩。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局；退出 Launcher 一次，无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1q-launcher-roomplayers-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

**做完在本文件末尾加一节「## 完成说明」**，写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- 段位表改成数据驱动：本批只搬不改，可在 `DESIGN.md` 写建议。
- `SettingsManager_Paths.cpp`：以后再排。
- `NetworkManager_Chat.cpp`、`NetworkManager_Ipc.cpp`、`NetworkManager_Responses_Message.cpp`、`ReplayManager_W3g.cpp`、`ClientManager_Rooms.cpp`：一个函数几百到上千行，要先拆函数内部，以后再排。
- `SettingsManager.cpp`、`NetworkManager.cpp`、`RoomManager.cpp`：用户常改，先不排。
- `AiControlManager.cpp`、`AiRemoteCommands.cpp`：用户正在改 AI，不排。

## 完成说明

已完成。基线 War3Launcher `main@1c151fa`。主仓库没有改，没有提交，没有推送。

交付目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1q\`：

- `Q1-launcher-roomplayers-split.diff`（42156 字节）
- `tools/split_batch1q.py`（10676 字节）、`tools/verify_batch1q.py`（14714 字节）
- `MOVE-CHECK.md`（2873 字节）、`DESIGN.md`（2755 字节）、`README.md`（4943 字节）

分析：`analyses/refactor-batch1q-launcher-roomplayers-split.md`（1383 字节）、`analyses/refactor-batch1q-launcher-roomplayers-split-mindmap.md`（879 字节）。

校验：31 个定义各出现一次，函数体差异 0，原行缺失 0，字符串 218/218，`RoomManager.h` 未改。MSVC 32-bit Release 全量编出 `War3Launcher.exe`，三个本批源文件无新增警告。MinGW 32-bit Release 编出三个 `.obj`。干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 退出码 0。`split_batch1q.py` 重放与交付 diff 逐字节相同。实机清单留给审核人。

## Claude 复核（2026-12-19）

- 在 `1c151fa` 的干净副本上 `git apply --cached --check`、`git apply` 都通过。`CMakeLists.txt` 只在主程序源文件列表 `managers/RoomManager_Players.cpp` 正下面加了 2 行（`_Rank` 在 `_Stats` 前）。
- 落位：保留文件 17 个、`_Rank` 9 个、`_Stats` 5 个，与任务表一致。两个新文件都带了原 1–37 的全部 `#include`（包括出现 3 次的 `MapManager.h`），切分注释后面直接开始第一个函数。`_Stats.cpp` 结尾与原文件一致（`}` + CRLF，没有空行）。
- 搬移：31 个块逐字节各在一个文件，没有丢任何行；多出的只有 `#include`、两行切分注释和切口空行；字符串 218 → 218；3 个文件无 BOM、CRLF。
- 编译：MSVC `/GL-` 单编原文件与 3 个新文件 0 警告；外部定义符号 89 = 89。唯一不同的是一个 lambda 里函数内 `LOG_TAG` 的析构符号：MSVC 给 lambda 起的名字里带一个按所在文件算的哈希，换了文件哈希就变，这是预期的，不是多出或少了定义。没有 `RoomManager` 成员被定义两次。MinGW 单编 3 个文件 0 警告。
- `split_batch1q.py` 在新的干净副本上重放，diff 与交付逐字节相同。扫描：补丁里出现的只是原样搬移的代码（调用 `appSecret()` 拼签名，没有密钥原文）和一处注释里的统计接口示例地址，这个地址原来就在源码和之前提交的补丁里；文档里没有列出。
- 结论：可以合入，待实机。
- 合入与实机（2026-12-19 09:05–09:20）：两份补丁一起应用，MSVC 全量 0 警告，MinGW 3 个 `.obj` 0 警告。RoomFlow 6/6、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7（玩家查询、占位、主机判定、准备状态）。战绩页（`Show-LauncherPage.ps1 -Tab stats`）照常显示段位「青铜守护 (D)」、积分 1000（段位表在 `_Rank`）；详细战绩、认证状态、赛季排名三个请求发往本地统计接口 `:4000`，那里没有服务在跑，都是 `Connection refused`，三个回包处理（在 `_Stats`）照常走失败分支并写日志——这是本机环境，不是补丁问题。`Start-AiGame -Hero cm` 进局；退出无 dump，GameConfig 不变。
