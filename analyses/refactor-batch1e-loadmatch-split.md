# Refactor Grok Batch 1e：War3Bot `MatchStatsProvider::loadMatch` 拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `loadMatch` 按阶段拆到 `matchstatsprovider_load.cpp`，用同一批档案的规范化 JSON 证明输出不变，并以可 `git apply` 的补丁交付。
- **命名**：`refactor-batch1e-loadmatch-split.md`（导图：`refactor-batch1e-loadmatch-split-mindmap.md`）
- **分析时间**：2026-12-17

## 结论

基线 `War3Bot main@3a3f813`。`loadMatch` 仍留在 `src/matchstatsprovider.cpp`，只做读档和按段调用。跨阶段状态在 `LoadMatchState`。P1 到 P7、主循环的动作分支、原来的 lambda 都在 `src/matchstatsprovider_load.cpp`。

K0 对 100 个样本比较：P1、P2、P3、P4–P7 每一步都是 100 个文件与基线相同。原函数字符串字面量 953 条，拆分后仍是 953 条。MSVC 32-bit Release 编整个 War3Bot，0 error，没有 `warning C`。干净基线上 `git apply --check` 和 `git apply` 都成功，应用结果与工作树逐字节相同。

`CMakeLists.txt` 的 `GLOB_RECURSE src/*.cpp` 会收进新文件，产品构建脚本没有改。实机战绩页和 `Test-*.ps1` 留给审核人，清单在 `War3Analysis/patches/refactor-batch1e/DESIGN.md`。
