# Refactor Batch 6a — 设计与等价验证报告 (`DESIGN.md`)

- **批次**：Refactor Batch 6a（四个巨型函数机械拆分，零可见行为变化）
- **基线**：
  - `War3Launcher`：`main@6b9b4bc`（L1 → L2 按序叠加）
  - `War3Bot`：`main@95d0a23`（B1 → B2 按序叠加）
- **约束遵循**：仅修改白名单文件；零逻辑/日志/协议/信号顺序变更；无任何密钥或口令原文；疑似 bug 只记录不修复。

---

## 1. 拆分映射总览

| 补丁 | 仓库 | 原函数与基线行号 | 原行数 | 拆分后位置与结构 |
|---|---|---|---|---|
| `L1-proto-bncs.diff` | `War3Launcher` | `logBNCSPacketDetails` (`hooker/war3hook_proto.cpp:316-5513`) | ~5,198 | 移至 `hooker/war3hook_proto_bncs.cpp`（6,477 行，`#ifdef ENABLED_LOG`），106 个 `static void logBNCS_0xXX_<SID>(...)` 文件内静态函数 + 纯分发 `switch (protoId)`；`CMakeLists.txt` +1 行；`war3hook_proto.cpp` 7,211 → 2,012 行 |
| `L2-proto-w3gs.diff` | `War3Launcher` | `logW3GSPacketDetails` (`hooker/war3hook_proto.cpp:5515-6864`) | ~1,350 | 移至 `hooker/war3hook_proto_w3gs.cpp`（2,118 行，`#ifdef ENABLED_LOG`），62 个 `static void logW3GS_0xXX_<NAME>(...)`（含 4 组完整保留的 fall-through 链）+ 纯分发 `switch (protoId)`；`CMakeLists.txt` +1 行；`war3hook_proto.cpp` 2,012 → 661 行 |
| `B1-handle-w3gs.diff` | `War3Bot` | `Client::handleW3GSPacket` (`src/client.cpp:805-1915`) | 1,111 | `handleW3GSPacket` 保留前置检查 + 12 路纯分发 `switch (id)`（54 行）；`W3GS_REQJOIN` 拆为 1 个入口 + 4 个阶段私有成员移入 `src/client_w3gs_join.cpp`（527 行）；其余 11 个 `case` 移入 `src/client_w3gs.cpp`（391 → 1,034 行）；`include/client.h` +17 行；`src/client.cpp` 8,639 → 7,582 行 |
| `B2-settle-match.diff` | `War3Bot` | `Client::settleMatchResult` (`src/client.cpp:8312-8639`，B1 后 7255-7582) | 328 | `settleMatchResult` 保留幂等/模式校验 + 5 阶段顺序调用；新增文件内 `struct Client::MatchSettlementContext`（无新增成员变量）传递中间状态；5 个私有成员在 `include/client.h` 声明（+6 行），实现在 `src/client.cpp`（Stage 5 上报函数头原位插入，签名/密钥相关代码行零改动） |

---

## 2. 详细映射表

### 2.1 L1：`logBNCSPacketDetails` → `hooker/war3hook_proto_bncs.cpp`

- **公共契约**：
  - `CHECK_LEN(min_len)` 宏（`hooker/war3hook.h:2650`）展开包含 `break;`。每个提取的 `static void logBNCS_0xXX_<SID>(..., std::string &packetName)` 函数体统一包裹在 `do { ... } while (false);` 中，从而原样保留 `CHECK_LEN` 的日志输出与提早退出语义，零额外字符串字面量、零宏修改。
  - `packetName` 通过引用 `std::string &packetName` 传入，`switch` 结束后 `return packetName;` 与原函数逐字节一致。
  - 整个文件包裹在 `#ifdef ENABLED_LOG ... #endif` 内，与原 `war3hook_proto.cpp` 保持一致。
- **函数清单**：覆盖 `0x00`（`logBNCS_0x00_SID_NULL`）至 `0x81`（`logBNCS_0x81_SID_CLANMEMBERRANKCHANGE`）共 **106** 个文件内静态函数（原 `switch` 中全部 `case` 与共享分支组均已一一映射，`default:` 留在分发 `switch` 内）。

### 2.2 L2：`logW3GSPacketDetails` → `hooker/war3hook_proto_w3gs.cpp`

