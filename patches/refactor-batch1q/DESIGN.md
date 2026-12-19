# Grok Batch 1q 设计说明

基线 War3Launcher `main@1c151fa`。`managers/RoomManager.h` 零改动。本批不新建头文件。开工前 `managers/` 下只有 `RoomManager_Players.cpp`，没有撞名。

## 分组

切点落在函数定义行，由定义锚点定位，不按行号。锚点是 `QStringList RoomManager::rankCodes() const` 和 `void RoomManager::viewPlayerStats(const QString &userName)`。两处切点的括号深度都是 0。切口处的空行归前一段。

| 文件 | 函数 |
|---|---|
| `managers/RoomManager_Players.cpp` | 原 include、38 行注释、`onStatsReplyFinished` … `logReadyStatesTree` |
| `managers/RoomManager_Players_Rank.cpp` | `rankCodes` … `fetchLadderProfile` |
| `managers/RoomManager_Players_Stats.cpp` | `viewPlayerStats` … `onLeaderboardReplyFinished` |

各文件内部保持原相对顺序。原文件以 `}` + CRLF 结尾，后面没有空行；`_Stats.cpp` 保持这一结尾。保留文件和 `_Rank.cpp` 以切口前的 `}` + CRLF + 空行结束。

## include

三个实现文件都带上原文件 1–37 行的全部 `#include`。原 include 没有条件编译。`#include "../managers/MapManager.h"` 出现三次，原样保留，不去重。拿不准最小集合时全带。

新文件先放这 37 行 include，再放一行 `// 由 RoomManager_Players.cpp 按职责切分。函数体保持原样。`，注释后面直接开始第一个函数，中间没有空行，与原文件 37–39 行的衔接方式相同。原 38 行注释 `// 由 RoomManager.cpp 按方法切分。函数体保持原样。` 只留在保留文件。

函数内的 `static const QString LOG_TAG` 跟着各自的函数走，没有复制到文件作用域。`tr()`、`PERF_FUNCTION()`、`QNetworkReply::deleteLater` 的位置不变。统计接口 URL 原样搬进新文件，本文不列出。

## 没有顺手改的疑点

- 原 include 三次包含 `../managers/MapManager.h`。
- `rankCodes`、`rankTitles`、`rankFullTitles`、`rankScoreMap` 各自返回一份表。后续可改成数据驱动，本批只搬不改。
- `onStatsReplyFinished`、`fetchLadderProfile`、三个详细战绩回包在错误路径上记日志后返回；`deleteLater` 仍在回包处理开头。
- `viewPlayerStats` 与 `fetchDetailedPlayerStats` 在玩家名为空时写入同一条 `tr()` 错误文字。

## 实机验证清单（由 Claude 执行）

- 启动 Launcher：`Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`、`Test-ReadyColor.ps1` 全过（走玩家查询、占位、主机判定、准备状态）。
- 启动器「战绩」页（`Scripts\Show-LauncherPage.ps1 -Tab stats`）照常显示段位与战绩。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局；退出 Launcher 一次，没有崩溃转储。
