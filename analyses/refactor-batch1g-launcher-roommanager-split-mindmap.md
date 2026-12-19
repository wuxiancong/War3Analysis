# Refactor Grok Batch 1g：War3Launcher `RoomManager.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `RoomManager.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1g-launcher-roommanager-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B1G["Grok Batch 1g\nWar3Launcher main@503ce7a\nRoomManager.cpp"]

    B1G --> Keep["RoomManager.cpp\n生命周期与清理"]
    B1G --> Req["RoomManager_Requests.cpp\n进房与建房请求"]
    B1G --> Recv["RoomManager_Receive.cpp\n收包与房间 ID"]
    B1G --> Players["RoomManager_Players.cpp\n玩家、战绩、天梯"]
    B1G --> State["RoomManager_State.cpp\n建房与启动状态机"]
    B1G --> Props["RoomManager_Properties.cpp\n属性 setter"]

    B1G --> Gate["155 个定义\n函数体差异 0\n字符串 869"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
