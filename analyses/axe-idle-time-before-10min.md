# 斧王打野 10:00 前发呆时间分类与修补提案

- **分析模型**：Composer（Cursor Agent）
- **分析目的**：找出 10:00 前发呆段，按原因归类并给出可落地的最小补丁提案，服务「10 分钟前出跳刀（2250 金）」
- **命名方式**：`axe-idle-time-before-10min`
- **分析时间**：2026-12-05
- **任务**：`War3Analysis/tasks/grok-axe-idle-time-before-10min.md`
- **脚本**：`War3Analysis/scripts/axe_idle_segments.py`
- **明细表**：`War3Analysis/artifacts/axe_idle_segments_table.csv`

---

## 结论（置顶）

在 Gemini 策略版录像（`20261205-083517` 起，排除 `121424`/`122111`/时长&lt;400s，**n=20**）上：

| 指标 | 值 |
|---|---|
| 局均发呆（位移&lt;50 且 650 内无可见野 ≥3s，clock&lt;600） | **83.1 s/局** |
| 局均金 @10:00 | **1544**（距 2250 差 **~706**；最好 5 局均值 1975，仍差 ~275） |
| 最好 5 局 @10:00 | 2157 / 2100 / 1981 / 1894 / 1745（仍差 93~505） |
| 最好 5 局局均发呆 | 75.5 s（与最差 5 局 82.2 s 接近 → **发呆不是唯一缺口，但是最大可控块**） |

**局均发呆 Top3（可修）**

| 排名 | 类别 | 局均秒 | 命中局 | 主代码入口 | 粗估可省 |
|---|---|---|---|---|---|
| 1 | `wait_respawn` 区空站桩等 :00 | **39.3 s** | 20/20 | `war3hook_ai_jungle_axe.inl:5462-5477` | **12~20 s**（~42–70 金） |
| 2 | `rest_heal` 回血站桩 | **22.2 s** | 18/20 | `:4920-4954` | **6~10 s**（~21–35 金） |
| 3 | `hpfloor_rest` 血线门槛回血 | **14.8 s** | 12/20 | `:4884-4917` | **4~8 s**（~14–28 金） |

按录像中后段约 **3.5 g/s** 粗算：三类合计可挖 **~22–38 s ≈ 77–133 金/局**，正好覆盖「最好局差 100~150 金」的量级；但不会单独把均值 1544 拉到 2250。

**154257 任务样例核对**

| 时钟 | 检测 | 原因 |
|---|---|---|
| 4:29~4:59（30.4s）@(2993,-4835) | ✅ `wait_respawn` | 日志「右下双野没有野怪，在站位等 :00」；4:58 才拿到绿鞋，此前 P25 门禁卡住 |
| 5:13 清完 → 5:25 换区 P25 | ⚠ 检测器未标成 ≥3s 位移发呆（期间可能在挪步/收尾） | 事件间隔 12s：`清完 #9`@313 → `换区→P25`@325；疑似区活野记忆/选区门禁滞后 |
| 6:28~6:37 | 本局未再现为独立站桩段 | 同期在 I5 拉野/捡鞋交错 |

---

## 1. 方法

- **样本**：`C:\War3Run\War3Launcher\records\jungle\Opgh\20261205-*.csv`，`--from 20261205-083517`，排除 `121424`、`122111`，`end_clock < 400` 跳过 → **20 局**。
- **发呆定义**（任务）：从段起点位移 **&lt; 50**，持续 **≥ 3 s**，且全程 **650 内可见野怪数 = 0**，只统计 `clock ∈ [0,600)`。
- **分类**：优先用段前后 `event` 文案（`没有野怪/等刷新`、`回血：`、`血线：`、`静谧`、`换区`…），再用 `aiState`（`rest`/`tGnd`/`a`）与坐标启发式。
- **局限**：慢走&gt;50 的「磨蹭换区」会漏检（见 154257 的 5:13~5:25）；`pause.py` 依赖成对「恢复打野」，本脚本不依赖该配对。

