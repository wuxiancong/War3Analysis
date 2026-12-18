# Refactor Batch 6h — 搬移核对 (`MOVE-CHECK.md`)

- **基线**：`War3Launcher main@389f164`（`hooker/war3hook_jass.cpp`：5,119 物理行，4,471 非空行，21 个钩子段，144 个 COFF 外部符号）
- **生成脚本**：`tools/split_batch6h.py`（纯段首注释锚点定位，零硬编码行号）
- **校验脚本**：`tools/verify_batch6h.py`
- **结论**：行多重集、21/21 段连续逐字节等价、21/21 段预处理守卫栈、144/144 真实 COFF `dumpbin /symbols` 外部符号、948/948 字符串字面量、UTF-8 无 BOM + CRLF 全部 PASS。

## 1. 拆分前后规模对照

| 文件 | 物理行数（含空行） | 字节数 | 钩子段数 |
|---|---:|---:|---:|
| 基线 `hooker/war3hook_jass.cpp` | 5,119 | 222,814 | 21 |
| `hooker/war3hook_jass.cpp`（保留） | 1,854 | 87,982 | 5 |
| `hooker/war3hook_jass_ping.cpp`（新建） | 1,346 | 56,306 | 4（含全部 19 个 `static` 与末尾 `ENABLE_TEST_HOOKS`） |
| `hooker/war3hook_jass_registry.cpp`（新建） | 613 | 24,997 | 3 |
| `hooker/war3hook_jass_tooltip.cpp`（新建） | 1,321 | 54,131 | 9 |

## 2. 21 个钩子段映射表（段名 → 新文件 → 起止行）

| # | 段名 | 目标文件 | 目标行号 | 基线行号 |
|---:|---|---|---|---|
| 1 | `GameCameraPropertyGetter` | `war3hook_jass.cpp` | L6–165 | L6–165 |
| 2 | `GameJassVariableSetter_1` | `war3hook_jass.cpp` | L166–360 | L166–360 |
| 3 | `GameJassVariableSetter_2` | `war3hook_jass.cpp` | L361–516 | L361–516 |
| 4 | `GameNativeFuncEntryPoint` | `war3hook_jass.cpp` | L517–1652 | L517–1652 |
| 5 | `GameGxDeviceCreateResult` | `war3hook_jass.cpp` | L1653–1854 | L1653–1854 |
| 6 | `GameStringToHandleRegEnd` | `war3hook_jass_registry.cpp` | L6–141 | L1855–1990 |
| 7 | `GameSimpleButtonTexture_` | `war3hook_jass_tooltip.cpp` | L6–214 | L1991–2199 |
| 8 | `GameShowTooltipMessage_1` | `war3hook_jass_tooltip.cpp` | L215–358 | L2200–2343 |
| 9 | `GameShowTooltipMessage_2` | `war3hook_jass_tooltip.cpp` | L359–490 | L2344–2475 |
| 10 | `GameShowTooltipMessage_3` | `war3hook_jass_tooltip.cpp` | L491–622 | L2476–2607 |
| 11 | `GameShowTooltipMessage_4` | `war3hook_jass_tooltip.cpp` | L623–754 | L2608–2739 |
| 12 | `GameShowTooltipMessage_5` | `war3hook_jass_tooltip.cpp` | L755–886 | L2740–2871 |
| 13 | `GameShowTooltipMessage_6` | `war3hook_jass_tooltip.cpp` | L887–1018 | L2872–3003 |
| 14 | `GameShowTooltipMessage_7` | `war3hook_jass_tooltip.cpp` | L1019–1150 | L3004–3135 |
| 15 | `GameShowTooltipMessage_8` | `war3hook_jass_tooltip.cpp` | L1151–1321 | L3136–3306 |
| 16 | `GameHandle2AgentRegistry` | `war3hook_jass_registry.cpp` | L142–476 | L3307–3641 |
| 17 | `GameCurrentUnitSelection` | `war3hook_jass_registry.cpp` | L477–613 | L3642–3778 |
| 18 | `GameMinimapPreferencePtr` | `war3hook_jass_ping.cpp` | L6–128 | L3779–3901 |
| 19 | `GameNetCommandAllyPingXY` | `war3hook_jass_ping.cpp` | L129–880 | L3902–4653 |
| 20 | `GamePreferenceWriteValue` | `war3hook_jass_ping.cpp` | L881–1107 | L4654–4880 |
| 21 | `GamePlayerPingProcessing` | `war3hook_jass_ping.cpp` | L1108–1346 | L4881–5119 |

## 3. 行多重集差异清单

- **少掉的行（仅 1 行，保留文件第 1 行标题注释按任务书更新）**：
  - `// war3hook_jass.cpp —— 相机属性、JASS 变量/原生函数、提示框、句柄注册表、选择单位、小地图信号、偏好、Ping`
- **多出来的行（共 10 行，均为更新后的保留文件第 1 行标题与 3 个新文件头 2 行注释 + `#include`）**：
  - `// war3hook_jass.cpp —— 相机属性、JASS 变量/原生函数与 GX 设备创建 Hook`（×1）
  - 3 个新文件的首行 `// war3hook_jass_<主题>.cpp —— ...`（各 ×1）
  - `// 由 war3hook_jass.cpp 按钩子拆分；共享声明见 war3hook_internal.h`（×3）
  - `#include "war3hook_internal.h"`（×3）

## 4. 门禁实跑输出（含真实 COFF `dumpbin /symbols`）

```text
[Gate 6] UTF-8 no-BOM + CRLF PASS (4 files)
[Gate 1] Non-empty lines: baseline=4471 split=4480
         Removed (expected): {'// war3hook_jass.cpp —— 相机属性、JASS 变量/原生函数、提示框、句柄注册表、选择单位、小地图信号、偏好、Ping': 1}
         Extra (expected):   10 lines across 6 unique lines
[Gate 1] PASS
[Gate 2] Segments (21): 21/21 exact match PASS
[Gate 4] Preprocessor guard stacks: 21/21 exact match PASS
[Gate 3] dumpbin External symbols: baseline=144 split=144 missing=0 extra=0
[Gate 3] PASS
[Gate 5] String literals: baseline=948 (425 unique) split=948 PASS
RESULT: PASS
```
