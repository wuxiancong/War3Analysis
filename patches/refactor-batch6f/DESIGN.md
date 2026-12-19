# Refactor Batch 6f — 设计说明 (`DESIGN.md`)

- **批次**：`War3Launcher` `hooker/war3hook_lobby.cpp`（J1）与 `hooker/war3hook_ui.cpp`（J2）按钩子拆文件，零可见行为变化
- **基线**：`War3Launcher main@58e723c`
- **不改**：`hooker/war3hook_ai*`、`war3hook.cpp`、`war3hook.h`、`war3hook_offsets.cpp`、`war3hook_engine.cpp`、`war3hook_game.cpp`、`loader/`、`managers/`、`components/`、`translations*/`

## 1. 模块划分

严格按照任务书分组方案执行，无需调整分组：

- **J1（`war3hook_lobby.cpp`，34 段 → 4 个 `.cpp` + 1 个共享内联头）**：
  - `hooker/war3hook_internal_lobby.h`：`struct LobbyInlineHookDesc` 与 `installLobbyInlineHook` / `uninstallLobbyInlineHook` 声明。
  - `hooker/war3hook_lobby_ingame.cpp`（4 段）：`GameEventDispatchInGame_`、`GameEnqueuePlayerAction_`、`GameChatRecipientInGame_`、`GameNetEventInGameAction`。
  - `hooker/war3hook_lobby_bnet.cpp`（5 段）：`GameBnetLoginEmailPanel_`、`GameBnetBadPassDialog__`、`GameLogPasswordMixedCase`、`GameRegPasswordMixedCase`、`GameValidateIllegalChars`。
  - `hooker/war3hook_lobby_list.cpp`（11 段）：`GameLobbyNewsInformation`、`GameLobbyHotkeyRebinding`、`GameLobbySendChatMessage`、`GameLobbyEnterCustomGame`、`GameCustomGameJoinMyRoom`、`GameCustomGameFillMyList`、`GameGetFirstVisibleIndex`、`GameNetEventGetAdvListEx`、`GameCustomGameCreateRoom`、`GameCustomGameEnableHost`、`CompletedGamesListUpdate`。
  - `hooker/war3hook_lobby.cpp`（保留 14 段 + `installLobbyInlineHook` / `uninstallLobbyInlineHook` 实现）：房间内聊天/进离通知、房间与对局 NetEvent、槽位文本、广播、地图校验、临界区包装。
- **J2（`war3hook_ui.cpp`，30 段 → 4 个 `.cpp`）**：
  - `hooker/war3hook_ui_mainmenu.cpp`（7 段）：主菜单 UI 初始化、禁用战网、隐藏、注销、锁定计数、透明度检查、主菜单 Frame vtable。
  - `hooker/war3hook_ui_bnet.cpp`（11 段）：战网主界面/聊天/加入/登录 UI 与连接弹窗/主界面/聊天/加入/房间 vtable。
  - `hooker/war3hook_ui_ingame.cpp`（6 段）：房间倒计时、加载进度、局内主界面/聊天输入框/镜头 vtable。
  - `hooker/war3hook_ui.cpp`（保留 6 段）：进程清理、窗口销毁、全局配置浮点/常量字符串/命中测试/帧定义查找。

## 2. 共享内部符号与由内部链接改为外部链接的清单

| 符号 | 原位置 | 新位置 | 链接属性变化 |
|---|---|---|---|
| `struct LobbyInlineHookDesc` | `war3hook_lobby.cpp` 顶部匿名命名空间 | `hooker/war3hook_internal_lobby.h` | 类型定义移至共享内部头 |
| `installLobbyInlineHook(const LobbyInlineHookDesc &d)` | `war3hook_lobby.cpp` 顶部匿名命名空间 | 声明进 `war3hook_internal_lobby.h`，实现留 `war3hook_lobby.cpp` | 内部链接 → 外部链接 |
| `uninstallLobbyInlineHook(const LobbyInlineHookDesc &d)` | `war3hook_lobby.cpp` 顶部匿名命名空间 | 声明进 `war3hook_internal_lobby.h`，实现留 `war3hook_lobby.cpp` | 内部链接 → 外部链接 |

