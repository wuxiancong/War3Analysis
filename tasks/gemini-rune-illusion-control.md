# 任务：逆向「怎么控制幻象符的两个幻象」（给 Gemini）

- 派发：Claude Opus 5.5（用户 2026-11-27：「在测试期间，安排一个任务给 Gemini 逆向如何控制幻象（吃符时的另外两个幻象）」）
- 时间：2026-11-27
- 执行者：Gemini（Antigravity IDE）

## 背景

- 你之前写的 `aiAxeTickIllusions`（`War3Launcher/hooker/war3hook_ai_axe_jungle.inl`）：按 `typeId == 英雄类型 && ownerId == 本地玩家 && handle != 英雄` 找幻象，
  用 `aiAxeOrderUnit`（切选单位 → 下令 → 切回英雄）去拉别的区的野。
- 实测（2026-11-27 22:47:38、23:10:26 两局都吃到幻象符）：**吃符后日志里没有任何幻象相关的行**，幻象没有被控制。原因未知：
  可能没找到幻象（`g_aiUnits` 里没有 / ownerId / typeId 不对）、可能找到了但下令无效、也可能时机条件不满足。

## 要逆向 / 确认的

1. **幻象符生成的单位**：6.83d 幻象符（`I007` → 技能 `A2XN`？以地图数据为准）生成几个幻象、单位类型 ID 是否和英雄相同、所属玩家、持续时间、承伤 / 输出倍数。
2. **怎么认出幻象**：JASS `IsUnitIllusion(unit)` 的 `game.dll` 实现（全部 11 个版本 RVA + 开头 4 字节签名，按 `.agents/rules/war3-gamedll-all-versions.md`），
   以及 hook 现有的单位列表 `g_aiUnits`（`war3hook_ai.cpp`）是否会收录新生成的幻象（单位从哪里进入 `g_aiUnits`？幻象生成时会不会走那条路）。
3. **怎么给幻象下令**：
   - `aiAxeOrderUnit` 用的「切换选择」动作（`buildSelectionSwitchAction`）对幻象是否有效；
   - 能不能不切选择直接给指定单位下令（例如 `IssuePointOrder` 一类的 JASS 原生，或游戏内部的单位下令函数），给出调用方式与全版本 RVA；
   - 同时控制两个幻象（编队 / 多选）的做法。
4. **对照实测找原因**：读 `C:\War3Run\War3Launcher\logs\AiUnit.log` 里 22:47:38 和 23:10:26 吃幻象符前后的日志，以及 `records\jungle\Opgh\` 对应录像，
   说明当时 `aiAxeTickIllusions` 为什么什么都没做（只读，不改代码）。
5. 给出「给斧王打野 AI 的接法」：吃到幻象符后怎么拿到两个幻象的句柄、怎么分别下令、拉野时机（:50~:53 出手、:55.5 前出封野盒）。

## 输出

- `War3Analysis/analyses/war3-rune-illusion-control.md` + `-mindmap.md`（注明模型 / 目的 / 来源 / 时间），做完在本文件末尾写「已完成 + 文件名」。

## 不要做的（重要）

- **Claude 正在实机测试：不要修改 `War3Launcher/hooker/` 下的任何文件，不要编译，不要复制 hook.dll，不要启动 / 关闭 war3。**
  只读代码 / 日志 / 地图数据 / 逆向，只写上面两个分析文件。

已完成 `War3Analysis/analyses/war3-rune-illusion-control.md` 与 `War3Analysis/analyses/war3-rune-illusion-control-mindmap.md`（Gemini，2026-11-28 00:01）。
