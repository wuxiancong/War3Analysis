# Refactor Grok Batch 1j：War3Launcher `ClientManager.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `managers/ClientManager.cpp` 按方法职责拆成五个实现文件，零可见行为变化，并以可重放的脚本和 `git apply` 补丁交付。
- **命名**：`refactor-batch1j-launcher-clientmanager-split.md`（导图：`refactor-batch1j-launcher-clientmanager-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Launcher main@4099613`。`ClientManager.cpp` 留下连接、登录注册、套接字回调和报文分发。房间列表与 Ping、聊天频道、认证流程、BNFTP 下载分别进入四个新文件。

`applyDirectConnectForLocalHost` 去掉 `static`，声明放进 `managers/ClientManager_internal.h`。`displayedBotServerName` 保持 `static`，进入 Rooms 文件。

基线实际有 59 个 `ClientManager::` 定义和 2 个自由函数。拆分后数量不变，函数体差异 0，字符串字面量 466 条保持不变。`ClientManager.h` 没有改。MSVC 32-bit Release 编出 `War3Launcher.exe`。五个动过的源文件在 MinGW 下编成 `.obj`，没有新增警告。干净基线上补丁可以 `git apply`，重跑 `split_batch1j.py` 得到同一份 diff。

实机登录、房间列表、聊天和 BNFTP 留给审核人，清单在 `War3Analysis/patches/refactor-batch1j/DESIGN.md`。
