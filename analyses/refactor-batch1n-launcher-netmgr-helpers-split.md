# Refactor Grok Batch 1n：War3Launcher `NetworkManager_Helpers.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `managers/NetworkManager_Helpers.cpp` 按辅助函数职责拆成三个实现文件，零可见行为变化，并以可重放的脚本和 `git apply` 补丁交付。
- **命名**：`refactor-batch1n-launcher-netmgr-helpers-split.md`（导图：`refactor-batch1n-launcher-netmgr-helpers-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Launcher main@26889a3`。`NetworkManager_Helpers.cpp` 留下 CRC、地址、房间游戏状态、套接字事件槽和测试注入。字符串转换和机器人状态文本分别进入两个新文件。

基线有 38 个 `NetworkManager::` 定义。拆分后数量不变，函数体差异 0，字符串字面量 278 条保持不变。`getRegistrationStateString` 上一行的返回类型跟着该函数进入 Strings 文件。`NetworkManager.h` 没有改。MSVC 32-bit Release 编出 `War3Launcher.exe`。三个动过的源文件在 MinGW 下编成 `.obj`，保留文件在不定义 `ENABLE_TEST_HOOKS` 时也能编过，没有新增警告。干净基线上补丁可以 `git apply`，重跑 `split_batch1n.py` 得到同一份 diff。

实机注册、房间流程和机器人状态查询留给审核人，清单在 `War3Analysis/patches/refactor-batch1n/DESIGN.md`。