- **公共契约**：同 L1，包裹在 `#ifdef ENABLED_LOG ... #endif` 内，使用 `do { ... } while (false);` 与 `std::string &packetName` 保留 `CHECK_LEN` 及 `packetName` 赋值语义。
- **函数清单**：覆盖 `0x01`（`logW3GS_0x01_W3GS_PING_FROM_HOST`）至 `0x48`（`logW3GS_0x48_W3GS_INCOMING_ACTION2`）共 **62** 个逻辑静态函数，其中 **4 组**为保留原始 fall-through 链的组合函数（见第 3 节）。

### 2.3 B1：`Client::handleW3GSPacket` → `src/client_w3gs_join.cpp` + `src/client_w3gs.cpp`

| 原 `case` | 原行号（`src/client.cpp`） | 新函数名（`include/client.h` private） | 目标文件 |
|---|---|---|---|
| `W3GS_REQJOIN` (`0x1E`) 入口 | 818-1268 | `Client::handleW3GS_ReqJoin` | `src/client_w3gs_join.cpp` |
| └─ 阶段 1：解析、封禁、重入冷却、启动保护接管、房主校验 | 820-1006 | `Client::parseAndValidateReqJoin` | `src/client_w3gs_join.cpp` |
| └─ 阶段 2：槽位分配（保留/匹配/SOLO/顺序）与 PID 分配 | 1008-1156 | `Client::allocateReqJoinSlotAndPid` | `src/client_w3gs_join.cpp` |
| └─ 阶段 3：释放保留占位、注册 `PlayerData`、状态与信号发射 | 1158-1217 | `Client::registerReqJoinPlayer` | `src/client_w3gs_join.cpp` |
| └─ 阶段 4：构建握手响应 (`0x04/0x06/0x3D/0x09`) 与广播 | 1219-1266 | `Client::sendReqJoinHandshakeAndBroadcast` | `src/client_w3gs_join.cpp` |
| `W3GS_LEAVEREQ` (`0x21`) | 1270-1275 | `Client::handleW3GS_LeaveReq` | `src/client_w3gs.cpp` |
| `W3GS_GAMELOADED_SELF` (`0x23`) | 1277-1295 | `Client::handleW3GS_GameLoadedSelf` | `src/client_w3gs.cpp` |
| `W3GS_OUTGOING_ACTION` (`0x26`) | 1297-1462 | `Client::handleW3GS_OutgoingAction` | `src/client_w3gs.cpp` |
| `W3GS_OUTGOING_KEEPALIVE` (`0x27`) | 1464-1505 | `Client::handleW3GS_OutgoingKeepAlive` | `src/client_w3gs.cpp` |
| `W3GS_CHAT_TO_HOST` (`0x28`) | 1507-1654 | `Client::handleW3GS_ChatToHost` | `src/client_w3gs.cpp` |
| `W3GS_CLIENTINFO` (`0x37`) | 1656-1658 | `Client::handleW3GS_ClientInfo` | `src/client_w3gs.cpp` |
| `W3GS_STARTDOWNLOAD` (`0x3F`) | 1660-1689 | `Client::handleW3GS_StartDownload` | `src/client_w3gs.cpp` |
| `W3GS_MAPSIZE` (`0x42`) | 1691-1759 | `Client::handleW3GS_MapSize` | `src/client_w3gs.cpp` |
| `W3GS_MAPPARTOK` (`0x44`) | 1761-1843 | `Client::handleW3GS_MapPartOk` | `src/client_w3gs.cpp` |
| `W3GS_MAPPARTNOTOK` (`0x45`) | 1845-1868 | `Client::handleW3GS_MapPartNotOk` | `src/client_w3gs.cpp` |
| `W3GS_PONG_TO_HOST` (`0x46`) | 1870-1909 | `Client::handleW3GS_PongToHost` | `src/client_w3gs.cpp` |
| `default:` | 1911-1913 | 留在 `Client::handleW3GSPacket` | `src/client.cpp` |

- **前置/收尾保留**：`handleW3GSPacket` 原封保留入口高频包过滤日志、`getPidBySocket(socket)`、`if (id != W3GS_REQJOIN && currentPid == 0) return;`、`getPlayerNameByPid(currentPid)`。
- **跨文件辅助**：`handleW3GS_PongToHost` 使用的 `monotonicMilliseconds()` 与 `GAME_PING_PROBE_TIMEOUT_MS`（原在 `src/client.cpp` 匿名命名空间）在 `src/client_w3gs.cpp` 匿名命名空间原样复用（通过 `#include "timeouts.h"` 读取 `BotTimeouts::GAME_PING_PROBE_TIMEOUT_MS`），未污染任何头文件。
- **REQJOIN 中间上下文**：`struct Client::ReqJoinContext` 仅在 `include/client.h` 前向声明、在 `src/client_w3gs_join.cpp` 定义，未给 `Client` 新增任何成员变量。