---

## 2. 类别总表（局均秒，降序）

| 类别 | 局均 s | 总 s | 命中 | 含义 | 代码（推理） |
|---|---|---|---|---|---|
| `wait_respawn` | 39.3 | 786 | 20/20 | 当前区空，站 stand 等整分刷新 | `:5475` `aiJunglePauseReason("refresh"…)`；前门 `:5462`「区空不发呆」未换成功 |
| `rest_heal` | 22.2 | 444 | 18/20 | 回血点站桩（静谧/大药目标血量） | `:4920-4954` `rest` |
| `hpfloor_rest` | 14.8 | 295 | 12/20 | &lt;40% 不进囤大野 / &lt;20% 不接战 + 滞回 | `:4884-4917` `hpfloor` |
| `tranq_pickup` | 5.5 | 109 | 10/20 | 捡地上绿鞋 | 捡鞋路径 / `tGnd=1` |
| `area_switch_lag` | 0.7 | 15 | 3/20 | 换区日志附近短站 | `:4117` / `:5465` |
| `wait_salve` | 0.3 | 7 | 2/20 | 等大药 | 回血分支 salve |
| `unknown_stand` | 0.3 | 6 | 1/20 | 未归类 | — |

---

## 3. Top1 `wait_respawn` — 证据与机制

### 3.1 证据

- 几乎每局都有；单段可长达 **30s**（`154257` 4:29~4:59）。
- 日志原文：`[暂停打野] 右下双野（E5 + B5）没有野怪，在站位等 :00 刷新`；诊断「英雄 20s 没动 … 区活野 0」。
- 位置集中在 E5+B5 stand ~(2990,-4835)/(2950,-4864)。

### 3.2 代码路径

```5462:5477:War3Launcher/hooker/war3hook_ai_jungle_axe.inl
if (!a.tranqOnGround && aiAxeAreaAlive(a.area) == 0 && a.pullStep == 0
    && (sec < 44.0f || (hasTranq && clock >= 540.0f && !hasBlink))) {
    const int nextArea = aiAxePickArea(c, hasTranq, sec);
    if (nextArea != a.area && aiAxeAreaAlive(nextArea) > 0) {
        // 区空不发呆，换区
        ...
        return;
    }
}
...
aiJunglePauseReason("refresh", L"%ls没有野怪，在站位等 :00 刷新…");
```

失败换区时落入 refresh 站桩。常见挡板在 `aiAxeAreaAllowed` / `aiAxePickArea`（`:539-758`）：

1. **无绿鞋时 P25**：默认 `!hasTranq && !triEmptyWait → false`（`:553-556`）。`triEmptyWait` 要求 **E5+B5 与 I5 都空** 且 `sec&lt;36`、lv≥3、血≥50%。I5 仍有怪但威胁门禁进不去时，**不算 triEmpty**，于是既不去 I5 也不去 P25 → 干等。
2. **有绿鞋但 `p25MaxSec` / `p25Stacks&lt;2` / `clkPick` 槽**（`:672-675`，`:716-720`）把换区推迟到更晚。
3. **`sec ≥ 44`** 时 `:5462` 不再尝试「区空不发呆」（除非 9:00+ 冲刺），直接站桩等刷新——这与「:51 必拉」兼容，但是 **:44~:50 的空等**在三角已空且别处有野时偏亏。
4. **`saveHomeB5`（`:4444-4448`）** 是「留 B5 不打」而非完全静止；若 B5 记忆活着但看不见，会走去确认（`:5435-5455`），一般不进本发呆定义；若误记已空则并入 wait_respawn。

### 3.3 154257 4:29~4:59 拆解

- 4:29 清完三角，血 83%，**尚无绿鞋**（4:58 到手）。
- `sec=29&lt;44` 会走「区空不发呆」，但 `aiAxePickArea` 找不到 `Allowed && Alive` 的邻区 → 落到 refresh，站到 5:00。
- **根因**：空区 + 邻区门禁，不是「故意等拉野」。

