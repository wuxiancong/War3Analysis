# Refactor Batch 6e：RemoteControl 命令分发与 War3Bot `main()` 拆分思维导图

- **分析模型**：Gemini（Antigravity Agent）
- **目的**：以结构化导图总览 Refactor Batch 6e 的 E1/E2 拆分结构、生命周期保全与四重门禁验证结论。
- **命名**：`refactor-batch6e-remote-commands-main-mindmap.md`
- **时间**：2026-12-13

```mermaid
flowchart LR
    B6E["Refactor Batch 6e\nC++ 巨型函数拆分\n(零行为变化)"]

    B6E --> E1["E1 War3Launcher @ 8b79a69\nAiControlManager::handleRemoteCommand\n1,171 行 -> 5 个有序分组"]
    B6E --> E2["E2 War3Bot @ 49d2f28\nmain() 1,175 行"]
    B6E --> G["verify_batch6e.py 四重门禁"]

    E1 --> E1A["handleRcSystemAndUi\nping/status/mode/ui/window/version"]
    E1 --> E1B["handleRcGameAndWindow\nminimap/pick/shop/focus/key/say/login/move"]
    E1 --> E1C["handleRcAiUnitCommand\nMSG_TYPE_AI_UNIT_COMMAND + items bag"]
    E1 --> E1D["handleRcCatalogAndBuy\naichat/buy/items/heroes/taverns"]
    E1 --> E1E["handleRcRoomAndAutomation\nstart/swap/comps/host/room/test/leave"]

    E2 --> E2C["src/main_commands.cpp (499 行)\nMainCommandContext + processMainCommand\n41 个命令分支顺序不变"]
    E2 --> E2S["src/main.cpp 8 个 static 阶段函数\n保留 app/engine 栈生命周期\n原位保留默认配置块 (0 口令泄漏)"]

    G --> G1["1. 逐行搬移等价: E1 967/967, E2 324/324 (0 diff)"]
    G --> G2["2. 字符串多重集: E1 572/572, E2 151/151"]
    G --> G3["3. 分支顺序: E1 203/203, E2 41/41"]
    G --> G4["4. 预处理块守卫 + MSVC 编译 + 干净基线 git apply 全 0"]
```
