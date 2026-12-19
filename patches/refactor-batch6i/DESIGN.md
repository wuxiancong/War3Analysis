# Refactor Batch 6i — 设计说明 (`DESIGN.md`)

- **批次**：`War3Launcher` `hooker/war3hook_engine.cpp` 按子系统拆成 5 个实现文件，零可见行为变化
- **基线**：`War3Launcher main@303f902`
- **不改**：`managers/`、`hooker/war3hook_ai*`、`war3hook.cpp`、`war3hook.h`、`war3hook_internal*.h`、`war3hook_offsets.cpp`、`war3hook_proto_*.cpp`、`war3hook_jass*.cpp`、`war3hook_process*.cpp`、`loader/`、`components/`、`tester/`、`translations*/`

## 1. 模块划分

严格按任务书的 5 文件方案执行，无需调整分组：

| 文件 | 职责 |
|---|---|
| `hooker/war3hook_engine.cpp`（保留） | Inline Hook 核心功能（安装/卸载、`fixRelativeInstructions`、`rebuildAndFixInstructions`、`inlineHookFilter`）与 IAT 查找功能实现（导入表/延迟导入表/导出表、`getAddressByD3dVTableIndex`、日志与内存比对、`resolveFunctionAddress`） |
| `hooker/war3hook_engine_offsets.cpp` | Hook 地址查找功能（`getHookAddressAndRVAWhenCall`、`findOffsetBySigns*`、匿名命名空间 L1405–1611、`findVersionOffsetCore`、`findVersionOffset*` 各重载） |
| `hooker/war3hook_engine_offsettest.cpp` | `#ifndef DISABLED_TEST` 整块（`find*Members`、`findPatternAsync`、堆特征扫描、`printSnapshotResult`、偏移自检 `findVersionOffset()`） |
| `hooker/war3hook_engine_battlenet.cpp` | `destroyMainMenuFrame`、战网主界面/聊天/加入/房间事件分派与 naked 跳板、`assemblyMonitor`、`trigerHeroIconsTextureCreation` |
| `hooker/war3hook_engine_actions.cpp` | `chatSendInternal`、`chatSendGeneral`、聊天栏分派、命令动作入队与发送、目标点击、`sendHeroPickAction`、`sendMapCommand` |

## 2. 符号、匿名命名空间与头文件决策

- 基线 `war3hook_engine.cpp` **无任何顶层 `static`**。
- 唯一的匿名命名空间（基线 L1405–1611）只被 `findVersionOffsetCore` 使用，整块迁入 `hooker/war3hook_engine_offsets.cpp`，未改为外部链接（COFF `dumpbin /symbols` 验证匿名命名空间符号零外泄，外部符号基线 288 = 拆分后 288，增量 0）。
- 所有跨文件调用的普通函数均已在 `hooker/war3hook_internal_engine.h` / `war3hook_internal.h` 声明，因此 **`war3hook_internal_engine.h` 零改动**，未新增任何全局变量或外部声明。

## 3. 条件编译守卫与跳板

- `#ifndef DISABLED_TEST`（基线 L1831–2908）**整块**迁入 `hooker/war3hook_engine_offsettest.cpp`，除文件头 2 行注释与 `#include "war3hook_internal.h"` 外全部内容位于该守卫内。
- 战网事件分派相关的 naked 跳板与目标函数全部同处 `hooker/war3hook_engine_battlenet.cpp`，逐字节未改（已通过 MinGW `War3Hook` 全量构建验证 `"m"(...)` 约束）。

## 4. `CMakeLists.txt` 与可重放脚本

- `CMakeLists.txt` 仅在 `War3Hook` 目标块的 `hooker/war3hook_engine.cpp` 下方按字母序插入 4 行：`war3hook_engine_actions.cpp`、`war3hook_engine_battlenet.cpp`、`war3hook_engine_offsets.cpp`、`war3hook_engine_offsettest.cpp`，与 Grok Batch 1h（主程序 `managers/` 块）零冲突。
- `tools/split_batch6i.py` 纯按 5 个唯一锚点切分（无硬编码行号），并在 `core.autocrlf=true` 环境下导出标准 LF diff，同时兼容 `git apply` 与 `git apply --cached`。

## 5. 未合并项与疑似 bug（原样保留，未改）

- **未合并项**：无。
- **留意项（原样保留）**：
  1. 函数名拼写 `trigerHeroIconsTextureCreation`、`battleNetChatEventsDispatch3EWraper` 按要求原样保留未改。
  2. `I1-hook-engine-split.diff` 在 `git apply` 时有 1 行既有尾随空白与 3 处段尾空行提示，来自基线原文，为保证逐字节搬移等价未作修改（exit=0）。

## 6. 实机验证清单（合入后由 Claude 执行；任一项不通过则整批不合入）

- 1.27、1.24.4、1.26 各起一次：安装段「全部成功」、0 失败（验证 Inline Hook 核心、IAT 查找、偏移定位）。
- `Scripts\Start-AiGame.ps1 -Hero cm`：战网大厅 → 建房 → 进局（验证战网事件分派、`sendMapCommand`、`sendHeroPickAction`）；进局后 `say` 一句（验证 `chatSendGeneral`）。
- `War3Bot\test\scripts\Test-RoomCommands`、`Test-ChatTranslateSend`（聊天发送链路）。
