# Refactor Grok Batch 1n：War3Launcher `NetworkManager_Helpers.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `NetworkManager_Helpers.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1n-launcher-netmgr-helpers-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B1N["Grok Batch 1n\nWar3Launcher main@26889a3\nNetworkManager_Helpers.cpp"]

    B1N --> Keep["NetworkManager_Helpers.cpp\nCRC、地址、房间状态、套接字槽、测试注入"]
    B1N --> Strings["NetworkManager_Helpers_Strings.cpp\n状态、模式、错误码转字符串"]
    B1N --> Bot["NetworkManager_Helpers_BotStatus.cpp\n服务器标签与机器人状态文本"]

    B1N --> Gate["38 个定义\n函数体差异 0\n字符串 278"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj\n无 TEST_HOOKS 单编保留文件"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
