# DotA 6.83d 车道前线与打野脱仇

| 项 | 内容 |
| :--- | :--- |
| **分析模型** | Grok |
| **分析目的** | 给边路商店和打野走路用：只凭本机可见单位判断兵线压在哪座塔，以及被小兵追时怎么脱仇 |
| **命名方式** | `dota-683d-lane-front-and-aggro-guard` |
| **分析时间** | 2026-11-30 21:20 |
| **验证状态** | 离线。塔坐标来自 `Scripts_war3map.j` 的 `CreateUnit` 与随后的 `GetUnitX/Y` 拷贝；折线沿用 `artifacts/lane-spawn/DotaLaneWaypoints.h`（2026-11-21，脚本已核，未本局再采样）；仇恨数字来自 `war3-tower-creep-aggro.md` 与 `war3mapMisc.txt` |
| **约束** | 未启动 war3.exe，未改 War3Launcher |

任务：`tasks/grok-lane-front-tracker-and-aggro-guard.md`。

---

## 可抄进 C++

射程一律 **700**。`lane`：0 上路、1 中路、2 下路。`myTeam`：1 近卫、2 天灾。折线 `s = 0` 在近卫基地侧，`s = 1` 在天灾基地侧；投影用弧长归一化。

```cpp
enum LaneFront {
    LANE_UNKNOWN = 0,
    LANE_UNDER_ALLY_T2,
    LANE_UNDER_ALLY_T1,
    LANE_NEUTRAL_RIVER,
    LANE_UNDER_ENEMY_T1,
    LANE_UNDER_ENEMY_T2,
    LANE_ABNORMAL_PULLED
};

static const float kTowerRange = 700.f;
static const float kTowerBand  = 850.f;  /* 塔心距，含碰撞余量 */
static const float kLaneOffset = 500.f;  /* 偏离折线超过此值 = 被拉偏 */
static const float kFrontDepth = 1200.f; /* 领头兵身后这么远仍算同一波 */

/* 18 座兵线塔。fourcc 是真正开火的那一座（e00R/e011/e00S、u00M/u00D/u00N），
   坐标拷自同点的占位建筑 HV/GV/…。tier 1 最靠近河道。 */
static const struct {
    unsigned id; int team; int lane; int tier; float x, y;
} kLaneTowers[] = {
    { 'e00R', 1, 0, 1, -6112.f,  1568.f }, /* 近卫 上 T1  HV */
    { 'e011', 1, 0, 2, -6112.f, -1248.f }, /* 近卫 上 T2  ZV */
    { 'e00S', 1, 0, 3, -6368.f, -4256.f }, /* 近卫 上 T3  WV */
    { 'e00R', 1, 1, 1, -1504.f, -1824.f }, /* 近卫 中 T1  GV */
    { 'e011', 1, 1, 2, -3488.f, -3296.f }, /* 近卫 中 T2  WZ */
    { 'e00S', 1, 1, 3, -4448.f, -4960.f }, /* 近卫 中 T3  VV */
    { 'e00R', 1, 2, 1,  4960.f, -6752.f }, /* 近卫 下 T1  EV */
    { 'e011', 1, 2, 2,  -544.f, -6688.f }, /* 近卫 下 T2  FV */
    { 'e00S', 1, 2, 3, -3744.f, -6816.f }, /* 近卫 下 T3  NV */
    { 'u00M', 2, 0, 1, -4704.f,  5920.f }, /* 天灾 上 T1  GZ */
    { 'u00D', 2, 0, 2,    32.f,  5920.f }, /* 天灾 上 T2  SZ */
    { 'u00N', 2, 0, 3,  2976.f,  5792.f }, /* 天灾 上 T3  LW */
    { 'u00M', 2, 1, 1,  1056.f,   -96.f }, /* 天灾 中 T1  MX */
    { 'u00D', 2, 1, 2,  2528.f,  1824.f }, /* 天灾 中 T2  NX */
    { 'u00N', 2, 1, 3,  3936.f,  3488.f }, /* 天灾 中 T3  SX */
    { 'u00M', 2, 2, 1,  6240.f, -2080.f }, /* 天灾 下 T1  YZ */
    { 'u00D', 2, 2, 2,  6304.f,   -96.f }, /* 天灾 下 T2  XZ */
    { 'u00N', 2, 2, 3,  6368.f,  2528.f }, /* 天灾 下 T3  FY */
};

/* 每路 8 点。中间点是出兵 rect 中心、进区 handoff、对侧 O2 目标。 */
static const struct { float x, y; } kLanePoly[3][8] = {
    { /* 上 */
        { -6368.f, -4256.f }, { -6160.f, -4064.f }, { -6304.f, -3696.f },
        { -6112.f, -1248.f }, { -6112.f,  1568.f }, { -6005.f,  5459.f },
        { -4704.f,  5920.f }, {  2976.f,  5792.f },
    },
    { /* 中 */
        { -4448.f, -4960.f }, { -4752.f, -5344.f }, { -4256.f, -4656.f },
        { -3488.f, -3296.f }, { -1504.f, -1824.f }, {  -562.f,  -652.f },
        {  1056.f,   -96.f }, {  3936.f,  3488.f },
    },
    { /* 下 */
        { -3744.f, -6816.f }, { -3536.f, -6784.f }, { -3200.f, -6768.f },
        {  -544.f, -6688.f }, {  4960.f, -6752.f }, {  5902.f, -6199.f },
        {  6240.f, -2080.f }, {  6368.f,  2528.f },
    },
};

/* 脱仇。数字来源见下文。 */
static const float kMeleeAcquire  = 500.f; /* esen / ugho */
static const float kRangedAcquire = 800.f; /* edry、攻城；unec 是 600，绕路按更大的 800 */
static const float kBypassRadius  = 900.f; /* 绕路时与任何可见敌兵保持的距离 */
static const float kAggroHoldSec  = 2.0f;  /* 脚本 CH2 强制回兵线的时间 */
static const float kCreepDrawR    = 500.f; /* CH2 以攻击者为圆心拉电脑兵 */
```