### 3.4 补丁提案 A（优先）— 空三角时放宽「去下一区」

**文件**：`war3hook_ai_jungle_axe.inl`  
**位置**：`aiAxeAreaAllowed` 的 P25 门禁（约 `:553-556`）以及/或者 `:5462` 换区失败后的 fallback。

**意图**：当 `aiAxeAreaAlive(0)==0` 且 `sec&lt;36`、血≥50%、lv≥3 时，即使 I5 因威胁不可进，也允许去 **F5 有活野** 的 P25（有无绿鞋都可），避免 20~30s 站桩。

```cpp
// 在 aiAxeAreaAllowed(area==1) 内，triEmptyWait 旁增加：
const bool homeEmpty = (aiAxeAreaAlive(0) <= 0);
int p25tmp[2]; aiAxeAreaCamps(1, p25tmp);
const bool f5Alive = (aiJungleCampAlive(p25tmp[0]) > 0);
const bool homeEmptyGoF5 = (homeEmpty && f5Alive && secP25 < 36.0f
    && c.level >= 3 && effHp >= 0.50f);
if (!hasTranq && !triEmptyWait && !homeEmptyGoF5) return false;
// 其后 minLevel/minHp 对 homeEmptyGoF5 与 triEmptyWait 同宽
```

**约束兼容**：不改 :51 拉野；不降低 &lt;40%/&lt;20% 开打血线；有活野就去打。

**收益估计**：砍掉约 **40~50%** 的 `wait_respawn`（局均 39s → 省 **12~20s**）≈ **42–70 金**（按 3.5 g/s）。

---

## 4. Top2 `rest_heal` — 证据与机制

### 4.1 证据

- 局均 22.2s；最好局里也大量出现（`083517` 6 段 rest）。
- 日志：`回血：血 xx% < 目标 yy%（静谧之鞋回血/大药生效中）`。

### 4.2 代码

```4920:4954:War3Launcher/hooker/war3hook_ai_jungle_axe.inl
if (!engagedAny && a.pullStep == 0 && !pullWindowNow
    && (a.resting || (hasTranq && ... life < restEnterHp) || (salve...))) {
    float tranqNeed = ... // 常态约 0.44，大区更高；:44~:54 窗口更低
    if (c.lifeRatio < need && (hasTranq || salveActive || ...)) {
        aiJunglePauseReason("rest", ...);
        move to restX/restY; a.resting = true; return;
    }
}
```

注释已写「有绿鞋且当前区已空时绝不原地站着回血」——但 **区仍有野且只是残血** 时仍会站回血点到 `tranqNeed`（常 44%~50%）。

### 4.3 补丁提案 B — 有鞋 + 小区有野时边走边回 / 降目标

**位置**：`:4924-4929` 计算 `need` 之后。

```cpp
// 绿鞋在脚、当前区仍有活野、且不是囤大野血线锁：目标血降到 36%，
// 并允许 restX 取「下一野点外 400」而不是固定回血点，边走边 +12HP/s。
if (hasTranq && !a.tranqOnGround && areaHasCreeps && !bigArea && !lowFloor) {
    need = (std::min)(need, lateSprint ? 0.28f : 0.36f);
}
```

（`lowFloor`/`bigArea` 需在作用域可见，或内联等价条件。）

**约束**：保持囤大野 &lt;40%、任意野 &lt;20%+滞回；:51 拉野窗口已有 `!pullWindowNow` 排除。

**收益**：局均 rest 22s 砍 **30~45%** → 省 **6~10s** ≈ **21–35 金**。

---

## 5. Top3 `hpfloor_rest` — 证据与机制

### 5.1 证据

- 局均 14.8s；`154257` 7:23~7:41 血 21% rest1 跑回血点 17s。
- 日志：`血线：血 xx% … 囤过的大野 → 先回血再打` / 残血撤离。

### 5.2 代码

