# Refactor Grok Batch 1e：War3Bot `loadMatch` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `loadMatch` 拆分后的文件、各段职责，以及已经通过的校验。
- **命名**：`refactor-batch1e-loadmatch-split-mindmap.md`
- **分析时间**：2026-12-17

```mermaid
flowchart LR
    B6K["Grok Batch 1e\nWar3Bot main@3a3f813\nloadMatch"]

    B6K --> Stay["matchstatsprovider.cpp\nP0 读档后调用各段并返回"]
    B6K --> State["LoadMatchState\n跨阶段局部量"]
    B6K --> Load["matchstatsprovider_load.cpp"]
    Load --> P1["P1 反作弊辅助与玩家名"]
    Load --> P2["P2 物品栏与运动学初值"]
    Load --> P3["P3 主循环与动作分支"]
    Load --> P47["P4 到 P7 序列、经济、报告、距离"]

    B6K --> Gate["K0 100 个样本"]
    Gate --> G1["每一步 0 差异"]
    Gate --> G2["字符串字面量 953/953"]
    Gate --> G3["War3Bot Release 0 error"]
    Gate --> G4["git apply 后逐字节相同"]
```
