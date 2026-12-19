# Refactor Batch 6j — 搬移核对 (`MOVE-CHECK.md`)

- **基线**：`War3Launcher main@554b0ab`（`hooker/war3hook_gfx.cpp`：3,193 物理行，2,705 非空行，16 个 `// ===` 钩子段，75 个 COFF 外部符号）
- **生成脚本**：`tools/split_batch6j.py`（纯段首注释锚点定位，零硬编码行号）
- **校验脚本**：`tools/verify_batch6j.py`
- **结论**：行多重集、16/16 钩子段 + 2 个跨段守卫整块逐字节等价、16/16 预处理守卫栈、75/75 真实 COFF `dumpbin /symbols` 外部符号、635/635 字符串字面量、UTF-8 无 BOM + CRLF 全部 PASS。

## 1. 拆分前后规模对照

| 文件 | 物理行数（含空行） | 字节数 | 钩子段数 |
|---|---:|---:|---:|
| 基线 `hooker/war3hook_gfx.cpp` | 3,193 | 129,946 | 16 |
| `hooker/war3hook_gfx.cpp`（保留） | 1,412 | 58,340 | 8（含 `#ifndef DISABLED_DRAW` 6 段整块） |
| `hooker/war3hook_gfx_limits.cpp`（新建） | 699 | 27,795 | 3 |
| `hooker/war3hook_gfx_draw.cpp`（新建） | 1,092 | 44,342 | 5（含 `#ifndef DISABLED_HOOK` 2 段整块与 `#ifdef ENABLED_D3DX_HOOK`） |

## 2. 16 个钩子段与 2 个跨段守卫映射表（段名 → 新文件 → 起止行）

| # | 段名 / 跨段守卫 | 目标文件 | 目标行号 | 基线行号 |
|---:|---|---|---|---|
| 1 | `GameModifyInputKeyCodes_` | `war3hook_gfx.cpp` | L6–279 | L6–279 |
| 2 | `GameBeforeD3DXDoEndScene` | `war3hook_gfx.cpp` | L281–443 | L281–443 |
| 3 | `GameBeforeD3DXReSetScene` | `war3hook_gfx.cpp` | L445–576 | L445–576 |
| 4 | `GameBeforeD3DXReleaseRef` | `war3hook_gfx.cpp` | L578–708 | L578–708 |
| 5 | `GameBeforeOGLXDoEndScene` | `war3hook_gfx.cpp` | L710–847 | L710–847 |
| 6 | `GameBeforeOGLXReSetScene` | `war3hook_gfx.cpp` | L849–975 | L849–975 |
| 7 | `GameRenderSpriteBatching` | `war3hook_gfx.cpp` | L977–1182 | L977–1182 |
| — | `#ifndef DISABLED_DRAW`（6 段整块） | `war3hook_gfx.cpp` | L280–1182 | L280–1182 |
| 8 | `地图文件大小限制解除` | `war3hook_gfx_limits.cpp` | L6–309 | L1184–1487 |
| 9 | `GameCommonGxDeviceCreate` | `war3hook_gfx.cpp` | L1184–1411 | L1489–1716 |
| 10 | `GameFramePerSecUnLimit_1` | `war3hook_gfx_limits.cpp` | L311–520 | L1718–1927 |
| 11 | `GameReplayPlaySpeedLimit` | `war3hook_gfx_limits.cpp` | L522–698 | L1929–2105 |
| 12 | `GameGetCursorPosWhenMove` | `war3hook_gfx_draw.cpp` | L6–270 | L2107–2371 |
| 13 | `GameExecuteUIElementDraw` | `war3hook_gfx_draw.cpp` | L273–533 | L2374–2634 |
| 14 | `GamePrepareGeosetObjects` | `war3hook_gfx_draw.cpp` | L535–727 | L2636–2828 |
| — | `#ifndef DISABLED_HOOK`（2 段整块） | `war3hook_gfx_draw.cpp` | L271–727 | L2372–2828 |
| 15 | `GameGetD3DXTextureHandle` | `war3hook_gfx_draw.cpp` | L729–959 | L2830–3060 |
| 16 | `D3D8__________SetTexture`（含 `#ifdef ENABLED_D3DX_HOOK`） | `war3hook_gfx_draw.cpp` | L961–1092 | L3062–3193 |

## 3. 行多重集差异清单

- **少掉的行（仅 1 行，保留文件第 1 行标题注释按任务书更新）**：
  - `// war3hook_gfx.cpp —— 渲染相关 Hook：输入键码、D3D/OGL 场景、精灵批处理、帧率、录像倍速、光标、UI 元素绘制、纹理`
- **多出来的行（共 7 行，均为更新后的保留文件第 1 行标题与 2 个新文件头 2 行注释 + `#include`）**：
  - `// war3hook_gfx.cpp —— 输入键码、D3D/OpenGL 场景、设备释放、精灵批处理与通用 GX 设备创建 Hook`（×1）
  - `// war3hook_gfx_draw.cpp —— 光标位置、UI 元素绘制、模型几何与 D3D 纹理 Hook`（×1）
  - `// war3hook_gfx_limits.cpp —— 地图文件大小、帧率上限与录像 8x 播放倍速限制解除 Hook`（×1）
  - `// 由 war3hook_gfx.cpp 按钩子拆分；共享声明见 war3hook_internal.h`（×2）
  - `#include "war3hook_internal.h"`（×2）

## 4. 门禁实跑输出摘要（含真实 COFF `dumpbin /symbols`）

```text
[Gate 6] UTF-8 no-BOM + CRLF PASS (3 files)
[Gate 1] Non-empty lines: baseline=2705 split=2711
         Removed (expected): {'// war3hook_gfx.cpp —— 渲染相关 Hook：输入键码、D3D/OGL 场景、精灵批处理、帧率、录像倍速、光标、UI 元素绘制、纹理': 1}
         Extra (expected):   7 lines across 5 unique lines
[Gate 1] PASS
[Gate 2] Segments (16): 16/16 + DISABLED_DRAW + DISABLED_HOOK exact match PASS
[Gate 4] Preprocessor guard stacks: 16/16 exact match PASS
[Gate 3] dumpbin External symbols: baseline=75 split=75 missing=0 extra=0
[Gate 3] PASS
[Gate 5] String literals: baseline=635 (259 unique) split=635 PASS
RESULT: PASS
```
