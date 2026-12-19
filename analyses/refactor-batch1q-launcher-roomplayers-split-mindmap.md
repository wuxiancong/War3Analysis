# Refactor Grok Batch 1q：War3Launcher `RoomManager_Players.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `RoomManager_Players.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1q-launcher-roomplayers-split-mindmap.md`
- **分析时间**：2026-12-19

```mermaid
flowchart LR
    B1Q["Grok Batch 1q\nWar3Launcher main@1c151fa\nRoomManager_Players.cpp"]

    B1Q --> Keep["RoomManager_Players.cpp\n玩家查询、主机判定、弹窗、准备状态日志"]
    B1Q --> Rank["RoomManager_Players_Rank.cpp\n段位表与天梯档案"]
    B1Q --> Stats["RoomManager_Players_Stats.cpp\n查看战绩与回包处理"]

    B1Q --> Gate["31 个定义\n函数体差异 0\n字符串 218"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