### 2.4 B2：`Client::settleMatchResult` → `src/client.cpp`（5 阶段私有成员）

| 阶段 | 原行号（基线 `src/client.cpp`） | 新函数名（`include/client.h` private） | 职责 |
|---|---|---|---|
| 入口守卫与模式检查 | 8312-8329 | `Client::settleMatchResult` | `m_matchSettled` 幂等检查、正规模式判定、按序调用以下 5 阶段 |
| 阶段 1：玩家数据采集 | 8331-8415 | `Client::collectMatchPlayerStats` | 计算时长与 `numMatchId`，遍历 10 战斗槽位、匹配实时数据与逃跑状态、读取旧天梯分，空列表返回 `false` 提前终止 |
| 阶段 2：算分与落库 | 8417-8465 | `Client::calculateAndApplyMatchSettlement` | `LadderScoreEngine::calculate`、早退无效局处理、双倍积分、反作弊冻结判定或 `DbManager::instance().applyMatchSettlement` |
| 阶段 3：协议包广播 | 8467-8512 | `Client::broadcastMatchResultPacket` | 组装 `SCMatchResultPacket` 并通过 `NetManager` 下发给房间内启动器 |
| 阶段 4：终局战报日志 | 8514-8534 | `Client::logMatchSettlementReport` | 打印终局树形战报日志 |
| 阶段 5：Web API 上报 | 8536-8638 | `Client::reportMatchSettlementToApi` | 组装 JSON 与异步 `POST /ladder/settle`（**原函数体 8537-8638 行原位未动，补丁零触碰签名密钥区**） |

---

## 3. Fall-Through 与提前 `return` 清单

### 3.1 L1 / L2 Fall-Through 清单

- **L1 (`logBNCSPacketDetails`)**：无跨业务块的隐式 fall-through；所有共用同一段逻辑的 `case` 组已保持在同一静态函数内。
- **L2 (`logW3GSPacketDetails`)**：存在 **4 处原基线缺失 `break;` 的 fall-through 链**，已整组封装为内部 `switch (protoId)` 的组合函数，100% 保留原有贯穿行为：
  1. `0x12 → 0x13`：`logW3GS_0x12_to_0x13_FALLTHROUGH`
  2. `0x15 → 0x16 → 0x17 → 0x18 → 0x19 → 0x1A → 0x1B`：`logW3GS_0x15_to_0x1B_FALLTHROUGH`
  3. `0x1D → 0x1E`：`logW3GS_0x1D_to_0x1E_FALLTHROUGH`
  4. `0x1F → 0x20`：`logW3GS_0x1F_to_0x20_FALLTHROUGH`

### 3.2 B1 / B2 提前 `return` 清单

- **B1 (`Client::handleW3GSPacket`)**：
  - 原 `handleW3GSPacket` 的 `switch (id)` 之后**没有任何公共收尾语句**（`switch` 闭合即函数结束）。因此各 `case` 内的提前 `return;` 与 `break;` 在语义上均直接退出 `handleW3GSPacket`，所有顶层 `case` 处理器返回 `void` 即可精确等价。
  - 在 `W3GS_REQJOIN` 内部，阶段 1（`parseAndValidateReqJoin`）和阶段 2（`allocateReqJoinSlotAndPid`）包含多处提前 `return;`（长度不足/流错误/空名/封禁/重入冷却/启动保护槽位接管/房主校验拒绝/满员/已开局/PID 枯竭），全部改为返回 `bool`（`false` 表示立即终止后续阶段，`true` 继续），在 `handleW3GS_ReqJoin` 中以 `if (!...) return;` 精确保留跳过后续阶段的语义。
  - 在 `W3GS_PONG_TO_HOST`（`handleW3GS_PongToHost`）中，原 `case` 内两处提早退出使用的是 `break;`（基线 L1889、L1898），移入独立函数后改为等价的 `return;`。
- **B2 (`Client::settleMatchResult`)**：
  - 入口守卫 2 处提前 `return;`（`m_matchSettled` 已结算、非正规模式）留在 `settleMatchResult` 顶部。
  - 阶段 1（`collectMatchPlayerStats`）的 `if (playerStatsList.isEmpty())` 提前 `return;`（基线 L8414）改为返回 `false`，由 `settleMatchResult` 的 `if (!collectMatchPlayerStats(ctx)) return;` 精确跳过阶段 2–5。

