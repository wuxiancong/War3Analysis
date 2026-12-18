# Grok Batch 1h 搬移核对

基线：War3Launcher `main@bfb0875`。干净源码从 `git archive bfb0875` 解到 `C:\War3Build\g1h`，没有使用主工作区里未提交的 `hooker/` 和 `tester/` 改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `SettingsManager.cpp` 实际有 203 个 `SettingsManager::` 定义，不是任务里粗量的 197。拆分后仍是 203 个，每个恰好一次。另有匿名命名空间 1 个、文件内 `static` 函数 1 个，合计 205 个顶层定义。函数体连同紧贴的前置注释、AI 修改标记和 `#ifdef ENABLE_TEST_HOOKS` 守卫逐字节相同，差异 0。

| 新文件 | 定义数 |
|---|---:|
| `managers/SettingsManager.cpp` | 23 |
| `managers/SettingsManager_Setters.cpp` | 76 |
| `managers/SettingsManager_GameSync.cpp` | 13 |
| `managers/SettingsManager_KeySchemes.cpp` | 11 |
| `managers/SettingsManager_Paths.cpp` | 41 |
| `managers/SettingsManager_SharedMemory.cpp` | 12 |
| `managers/SettingsManager_Shout.cpp` | 15 |
| `managers/SettingsManager_Storage.cpp` | 12 |

`SettingsManager_GameSync.cpp` 收三段：`settingValueTable` 到 `applyCameraDistanceFromGame`，单独的 `applyAllGameSettingsToAppData`，以及 `loadKeySetting` 到 `syncKeySetting`。`SettingsManager_SharedMemory.cpp` 收两段：`updateSharedMemoryKey` 到 `notifyEnabledChanged`，以及 `updateDisplaySettingsToSharedMemory` 到 `updateReplaySettingsToSharedMemory`。各段内部保持原相对顺序。

匿名命名空间 `kKeyFieldDefs` 跟改键方案走。`static unwrapUtf8MisreadAsLatin1` 跟喊话走。段落标记「跨线程/启动期 GameConfig.ini 静态读写入口」是 `SettingsManager_Storage.cpp` 的第一段内容。

## 行、守卫与字符串

原文件全部行都还在拆分后的八个实现文件里，缺失 0。多出来的行是七个新文件各自重复的原 include，以及一行头注释 `// 由 SettingsManager.cpp 按方法切分。函数体保持原样。`

`#ifdef ENABLE_TEST_HOOKS` 块落在 `SettingsManager_GameSync.cpp`，守卫文本与基线相同。

字符串字面量：基线 1781，拆分后 1781，缺失 0，多出 0。

每个新文件的 `#include` 都是原文件已有集合的子集，第一个 include 与原文件相同。`managers/SettingsManager.h` 与基线逐字节相同。

`verify_batch1h.py` 退出码 0，`RESULT: PASS`。

## 编译

MSVC 32-bit Release，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。退出码 0，生成 `War3Launcher.exe`。八个 `SettingsManager` 源文件没有 `warning C`。日志里只有 `AiControlManager.cpp` 的两条 `warning C4573`。同一套 MSVC 参数单独编译基线 `SettingsManager.cpp` 也没有警告。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这八个 `.obj` 时会先编依赖目标，退出码 0。八个 `SettingsManager` 源文件没有 `warning:`。

命令、退出码和与本批文件有关的行在 `README.md`。

## 补丁

干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 退出码都是 0。应用后的 `CMakeLists.txt` 和八个实现文件与拆分树逐字节相同。`git apply` 报告六个新文件末尾有空行，这些空行来自原方法段末尾，没有改内容。

`split_batch1h.py` 对干净基线重跑后，生成的 diff 与交付的 `H1-launcher-settingsmanager-split.diff` 逐字节相同，322758 字节。
