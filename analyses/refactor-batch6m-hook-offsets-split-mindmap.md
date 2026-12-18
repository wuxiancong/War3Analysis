# Batch 6m 拆分导图：`war3hook_offsets.cpp`

- **模型**：Gemini 4 Neon
- **目的**：可视化展示 Batch 6m（`M1`）将 `hooker/war3hook_offsets.cpp` 按子系统拆分为 5 个 `.cpp` 文件的结构与校验流水线
- **命名**：`refactor-batch6m-hook-offsets-split-mindmap.md`
- **时间**：2026-12-18

```mermaid
flowchart LR
    SRC["war3hook_offsets.cpp<br/>6,037 行 / 1,438 全局定义 + dumpAllOffsetsForTest"]

    SRC --> F1["war3hook_offsets.cpp<br/>L1..1677 (1,677 行 / 1,173 全局)<br/>运行时偏移/句柄/原始函数指针/Trampoline"]
    SRC --> F2["war3hook_offsets_ui.cpp<br/>L1678..3021 (1,348 行 / 117 全局)<br/>主菜单/大厅/登录/聊天/自定义游戏"]
    SRC --> F3["war3hook_offsets_game.cpp<br/>L3022..4428 (1,411 行 / 93 全局)<br/>房间与局内事件/JASS/提示/渲染钩子"]
    SRC --> F4["war3hook_offsets_net.cpp<br/>L4429..5250 (826 行 / 55 全局)<br/>地图与帧率/网络路由/Ws2_32/白名单"]
    SRC --> F5["war3hook_offsets_dump.cpp<br/>L5251..6037 (791 行)<br/>ENABLE_TEST_HOOKS / dumpAllOffsetsForTest"]

    HDR["war3hook_internal_offsets.h<br/>(保持不变，已含全部 extern 声明)"]
    HDR -.-> F1
    HDR -.-> F2
    HDR -.-> F3
    HDR -.-> F4
    HDR -.-> F5

    F1 --> V["verify_batch6m.py (7 Gates PASS<br/>含 SIOF 初始化顺序与 dumpbin 符号集)"]
    F2 --> V
    F3 --> V
    F4 --> V
    F5 --> V

    V --> B["MSVC Release / 无 ENABLE_TEST_HOOKS / MinGW War3Hook<br/>+ git apply --cached & 重放逐字节一致"]
```
