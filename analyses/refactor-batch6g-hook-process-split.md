# Refactor Batch 6g：War3Launcher `war3hook_process.cpp` 按主题拆分

- **分析模型**：Gemini 4 Neon
- **分析目的**：按业务主题将 `War3Launcher/hooker/war3hook_process.cpp`（5,112 行 / 156 个顶层函数块）拆分为 6 个高内聚实现文件，保持零可见行为变化，并以可 `git apply` 的补丁与可重放切分脚本交付。
- **命名**：`refactor-batch6g-hook-process-split.md`（导图：`refactor-batch6g-hook-process-split-mindmap.md`）
- **分析时间**：2026-12-18

## 拆分总览

基线：`War3Launcher main@04c2b28`。

| 文件 | 物理行数 | 字节数 | 职责 |
|---|---:|---:|---|
| `hooker/war3hook_process.cpp`（保留） | 799 | 32,499 | 内存管理、Ix86ver1（含 MSVC/MinGW 双分支 naked 跳板）、进程与模块管理 |
| `hooker/war3hook_process_commands.cpp` | 1,206 | 52,118 | 聊天命令（`/host` `/unhost` `/latency` `/minimap`、`-buy`、`-move`、`-shop`、`-random`、指令与黑名单判定） |
| `hooker/war3hook_process_hero.cpp` | 1,239 | 47,167 | 英雄路径/图标、Native 调用栈与 JASS 标签、英雄/队伍/NM/CM 判定、选人命令与模式同步 |
| `hooker/war3hook_process_room.cpp` | 974 | 35,941 | 房间状态、列表框查找、`DISABLED_FAST` 房间状态日志、地图与主机命令解析 |
| `hooker/war3hook_process_util.cpp` | 491 | 15,280 | 字符串编码转换、安全读写、内存探测与 `checkNetClientObject` |
| `hooker/war3hook_process_version.cpp` | 428 | 13,702 | 魔兽争霸版本检测、窗口句柄与 `getMainMenuDescendantDepth` |

## 关键结论

1. **零跨文件 `static` 共享**：全文件 25 个顶层 `static` 全部位于 `-buy` / `-move` 连续区间内，整体进入 `war3hook_process_commands.cpp`，无需修改任何 `static` 为外部链接，也无需新建 `war3hook_internal_process.h`。
2. **零切开条件编译块**：`DISABLED_FAST`、`ENABLED_TRACE_HANDLES`、`DISABLED_HOOK` 以及两处 MSVC/MinGW naked 跳板全部完整留在单个文件内，156/156 函数块预处理守卫栈 100% 一致。
3. **可重放性验证**：`tools/split_batch6g.py` 纯按 12 个唯一函数名/注释锚点切分（无硬编码行号），在干净基线重放生成的 diff 与交付的 `G1-hook-process-split.diff`（338,142 B）逐字节一致。
4. **双工具链与 COFF 符号验证**：MSVC 32-bit Release 全量构建（0 error / 0 新增警告）、`/GL-` COFF `dumpbin /symbols`（`baseline=175 -> split=175, missing=0, extra=0`）与 MinGW 32-bit Release 6 个 `.cpp.obj` 独立编译（0 error / 0 warning）全部通过。

详细核对表与实机验证清单见 `War3Analysis/patches/refactor-batch6g/`。
