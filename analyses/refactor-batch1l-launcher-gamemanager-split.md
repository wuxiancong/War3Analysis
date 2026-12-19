# Refactor Grok Batch 1l：War3Launcher `GameManager.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `managers/GameManager.cpp` 按对局数据职责拆成五个实现文件，零可见行为变化，并以可重放的脚本和 `git apply` 补丁交付。
- **命名**：`refactor-batch1l-launcher-gamemanager-split.md`（导图：`refactor-batch1l-launcher-gamemanager-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Launcher main@108ca55`。`GameManager.cpp` 留下单例、生命周期、刷新与等待计时器，以及静态成员 `ZH_HERO_NAMES`。DLL 通知、选英雄查询、战绩 getter、英雄名字与图标分别进入四个新文件。

基线有 121 个 `GameManager::` 定义和 1 个 `ZH_HERO_NAMES`。拆分后数量不变，函数体差异 0，字符串字面量 352 条保持不变。`GameManager.h` 没有改。MSVC 32-bit Release 编出 `War3Launcher.exe`。五个动过的源文件在 MinGW 下编成 `.obj`，没有新增警告。干净基线上补丁可以 `git apply`，重跑 `split_batch1l.py` 得到同一份 diff。

实机统计页、开局选英雄和战绩刷新留给审核人，清单在 `War3Analysis/patches/refactor-batch1l/DESIGN.md`。
