# Batch 6n 拆分设计文档（`DESIGN.md`）

- 任务：`N1` — 将 `War3Launcher/hooker/war3hook_overlay.cpp`（3,528 行）按子系统拆分为 6 个 `.cpp` 文件
- 基线：`War3Launcher main@b06a5dc`
- 原则：纯机械搬移、零可见行为变化、**不新建头文件**、不改 `war3hook_internal*.h` / `war3hook.h`、不顺手修逻辑

---

## 1. 拆分方案与规模分布

原文件 `hooker/war3hook_overlay.cpp` 全部真实实现位于 `#ifndef DISABLED_DRAW`（L6）与 `#else`（L3514）之间，共 **89** 个真实实现函数（另有 `#else` 下 13 个 `DISABLED_DRAW` 空桩），无任何 `static` 函数、文件级静态变量或匿名命名空间，且全部函数声明已存在于既有 `hooker/war3hook*.h` 中，因此跨 `.cpp` 拆分无需新增头文件。

开工前已检查 `hooker/war3hook_overlay*`，既有文件为 `_hud`、`_panels`、`_physics`、`_widgets`，本次新增 5 个文件（`_draw`、`_export`、`_ogl`、`_scan`、`_texture`）零撞名。

按 9 个唯一函数签名/宏锚点切成 10 段后重组为 6 个文件，单文件体量从 3,528 行降至 394–941 行：

| 文件 | 基线行区间 | 拆分后行数 | 函数数 | 职责内容 |
|---|---|---:|---:|---|
| `hooker/war3hook_overlay.cpp`（保留） | L1..261；L695..1183；L2016..2179；L3514..3528 | 929 | 23 真实 + 13 空桩 | `initD3DGlobals`、控件初始化、`initD3DContext`；D3D 日志/渲染类型/状态保护/文字定位/UI 约束/颜色插值/鼠标锁；`initOverlayUILayout`、`drawOverlayAllItems`；`#else` 空桩与结尾 `#endif` |
| `hooker/war3hook_overlay_ogl.cpp` | L262..694 | 439 | 23 | `oglHasContext` … `oglApplyStateProtection`：OpenGL 模拟 D3D 渲染状态、纹理对象、`oglLoadApi`、`initOGLGlobals` / `initOGLContext` / `releaseOGLResources` |
| `hooker/war3hook_overlay_draw.cpp` | L1184..1627 | 450 | 6 | `drawMultiLayerRoundedRect`、`drawRoundedUIRect`、`drawUIRect`、`drawUIText`、`drawRoundedUIText`、`measureText` |
| `hooker/war3hook_overlay_texture.cpp` | L1628..2015 | 394 | 11 | `isValidD3DAddress`、`loadAllTextures`、`loadTexture`、`getTexture`、`safeReleaseResource`、`releaseAllTextures`、`releaseD3DResources`、GDI+ 启停、`loadTextureUsingGDIPlus`、`createTextTexture` |
| `hooker/war3hook_overlay_export.cpp` | L2416..2814 | 405 | 8 | `normalizePath`、`getSafeFileName`、`getEncoderClsid`、`findRealD3DTextureByPath`、`pushTextureToSaveQueue`、`enqueueIconConvertRequest`、`saveTextureAsPng`、`saveTextureAsBmp` |
| `hooker/war3hook_overlay_scan.cpp` | L2180..2415；L2815..3513 | 941 | 18 | 5 段 `GET_*_LIST` 资源扫描整段（`GET_TEXTURE_LIST`、`GET_GEOSET_LIST`、`GET_OPAQUELAYER_LIST`、`GET_MATERIAL_LIST`、`GET_MODEL_LIST`，各自 `#ifdef … #endif` 原样保留） |

---

## 2. 条件编译与 `CMakeLists.txt` 变更边界

- **`DISABLED_DRAW` 守卫**：5 个新文件外层均完整包裹 `#ifndef DISABLED_DRAW … #endif`；保留文件维持 `#ifndef DISABLED_DRAW … #else`（13 个空桩）`… #endif`，定义 `DISABLED_DRAW` 时 5 个新文件完全为空编译单元、仅保留文件编译 13 个空桩。
- **`CMakeLists.txt`**：仅修改 `War3Hook` 目标块，在 `hooker/war3hook_overlay.cpp` 下按字母序新增 5 个 `.cpp`（`draw` / `export` / `ogl` / `scan` / `texture`）。不触碰 `PROJECT_SOURCES` 与 `managers/`，与同期 Grok Batch 1m（`managers/NetworkManager_Commands.cpp` 拆分）零上下文冲突。

---

## 3. 实机验证清单（供 Claude 合入后执行）

1. **三版本注入与钩子安装验证**：
   - 分别启动 War3 **1.27**、**1.24.4**、**1.26** 各一次；
   - 检查启动器 / `hook.dll` 日志：钩子安装段 **0 失败**，钩子个数与 `b06a5dc` 基线一致。
2. **局内叠加层渲染回归验证**：
   - 运行 `Scripts\Start-AiGame.ps1 -Hero cm` 进局；
   - 验证局内叠加层面板、按钮、文字、贴图正常显示（与拆分前同场景截图对比，无贴图丢失、错位或字体异常）。
3. **窗口模式切换与退出稳定性**：
   - 执行窗口模式切换一次（`borderless on` / `off`），确认叠加层资源释放与重建无崩溃；
   - 正常退出 Launcher，确认无崩溃转储（crash dump）。
