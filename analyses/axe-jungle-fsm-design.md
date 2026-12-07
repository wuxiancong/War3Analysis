# 斧王打野状态机重写设计（axe jungle FSM）

- 模型：Claude Opus 5.5（Claude Code）
- 时间：2026-12-07
- 目的：用户「开始重写」——把 `hooker/war3hook_ai_jungle_axe.inl` 主 tick `aiTickAxeJungle`（约 2,600 行、112 个提前 `return` 排优先级）改成明确的状态机：每个状态一个处理函数，进出条件集中在一个仲裁函数，所有指令只经规则层（`war3hook_ai_jungle_axe_rules.inl`）和下令出口（`war3hook_ai_jungle_axe_orders.inl`）。
- 硬规则来源：`War3Launcher/.agents/rules/axe-jungle-strategy.md`（不得违背，改规则先问用户）。
- 本文不涉及 game.dll 逆向（没有 RVA）。

## 已完成（第 0、1 步）

| 步骤 | 内容 | 行为变化 |
|---|---|---|
| 0 | 规则层 `aiAxeRule*`（I5 门槛 / :51 出手 / 奇偶分方向 / :49 禁药 / 战吼）；拆文件 rules / areas / lead / orders / courier / illusions；主 tick 拆出 `aiAxeStageOpening / Fountain / I5Pull / Rune`；删死代码 | 只有 I5 攻击闸门（`aiAxeAttack` 不准打 I5 盒内怪，除非绿鞋 + 5 级 + 大药） |
| 0 | 录像 CSV v3：`ai_order` why 列、`trace` 绝对血量、`kill` / `pull` / `buy` 行、`<局名>.summary.json` | 无 |
| 1 | 状态声明 `AXE_MODE(X)`：主 tick 每段开头声明状态，tick 从哪段返回就是哪个状态；`aiState` 行尾 `m<状态>`，切换写 `event,...,MODE,旧->新|上个状态持续秒数` | 无 |

第 1 步之后，`summary.json` 的 `stateSec` 里 `mRETREAT`、`mREST`、`mATTACK` 等就是每个状态的总秒数——用来找慢在哪，也用来对比第 2 步前后行为有没有变。

## 现有优先级阶梯 → 状态（按主 tick 顺序，越靠前越优先）

| 状态 | 现在的进入条件（摘要） | 退出 | 备注 |
|---|---|---|---|
| DEAD | 英雄不可用 / 血 0 | 复活 | |
| OPENING | `phase == 0` | 出门装买齐 | `aiAxeStageOpening` |
| LANE_DEAGGRO | 靠近敌方兵线小兵 < 580 | 拉开 | 用户硬规则：不把兵线带进野区 |
| EMERGENCY_CALL | 血 < 24%、蓝 ≥ 90、≥ 3 只 170 内贴身 | 吼完 | 规则 4.2 的救急分支 |
| TP | TP 读条中 / 泉水满状态可 TP | 读条完 | |
| FOUNTAIN | `phase == 3`（血 < 15% 无任何回复来源，或没小鸡回家买装） | 血 ≥ 90% | `aiAxeStageFountain` |
| I5_PULL | 每分 :42~:52 去 I5，`i5RuneStep == 1` | 拉到仇恨 / :55 / 血 < 18% | `aiAxeStageI5Pull`，规则 2.1~2.3 |
| RUNE_PEEK | 偶数分 :01~:15 在 E5 高坡瞥符 | 看到 / 2.2s | |
| LEAD | 拉到仇恨后带野到 `leadUntilSec` | 到时间 | `aiAxeLeadTick` |
| RUNE | `phase == 4` | 吃到 / 没符 / 敌方英雄 | `aiAxeStageRune`，含幻象符先补状态 |
| SHOE_GUARD | 鞋在地上且 1200 内有敌方英雄 | 捡回 | |
| AREA_SWITCH | :46~:56 回右下拉 B5；`aiAxePickArea` 选到别的区 | 换区完成 | 会改 `area` / `phase = 1` |
| STACK_AWAY | 当前区空、I5 不能打 → 去 I5 旁边等 :47.5 | 跨分钟 / 能打了 | 与 I5_PULL 重叠，第 2 步合并 |
| BOX_GUARD | :55.5~:00.4 在任何封野盒里 → 出盒 / 盒边 hold | 过 :00.4 | 防封野 |
| SHOE_PICKUP | 鞋在地上、身边 320 没近战、1.2s 没挨打 | 捡回 | |
| TRAVEL | `phase == 1`：赶路去站位 | 到 550 内 / 看到本区怪 | 顺路砍标记树 |
| CUT_TREES | 用补刀斧开通道树 | 砍完 / 危险 | |
| FIGHT_PREP | 选目标、回血点、撤退线（不下令） | — | 只算数据，第 2 步变成仲裁的输入 |
| RETREAT | 血 < `retreatHp` 且在打、打不过、不在拉野窗口 | 脱战 | 含「逃不掉就回头打」、往家跑、吃树逃生、去吃恢复符 |
| HEAL_ITEMS | 吃树 / 喝大药（规则 5.1、5.2） | 用完 | |
| SALVE_WALK | 大药生效中：不打，往下个野点走 | 药效完 / 挨打 | |
| COURIER_MEET | 小鸡带绿鞋最后一件在 1100 内 | 送到 | |
| REST | 回血中（`resting`）或有鞋血低 | 血 ≥ 目标 | 现在 30~70% 的分钟时间在这里，是慢的主因之一 |
| PULL | :47.5~:53 普通野点单拉 / 双拉 | 出盒等整分 | 规则 2.2 |
| CALL | 规则 4.2 开吼 | — | |
| ULT | 6 级起大招斩杀表 | — | 规则 4.3 |
| LOOSE_CREEP | 区里看不见野：打 700 内散怪 / 走去记忆里的野点 | — | 2 级打 I5 的那条路（已加 I5 闸门） |
| BOX_EXIT | :56.5 后还在盒里 → 出盒 | — | 与 BOX_GUARD 重复，第 2 步合并 |
| DUAL | E5+B5 / P25 双野同拉同打 | 汇合打完 | |
| P25_CHOKE | P25 窄槽卡位 | — | |
| HOLD | `holdFight`：原地吃螺旋 | — | |
| ATTACK | 默认：打选中的目标、挪进怪堆 | — | |

