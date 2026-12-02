# DotA 6.83d 斧王 B5 优先 + 策略冲突清理 + 近卫 5 野点小鸡安全路线审计

- **分析模型**：Auto（Composer）
- **分析目的**：按 `tasks/grok-axe-b5-first-and-strategy-audit.md` 只读审计 `war3hook_ai_axe_jungle.inl`：B5 小野优先于 E5、冲突遗留分支、近卫 5 营小鸡 P→E→X 是否贴中路/河道
- **命名方式**：`dota-683d-axe-b5-first-and-strategy-audit`
- **分析时间**：2026-11-30
- **红线**：只读 `hooker/`；**未改源码**、未启停 war3 / Launcher / Bot
- **代码主文件**：`War3Launcher/hooker/war3hook_ai_axe_jungle.inl`
- **路线表**：`War3Launcher/hooker/war3hook_ai_courier_fly_routes.inl`
- **中路贴近评分脚本**：`War3Analysis/artifacts/axe_b5_route_mid_score.py`

---

## 结论（置顶）

| # | 问题 | 现状 | 最小改动收益 |
|---|---|---|---|
| 1 | **B5 不优先** | 区定义 `campX[0]=E5`、`campX[1]=B5`；看不见走去、开打选怪均未强制 B5 | 1~4 级少啃中野，少回血空窗 |
| 2 | **双野仍先拉 E5** | `dualFirst` 按「离站位远」→ 固定先 E5 | **保留**（同拉力学正确）；清野阶段另加 B5 优先即可 |
| 3 | **有鞋仍站位等刷新** | `!nearest` → 回站位等（L3365）；`sec≥46.5` 空区锁死（L518） | 有鞋时空档强制换区/游走 |
| 4 | **2:00 前远程买药已挡** | `waitForBoots = salveClock < 135`（L1276） | 已符合；补「残血去 2:00 符」优先于 resting 干等 |
| 5 | **幻象 7:00+ 协战已有** | `minute >= 7` → step 99 A 地（L2082） | 已符合 |
| 6 | **F5 路线双表不一致** | `kCC` 东侧安全；`kAiCPullFlyLines` box9 仍西撤 `X(-1104,-3408)` **贴中路** | 统一改东侧；W5 待命 P 偏北需南移 |

区 0 坐标（权威）：

```154:154:War3Launcher/hooker/war3hook_ai_axe_jungle.inl
    { L"右下双野（E5 + B5）", 2950.0f, -4864.0f, { 3072.0f, 2960.0f }, { -3712.0f, -5008.0f }, 3952.0f, -4624.0f, 1 },
```

→ `campX[0]/campY[0] = E5(3072,-3712)`，`campX[1]/campY[1] = B5(2960,-5008)`。

---

## 1. B5 优先：所有默认先碰 `campX[0]` 的位点 + 最小补丁

### 1.1 位点清单

| 行号（约） | 行为 | 是否冲突 | 处置 |
|---|---|---|---|
| L150–154 | 数组下标 0=E5、1=B5 | 结构事实 | 不改数组；逻辑层偏置 |
| L3045–3053 | `nearest`/`best` 按距离/最低血，无营偏好 | **冲突** | 补丁 A |
| L3367–3379 | 看不见时 `for k=0..1` 先走 E5 | **冲突** | 补丁 B |
| L3182–3199 | 1~2 级单拉：默认「近的」；站位旁 B5 更近 → 多数已是 B5 | 半符合 | 补丁 C 显式锁 B5 |
| L3207 | `pullStep = (singleK==1)?2:1` | 机制正确 | 保持 |
| L3417–3419 | 双野 `dualFirst` = 远的（E5） | 同拉需要 | **不改**；仅清野阶段 B5 优先 |
| L2084 | 幻象冲刺无野时 fallback `campX[0]` | 轻微 | 补丁 D（area0 用 B5） |

开打选怪现状（无营偏好）：

```3043:3053:War3Launcher/hooker/war3hook_ai_axe_jungle.inl
    const AiUnitState *best = nullptr, *nearest = nullptr;
    const AiUnitState *nearestIn[2] = { nullptr, nullptr };
    for (const AiUnitState *u : c.neutrals) {
        ...
        if (!nearest || u->dist < nearest->dist) nearest = u;
        if (!nearestIn[k] || u->dist < nearestIn[k]->dist) nearestIn[k] = u;
        if (u->dist <= 700.0f && (!best || u->life < best->life)) best = u;
    }
```

