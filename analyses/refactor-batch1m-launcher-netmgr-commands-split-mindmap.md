# Refactor Grok Batch 1m：War3Launcher `NetworkManager_Commands.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `NetworkManager_Commands.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1m-launcher-netmgr-commands-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B1M["Grok Batch 1m\nWar3Launcher main@b06a5dc\nNetworkManager_Commands.cpp"]

    B1M --> Keep["NetworkManager_Commands.cpp\n注册、心跳、通用指令"]
    B1M --> Room["NetworkManager_Commands_Room.cpp\n房间 Ping、预进房、换位、CRC、启动 War3"]
    B1M --> Shop["NetworkManager_Commands_Shop.cpp\n商店、头像上传、匹配"]
    B1M --> Game["NetworkManager_Commands_Game.cpp\n进度、选英雄、局内聊天、翻译"]

    B1M --> Gate["30 个定义\n函数体差异 0\n字符串 248"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
