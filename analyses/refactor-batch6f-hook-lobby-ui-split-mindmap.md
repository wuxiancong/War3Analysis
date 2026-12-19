# Refactor Batch 6f：War3Launcher `war3hook_lobby.cpp` 与 `war3hook_ui.cpp` 拆分导图

- **分析模型**：Gemini 4 Neon
- **分析目的**：以结构图展示 Batch 6f 拆分 `war3hook_lobby.cpp` 与 `war3hook_ui.cpp` 后的文件划分与全量门禁结果。
- **命名**：`refactor-batch6f-hook-lobby-ui-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B6J["Batch 6f\nWar3Launcher main@58e723c"]

    B6J --> J1["J1 war3hook_lobby.cpp\n6150 行 / 34 段"]
    J1 --> L0["war3hook_internal_lobby.h (35 行)\nLobbyInlineHookDesc + 2 辅助声明"]
    J1 --> L1["war3hook_lobby.cpp (2126 行 / 14 段)\n房间内与 NetEvent + 辅助实现"]
    J1 --> L2["war3hook_lobby_bnet.cpp (863 行 / 5 段)\n登录/弹窗过滤/密码与非法字符"]
    J1 --> L3["war3hook_lobby_ingame.cpp (1028 行 / 4 段)\n局内事件/动作/聊天对象"]
    J1 --> L4["war3hook_lobby_list.cpp (2121 行 / 11 段)\n大厅/房间列表/建房与加房"]

    B6J --> J2["J2 war3hook_ui.cpp\n5741 行 / 30 段"]
    J2 --> U1["war3hook_ui.cpp (1041 行 / 6 段)\n进程清理/全局配置与帧查找"]
    J2 --> U2["war3hook_ui_mainmenu.cpp (1218 行 / 7 段)\n主菜单 UI 与 Frame vtable"]
    J2 --> U3["war3hook_ui_bnet.cpp (2269 行 / 11 段)\n战网 UI 与 6 个 vtable"]
    J2 --> U4["war3hook_ui_ingame.cpp (1228 行 / 6 段)\n倒计时/加载进度与局内 vtable"]

    B6J --> Gate["verify_batch6f.py + 双工具链"]
    Gate --> G1["64/64 段逐字节等价 + 预处理守卫一致"]
    Gate --> G2["dumpbin 外部符号: J1 143→145(+2), J2 154→154"]
    Gate --> G3["字符串 1212+1238 全等 / UTF-8 CRLF"]
    Gate --> G4["MSVC 全量 + MinGW 8 obj 均 0 error"]
```
