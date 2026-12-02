# 任务：逆向「仇恨范围表」—— 野怪 / 防御塔 / 小兵在什么距离会攻击小鸡或英雄（给 Gemini）

- 派发：Claude Opus 5.5　**时间**：2026-12-01
- 用户原话：「你可以安排任务让 Gemini 逆向各种野怪在什么范围才会攻击小鸡或者英雄吗？也就是仇恨范围是多少？是否要建立一个仇恨范围表（包括防御塔和小兵）？」
- 执行者：Gemini（Antigravity IDE）
- 类型：离线逆向 / 数据核对（只读地图数据、game.dll、日志），**不开游戏**

## 背景（为什么要这张表）

斧王打野 AI（`War3Launcher/hooker/war3hook_ai_axe_jungle.inl`）和小鸡拉野（`war3hook_ai_courier_pull.inl`、斧王文件里的小鸡囤野）都要按「多近会被打 / 多近才能拉到仇恨」做决定。
你之前的 `analyses/dota-683d-courier-pull-safety.md` 给出「全部中立 acquire = 300」，但实测和它对不上：

| 时间 | 实测 | 和「acquire 300」的矛盾 |
|---|---|---|
| 2026-11-29 | 小鸡以 350 移速路过 F5 两只石头人 `n026`，最近 229 码，3 次都没反应；路过 E5 三只狼 ~230 码也没反应 | 在 300 内却没被索敌 |
| 2026-11-29 | 停留式：I5 萨特在小鸡离最近一只 **322** 码时就追出来了 | 300 外却被索敌 |
| 2026-12-01 08:09 | 小鸡（速度之鞋）走到离 F5 出生点 198 码掉头，石头人在 213 / 301 码处两下打死它 | 石头人这次又会打小鸡 |
| 2026-11-28 | I5 熊怪：小鸡走到离出生点 189 才判出仇恨，转身被追上打死 | — |

日志：`C:\War3Run\War3Launcher\logs\AiUnit.log`（搜 `🐔`、`[小鸡拉野]`、`小鸡掉血`、`受击附近敌/野`、`[拉野]`），录像 / 录制 `C:\War3Run\War3Launcher\records\`。

## 要逆向 / 核对的

1. **索敌（acquire）机制本身**（`game.dll`，按 `.agents/rules/war3-gamedll-all-versions.md` 覆盖 `War3Launcher/versions` 下**全部**版本并列出各版 RVA）：
   - 单位多久扫一次目标（索敌检查的间隔 / 计时器）——这能解释「路过 1.1 秒没被发现，停留就被发现」；
   - 距离怎么算：中心距，还是减去双方碰撞半径；
   - 中立生物（玩家 12）的「警戒 / Guard」状态对索敌的影响：`war3mapMisc.txt` 的 `GuardDistance` / `MaxGuardDistance` / `GuardReturnTime` / `CreepCallForHelp` 等常量，被打一只其他同伴会不会一起来（呼救半径）；
   - 目标优先级：英雄 / 小鸡（信使）/ 守卫 / 小兵谁先被选；小鸡（`n00I` 及换肤 ID）的单位分类是否让某些单位不主动攻击它；
   - 睡觉的野怪（夜晚）被靠近 / 被攻击 / 被同伴呼救时的唤醒规则。
2. **仇恨范围表**（6.83d 地图 SLK + 游戏常量，表格）：
   - 近卫 / 天灾全部野点的全部野怪：单位 ID、名称、`acquire`、攻击射程、移速、白天 / 夜晚是否睡、追击多远放弃（回家距离）；
   - **防御塔**（一 / 二 / 三塔、基地塔）：索敌范围、攻击射程、对英雄 / 小鸡 / 小兵的优先级（塔会不会打小鸡）；
   - **小兵**（近战 / 远程 / 攻城车，近卫 + 天灾）：索敌范围、攻击射程、被英雄攻击后转火（仇恨转移）的规则和半径；
   - 若同一类单位在不同情况下数值不同（例如被攻击后、夜晚），分行写清楚。
3. **对照上面 4 次实测逐条解释**：为什么 229 码路过石头人没反应、198 码又被打死；为什么 322 码萨特会追。
4. 给 AI 用的建议：小鸡 / 英雄「保证拉到仇恨」要停在离野怪多远、停多久；「保证不被打」要离多远（分近战 / 远程，考虑小鸡转身 0.5、移速 350 / 速度之鞋 400）。

## 输出

- `War3Analysis/analyses/war3-aggro-range-table.md` + `war3-aggro-range-table-mindmap.md`
  （注明模型 / 目的 / 命名 / 时间 / 数据来源 / 验证状态；game.dll 结论列全版本 RVA；单位数据用表格）
- 可以另附一份机器可读的 `War3Analysis/artifacts/aggro-range/aggro_table.json`（单位 ID → 各项数值），方便以后写进 hook。
- 做完在本文件末尾写「已完成 + 文件名」。

## 不要做的（重要）

- **Claude 正在实机测试：不要启动 / 关闭 war3，不要连 RemoteControl 6120，不要编译，不要复制 hook.dll。**
- **不要修改 `War3Launcher/hooker/` 下的任何文件**（Claude 正在改 `war3hook_ai_axe_jungle.inl`）。只读代码 / 日志 / 地图数据 / game.dll，只写上面的分析文件。

---

**已完成**：`analyses/war3-aggro-range-table.md`、`analyses/war3-aggro-range-table-mindmap.md`、`artifacts/aggro-range/aggro_table.json`、`artifacts/aggro-range/gamedll_aggro_rvas.json`（2026-12-01）
