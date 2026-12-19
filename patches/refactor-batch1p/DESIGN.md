# Grok Batch 1p 设计说明

基线 War3Launcher `main@f45da94`。`managers/HookManager.h` 零改动。本批不新建头文件。

## 分组

切点落在段落标记行，由段落锚点定位，不按行号。锚点是 `// ==================== 远程函数调用 ====================` 和 `// ==================== 远程函数导出信息相关方法 ====================`。段落标记跟着它下面的函数走。切口处的空行归前一段。

| 文件 | 内容 |
|---|---|
| `managers/HookManager.cpp` | 原 include、`LOG_TAG`、`instance` … `getLoadDllPath`，含「检查函数」「Hook DLL 注入」两段 |
| `managers/HookManager_Remote.cpp` | 「远程函数调用」「处理远程钩子相关的函数」：`callHookFunction` … `hookStatusToString` |
| `managers/HookManager_Exports.cpp` | 「远程函数导出信息相关方法」：`getRemoteExportFunctions` … `parseRemoteExportTable` |

各文件内部保持原相对顺序。原文件以 `}` 结束且后面没有换行；`_Exports.cpp` 保持这一结尾，与基线末尾 20 字节相同。保留文件和 `_Remote.cpp` 以切口前的 `}` + CRLF + 空行结束。

## include 与 LOG_TAG

三个实现文件都带上原文件 1–9 行的全部 `#include`。原 include 没有条件编译。拿不准最小集合时全带，避免漏掉 `HookManager.h`、`ProcessHelper`、`DebugHelper` 和 Qt 头。新文件第一行是 `// 由 HookManager.cpp 按段落切分。函数体保持原样。`

`LOG_TAG` 仍是文件作用域的 `static const QString LOG_TAG = "hook_manager";`。保留文件第 11 行不动。两个新文件各在 `#include` 之后放一份逐字节相同的这一行，后跟一个空行。每个翻译单元各有一份同值内部常量，日志标签仍是 `hook_manager`。没有把它挪进头文件，也没有改成别的写法。

本文件没有 `PERF_FUNCTION()`，也没有 `tr()`。Win32 句柄的打开 / 关闭位置不变。

## 没有顺手改的疑点

- `injectDLL`、`isDllInjected`、`injectHookDll`、`injectLoadDll`、`callHookFunction`、`initialize`、`installAllHooks`、`uninstallAllHooks`、`getHookStatus`、`isInstalledOrInstalling`、`getRemoteExportFunctions`、`getRemoteFunctionInfo` 都有按进程名和按 PID 两套重载。按进程名的版本查出 PID 后再调 PID 版本。后续可合并，本批只搬不改。
- `injectDLLInternal` 在失败和成功路径上关闭进程句柄和远程线程句柄。
- `callRemoteFunction` 打开进程句柄后，中途失败会 `CloseHandle`。
- `getRemoteExportFunctions(DWORD, …)` 在读完导出表后关闭进程句柄。
- `isDllInjected(DWORD, …)` 通过 `ProcessHelper::openProcessByPid` 打开进程，本函数里没有对应的关闭调用。

## 实机验证清单（由 Claude 执行）

- 启动 Launcher，1.27、1.24.4、1.26 各起一次 war3：`hook.dll` 注入成功、安装段 0 失败、钩子个数与拆分前一致（走 `injectHookDll` / `callHookFunction` / `installAllHooks`）。
- `logs\hook_manager.log` 照常写出，标签不变。
- `Test-RoomFlow.ps1`；`Scripts\Start-AiGame.ps1 -Hero cm` 进局。
- 退出 Launcher 一次（走 `uninstallAllHooks`），没有崩溃转储。
