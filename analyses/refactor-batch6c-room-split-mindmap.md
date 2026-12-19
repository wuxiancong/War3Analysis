# Refactor Batch 6c：RoomComponent 拆页与 War3Bot 收尾思维导图

- **分析模型**：Gemini（Antigravity Agent）
- **目的**：以结构化导图总览 Refactor Batch 6c 的 7 份补丁映射、6b 教训防护机制、作用域解耦与校验结论。
- **命名**：`refactor-batch6c-room-split-mindmap.md`
- **时间**：2026-12-13

```mermaid
flowchart LR
    B6C["Refactor Batch 6c\nRoomComponent 4视图 + War3Bot 收尾\n(零行为变化)"]

    B6C --> WL["War3Launcher @ 933405d\nRoomComponent.qml\n11,877 -> 7,253 行 (-38.9%)"]
    B6C --> WB["War3Bot @ cd5fe62\nmain.qml\n2,906 -> 1,808 行 (-37.8%)"]
    B6C --> VER["五重校验 (含 6b 教训)"]

    WL --> R1["R1 RoomChatPopup\n8334-8679 -> 360 行\nalias: modalChatInput"]
    WL --> R2["R2 RoomSettingsView\n7674-8331 -> 673 行\nalias: 3 个内部控件/定时器"]
    WL --> R3["R3 RoomHeroPickView\n6612-7632 + 5 专属子组件 -> 1,921 行\n消除 heroPoolArea 反向引用"]
    WL --> R4["R4 RoomScoreboardPopup\n8682-10418 -> 1,750 行\n注入 sentinel/scourgeModel"]

    WB --> W1["W1 SettingsPage (Tab 3)\n853-1598 + ConfigCard\n保留 Tab 4 gameListPage 不错位"]
    WB --> W2["W2 OverviewPage (Tab 0)\n591-828 + StatusCard/DetailLine"]
    WB --> W3["W3 CusButton & StyledField\nWindow.window 绑定\n清除 6 处重复内联副本"]

    VER --> V1["verify_batch6c.py\n0 意外差异行"]
    VER --> V2["ListElement 常量校验\n0 violations (教训 1)"]
    VER --> V3["正反向作用域检查\n0 泄漏 (教训 2)"]
    VER --> V4["qmllint + MSVC Release\n7/7 步全通过"]
    VER --> V5["干净基线 git apply\nR1->R4 / W1->W3 全 exit 0"]
```
