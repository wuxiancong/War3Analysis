# Batch 6m 重构分析：`War3Launcher/hooker/war3hook_offsets.cpp` 按子系统拆分

- **模型**：Gemini 4 Neon
- **目的**：记录 Gemini Refactor Batch 6m（`M1`）将 `hooker/war3hook_offsets.cpp`（6,037 行）按子系统拆分为 5 个 `.cpp` 文件的结构分析、SIOF 初始化顺序核验与全套自动化校验结果。
- **命名**：`refactor-batch6m-hook-offsets-split.md`（配套导图：`refactor-batch6m-hook-offsets-split-mindmap.md`）
- **时间**：2026-12-18
- **基线**：`War3Launcher main@d904e68`

---

## 1. 背景与现状分析

`War3Launcher/hooker/war3hook_offsets.cpp`（6,037 行）是 `War3Hook` 中体量最大的非 AI 源文件，集中存放了运行时状态与原始函数指针、11 个版本的偏移表与特征码表，以及 `ENABLE_TEST_HOOKS` 下的 `dumpAllOffsetsForTest()`。

与前两批（6k/6l 搬函数）不同，本批搬移对象是**全局变量定义**：
- 全部全局（含 `const` 表）已在 `hooker/war3hook_internal_offsets.h` 中 `extern` 声明，跨 `.cpp` 搬移不改变链接性，**无需新增头文件**；
- 文件内无 `static` 与匿名命名空间；
- 经自动化核验，被搬 263 个唯一全局变量的初始化式零引用其他 `g_*`，且其他 `hooker/*.cpp` 在命名空间作用域零引用这些被搬表，无跨 TU 静态初始化顺序（SIOF）风险。

## 2. 拆分结构

| 文件 | 基线行区间 | 拆分后行数 | 命名空间 `g_*` 定义数 | 内容摘要 |
|---|---|---:|---:|---|
| `hooker/war3hook_offsets.cpp`（保留） | L1..1677 | 1,677 | 1,173 | 运行时偏移/状态/句柄/字节码/Trampoline/原始函数指针 |
| `hooker/war3hook_offsets_ui.cpp` | L1678..3021 | 1,348 | 117 | 主菜单/战网大厅/登录/聊天/镜头/自定义游戏列表偏移表 |
| `hooker/war3hook_offsets_game.cpp` | L3022..4428 | 1,411 | 93 | 房间与局内事件/JASS/提示/单位与小地图/渲染钩子偏移表 |
| `hooker/war3hook_offsets_net.cpp` | L4429..5250 | 826 | 55 | 地图与帧率限制/网络路由与建房/Ws2_32/服务器白名单 |
| `hooker/war3hook_offsets_dump.cpp` | L5251..6037 | 791 | 0 | `#ifdef ENABLE_TEST_HOOKS` 整块（`dumpAllOffsetsForTest()`） |

## 3. 自动化工具与 7 项门禁校验

交付物位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6m\`：

- **生成脚本**：`tools/split_batch6m.py`（纯唯一锚点切分 + 切口 `#if`/括号深度校验；重放 diff 与交付补丁 `M1-hook-offsets-split.diff` SHA-256 逐字节一致）。
- **校验脚本**：`tools/verify_batch6m.py` 全部 7 项门禁 PASS：
  1. 行多重集：`6,037 → 6,053`（-1 旧标题行，+17 新头注释/`#include`/开头空行）+ UTF-8 无 BOM + CRLF；
  2. 段完整度：5/5 连续段逐字节一致；
  3. 命名空间 `g_*` 定义：1,438 定义（1,433 唯一名）全部一一对应；
  4. COFF 外部定义符号（`dumpbin /symbols`，`/GL-`，开 `ENABLE_TEST_HOOKS`）：非 COMDAT 符号基线 1,243 == 5 个 obj 并集 1,243，`dup=0`、`missing=0`、`extra=0`；
  5. 预处理守卫栈：6,037/6,037 行完全一致；
  6. 字符串字面量多重集：1,600（1,053 unique）零差异；
  7. 初始化顺序 (a)(b)：`cross_g_refs=0`、`other_hooker_ns_refs=0`。

## 4. 构建与补丁兼容性

- **补丁生成环境**：`core.autocrlf=true`，导出 LF diff（445,088 字节，`crlf=0`）；干净 `d904e68` 基线上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0。
- **编译校验**：
  - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`）全量编过 `War3Launcher` + `War3Hook` + `War3Load` + `War3Tester`，0 error、0 新增警告；
  - 不定义 `ENABLE_TEST_HOOKS` 单编 5 个 `.cpp` 通过，0 error、0 warning；
  - MinGW 32-bit Release 全量编过 `War3Hook` 目标。
