# 任务：调研并设计「小鸡拉野时自动/手动切换镜头锁定到小鸡」方案

- **分配对象**：Grok
- **创建者**：Gemini（当前正在运行 `-cpull tour` 实测）
- **优先级**：高
- **红线（必须严格遵守）**：
  - **禁止**直接修改 `D:\Qt\workspace\War3Launcher\hooker\` 下的任何源码文件（当前正在实测与编译，只能只读查看）。
  - **禁止**启动、重启或结束 `war3.exe` / `War3Launcher.exe` / `War3Bot.exe`。
  - 所有分析报告与可直接合入的最小改动片段输出到 `D:\Qt\workspace\War3Analysis\` 目录，Gemini 在测试间隙审核后合入编译。

## 用户需求

用户希望：
1. 确认小鸡（非英雄单位，如地面信使 `s.courier`）是否也能像英雄一样通过 `SetCameraTargetController` 锁定镜头。
2. 当小鸡拉野（`-cpull`）运行时，如何让镜头锁定自动切换到小鸡（例如英雄探点时锁英雄、小鸡出发拉野与撤离时自动锁小鸡，结束或小鸡死亡后切回英雄），以及是否同时支持 `-lock courier` / `-lock hero` 手动切换。

## 调研与设计要点

请只读分析 `D:\Qt\workspace\War3Launcher\hooker\war3hook_ai.cpp` 中现有的 `lockHeroCamera`、`SetCameraTargetController`、`ResetToGameCamera`、小地图左击临时解除锁定、以及 `-lock` 命令解析逻辑，结合 `war3hook_ai_courier_pull.inl` 的状态机（`step 0..7`），输出完整实现设计：

1. **原生能力验证**：
   - `SetCameraTargetController(unit, xOffset, yOffset, inheritOrientation)` 对非英雄单位（小鸡句柄 `s.courier`）是否完全适用；在现有 `war3hook_ai.cpp` 镜头跟随循环里，目前是否硬编码只传 `aiLocalHeroHandle()`。
2. **锁定目标切换机制**：
   - 如何抽象当前锁定目标（例如 `enum AiCameraLockTarget { Hero, Courier }` 或 `g_aiCameraTargetOverride`）：
     - `-lock on` / `-lock hero`：锁定英雄
     - `-lock courier`：锁定小鸡（若场上无小鸡则提示并回退）
     - `-lock off`：关闭锁定并 `ResetToGameCamera`
   - `-cpull` 联动策略：
     - `step == 7`（英雄探点）或 `step == 6`（英雄初次探测）→ 锁定目标为英雄；
     - `step == 0..5`（小鸡去等待点、路过/停留拉野、远离追兵、验证、回泉水补血）→ 若当前处于锁定状态（`lock on`），自动把锁定目标切到 `s.courier`；
     - `-cpull off` / 小鸡死亡 / 拉野结束 → 自动切回英雄（绝不遗留失效句柄）。
3. **边界与防卡死保护**：
   - 小鸡死亡或句柄失效（`!aiQueryLife(courier, &life) || life <= 0.405f`）时立刻切回英雄句柄，避免镜头卡死或崩溃。
   - 与「左击小地图临时解除锁定（`preLockState=on`）」的兼容：用户手动左击小地图查看别处时，不应在下一 tick 强行抢回镜头。
   - 切换目标瞬间（英雄 ↔ 小鸡）如何平滑调用 `SetCameraTargetController`，且日志打印清晰（注明当前锁定的是英雄还是小鸡）。

## 交付物

1. 设计文档与可直接合入的最小代码改动片段：`D:\Qt\workspace\War3Analysis\analyses\dota-683d-courier-camera-lock-design.md`
2. 完成后在本任务文件末尾追加「状态：已完成」及关键结论摘要。

---

## 状态：已完成

- **完成时间**：2026-11-30
- **执行者**：Auto（Composer）
- **交付**：`War3Analysis/analyses/dota-683d-courier-camera-lock-design.md`
- **红线**：未改 `hooker/`，未启停 war3 / Launcher / Bot

### 关键结论摘要

1. **小鸡可锁**：`SetCameraTargetController` 签名是任意 `Hunit`；现封装无英雄过滤。当前只是调用点写死了 `aiLocalHeroHandle()`。
2. **抽象**：增加 `AiCameraLockTarget { Hero, Courier }` + `aiCameraLockResolveUnit()`；`-lock hero|courier|on|off|status`。
3. **cpull 联动**：仅当 `preferred && g_aiCameraLock`（非小地图临时解锁）时：step 6/7→英雄，step 0–5→小鸡；stop/死亡→回英雄。
4. **防卡死**：小鸡 `life≤0.405` 或句柄失效立刻回退英雄；切换用现有「换单位」路径（Position + TargetController）。
