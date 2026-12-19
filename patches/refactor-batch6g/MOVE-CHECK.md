# Refactor Batch 6g — 搬移核对 (`MOVE-CHECK.md`)

- **基线**：`War3Launcher main@7eb7b1b`（`hooker/war3hook_process.cpp`：5,112 物理行，4,383 非空行，156 个顶层函数块，175 个 COFF 外部符号）
- **生成脚本**：`tools/split_batch6g.py`（纯锚点定位，零硬编码行号）
- **校验脚本**：`tools/verify_batch6g.py`
- **结论**：行多重集、156/156 函数块逐字节等价、156/156 预处理守卫栈、175/175 真实 COFF `dumpbin /symbols` 外部符号、1,012/1,012 字符串字面量、UTF-8 无 BOM + CRLF 全部 PASS。

## 1. 拆分前后规模对照

| 文件 | 物理行数（含空行） | 字节数 | 说明 |
|---|---:|---:|---|
| 基线 `hooker/war3hook_process.cpp` | 5,112 | 195,599 | 拆分前单文件 |
| `hooker/war3hook_process.cpp`（保留） | 799 | 32,499 | 内存管理、Ix86ver1（含 naked 跳板）、进程与模块管理 |
| `hooker/war3hook_process_commands.cpp`（新建） | 1,206 | 52,118 | 聊天命令（`/host` `/unhost` `/latency` `/minimap`、`-buy`、`-move`、`-shop`、`-random`、黑名单与指令判断；含全部 25 个 `static`） |
| `hooker/war3hook_process_hero.cpp`（新建） | 1,239 | 47,167 | Native 调用栈、JASS 标签、英雄/队伍/NM/CM 判定、选人命令与游戏模式同步 |
| `hooker/war3hook_process_room.cpp`（新建） | 974 | 35,941 | 房间状态、列表框查找、`DISABLED_FAST` 房间状态日志、地图/主机命令与加房输入框 |
| `hooker/war3hook_process_util.cpp`（新建） | 491 | 15,280 | 字符串编码转换、安全读写、内存探测与 `checkNetClientObject` |
| `hooker/war3hook_process_version.cpp`（新建） | 428 | 13,702 | 魔兽争霸版本检测、窗口句柄与 `getMainMenuDescendantDepth` |

## 2. 12 个锚点切片映射表

| # | 切片锚点（无硬编码行号） | 目标文件 | 基线行号范围 |
|---:|---|---|---|
| 1 | `// 内存管理功能`（含上方 `// ===`） | `war3hook_process.cpp` | L6–799 |
| 2 | `int findHeroIndexByPath(` | `war3hook_process_hero.cpp` | L800–877 |
| 3 | `void *getListBoxNodeByIndex(` | `war3hook_process_room.cpp` | L878–1513 |
| 4 | `std::wstring utf8ToWide(` | `war3hook_process_util.cpp` | L1514–1696 |
| 5 | `bool popNativeFuncCall()` | `war3hook_process_hero.cpp` | L1697–2246 |
| 6 | `void safeCopyString(` | `war3hook_process_util.cpp` | L2247–2549 |
| 7 | `int handleUnhostCommand(` | `war3hook_process_commands.cpp` | L2550–2778 |
| 8 | `// 选人放行判定。` | `war3hook_process_hero.cpp` | L2779–2954 |
| 9 | `// 物品商店购买（-buy|/buy`（含上方 `// ===`） | `war3hook_process_commands.cpp` | L2955–3926 |
| 10 | `void recordXlBanFromSync(` | `war3hook_process_hero.cpp` | L3927–4356 |
| 11 | `bool isTargetMapCommand(` | `war3hook_process_room.cpp` | L4357–4689 |
| 12 | `// 魔兽争霸有关`（含上方 `// ===`） | `war3hook_process_version.cpp` | L4690–5112 |

## 3. 行多重集差异清单

- **少掉的行（仅 1 行，保留文件标题注释按任务书更新）**：
  - `// war3hook_process.cpp —— 内存管理、Ix86ver1、进程与模块管理、魔兽争霸辅助函数`
- **多出来的行（共 16 行，均为新文件头 2 行注释 + `#include` 与保留文件更新后的第 1 行标题）**：
  - `// war3hook_process.cpp —— 内存管理、Ix86ver1、进程与模块管理`（×1）
  - 5 个新文件的首行 `// war3hook_process_<主题>.cpp —— ...`（各 ×1）
  - `// 由 war3hook_process.cpp 按主题拆分；共享声明见 war3hook_internal.h`（×5）
  - `#include "war3hook_internal.h"`（×5）

## 4. 门禁实跑输出摘要（含真实 COFF `dumpbin /symbols`）

```text
[Gate 6] UTF-8 no-BOM + CRLF PASS (6 files)
[Gate 1] Non-empty lines: baseline=4383 split=4398
         Removed (expected): {'// war3hook_process.cpp —— 内存管理、Ix86ver1、进程与模块管理、魔兽争霸辅助函数': 1}
         Extra (expected):   16 lines across 8 unique lines
[Gate 1] PASS
[Gate 2] Top-level function blocks (156): 156/156 exact match PASS
[Gate 3] Source function definitions: 156/156 exact match PASS
[Gate 4] Preprocessor guard stacks:   156/156 exact match PASS
[Gate 3b] dumpbin External symbols: baseline=175 split=175 missing=0 extra=0
[Gate 3b] PASS
[Gate 5] String literals: baseline=1012 (766 unique) split=1012 PASS
RESULT: PASS
```

说明：全部 156 个顶层函数块的精确「名字 → 新文件 → 起止行」对照表可随时通过 `python tools/verify_batch6g.py --baseline ... --split-dir ...` 完整复现。
