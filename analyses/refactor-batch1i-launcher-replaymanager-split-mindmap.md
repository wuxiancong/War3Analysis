# Refactor Grok Batch 1i：War3Launcher `ReplayManager.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 `ReplayManager.cpp` 拆分后的文件和已经通过的校验。
- **命名**：`refactor-batch1i-launcher-replaymanager-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B1I["Grok Batch 1i\nWar3Launcher main@554b0ab\nReplayManager.cpp"]

    B1I --> Keep["ReplayManager.cpp\n单例、列表模型、选中详情"]
    B1I --> Actions["ReplayManager_Actions.cpp\n刷新、勾选、删除、播放"]
    B1I --> Tree["ReplayManager_Tree.cpp\n搜索、目录树、异步解析"]
    B1I --> Auto["ReplayManager_AutoSave.cpp\n对局与定时自动保存"]
    B1I --> W3g["ReplayManager_W3g.cpp\n匿名命名空间与 W3G 解析"]

    B1I --> Gate["82 个定义\n函数体差异 0\n字符串 272"]
    Gate --> Build["MSVC 编出 War3Launcher\nMinGW 编出 obj"]
    Build --> Patch["git apply 与重跑脚本一致"]
```
