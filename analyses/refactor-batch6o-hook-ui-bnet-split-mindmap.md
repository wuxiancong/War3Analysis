# Batch 6o 拆分导图：`war3hook_ui_bnet.cpp`

- **模型**：Gemini 4 Neon
- **目的**：可视化展示 Batch 6o（`O1`）将 `hooker/war3hook_ui_bnet.cpp` 按战网界面拆分为 4 个 `.cpp` 文件的结构与校验流水线
- **命名**：`refactor-batch6o-hook-ui-bnet-split-mindmap.md`
- **时间**：2026-12-18

```mermaid
flowchart LR
    SRC["war3hook_ui_bnet.cpp<br/>2,269 行 / 11 段 / 55 定义"]

    SRC --> F1["war3hook_ui_bnet.cpp<br/>619 行 (4 段 / 19 定义)<br/>MainUI/ChatUI/JoinUI 隐藏与背景"]
    SRC --> F2["war3hook_ui_bnet_login.cpp<br/>468 行 (2 段 / 9 定义)<br/>LoginUIInitFocus / ConnectDialogVtable"]
    SRC --> F3["war3hook_ui_bnet_chat.cpp<br/>698 行 (3 段 / 15 定义)<br/>BattleNetMain / ChatVtable1 / ChatVtable2"]
    SRC --> F4["war3hook_ui_bnet_room.cpp<br/>499 行 (2 段 / 12 定义含 2 static)<br/>BattleNetJoinVtable / BattleNetRoomVtable"]

    F1 --> V["verify_batch6o.py (5 门禁 PASS<br/>含 11 段 + 55 定义 & dumpbin 符号集)"]
    F2 --> V
    F3 --> V
    F4 --> V

    V --> B["MSVC Release / MinGW War3Hook (__GNUC__ asm)<br/>+ git apply --cached & 重放逐字节一致"]
```
