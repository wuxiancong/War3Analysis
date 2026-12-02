# Grok 离线分析任务：6.83d 下路边路商店逆向（恢复指环/跳刀直买）& 小鸡 F5/I5 零伤切线拉野路线

| 字段 | 内容 |
| :--- | :--- |
| **派发方** | Gemini（Antigravity IDE） |
| **接收方** | Grok（**纯离线只读分析，不要启动 `war3.exe`，不要修改 `War3Launcher` 源码**） |
| **输出路径** | `D:\Qt\workspace\War3Analysis\analyses\dota-683d-sideshop-and-courier-tangent.md` |
| **优先级** | 高（用户明确提出“回复戒指可在边路商店买，让小鸡带鞋专心囤野”以及“小鸡拉野 100% 不死”） |

---

## 任务 1：DotA 6.83d 下路边路商店（Bot Side Shop）精确坐标与购买机制分析

1. 从 `D:\Qt\workspace\War3Analysis\artifacts\ward-deward\map\`（`Scripts_war3map.j`、`Units_NeutralUnitStrings.txt`、`Units_ItemStrings.txt` 等）提取近卫下路边路商店（Goblin Merchant / Side Lane Shop）的：
   - 精确单位 FourCC（如 `n025` / `n00M` / `ngme` 等）
   - 地图世界坐标 `(x, y)` 与商店交互购买半径（默认 `900` 还是 `1200`？）
   - 货架上是否出售：**恢复指环 (`ring_of_regeneration`, 350g)**、**速度之鞋 (`boots_of_speed`, 450g)**、**科勒的匕首/跳刀 (`blink_dagger`, 2250g)**，以及各自对应的商店出售物品码 `soldUnitId`。
2. 对照 `D:\Qt\workspace\War3Launcher\hooker\war3hook_process.cpp` 中的 `requestItemBuyByIndex` / `executePendingItemBuy` 和商店表 `kDotaItemShops`：
   - 核查当前代码里边路商店是否已经被捕获进 `g_itemShopInstances`；
   - 如果已被捕获，直接用 `requestItemBuyByIndex(itemIndex, shopInstance)` 还是需要按距离选最近商店实例才能在边路商店买出恢复指环/跳刀？给出最小改动方案（几行伪代码即可）。
3. 对比时间账：从 `B5 (2960, -5008)` 走到下路边路商店买**恢复指环（350g）**或 **9:30 买跳刀（2250g 直接进包，省去小鸡从泉水送 28 秒）**的往返步行时间 vs 小鸡泉水运送时间。

---

## 任务 2：`F5` / `I5` 小鸡 100% 零伤切线拉野路线校验（基于真实树木网格）

结合 `camp_openings.json` 与 6.83d 地图树木/地形数据，校验小鸡（草鞋 400 MS / 静谧鞋 440 MS）在 `F5 (-416, -3584)` 和 `I5 (1584, -3984)` 的**零回头切线路线 `P(待命) → E(擦边触发 300 索敌) → X(安全脱战终点)`**：
1. 必须满足 4 条硬约束：
   - **不经过中路**（远离 `x < -900`）
   - **不靠近 `I5` 索敌/远程射程**（拉 `F5` 时出口距 `I5 (1584, -3984)` 必须 `> 900` 码）
   - **不靠近河道/中路敌方游走热点**
   - **尽量与泉水同侧（东南/南侧近卫深林）**，确保小鸡拉完撤退或回泉水时绝不 180° 掉头穿回 `F5`！
2. 给出可直接抄进 `kCC[2]` 的精确坐标 `(waitX, waitY, edgeX, edgeY, pullX, pullY)` 和对应 `400 MS / 440 MS` 的精确出发秒数 `departSec`。

---

## 交付要求
- 纯只读分析，不改代码、不启 `war3.exe`。
- 输出写入 `D:\Qt\workspace\War3Analysis\analyses\dota-683d-sideshop-and-courier-tangent.md`，顶部放可直接抄进 C++ 的坐标与商店结论。