基地塔不进这 18 座，走路判定用不到：近卫 `e019` 在 (-5600, -5728)、( -5280, -6112)；天灾 `u00T` 在 (4832, 4832)、(5152, 4512)。

---

## 1. 塔从哪来

`war3map_9.j` 先在车道上放占位建筑（近卫占位是 `e00S`，天灾占位是 `u00M`/`u00D`/`u00N`），再用 `GetUnitX/Y` 在同一坐标创建真正开火的塔：

| 阵营 | T1 | T2 | T3 |
| :--- | :--- | :--- | :--- |
| 近卫 `BO[0]` | `e00R` ← HV / GV / EV | `e011` ← ZV / WZ / FV | `e00S` ← WV / VV / NV |
| 天灾 `CO[0]` | `u00M` ← GZ / MX / YZ | `u00D` ← SZ / NX / XZ | `u00N` ← LW / SX / FY |

`DotaLaneWaypoints.h` 把占位建筑的 FourCC 写成了塔的 FourCC（例如近卫 T1 标成 `e00S`）。开火单位以上表为准，坐标与头文件一致。物编：三档射程和索敌都是 **700**，弹速 750（`war3-tower-creep-aggro.md` 第二节）。`kTowerBand = 850` 比 700 多出碰撞和「已经在塔圈边缘」的余量，用来给兵线贴标签，不是塔的开火距离。

---

## 2. `aiQueryLaneFront`

只读本机 `g_aiUnits` 里**当前可见**的单位。塔坐标是地图常量，不算开图。小兵坐标看不见就不参与。

兵种：近卫 `esen` / `edry` / `ebal`，天灾 `ugho` / `unec` / `umtw`。超级兵（`e00V`/`e00W`/`e026`、`u001`/`u002`/`u00R`）同样计入，攻城车也计入，因为车跟着波走。

对指定 `lane`：

1. 把每只可见兵线小兵投到 `kLanePoly[lane]` 上，得到弧长进度 `s ∈ [0,1]` 和横向距离 `d`。
2. 本队兵里 `d > 500` 的比例过半，或最靠前的那只 `d > 500`：返回 `LANE_ABNORMAL_PULLED`。拉野、卡兵拉出走廊都走这里。
3. 丢掉刚出兵营的一波：在 `d ≤ 500` 的本队兵里取最大进度 `sMax`，只留 `s > sMax - 1200/弧长` 的那些。两波间隔约 30 秒 × 325 移速 ≈ 9000 码，1200 码只包住交战中的领头簇。
4. 领头簇的平均点 `P`。近卫看 `s` 从 0 往 1，天灾把「己方」理解成 `s` 靠近 1 的那一端（比较距离时 ally/enemy 对调，点列不翻）。
5. `P` 到己方 T2 ≤ 850 → `LANE_UNDER_ALLY_T2`；到己方 T1 ≤ 850 → `LANE_UNDER_ALLY_T1`；到敌方 T1 ≤ 850 → `LANE_UNDER_ENEMY_T1`；到敌方 T2 ≤ 850 → `LANE_UNDER_ENEMY_T2`。都不进，且 `P` 落在两座 T1 之间的折线段上 → `LANE_NEUTRAL_RIVER`。
6. 本队这一路一个可见兵都没有：用敌方可见兵重复 2–5，标签仍按 `myTeam` 的己方/敌方来写。两边都没有 → `LANE_UNKNOWN`，调用方保持上一次结论，不要猜成河道。

