# Refactor Batch 6d：RoomComponent 房间列表与游戏大厅拆页思维导图

- **分析模型**：Gemini（Antigravity Agent）
- **目的**：以结构化导图总览 Refactor Batch 6d 的 D1–D4 组件层次、`property alias` 透传链与六重防回归门禁。
- **命名**：`refactor-batch6d-room-lobby-split-mindmap.md`
- **时间**：2026-12-13

```mermaid
flowchart LR
    B6D["Refactor Batch 6d\nRoomComponent.qml @ 5da50ff\n7,279 -> 3,560 行 (-51.1%)"]

    B6D --> RL["RoomListView (D2, 601 行)\nalias: listView, chatCommandInput"]
    RL --> AB["RoomListActionBar (D1, 1,089 行)\nalias: chatCommandInput"]

    B6D --> LB["RoomLobbyView (D4, 1,122 行)\n+ 迁入 PlayerSlot\nalias: globalSlotActionPopup\n透传 launchGameTimer / quickChatInput"]
    LB --> RF["RoomRefereeArea (D3, 1,011 行)\nalias: launchGameTimer,\nlobbyClickAnimation, quickChatInput,\nquickSystemMsgWrapper"]

    B6D --> GATES["verify_batch6d.py 六重门禁"]
    GATES --> G1["1. 搬移等价 & 翻译串\n0 unexpected diffs"]
    GATES --> G2["2. LHS 左值属性名集合\n0 missing / 0 extra (6c 教训)"]
    GATES --> G3["3. 正反向作用域检查\n0 forward / 0 reverse (6b 教训)"]
    GATES --> G4["4. War3Launcher.* import 完整性\n0 missing (6c 教训)"]
    GATES --> G5["5. ListElement 常量校验\n0 violations (6b 教训)"]
    GATES --> G6["6. 单一根 id + qmllint + MSVC Release\n+ 干净基线 git apply D1->D4 全 0"]
```
