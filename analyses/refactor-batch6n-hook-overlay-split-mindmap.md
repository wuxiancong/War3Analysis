# Batch 6n 拆分导图：`war3hook_overlay.cpp`

- **模型**：Gemini 4 Neon
- **目的**：可视化展示 Batch 6n（`N1`）将 `hooker/war3hook_overlay.cpp` 按子系统拆分为 6 个 `.cpp` 文件的结构与校验流水线
- **命名**：`refactor-batch6n-hook-overlay-split-mindmap.md`
- **时间**：2026-12-18

```mermaid
flowchart LR
    SRC["war3hook_overlay.cpp<br/>3,528 行 / 89 实现 + 13 空桩"]

    SRC --> F1["war3hook_overlay.cpp<br/>929 行 (23 实现 + 13 空桩)<br/>初始化/状态保护/布局分派/DISABLED_DRAW"]
    SRC --> F2["war3hook_overlay_ogl.cpp<br/>439 行 (23 实现)<br/>OpenGL 模拟 D3D 状态与资源"]
    SRC --> F3["war3hook_overlay_draw.cpp<br/>450 行 (6 实现)<br/>圆角矩形/文本绘制与测量"]
    SRC --> F4["war3hook_overlay_texture.cpp<br/>394 行 (11 实现)<br/>贴图加载释放/GDI+/文字贴图"]
    SRC --> F5["war3hook_overlay_export.cpp<br/>405 行 (8 实现)<br/>路径规范化与 PNG/BMP 导出"]
    SRC --> F6["war3hook_overlay_scan.cpp<br/>941 行 (18 实现)<br/>5 段 GET_*_LIST 资源扫描"]

    F1 --> V["verify_batch6n.py (5 门禁 PASS<br/>含 102 函数逐字节 & dumpbin 符号集)"]
    F2 --> V
    F3 --> V
    F4 --> V
    F5 --> V
    F6 --> V

    V --> B["MSVC Release / DISABLED_DRAW / MinGW War3Hook<br/>+ git apply --cached & 重放逐字节一致"]
```