### 1.2 补丁 A — 开打选怪：B5 活着优先（E5 总血 ≤550 或双野中例外）

插入位置：L3054 之后、回血点逻辑之前；并改 L3522 使用 `prefer`。

```cpp
    // B5 优先（area0）：小野 campX[1] 活着时先清 B5；仅当 E5 总剩余血 ≤550 可秒清，
    // 或正在 dualStep/即将双野同拉时才允许先碰 E5。
    auto campHpSum = [&](int k) -> float {
        float s = 0.0f;
        for (const AiUnitState *u : c.neutrals) {
            auto it = g_aiNeutralCamp.find(u->handle);
            if (it == g_aiNeutralCamp.end() || ci[k] < 0 || it->second != ci[k]) continue;
            s += u->life;
        }
        return s;
    };
    const bool b5Alive = (a.area == 0 && aiAxeCampAlive(ci[1]) > 0);
    const bool e5Quick = (a.area == 0 && campHpSum(0) > 0.0f && campHpSum(0) <= 550.0f
                          && campHpSum(0) < campHpSum(1));
    const bool allowE5First = (a.dualStep >= 1) || e5Quick
        || (a.area == 0 && (c.level >= 3 || hasTranq) && c.lifeRatio >= (hasTranq ? 0.42f : 0.50f)
            && aiAxeCampAlive(ci[0]) > 0 && aiAxeCampAlive(ci[1]) > 0 && a.areaTreesCut[0]
            && sec < 43.0f);   // 与 dual 触发窗对齐：即将双拉时不强制拆 B5
    const AiUnitState *prefer = nullptr;
    if (b5Alive && !allowE5First) {
        prefer = nearestIn[1];
        if (!prefer) {
            for (const AiUnitState *u : c.neutrals) {
                auto it = g_aiNeutralCamp.find(u->handle);
                if (it != g_aiNeutralCamp.end() && ci[1] >= 0 && it->second == ci[1]) {
                    if (!prefer || u->life < prefer->life) prefer = u;
                }
            }
        }
    }
```

L3522 附近改为：

```cpp
    const AiUnitState *t = prefer ? prefer : (best ? best : nearest);
```

`holdFight` 分支（L3508–3511）同样：`ht = prefer ? prefer : (best ? best : nearest)`。

### 1.3 补丁 B — 看不见活营：area0 先走 B5

替换 L3367–3379 循环顺序：

```cpp
        if (sec < 46.0f) {
            int order[2] = { 0, 1 };
            if (a.area == 0) { order[0] = 1; order[1] = 0; }   // B5 → E5
            for (int oi = 0; oi < 2; ++oi) {
                const int k = order[oi];
                const int campLeft = aiAxeCampAlive(ci[k]);
                if (campLeft <= 0) continue;
                // ... 原 walk-to-camp 逻辑不变 ...
            }
        }
```

### 1.4 补丁 C — 1~2 级单拉显式偏 B5

在 L3182–3199「只拉一个」块内，默认近距之后、`touched` 修正之前插入：

```cpp
            // B5 优先：两边都满血未碰时，固定拉 B5（小野），不先拉 E5 中野
            if (touched[0] == touched[1] && aiAxeCampAlive(ci[1]) > 0)
                singleK = 1;
```

（`touched` 不等时仍拉「打了一半的那个」，避免封野。）

### 1.5 补丁 D — 幻象冲刺 fallback

```cpp
        const float tx = !c.neutrals.empty() ? c.neutrals[0]->x
            : (a.area == 0 ? ar.campX[1] : ar.campX[0]);
        const float ty = !c.neutrals.empty() ? c.neutrals[0]->y
            : (a.area == 0 ? ar.campY[1] : ar.campY[0]);
```

### 1.6 明确不改

- **`dualFirst` 先远后近（E5→B5）**：同拉回站位吃螺旋的正确顺序；与「清野 B5 优先」正交。
- **数组下标对调 E5/B5**：会牵动 `pullStep`/`nearestIn`/`lastAlive` 全链路，风险大于收益。

---

## 2. 与新策略冲突的遗留分支 + 最小补丁

### 2.1 有静谧之鞋却原地发呆等刷新

