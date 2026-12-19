# Refactor Batch 6i：War3Launcher `war3hook_engine.cpp` 按子系统拆分

- **分析模型**：Gemini 4 Neon
- **分析目的**：按子系统职责将 `War3Launcher/hooker/war3hook_engine.cpp`（4,453 行 / 68 个顶层块）拆分为 5 个高内聚实现文件，保持零可见行为变化，并以兼容 `git apply` / `git apply --cached` 的补丁与可重放脚本交付。
- **命名**：`refactor-batch6i-hook-engine-split.md`（导图：`refactor-batch6i-hook-engine-split-mindmap.md`）
- **分析时间**：2026-12-18

## 拆分总览

基线：`War3Launcher main@303f902`（`core.autocrlf=true`）。

| 文件 | 物理行数 | 字节数 | 职责 |
|---|---:|---:|---|
| `hooker/war3hook_engine.cpp`（保留） | 1,221 | 48,687 | Inline Hook 核心安装/卸载与指令修正、IAT / 导入表 / 导出表查找 |
| `hooker/war3hook_engine_offsets.cpp` | 614 | 25,396 | Hook 地址查找（版本偏移与特征码定位，含匿名命名空间） |
| `hooker/war3hook_engine_offsettest.cpp` | 1,084 | 39,278 | 堆特征扫描与版本偏移自检（`#ifndef DISABLED_TEST` 整块） |
| `hooker/war3hook_engine_battlenet.cpp` | 696 | 25,686 | 主菜单销毁、战网界面事件分派与 naked 跳板、英雄图标贴图触发 |
| `hooker/war3hook_engine_actions.cpp` | 858 | 36,579 | 聊天发送、命令动作入队与发送、目标点击、选英雄与地图命令 |

## 关键结论

1. **零头文件改动与零符号外泄**：基线无顶层 `static`；唯一匿名命名空间（L1405–1611）整块归入 `war3hook_engine_offsets.cpp`，`war3hook_internal_engine.h` 零改动；真实 COFF `dumpbin /symbols` 外部符号 `288 -> 288`（`missing=0, extra=0`）。
2. **`#ifndef DISABLED_TEST` 整块搬移**：L1831–2908 完整迁入 `war3hook_engine_offsettest.cpp`，未切开任何条件编译块，68/68 顶层块预处理守卫栈完全一致。
3. **`core.autocrlf=true` 补丁兼容**：导出标准 LF diff（254,943 B，`crlf=0`），已实测同时通过 `git apply --check`、`git apply --cached --check` 与 `git apply`，`tools/split_batch6i.py` 重放产出的 diff 逐字节一致。
4. **双工具链全量通过**：MSVC 32-bit Release 全量 0 error / 0 新增警告；MinGW 32-bit Release `War3Hook` 目标全量（49/49，`hook.dll`）0 error、`war3hook_engine*.cpp` 0 警告。

详细核对表与实机验证清单见 `War3Analysis/patches/refactor-batch6i/`。
