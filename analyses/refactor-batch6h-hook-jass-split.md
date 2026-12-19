# Refactor Batch 6h：War3Launcher `war3hook_jass.cpp` 按钩子拆分

- **分析模型**：Gemini 4 Neon
- **分析目的**：按钩子用途将 `War3Launcher/hooker/war3hook_jass.cpp`（5,119 行 / 21 个钩子段）拆分为 4 个高内聚实现文件，保持零可见行为变化，并以兼容 `git apply` / `git apply --cached` 的补丁与可重放脚本交付。
- **命名**：`refactor-batch6h-hook-jass-split.md`（导图：`refactor-batch6h-hook-jass-split-mindmap.md`）
- **分析时间**：2026-12-18

## 拆分总览

基线：`War3Launcher main@503ce7a`（`core.autocrlf=true`）。

| 文件 | 物理行数 | 字节数 | 钩子段数 | 职责 |
|---|---:|---:|---:|---|
| `hooker/war3hook_jass.cpp`（保留） | 1,854 | 87,982 | 5 | 相机属性、JASS 变量设置器、原生函数入口与 GX 设备创建 |
| `hooker/war3hook_jass_ping.cpp` | 1,346 | 56,306 | 4 | 小地图偏好、友军信号（含镜头锁定/单位可见性 SEH 辅助）、偏好写入、玩家 Ping 处理 |
| `hooker/war3hook_jass_registry.cpp` | 613 | 24,997 | 3 | 字符串/句柄/Agent 注册表与当前选中单位 |
| `hooker/war3hook_jass_tooltip.cpp` | 1,321 | 54,131 | 9 | SimpleButton 贴图与 8 处提示框（`GameShowTooltipMessage_1..8`） |

## 关键结论

1. **零跨文件 `static` 共享**：全文件 19 个顶层 `static` 全部位于 `GameNetCommandAllyPingXY` 段内，整体迁入 `war3hook_jass_ping.cpp`，无需新建 `war3hook_internal_jass.h`，COFF 外部符号 `144 -> 144`（0 增量）。
2. **`core.autocrlf=true` 补丁兼容**：在 `core.autocrlf=true` 下生成标准 LF diff（271,915 B，`crlf=0`），已验证同时通过 `git apply --check`、`git apply --cached --check` 与 `git apply`，且 `tools/split_batch6h.py` 重放产出与交付 diff 逐字节一致。
3. **双工具链全量通过**：MSVC 32-bit Release 全量（172/172）0 error / 0 新增警告；MinGW 32-bit Release `War3Hook` 目标全量（45/45，链接生成 `hook.dll`）0 error，`war3hook_jass*.cpp` 0 警告。
4. **后续去重建议**：`war3hook_jass_tooltip.cpp` 内的 8 组 `GameShowTooltipMessage_1..8` 可在下批按表驱动方式合并安装/卸载与分发逻辑（8 个 naked 跳板保持独立），预计可净删 ~500 行重复代码。

详细核对表与实机验证清单见 `War3Analysis/patches/refactor-batch6h/`。
