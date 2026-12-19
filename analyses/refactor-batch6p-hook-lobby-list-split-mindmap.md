# Batch 6p 拆分导图：`war3hook_lobby_list.cpp`

- **模型**：Gemini 4 Neon
- **目的**：可视化展示 Gemini Batch 6p（`P1`）将 `hooker/war3hook_lobby_list.cpp` 按钩子拆分为 3 个 `.cpp` 文件的结构与校验流水线
- **命名**：`refactor-batch6p-hook-lobby-list-split-mindmap.md`
- **时间**：2026-12-19

```mermaid
flowchart LR
    SRC["war3hook_lobby_list.cpp<br/>2,121 行 / 11 段 / 56 定义"]

    SRC --> F1["war3hook_lobby_list.cpp<br/>587 行 (4 段 / 21 定义)<br/>大厅新闻/热键/发聊天/进自定义游戏"]
    SRC --> F2["war3hook_lobby_list_rooms.cpp<br/>793 行 (4 段 / 20 定义)<br/>房间列表填充/可见行/房间广告"]
    SRC --> F3["war3hook_lobby_list_host.cpp<br/>751 行 (3 段 / 15 定义)<br/>#ifndef DISABLED_HOOK 建房/开主机/完成列表"]

    F1 --> V["verify_batch6p.py (5 门禁 PASS<br/>含 11 段 + 56 定义 & 10 static kHookDesc)"]
    F2 --> V
    F3 --> V

    V --> B["MSVC Release / MinGW War3Hook (__GNUC__ asm)<br/>+ git apply --cached & 重放逐字节一致"]
```
