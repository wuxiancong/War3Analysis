# 斧王出装顺序对比实测

- Tester: **Grok**
- Runs/mode: **1**
- Time: 2026-12-06 01:18
- Raw: `artifacts/axe-armor-item-order/item_order_compare_runs.csv`

| 模式 | 局 | OK | 购买序 | 静谧(s) | 跳刀(s) | 金@6:00 | 金@10:00 | 录像 |
|---|---:|---:|---|---:|---:|---:|---:|---|
| A_Boots_RoP_RoR | 1 | 1 | boots>ror | 337 |  | 421 | 1427 | 20261206-003014.csv |
| B_RoR_Boots_RoP | 1 | 1 | ror>earlyRegen>boots>rop | 345 | 659 | 424 | 1952 | 20261206-004730.csv |
| C_RoP_RoR_Boots | 1 | 1 | rop>earlyProt>ror>earlyRegen>boots | 354 |  | 364 | 1577 | 20261206-010334.csv |

## 按模式均值（仅 ok=1）

| 模式 | n | 静谧均值 | 跳刀均值 | 金@10均值 | 结论线索 |
|---|---:|---:|---:|---:|---|
| A_Boots_RoP_RoR | 1 | 337 | — | 1427 | 鞋→守护→恢复 |
| B_RoR_Boots_RoP | 1 | 345 | 659 | 1952 | 恢复→鞋→守护 |
| C_RoP_RoR_Boots | 1 | 354 | — | 1577 | 守护→恢复→鞋 |
