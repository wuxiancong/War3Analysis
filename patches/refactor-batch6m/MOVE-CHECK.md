# Batch 6m 搬移校验报告（`MOVE-CHECK.md`）

- 任务：Gemini Refactor Batch 6m（`M1`：`hooker/war3hook_offsets.cpp` 按子系统拆分为 5 个 `.cpp` 文件）
- 基线：`War3Launcher main@108ca55`
- 校验脚本：`D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\tools\verify_batch6m.py`
- 总体结论：**全部 7 项自动化校验 + MSVC / MinGW / 无 `ENABLE_TEST_HOOKS` 编译 + 干净 `git apply` / 脚本重放均 PASS**

---

## 校验门禁汇总

| 门禁 | 校验项 | 基线 | 拆分后 | 结果 |
|---|---|---:|---:|---|
| Gate 1 | 行多重集（5 个 `.cpp` 合并 vs 基线）+ UTF-8 无 BOM + CRLF | 6,037 行 | 6,053 行（-1 旧标题行，+17 新头注释/`#include`/开头空行） | **PASS** |
| Gate 2 | 段完整度（5 段在各自文件中作为连续块逐字节一致） | 5 段 | 5/5 逐字节一致 | **PASS** |
| Gate 3 | 命名空间作用域 `g_*` 全局定义完整（按 `(name, guard)` 校验） | 1,438 定义（1,433 唯一名） | 1,438 定义（1,433 唯一名），零缺漏、零重复 | **PASS** |
| Gate 4 | `dumpbin /symbols` 非 COMDAT 外部定义符号（开 `ENABLE_TEST_HOOKS`，`/GL-`） | 1,243 | 1,243 并集（`dup=0`、`missing=0`、`extra=0`） | **PASS** |
| Gate 5 | 逐行预处理守卫栈 | 6,037 行 | 6,037/6,037 行完全一致 | **PASS** |
| Gate 6 | 字符串字面量多重集 | 1,600（1,053 unique） | 1,600（1,053 unique），零差异 | **PASS** |
| Gate 7 | 静态初始化顺序 (a)(b) 核验 | 263 唯一被搬全局 | (a) `cross_g_refs=0`；(b) `other_hooker_ns_refs=0` | **PASS** |

---

## 5 段搬移对照表

| 段 | 目标文件 | 基线行号 | 目标行号 | 段行数（目标总行数） | 命名空间 `g_*` 定义数 | 切口 `#if` / `{}` / `()` 深度 |
|---|---|---:|---:|---:|---:|---|
| `core` | `hooker/war3hook_offsets.cpp`（保留） | L1..1677 | L1..1677 | 1,677（1,677） | 1,173 | 0 / 0 / 0 |
| `ui` | `hooker/war3hook_offsets_ui.cpp` | L1678..3021 | L5..1348 | 1,344（1,348） | 117 | 0 / 0 / 0 |
| `game` | `hooker/war3hook_offsets_game.cpp` | L3022..4428 | L5..1411 | 1,407（1,411） | 93 | 0 / 0 / 0 |
| `net` | `hooker/war3hook_offsets_net.cpp` | L4429..5250 | L5..826 | 822（826） | 55 | 0 / 0 / 0 |
| `dump` | `hooker/war3hook_offsets_dump.cpp` | L5251..6037 | L5..791 | 787（791） | 0（`dumpAllOffsetsForTest()`） | 0 / 0 / 0 |
| **合计** | **5 个 `.cpp`** | **6,037** | — | **6,037（6,053）** | **1,438（1,433 唯一名）** | **全部顶层切分** |

> [!NOTE]
> 1,438 个定义对应 1,433 个唯一 `g_*` 标识符，差值 5 源于基线既有 5 组 `#ifdef ... #else ... #endif` 互斥条件编译分支（`g_currentBytesForCallGameLoadingProgressValue`、`g_originalBytesForCallGameLoadingProgressValue`、`g_currentBytesForCallGameNetEventBroadcasting`、`g_offsetsForGameLoadingProgressValue`、`g_signForGameLoadingProgressValue`），每组的两条分支均完整保留在原所属文件与原条件编译块内。

---

## Gate 7 初始化顺序详细结果

- **(a) 被搬全局初始化式自包含性**：扫描 `war3hook_offsets_ui.cpp`、`war3hook_offsets_game.cpp`、`war3hook_offsets_net.cpp` 中全部 265 处（263 个唯一名）被搬全局变量定义（含 2 个 lambda 初始化的 `g_signForGameModifyInputKeyCodes_` 与 `g_signForGameNetEventCheckMapSize`），初始化表达式中对其他 `g_*` 全局变量的引用数为 **0**。
- **(b) 其他 `hooker/*.cpp` 命名空间作用域依赖**：扫描 `hooker/` 下其余全部 `.cpp`（含保留的 `war3hook_offsets.cpp`），大括号深度 0 处（排除 `extern` 前向声明）对上述 263 个被搬 `g_*` 的引用数为 **0**。
