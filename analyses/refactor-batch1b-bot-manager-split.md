# Refactor Grok Batch 1b：War3Bot `botmanager.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `War3Bot/src/botmanager.cpp` 里四块边界清楚的成员实现拆到独立 cpp，保持可见行为不变，并以可 `git apply` 的补丁交付。
- **命名**：`refactor-batch1b-bot-manager-split.md`（导图：`refactor-batch1b-bot-manager-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Bot main@d672594` 的 `src/botmanager.cpp` 有 5679 行、129 个 `BotManager::*` 定义。按名单拆出四个实现文件后，主文件剩 1283 行、39 个定义。函数签名与函数体逐行差异为 0，字符串字面量 1465 个全等，预处理守卫没有变化。五个源文件都是 UTF-8，没有 BOM。

| 补丁 | 新文件 | 行数 | 定义数 | 基线行号 |
|---|---|---:|---:|---|
| G1 | `src/botmanager_sessions.cpp` | 921 | 26 | 1339–1624、1676–2295 |
| G2 | `src/botmanager_commands.cpp` | 1534 | 14 | 2297–3034、4491–5242、5658–5679 |
| G3 | `src/botmanager_events.cpp` | 1044 | 30 | 3036–3182、3610–4489 |
| G4 | `src/botmanager_accounts.cpp` | 969 | 20 | 22–125 词库、3184–3608、5244–5656 |

`include/botmanager.h` 没有改。没有新增 `botmanager_internal.h`：用户名词库只服务账号生成，房间名解析只服务建房命令。`getClientByRoomOrHost` 不在名单里，留在主文件。

MSVC 32-bit Release、Ninja `-j2`、Qt 5.15.2：基线两种配置，以及 G1、G1+G2、G1–G3、G1–G4 在 `ENABLED_AI_CONTROL=OFF` 下都通过；最终树在 `ON` 下也通过。基线和拆分后都是 0 error、0 条 `warning C`。

补丁与核对表在 `War3Analysis/patches/refactor-batch1b/`。实机回归留给审核人，清单见该目录的 `DESIGN.md`。

## 搬移时看到、但没有改的点

- `bindOwner` 对同账号多端只打告警，旧会话还在，用户名反向索引会改指到新会话。
- `addBotAndCreateGame` 把 `m_initializingBotIds.insert` 注释掉了，`addBot` 仍会登记。
- `onBotAuthenticationFailed` 把传入口令和当前口令写入日志。补丁只原样移动这段代码，本文不摘录原文。
