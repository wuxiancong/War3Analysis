# Refactor Grok Batch 1b：War3Bot `botmanager.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 Grok Batch 1b 的四个实现文件、留在主文件里的职责，以及已经通过的静态门禁。
- **命名**：`refactor-batch1b-bot-manager-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B6G["Grok Batch 1b\nWar3Bot main@d672594\nbotmanager.cpp 5679 行 / 129 个定义"]

    B6G --> Stay["botmanager.cpp 1283 行 / 39 个定义\n构造、初始化、镜像、建房调度\ngetClientByRoomOrHost 留在此文件"]
    B6G --> G1["G1 botmanager_sessions.cpp 921 行\n会话绑定、幽灵治理、Bot 查询"]
    B6G --> G2["G2 botmanager_commands.cpp 1534 行\n客户端命令、巡检、Ping"]
    B6G --> G3["G3 botmanager_events.cpp 1044 行\n认证、建房、断线与局内事件"]
    B6G --> G4["G4 botmanager_accounts.cpp 969 行\n池隔离、队列、账号注册"]

    B6G --> Gate["verify_batch1b.py"]
    Gate --> Gk1["函数集合 129/129"]
    Gate --> Gk2["函数体差异 0 行"]
    Gate --> Gk3["字符串 1465/1465"]
    Gate --> Gk4["预处理守卫一致"]
    Gate --> Gk5["UTF-8 无 BOM"]
```