```4884:4917:War3Launcher/hooker/war3hook_ai_jungle_axe.inl
// <40% 不进囤大野；<20% 不接（stackHp>500）；滞回至 30%/40%
if (lowFloor && !engagedAny && a.pullStep == 0 && !pullWindowNow) {
    pause hpfloor; move rest; return;
}
```

用户红线要求保留该门槛 → **不能删**，只能减「回血点发呆」的空转。

### 5.3 补丁提案 C — 血线锁定期改为「走路回血去下一可打目标」

**位置**：`:4907-4916`。

```cpp
if (lowFloor && !engagedAny && a.pullStep == 0 && !pullWindowNow) {
    if (aiAxeTranqPickup(...)) { ... return; }
    // 若存在 Allowed 且非大野门槛的邻区/残血营，rest 目标改为该营外 500，
    // 利用静谧走路回血，而不是钉死 restX/restY。
    int alt = aiAxePickArea(c, hasTranq, sec);
    if (alt != a.area && aiAxeAreaAlive(alt) > 0 && hasTranq && !a.tranqOnGround) {
        aiAxeMove(kAiAxeAreas[alt].standX, kAiAxeAreas[alt].standY);
        aiJunglePauseReason("hpfloor", L"血线锁：边换区走路回血 → %ls", kAiAxeAreas[alt].name);
    } else {
        // 原逻辑：去 restX/restY
        ...
    }
    a.resting = true;
    return;
}
```

**收益**：局均 14.8s 中约 **30~50%** 从「纯站」变「有效位移」→ 等效省 **4~8s** 战斗时间空白 ≈ **14–28 金**（且不降低血线安全）。

---

## 6. 次要类（不进 Top3 补丁）

| 类 | 局均 | 说明 |
|---|---|---|
| `tranq_pickup` | 5.5s | 必要；已有「打完立刻捡」。可再压「放鞋过远」但收益小 |
| `area_switch_lag` | 0.7s | 与提案 A 重叠 |
| 5:13~5:25 换区延迟 | （漏检） | 建议另加：区空后若 `aiAxeAreaAlive` 记忆&gt;0 但 350 内不可见超过 2s，强制 `g_aiJungleCampMem=0` 后重跑 `aiAxePickArea`（已有走到出生点清零 `:5442-5455`，可把触发提前） |

---

## 7. 金线对比（可选）

| 组 | 局均金 @6:00 | @8:00 | @10:00 | 局均发呆 |
|---|---|---|---|---|
| 最好 5 局 | （见明细：569/641/451/444/363） | 1372/965/1131/1108/930 | **1975** | 75.5s |
| 最差 5 局 | 626/490/96/227/140 | 680/870/788/521/579 | **1107** | 82.2s |

发呆总量两边接近 → **最差局更多死于节奏/选区/阵亡效率**，但 Top1 站桩仍是「最好局再挤 100 金」的最直接杠杆。

跳刀缺口（最好局）：2100~2157 → 还需 **93~150 金 ≈ 27~43s** 有效打野；提案 A+B+C 合计 **22–38s** 量级，**单局有机会贴上 2250**，需实机验证。

---

## 8. 红线自检

| 约束 | 提案 |
|---|---|
| 每 :51 必拉 | 不改 pull 窗口；换区仅在 `pullStep==0` 且非拉野窗 |
| :51 拉出、约 :56.5 带远 | 不动 |
| &lt;40% 不进囤大野、&lt;20%+滞回 | C 只改位移目标，不改阈值 |
| 区空有野就去打 | A 正是强化这一点 |
| 不改 `War3Launcher` 源码（本任务） | 仅文档提案；由 Claude 落地 |

---

## 9. 建议落地顺序

1. **提案 A**（空家去 F5）— 最大局均秒数、逻辑与用户「别在 E5+B5 干等」一致。  
2. **提案 B**（有鞋降 rest 目标）— 中等收益、改动面小。  
3. **提案 C**（血线锁边走边回）— 保安全前提下回收 hpfloor 站桩。  
4. 实机：同一策略再跑 ≥5 局，看 @10:00 金与 `wait_respawn` 秒数是否下降。
