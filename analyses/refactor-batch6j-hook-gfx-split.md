# Refactor Batch 6j：War3Launcher `war3hook_gfx.cpp` 按钩子拆分

- **分析模型**：Gemini 4 Neon
- **分析目的**：按功能阶段将 `War3Launcher/hooker/war3hook_gfx.cpp`（3,193 行 / 16 个钩子段）拆分为 3 个高内聚实现文件，保持零可见行为变化，并以兼容 `git apply` / `git apply --cached` 的补丁与可重放脚本交付。
- **命名**：`refactor-batch6j-hook-gfx-split.md`（导图：`refactor-batch6j-hook-gfx-split-mindmap.md`）
- **分析时间**：2026-12-18

## 拆分总览

基线：`War3Launcher main@554b0ab`（`core.autocrlf=true`）。

| 文件 | 物理行数 | 字节数 | 钩子段数 | 职责 |
|---|---:|---:|---:|---|
| `hooker/war3hook_gfx.cpp`（保留） | 1,412 | 58,340 | 8 | 输入键码、D3D/OpenGL 场景与设备释放、精灵批处理（`#ifndef DISABLED_DRAW` 整块）与通用 GX 设备创建 |
| `hooker/war3hook_gfx_limits.cpp` | 699 | 27,795 | 3 | 地图文件大小限制解除、帧率上限解除、录像 8x 播放倍速上限解除 |
| `hooker/war3hook_gfx_draw.cpp` | 1,092 | 44,342 | 5 | 光标位置、UI 元素绘制与模型几何（`#ifndef DISABLED_HOOK` 整块）、D3D 纹理句柄与 `D3D8__________SetTexture`（`#ifdef ENABLED_D3DX_HOOK`） |

## 关键结论

1. **零头文件新增与零符号变动**：基线无 `static`、无匿名命名空间，无需新建 `war3hook_internal_gfx.h`；真实 COFF `dumpbin /symbols` 外部符号 `75 -> 75`（`missing=0, extra=0`）。
2. **跨段守卫整块保真**：`#ifndef DISABLED_DRAW`（6 段）、`#ifndef DISABLED_HOOK`（2 段）及 `#ifdef ENABLED_D3DX_HOOK` 均整块保留在单一文件内，16/16 段预处理守卫栈完全一致。
3. **`core.autocrlf=true` 补丁兼容**：导出标准 LF diff（145,642 B，`crlf=0`），已实测同时通过 `git apply --check`、`git apply --cached --check` 与 `git apply`，`tools/split_batch6j.py` 重放产出逐字节一致。
4. **双工具链全量通过**：MSVC 32-bit Release 全量 0 error / 0 新增警告；MinGW 32-bit Release `War3Hook` 目标全量（51/51，`hook.dll`）0 error、`war3hook_gfx*.cpp` 0 警告。
5. **后续去重建议**：D3D 与 OpenGL 共 5 段场景钩子可在下批用表驱动描述符 `GfxInlineHookDesc` 合并安装/卸载样板（保留各自独立 naked 跳板），预计净删 ~260 行。

详细核对表与实机验证清单见 `War3Analysis/patches/refactor-batch6j/`。