边路商店：近卫英雄只有下路（lane 2）是 `LANE_UNDER_ENEMY_T1` 或 `LANE_UNDER_ENEMY_T2` 时才往 (7360, -4320) 走。压在己方塔或河道时商店在敌方视野一侧，不去。

塔若可见且已死，这一档跳过，落到下一档（T1 没了就看 T2）。看不见的塔不当成已拆。

---

## 3. 小兵为什么会追

| 单位 | 攻击距离 | 索敌 | 含义 |
| :--- | ---: | ---: | :--- |
| 近战 `esen` / `ugho` | 100 | **500** | 500 内会追上来贴脸 |
| 近卫远程 `edry` | 500 | **800** | 绕路按 800 |
| 天灾远程 `unec` | 500 | **600** | 比 edry 短，绕路仍按 800 |
| 攻城 `ebal` / `umtw` | 690 | **800** | 追得远，但脚本拉英雄仇恨时排除攻城 |

`war3mapMisc.txt`：`GuardDistance = MaxGuardDistance = 600`（野怪拴绳）。`CallForHelp` / `CreepCallForHelp` 这张表没写，库存默认 **600**。兵线电脑兵转火英雄不靠这个，靠脚本 `CH2`：以攻击者为圆心 **500**、持续 **2.0 秒**，到点 `IssuePointOrder` 回 `O2[lane]`。提前解除的条件是当前命令已空且人已经不在该单位的 `GetUnitAcquireRange` 里。

A 一下己方小兵再停，是引擎换目标，用来打断塔和兵的集火。和 `CH2` 的 500/2 秒不是同一条路径，两步可以连着做。

---

## 4. 打野三步

**绕开。** 路径点与任何可见敌方兵线小兵保持 **900**。900 盖过远程索敌 800，再留一点英雄碰撞。近战 500 已经被包进去。不要从兵堆中间切过去抄近路。

**已经被追，而且再往前就会离开车道或踏进野区。**

- 600 码内有己方小兵：对它下一次攻击（A 点击），立刻再下移动，方向取折线的法线、朝野区、远离正在追的那几只。这一下把塔和兵的当前目标从英雄上摘掉。
- 旁边没有己方小兵，或者自己已经偏离折线超过 500：钻树，停在树后直到追兵距离开始变大。脚本最迟 **2.0 秒**把电脑兵的命令打回兵线路点；树只是让这 2 秒里打不中。
- 脱仇成立的判据：追兵不再把英雄当命令目标，或它们相对英雄的距离连续上升，或已经过了 2 秒且没有敌兵留在自己的索敌圈里（近战 500、远程 800）。三个里有一个就恢复打野路径。

**兵线已经是 `LANE_ABNORMAL_PULLED`。** 不要朝被拉出来的那簇走，也不要补刀。补刀会吃经验，也会把人暴露在他们的 850 白天视野里。路径改到野区深处，全程离这簇 **900** 以上，从树后面绕回下一座野怪营地。等 `aiQueryLaneFront` 不再返回 `LANE_ABNORMAL_PULLED` 再考虑靠近车道。

---

## 来源

- 塔与出兵折线：`artifacts/lane-spawn/DotaLaneWaypoints.h`，`analyses/dota-lane-spawn-waypoints.md`
- 索敌、`CH2`、A 己方小兵：`analyses/war3-tower-creep-aggro.md`
- `GuardDistance`：`artifacts/ward-deward/map/war3mapMisc.txt` 第 41–42 行
- 边路商店站位：(7360, -4320)，见 `analyses/dota-683d-sideshop-and-courier-tangent.md`
