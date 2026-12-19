# Refactor Batch 6i：War3Launcher `war3hook_engine.cpp` 拆分导图

- **分析模型**：Gemini 4 Neon
- **分析目的**：以结构图展示 Batch 6i 将 `war3hook_engine.cpp` 按子系统拆成 5 个文件后的模块分布与全量门禁结果。
- **命名**：`refactor-batch6i-hook-engine-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B6I["Batch 6i\nWar3Launcher main@303f902\nwar3hook_engine.cpp 4453 行 / 68 块"]

    B6I --> E0["war3hook_engine.cpp (1221 行)\nInline Hook 核心 + IAT 查找"]
    B6I --> E1["war3hook_engine_offsets.cpp (614 行)\n版本偏移与特征码定位 + 匿名命名空间"]
    B6I --> E2["war3hook_engine_offsettest.cpp (1084 行)\n#ifndef DISABLED_TEST 整块自检"]
    B6I --> E3["war3hook_engine_battlenet.cpp (696 行)\n主菜单销毁 / 战网事件分派 / 图标触发"]
    B6I --> E4["war3hook_engine_actions.cpp (858 行)\n聊天发送 / 命令动作 / 选英雄 / 地图命令"]

    B6I --> Gate["verify_batch6i.py + split_batch6i.py"]
    Gate --> G1["68/68 块 + DISABLED_TEST 整块逐字节等价"]
    Gate --> G2["dumpbin 外部符号: 288 → 288 (0 增量)"]
    Gate --> G3["字符串 661/661 全等 / UTF-8 CRLF"]
    Gate --> G4["MSVC 全量 + MinGW War3Hook 49/49"]
    Gate --> G5["autocrlf=true: apply & --cached 均 exit 0\n重放 diff 254943 B 逐字节一致"]
```
