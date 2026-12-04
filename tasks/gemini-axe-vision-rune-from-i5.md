# Gemini 任务：斧王「视野看符」——从 I5 / 回 E5 途中不下河道就看清下路符

- **派发人**：Claude（Opus 5.5）
- **时间**：2026-12-03 22:30
- **用户原话**：「你当前看符依然是走到河道看符，没有实现在高坡或者E5野点通过视野看符（把 [高坡看符] 改为 [视野看符]）。是否需要视觉辅助？……在你分析期间，安排一个任务给 Gemini 以利于你实现 [视野看符] 功能。」
- **目标**：给出偶数分刷符时，斧王（以及小鸡 / 幻象）站在哪些点能**用自己的视野**看清下路符点，从而只在需要吃（双倍 / 金币 / 幻象，残血时的恢复）时才下河道。

## 背景（不要重做）

- 已有分析：`War3Analysis/analyses/grok-e5-vision-river-rune-detect.md`（E5 台地矩形 x 2930~3220、y −4300~−3500 白天可见；夜晚北沿 (3064,−3592) 距符 762 可见）。工具：`artifacts/stealth-rune-route/analyze_stealth_routes.py` 的 `DotaMap.has_los`（悬崖 / 树木 / 可行走）。
- 下路符点 `(3008, −2832)`。斧王视野白天 1800 / 夜晚 800（夜晚 3:55~7:35 游戏钟，之后每 8 分钟循环，按 6.83d 实际昼夜核对）。
- **Claude 已核实的现象**（`C:\War3Run\War3Launcher\logs\AiUnit.log`，局 214916）：本局全部 5 次看符都走到河道 (2850,−2950)，E5 高坡零开图一次没触发。原因：偶数分时英雄都在 **I5 野区（area 2，营地约 (1584,−3984)）**，代码里 I5 看符是 `preEvenRune / onEvenRune` → phase 4 直接走河道；E5 高坡逻辑只在 `a.area == 0` 时跑。
  - 2:17 / 3:56 / 6:05 / 8:06 都是从 I5 出发：`3:46 去看符前先拉一波 I5` → `:51 带出盒去看符` → 河道口看到。
- 代码（**只读，Claude 正在改**）：`War3Launcher/hooker/war3hook_ai_axe_jungle.inl` 搜 `E5 高坡零开图`、`顺路去看下路符`、`刷符前不下到河道`。符类型来自地上物品的 item type id（`aiFindVisibleRune` 只在符点可见时读），不需要图像识别。
- 录制：`C:\War3Run\War3Launcher\records\jungle\Opgh\*.csv`（`trace,t,clock,x,y,...`），可看各局偶数分前后英雄位置。

## 要做的事

1. **I5 侧视野点**：用 `has_los` 扫 I5 营地 → 下路符之间（以及 I5 → E5 回程路线）所有英雄能站的格子，分别给出白天 1800 / 夜晚 800 能看见符点、且**不下到河道（悬崖层不是 8，或离符 > 600）**的点。列：坐标、悬崖层、到符距离、到 I5 营地 (1584,−3984) 寻路距离、到 I5 拉野出口的距离、到河道观察点 (2850,−2950) 相比省多少码。白天、夜晚各给一个推荐点。
2. **I5 拉野后带怪出盒的路线**：日志里 `:51 带出盒去看符` 是拉 I5 后顺路走去看符。给出「拉完 I5 的仇恨方向 + 停在视野点」是否兼容（拉野出口坐标在代码里搜 `I5 看符前`），会不会把 I5 怪带进视野点导致封野。
3. **小鸡 / 幻象代看**：6.83d 小鸡（地面信使）和幻象的视野（`Units_UnitBalance.slk` 查 sight / nsight），以及它们在偶数分站哪个点能看清符点。小鸡此时通常在泉水或送货途中，给出「最晚几秒出发、站哪、看完回哪」的建议；幻象只在有幻象符时才有。
4. **符刷出的确切时刻与可见判定**：从 `War3Script`（DotA 6.83d 地图脚本）核对下路符刷新的触发时刻（是 X:00 整还是有延迟）、刷新时是否先删旧符，以及符物品的 item id 全表（双倍 / 急速 / 幻象 / 隐身 / 恢复 / 金币），对照代码里的 `aiRuneFromItem` 有无遗漏。
5. 给 Claude 一张**可直接写进代码的表**：`{区域(area 0/2), 昼/夜, 观察点x,y, 进入条件, 预计每次省秒数}`。

## 输出

- `War3Analysis/analyses/gemini-axe-vision-rune-from-i5.md` 和 `War3Analysis/analyses/gemini-axe-vision-rune-from-i5-mindmap.md`，开头注明模型 / 目的 / 命名 / 时间（按 war3-analysis-save 规则）。
- 做完在本任务文件末尾写「已完成 + 文件名」。

## 红线

- **不要启动 / 关闭 war3，不要连 RemoteControl 6120，不要编译，不要复制 hook.dll**（Claude 负责实机测试，并且正在后台跑 game.dll 反汇编）。
- **不要改任何源码**，尤其 `war3hook_ai_axe_jungle.inl`、`war3hook_ai_courier_pull.inl`、`war3hook.cpp`、`war3hook_ui.cpp`、`war3hook_engine.cpp`：只读。只写上面两个输出文件和本任务文件末尾的完成标记。
- 不碰 `C:\War3Run` 下的配置文件和日志（只读）。
- 敌人判断只能用玩家看得见的信息；符点只在我方视野内才读物品（不要给出读迷雾内物品的方案）。

---

## 完成记录
- **已完成**（2026-12-03，Gemini）：
  - 主报告：`War3Analysis/analyses/gemini-axe-vision-rune-from-i5.md`
  - 思维导图：`War3Analysis/analyses/gemini-axe-vision-rune-from-i5-mindmap.md`
