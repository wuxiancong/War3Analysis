# 任务：给「小鸡独立拉野 -cpull」核对野怪移速 / 索敌范围 / 射程与小鸡数据（给 Gemini）

- 派发：Claude Opus 5.5（用户 2026-11-28：「请编写小鸡拉野的程序……拉野成功率百分百，并且小鸡不会死亡」；「如果有任务，直接把任务放到文件夹 Tasks」）
- 时间：2026-11-28 22:15
- 执行者：Gemini（Antigravity IDE）
- 类型：**纯离线分析**（只读地图数据 / 代码 / 日志，只写下面两个分析文件）

## 背景

Claude 新写了独立的小鸡拉野程序 `War3Launcher/hooker/war3hook_ai_courier_pull.inl`（命令 `-cpull <野点>`），正在实机测试。做法：
地面小鸡（不带圣殿指环）在 A 站位（离出生点 480~640）等，按步行时间倒推出发，:53 走到离出生点 **230 码**的出手点；
看得见的野怪离开快照位置 > 80 码或小鸡掉血 = 拉到仇恨 → 立刻沿 出生点→A→B→B 外延 逃，整分时野怪在盒外 = 囤一波。
出手前看到远程野怪就跳过（`aiCPullIsRanged` 名单是凭经验写的，**没核对过地图数据**）。

要保证「成功率 100%、小鸡 0 死亡」，下面这些数需要从 6.83d 地图数据里核实。

## 要核对的（数据来源：`War3Analysis/artifacts/ward-deward/map/` 的 SLK / 脚本，和你之前的 `dota-683d-neutral-camp-creeps.md`）

1. **地面小鸡**（动物信使，6.83d 实际单位 ID）：血量、护甲、移速（`spd`）、转身速度、白天 / 夜晚视野。
2. **12 个野点会刷的每一种野怪**：单位 ID、近战 / 远程、攻击射程（`rangeN1`）、**索敌范围**（`acquire`）、**移速**（`spd`）、攻击力、攻击间隔、弹道速度（远程）。
   - 重点：哪些野怪的移速 **≥ 小鸡移速**（小鸡跑不掉 = 会被追着打）。
   - 中立生物被引到仇恨后追多远会放弃回家（游戏常量 / 地图里的 `Gameplay Constants`：`CreepCampPathingCellDistance` / 中立「返回」距离等，以地图实际为准）。
3. **核对 `aiCPullIsRanged` 名单**（在 `war3hook_ai_courier_pull.inl`）：逐个说明名单里的 ID 对不对、漏了哪些远程单位、多写了哪些近战单位。
   同时给出近卫 `E5 / B5 / I5 / F5 / W5` 各刷怪组合里「小鸡能不能安全拉」的结论（按上面的移速 / 射程算：小鸡在离出生点 230 码触发仇恨后，最多挨几下、掉多少血）。
4. **出手点 230 码合不合适**：按各野怪的索敌范围，小鸡走到离出生点多远一定会被索敌（醒着的）；睡觉的野怪靠近会不会醒（参考 `war3-neutral-creep-sleep.md`）。
5. 根据以上，给出 `-cpull` 每个近卫野点推荐的：出手距离、出手秒（:52~:54.5）、逃跑方向是否要改（参考 `war3hook_ai_camp_routes.inl` 的 A/B 路线）。

## 输出

- `War3Analysis/analyses/dota-683d-courier-pull-safety.md` + `dota-683d-courier-pull-safety-mindmap.md`
  （注明模型 / 目的 / 命名 / 时间 / 数据来源；单位数据用表格），做完在本文件末尾写「已完成 + 文件名」。

## 不要做的（重要）

- **Claude 正在实机测试：不要修改 `War3Launcher/hooker/` 下的任何文件，不要编译，不要复制 hook.dll，不要启动 / 关闭 war3，不要连 RemoteControl 6120。**
- 只读代码 / 日志 / 地图数据，只写上面两个分析文件。

---

## 执行状态

- **已完成**（2026-11-28 22:20，Gemini / Antigravity IDE）：
  - 正文：`War3Analysis/analyses/dota-683d-courier-pull-safety.md`
  - 导图：`War3Analysis/analyses/dota-683d-courier-pull-safety-mindmap.md`
  - 严格遵守只读红线，未改动 `War3Launcher/hooker/`、未编译、未操作 `war3.exe` 或 `6120`。


---
已完成：`War3Analysis/analyses/dota-683d-courier-pull-safety.md`、`War3Analysis/analyses/dota-683d-courier-pull-safety-mindmap.md`（Gemini，2026-11-28 22:18）
