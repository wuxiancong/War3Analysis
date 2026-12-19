# Batch 6q 拆分导图：`war3hook_net.cpp`

- **模型**：Gemini 4 Neon
- **目的**：可视化展示 Gemini Batch 6q（`Q1`）将 `hooker/war3hook_net.cpp` 按钩子拆分为 3 个 `.cpp` 文件的结构与校验流水线
- **命名**：`refactor-batch6q-hook-net-split-mindmap.md`
- **时间**：2026-12-19

```mermaid
flowchart LR
    SRC["war3hook_net.cpp<br/>2,261 行 / 8 段 / 38 定义"]

    SRC --> F1["war3hook_net.cpp<br/>872 行 (3 段 / 13 定义)<br/>CheckRevision / Connect / Send"]
    SRC --> F2["war3hook_net_recv.cpp<br/>620 行 (2 段 / 10 定义)<br/>WSARecv / CloseSocket"]
    SRC --> F3["war3hook_net_poll.cpp<br/>779 行 (3 段 / 15 定义)<br/>#ifndef DISABLED_HOOK (Select/GetSockname) + IOCP"]

    F1 --> V["verify_batch6q.py (5 门禁 PASS<br/>含 8 段 + 38 定义双分支 & dumpbin 符号集)"]
    F2 --> V
    F3 --> V

    V --> B["MSVC Release / MinGW War3Hook (__GNUC__ asm)<br/>+ git apply --cached & 重放逐字节一致"]
```
