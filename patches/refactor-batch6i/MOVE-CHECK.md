# Refactor Batch 6i — 搬移核对 (`MOVE-CHECK.md`)

- **基线**：`War3Launcher main@303f902`（`hooker/war3hook_engine.cpp`：4,453 物理行，3,821 非空行，68 个顶层块，288 个 COFF 外部符号）
- **生成脚本**：`tools/split_batch6i.py`（纯函数签名与段落标记锚点定位，零硬编码行号）
- **校验脚本**：`tools/verify_batch6i.py`
- **结论**：行多重集、68/68 顶层块（含匿名命名空间）及 `#ifndef DISABLED_TEST` 整块逐字节等价、68/68 预处理守卫栈、288/288 真实 COFF `dumpbin /symbols` 外部符号、661/661 字符串字面量、UTF-8 无 BOM + CRLF 全部 PASS。

## 1. 拆分前后规模对照

| 文件 | 物理行数（含空行） | 字节数 | 说明 |
|---|---:|---:|---|
| 基线 `hooker/war3hook_engine.cpp` | 4,453 | 175,303 | 拆分前单文件 |
| `hooker/war3hook_engine.cpp`（保留） | 1,221 | 48,687 | Inline Hook 核心 + IAT / 导入表 / 导出表查找 |
| `hooker/war3hook_engine_offsets.cpp`（新建） | 614 | 25,396 | Hook 地址查找（版本偏移与特征码定位，含匿名命名空间） |
| `hooker/war3hook_engine_offsettest.cpp`（新建） | 1,084 | 39,278 | 堆特征扫描与版本偏移自检（`#ifndef DISABLED_TEST` 整块） |
| `hooker/war3hook_engine_battlenet.cpp`（新建） | 696 | 25,686 | 主菜单销毁、战网界面事件分派与 naked 跳板、英雄图标贴图触发 |
| `hooker/war3hook_engine_actions.cpp`（新建） | 858 | 36,579 | 聊天发送、聊天栏分派、命令动作入队、目标点击、选英雄与地图命令 |

## 2. 5 个连续大块锚点映射表

| # | 切片锚点（无硬编码行号） | 目标文件 | 目标行号 | 基线行号 |
|---:|---|---|---|---|
| 1 | `// Inline Hook 核心功能`（含上方 `// ===`） | `war3hook_engine.cpp` | L6–1221 | L6–1221 |
| 2 | `// Hook 地址查找功能`（含上方 `// ===`） | `war3hook_engine_offsets.cpp` | L6–614 | L1222–1830 |
| 3 | `#ifndef DISABLED_TEST` | `war3hook_engine_offsettest.cpp` | L6–1084 | L1831–2909 |
| 4 | `void destroyMainMenuFrame()` | `war3hook_engine_battlenet.cpp` | L6–696 | L2910–3600 |
| 5 | `void chatSendInternal(` | `war3hook_engine_actions.cpp` | L6–858 | L3601–4453 |

## 3. 行多重集差异清单

- **少掉的行（仅 1 行，保留文件第 1 行标题注释按任务书更新）**：
  - `// war3hook_engine.cpp —— Inline Hook 核心、IAT 查找、Hook 地址查找（版本偏移 + 特征码）`
- **多出来的行（共 13 行，均为更新后的保留文件第 1 行标题与 4 个新文件头 2 行注释 + `#include`）**：
  - `// war3hook_engine.cpp —— Inline Hook 核心与 IAT / 导入表 / 导出表查找`（×1）
  - 4 个新文件的首行 `// war3hook_engine_<子系统>.cpp —— ...`（各 ×1）
  - `// 由 war3hook_engine.cpp 按子系统拆分；共享声明见 war3hook_internal.h`（×4）
  - `#include "war3hook_internal.h"`（×4）

## 4. 门禁实跑输出摘要（含真实 COFF `dumpbin /symbols`）

```text
[Gate 6] UTF-8 no-BOM + CRLF PASS (5 files)
[Gate 1] Non-empty lines: baseline=3821 split=3833
         Removed (expected): {'// war3hook_engine.cpp —— Inline Hook 核心、IAT 查找、Hook 地址查找（版本偏移 + 特征码）': 1}
         Extra (expected):   13 lines across 7 unique lines
[Gate 1] PASS
[Gate 2] Top-level blocks (68): 68/68 exact match PASS
         #ifndef DISABLED_TEST (whole block) -> war3hook_engine_offsettest.cpp L6..1084 (base L1831..2909)
[Gate 2] PASS
[Gate 4] Preprocessor guard stacks: 68/68 exact match PASS
[Gate 3] dumpbin External symbols: baseline=288 split=288 missing=0 extra=0
[Gate 3] PASS
[Gate 5] String literals: baseline=661 (460 unique) split=661 PASS
RESULT: PASS
```
