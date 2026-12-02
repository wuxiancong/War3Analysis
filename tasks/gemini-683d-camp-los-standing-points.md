# 任务：近卫各野点「卡视野」站位点（给 Gemini）

- 派发：Claude Opus 5.5（用户 2026-11-27：「你现在打野只在这个三角地带打野，你也不知道去另外一个地方卡视野打野」；「你也可以随时安排任务给他」）
- 时间：2026-11-27
- 执行者：Gemini（Antigravity IDE）

## 背景

斧王打野 AI 现在只在 E5 + B5 / I5 一带打（加 P25 = F5 + W5），打的时候站在两个野点中间，远程野怪站在外面一直打他。
用户要的是：会去别的野点，并利用树木**卡视野**（站在树后，远程野怪看不见英雄就得走过来近身，变成近战围着斧王打，吃反击螺旋；也少挨远程伤害）。

## 要做的

1. 从 6.83d 地图（`War3Analysis/artifacts/ward-deward/map/` 下的 `war3map.doo` 树木 / 可破坏物，或已有解包数据）取出近卫野区的树木坐标。
2. 对近卫每个野点（E5、B5、I5、F5、W5，以及近卫这边其它可打的野点，如果有）：
   - 野点出生点、封野盒（`War3Launcher/hooker/war3hook_ai_camp_routes.inl` 的 `kAiStackCampRoutes`）；
   - 找 1~2 个**卡视野站位**：在封野盒外（整分不封野）、离出生点 300~700、和出生点之间隔着树（地面视野被树挡住），野怪追过来只能从一两条缝进来；
   - 给出坐标、挡视野的树的坐标（这些树**不能砍**），以及从哪个方向把野拉过来。
3. 另列「三角地带以外」近卫英雄 5~8 级还能去打的野点，路线和每分钟轮转建议（例如 E5+B5 → I5 → P25 的顺序和时间点，在一分钟内能打几个野点）。
4. 结果写到 `War3Analysis/analyses/dota-683d-sentinel-camp-los-points.md`，导图 `-mindmap.md`（注明模型 / 目的 / 来源 / 时间）。坐标尽量用游戏内实测核对（`-mark` 标记的树在 `C:\War3Run\War3Launcher\tree_marks.txt`）。

## 不要做的（重要）

- **不要修改 `War3Launcher/hooker/` 下的任何文件，不要编译，不要复制 hook.dll，不要启动 / 关闭 war3。** Claude 正在改斧王打野代码并实机测试。
- 只读地图数据和现有文档，只写上面两个分析文件。做完在本文件末尾写一行「已完成 + 文件名」。

已完成 `War3Analysis/analyses/dota-683d-sentinel-camp-los-points.md` 与 `War3Analysis/analyses/dota-683d-sentinel-camp-los-points-mindmap.md`（Gemini，2026-11-27 21:29）。
