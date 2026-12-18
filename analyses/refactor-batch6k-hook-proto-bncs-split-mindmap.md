# Batch 6k 拆分导图：`war3hook_proto_bncs.cpp`

- **模型**：Gemini 4 Neon
- **目的**：可视化展示 Batch 6k（`K1`）将 `hooker/war3hook_proto_bncs.cpp` 按 BNCS 协议段拆分的结构与校验流水线
- **命名**：`refactor-batch6k-hook-proto-bncs-split-mindmap.md`
- **时间**：2026-12-18

```mermaid
flowchart LR
    SRC["war3hook_proto_bncs.cpp<br/>6,477 行 / 106 函数 + 分派器"]

    SRC --> F1["war3hook_proto_bncs.cpp<br/>0x00..0x1C (24 static) + 分派器<br/>1,645 行"]
    SRC --> F2["war3hook_proto_bncs_logon.cpp<br/>0x1D..0x36 (26 extern)<br/>1,426 行"]
    SRC --> F3["war3hook_proto_bncs_realm.cpp<br/>0x37..0x4E (18 extern)<br/>1,192 行"]
    SRC --> F4["war3hook_proto_bncs_auth.cpp<br/>0x50..0x60 (16 extern)<br/>1,047 行"]
    SRC --> F5["war3hook_proto_bncs_social.cpp<br/>0x65..0x81 (22 extern)<br/>1,196 行"]

    HDR["war3hook_internal_bncs.h<br/>82 声明 (#ifdef ENABLED_LOG)<br/>98 行"]
    HDR -.-> F1
    HDR -.-> F2
    HDR -.-> F3
    HDR -.-> F4
    HDR -.-> F5

    F1 --> V["verify_batch6k.py (6 Gates PASS)"]
    F2 --> V
    F3 --> V
    F4 --> V
    F5 --> V
    HDR --> V

    V --> B["MSVC Release / 无 ENABLED_LOG / MinGW War3Hook<br/>+ git apply --cached & 重放逐字节一致"]
```
