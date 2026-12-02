# DotA 6.83d 小鸡独立拉野（`-cpull`）安全性与数值核对导图

- 分析模型：Gemini（Antigravity IDE）
- 分析时间：2026-11-28 22:20
- 正文文档：[`dota-683d-courier-pull-safety.md`](./dota-683d-courier-pull-safety.md)

```mermaid
flowchart TD
    Root["DotA 6.83d 小鸡独立拉野 (-cpull) 安全性核对"]

    Root --> C["1. 地面小鸡真实参数 (n00I 等 15 ID)"]
    C --> C1["HP=75 / def=0 / medium 中甲 (Normal 伤害 1.50x)"]
    C --> C2["spd=350 (比代码假设 280 快 25%) / turnRate=0.5 (~0.19s 掉头)"]
    C --> C3["视野仅 350/350 -> 站 A 点 (498~559) 盲区, 需边走边在 310~350 复检"]

    Root --> M["2. 36 种野怪核心红线 (全员 acquire=300)"]
    M --> M1["超速近战 (1 个): nkol 狗头人工头 330*1.12=369.6 > 350 (必跳)"]
    M --> M2["同速近战 (3 个): nwlg/n00S 狼(350, 头狼暴击117瞬秒)、ncen 小马(350)"]
    M --> M3["13 个真远程: 高危 12 个(300~600 射程) + 低危 1 个 nsat(300, 仅 5~8 伤)"]
    M --> M4["回返常量: GuardDistance=600 / MaxGuardDistance=600 / GuardReturnTime=3.0s"]

    Root --> A["3. aiCPullIsRanged 名单审计 (22 ID 仅 3 对)"]
    A --> A1["保留 3 个: ndtr / ndtw / nfsh"]
    A --> A2["删除 12 个 6.83d 不存在 ID"]
    A --> A3["移出误杀近战: nogm / nomg / nstl / ngst (+265码下可放开 ncen/ncnk)"]
    A --> A4["补全 10 个漏检远程: ngh1/ngns/nftb/n0HW/n0HX + nsat + nbdk/nbwm/n0LD/n0LC"]

    Root --> P["4. 出手点与近卫 5 野点策略"]
    P --> P1["出手点 230 -> 265 码 (0.6s补200), 仇恨位移阈值 80 -> 40 码, 倒推速度 280 -> 340"]
    P --> P2["F5(首选 :53.5) & E5(首选 :53.0): 80%~100% 可拉, 泥土傀儡黑夜不睡照样拉"]
    P --> P3["I5(优先 r1 :54.0 / r2 :52.5) & W5(r1/r3 :53.8): 遇 RKO 黑暗巨魔必跳"]
    P --> P4["B5(小野): 5/6 高危远程 + 1/6 超速 nkol -> 0% 安全, 禁止小鸡拉"]
```
