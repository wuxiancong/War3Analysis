# Batch 6l 拆分设计文档（`DESIGN.md`）

- 任务：`L1` — 将 `War3Launcher/hooker/war3hook_proto_w3gs.cpp`（2,118 行）按 W3GS（`0xF7`）协议包号区间拆分为 3 个 `.cpp` 与 1 个内部头文件 `hooker/war3hook_internal_w3gs.h`
- 基线：`War3Launcher main@1d562b3`
- 原则：纯机械搬移、零可见行为变化、不改公共头 `war3hook.h`、不顺手修逻辑

---

## 1. 拆分方案与规模分布

原文件 `hooker/war3hook_proto_w3gs.cpp` 全部位于 `#ifdef ENABLED_LOG … #endif` 守卫内，包含 62 个按包号升序排列的 `static void logW3GS_0xNN_*` 解析函数与末尾 1 个 `logW3GSPacketDetails` 分派器（71 个 `case` 标签，其中 4 组 fallthrough 合并调用共 13 个包号：`0x12..0x13`、`0x15..0x1B`、`0x1D..0x1E`、`0x1F..0x20`），无任何文件级静态变量、匿名命名空间或函数内部 `#if`。

按包号区间切分后，单个文件体量从 2,118 行降至 591–813 行：

| 文件 | 协议区间与职责 | 函数数 | 拆分后行数 |
|---|---|---:|---:|
| `hooker/war3hook_proto_w3gs.cpp`（保留） | `0x01..0x0B` 房间 Ping、加入、槽位、玩家信息/离开/加载、倒计时 + `logW3GSPacketDetails` 分派器 | 11（`static`）+ 1 分派器 | 591 |
| `hooker/war3hook_proto_w3gs_game.cpp` | `0x0C..0x2E` 游戏内动作、聊天、卡顿、踢人、离开、加载完成、开始、心跳、掉线请求 | 26 | 813 |
| `hooker/war3hook_proto_w3gs_net.cpp` | `0x2F..0x48` 局域网搜索/建房/刷新、P2P Ping/Pong、客户端信息、地图校验与下载、`INCOMING_ACTION2` | 25 | 729 |
| `hooker/war3hook_internal_w3gs.h`（新增） | 51 个跨编译单元 `logW3GS_*` 函数声明（`#pragma once` + `#include "war3hook_internal.h"` + `#ifdef ENABLED_LOG`，分 2 组标注归属文件） | 51 声明 | 63 |

### 1.1 符号与头文件设计

- 留在保留文件的 11 个函数保持 `static`，仅在 `war3hook_proto_w3gs.cpp` 内可见。
- 搬入 `war3hook_proto_w3gs_game.cpp`（26 个）与 `war3hook_proto_w3gs_net.cpp`（25 个）的共 **51** 个函数去掉 `static`，由 `split_batch6l.py` 自动从定义行派生声明写入 `hooker/war3hook_internal_w3gs.h`。
- 全仓库 `grep` 已确认 `logW3GS_` 仅出现于 `war3hook_proto_w3gs.cpp`（124 处命中 = 62 定义 + 62 调用），零符号冲突风险。

### 1.2 `CMakeLists.txt` 变更边界

- 仅修改 `War3Hook` 目标块（照 Batch 6k 登记 `war3hook_internal_bncs.h` 的方式）：
  - 在 `hooker/war3hook_internal_bncs.h` 后新增 `hooker/war3hook_internal_w3gs.h`；
  - 在 `hooker/war3hook_proto_w3gs.cpp` 后按字母序新增 `hooker/war3hook_proto_w3gs_game.cpp` 与 `hooker/war3hook_proto_w3gs_net.cpp`。
- 完全不触碰主程序 `PROJECT_SOURCES` 与 `managers/`，与同期 Grok Batch 1k（`managers/NetworkManager_Responses.cpp` 拆分）零上下文冲突。

---

## 2. 实机验证清单（供 Claude 合入后执行）

1. **三版本注入与钩子安装验证**：
   - 分别启动 War3 **1.27**、**1.24.4**、**1.26** 各一次；
   - 检查启动器 / `hook.dll` 日志：钩子安装段均显示「全部成功」、**0 失败**（与 `1d562b3` 基线一致）。
2. **W3GS 协议日志回归比对**：
   - 依次执行建房、进房、开局（可运行 `War3Bot\test\scripts\Test-RoomFlow.ps1`、`Scripts\Start-AiGame.ps1 -Hero cm`）并在局内发送一句 `say` 聊天；
   - 检查 hook 协议日志，确认三个拆分文件对应的关键包名均正常出现：
     - `war3hook_proto_w3gs.cpp`：`W3GS_SLOTINFOJOIN`、`W3GS_SLOTINFO`、`W3GS_COUNTDOWN_START` / `W3GS_COUNTDOWN_END`
     - `war3hook_proto_w3gs_game.cpp`：`W3GS_INCOMING_ACTION`、`W3GS_OUTGOING_KEEPALIVE`、`W3GS_CHAT_TO_HOST`
     - `war3hook_proto_w3gs_net.cpp`：`W3GS_MAPCHECK`（及房间搜索/P2P 包）
   - 与拆分前同一流程的日志比对包名集合（脱敏，只比包名、不贴字段值或玩家名），确认完全一致。
