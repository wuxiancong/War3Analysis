# Grok Batch 1i 搬移核对

基线：War3Launcher `main@d22b8b9`。干净源码从 `git archive d22b8b9` 解到 `C:\War3Build\g1i`，没有使用主工作区里未提交的 `hooker/` 和 `tester/` 改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `ReplayManager.cpp` 实际有 82 个 `ReplayManager::` 定义，不是任务里粗量的约 80。拆分后仍是 82 个，每个恰好一次。另有匿名命名空间 1 个，合计 83 个顶层定义。函数体连同紧贴的前置注释逐字节相同，差异 0。`autoSaveFolderPath` 的两个重载按参数列表区分，都留在保留文件里。

| 新文件 | 定义数 |
|---|---:|
| `managers/ReplayManager.cpp` | 14 |
| `managers/ReplayManager_Actions.cpp` | 24 |
| `managers/ReplayManager_Tree.cpp` | 19 |
| `managers/ReplayManager_AutoSave.cpp` | 22 |
| `managers/ReplayManager_W3g.cpp` | 3 |

`ReplayManager_Tree.cpp` 收两段：`setSearchText` 到 `toggleExpanded`，以及 `rebuildFiltered` 到 `applyParsedResult`。`ReplayManager_AutoSave.cpp` 收三段：`onGamePathChanged` 到 `requestAutoSaveAfterMatch`，`findLastReplayCandidate` 到 `stopIntervalSaveTimer`，以及 `scheduleAutoSaveRetries` 到 `tryAutoSaveIntervalReplay`。`ReplayManager_W3g.cpp` 收匿名命名空间、`copyReplayFileShared` 到 `finalizeAndRepairW3gFile`，以及 `parseW3gHeader` 到文件末尾。各段内部保持原相对顺序。

## 匿名命名空间

匿名命名空间整块进入 `ReplayManager_W3g.cpp`，仍是匿名，一行未改。命名空间外的调用点是：

- `finalizeAndRepairW3gFile`：`readU16`、`inflateBlock`、`writeU32`、`computeW3gCrc32`
- `parseW3gHeader`：`kMagic`、`readU32`、`readU16`、`inflateBlock`、`readCString`、`decodeEncodedString`、`extractMapName`、`scanDotaHeroActions`、`decodeW3String`、`playerColorToHex`、`raceFlagToText`、`lookupHeroName`

`copyReplayFileShared` 本身不调用这些符号。任务表把 `copyReplayFileShared` 标成 1908–2030，这段行号实际覆盖到 `finalizeAndRepairW3gFile`。为了让匿名命名空间和它的用户留在同一个文件，`finalizeAndRepairW3gFile` 跟 W3G 文件走。没有把它改成外部链接，也没有复制两份。

## 行、守卫与字符串

原文件全部行都还在拆分后的五个实现文件里，缺失 0。多出来的行是四个新文件各自重复的原 include，以及一行头注释 `// 由 ReplayManager.cpp 按方法切分。函数体保持原样。`

`#ifdef Q_OS_WIN` 块落在 `ReplayManager_Actions.cpp`，守卫文本与基线相同。

字符串字面量：基线 272，拆分后 272，缺失 0，多出 0。

每个新文件的 `#include` 都是原文件已有集合的子集，第一个 include 与原文件相同。`managers/ReplayManager.h` 与基线逐字节相同。

`verify_batch1i.py` 退出码 0，`RESULT: PASS`。

## 编译

MSVC 32-bit Release，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。第一次全量编译在链接前因 PDB 接口错误中断，五个 `ReplayManager` 源文件当时已经编过且没有 `warning C`。随后增量重编退出码 0，生成 `War3Launcher.exe`。日志里只有 `AiControlManager.cpp` 的两条 `warning C4573`。同一套 MSVC 参数单独编译基线 `ReplayManager.cpp` 也没有警告。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这五个 `.obj` 时会先编依赖目标，退出码 0。五个 `ReplayManager` 源文件没有 `warning:`。

命令、退出码和与本批文件有关的行在 `README.md`。

## 补丁

干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 退出码都是 0。应用后的 `CMakeLists.txt` 和五个实现文件与拆分树逐字节相同。`git apply` 报告三个新文件末尾有空行，以及一处原有行尾空白，没有改内容。

`split_batch1i.py` 对干净基线重跑后，生成的 diff 与交付的 `I1-launcher-replaymanager-split.diff` 逐字节相同，191717 字节。
