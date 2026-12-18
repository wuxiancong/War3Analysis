# Refactor Grok Batch 1c：War3Bot `netmanager.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 Grok Batch 1c 的三个实现文件、留在主文件里的职责，以及已经通过的静态门禁。
- **命名**：`refactor-batch1c-bot-netmanager-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B6H["Grok Batch 1c\nWar3Bot main@7c736e5\nnetmanager.cpp 4427 行 / 94 个定义"]

    B6H --> Stay["netmanager.cpp 1320 行 / 21 个定义\n构造、数据库、启停、底层收发\nTCP 生命周期与 getAppSecret 留在此文件"]
    B6H --> H1["H1 netmanager_handlers.cpp 1564 行\n注册、心跳、房间协议、地图上传"]
    B6H --> H2["H2 netmanager_send.cpp 778 行\n业务出站、转发槽、商城状态下发"]
    B6H --> H3["H3 netmanager_sessions.cpp 841 行\n玩家状态机、清理、枚举文本"]

    B6H --> Gate["verify_batch1c.py"]
    Gate --> Gk1["函数集合 94/94"]
    Gate --> Gk2["函数体差异 0 行"]
    Gate --> Gk3["字符串 1117/1117"]
    Gate --> Gk4["预处理守卫一致"]
    Gate --> Gk5["UTF-8 无 BOM"]
```
