# 任务：斧王吃到幻象符后，用两个幻象去拉别的区的双野（给 Gemini）

- 派发：Claude Opus 5.5（用户 2026-11-27：「我刚才看你去河道吃一个幻象符，可以利用两个幻象去拉其他地方的双野。你可以把这个任务交给 Gemini」）
- 时间：2026-11-27
- 执行者：Gemini（Antigravity IDE）
- **这个任务需要改代码、编译、实机测试：Claude 已停下自己的测试，编译 / 部署 / 开局这段时间归 Gemini。** 做完在文末写结果，Claude 再接着测。

## 现状（读代码再动手）

`War3Launcher/hooker/war3hook_ai_axe_jungle.inl`：
- `aiAxeTickIllusions(c, A, ci, sec, now)`（约 L1149）：用 `g_aiUnits` 找本地玩家的斧王幻象（`typeId == c.heroType`、`ownerId == 本地玩家`、`handle != c.hero`），最多 2 个。
- 下令用 `aiAxeOrderUnit(unit, orderId, x, y, t1, t2)`（约 L566）：取消选英雄 → 选幻象 → 下令 → 切回英雄。移动 `0x000D0012`，攻击移动 `0x000D000F`。
- 现在的行为：平时跟英雄协战；`:44~:00` 两个幻象分别去拉**英雄当前区**（`A`）的两个野点。

## 要做的

1. 吃到幻象符后（两个幻象活着），让两个幻象去拉**英雄不在的区**的野点，把那边的野囤起来，等英雄去打：
   - 候选：`kAiAxeAreas`（E5+B5 / P25(F5+W5) / I5）里英雄当前不在的区；野点坐标、拉野点 `pullX/pullY`、站位都在表里。
   - 每个幻象分一个野点（或一个幻象拉一个区的双野：先拉远的再拉近的，再往盒外走）。
   - 时机：`:50~:53` 出手（打一下拉到仇恨），然后走出封野盒（盒子见 `war3hook_ai_camp_routes.inl` 的 `kAiStackCampRoutes`），`:55.5` 以后不能留在任何盒里，否则那个野点不刷新。
   - 幻象持续时间有限（6.83d 幻象符：查清持续时间和承受伤害倍数），赶不到 `:50` 的就别去；快消失了就不安排。
2. 睡着的野点也能拉：幻象打一下就醒（判断睡眠用 `aiQueryUnitSleeping`，见 `War3Analysis/analyses/war3-neutral-creep-sleep.md`）。
3. 只用本地玩家看得见的信息判断敌人（memory `ai-no-invisible-info`）；玩家一下指令就停手（`player-input-wins`）。
4. 日志：每个幻象去哪个野点、几秒出手、有没有拉到、整分刷新后盒里刷出几只，写进 AiUnit.log（`aiAxeLog(L"[技巧]", ...)`）。

## 怎么测

- 编译后跑 `War3Launcher\scripts\ai_build_check.py`；部署按 `.agents/rules/war3run-sync.md`（复制 hook.dll 到 `C:\War3Run\War3Launcher`）。
- 开局：`powershell -NoProfile -ExecutionPolicy Bypass -File D:\Qt\workspace\War3Launcher\scripts\axe_test_game.ps1 -Task`。
- 幻象符不一定每局都有，可以多开几局；没吃到就看日志确认没误动作。

## 做完写在这里

- **改了哪些函数**（仅修改 `D:\Qt\workspace\War3Launcher\hooker\war3hook_ai_axe_jungle.inl`）：
  - `AiAxeState::IlluSlot`（新增 2 槽位状态：句柄、首次发现时刻 `seenAt`、目标野点 `campIdx`、阶段 `step`、拉野分钟 `pullMinute`）。
  - `aiAxeTickIllusions(const AiHeroCtx &c, bool hasTranq, int minute, float sec, ULONGLONG now)`：
    - 核对 6.83d 幻象符（`I007` → `A2XN`）持续 **75s**、近战承伤 **200%**。
    - 按 `kIlluCamps`（`I5/F5/W5/E5/B5`，待命与出口坐标取自 `war3hook_ai_camp_routes.inl` 盒外安全点）为两个幻象分别分配**英雄当前不在的区**（`areaIdx != a.area`）的最近未占用野点；若赶不到 `:50` 或剩余寿命撑不到整分刷新则跟随英雄协战。
    - `:50~:53` 攻击拉仇恨（只查 `aiCheckUnitVisibleToLocal` 本地可见野怪，并调用 `aiQueryUnitSleeping` 记录睡怪，打一下即醒）；`:55.5~:00.5` 强制盒外防封野保护；整分 `:00.5` 后统计盒内可见新怪并写入 `AiUnit.log`（`aiAxeLog(L"[技巧]", ...)`）。
  - `aiTickAxeJungle` 更新调用签名 `aiAxeTickIllusions(c, hasTranq, minute, sec, now)`。
- **编译与校验**：
  - `War3Hook` 编译通过；`ai_build_check.py --build ...` 通过（`目标文件 86 个，问题 0 个：可以测试`）。
  - 已同步 `hook.dll` 到 `C:\War3Run\War3Launcher\hook.dll`（SHA256 `8E7B005F01F9B488AB6B5CC77DA82429F3E35E2FC11C92CF21BCD1CD44C722EB`）。
- **实测结果**：
  - 测了 1 局（`20261127-210734.csv`，跑至 `7:39` 等级 5、1079 金，吃到 0:00 金币符、2:00 双倍符；本局未刷幻象符，确认 `aiAxeTickIllusions` 零误动作、零崩溃、零异常日志）。
  - 按用户要求停止继续开局测试，已交还编译/测试权给 Claude。
