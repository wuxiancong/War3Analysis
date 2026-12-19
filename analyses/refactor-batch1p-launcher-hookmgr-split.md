# Refactor Grok Batch 1p：War3Launcher `HookManager.cpp` 按段落拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `managers/HookManager.cpp` 按已有段落标记拆成三个实现文件，零可见行为变化，并以可重放的脚本和 `git apply` 补丁交付。
- **命名**：`refactor-batch1p-launcher-hookmgr-split.md`（导图：`refactor-batch1p-launcher-hookmgr-split-mindmap.md`）
- **分析时间**：2026-12-19

## 结论

基线 `War3Launcher main@f45da94`。`HookManager.cpp` 留下单例、构造析构、DLL 注入核心、检查函数和 Hook DLL 注入。远程函数调用与钩子安装状态进入 Remote 文件。远程导出表读取进入 Exports 文件。两个新文件各自保留一份 `static const QString LOG_TAG = "hook_manager";`。

基线有 37 个 `HookManager::` 定义。拆分后数量不变，函数体差异 0。字符串字面量基线 193 条，拆分后 195 条，多出的两条是新文件里的 `"hook_manager"`。`HookManager.h` 没有改。Exports 文件保持原文件「`}` 后没有换行」的结尾。MSVC 32-bit Release 编出 `War3Launcher.exe`。三个动过的源文件在 MinGW 下编成 `.obj`，没有新增警告。干净基线上补丁可以 `git apply`，重跑 `split_batch1p.py` 得到同一份 diff。

实机注入、房间流程和进局留给审核人，清单在 `War3Analysis/patches/refactor-batch1p/DESIGN.md`。
