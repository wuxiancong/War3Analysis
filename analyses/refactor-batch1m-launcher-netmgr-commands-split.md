# Refactor Grok Batch 1m：War3Launcher `NetworkManager_Commands.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `managers/NetworkManager_Commands.cpp` 按指令职责拆成四个实现文件，零可见行为变化，并以可重放的脚本和 `git apply` 补丁交付。
- **命名**：`refactor-batch1m-launcher-netmgr-commands-split.md`（导图：`refactor-batch1m-launcher-netmgr-commands-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Launcher main@9a17f2e`。`NetworkManager_Commands.cpp` 留下注册、心跳和通用指令。房间、商店与匹配、局内进度与聊天分别进入三个新文件。

基线有 30 个 `NetworkManager::` 定义。拆分后数量不变，函数体差异 0，字符串字面量 248 条保持不变。`NetworkManager.h` 没有改。MSVC 32-bit Release 编出 `War3Launcher.exe`。四个动过的源文件在 MinGW 下编成 `.obj`，没有新增警告。干净基线上补丁可以 `git apply`，重跑 `split_batch1m.py` 得到同一份 diff。

实机注册、房间流程、开局和聊天翻译留给审核人，清单在 `War3Analysis/patches/refactor-batch1m/DESIGN.md`。
