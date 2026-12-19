# Refactor Grok Batch 1h：War3Launcher `SettingsManager.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `managers/SettingsManager.cpp` 按方法职责拆成八个实现文件，零可见行为变化，并以可重放的脚本和 `git apply` 补丁交付。
- **命名**：`refactor-batch1h-launcher-settingsmanager-split.md`（导图：`refactor-batch1h-launcher-settingsmanager-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Launcher main@303f902`。`SettingsManager.cpp` 留下生命周期、全部设置读写、恢复默认和显示模式。属性 setter、游戏设置同步、改键方案、语言与路径、共享内存、喊话、启动期静态读写分别进入七个新文件。

基线实际有 203 个 `SettingsManager::` 定义，拆分后仍是 203 个，函数体差异 0，字符串字面量 1781 条保持不变。`SettingsManager.h` 没有改。MSVC 32-bit Release 编出 `War3Launcher.exe`。八个动过的源文件在 MinGW 下编成 `.obj`，没有新增警告。干净基线上补丁可以 `git apply`，重跑 `split_batch1h.py` 得到同一份 diff。

实机设置页、改键方案、翻译发送和开局共享内存留给审核人，清单在 `War3Analysis/patches/refactor-batch1h/DESIGN.md`。
