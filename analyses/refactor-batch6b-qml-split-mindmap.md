# Refactor Batch 6b：QML 巨型文件拆页思维导图

- **分析模型**：Gemini（Antigravity Agent）
- **目的**：以结构化导图总览 Refactor Batch 6b 的 9 页拆分映射、接口约定、翻译策略与校验结论。
- **命名**：`refactor-batch6b-qml-split-mindmap.md`
- **时间**：2026-12-13

```mermaid
flowchart LR
    B6B["Refactor Batch 6b\nQML 巨型文件拆页\n(零行为变化)"]

    B6B --> WL["War3Launcher @ afbbff1\nSettingsComponent.qml\n10,046 -> 532 行 (-94.7%)"]
    B6B --> WB["War3Bot @ aa4e69d\nmain.qml\n9,285 -> 2,906 行 (-68.7%)"]
    B6B --> VER["四重校验"]

    WL --> S1["S1 SettingsAdvancedTab\n6801-7394 -> 608 行\nqsTranslate + mainWindowRef"]
    WL --> S2["S2 SettingsChatTab\n7397-8334 -> 949 行\n含发送翻译重构"]
    WL --> S3["S3 SettingsReplayTab\n8336-10033 -> 1,709 行\n保留唯一根 id: replayColumn"]
    WL --> S4["S4 SettingsDisplayTab\n461-3287 -> 2,841 行\nsettingsHost 默认索引方法"]
    WL --> S5["S5 SettingsControlTab\n3290-6798 -> 3,524 行\n保留宿主按键态生命周期"]

    WB --> P1["P1 BotLibraryPage\n831-1529 -> 729 行\n保留 id: botLibraryPage"]
    WB --> P2["P2 PortPage\n1532-1849 -> 350 行\n注入 botLibraryPageRef 与弹窗"]
    WB --> P3["P3 LogPage\n5754-6566 -> 866 行\n迁入 MyMenuItem + LogTabBtn"]
    WB --> P4["P4 StatsPage\n2952-5725 -> 4,594 行\n迁入 3 个统计专属子组件"]

    VER --> V1["verify_batch6b.py\n9/9 零意外差异\n翻译串 100% 保留"]
    VER --> V2["qmllint\n9 新 + 2 主均 exit 0"]
    VER --> V3["MSVC 32-bit Ninja -j2\n9 步含 rcc 全量/增量通过"]
    VER --> V4["干净基线 git apply\nS1->S5 / P1->P4 全 exit 0"]
```
