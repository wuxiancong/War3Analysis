# 斧王「视野看符」（I5 / 回 E5 路线）思维导图

- **分析模型**：Gemini
- **分析目的**：梳理 I5 与 E5 区域的昼夜视野看符点、I5 拉野防封野衔接、小鸡/幻象代看评估及 `war3map.j` 刷符核验
- **命名方式**：`gemini-axe-vision-rune-from-i5-mindmap`
- **分析时间**：2026-12-03

```mermaid
flowchart TD
    Root["斧王「视野看符」<br/>下路符点 (3008, -2832) 悬崖8"]

    Root --> Area0["area 0 (E5+B5)"]
    Root --> Area2["area 2 (I5 / I5→E5)"]
    Root --> Units["小鸡 / 幻象代看"]
    Root --> Script["war3map.j 刷符与昼夜核验"]

    Area0 --> A0Day["白天 1800: 原地矩形<br/>x[2930..3220] y[-4300..-3500]<br/>0 步 省 13.5~17.6s"]
    Area0 --> A0Ngt["夜晚 800: 北沿 (3064, -3592)<br/>悬崖10 距符762<br/>来回 0.7s 省 12.9~16.8s"]

    Area2 --> A2Day["白天 1800"]
    A2Day --> A2DayPull["拉 I5 出口 (2256, -3664)<br/>悬崖10 盒外 距符1121<br/>拉完原地即看 0 额外步"]
    A2Day --> A2DayRet["I5→E5 顺路 (2032, -4208)<br/>0 绕路直接看见"]

    Area2 --> A2Ngt["夜晚 800 (3:55~8:05)"]
    A2Ngt --> A2NgtSafe["通用安全点 (2256, -2896)<br/>悬崖9 盒外 距符755<br/>整分前不封野 省 5.0~6.5s"]
    A2Ngt --> A2NgtE5["整分后回 E5 (2704, -3536)<br/>悬崖10 E5盒内 仅 :00.5 后进<br/>省 5.8~7.5s 且顺路进 E5"]

    Units --> Cour["地面小鸡 SLK: sight/nsight=350<br/>全 310 格在河道悬崖8<br/>泉水往返 >60s + 易阵亡 → 不推荐"]
    Units --> Illu["幻象: 继承 1800/800 视野<br/>零风险站高坡/坡沿代看 → 推荐"]

    Script --> Timing["J20/CBO: X:00.0 整无延迟刷新<br/>代码 :00.4 判无符防迷雾抖动"]
    Script --> Remove["刷新前 RemoveItem 必删旧符"]
    Script --> IDs["6 符 ID (I006/7/8/J/K/I0RC)<br/>与 aiRuneFromItem 100% 一致"]
    Script --> Decision["决策: 双倍/金币/幻象/残血恢复 → 下河道<br/>急速/隐身/满血恢复/无符 → 留高坡"]
```