| 位点 | 冲突 | 补丁 |
|---|---|---|
| L516–518 `sec≥46.5` 空区锁当前区 | 有鞋仍干等整分 | 补丁 E：有鞋且区空 → 不锁，继续 `pickArea` |
| L534 `sec≥42` 直接 return 当前区 | 三角区已空仍卡到 :46.5 | 补丁 E 一并：`hasTranq && alive==0` 时跳过 |
| L3365–3386 `!nearest` 回站位等刷新 | 有鞋+他区有野仍站着 | 补丁 F：有鞋且 `aiAxePickArea`≠当前 → phase=1 换区；仅无鞋或 :46+ 才站等 |

**补丁 E**（`aiAxePickArea`）：

```cpp
    // 原：if (sec >= 46.5f && aiAxeAreaAllowed(...)) return g_aiAxe.area;
    if (sec >= 46.5f && aiAxeAreaAllowed(g_aiAxe.area, c, hasTranq)
        && !(hasTranq && aiAxeAreaAlive(g_aiAxe.area) <= 0))
        return g_aiAxe.area;

    // 原：if (sec >= 42.0f && aiAxeAreaAllowed(...)) return g_aiAxe.area;
    if (sec >= 42.0f && aiAxeAreaAllowed(g_aiAxe.area, c, hasTranq)
        && !(hasTranq && aiAxeAreaAlive(g_aiAxe.area) <= 0))
        return g_aiAxe.area;
```

**补丁 F**（L3365 段开头）：

```cpp
    if (!nearest) {
        if (hasTranq && sec < 46.0f) {
            const int na = aiAxePickArea(c, hasTranq, sec);
            if (na != a.area && aiAxeAreaAlive(na) > 0) {
                a.area = na; a.phase = 1; a.phaseAt = now;
                a.lastAlive[0] = a.lastAlive[1] = -1;
                a.nextOrder = now + 200;
                return;
            }
        }
        // ... 原看不见走营 / 站位等刷新 ...
    }
```

### 2.2 残血干等大药 vs 抢 2:00 符 / 自己回泉

| 位点 | 现状 | 判定 |
|---|---|---|
| L1272–1277 | `salveClock < 135` 禁止远程买大药 | **已符合**「2:00 前不远程买药打断小鸡连囤」 |
| L2781 | `runeMinHp` 在 `runeRound==2` 为 **0.12** | **已符合**残血赌 2:00 符 |
| L3126–3135 | `salveIncoming && life<0.25` resting 干等 | 若 `courierStage≥1` 且 clock&lt;120，会挡住去符 |
| L2620–2626 | 无药无在途、血&lt;14% 才 phase=3 | 2:00 后自己回泉买药 OK；2:00 前应优先 phase=4 |

**补丁 G** — resting 前：2:00 符窗残血不干等药：

```cpp
    // 插在 L3125 resting 块之前
    if (!engagedAny && !hasTranq && clock < 135.0f && c.lifeRatio < 0.35f
        && ((minute % 2) == 1 && sec >= 30.0f || minute == 1 && sec >= 50.0f || minute == 2 && sec < 20.0f)
        && a.runeMinute != ((minute % 2) == 1 ? minute + 1 : minute)) {
        a.runeMinute = ((minute % 2) == 1) ? minute + 1 : minute;
        a.runeSeenType = 0;
        a.holdFight = false;
        a.resting = false;
        a.phase = 4;
        a.phaseAt = now;
        aiAxeMove(kAiAxeRuneLookX, kAiAxeRuneLookY);
        aiAxeLog(L"[打野]", L"血 %.0f%%：2:00 前不干等大药，去赌符/自己之后回泉", c.lifeRatio * 100.0f);
        a.nextOrder = now + 600;
        return;
    }
```

（符后仍残血、无药 → 现有 L2624 phase=3 自己回泉买药，小鸡继续囤。）

### 2.3 小鸡早回泉打断 0:51+1:51 连囤

| 位点 | 现状 | 判定 |
|---|---|---|
| L1354–1360 | stash 有鞋/大药才 `courierStage=1`；拉野窗 `inPullWindow` 保护 | 2:00 前不远程买药 → stash 大药不应出现 |
| L1376–1382 | `!courierMayStack` → 下令回泉 | 白天连囤窗内 `courierMayStack` 为真则不触发 |
| L1907 | 送货完成回泉待命 | 出门装送完后回泉，**可能**吃掉赶 0:51 的时间 → 建议出门装送达后若 `clock<100` 且可囤，直接进 stack 而非强制回泉（可选补丁 H） |

