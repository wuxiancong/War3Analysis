# Batch 6n 重构分析：`War3Launcher/hooker/war3hook_overlay.cpp` 按子系统拆分

- **模型**：Gemini 4 Neon
- **目的**：记录 Gemini Refactor Batch 6n（`N1`）将 `hooker/war3hook_overlay.cpp`（3,528 行）按子系统拆分为 6 个 `.cpp` 文件的结构分析与全套自动化校验结果。
- **命名**：`refactor-batch6n-hook-overlay-split.md`（配套导图：`refactor-batch6n-hook-overlay-split-mindmap.md`）
- **时间**：2026-12-18
- **基线**：`War3Launcher main@b06a5dc`

---

## 1. 背景与现状分析

`War3Launcher/hooker/war3hook_overlay.cpp`（3,528 行）混合了 D3D/OGL 叠加层的初始化/状态保护/布局、OpenGL 模拟 D3D 渲染层、圆角矩形与文本绘制、贴图/GDI+ 资源管理、贴图 PNG/BMP 异步导出，以及 5 组 `GET_*_LIST` 资源扫描线程。全文件共有 89 个真实实现函数（包在 `#ifndef DISABLED_DRAW` 内）与 13 个 `#else` 空桩，无 `static` 函数或文件级变量，且全部函数已在既有 `hooker/war3hook*.h` 中声明，跨 `.cpp` 拆分无需新建头文件。

## 2. 拆分结构

| 文件 | 基线行区间 | 拆分后行数 | 函数数 | 职责内容 |
|---|---|---:|---:|---|
| `hooker/war3hook_overlay.cpp`（保留） | L1..261；L695..1183；L2016..2179；L3514..3528 | 929 | 23 实现 + 13 空桩 | 初始化、状态保护、UI 约束、布局与分派、`DISABLED_DRAW` 空桩 |
| `hooker/war3hook_overlay_ogl.cpp` | L262..694 | 439 | 23 | OpenGL 模拟 D3D 渲染状态、纹理与资源管理 |
| `hooker/war3hook_overlay_draw.cpp` | L1184..1627 | 450 | 6 | 圆角矩形与文本绘制/测量 |
| `hooker/war3hook_overlay_texture.cpp` | L1628..2015 | 394 | 11 | 贴图加载/释放、GDI+ 启停、文字贴图 |
| `hooker/war3hook_overlay_export.cpp` | L2416..2814 | 405 | 8 | 路径规范化与 PNG/BMP 异步导出 |
| `hooker/war3hook_overlay_scan.cpp` | L2180..2415；L2815..3513 | 941 | 18 | 5 段 `GET_*_LIST` 资源扫描整段 |

## 3. 自动化工具与 5 项门禁校验

交付物位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6n\`：

- **生成脚本**：`tools/split_batch6n.py`（纯 9 锚点切分 + 切口 `#if`/括号深度校验 + 撞名防呆；重放 diff 与交付补丁 `N1-hook-overlay-split.diff` SHA-256 逐字节一致）。
- **校验脚本**：`tools/verify_batch6n.py` 全部 5 项门禁 PASS：
  1. 行多重集 + 编码换行：`3,528 → 3,558`（-1 旧标题行，+31 新头注释/`#include`/空行/5 对 `#ifndef DISABLED_DRAW`/`#endif`）；6 `.cpp` 全部 UTF-8 无 BOM + CRLF；
  2. 函数完整度：89 真实实现 + 13 空桩 = 102 函数全部逐字节无损、各恰好出现 1 次；
  3. COFF 外部定义符号（`dumpbin /symbols`，`/GL-`）：非 COMDAT 符号基线 71 == 6 个 obj 并集 71，`dup=0`、`missing=0`、`extra=0`；
  4. 逐行预处理守卫栈：3,528/3,528 行完全一致；
  5. 字符串字面量多重集：279（228 unique）零差异。

## 4. 构建与补丁兼容性

- **补丁生成环境**：`core.autocrlf=true`，导出 LF diff（232,921 字节，`crlf=0`）；干净 `b06a5dc` 基线上 `git apply --check`、`git apply --cached --check`、`git apply` 均返回 0。
- **编译校验**：
  - MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON`、`ENABLE_TEST_HOOKS=ON`）全量编过 `War3Launcher` + `War3Hook` + `War3Load` + `War3Tester`，0 error、0 新增警告；
  - 定义 `DISABLED_DRAW` 单编 6 个 `.cpp` 通过，0 error、0 warning；
  - MinGW 32-bit Release 全量编过 `War3Hook` 目标。
