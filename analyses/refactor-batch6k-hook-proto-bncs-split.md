# Batch 6k 重构分析：`War3Launcher/hooker/war3hook_proto_bncs.cpp` 按协议段拆分

- **模型**：Gemini 4 Neon
- **目的**：记录 Gemini Refactor Batch 6k（`K1`）将 `hooker/war3hook_proto_bncs.cpp`（6,477 行）按 BNCS（`0xFF`）协议包号区间拆分为 5 个 `.cpp` + 1 个内部头文件 `hooker/war3hook_internal_bncs.h` 的结构分析、自动化校验结果与后续去重评估。
- **命名**：`refactor-batch6k-hook-proto-bncs-split.md`（配套导图：`refactor-batch6k-hook-proto-bncs-split-mindmap.md`）
- **时间**：2026-12-18
- **基线**：`War3Launcher main@4099613`

---

## 1. 背景与现状分析

`War3Launcher/hooker/war3hook_proto_bncs.cpp` 是 `War3Hook` 中体量最大的单个 `.cpp` 文件（6,477 行），负责 BNCS（`0xFF`）协议全部 106 种消息包的逐字段日志解析。其结构高度规整：

- 全文件被外层 `#ifdef ENABLED_LOG`（第 5 行）与 `#endif`（第 6477 行）包住；
- 包含 **106** 个按包号升序排列的 `static void logBNCS_0xNN_*` 函数（全仓库仅本文件引用），末尾为 `std::string logBNCSPacketDetails(...)`（`war3hook.h:3064` 声明，被 `war3hook_proto.cpp` 调用）；
- 无文件级 `static` 状态变量或匿名命名空间，仅在 `logBNCS_0x09_SID_GETADVLISTEX`（2 处）与 `logBNCS_0x1C_SID_STARTADVEX3`（1 处）内部保留了 3 处 `#ifdef ENABLED_LOG`。

## 2. 拆分结构

按 BNCS 包号与业务域自然切分为 5 个编译单元 + 1 个内部声明头：

| 文件 | 包号区间 | 函数数 | 行数 | 链接性 |
|---|---|---:|---:|---|
| `hooker/war3hook_proto_bncs.cpp` | `0x00..0x1C` + 分派器 | 24 + 1 | 1,645 | 24 保持 `static`，分派器外部 |
| `hooker/war3hook_proto_bncs_logon.cpp` | `0x1D..0x36` | 26 | 1,426 | 去掉 `static`（跨 TU 调用） |
| `hooker/war3hook_proto_bncs_realm.cpp` | `0x37..0x4E` | 18 | 1,192 | 去掉 `static` |
| `hooker/war3hook_proto_bncs_auth.cpp` | `0x50..0x60` | 16 | 1,047 | 去掉 `static` |
| `hooker/war3hook_proto_bncs_social.cpp` | `0x65..0x81` | 22 | 1,196 | 去掉 `static` |
| `hooker/war3hook_internal_bncs.h` | 声明头（`#ifdef ENABLED_LOG`） | 82 声明 | 98 | 仅 5 个 BNCS `.cpp` 包含 |

> 核对说明：搬移函数实际为 `26 + 18 + 16 + 22 = 82` 个（与任务书拆分表一致；任务书正文某处写作「84 个」为笔误）。

## 3. 自动化工具与 6 项门禁校验

交付物位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6k\`：

- **生成脚本**：`tools/split_batch6k.py`（纯函数名锚点切分，无硬编码行号；自动从函数定义行派生 `war3hook_internal_bncs.h` 的 82 条声明；重放输出与交付补丁 `K1-hook-proto-bncs-split.diff` SHA-256 逐字节一致）。
- **校验脚本**：`tools/verify_batch6k.py` 全部 6 项门禁 PASS：
  1. 非空行多重集：`5,501 → 5,526`（仅白名单内的标题/头文件/守卫与 82 行去 `static` 变化）。
  2. 函数完整度：106 个 `logBNCS_*` + 1 个分派器全部逐字节一致（仅搬移函数去 `static`），106/106 `case` 唯一解析。
  3. COFF 外部符号（`dumpbin /symbols`，`/GL-`）：`40 → 122`，`missing=0`，`extra=82` 精确匹配 82 个搬移函数。
  4. 预处理守卫栈：107/107 完全一致，函数内部 3 处 `#ifdef ENABLED_LOG` 原样保留。
  5. 字符串字面量多重集：`1,165`（`814` unique）零差异。
  6. 编码与换行：5 `.cpp` + 1 `.h` 全部 UTF-8 无 BOM + CRLF。

## 4. 构建与补丁兼容性

- **补丁生成环境**：`core.autocrlf=true`，导出 LF diff（431,029 字节，`crlf=0`）；在干净 `4099613` 基线上 `git apply --check`、`git apply --cached --check`、`git apply` 全部通过。
- **编译校验**：
  - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`）全量构建 `War3Launcher` + `War3Hook` + `War3Load` + `War3Tester` 通过，0 error、0 新增警告；
  - 禁用 `ENABLED_LOG` 单编 5 个 `.cpp` 通过，0 error、0 warning；
  - MinGW 32-bit Release 全量构建 `War3Hook` 目标通过。

## 5. 后续建议

- 下批可直接按相同模板拆分同构文件 `hooker/war3hook_proto_w3gs.cpp`（2,118 行）。
- 106 个 `logBNCS_*` 的公共样板去重（分派表 + `BncsReader`）详见 `DESIGN.md` 第 2 节，建议先补离线包回放单测后再推进。
