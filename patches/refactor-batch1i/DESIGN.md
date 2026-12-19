# Grok Batch 1i 设计说明

基线 War3Launcher `main@554b0ab`。`managers/ReplayManager.h` 零改动。

## 分组

切点落在方法之间。任务表把 W3G 段写成 `copyReplayFileShared`（1908–2030）。这段行号实际还包含 `finalizeAndRepairW3gFile`。匿名命名空间的用户是 `finalizeAndRepairW3gFile` 和 `parseW3gHeader`，所以 W3G 文件收 `copyReplayFileShared` 到 `finalizeAndRepairW3gFile`，再收 `parseW3gHeader` 到文件末尾。其余分组按任务表切开。

| 文件 | 方法 |
|---|---|
| `managers/ReplayManager.cpp` | 文件头 include、`instance`、构造、析构，直到 `selectedDetail` |
| `managers/ReplayManager_Actions.cpp` | `refresh` … `formatFileSize` |
| `managers/ReplayManager_Tree.cpp` | `setSearchText` … `toggleExpanded`，以及 `rebuildFiltered` … `applyParsedResult` |
| `managers/ReplayManager_AutoSave.cpp` | `onGamePathChanged` … `requestAutoSaveAfterMatch`，以及 `findLastReplayCandidate` … `stopIntervalSaveTimer`，以及 `scheduleAutoSaveRetries` … `tryAutoSaveIntervalReplay` |
| `managers/ReplayManager_W3g.cpp` | 匿名命名空间，以及 `copyReplayFileShared` … `finalizeAndRepairW3gFile`，以及 `parseW3gHeader` … 文件末尾 |

目录树、自动保存和 W3G 三段在原文件里不相邻，搬进同一个新文件时仍按原文件中的先后顺序排列。

保留文件不再包含匿名命名空间。命名空间原来夹在 include 和 `instance` 之间，拆分后整块进入 `ReplayManager_W3g.cpp`。

## 匿名命名空间用户核对

命名空间外实际调用这些符号的方法是 `finalizeAndRepairW3gFile` 和 `parseW3gHeader`。`copyReplayFileShared` 不调用它们。`unitIdFromAbilityItemId` 和 `unitIdFromBytesForward` 只在命名空间内部使用。

因此 `finalizeAndRepairW3gFile` 必须和匿名命名空间在同一个文件。命名空间保持匿名，没有改成外部链接，也没有复制两份。`tryAutoSaveIntervalReplay` 只调用头文件里已声明的 `finalizeAndRepairW3gFile`。

## include

新文件照抄原文件的 include 块，顺序与原文相同。原文件第一行是 `"../functions/MainUIFunction.h"`，任务允许保持原文件写法。清单：

- `"../functions/MainUIFunction.h"`
- `"../managers/SettingsManager.h"`
- `"../managers/ReplayManager.h"`
- `"../managers/ThreadManager.h"`
- `"../helpers/DotaHeroHelper.h"`
- `"../managers/GameManager.h"`
- `"../monitors/DataMonitor.h"`
- `"../monitors/GameMonitor.h"`
- `"../helpers/DebugHelper.h"`
- `"../managers/IpcManager.h"`
- `"../GlobalConfig.h"`
- `<QtConcurrent/QtConcurrent>`
- `<QGuiApplication>`
- `<QDesktopServices>`
- `<QMetaObject>`
- `<QClipboard>`
- `<QTextCodec>`
- `<QFileInfo>`
- `<QMimeData>`
- `<QProcess>`
- `<QRegExp>`
- `<QTimer>`
- `<QFile>`
- `<QUrl>`
- `<QDir>`
- `<QDirIterator>`
- `<algorithm>`
- `<cstring>`
- `<zlib.h>`

`CMakeLists.txt` 只在主程序 `PROJECT_SOURCES` 里、`managers/ReplayManager.cpp` 下面登记四个新文件。

## 未合并项

- `parseW3gHeader` 只随文件搬走，函数内部不拆。
- 录像解析不改成独立的解析类。

## 没有顺手改的疑点

- 任务粗量约 80 个方法，基线实际定义 82 个。拆分按实际定义走。
- 任务表把 W3G 用户写成 `copyReplayFileShared`，实际直接使用匿名命名空间的是 `finalizeAndRepairW3gFile` 和 `parseW3gHeader`。

## 实机验证清单（由 Claude 执行）

- 启动器设置 →「录像」子页（`Scripts\Show-LauncherPage.ps1 -Tab settings -SettingsTab 5`）：录像数、目录树正常。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局，结束后看录像目录里是否新增自动保存的录像、文件名符合命名方式。
- RemoteControl `setting set replaySaveIntervalMinutes …` 开定时保存一局再恢复。
