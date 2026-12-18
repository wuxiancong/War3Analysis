# Refactor Grok Batch 1l：War3Launcher `GameManager.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `GameManager.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1l-launcher-gamemanager-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B1L["Grok Batch 1l\nWar3Launcher main@d904e68\nGameManager.cpp"]

    B1L --> Keep["GameManager.cpp\n单例、生命周期、刷新计时器\nZH_HERO_NAMES"]
    B1L --> Notify["GameManager_Notify.cpp\nDLL 通知与信号"]
    B1L --> Pick["GameManager_Pick.cpp\n选英雄状态与轮次"]
    B1L --> Stats["GameManager_Stats.cpp\n战绩、金钱、物品、APM"]
    B1L --> Heroes["GameManager_Heroes.cpp\n阵营、名字、图标、对位"]

    B1L --> Gate["121 个定义加 ZH_HERO_NAMES\n函数体差异 0\n字符串 352"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
