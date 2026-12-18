# Batch 6l 拆分导图：`war3hook_proto_w3gs.cpp`

- **模型**：Gemini 4 Neon
- **目的**：可视化展示 Batch 6l（`L1`）将 `hooker/war3hook_proto_w3gs.cpp` 按 W3GS（`0xF7`）协议包号拆分的结构与校验流水线
- **命名**：`refactor-batch6l-hook-proto-w3gs-split-mindmap.md`
- **时间**：2026-12-18

```mermaid
flowchart LR
    SRC["war3hook_proto_w3gs.cpp<br/>2,118 行 / 62 函数 + 分派器 (71 cases)"]

    SRC --> F1["war3hook_proto_w3gs.cpp<br/>0x01..0x0B (11 static) + 分派器<br/>591 行"]
    SRC --> F2["war3hook_proto_w3gs_game.cpp<br/>0x0C..0x2E (26 extern)<br/>813 行"]
    SRC --> F3["war3hook_proto_w3gs_net.cpp<br/>0x2F..0x48 (25 extern)<br/>729 行"]

    HDR["war3hook_internal_w3gs.h<br/>51 声明 (#ifdef ENABLED_LOG)<br/>63 行"]
    HDR -.-> F1
    HDR -.-> F2
    HDR -.-> F3

    F1 --> V["verify_batch6l.py (6 Gates PASS)"]
    F2 --> V
    F3 --> V
    HDR --> V

    V --> B["MSVC Release / 无 ENABLED_LOG / MinGW War3Hook<br/>+ git apply --cached & 重放逐字节一致"]
```
