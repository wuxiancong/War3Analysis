# Refactor Grok Batch 1h：War3Launcher `SettingsManager.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `SettingsManager.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1h-launcher-settingsmanager-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B1H["Grok Batch 1h\nWar3Launcher main@303f902\nSettingsManager.cpp"]

    B1H --> Keep["SettingsManager.cpp\n生命周期、读写、显示模式"]
    B1H --> Setters["SettingsManager_Setters.cpp\n属性 setter"]
    B1H --> Sync["SettingsManager_GameSync.cpp\n设置值表与游戏同步"]
    B1H --> Keys["SettingsManager_KeySchemes.cpp\n改键方案"]
    B1H --> Paths["SettingsManager_Paths.cpp\n语言、路径、录像、存储"]
    B1H --> Shm["SettingsManager_SharedMemory.cpp\n共享内存同步"]
    B1H --> Shout["SettingsManager_Shout.cpp\n喊话方案"]
    B1H --> Store["SettingsManager_Storage.cpp\n启动期静态读写"]

    B1H --> Gate["203 个定义\n函数体差异 0\n字符串 1781"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
