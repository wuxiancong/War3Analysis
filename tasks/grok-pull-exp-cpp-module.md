# Grok 任务单：实现零依赖 C++ 拉野经验在线学习模块（`war3hook_ai_pull_exp.inl`）

- **分配时间**：2026-12-09
- **目标**：把你在 [grok-pull-experience-schema.md](grok-pull-experience-schema.md) 中设计的 EMA 聚合统计、风险惩罚与在线选路接口，落地为一个**零第三方依赖、纯 C++17、MSVC/MinGW 双兼容**的独立头文件 `D:\Qt\workspace\War3Launcher\hooker\war3hook_ai_pull_exp.inl`，供正式版 `hook.dll` 直接 `#include` 使用。
- **隔离边界（避免冲突）**：
  - **不要修改** `war3hook_ai_jungle_axe.inl`、`war3hook_ai_jungle_common.inl`、`war3hook_ai.cpp`（Gemini 正在实测与接入）；
  - 本次只新建 `hooker/war3hook_ai_pull_exp.inl` 和独立单元测试脚本/程序，验证通过后由 Gemini 统一接入调用点。

## 功能要求
1. **数据结构与接口**（严格沿用 `grok-pull-experience-schema.md`）：
   - `AiPullExpObs`（观测输入：含 `mapVer`, `ruleVer`, `hero`, `camp`, `who`, `outcome`, `hitSec`, `dir`, `startX/Y`, `exitX/Y`, `waves`, `creepMask`, `skillMask`, `heroDie`, `courierDie`, `path`）
   - `AiPullExpAdvice`（在线建议输出：`hitSec`, `exitX`, `exitY`, `utility`, `risk`, `n`, `path[512]`）
   - 四个核心函数（全部 `static` + 内部 `std::mutex` 线程安全）：
     - `aiPullExpLoad(const std::wstring &filePath)`：启动时从聚合快照文件加载已有经验（文件不存在时静默初始化为空表）；
     - `aiPullExpRecord(const AiPullExpObs &obs, const std::wstring &filePath)`：在线按 `alpha = 0.15` 更新内存聚合表（`old_dead` 不计入失败 EMA，仅 `ok` 更新 `hitSec/exitX/exitY/path`），并原子覆盖写盘（写 `.tmp` 再 `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)`，防止崩溃写坏，文件体积永远受控在几十 KB 内）；
     - `aiPullExpQuery(const char *mapVer, const char *ruleVer, const char *hero, const char *camp, int who, const char *dir, uint16_t creepMask, uint8_t skillMask, AiPullExpAdvice *out)`：按 3 级回退查找（全中 → 放宽 `skillMask` → 放宽 `dir`），过滤 `n >= 3 && risk < 0.55f`，返回 `utility = ema_ok - 0.50f * risk - 0.15f * ema_hero_die` 最高的一条建议；
     - `aiPullExpReset()`：清内存表（测试用）。
2. **持久化格式**：
   - 使用简洁、人类可读的定列文本/TSV 快照文件（如 `pull_exp_agg.tsv`，带版本号表头 `# ai_pull_exp v1`），无需引入 SQLite/JSON 外部库即可在 `War3Hook` 纯 Win32 DLL 中零成本编入；且 `scripts/pull_exp_analyze.py` 可直接读取。
3. **独立单元测试**：
   - 写一个轻量测试（如 `D:\Qt\workspace\War3Analysis\scripts\test_pull_exp_module.cpp` + 编译运行验证），覆盖：
     - 首次插入与多次 `ok`/`fail`/`old_dead` 的 EMA 与 `risk_score` 数值校验；
     - 伴随 `heroDie=1` 触发高风险过滤（`risk >= 0.55` 不被选中）；
     - 3 级回退查询顺序验证；
     - 写盘 → 清内存 → 重新加载的持久化一致性验证。

## 验收标准
- `war3hook_ai_pull_exp.inl` 满足 `.agents/rules/compiler-compatibility.md`（MSVC 32-bit 与 MinGW 均无警告无报错）；
- 单元测试编译运行全部 PASS；
- 不触碰正在实测的 `war3hook_ai_jungle_axe.inl` 与运行中的 `hook.dll`。
