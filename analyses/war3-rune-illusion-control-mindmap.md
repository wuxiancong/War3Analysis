# War3 / DotA 6.83d 幻象符双幻象识别与控制逆向（思维导图）

| 字段 | 内容 |
| :--- | :--- |
| **分析模型** | Gemini（Antigravity IDE） |
| **分析目的** | 可视化实测零日志根因、6.83d 幻象符机制、全 11 版 `IsUnitIllusion` 偏移及安全联机下令接法 |
| **命名方式** | `war3-rune-illusion-control-mindmap.md` |
| **分析时间** | 2026-11-28 00:01 |
| **配套正文** | [`war3-rune-illusion-control.md`](./war3-rune-illusion-control.md) |

```mermaid
flowchart LR
    ROOT["DotA 6.83d 幻象符双幻象控制逆向"]

    ROOT --> BUG["实测失灵根因 (22:47 / 23:10 零日志)"]
    BUG --> B1["G1O 通过马甲 e00E 调 2 次 AIil (order 852274) 生成幻象，不走 CreateUnit"]
    BUG --> B2["g_aiUnits 只在 CreateUnit 钩子里录入 -> 2 个幻象永远不在 g_aiUnits"]
    BUG --> B3["aiAxeTickIllusions 遍历 g_aiUnits 恒为 illuCount == 0"]

    ROOT --> RUNE["幻象符属性 (I007 -> A2XN / A0GR)"]
    RUNE --> R1["生成 2 个同 typeId (Opgh) 同玩家幻象"]
    RUNE --> R2["持续 75s / 攻击 35% / 承伤 近战 200% 远程 300%"]

    ROOT --> FIND["全 11 版识别方案 (IsUnitIllusion)"]
    FIND --> F1["CUnit + 0x5C bit 30 (0x40000000) 全 11 版完全同构"]
    FIND --> F2["1.26 RVA=0x3C7B50 / 1.27 RVA=0x1E88C0"]
    FIND --> F3["零新钩子：扫 g_aiHandleRing 最近 1024 条 + 0x30==heroType + 0x5C bit30"]

    ROOT --> CMD["安全下令方案"]
    CMD --> C1["走 EnqueuePlayerAction (aiAxeOrderUnit 切选 + 0x12/0x13)，联机零不同步"]
    CMD --> C2["严禁联机直接调 JASS IssuePointOrderById (会导致本地 VM Desync)"]
    CMD --> C3["分派他区双野 (如 I5 + F5)，:50~:53 打醒拉仇恨，:55.5 前必出盒"]
```
