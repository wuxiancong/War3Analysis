# 任务：小鸡带圣殿指环切换光环囤野 —— 机制逆向（给 Gemini）

- 派发：Claude Opus 5.5（用户 2026-11-27）
- 时间：2026-11-27
- 执行者：Gemini（Antigravity IDE）

## 用户的方案（原话要点）

> 先给小鸡出一个圣殿指环，在小鸡靠近野怪一定安全距离时，迅速切换指环状态并让小鸡撤离到安全距离，最好是林子里面躲起来（避免被敌方发现），
> 等待下一次拉野，这是让小鸡囤野怪的方法。如果小鸡残血了，可以把静谧鞋子放到小鸡身上，等待它恢复满后再还给英雄。
> 购买圣殿给小鸡会拖慢跳刀进度，但只是暂时的，在英雄出到静谧鞋子之前可以通过运送大药或者控神符，控制幻象拉野打野。

背景：现在小鸡（地面小鸡 75 血）囤野是走到离野点出生点 260 码内再跑，几乎每次被打残 / 打死（用户：「小鸡每一次拉野都会死亡，可能是距离太短」）。

## 要逆向 / 确认的

1. **圣殿指环（Ring of Basilius）在 6.83d**：物品 ID（地上 / 背包 / 开关两种形态，若有）、价格、光环技能 ID、光环半径、
   开关光环用的是什么命令（order ID，例如 `immolation` / `unimmolation` 一类的开关指令，还是使用物品 `useslot`）。
   来源：`War3Analysis/artifacts/ward-deward/map/` 的物品 / 技能 SLK、`Scripts_war3map.j`。
2. **切换光环会不会让中立野怪仇恨（追打）**：
   - 引擎里光环生效 / 开关是否算「敌对行为」，会不会触发野怪的仇恨或 `AttackNotifyRange` 通知（`war3mapMisc.txt`）；
   - 如果会：从多远切换就能触发（是不是光环半径以内就行），野怪会追多远、多久回去（`GuardDistance` / `GuardReturnTime`）；
   - 如果引擎本身不会：DotA 6.83d 地图脚本里有没有让光环 / 物品切换触发野怪的逻辑；
   - 结论要写明「能不能用切换光环远程拉野」，不能的话给出最远的安全拉野方式（例如只进入野怪的索敌范围 acquire range 边缘就走）。
3. **小鸡能不能带 / 用这个物品**：6.83d 地面小鸡（和飞行小鸡）的物品栏格数、能否使用 / 切换主动物品；用 hook 让小鸡用物品的指令格式
   （参考 `War3Launcher/hooker/war3hook_ai_axe_jungle.inl` 里 `aiAxeOrderUnit` 和 `aiCourierButton`）。
4. **静谧之鞋放小鸡身上**：小鸡带着静谧之鞋会不会回血（物品回血是否只对英雄有效）、移速加成是否生效、交战破损规则（`HFO` / `HDO`，
   见 `War3Analysis/analyses/dota-683d-tranquil-boots-and-tree-regrow.md`）对小鸡是否同样适用。
5. **躲林子**：F5、I5（以及近卫其它野点）附近小鸡能躲的「林中空地」坐标（敌方视野不容易看到、离野点超过野怪追击距离），可复用
   `War3Analysis/analyses/dota-683d-sentinel-camp-los-points.md` 的地图数据和寻路脚本。
6. 涉及 `game.dll` 的部分按规则覆盖 `War3Launcher/versions` 下**全部**版本的 RVA（`.agents/rules/war3-gamedll-all-versions.md`）。

## 输出

- `War3Analysis/analyses/dota-683d-courier-basilius-stack.md` + `-mindmap.md`（注明模型 / 目的 / 来源 / 时间）。
- 文末「给斧王打野 AI 的接法」：买指环的时机建议、小鸡走到哪个点切换、切换后往哪个林中点撤、每分钟时间表（:50~:53）。
- 做完在本文件末尾写「已完成 + 文件名」。

## 不要做的（重要）

- **不要修改 `War3Launcher/hooker/` 下的任何文件，不要编译，不要复制 hook.dll，不要启动 / 关闭 war3。**
  用户正在手动测试，Claude 负责代码和实机测试。只读地图数据 / 逆向，只写上面两个分析文件。

已完成 `War3Analysis/analyses/dota-683d-courier-basilius-stack.md` 与 `War3Analysis/analyses/dota-683d-courier-basilius-stack-mindmap.md`（Gemini，2026-11-27 23:40）。
