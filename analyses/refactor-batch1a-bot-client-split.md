# Refactor Grok Batch 1a：War3Bot `client.cpp` 按职责拆分

- **分析模型**：Grok 4.7
- **分析目的**：把 `War3Bot/src/client.cpp` 里四块边界清楚的成员实现拆到独立 cpp，保持可见行为不变，并以可 `git apply` 的补丁交付。
- **命名**：`refactor-batch1a-bot-client-split.md`（导图：`refactor-batch1a-bot-client-split-mindmap.md`）
- **分析时间**：2026-12-18

## 结论

基线 `War3Bot main@ab912b7` 的 `src/client.cpp` 有 7650 行、212 个 `Client::*` 定义。按名单拆出四个实现文件后，主文件剩 3427 行、84 个定义。函数签名与函数体逐行差异为 0，字符串字面量 1382 个全等，预处理守卫没有变化。`commandNeedInRoom` 仍在 `client.cpp`，`Check-RoomCommandSync.ps1` 输出 `COMMAND_NEED_IN_ROOM SYNC OK (23 commands)`。

| 补丁 | 新文件 | 行数 | 定义数 | 基线行号 |
|---|---|---:|---:|---|
| F1 | `src/client_match.cpp` | 1338 | 23 | 6345–7650 |
| F2 | `src/client_auth.cpp` | 693 | 15 | 1823–2492 |
| F3 | `src/client_chat.cpp` | 611 | 23 | 聊天函数，另加 50–55 行颜色常量 |
| F4 | `src/client_room.cpp` | 1684 | 67 | 2493–3150，以及槽位/玩家查询函数 |

`include/client.h` 没有改。没有新增 `client_internal.h`：颜色常量只服务聊天，天梯模式判断只服务结算，ping 用的 `monotonicMilliseconds` 留在 `client.cpp`。

MSVC 32-bit Release、Ninja `-j2`、Qt 5.15.2：F1、F1+F2、F1–F3、F1–F4 在 `ENABLED_AI_CONTROL=OFF` 下都通过；最终树在 `ON` 下也通过。基线两种配置同样是 0 error、0 条 `warning C`，拆分后没有新增警告。

补丁与核对表在 `War3Analysis/patches/refactor-batch1a/`。实机回归留给审核人，清单见该目录的 `DESIGN.md`。

## 搬移时看到、但没有改的点

- 建号和登录请求把 `QString::length()` 当作 `toLatin1()` / `toUtf8()` 的字节数。
- `createGame` 在工作线程里调用 `m_war3Map.load`。
- `settleMatchResult` 在判断是否正规天梯模式之前就把 `m_matchSettled` 置位。
- `sendPrivateMessageToSelf` 的参数名是 `slefPid`。
- 结算上报在环境变量和 ini 都没有密钥时使用源码内置回退口令。补丁只原样移动这段代码，本文不摘录原文。
