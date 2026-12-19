# Refactor Batch 6h — 设计说明 (`DESIGN.md`)

- **批次**：`War3Launcher` `hooker/war3hook_jass.cpp` 按钩子拆成 4 个实现文件，零可见行为变化
- **基线**：`War3Launcher main@503ce7a`
- **不改**：`managers/`、`hooker/war3hook_ai*`、`war3hook.cpp`、`war3hook.h`、`war3hook_internal*.h`、`war3hook_offsets.cpp`、`war3hook_proto_*.cpp`、`war3hook_process*.cpp`、`loader/`、`components/`、`tester/`、`translations*/`

## 1. 模块划分

严格按任务书建议的 4 文件方案执行，无需调整分组：

| 文件 | 钩子段数 | 职责 |
|---|---:|---|
| `hooker/war3hook_jass.cpp`（保留） | 5 | `GameCameraPropertyGetter`、`GameJassVariableSetter_1` / `_2`、`GameNativeFuncEntryPoint`、`GameGxDeviceCreateResult` |
| `hooker/war3hook_jass_tooltip.cpp` | 9 | `GameSimpleButtonTexture_`、`GameShowTooltipMessage_1` … `_8` |
| `hooker/war3hook_jass_registry.cpp` | 3 | `GameStringToHandleRegEnd`、`GameHandle2AgentRegistry`、`GameCurrentUnitSelection` |
| `hooker/war3hook_jass_ping.cpp` | 4 | `GameMinimapPreferencePtr`、`GameNetCommandAllyPingXY`、`GamePreferenceWriteValue`、`GamePlayerPingProcessing` |

## 2. `static` 符号与 `war3hook_internal_jass.h` 决策

经全文件扫描，基线 `war3hook_jass.cpp` 共有 **19 个顶层 `static` 符号**（L4181–L4621），**全部位于 `GameNetCommandAllyPingXY` 段内**（镜头锁定原生函数解析、UI 目标模式 / 聊天框状态 SEH 读取、单位可见性 SEH 检查等），无一被该段以外引用：
- `s_hudLocateReq`、`g_offsetsForGameUiGlobal`、`g_offsetsForGameUiTargetMode`、`kGameUiCurrentMode`、`sehReadTargetingMode`
- `g_offsetsForGameUiChatEditBar`、`kChatEditBarOpen`、`sehReadChatOpen`
- `g_gameCameraTargetController`、`g_resetToGameCamera`、`g_gameCameraTargetPositionX`、`g_gameCameraTargetPositionY`、`resolveCameraLockNative`、`isCameraNativeCallable`、`sehCallCameraTargetController`、`sehCallResetToGameCamera`
- `g_gameIsUnitVisible`、`g_gameGetLocalPlayer`、`sehCallIsUnitVisible`

因此：
- 全部 19 个 `static` 随 `GameNetCommandAllyPingXY` 段完整迁入 `hooker/war3hook_jass_ping.cpp`，**保持 `static` 不变**；
- **不需要新建 `hooker/war3hook_internal_jass.h`**；
- COFF `dumpbin /symbols` 外部符号集合基线 144 = 拆分后 144，**增量 0**；
- 未新增任何全局变量，未改变任何全局初值与类型。

## 3. 条件编译守卫

全部 21 个段均无跨段 `#if` / `#ifdef` 块：
- 每段内的 `#if defined(_MSC_VER)` / `#elif defined(__GNUC__)` naked 跳板与目标函数同处一文件，逐字节未改；
- 文件末尾的 `#ifdef ENABLE_TEST_HOOKS`（L5089–L5119）完整位于 `GamePlayerPingProcessing` 段内，随该段整体迁入 `war3hook_jass_ping.cpp`。

## 4. `CMakeLists.txt` 与可重放脚本

- `CMakeLists.txt` 仅在 `War3Hook` 目标块的 `hooker/war3hook_jass.cpp` 下方按字母序插入 3 行：`war3hook_jass_ping.cpp`、`war3hook_jass_registry.cpp`、`war3hook_jass_tooltip.cpp`，与 Grok Batch 1g（主程序 `managers/` 块）零冲突。
- `tools/split_batch6h.py` 纯按 21 个段首注释锚点切分（无硬编码行号），并在 `core.autocrlf=true` 的 git 环境中产出标准 LF diff，同时兼容 `git apply` 与 `git apply --cached`。

## 5. 下批参考：8 个 `GameShowTooltipMessage_1..8` 合并可行性分析

已拆入 `hooker/war3hook_jass_tooltip.cpp` 的 8 个 `GameShowTooltipMessage_1..8`（共 1,107 行）结构高度同构，供下批去重参考：
- **可合并部分**：
  1. `hookGameShowTooltipMessage_N()` 与 `unhookGameShowTooltipMessage_N()` 的安装/卸载逻辑几乎完全一致，可像 `LobbyInlineHookDesc` 那样抽象为表驱动的 `TooltipInlineHookDesc` + 统一 `installTooltipInlineHook` / `uninstallTooltipInlineHook`，预计可净删 ~500 行重复代码。
  2. `doSomeThingsWhenCallGameShowTooltipMessage_N(...)` 的过滤与日志逻辑如经逐行核对参数签名一致，可收敛为一个共享分发函数 `handleShowTooltipMessage(int slotIndex, ...)`。
- **不可合并部分**：
  - 8 组 naked 汇编跳板 `jumpWhenCallGameShowTooltipMessage_1..8` 各自绑定独立的返回地址全局变量 `g_gameShowTooltipMessageReturnAddress_N` 和调用位点栈布局，必须保留各自独立的 naked 入口函数（但函数体极短，每组仅 ~25 行）。

## 6. 未合并项与疑似 bug（原样保留，未改）

- **未合并项**：无（全部 21 段按计划完成拆分）。
- **留意项**：`H1-hook-jass-split.diff` 在 `git apply` 时有 2 处 `new blank line at EOF` 提示，来自基线两处段尾原有空行，为保证段逐字节完全一致未作改动（exit=0）。

## 7. 实机验证清单（合入后由 Claude 执行；任一项不通过则整批不合入）

- 1.27、1.24.4、1.26 各起一次：`War3Hook.log` 安装段「全部成功」、0 失败，卸载段同数。
- `Scripts\Start-AiGame.ps1 -Hero cm`：进局后鼠标悬停物品 / 技能出提示框（验证 `ShowTooltipMessage`）、选中单位（验证 `CurrentUnitSelection`）、`minimap ping` 一次（验证 `NetCommandAllyPingXY`）、`minimap move` 一次。
- `War3Bot\test\scripts\Test-RoomFlow`、`Test-RoomCommands`。
