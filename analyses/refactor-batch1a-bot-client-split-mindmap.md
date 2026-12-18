# Refactor Grok Batch 1a：War3Bot `client.cpp` 拆分导图

- **分析模型**：Grok 4.7
- **分析目的**：用一张图看清 Grok Batch 1a 的四个实现文件、留在主文件里的职责，以及已经通过的静态门禁。
- **命名**：`refactor-batch1a-bot-client-split-mindmap.md`
- **分析时间**：2026-12-18

```mermaid
flowchart LR
    B6F["Grok Batch 1a\nWar3Bot main@e9a1714\nclient.cpp 7650 行 / 212 个定义"]

    B6F --> Stay["client.cpp 3427 行 / 84 个定义\n连接、收发、地图下载、Tick、UDP\ncommandNeedInRoom 留在此文件"]
    B6F --> F1["F1 client_match.cpp 1338 行\n动作解析、对局日志、实时战况、结算"]
    B6F --> F2["F2 client_auth.cpp 693 行\nBNCS 认证、SRP3、频道、房间列表"]
    B6F --> F3["F3 client_chat.cpp 611 行\n聊天命令、广播、着色"]
    B6F --> F4["F4 client_room.cpp 1684 行\n房间生命周期、槽位、开局校验"]

    B6F --> Gate["verify_batch1a.py"]
    Gate --> G1["函数集合 212/212"]
    Gate --> G2["函数体差异 0 行"]
    Gate --> G3["字符串 1382/1382"]
    Gate --> G4["预处理守卫一致"]
    Gate --> G5["COMMAND_NEED_IN_ROOM SYNC OK 23"]
```
