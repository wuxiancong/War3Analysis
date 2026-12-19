# Batch 6p 拆分设计文档（`DESIGN.md`）

- 任务：`P1` — 将 `War3Launcher/hooker/war3hook_lobby_list.cpp`（2,121 行）按钩子拆分为 3 个 `.cpp` 文件
- 基线：`War3Launcher main@1a15247`
- 原则：纯机械搬移、零可见行为变化、**不新建头文件**、不改 `war3hook_internal*.h` / `war3hook.h`、不顺手修逻辑

---

## 1. 拆分方案与规模分布

原文件 `hooker/war3hook_lobby_list.cpp` 包含 11 段战网大厅钩子实现（每段以 3 行 `// ====` 横幅开头），其中前 10 段各带 1 个 `static const LobbyInlineHookDesc kHookDesc_*` 描述结构体（仅在本段 `hook*` / `unhook*` 内引用），最后 3 段（`GameCustomGameCreateRoom`、`GameCustomGameEnableHost`、`CompletedGamesListUpdate`）整体包在 `#ifndef DISABLED_HOOK … #endif`（L1376..2121）之内。

开工前已检查 `hooker/war3hook_lobby_list*`，仅存在原文件，新增 2 个文件零撞名。全部非 `static` 函数均已在 `hooker/war3hook*.h` 中声明，无需新建头文件。

按 2 个唯一锚点（`// GameCustomGameJoinMyRoom Hook 实现` 横幅首行、`#ifndef DISABLED_HOOK`）切分后，单文件体量从 2,121 行降至 587–793 行：

| 文件 | 基线行区间 | 拆分后行数 | 包含段（11 段） | 顶层定义数 |
|---|---|---:|---|---:|
| `hooker/war3hook_lobby_list.cpp`（保留） | L1..587 | 587 | `GameLobbyNewsInformation`、`GameLobbyHotkeyRebinding`、`GameLobbySendChatMessage`、`GameLobbyEnterCustomGame` | 21（17 函数 + 4 `kHookDesc_*`） |
| `hooker/war3hook_lobby_list_rooms.cpp` | L588..1375 | 793 | `GameCustomGameJoinMyRoom`、`GameCustomGameFillMyList`、`GameGetFirstVisibleIndex`、`GameNetEventGetAdvListEx` | 20（16 函数 + 4 `kHookDesc_*`） |
| `hooker/war3hook_lobby_list_host.cpp` | L1376..2121 | 751 | `#ifndef DISABLED_HOOK` 整块：`GameCustomGameCreateRoom`、`GameCustomGameEnableHost`、`CompletedGamesListUpdate` | 15（13 函数 + 2 `kHookDesc_*`） |

---

## 2. 后续重构可行性建议：11 段 hook / unhook 样板

> 本批严格执行零行为变化，未改动任何函数体、描述表或内联汇编；以下评估供后续批次参考。

1. **已具备良好抽象基础**：前 10 段已经统一使用 `LobbyInlineHookDesc` + `installLobbyInlineHook` / `uninstallLobbyInlineHook`，各段的 `hook*()` 与 `unhook*()` 已收口为 3 行样板，唯一尚未并入的是第 11 段 `CompletedGamesListUpdate`（因存在 `DISABLED_FAST` 分支与手工安装路径）。
2. **可选进一步收口**：后续若需减少样板，可用 `DEFINE_LOBBY_HOOK_PAIR(Name)` 宏生成 `hook<Name>()` / `unhook<Name>()` 包装，或将 `CompletedGamesListUpdate` 的标准路径对齐到 `LobbyInlineHookDesc`；但 `jumpWhenCall*`（MSVC + GNUC 双分支 naked 内联汇编）与 `doSomeThingsBeforeCall*` 含大量寄存器约定与协议字段处理，**不建议**宏化。

---

## 3. `CMakeLists.txt` 变更边界

- 仅修改 `War3Hook` 目标块：在 `hooker/war3hook_lobby_list.cpp` 下按字母序新增 `hooker/war3hook_lobby_list_host.cpp` 与 `hooker/war3hook_lobby_list_rooms.cpp`。
- 完全不触碰 `PROJECT_SOURCES` 与 `managers/`，与同期 Grok Batch 1o（`managers/RoomManager_Receive.cpp` 拆分）零上下文冲突。

---

## 4. 实机验证清单（供 Claude 合入后执行）

1. **三版本注入与钩子安装验证**：
   - 分别启动 War3 **1.27**、**1.24.4**、**1.26** 各一次；
   - 检查启动器 / `hook.dll` 日志：钩子安装段 **0 失败**，钩子个数与 `1a15247` 基线一致，本文件 11 个钩子全部安装成功。
2. **大厅列表、建房与开局回归**：
   - 进入战网大厅、自定义游戏列表、建房与进房（运行 `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-HoldSlot.ps1`），确认房间列表填充与建房/开主机功能正常；
   - 运行 `Scripts\Start-AiGame.ps1 -Hero cm` 正常进局。
3. **卸载路径与退出稳定性**：
   - 正常退出 Launcher 一次（走 `unhook*` 卸载路径），确认无崩溃转储（crash dump）。
