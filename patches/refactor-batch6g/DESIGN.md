# Refactor Batch 6g — 设计说明 (`DESIGN.md`)

- **批次**：`War3Launcher` `hooker/war3hook_process.cpp` 按主题拆成 6 个实现文件，零可见行为变化
- **基线**：`War3Launcher main@7eb7b1b`
- **不改**：`managers/`、`hooker/war3hook_ai*`、`war3hook.cpp`、`war3hook.h`、`war3hook_internal*.h`、`war3hook_offsets.cpp`、`war3hook_proto_*.cpp`、`loader/`、`components/`、`translations*/`、`tester/`

## 1. 模块划分与微调说明

严格沿用任务书的 6 文件方案，并在两处边界做了清晰归类：

| 文件 | 职责 |
|---|---|
| `hooker/war3hook_process.cpp`（保留） | 内存管理（`makePagesExecutable` / `restoreExecutablePages`）、Ix86ver1（含 MSVC / MinGW 双分支 naked 跳板 `jumpWhenGetCheckRevisionProcAddress`、`jumpBeforeIx86ver1JumpNewPage` 与其目标 `modifyBeforeIx86ver1JumpNewPage`）、进程与模块管理（`getProcessIdByName` … `readWar3Data`） |
| `hooker/war3hook_process_room.cpp` | 房间 / 列表框 / 地图命令状态（`getListBoxNodeByIndex`、`leaveRoomCleanup` … `getGameUserName`，含 `#ifdef DISABLED_FAST` 完整块）以及房间名 / 主机命令工具（`isTargetMapCommand` … `setJoinRoomEditBox`） |
| `hooker/war3hook_process_util.cpp` | 字符串编码转换（`utf8ToWide` … `pidToSlotIndex`）与安全读写 / 内存探测（`safeCopyString` … `pathContainsWord`，含 `#ifndef DISABLED_HOOK` 完整块） |
| `hooker/war3hook_process_hero.cpp` | 英雄路径/图标查询（`findHeroIndexByPath` … `findHeroIconSourceByUnitId`）、Native 调用栈与 JASS 标签（`popNativeFuncCall` … `traceHandles`，含 `#ifdef ENABLED_TRACE_HANDLES` 完整块）、英雄/队伍/NM/CM 判定（`getDotaHeroNameByUnitId` … `processCmDraftHeroArray`）、选人命令（`canLocalPlayerPickHeroNow` … `requestTavernSelectByIndex`）、游戏模式与 NM 队伍同步（`recordXlBanFromSync` … `updateGameModeAndNotify`） |
| `hooker/war3hook_process_commands.cpp` | 聊天命令（`handleUnhostCommand` / `handleHostCommand` / `handleLatencyCommand` / `handleMinimapCommand`）、`-buy` 商店购买、`-move` 点地移动与动作队列、`handleShopCommand` … `isNotWord` |
| `hooker/war3hook_process_version.cpp` | 魔兽争霸版本与窗口（`isWar3Exe` … `detectAndSetWar3Version`）及紧随文件末尾的 `getMainMenuDescendantDepth`（放在同一连续切片中，避免切出 20 行零碎片段） |

## 2. `static` 符号与 `war3hook_internal_process.h` 决策

经全文件扫描，基线 `war3hook_process.cpp` 共有 **25 个顶层 `static` 符号**（全局状态与内部辅助函数），**全部集中在 L2959–L3538 的 `-buy` 与 `-move` 连续区间内**，无一被该区间以外的函数引用：

- `-buy` 组（13 个）：`g_pendingItemBuyIndex`、`g_pendingItemBuyShopInstance`、`g_itemShopMutex`、`g_itemShopInstances`、`g_itemShopLastCaptureTick`、`g_unitObjectTypeMutex`、`g_unitObjectTypeMap`、`g_dataLenForItemBuyAction`、`g_dataBufferForItemBuyAction`、`fourCcToUnitId`、`g_localHeroUnitTypeId`、`lookupUnitObjectType`、`enqueueItemBuyRawAction`
- `-move` 组（12 个，含 1 处前置声明）：`resolveLocalHeroObjectIds`（前置声明 + 定义）、`g_pendingUnitMoveX`、`g_pendingUnitMoveY`、`g_pendingUnitMoveOrderId`、`g_dataLenForUnitMoveAction`、`g_dataBufferForUnitMoveAction`、`g_queuedPlayerActionMutex`、`g_queuedPlayerActions`、`callEnqueuePlayerActionEx`、`g_queuedActionGeneration`、`parseUnitMoveArgs`

因为全部 25 个 `static` 均完整归入 `hooker/war3hook_process_commands.cpp`，且所有跨文件调用的普通函数均已在现有 `hooker/war3hook_internal.h` 体系中声明：
- **不需要新建 `hooker/war3hook_internal_process.h`**；
- **没有任何 `static` 被改为外部链接**（COFF `dumpbin /symbols` 外部符号基线 175 = 拆分后 175，增量 0）；
- **未新增任何全局变量**，未改变任何全局初值与类型。

## 3. 条件编译守卫

全部顶层条件编译块均完整落在各自目标文件内，**未切开任何 `#ifdef` 块，也无需补写额外的 `#ifdef` / `#endif`**：
- `#if defined(_MSC_VER)` / `#elif defined(__GNUC__)`（2 处 naked 跳板）：留在 `war3hook_process.cpp`。
- `#ifdef DISABLED_FAST`（`checkRoomStateAndLog` + `getCustomGameRoomState`）：完整进入 `war3hook_process_room.cpp`。
- `#ifdef ENABLED_TRACE_HANDLES`（`traceHandles`）：完整进入 `war3hook_process_hero.cpp`。
- `#ifndef DISABLED_HOOK`（`checkNetClientObject`）：完整进入 `war3hook_process_util.cpp`。

## 4. 可重放脚本 `tools/split_batch6g.py`

- 全部 12 个切片均按唯一函数签名 / 分节注释锚点定位，不依赖行号；若基线前进导致任一锚点消失或重复，脚本立即报错退出（不猜测）。
- `CMakeLists.txt` 锚定 `hooker/war3hook_process.cpp`，在其下方按文件名排序插入 5 个新 `.cpp`，仅改动 `War3Hook` 目标块（~372 行），与 Grok Batch 1f（~567 行）零冲突。

## 5. 未合并项与疑似 bug（原样保留，未改）

- **未合并项**：无。
- **留意项（原样保留）**：
  1. `war3hook_process_commands.cpp` 中的 `resolveLocalHeroObjectIds` 在 `executePendingItemBuy` 前有一处 `static` 前置声明，在 `-move` 段给出定义；两者仍在同一翻译单元，编译与链接语义不变。
  2. `getMainMenuDescendantDepth` 归入 `war3hook_process_version.cpp`（原紧跟 `detectAndSetWar3Version` 之后），已在 `war3hook_internal.h` 声明，不影响任何调用方。

## 6. 实机验证清单（合入后由 Claude 执行；任一项不通过则整批不合入）

- 1.27、1.24.4、1.26 各起一次：`War3Hook.log` 安装段「全部成功」、0 失败，卸载段同数；1.24.4 / 1.26 验证走 Ix86ver1 跳板。
- `Scripts\Start-AiGame.ps1 -Hero cm`（建房、进局、选人）。
- `War3Bot\test\scripts\` 下 `Test-RoomFlow`、`Test-RoomCommands`、`Test-HoldSlot`、`Test-ReadyColor`（房间命令、`/host` `/unhost`）。
- 进局后 RemoteControl `buy` / `move` 各发一次（`-buy` / `-move` 管道），日志与改前一致。
