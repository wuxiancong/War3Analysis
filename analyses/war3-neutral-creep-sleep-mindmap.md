# War3 / DotA 6.83d 中立野怪睡眠机制逆向（思维导图）

| 字段 | 内容 |
| :--- | :--- |
| **分析模型** | Gemini（Antigravity IDE） |
| **分析目的** | 可视化 `UnitIsSleeping` 全 11 版 `game.dll` 实现、昼夜睡眠规则与斧王/小鸡分工接入 |
| **命名方式** | `war3-neutral-creep-sleep-mindmap.md` |
| **分析时间** | 2026-11-27 20:32 |
| **配套正文** | [`war3-neutral-creep-sleep.md`](./war3-neutral-creep-sleep.md) |

```mermaid
flowchart LR
    ROOT["War3 / DotA 6.83d 中立野怪睡眠机制"]

    ROOT --> NATIVE["UnitIsSleeping 实现 (全 11 版同构)"]
    NATIVE --> N1["不靠被动学习：6.83d 仅斧王吼/冰龙大 2 处调用"]
    NATIVE --> N2["走 11 版 RVA + 4 字节签名表 (同 GetUnitFacing)"]
    NATIVE --> N3["1.26: UnitIsSleeping = 0x3C8550 (8B 4C 24 04)"]
    NATIVE --> N4["1.27: UnitIsSleeping = 0x1FAF10 (55 8B EC 8B)"]

    ROOT --> MEM["底层内存结构 (CUnit -> CAbilitySleepAlways)"]
    MEM --> M1["CUnit::GetAbility(unit, 'Asla', 1, 0, 1, 1)"]
    MEM --> M2["CUnit 技能链：1.0.17~1.24.1 为 +0x1D8；1.24.4~1.27 为 +0x1DC"]
    MEM --> M3["睡眠标志位：CAbilitySleepAlways + 0x20 bit 7 (0x80) 全 11 版不变"]

    ROOT --> TIME["什么时候会睡 (6.83d 昼夜与规则)"]
    TIME --> T1["GetFloatGameState(2) 读昼夜时间 [0.0, 24.0)"]
    TIME --> T2["默认黑夜 18:00~06:00；6.83d 为 4 分钟昼 / 4 分钟夜 (4:00~8:00 首夜)"]
    TIME --> T3["31/36 种野怪会睡；仅 5 种永不睡 (n026 泥土傀儡整组不睡!)"]
    TIME --> T4["受击/被技能命中/UnitWakeUp 即醒；黑夜脱战回位 3s 后会再睡"]

    ROOT --> AI["斧王打野 AI 接入 (严格仅读可见单位)"]
    AI --> A1["野点内 >=1 只可见野怪 sleeping==true -> 睡着：英雄去打"]
    AI --> A2["野点内可见野怪全部 sleeping==false 且近战 -> 醒着：小鸡去拉"]
    AI --> A3["迷雾内不可见野点标为未知，严禁偷窥迷雾单位"]
```