---

## 4. 行为等价验证脚本与输出摘要

等价检查脚本见 [`tools/verify_batch6a.py`](tools/verify_batch6a.py)（对拆分前后的字符串字面量多重集和语句多重集做双维度校验）：

| 补丁 | 字符串字面量（Before → After） | 语句多重集（Before / Missing / Extra） | 结论 |
|---|---|---|---|
| **L1** | `1165 (814 unique)` → `1165 (814 unique)` | `before=2502, after=2502, missing=0, extra=0` | **PASS（100% 精确一致）** |
| **L2** | `295 (215 unique)` → `295 (215 unique)` | `before=623, after=623, missing=0, extra=0` | **PASS（100% 精确一致）** |
| **B1** | `184 (166 unique)` → `184 (166 unique)` | `before=685, missing=0, extra=22`（仅 12 条 `handleW3GS_*` 分发调用 + 10 个 `ReqJoinContext` 字段声明） | **PASS（零缺失、零业务差异）** |
| **B2** | `69 (64 unique)` → `69 (64 unique)` | `before=239, missing=0, extra=6`（仅 6 个 `MatchSettlementContext` 字段声明） | **PASS（零缺失、零业务差异）** |

---

## 5. 未合并项

- 无未合并项。4 个目标函数均已完成完整拆分、等价验证、零警告编译与干净基线按序 `git apply` 校验。

---

## 6. 疑似 Bug 记录（严格不修复，仅记录供 Claude 评估）

1. **`War3Launcher/hooker/war3hook_process.cpp:3262, 3277, 3291, 3516, 3533`（`ENABLED_LOG` 关闭时编译失败）**：
   - 校验 L1+L2 在 `ENABLED_LOG` 关闭状态下的编译时，`war3hook_proto.cpp`、`war3hook_proto_bncs.cpp`、`war3hook_proto_w3gs.cpp` 三个 TU 全部 0 error / 0 warning 通过；但未改动的 `war3hook_process.cpp` 在上述 5 处未加 `#ifdef ENABLED_LOG` 保护即调用了 `logMemoryHex`，导致 `War3Hook` 全量关闭日志编译失败。
2. **`War3Launcher/hooker/war3hook_proto.cpp`（现 `war3hook_proto_w3gs.cpp`）4 处缺失 `break;`**：
   - `0x12→0x13`、`0x15→0x1B`、`0x1D→0x1E`、`0x1F→0x20` 存在贯穿行为，本批已原样保留；若并非有意为之，可由 Claude 后续补齐 `break;`。
3. **`War3Bot/src/client.cpp:1657`（现 `client_w3gs.cpp` `handleW3GS_ClientInfo`）潜在越界读**：
   - `payload[8]` 未先校验 `payload.size() > 8`，畸形短 `0x37` 包可能越界。
4. **`War3Bot/src/client.cpp:1553, 1624`（现 `client_w3gs.cpp` `handleW3GS_ChatToHost`）冗余判断与空指针风险**：
   - `if (flag == 0x10)` 分支内存在恒为 0 的 `flag == 0x20 ? 4 : 0`；
   - `else if (flag == 0x20)` 分支直接调用 `codec->toUnicode(rawMsg)`，未像 `flag == 0x10` 分支那样判空 `codec`。
5. **`War3Bot/src/client.cpp:1087-1092, 1178/1184`（现 `client_w3gs_join.cpp`）SOLO 满房日志与重复赋值**：
   - SOLO 模式满房（`slotIndex == -1`）时，先因 `-1 < 5` 打印 `"分配至近卫 Slot 0"` 再拒绝；
   - `playerData.lastResponseTime = now;` 连续赋值了两次（基线 L1178、L1184）。

---

## 7. 建议 Claude 执行的实机验证点

1. **Launcher 协议日志（L1 + L2）**：开启协议日志进战网大厅 + 进房开局，确认 BNCS 与 W3GS 日志文件名、树形前缀与包解析输出与基线一致。
2. **War3Bot W3GS 收包与进房（B1）**：覆盖普通玩家进房、房主进房、启动保护槽位接管（Launcher → War3Client）、聊天指令 `/...` 与 `-latency`、地图下载进度 (`0x3F/0x42/0x44`)、Ping/Pong (`0x46`)。
3. **War3Bot 天梯结算（B2）**：完成一局正规模式对局，确认本地库写分（或反作弊冻结）、`S_C_MATCH_RESULT` 广播、终局战报日志与 `/api/ladder/settle` 上报均与基线一致。
