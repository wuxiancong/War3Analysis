# Refactor Batch 6f：War3Launcher `war3hook_lobby.cpp` 与 `war3hook_ui.cpp` 按钩子拆分

- **分析模型**：Gemini 4 Neon
- **分析目的**：按功能阶段将 `War3Launcher/hooker/war3hook_lobby.cpp`（6,150 行 / 34 段）与 `hooker/war3hook_ui.cpp`（5,741 行 / 30 段）拆分为 8 个高内聚实现文件 + 1 个内部共享头，保持零可见行为变化，并以可 `git apply` 的补丁交付。
- **命名**：`refactor-batch6f-hook-lobby-ui-split.md`（导图：`refactor-batch6f-hook-lobby-ui-split-mindmap.md`）
- **分析时间**：2026-12-18

## 拆分总览

基线 `War3Launcher main@58e723c`。

| 补丁 | 文件 | 物理行数 | 钩子段数 | 职责 |
|---|---|---:|---:|---|
| J1 | `hooker/war3hook_internal_lobby.h` | 35 | — | `LobbyInlineHookDesc` 结构体与 `install/uninstallLobbyInlineHook` 声明 |
| J1 | `hooker/war3hook_lobby.cpp`（保留） | 2,126 | 14 | 房内聊天/进离通知、房间与对局 NetEvent、槽位文本、广播、地图校验、临界区包装及共享辅助实现 |
| J1 | `hooker/war3hook_lobby_bnet.cpp` | 863 | 5 | 登录邮箱面板、密码错误/启动弹窗过滤、密码大小写与非法字符 |
| J1 | `hooker/war3hook_lobby_ingame.cpp` | 1,028 | 4 | 局内事件分发、动作入队、局内聊天对象与局内网络动作 |
| J1 | `hooker/war3hook_lobby_list.cpp` | 2,121 | 11 | 大厅公告/热键/聊天、进自定义游戏、房间列表填充、建房/加房与建主使能 |
| J2 | `hooker/war3hook_ui.cpp`（保留） | 1,041 | 6 | 进程清理、窗口销毁、全局配置浮点/常量字符串/命中测试/帧定义查找 |
| J2 | `hooker/war3hook_ui_bnet.cpp` | 2,269 | 11 | 战网主界面/聊天/加入/登录 UI 与连接/主界面/聊天/加入/房间 vtable |
| J2 | `hooker/war3hook_ui_ingame.cpp` | 1,228 | 6 | 房间倒计时、加载进度、局内主界面/聊天输入框/镜头 vtable |
| J2 | `hooker/war3hook_ui_mainmenu.cpp` | 1,218 | 7 | 主菜单初始化、战网禁用、隐藏/注销/锁定计数/透明度检查与 Frame vtable |

## 关键技术细节

1. **共享内部符号最小化**：`war3hook_lobby.cpp` 仅将 `installLobbyInlineHook` / `uninstallLobbyInlineHook` 改为外部链接并声明在 `war3hook_internal_lobby.h`；其余 32 个 `static` 符号（30 个 `kHookDesc_*`、`findGameDialogKeyBeforeCall`、`isSilentSkippableGameDialogKey`）与 `war3hook_ui.cpp` 的 2 个 `static`（`s_gameBattleNetRoomRenderFrameIsMethod`、`isGameDllCodeAddress`）全部随所属段保留内部链接。
2. **跨段预处理守卫等价**：基线 `war3hook_lobby.cpp` 在 `L5030` 起用 `#ifndef DISABLED_HOOK` 包住了末尾 6 个段，分别落入 `war3hook_lobby_list.cpp` 与 `war3hook_lobby.cpp`。拆分时在两文件均对对应 3 段完整包裹 `#ifndef DISABLED_HOOK` / `#endif`，且把紧贴段首的 4 个单段 `#ifdef` 随段迁移，使 64/64 段预处理守卫栈 100% 等价。
3. **双编译器验证**：MSVC 32-bit Release（`/GL` 全量构建 + `/GL-` COFF 真实 `dumpbin /symbols` 符号比对）与 MinGW 32-bit Release（8 个改动 `.cpp.obj` 独立编译）全部 0 error、0 新增警告，验证了 MSVC 与 GNU `__asm__` naked 跳板在两套工具链下均无回归。

## 校验结论

- `verify_batch6f.py` 全部门禁 PASS：64/64 段连续逐字节等价、64/64 段预处理守卫栈一致、282/282 源函数定义一致、COFF 外部符号 J1 `143 -> 145`（仅多 2 个共享辅助）/ J2 `154 -> 154`（0 增量）、字符串字面量 J1 `1212/1212` & J2 `1238/1238`、全部文件 UTF-8 无 BOM + CRLF。
- 补丁与详细记录交付在 `War3Analysis/patches/refactor-batch6f/`，实机回归留给 Claude 执行。
