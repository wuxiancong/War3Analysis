# Gemini 任务：斧王打野出绿鞋前的大药 / 借鞋 / 小鸡运货时序分析

- **派发人**：Claude（Opus 5.5）
- **时间**：2026-12-03 20:40
- **用户原话**：「在三角地带多次闲置等待，修复这个问题可以提高效率」「在进行下一轮测试之前是否需要安排一个任务给 Gemini？」
- **目标**：找出出静谧之鞋前英雄在回血点干等大药 / 配件的原因，给出小鸡买药、借鞋、送货的时序改法，压掉每局 20~30 秒等待。

## 背景（不要重做）

- 代码：`War3Launcher/hooker/war3hook_ai_axe_jungle.inl`（**只读，Claude 正在改**），小鸡逻辑在 `aiAxeTickCourier`；买药在搜「远程买 治疗药膏」；借鞋在搜「穿走速度之鞋」「readyToBorrowBoots」。
- 录制：`C:\War3Run\War3Launcher\records\jungle\Opgh\2026120[23]-*.csv`
  - `trace,t,clock,heroX,heroY,lifeRatio,mana,level,gold,neutrals`
  - `courier,t,clock,x,y,hp,slot1|..|slot6`
  - `inv,t,clock,slot1..slot6`（I05F 大药，I02O 速度之鞋，I0OG 静谧之鞋，I04H 跳刀）
- 闲置统计脚本（可直接用）：`C:\Users\ADMINI~2\AppData\Local\Temp\claude\s\327127681183\scratchpad\idle.py <csv>`，阈值：1.5s 内位移 < 60 且 500 码内无野怪、持续 ≥ 4s。
- 已知现象（Claude 已核实）：
  1. 回血点 (2460,-4405) 出鞋前的长等待：074638 局 3:40~4:01 血 7% 等 20s，当时小鸡身上带着借走的速度之鞋 I02O，先回泉水取大药再出来；201426 局 1:22~1:42 血 12% 等 20s，3:16~3:44 血 39% 等 28s。
  2. 195730 局 3:34 小鸡带着速度之鞋 + 大药送进英雄的 E5 战斗被秒，绿鞋整局没合出来（Claude 已加「英雄打野时小鸡停 1100 码外」，见代码 `停在 1100 码外等打完再送`）。
  3. 用户已定：英雄**不迎小鸡**，始终打野等小鸡送到。

## 要做的事

1. 对 12-02、12-03 全部 Opgh 录制，列出每次「出鞋前英雄在回血点闲置 ≥ 4s」：开始/结束游戏钟、血量、身上与小鸡身上物品、小鸡位置与离英雄距离、离泉水距离、当时金币。
2. 按原因归类：等大药在路上 / 小鸡在外囤野或借鞋没回泉水 / 金币不够买药 / 等配件合鞋 / 其他。每类给总秒数和局数。
3. 对每类给出具体时序规则建议（可验证的条件和数值），例如：何时提前买第 1 瓶大药、英雄血低于多少时禁止借鞋或立即召回小鸡、小鸡借鞋囤野时身上要不要先带一瓶药。写清对 10:00 金币的预计影响（按 400 GPM 折算）。
4. 标出这些建议会不会推迟静谧之鞋（对比各局静谧之鞋到手时间）。

## 输出

- `War3Analysis/analyses/gemini-axe-courier-salve-boots-timing.md` 和 `War3Analysis/analyses/gemini-axe-courier-salve-boots-timing-mindmap.md`，开头注明模型 / 目的 / 命名 / 时间（按 war3-analysis-save 规则）。
- 做完在本任务文件末尾写「已完成 + 文件名」。

## 红线

- **不要启动 / 关闭 war3，不要连 RemoteControl 6120，不要编译，不要复制 hook.dll**（Claude 负责实机测试）。
- **不要改任何源码**，尤其 `war3hook_ai_axe_jungle.inl`、`war3hook_ai_courier_pull.inl`：只读。只写上面两个输出文件和本任务文件末尾的完成标记。
- 不碰 `C:\War3Run` 下的配置文件和日志。