其余所有 `static` 符号均严格留在各自单段 / 单文件内，**未改为外部链接，也未新增任何全局变量**：
- `war3hook_lobby.cpp` 全部 30 个 `static const LobbyInlineHookDesc kHookDesc_*` 各自随所属段迁入目标文件。
- `findGameDialogKeyBeforeCall`、`isSilentSkippableGameDialogKey` 仅在 `GameBnetBadPassDialog__` 内调用，随该段进入 `war3hook_lobby_bnet.cpp`（仍为 `static`）；`logAutoLoginPasswordBoxState` 本来就是普通函数，随同该段迁入 `war3hook_lobby_bnet.cpp`。
- `war3hook_ui.cpp` 的 2 个 `static`（`s_gameBattleNetRoomRenderFrameIsMethod`、`isGameDllCodeAddress`）仅在 `GameBattleNetRoomVtable_` 内使用，随该段进入 `war3hook_ui_bnet.cpp`（仍为 `static`）。

## 3. 预处理条件编译守卫处理（关键说明）

基线 `war3hook_lobby.cpp` 中有 5 处条件编译指令紧贴在段首 `// ===` 上方，其中 `#ifndef DISABLED_HOOK`（L5030–L6150）跨 6 个段（分别落入 `war3hook_lobby_list.cpp` 与 `war3hook_lobby.cpp`）：
- `#ifdef ENABLED_PASSWORD_MIXED_CASE` → 完整随 `GameLogPasswordMixedCase` + `GameRegPasswordMixedCase` 迁入 `war3hook_lobby_bnet.cpp`。
- `#ifdef ENABLED_PLAYERNAME_COLORFUL` → 完整随 `GameUpdateSlotTextFrames` 留在 `war3hook_lobby.cpp`。
- `#ifdef ENABLED_ALLMESSAGE_COLORFUL` → 完整随 `GameValidateIllegalChars` 迁入 `war3hook_lobby_bnet.cpp`。
- `#ifdef BROADCASTING` → 完整随 `GameNetEventBroadcasting` 留在 `war3hook_lobby.cpp`。
- `#ifndef DISABLED_HOOK` → 在 `war3hook_lobby_list.cpp` 中包住 `GameCustomGameCreateRoom` / `GameCustomGameEnableHost` / `CompletedGamesListUpdate`，同时在 `war3hook_lobby.cpp` 中包住 `GameNetEventBroadcasting` / `GameNetEventCheckMapSize` / `EnterCriticalSectionWrap`，保证全部 34 个段在预处理器中的守卫栈 100% 等价（已通过 `verify_batch6f.py` Gate 2b 校验）。

## 4. `CMakeLists.txt` 登记

- J1：在 `hooker/war3hook_internal_runtime.h` 后登记 `hooker/war3hook_internal_lobby.h`；在 `hooker/war3hook_lobby.cpp` 后按字母序登记 `war3hook_lobby_bnet.cpp`、`war3hook_lobby_ingame.cpp`、`war3hook_lobby_list.cpp`。
- J2：在 `hooker/war3hook_ui.cpp` 后按字母序登记 `war3hook_ui_bnet.cpp`、`war3hook_ui_ingame.cpp`、`war3hook_ui_mainmenu.cpp`。

## 5. 未合并项与疑似 bug（原样保留，未改）

- **未合并项**：无（全部 64 段 100% 按计划拆分）。
- **疑似 bug / 值得留意（原样保留）**：
  1. `war3hook_lobby.cpp` 基线文件在 `L5030` 起用 `#ifndef DISABLED_HOOK` 包住了末尾 6 个段，但 `GameCustomGameEnableHost` 内层又嵌套了多组 `#ifdef SET_NET_ROUTER_*` / `#ifdef INI_NET_ROUTER_TO_CLIENT` / `#ifdef SET_NET_CLIENT_HOST_MODE`，嵌套层级较深；本批严格原样保留未改。
  2. 基线中有 1 行带尾随空白及若干段尾空行（导致 `git apply` 提示 whitespace warning，但 exit=0），为保证逐字节搬移等价未做清理。

## 6. 实机验证清单（合入后由 Claude 执行；任一项不通过则整批不合入）

- `Scripts\Start-AiGame.ps1 -Hero cm`（启动、自动登录、建房、进局完整走过主菜单 / 战网 / 大厅 / 房间 / 局内钩子）。
- `War3Bot\test\scripts\` 下 `Test-RoomFlow`、`Test-RoomCommands`、`Test-HoldSlot`、`Test-ReadyColor`、`Test-ChatTranslate`、`Test-ChatTranslateSend`。
- 核对 `War3Hook.log` 安装段每个钩子均为 `[OK ✅]`，卸载段同样，与改前一局逐行对比钩子安装/卸载列表顺序一致。
- 1.24.4、1.26 各启动一次核对安装段（这两版走 6 字节入口路径）。
