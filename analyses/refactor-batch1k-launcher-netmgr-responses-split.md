# Refactor Grok Batch 1k：War3Launcher `NetworkManager_Responses.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `managers/NetworkManager_Responses.cpp` 按回包职责拆成四个实现文件，零可见行为变化，并以可重放的脚本和 `git apply` 补丁交付。
- **命名**：`refactor-batch1k-launcher-netmgr-responses-split.md`（导图：`refactor-batch1k-launcher-netmgr-responses-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Launcher main@1d562b3`。`NetworkManager_Responses.cpp` 留下注册、心跳、Ping、更新进度和机器人信息。进房与房间内动作、消息回包、错误与命令回包分别进入三个新文件。

匿名命名空间整块进入 Message 文件。`relayShopEvent` 的 9 处调用都在 `handleMessageResponse` 里。

基线有 16 个 `NetworkManager::` 定义和 1 个匿名命名空间。拆分后数量不变，函数体差异 0，字符串字面量 404 条保持不变。`NetworkManager.h` 没有改。MSVC 32-bit Release 编出 `War3Launcher.exe`。四个动过的源文件在 MinGW 下编成 `.obj`，没有新增警告。干净基线上补丁可以 `git apply`，重跑 `split_batch1k.py` 得到同一份 diff。

实机注册、房间流程和开局留给审核人，清单在 `War3Analysis/patches/refactor-batch1k/DESIGN.md`。
