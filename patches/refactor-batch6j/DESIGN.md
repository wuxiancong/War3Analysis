# Refactor Batch 6j — 设计说明 (`DESIGN.md`)

- **批次**：`War3Launcher` `hooker/war3hook_gfx.cpp` 按钩子拆成 3 个实现文件，零可见行为变化
- **基线**：`War3Launcher main@554b0ab`
- **不改**：`managers/`、`hooker/war3hook_ai*`、`war3hook.cpp`、`war3hook.h`、`war3hook_internal*.h`、`war3hook_offsets.cpp`、`war3hook_proto_*.cpp`、`war3hook_engine*.cpp`、`war3hook_jass*.cpp`、`war3hook_process*.cpp`、`war3hook_overlay.cpp`、`loader/`、`components/`、`tester/`、`translations*/`

## 1. 模块划分

严格按任务书的 3 文件方案执行，无需调整分组：

| 文件 | 钩子段数 | 职责 |
|---|---:|---|
| `hooker/war3hook_gfx.cpp`（保留） | 8 | `GameModifyInputKeyCodes_`、D3D 场景结束/重置/设备释放、OpenGL 场景结束/重置、`GameRenderSpriteBatching`、`GameCommonGxDeviceCreate` |
| `hooker/war3hook_gfx_limits.cpp` | 3 | 地图文件大小限制解除、`GameFramePerSecUnLimit_1`、`GameReplayPlaySpeedLimit`（录像 8x 上限） |
| `hooker/war3hook_gfx_draw.cpp` | 5 | `GameGetCursorPosWhenMove`、`GameExecuteUIElementDraw`、`GamePrepareGeosetObjects`、`GameGetD3DXTextureHandle`、`D3D8__________SetTexture` |

（注：任务书描述统计为 17 段，实际基线文件中以 `// ===` 横幅分隔的钩子段为 16 个，全部 16 个均已精确归位无遗漏。）

## 2. 符号与头文件决策

- 基线 `war3hook_gfx.cpp` **无 `static`、无匿名命名空间**。
- 所有跨文件引用的函数与全局变量均已在 `hooker/war3hook_internal.h` 体系中声明，因此**无需新建 `hooker/war3hook_internal_gfx.h`**。
- 真实 COFF `dumpbin /symbols` 外部符号集合基线 75 = 拆分后 75，**增量 0**。

## 3. 条件编译守卫与跳板

- `#ifndef DISABLED_DRAW`（L280–L1182，包住 D3D/OpenGL/精灵批处理 6 段）完整留在 `hooker/war3hook_gfx.cpp`。
- `#ifndef DISABLED_HOOK`（L2372–L2828，包住 `GameExecuteUIElementDraw` 与 `GamePrepareGeosetObjects` 2 段）完整进入 `hooker/war3hook_gfx_draw.cpp`。
- `#ifndef DISABLED_DRAW`（L2833–L2977，位于 `GameGetD3DXTextureHandle` 内）与 `#ifdef ENABLED_D3DX_HOOK`（L3061–L3193，包住 `D3D8__________SetTexture`）均完整进入 `hooker/war3hook_gfx_draw.cpp`。
- 所有 MSVC / MinGW naked 跳板与目标函数同处一文件，逐字节未改（已通过 MinGW `War3Hook` 全量构建验证）。

## 4. `CMakeLists.txt` 与可重放脚本

- `CMakeLists.txt` 仅在 `War3Hook` 目标块的 `hooker/war3hook_gfx.cpp` 下方按字母序插入 2 行：`war3hook_gfx_draw.cpp`、`war3hook_gfx_limits.cpp`，与 Grok Batch 1i（主程序 `managers/` 块）零冲突。
- `tools/split_batch6j.py` 纯按 5 个段首注释锚点切分（无硬编码行号），在 `core.autocrlf=true` 下生成标准 LF diff，同时兼容 `git apply` 与 `git apply --cached`。

## 5. 下批参考：D3D 与 OpenGL 两套场景钩子合并可行性分析

留在 `hooker/war3hook_gfx.cpp` 内的 D3D（`GameBeforeD3DXDoEndScene` / `ReSetScene` / `ReleaseRef`）与 OpenGL（`GameBeforeOGLXDoEndScene` / `ReSetScene`）共 5 段（约 700 行）：
- **可合并部分**：
  1. 5 段的 `hook*` / `unhook*` 遵循完全相同的「版本偏移/特征码定位 → `installInlineHook` → 写回 `original` / `returnAddress` / 写日志」样板，可仿照 `LobbyInlineHookDesc` 抽成表驱动 `GfxInlineHookDesc` + `installGfxInlineHook` / `uninstallGfxInlineHook`，预计净删 ~260 行样板。
  2. `EndScene` 与 `ReSetScene` 的叠加层绘制/资源重置回调中，通用帧计数、FPS 采样与日志节流逻辑可抽成共享辅助函数，D3D 与 OpenGL 只保留后端特定的设备指针与上下文恢复逻辑。
- **不可合并部分**：
  - 5 个 naked 跳板各自对应不同调用约定/寄存器布局（D3D vtable 参数与 OpenGL `ScenePresent` / 上下文重建栈帧不同）和独立的返回地址全局，必须保留独立 naked 入口。

## 6. 未合并项与疑似 bug（原样保留，未改）

- **未合并项**：无。
- **留意项**：`J1-hook-gfx-split.diff` 在 `git apply` 时有 1 处 `new blank line at EOF` 提示，来自基线原有段尾空行，为保证段逐字节完全一致未作改动（exit=0）。

## 7. 实机验证清单（合入后由 Claude 执行；任一项不通过则整批不合入）

- 1.27、1.24.4、1.26 各起一次：安装段「全部成功」、0 失败。
- `Scripts\Start-AiGame.ps1 -Hero cm`：读图（验证地图大小限制解除）、进局后画面正常（`ui` / RemoteControl 截图，验证 D3D 场景与 UI 绘制）、`borderless on` 再 `off` 一次（验证设备重置 `ReSetScene`）。
- 核对录像设置里「解除最大播放速率」相关钩子安装成功日志。
