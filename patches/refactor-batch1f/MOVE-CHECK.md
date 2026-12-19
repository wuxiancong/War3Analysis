# Grok Batch 1f 搬移核对

基线：War3Launcher `main@7eb7b1b`。干净源码从 `git archive 7eb7b1b` 解到 `C:\War3Build\g1f`，没有使用主工作区里未提交的 `hooker/` 和 `tester/` 改动。

## 方法表

原文件定义 135 个：`ShopEvents::instance`、`NetworkManager` 的构造、析构和成员函数。拆分后仍是 135 个，每个恰好一次。函数体连同紧贴的前置注释逐字节相同，差异 0。

| 新文件 | 定义数 |
|---|---:|
| `managers/NetworkManager.cpp` | 46 |
| `managers/NetworkManager_Commands.cpp` | 30 |
| `managers/NetworkManager_Receive.cpp` | 12 |
| `managers/NetworkManager_Timers.cpp` | 9 |
| `managers/NetworkManager_Helpers.cpp` | 38 |

`managers/NetworkManager.cpp` 留下 `ShopEvents::instance`、`instance`、构造、`normalizedProbeAddress`、析构，以及初始化、Socket、核心网络、二进制协议发送四段。

## 行与字符串

原文件全部行都还在拆分后的五个实现文件里，缺失 0。多出来的 188 行是四个新文件各自重复的 46 条 `#include`，以及一行头注释 `// 由 NetworkManager.cpp 按段落标记拆出。函数体保持原样。`

字符串字面量：基线 949，拆分后 949，缺失 0，多出 0。

每个新文件的 `#include` 都是原文件已有集合的子集，没有新增头。`managers/NetworkManager.h` 与基线逐字节相同。

`verify_batch1f.py` 退出码 0，`RESULT: PASS`。

## 条件编译

`#ifdef ENABLED_LAUNCHER_RANDOM_CHAT_ACTION` 整块留在 `NetworkManager_Commands.cpp`。文件末尾 `#ifdef ENABLE_TEST_HOOKS` 的 `injectTestGameState` 整块留在 `NetworkManager_Helpers.cpp`。

## 编译

MSVC 32-bit Release，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。退出码 0，生成 `War3Launcher.exe`。日志里只有 `AiControlManager.cpp` 的两条 `warning C4573`。同一套 MSVC 参数单独编译基线 `AiControlManager.cpp` 也是这两条，基线 `NetworkManager.cpp` 没有警告。拆出的五个实现文件没有 `warning C`。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这个 `.obj` 时会先编 `War3Hook`，而基线 `hooker/war3hook_ai_jungle_common.inl` 在 MinGW 8.1 下会因 `fscanf_s` 失败。这与本批改动无关。五个动过的 `.cpp` 改用同一套 g++ 参数单独编成 `.obj`，退出码都是 0，没有 `warning:`。基线 `NetworkManager.cpp` 同样 0 警告。

原样输出在 `README.md`。

## 补丁

干净基线上 `git apply --check` 退出码 0，标准输出和标准错误为空。`git apply` 退出码 0。应用后的 `CMakeLists.txt` 和五个实现文件与拆分树逐字节相同。`git apply` 报告三个新文件末尾有空行，这些空行来自原段落末尾，没有改内容。

`split_batch1f.py` 对干净基线重跑后，生成的 diff 与交付的 `F1-launcher-networkmanager-split.diff` 逐字节相同，306581 字节。
