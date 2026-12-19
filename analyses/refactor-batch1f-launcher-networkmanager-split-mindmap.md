# Refactor Grok Batch 1f：War3Launcher `NetworkManager.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `NetworkManager.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1f-launcher-networkmanager-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B1F["Grok Batch 1f\nWar3Launcher main@7eb7b1b\nNetworkManager.cpp"]

    B1F --> Keep["NetworkManager.cpp\n初始化、Socket、核心网络、协议发送"]
    B1F --> Cmd["NetworkManager_Commands.cpp\n业务指令"]
    B1F --> Recv["NetworkManager_Receive.cpp\n接收与响应"]
    B1F --> Timers["NetworkManager_Timers.cpp\n定时器、上传"]
    B1F --> Help["NetworkManager_Helpers.cpp\n辅助函数"]

    B1F --> Gate["135 个定义\n函数体差异 0\n字符串 949"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 单独编 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
