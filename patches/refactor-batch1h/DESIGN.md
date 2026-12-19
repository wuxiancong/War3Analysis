# Grok Batch 1h 设计说明

基线 War3Launcher `main@303f902`。`managers/SettingsManager.h` 零改动。没有新建 `managers/SettingsManager_p.h`。

## 分组

切点落在方法之间，按任务表的首尾方法名切开。没有调整分组。

| 文件 | 方法 |
|---|---|
| `managers/SettingsManager.cpp` | 文件头、`instance`、构造、析构，直到 `getPrimaryScreenInfo` |
| `managers/SettingsManager_Setters.cpp` | `getKey` … `setAdvancedShoutEffectsEnabled` |
| `managers/SettingsManager_GameSync.cpp` | `settingValueTable` … `applyCameraDistanceFromGame`，以及 `applyAllGameSettingsToAppData`，以及 `loadKeySetting` … `syncKeySetting` |
| `managers/SettingsManager_KeySchemes.cpp` | `keySchemeGroupName` … `switchKeySchemeInternal` |
| `managers/SettingsManager_Paths.cpp` | `languageCode` … `preloadMapCRCs` |
| `managers/SettingsManager_SharedMemory.cpp` | `updateSharedMemoryKey` … `notifyEnabledChanged`，以及 `updateDisplaySettingsToSharedMemory` … `updateReplaySettingsToSharedMemory` |
| `managers/SettingsManager_Shout.cpp` | `initShoutTemplate` … `reloadChatSettingsFromIni` |
| `managers/SettingsManager_Storage.cpp` | 段落标记「跨线程/启动期 GameConfig.ini 静态读写入口」… `saveCustomBotServerAcrossStorages` |

游戏同步和共享内存两段在原文件里不相邻，搬进同一个新文件时仍按原文件中的先后顺序排列。

匿名命名空间 `kKeyFieldDefs` 只在改键方案方法里使用，整块跟 `SettingsManager_KeySchemes.cpp`。`static unwrapUtf8MisreadAsLatin1` 只在喊话修复里使用，跟 `SettingsManager_Shout.cpp`。没有发现被多个新文件共用的文件级辅助，所以不建内部头。

`#ifdef ENABLE_TEST_HOOKS` 包着 `testKnownSettingKeys` 和 `testGetSettingValue`，跟游戏同步走。`REPLAY-SPEED-UNLOCK` 成对标记分别留在录像设置方法和录像共享内存方法所在文件。

跨文件调用的都是 `SettingsManager.h` 里已经声明的成员。

## include

新文件照抄原文件的 include 块，顺序与原文相同。原文件第一行是 `"../managers/TranslateManager.h"`，任务允许保持原文件写法。清单：

- `"../managers/TranslateManager.h"`
- `"../blockers/SystemHotkeyBlocker.h"`
- `"../PerformanceProbe.h"`
- `"../extractors/JassExtractor.h"`
- `"../managers/AnimationManager.h"`
- `"../managers/ThreadManager.h"`
- `"../helpers/KeyboardHelper.h"`
- `"../managers/MapManager.h"`
- `"../managers/IpcManager.h"`
- `"../helpers/DebugHelper.h"`
- `"../helpers/FileHelper.h"`
- `"../helpers/PathHelper.h"`
- `"SettingsManager.h"`
- `"../GlobalConfig.h"`
- `"RegisterManager.h"`
- `<QCoreApplication>`
- `<QGuiApplication>`
- `<QtConcurrentRun>`
- `<QFutureWatcher>`
- `<QStandardPaths>`
- `<QTextStream>`
- `<QFileInfo>`
- `<QSettings>`
- `<QProcess>`
- `<QScreen>`
- `<QRect>`
- `<QDir>`
- `<QUrl>`
- `<QTextCodec>`

`CMakeLists.txt` 只在主程序 `PROJECT_SOURCES` 里、`managers/SettingsManager.cpp` 下面登记七个新文件。

## 未合并项

- `loadAllSettingsFromIni`、`saveAllSettings` 只随文件搬走，函数内部不拆。
- 上百个 setter 不改成宏或模板。
- Bot 服务器与自定义地址相关方法只搬位置。

## 没有顺手改的疑点

- 任务粗量 197 个方法，基线实际定义 203 个。拆分按实际定义走。
- 段落标记「跨线程/启动期 GameConfig.ini 静态读写入口」和 `readBootLanguageCode` 之间隔着一行空行。切分时仍把该标记作为 `SettingsManager_Storage.cpp` 的第一段内容。

## 实机验证清单（由 Claude 执行）

- 启动器冷启动一次：设置从 GameConfig.ini 正常读入（`Scripts\Show-LauncherPage.ps1 -Tab settings` 各设置子页截图，`-SettingsTab 0…` 依次）。
- 改一项显示设置与一项改键再改回（通过 RemoteControl / IPC），确认保存后重启仍在、共享内存同步（`Start-AiGame` 进局后 hook 日志里读到）。
- 切一次改键方案再切回。
- `War3Bot\test\scripts\Test-ChatTranslateSend`、`Test-RoomFlow`。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局，确认显示 / 录像设置写进共享内存。
