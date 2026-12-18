# Grok Batch 1l 设计说明

基线 War3Launcher `main@d904e68`。`managers/GameManager.h` 零改动。本批不新建头文件。

## 分组

切点落在函数之间，由函数签名锚点定位，不按行号。原文件函数之间没有注释块。

| 文件 | 函数 |
|---|---|
| `managers/GameManager.cpp` | 原 include、`ZH_HERO_NAMES`、`instance`、构造、析构、`cleanup`、`ensureDirectoriesExist`、`getLastHeroIconUpdatedIndex` … `heroPickChangedTrigger`、`refreshDataTrigger`、`onRefreshTimeout`、`onWaitingHeroTimerTimeout` |
| `managers/GameManager_Notify.cpp` | `notifyHeroIconConverted` … `notifyAiHeroPickRequested`，含中间的 `nmTeamHeroPoolTrigger` |
| `managers/GameManager_Pick.cpp` | `getLastPickedHeroIndex` … `setPreviewHeroIndex`，以及 `isHeroWaiting` … `getFirstPickTeam` |
| `managers/GameManager_Stats.cpp` | `getKills` … `getHeroLevel`，以及 `getItem` … `getApm` |
| `managers/GameManager_Heroes.cpp` | `getHeroTeam`、`getLocalPlayerTeam`、`isHeroAllowedForLocalPlayer`、`getHeroAttribute`，以及 `getAllHeroIconSource` … `getMatchup` |

同一新文件里不相邻的原函数，仍按原文件中的先后顺序排列。`ZH_HERO_NAMES` 留在保留文件，`getHeroName` 在 Heroes 文件里继续通过静态成员访问它。

## include

五个实现文件都带上原文件 1–15 行的全部 `#include`。原 include 没有条件编译。拿不准最小集合时全带，避免漏掉 `PerformanceProbe.h`、`IpcManager`、`DotaHeroHelper` 和 Qt 头。新文件第一行是 `// 由 GameManager.cpp 按职责切分。函数体保持原样。` 原 include 的第一项仍是 `"../managers/ThreadManager.h"`。

`PERF_FUNCTION()` 和 `PERF_PARAMETER()` 留在原来的 Notify 函数开头，位置不变。

## 翻译

`tr()` 写在 `GameManager::` 成员函数里，`QT_TR_NOOP` 写在静态成员 `ZH_HERO_NAMES` 里。Qt 的翻译上下文仍是 `GameManager`。`lupdate` 之后 `.ts` 里 `<location filename=…>` 会改到新文件名和行号，`<name>GameManager</name>` 不变。本批没有改 `translations*/`。

## 没有顺手改的疑点

- `notifTurnRoundChanged` 的函数名少了 `y`，本批保持原拼写。
- `notifyNotYourTurnToPick` 函数体开头有三行注释掉的代码，随函数整段搬到 Notify 文件。
- `isPlayerPickCompletedBySlotIndex` 里有两行注释掉的返回语句，随函数整段搬到 Pick 文件。
- 战绩 getter 里反复出现 `if (playerId < 0 || playerId >= MAX_SLOT)` 和共享内存读取。本批只搬不改。后续可抽成辅助函数，越界时的返回值仍按各 getter 现有写法保留。
- `getItem` 额外检查 `itemIndex` 是否落在 0–5。
- `getMatchup` 也有 `playerId` 越界检查，本批随 Heroes 文件一起搬。

## 实机验证清单（由 Claude 执行）

- 启动 Launcher，统计页 / 对局页正常显示（`Scripts\Show-LauncherPage.ps1 -Tab stats`）。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局：选英雄流程走完（`notifyHeroPicked`、`notifyHeroPickCompleted`）、英雄图标和名字显示、局内战绩数字在变。
- `Test-RoomFlow.ps1` 全过。
- 退出 Launcher 一次，没有崩溃转储。