## 第 2a 步：处理函数（2026-12-07 已做）

- `RUNE_PEEK` 到 `ATTACK` 共 25 段搬成 `static bool aiAxeMode<状态>(AiAxeTick &tk)`，主 tick 末尾变成按优先级依次调用的列表；返回 true = 本 tick 到此为止。
- 段与段之间共用的数据（`A / sx / sy / ci / best / nearest / nearestIn / prefer / restX / restY / retreatHp / pullWindowNow / canWinFight / lateSprint / restEnterHp …` 共 30 个）进了 `AiAxeTick`，处理函数里用同名引用，代码原样不动，行为不变。
- 录像 `ai_order` 的 why 列现在直接是状态处理函数名（如 `aiAxeModeRetreat`）。
- `LANE_DEAGGRO / EMERGENCY_CALL / TP / FOUNTAIN / I5_PULL` 仍在主 tick（短，且 TP 段里算 `engagedAny` 等基础数据），下一步再搬。
- 仲裁还没做：进入条件仍写在各处理函数开头。

## 第 2b 步：仲裁（2026-12-07 已做，第一版）

- `aiTickAxeJungle` 后半段只剩一行 `aiAxeArbitrate(tk)`；仲裁表 `kAiAxeSteps`（31 步）按优先级列出每个状态：`{ 状态, 进入条件 aiAxeWant*, 处理函数 aiAxeMode* }`。
- 13 个状态的进入条件已从处理函数里搬到 `aiAxeWant*`（集中写在仲裁表上方）：LEAD、SHOE_GUARD、STACK_AWAY、BOX_GUARD、SHOE_PICKUP、TRAVEL、SALVE_WALK、COURIER_MEET、REST、ULT、LOOSE_CREEP、BOX_EXIT、P25_CHOKE、HOLD。
- 分支多的状态（RUNE_PEEK、AREA_SWITCH、CUT_TREES、RETREAT、HEAL_ITEMS、PULL、CALL、DUAL、ATTACK）进入条件仍在处理函数里（表里 want = nullptr），下一步逐个拆。
- 原来混在状态段里的数据计算拆成感知步骤 `aiAxeSense*`（敌方英雄距离、区站位 / 清野计数 / 封野保护开关、贴身、战斗评估、回血门槛、幻象等药），只算不下令。
- 新状态 `HP_FLOOR`：原来藏在 COURIER_MEET 段里的「低血不进囤过的大野」血线，单独记时间。
- 共用变量用 `AXE_TK_ALIASES` 宏取成原名引用，处理函数代码原样。
- 仍未做：粘性（防 BOX_GUARD / BOX_EXIT、RETREAT / REST 来回抢）；LANE_DEAGGRO / EMERGENCY_CALL / TP / FOUNTAIN / I5_PULL 仍在主 tick。

1. **数据层**：`FIGHT_PREP` 里算的 `nearest / best / prefer / retreatHp / restX / pullWindowNow / canWinFight …` 搬进 `AiAxeTick`，在仲裁前一次算好（只读，不下令）。
2. **仲裁函数** `aiAxeArbitrate(tk)`：按上表优先级返回一个状态；进入 / 退出条件只写在这里。当前状态有「粘性」（如 RETREAT 直到脱战、PULL 直到整分），防止像现在这样 BOX_GUARD 和 BOX_EXIT、RETREAT 和 REST 来回抢。
3. **处理函数** `aiAxeMode<X>(tk)`：每个状态一个，只下本状态的指令，返回是否继续。从上表底部（ATTACK / HOLD / DUAL）往上逐个搬，搬一个编译一次。
4. **合并重复**：STACK_AWAY 并入 I5_PULL；BOX_EXIT 并入 BOX_GUARD；RETREAT 里的「去吃恢复符」改成切到 RUNE。
5. **验收**（每搬几个状态跑 1~2 局）：
   - `rulecheck.py`：5 级前不进 I5、出手秒、禁药窗口——0 违规；
   - 0 英雄 / 小鸡阵亡；
   - `summary.json` 的 `stateSec` 和搬之前比：同一状态秒数不应无故大变（行为保持）；
   - 全部搬完后再开始按 `stateSec` 调效率（REST / RETREAT / LOOSE_CREEP 时间最长的先改）。

## 注意

- 重写期间 Gemini / Grok 不要改 `war3hook_ai_jungle_axe*.inl`（以前多方叠改互相覆盖）。
- 只改 `.inl` 要 touch `war3hook_ai.cpp`（ninja 依赖也能识别，但按工作区规则做）。
- 测试局：`-Tester Claude`，AI 全程控制，不锁窗口 / 鼠标；Launcher 需用户以管理员启动。
