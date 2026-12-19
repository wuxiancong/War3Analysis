# Refactor Batch 6j：War3Launcher `war3hook_gfx.cpp` 拆分导图

- **分析模型**：Gemini 4 Neon
- **分析目的**：以结构图展示 Batch 6j 将 `war3hook_gfx.cpp`（16 段）拆成 3 个文件后的职责分布与全量门禁结果。
- **命名**：`refactor-batch6j-hook-gfx-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B6J["Batch 6j\nWar3Launcher main@554b0ab\nwar3hook_gfx.cpp 3193 行 / 16 段"]

    B6J --> G0["war3hook_gfx.cpp (1412 行 / 8 段)\nInputKeyCodes + D3D/OGL/Sprite (#ifndef DISABLED_DRAW) + CommonGxDevice"]
    B6J --> G1["war3hook_gfx_limits.cpp (699 行 / 3 段)\n地图大小 / FPS 上限 / 录像 8x 倍速解除"]
    B6J --> G2["war3hook_gfx_draw.cpp (1092 行 / 5 段)\nCursorPos + UI/Geoset (#ifndef DISABLED_HOOK) + D3D 纹理"]

    B6J --> Gate["verify_batch6j.py + split_batch6j.py"]
    Gate --> T1["16/16 段 + 2 个跨段守卫整块逐字节等价"]
    Gate --> T2["dumpbin 外部符号: 75 → 75 (0 增量)"]
    Gate --> T3["字符串 635/635 全等 / UTF-8 CRLF"]
    Gate --> T4["MSVC 全量 + MinGW War3Hook 51/51"]
    Gate --> T5["autocrlf=true: apply & --cached 均 exit 0\n重放 diff 145642 B 逐字节一致"]
```
