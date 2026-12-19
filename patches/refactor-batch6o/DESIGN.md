# Batch 6o 拆分设计文档（`DESIGN.md`）

- 任务：`O1` — 将 `War3Launcher/hooker/war3hook_ui_bnet.cpp`（2,269 行）按战网界面拆分为 4 个 `.cpp` 文件
- 基线：`War3Launcher main@26889a3`
- 原则：纯机械搬移、零可见行为变化、**不新建头文件**、不改 `war3hook_internal*.h` / `war3hook.h`、不顺手修逻辑

---

## 1. 拆分方案与规模分布

原文件 `hooker/war3hook_ui_bnet.cpp` 包含 11 段结构高度一致的战网界面 Hook 实现（每段含 `hookXxx`、`unhookXxx`、MSVC/GNUC 双分支内联汇编 `jump*`、`doSomeThingsBeforeCallXxx`，其中 6 段虚表钩子另含 `modifyXxxRenderAddress`），全文件共 55 个顶层定义（39 个普通非 `static` 函数 + 14 个 naked `jump*` 函数 + 1 个 `static` 辅助函数 `isGameDllCodeAddress` + 1 个 `static` 状态变量 `s_gameBattleNetRoomRenderFrameIsMethod`）。

开工前已检查 `hooker/war3hook_ui_bnet*`，仅存在原文件，新增 3 个文件零撞名。两个文件级 `static` 仅在 `GameBattleNetRoomVtable_` 段内使用，随该段整块迁入 `war3hook_ui_bnet_room.cpp` 并保持 `static`；其余非 `static` 函数均已在 `hooker/war3hook*.h` 声明，无需新头文件。

按 3 个横幅锚点切分后，单文件体量从 2,269 行降至 468–698 行：

| 文件 | 基线行区间 | 拆分后行数 | 包含段（11 段） | 顶层定义数 |
|---|---|---:|---|---:|
| `hooker/war3hook_ui_bnet.cpp`（保留） | L1..619 | 619 | `GameBnetMainUIHideFrames`、`GameBnetMainUIBackground`、`GameBnetChatUIHideFrames`、`GameBnetJoinUIHideFrames`（4 个界面隐藏/背景钩子） | 19（含 7 个 naked `jump*`） |
| `hooker/war3hook_ui_bnet_login.cpp` | L620..1082 | 468 | `GameBnetLoginUIInitFocus`、`GameConnectDialogVtable_`（登录焦点、连接对话框） | 9（含 2 个 naked `jump*`） |
| `hooker/war3hook_ui_bnet_chat.cpp` | L1083..1775 | 698 | `GameBattleNetMainVtable_`、`GameBattleNetChatVtable1`、`GameBattleNetChatVtable2`（战网主界面与聊天虚表） | 15（含 3 个 naked `jump*`） |
| `hooker/war3hook_ui_bnet_room.cpp` | L1776..2269 | 499 | `GameBattleNetJoinVtable_`、`GameBattleNetRoomVtable_`（加入与房间虚表，含 2 个 `static`） | 12（含 2 个 naked `jump*` + 2 `static`） |

---

## 2. 后续重构可行性建议：11 段重复 hook / unhook / 虚表替换样板

> 本批严格执行零行为变化，未改动任何函数体或内联汇编；以下评估供后续批次参考。

1. **`unhook*` 样板**：全部 11 个 `unhookXxx()` 均为单行调用通用卸载辅助或写回原字节，极易用统一描述结构 `InlineHookSpec` 表格化，但需注意外部（`war3hook.cpp` / `war3hook_game.cpp`）按函数名调用的接口兼容。
2. **`hook*` 安装样板**：11 段 `hookXxx()` 共享「查找特征码 → 备份原始字节 → 分配 Trampoline → 写入 `0xE9` 相对跳转 → 记录日志」流程，约 70% 代码重复；可抽出统一的 `installInlineHook(const InlineHookDesc &desc)` 辅助函数，把各段缩减为声明式配置 + 业务回调 `doSomeThingsBeforeCall*`。
3. **虚表渲染槽替换样板（6 段）**：`modify*RenderAddress` 逻辑高度相似（校验虚表指针与槽位偏移 → `VirtualProtect` → 替换渲染回调 → 恢复保护），但各界面保存的原始指针变量与防重入标志（如 `s_gameBattleNetRoomRenderFrameIsMethod`）略有差异，建议抽成带上下文结构体的轻量 helper 函数，而非宏。
4. **内联汇编 `jump*`（MSVC + GNUC 双分支）**：涉及寄存器保存、栈帧平衡与 `jmp` 跳回 Trampoline，与编译器 ABI 强耦合，**不建议**强行宏化或合并，保持独立 naked 函数最安全、易调试。

---

## 3. `CMakeLists.txt` 变更边界

- 仅修改 `War3Hook` 目标块：在 `hooker/war3hook_ui_bnet.cpp` 下按字母序新增 `war3hook_ui_bnet_chat.cpp`、`war3hook_ui_bnet_login.cpp`、`war3hook_ui_bnet_room.cpp`。
- 完全不触碰 `PROJECT_SOURCES` 与 `managers/`，与同期 Grok Batch 1n（`managers/NetworkManager_Helpers.cpp` 拆分）零上下文冲突。

---

## 4. 实机验证清单（供 Claude 合入后执行）

1. **三版本注入与钩子安装验证**：
   - 分别启动 War3 **1.27**、**1.24.4**、**1.26** 各一次；
   - 检查启动器 / `hook.dll` 日志：钩子安装段 **0 失败**，钩子个数与 `26889a3` 基线一致（上述 11 段全部安装成功）。
2. **战网全界面与对局流程回归**：
   - 依次进入战网主界面、聊天频道、自定义游戏加入界面、建房进房（运行 `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`），确认界面隐藏与渲染替换正常；
   - 运行 `Scripts\Start-AiGame.ps1 -Hero cm` 正常进局。
3. **卸载路径与退出稳定性**：
   - 正常退出 Launcher 一次（走 `unhook*` 卸载路径），确认无崩溃转储（crash dump）。
