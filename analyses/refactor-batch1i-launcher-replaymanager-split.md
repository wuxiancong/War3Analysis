# Refactor Grok Batch 1i：War3Launcher `ReplayManager.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `managers/ReplayManager.cpp` 按方法职责拆成五个实现文件，零可见行为变化，并以可重放的脚本和 `git apply` 补丁交付。
- **命名**：`refactor-batch1i-launcher-replaymanager-split.md`（导图：`refactor-batch1i-launcher-replaymanager-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Launcher main@554b0ab`。`ReplayManager.cpp` 留下单例、目录路径、列表模型和选中项详情。刷新与播放动作、搜索排序与目录树、自动保存、W3G 解析分别进入四个新文件。

匿名命名空间整块进入 `ReplayManager_W3g.cpp`。命名空间外的用户是 `finalizeAndRepairW3gFile` 和 `parseW3gHeader`，这两个方法也在同一文件。

基线实际有 82 个 `ReplayManager::` 定义，拆分后仍是 82 个，函数体差异 0，字符串字面量 272 条保持不变。`ReplayManager.h` 没有改。MSVC 32-bit Release 编出 `War3Launcher.exe`。五个动过的源文件在 MinGW 下编成 `.obj`，没有新增警告。干净基线上补丁可以 `git apply`，重跑 `split_batch1i.py` 得到同一份 diff。

实机录像页、自动保存和定时保存留给审核人，清单在 `War3Analysis/patches/refactor-batch1i/DESIGN.md`。
