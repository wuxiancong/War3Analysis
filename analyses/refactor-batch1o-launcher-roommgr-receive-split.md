# Refactor Grok Batch 1o：War3Launcher `RoomManager_Receive.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `managers/RoomManager_Receive.cpp` 按收包职责拆成三个实现文件，零可见行为变化，并以可重放的脚本和 `git apply` 补丁交付。
- **命名**：`refactor-batch1o-launcher-roommgr-receive-split.md`（导图：`refactor-batch1o-launcher-roommgr-receive-split-mindmap.md`）
- **分析时间**：2026-12-19

## 结论

基线 `War3Launcher main@1a15247`。`RoomManager_Receive.cpp` 留下连接、读包、W3GS 分派、发包、聊天、断线和切服。包处理函数进入 Handlers 文件。服务端推送、房间 ID 守卫和机器人切换进入 Events 文件。

基线有 33 个 `RoomManager::` 定义。拆分后数量不变，函数体差异 0，字符串字面量 210 条保持不变。`RoomManager.h` 没有改。MSVC 32-bit Release 编出 `War3Launcher.exe`。三个动过的源文件在 MinGW 下编成 `.obj`，没有新增警告。干净基线上补丁可以 `git apply`，重跑 `split_batch1o.py` 得到同一份 diff。

实机注册、房间流程和进局留给审核人，清单在 `War3Analysis/patches/refactor-batch1o/DESIGN.md`。
