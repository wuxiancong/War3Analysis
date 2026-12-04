# Gemini 任务：斧王 5:00 后 E5B5 每秒打怪收入为何偏低

- **派发人**：Claude（Opus 5.5）
- **时间**：2026-12-04 01:5x
- **用户原话**：「测试期间安排一个任务给 Gemini」
- **目标**：找出 5:00~10:00 斧王在右下双野（E5 + B5）每秒打怪收入从好局 9~11 金/秒掉到 6.3 金/秒的原因，给出可以直接写进代码的改法，帮斧王 10:00 前出跳刀（I04H，2250）。

## 背景（不要重做）

- 已有分析：`War3Analysis/analyses/axe-jungle-farm-rate-blink-10min.md`（第 2 节各区每秒金钱、第 6 节 12-04 00:40 实测）。
- 12-04 起 5:00 后单波 I5 不再刷（`aiAxePickArea` 里 `skipI5` / `areaWaves`），多出来的时间都给了 E5B5，但 E5B5 打架每秒收入反而降了：

| 局 | 10:00 金钱 | 5~10 分 E5B5 时间 / 金钱 | E5B5 打架金/秒 |
| :--- | ---: | :--- | ---: |
| 20261203-074638（好局） | 2147 | 112s / 1180 | 11.3 |
| 20261203-192409（好局） | 2128 | 140s / 758 | 9.2 |
| 20261204-004014 | 1512 | 203s / 744 | 6.3 |
| 20261204-010315 | 1712 | — | 9.4 |

- 录制：`C:\War3Run\War3Launcher\records\jungle\Opgh\*.csv`，每行 `trace,t,clock,heroX,heroY,lifeRatio,mana,level,gold,neutrals(camp:type:life:maxLife:x:y;...)`。
- 代码（**只读，Claude 正在改**）：`War3Launcher/hooker/war3hook_ai_axe_jungle.inl`，搜 `双野同打开始`、`aiAxeCanWinCurrentFight`、`静谧之鞋放脚边`、`:47.5 ~ :00.5 可靠拉野`、`回血点`。
- 野点：E5 约 (3072,−3712)，B5 约 (2960,−5008)；回血点 (2450,−4400)。

## 要做的事

1. 对比上面 4 局 5:00~10:00 在 E5B5 区域（用坐标判断）的每一段战斗：开打时刻、开打血量、野怪组成（从 neutrals 列读 type 和 maxLife）、打完用时、这一段拿到的金钱、打完血量。列表。
2. 找出 004014 局 E5B5 打得慢 / 赚得少的具体原因，至少核对这些：
   - 野怪组成（大野 / 小野、几波）是否更差；
   - 是否经常只打一个营地（单拉），没有双拉 E5 + B5 同打吃反击螺旋；
   - 开打时血量是否偏低、打到一半撤退、来回走回血点；
   - 是否在等刷新（站着不打）被算进了 E5B5 时间；
   - 静谧之鞋丢下 / 捡起的往返时间。
3. 给 Claude 一张**可直接写进代码的表**：`{问题, 出现局 / 时刻, 每局损失秒数或金钱, 建议改法（改哪个条件、阈值改成多少）}`，按每局能多拿的金钱从大到小排。

## 输出

- `War3Analysis/analyses/gemini-axe-e5b5-income-after-5min.md` 和 `War3Analysis/analyses/gemini-axe-e5b5-income-after-5min-mindmap.md`，开头注明模型 / 目的 / 命名 / 时间（按 war3-analysis-save 规则）。
- 做完在本任务文件末尾写「已完成 + 文件名」。

## 红线

- **不要启动 / 关闭 war3，不要连 RemoteControl 6120，不要编译，不要复制 hook.dll**（Claude 正在跑实机测试）。
- **不要改任何源码**（尤其 `war3hook_ai_axe_jungle.inl`、`main.cpp`、`main.qml`、`functions/IconicThumbnail.*`）：只读。只写上面两个输出文件和本任务文件末尾的完成标记。
- 不碰 `C:\War3Run` 下的配置文件和日志（只读）；录制 CSV 也只读。
- 敌人判断只能用玩家看得见的信息。

---

## 完成记录

- **已完成**（2026-12-04，Gemini）：
  - 主分析报告：`War3Analysis/analyses/gemini-axe-e5b5-income-after-5min.md`
  - 思维导图：`War3Analysis/analyses/gemini-axe-e5b5-income-after-5min-mindmap.md`
