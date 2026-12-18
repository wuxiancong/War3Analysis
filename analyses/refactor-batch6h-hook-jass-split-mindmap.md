# Refactor Batch 6h：War3Launcher `war3hook_jass.cpp` 拆分导图

- **分析模型**：Gemini 4 Neon
- **分析目的**：以结构图展示 Batch 6h 将 `war3hook_jass.cpp`（21 段）拆成 4 个文件后的职责分布与门禁校验结果。
- **命名**：`refactor-batch6h-hook-jass-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B6H["Batch 6h\nWar3Launcher main@389f164\nwar3hook_jass.cpp 5119 行 / 21 段"]

    B6H --> J0["war3hook_jass.cpp (1854 行 / 5 段)\nCamera / JassSetter / NativeEntry / GxDevice"]
    B6H --> J1["war3hook_jass_tooltip.cpp (1321 行 / 9 段)\nSimpleButtonTexture + ShowTooltipMessage 1..8"]
    B6H --> J2["war3hook_jass_registry.cpp (613 行 / 3 段)\nStringToHandle / Handle2Agent / UnitSelection"]
    B6H --> J3["war3hook_jass_ping.cpp (1346 行 / 4 段)\nMinimapPref / AllyPing / PrefWrite / PlayerPing\n(含全部 19 static 与 ENABLE_TEST_HOOKS)"]

    B6H --> Gate["verify_batch6h.py + split_batch6h.py"]
    Gate --> G1["21/21 段逐字节等价 + 预处理守卫一致"]
    Gate --> G2["dumpbin 外部符号: 144 → 144 (0 增量)"]
    Gate --> G3["字符串 948/948 全等 / UTF-8 CRLF"]
    Gate --> G4["MSVC 全量 172/172 + MinGW War3Hook 45/45"]
    Gate --> G5["autocrlf=true: apply & --cached 均 exit 0\n重放 diff 271915 B 逐字节一致"]
```
