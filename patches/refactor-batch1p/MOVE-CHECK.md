# Grok Batch 1p 搬移核对

基线：War3Launcher `main@f45da94`。干净源码从共享克隆检出到 `C:\War3Build\b1p`，没有使用主工作区里未提交的改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `HookManager.cpp` 有 37 个 `HookManager::` 定义。拆分后仍是 37，每个恰好一次。函数体逐字节相同，差异 0。5 个段落标记行各出现一次。

| 新文件 | 定义数 |
|---|---:|
| `managers/HookManager.cpp` | 17 |
| `managers/HookManager_Remote.cpp` | 15 |
| `managers/HookManager_Exports.cpp` | 5 |

保留文件收单例、构造析构、DLL 注入核心、检查函数和 Hook DLL 注入。Remote 文件收远程函数调用和处理远程钩子。Exports 文件收远程导出表读取。各文件内部保持原相对顺序。切口处的空行归前一段。段落标记跟着下面的函数走。

`verify_batch1p.py` 的 Gate 2 打印了全部「函数名 → 新文件 → 起止行」。重载函数同名，按函数体多重集核对。

## 行、字符串与头文件

原文件全部行（去行尾空白）都还在拆分后的三个实现文件里，缺失 0。多出来的 26 行是两个新文件各自的文件头注释、重复的原 include、`LOG_TAG` 行，以及这些行前后的空行。

字符串字面量：基线 193，拆分后 195。多出的 2 条都是两个新文件里的 `"hook_manager"`。缺失 0。

`managers/HookManager.h` 与基线逐字节相同。`git diff --stat` 只列出允许的 4 个文件。三个实现文件都是 UTF-8 无 BOM、CRLF。基线文件以 `}` 结束且没有换行；`HookManager_Exports.cpp` 保持同一结尾。保留文件和 `_Remote.cpp` 以 `}` + CRLF + 空行结束。

`verify_batch1p.py` 退出码 0，`RESULT: PASS`。

## 编译

MSVC 32-bit Release，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。三个 `HookManager` 源文件先编过，没有 `warning C`。全量编译退出码 0，生成 `War3Launcher.exe`。日志里只有 `AiControlManager.cpp` 的两条既有 `warning C4573`。同一套 MSVC 参数单独编译基线 `HookManager.cpp` 也没有警告。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这三个 `.obj` 时会先编依赖目标，退出码 0。三个源文件没有 `warning:`。

命令、退出码和与本批文件有关的行在 `README.md`。构建过程会改写 `translations_new/`，核对前已还原，没有进入补丁。

## 补丁

干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 退出码都是 0。`git apply` 对 `_Remote.cpp` 文件末尾空行给出 whitespace 提示，文件内容与拆分树逐字节相同。

`split_batch1p.py` 对干净基线重跑后，生成的 diff 与交付的 `P1-launcher-hookmgr-split.diff` 逐字节相同，46408 字节。