**补丁 H**（可选，送货完成）：

```cpp
    // 原：立刻返回泉水待命
    // 改：clock<100 且 courierMayStack 条件粗等价时，courierStackStep=0 留在野区赶 0:51/1:51
    if (aiGameClock(now) < 100.0f && aiLocalGold() < 1700) {
        a.courierStage = 0;
        a.courierStackStep = 0;
        aiAxeLog(L"[任务]", L"出门装送达，2:00 前留野连囤，不回泉");
    } else {
        // 原回泉 ...
    }
```

### 2.4 7:00+ 幻象符直接打野

L2080–2095 已实现 `minute >= 7` 双幻象 A 地板协战，**无需改**。

---

## 3. 近卫 5 野点小鸡 P→E→X 安全校验

评分规则（`artifacts/axe_b5_route_mid_score.py`）：`x < -700 && y > -3800` → `NEAR_MID_LANE`；否则相对河道对角线 `y=x` 距离。

### 3.1 权威坐标来源

| 野点 | 斧王小鸡 `kCC`（axe_jungle L1343–1348） | `kAiCPullFlyLines`（fly_routes） |
|---|---|---|
| **F5** | P(464,-3664) E(-144,-3440) X(**528,-3600**) 东侧 | box9：X(**-1104,-3408**) **西撤贴中** |
| **I5** | P(1008,-4432) E(1808,-4176) X(2256,-3664) | 同构 SAFE |
| **E5** | （英雄区，小鸡未进 kCC） | 西南进出 P(2544,-4240) E(2944,-3952) X(2240,-4480) SAFE |
| **B5** | — | P(2224,-5584) E(3280,-5136) X(3856,-5456) SAFE |
| **W5** | — | P(**-1200,-3792**) E(-1320,-4510) X(-2064,-4464)；**P 偏北贴中** |

### 3.2 评分结果摘要

| 路线点 | 判定 |
|---|---|
| F5 `kCC` 全段 P/E/X | **SAFE**（东侧自家林） |
| F5 fly_routes `X(-1104,-3408)` | **NEAR_MID_LANE** — 禁止用于生产 |
| I5 / E5 西南 / B5 全段 | **SAFE** |
| E5 旧东撤 X(3824,-4368) | SAFE 但不采用（用户要西南进出） |
| W5 `P(-1200,-3792)` | **NEAR_MID_LANE**（北口朝中路） |
| W5 `X(-2064,-4464)` | SAFE（西南远离中路） |

### 3.3 合入建议（路线表，非 axe_jungle 逻辑）

1. **`war3hook_ai_courier_fly_routes.inl` box9（F5）**：废弃西撤线；与 `kCC` 对齐为  
   `P(464,-3664) → E(-144,-3440) → X(528,-3600)`（可多档 d=270/295 同端点）。
2. **W5 待命 P**：北移口改为更靠出生点南/西林内，例如向 spawn(-1056,-4592) 靠拢到约 `(-1200,-4200)` 再测 A*（须重跑 wpm+doo）；**X 已安全可保留**。
3. **E5**：保持西南进出两档（d≈265/280），禁止穿营向东。
4. **B5 / I5**：现表可保留；合入前用既有 `neutral-stack` A* 脚本对东侧 F5 新端点再跑一次硬校验即可。

### 3.4 与中路/河道的几何结论

- 近卫中路主轴在地图西偏北；**F5 西撤 X 与 W5 北待命 P** 是仅有的两处「贴中」风险点。
- `axe_jungle` 内嵌 `kCC` 已用东侧 F5，**英雄任务小鸡囤野路径本身不贴中**；风险在 **`-cpull` / fly_routes 共用表** 与未来若改回读 fly 表时回退。

---

## 4. 建议合入顺序

1. 补丁 A+B+C（B5 清野/拉野优先）— 影响 0:30~4:00 曲线最大  
2. 补丁 E+F（有鞋游走）— 消中期站桩  
3. 补丁 G（+ 可选 H）— 锁死 2:00 前策略  
4. fly_routes F5 东侧对齐 + W5 P 南移重测  

**未改 hooker 源码**；以上片段供下一代理直接粘合。
