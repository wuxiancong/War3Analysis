# Refactor Grok Batch 1p：War3Launcher `HookManager.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `HookManager.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1p-launcher-hookmgr-split-mindmap.md`
- **分析时间**：2026-12-19

```mermaid
flowchart LR
    B1P["Grok Batch 1p\nWar3Launcher main@f45da94\nHookManager.cpp"]

    B1P --> Keep["HookManager.cpp\n单例、注入核心、检查函数、Hook DLL 注入"]
    B1P --> Remote["HookManager_Remote.cpp\n远程函数调用与钩子安装状态"]
    B1P --> Exports["HookManager_Exports.cpp\n远程导出表读取"]

    B1P --> Gate["37 个定义\n函数体差异 0\n字符串 193 到 195"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
