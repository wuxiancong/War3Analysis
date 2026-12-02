# Warcraft III / DotA 6.83d 仇恨范围与自动索敌机制思维导图

> 配套正文：[`war3-aggro-range-table.md`](./war3-aggro-range-table.md) ｜ 机器可读表：[`artifacts/aggro-range/aggro_table.json`](../artifacts/aggro-range/aggro_table.json)

```mermaid
flowchart LR
    ROOT["War3 / DotA 6.83d 仇恨范围表与 game.dll 逆向"]

    ROOT --> ENG["1. game.dll 引擎索敌机制 (全 11 版本)"]
    ENG --> E1["扫描定时器 0xD01C1 (+0x294)"]
    E1 --> E1a["初始随机相位 Uniform(0, 0.50s)"]
    E1 --> E1b["空闲 0.50s / 接战 1.00s (半径缩至 max(0.5*acq, rng))"]
    E1 --> E1c["ReactionDelay 0xD01AF: Uniform(0, 0.25s)"]
    ENG --> E2["三套距离公式 (NIpse 网格=world/32)"]
    E2 --> E2a["自动索敌: d <= acquire + coll_target (野怪对鸡=316, 对英雄=324)"]
    E2 --> E2b["武器起手: d <= max(effRng,32) + coll_A + coll_B (近战=140/168, 远程=340)"]
    E2 --> E2c["前摇宽限: +RngBuff1(250) (近战起手后需逃出 390 才取消)"]
    ENG --> E3["InitWeapon 射程截断 (1.27: 0x47F60C)"]
    E3 --> E3a["SLK rangeN > acquire 时强制覆写为 acquire"]
    E3 --> E3b["11 种 400~600 射程远程野怪全部被截断为 300"]
    ENG --> E4["CanAcquireTarget 过滤 (1.27: 0x4782C0)"]
    E4 --> E4a["Player 12 真视野 IsUnitVisible (树木/高地阻挡)"]
    E4 --> E4b["空闲野怪无视无武装飞行单位 (0x47841C -> 飞行信使免疫)"]
    E4 --> E4c["夜间睡眠 Asla (+0x220 禁攻计数) 靠近叫不醒"]
    ENG --> E5["拴绳 / 呼救 / 优先级"]
    E5 --> E5a["Guard=600 / MaxGuard=600 / Return=3.0s / CallForHelp=600"]
    E5 --> E5b["AttackNotifyRange=1000 仅小地图提示, 非仇恨"]
    E5 --> E5c["ComputeTargetPriority: 武装攻友 > 武装单位 > 无武装小鸡"]

    ROOT --> TBL["2. DotA 6.83d 完整仇恨范围表"]
    TBL --> T1["36 种中立野怪 + 肉山 (n00L)"]
    T1 --> T1a["全部 36 种 acquire=300 (对鸡 316 / 对英雄 324)"]
    T1 --> T1b["不睡野: n026 / ngh1 / nbwm / ngst / nggr / n00L"]
    T1 --> T1c["高速近战: nkol(369.6) / nwlg / n00S / ncen / npfl (350)"]
    TBL --> T2["防御塔 (T1~T4) 与泉水"]
    T2 --> T2a["T1~T4 (槽2): acq=rng=700, coll=144 (索敌 716/724, 反击极限 868)"]
    T2 --> T2b["泉水 nfoh/ndfl: acq=rng=1050, cool=0.15 (索敌 1066/1074)"]
    T2 --> T2c["塔与泉水均会攻击地面与飞行信使 (owner < 12)"]
    TBL --> T3["兵线小兵 (普通 + 超级/升级 12 种)"]
    T3 --> T3a["近战 acq=500 / 攻城 acq=800 / 近卫远程 800 vs 天灾远程 600"]
    T3 --> T3b["英雄 A 人走脚本 CH2: 500 半径 / 2.0s (攻城车除外)"]

    ROOT --> CASE["3. 4 例实机异常归因"]
    CASE --> C1["F5 石头人 229 / E5 狼 230 路过 0 反应"]
    C1 --> C1a["树木阻断 Player 12 视野 + 开口暴露仅 0.14~0.19s < 0.50s 周期"]
    CASE --> C2["I5 萨特日志 322 仍追击"]
    C2 --> C2a["真实索敌 300+16=316 + AiTick 100ms 采样与 ReactionDelay 偏移"]
    CASE --> C3["F5 石头人 198 掉头在 213/301 连打致死"]
    C3 --> C3a["迎面进圈 180 度转身 0.30s -> 落入 140 起手 -> 390 宽限必中两拳"]
    CASE --> C4["I5 熊怪 189 迎面掉头致死"]
    C4 --> C4a["670 u/s 相对接近 + 180 度转身 + 仅 30 u/s 速差落入 140/390"]

    ROOT --> AI["4. AI 100% 拉野 + 0 挨打落地参数"]
    AI --> A1["100% 拉到仇恨"]
    A1 --> A1a["开口无树侧 d_creep in 265..290 + Hold 1.0~1.2s (覆盖 0.91s 最坏延迟)"]
    AI --> A2["100% 0 挨打"]
    A2 --> A2a["严禁 d_creep <= 140 (128 射程怪 <= 168); 切线或预转身消除 0.19s 转身税"]
    A2 --> A2b["无鞋跳过远程与 >=350 怪; 草鞋解锁 350/369.6 近战; 远程一律跳过 (340 > 316)"]
```
