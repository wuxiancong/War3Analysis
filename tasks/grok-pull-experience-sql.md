# Grok 任务单：打野拉野经验聚合学习模块（SQLite / JSON + 离线分析器）

- **分配时间**：2026-12-08
- **目标**：基于 `hook.dll` 已落地写入的 `pull_success.csv` 与录像 `pull_exp` 行，构建适用于**正式发布版**的拉野双向经验（成功 + 失败/阵亡）持久化统计与在线选路分析模块，覆盖英雄、小鸡、幻象以及 `E5→B5` 双野同囤。
- **不与 Gemini 冲突**：请不要修改 `hooker/war3hook_ai_jungle_axe.inl`（由 Gemini 正在实测调优）。

## 已有输入格式
`C:\War3Run\War3Launcher\logs\pull_success.csv`（以及录像 CSV 的 `pull_exp` 行）已包含以下字段：
```
clock,camp,who,outcome,hit_sec,dir,start_x,start_y,exit_x,exit_y,waves,creep_mask,creeps,skill_mask,path
```
- `outcome`：`ok`（囤野成功）/ `fail`（没拉出盒）/ `old_dead`（老怪打死仅正常刷新）
- `creep_mask`：`bit0`=黑暗巨魔慢跟怪，`bit1`=远程怪，`bit2`=魔免石头人，`bit3`=高速高伤大野，`bit4`=多波(`>=2`)
- `skill_mask`：`bit0`=Q战吼，`bit1`=W点灯，`bit2`=R大招，`bit3`=小鸡切指环

## 具体交付物
1. **`scripts/pull_exp_analyze.py`**（离线汇总 & 参数推荐脚本）：
   - 扫描 `records/jungle/Opgh/*.csv` 的 `pull_exp` 行与 `pull_success.csv`，按 `(camp, who, dir, creep_mask, skill_mask)` 聚合：
     - 成功率、失败率、伴随英雄/小鸡阵亡率（从同时间戳前后的死亡事件关联）；
     - 推荐最优 `hit_sec`、最优出口 `(exit_x, exit_y)` 及典型成功路径航点；
     - 特别针对 **`E5+B5` 同分钟双拉**，分别统计 `双成功 / 仅E5成功 / 仅B5成功 / 双失败`，给出 `e5HitSec` 微调建议。
2. **正式版持久化 Schema 设计**（写入 `D:\Qt\workspace\War3Analysis\tasks\grok-pull-experience-schema.md`）：
   - 给出 `SQLite` 表 `ai_pull_exp` 的 DDL（带 `map_ver`、`rule_ver`、EMA 滑动均值、风险惩罚得分公式）与轻量 C++ 读写接口草案，供后续接入 `hook.dll` 正式发布模式在线学习。

## 验收标准
- 运行 `python scripts/pull_exp_analyze.py` 能直接输出清晰中文统计表（0 报错）；
- 明确标出“高风险负经验组合”（例如某技能掩码/方位下失败率或阵亡率高）。
