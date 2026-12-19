# Batch 6l 重构分析：`War3Launcher/hooker/war3hook_proto_w3gs.cpp` 按包号拆分

- **模型**：Gemini 4 Neon
- **目的**：记录 Gemini Refactor Batch 6l（`L1`）将 `hooker/war3hook_proto_w3gs.cpp`（2,118 行）按 W3GS（`0xF7`）协议包号区间拆分为 3 个 `.cpp` + 1 个内部头文件 `hooker/war3hook_internal_w3gs.h` 的结构分析与全套校验结果。
- **命名**：`refactor-batch6l-hook-proto-w3gs-split.md`（配套导图：`refactor-batch6l-hook-proto-w3gs-split-mindmap.md`）
- **时间**：2026-12-18
- **基线**：`War3Launcher main@2b5bc73`

---

## 1. 背景与现状分析

`War3Launcher/hooker/war3hook_proto_w3gs.cpp`（2,118 行）负责 W3GS（`0xF7`）游戏协议全部 62 组消息包的逐字段日志解析，与 Batch 6k 的 `war3hook_proto_bncs.cpp` 同构：

- 全文件被外层 `#ifdef ENABLED_LOG`（第 5 行）与 `#endif`（第 2118 行）包住；
- 包含 **62** 个按包号升序排列的 `static void logW3GS_0xNN_*` 函数（全仓库仅本文件引用），其中 4 个合并函数处理 fallthrough 区间（`0x12..0x13`、`0x15..0x1B`、`0x1D..0x1E`、`0x1F..0x20`）；
- 文件末尾为 `std::string logW3GSPacketDetails(...)` 分派器（71 个 `case` 标签、62 次函数调用），在 `war3hook.h` 声明并由 `war3hook_proto.cpp` 调用；
- 无任何文件级 `static` 状态变量、匿名命名空间或内部 `#if`。

## 2. 拆分结构

| 文件 | 包号区间 | 函数数 | 行数 | 链接性 |
|---|---|---:|---:|---|
| `hooker/war3hook_proto_w3gs.cpp` | `0x01..0x0B` + 分派器 | 11 + 1 | 591 | 11 保持 `static`，分派器外部 |
| `hooker/war3hook_proto_w3gs_game.cpp` | `0x0C..0x2E` | 26 | 813 | 去掉 `static`（跨 TU 调用） |
| `hooker/war3hook_proto_w3gs_net.cpp` | `0x2F..0x48` | 25 | 729 | 去掉 `static` |
| `hooker/war3hook_internal_w3gs.h` | 声明头（`#ifdef ENABLED_LOG`） | 51 声明 | 63 | 仅 3 个 W3GS `.cpp` 包含 |

## 3. 自动化工具与 6 项门禁校验

交付物位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6l\`：

- **生成脚本**：`tools/split_batch6l.py`（纯函数名锚点切分，无硬编码行号；自动从函数定义行派生 `war3hook_internal_w3gs.h` 的 51 条声明；重放输出与交付补丁 `L1-hook-proto-w3gs-split.diff` SHA-256 逐字节一致）。
- **校验脚本**：`tools/verify_batch6l.py` 全部 6 项门禁 PASS：
  1. 非空行多重集：`1,841 → 1,854`（-52 / +65，全部在白名单内）。
  2. 函数完整度：62 个 `logW3GS_*` + 1 个分派器逐字节无损（仅 51 个搬移函数去 `static`），71 个 `case` / 62 次调用唯一命中。
  3. COFF 外部符号（`dumpbin /symbols`，`/GL-`）：`39 → 90`，`missing=0`，`extra=51`（`game` 26/26 + `net` 25/25），保留文件 `UNDEF` 引用 51/51 一一对应。
  4. 预处理守卫栈：63/63 完全一致（全在 `ENABLED_LOG` 内）。
  5. 字符串字面量多重集：`295`（`214` unique）零差异。
  6. 编码与换行：3 `.cpp` + 1 `.h` 全部 UTF-8 无 BOM + CRLF。

## 4. 构建与补丁兼容性

- **补丁生成环境**：`core.autocrlf=true`，导出 LF diff（128,910 字节，`crlf=0`）；干净 `2b5bc73` 基线上 `git apply --check`、`git apply --cached --check`、`git apply` 全部返回 0。
- **编译校验**：
  - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`）全量编过 `War3Launcher` + `War3Hook` + `War3Load` + `War3Tester`，0 error、0 新增警告；
  - 禁用 `ENABLED_LOG` 单编 3 个 `.cpp` 通过，0 error、0 warning；
  - MinGW 32-bit Release 全量编过 `War3Hook` 目标。
