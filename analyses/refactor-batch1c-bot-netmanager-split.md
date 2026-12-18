# Refactor Grok Batch 1c：War3Bot `netmanager.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `War3Bot/src/netmanager.cpp` 里三块边界清楚的成员实现拆到独立 cpp，保持可见行为不变，并以可 `git apply` 的补丁交付。
- **命名**：`refactor-batch1c-bot-netmanager-split.md`（导图：`refactor-batch1c-bot-netmanager-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Bot main@7c736e5` 的 `src/netmanager.cpp` 有 4427 行、94 个 `NetManager::*` 定义。按名单拆出三个实现文件后，主文件剩 1320 行、21 个定义。函数签名与函数体逐行差异为 0，字符串字面量 1117 个全等，预处理守卫没有变化。四个源文件都是 UTF-8，没有 BOM。

| 补丁 | 新文件 | 行数 | 定义数 | 基线行号 |
|---|---|---:|---:|---|
| H1 | `src/netmanager_handlers.cpp` | 1564 | 18 | 1084–2164、2276–2728 |
| H2 | `src/netmanager_send.cpp` | 778 | 27 | 2853–3583、4253–4277 |
| H3 | `src/netmanager_sessions.cpp` | 841 | 28 | 3585–4085、4091–4251、4279–4427 |

`include/netmanager.h` 没有改。没有新增 `netmanager_internal.h`：基线没有文件作用域的 `static` 辅助函数或匿名命名空间。`identifyTcpProtocol`、`onTcpReadyRead`、`onNewTcpConnection`、`onTcpDisconnected`、`getAppSecret`、`isRunning` 不在名单里，留在主文件。

MSVC 32-bit Release、Ninja `-j2`、Qt 5.15.2：基线两种配置，以及 H1、H1+H2、H1–H3 在 `ENABLED_AI_CONTROL=OFF` 下都通过；最终树在 `ON` 下也通过。基线和拆分后都是 0 error、0 条 `warning C`。

补丁与核对表在 `War3Analysis/patches/refactor-batch1c/`。实机回归留给审核人，清单见该目录的 `DESIGN.md`。

## 搬移时看到、但没有改的点

- `getAppSecret` 返回源码里的内置常量。函数留在主文件，本文不摘录原文。
- `setupDatabase` 的建表语句保存一份可还原口令，注释写明用于 PvPGN 注册。该函数留在主文件，本文不摘录语句。
- `lockPlayerCreating` 的注释写明房间或对局里若实际已无房间就允许自愈，代码只要状态是这两种之一就直接拒绝。
