# Refactor Grok Batch 1k：War3Launcher `NetworkManager_Responses.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `NetworkManager_Responses.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1k-launcher-netmgr-responses-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B1K["Grok Batch 1k\nWar3Launcher main@2b5bc73\nNetworkManager_Responses.cpp"]

    B1K --> Keep["NetworkManager_Responses.cpp\n注册、心跳、Ping、进度、机器人信息"]
    B1K --> Room["NetworkManager_Responses_Room.cpp\n进房、启动 War3、房间动作"]
    B1K --> Message["NetworkManager_Responses_Message.cpp\n匿名命名空间与消息回包"]
    B1K --> Error["NetworkManager_Responses_Error.cpp\n错误与命令回包"]

    B1K --> Gate["16 个定义\n函数体差异 0\n字符串 404"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
