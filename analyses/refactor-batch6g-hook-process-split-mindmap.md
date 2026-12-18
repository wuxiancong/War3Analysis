# Refactor Batch 6g：War3Launcher `war3hook_process.cpp` 拆分导图

- **分析模型**：Gemini 4 Neon
- **分析目的**：以结构图展示 Batch 6g 将 `war3hook_process.cpp` 按主题拆成 6 个文件后的模块分布与全量门禁结果。
- **命名**：`refactor-batch6g-hook-process-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B6G["Batch 6g\nWar3Launcher main@04c2b28\nwar3hook_process.cpp 5112 行 / 156 块"]

    B6G --> P0["war3hook_process.cpp (799 行)\n内存管理 / Ix86ver1 跳板 / 进程模块"]
    B6G --> P1["war3hook_process_commands.cpp (1206 行)\n聊天命令 / -buy / -move / 全部 25 static"]
    B6G --> P2["war3hook_process_hero.cpp (1239 行)\nNative 栈 / 英雄队伍判定 / 选人 / 模式同步"]
    B6G --> P3["war3hook_process_room.cpp (974 行)\n房间状态 / 列表框 / 地图与主机命令"]
    B6G --> P4["war3hook_process_util.cpp (491 行)\n编码转换 / 安全读写 / 内存探测"]
    B6G --> P5["war3hook_process_version.cpp (428 行)\n版本检测 / 窗口句柄 / 主菜单层级"]

    B6G --> Gate["verify_batch6g.py + split_batch6g.py"]
    Gate --> G1["156/156 块逐字节等价 + 预处理守卫一致"]
    Gate --> G2["dumpbin 外部符号: 175 → 175 (0 增量)"]
    Gate --> G3["字符串 1012/1012 全等 / UTF-8 CRLF"]
    Gate --> G4["MSVC 全量 + MinGW 6 obj 均 0 error"]
    Gate --> G5["重放脚本 diff 338142 B 逐字节一致"]
```
