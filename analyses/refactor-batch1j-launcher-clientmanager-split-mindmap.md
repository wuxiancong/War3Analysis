# Refactor Grok Batch 1j：War3Launcher `ClientManager.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `ClientManager.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1j-launcher-clientmanager-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B1J["Grok Batch 1j\nWar3Launcher main@4099613\nClientManager.cpp"]

    B1J --> Keep["ClientManager.cpp\n连接、登录、收包分发"]
    B1J --> Rooms["ClientManager_Rooms.cpp\n房间列表、Ping、状态"]
    B1J --> Chat["ClientManager_Chat.cpp\n聊天与频道"]
    B1J --> Auth["ClientManager_Auth.cpp\nSID_AUTH 认证流程"]
    B1J --> Bnftp["ClientManager_Bnftp.cpp\nBNFTP 与 bncache"]
    Keep --> Internal["ClientManager_internal.h\napplyDirectConnectForLocalHost"]
    Bnftp --> Internal

    B1J --> Gate["59 个成员 + 2 个自由函数\n函数体差异 0\n字符串 466"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
