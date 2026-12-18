# Refactor Grok Batch 1d：War3Bot `StatsPage.qml` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 Grok Batch 1d 的三个 QML 文件、留在主文件里的职责，以及已经通过的静态门禁。
- **命名**：`refactor-batch1d-bot-stats-qml-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B6I["Grok Batch 1d\nWar3Bot main@7d1e3fc\nStatsPage.qml 4556 行"]

    B6I --> Stay["StatsPage.qml 2787 行\n过滤、时间轴、指标和 JS 计算\nimport stats 后按原类型名实例化"]
    B6I --> I1["I1 HeroSkillEquipPanel.qml 529 行\n技能格与装备栏\nid hsep"]
    B6I --> I2["I2 PacketStreamPanel.qml 653 行\n动作包流与 pktPopup\nid psp"]
    B6I --> I3["I3 TrajMap.qml 626 行\n轨迹小地图与 mapPopup\nid tm"]

    B6I --> Gate["verify_batch1d.py"]
    Gate --> Gk1["正文差异 0 行"]
    Gate --> Gk2["正向作用域无裸引用"]
    Gate --> Gk3["反向成员仍在根上"]
    Gate --> Gk4["qmllint 退出码 0"]
```
