# Grok Batch 1g 搬移核对

基线：War3Launcher `main@503ce7a`。干净源码从 `git archive 503ce7a` 解到 `C:\War3Build\g1g`，没有使用主工作区里未提交的 `hooker/` 和 `tester/` 改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `RoomManager.cpp` 实际有 155 个 `RoomManager::` 定义，不是任务里粗量的 142。拆分后仍是 155 个，每个恰好一次。函数体连同紧贴的前置注释逐字节相同，差异 0。基线这些方法前面没有紧贴的说明注释。

| 新文件 | 定义数 |
|---|---:|
| `managers/RoomManager.cpp` | 12 |
| `managers/RoomManager_Requests.cpp` | 14 |
| `managers/RoomManager_Receive.cpp` | 33 |
| `managers/RoomManager_Players.cpp` | 31 |
| `managers/RoomManager_State.cpp` | 41 |
| `managers/RoomManager_Properties.cpp` | 24 |

`RoomManager_Requests.cpp` 收两段：`requestPreJoin` 到 `isRoomInCooldown`，以及 `sendCreateRoomCommand` 到 `verifyMapCrc`。`RoomManager_Players.cpp` 收两段：`onStatsReplyFinished` 到 `setIsChatPopupVisible`，以及 `logReadyStatesTree` 到文件末尾。各段内部保持原相对顺序。

## 行与字符串

原文件全部行都还在拆分后的六个实现文件里，缺失 0。多出来的行是五个新文件各自重复的原 include，以及一行头注释 `// 由 RoomManager.cpp 按方法切分。函数体保持原样。` 原文件把 `MapManager.h` 写了三次，新文件照原样保留。

字符串字面量：基线 869，拆分后 869，缺失 0，多出 0。

每个新文件的 `#include` 都是原文件已有集合的子集。`managers/RoomManager.h` 与基线逐字节相同。

`verify_batch1g.py` 退出码 0，`RESULT: PASS`。

## 编译

MSVC 32-bit Release，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。退出码 0，生成 `War3Launcher.exe`。日志里只有 `AiControlManager.cpp` 的两条 `warning C4573`。同一套 MSVC 参数单独编译基线 `AiControlManager.cpp` 也是这两条，基线 `RoomManager.cpp` 没有警告。拆出的六个实现文件没有 `warning C`。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这六个 `.obj` 时会先编依赖目标，退出码 0。六个 `RoomManager` 源文件没有 `warning:`。

原样输出在 `README.md`。

## 补丁

干净基线上 `git apply --check` 退出码 0，标准输出和标准错误为空。`git apply` 退出码 0。应用后的 `CMakeLists.txt` 和六个实现文件与拆分树逐字节相同。`git apply` 报告四个新文件末尾有空行，这些空行来自原方法段末尾，没有改内容。

`split_batch1g.py` 对干净基线重跑后，生成的 diff 与交付的 `G1-launcher-roommanager-split.diff` 逐字节相同，322528 字节。
