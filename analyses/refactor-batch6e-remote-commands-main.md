# Refactor Batch 6e：RemoteControl 命令分发与 War3Bot `main()` 拆分分析总结

- **分析模型**：Gemini（Antigravity Agent）
- **目的**：总结 Refactor Batch 6e 对 `War3Launcher` `AiControlManager::handleRemoteCommand`（1,171 行）和 `War3Bot` `main()`（1,175 行）的零可见行为变化机械拆分设计、四重等价门禁与校验结果。
- **命名**：`refactor-batch6e-remote-commands-main.md`（思维导图：`refactor-batch6e-remote-commands-main-mindmap.md`）
- **时间**：2026-12-13

---

## 1. 拆分成果总览

| 补丁 | 仓库与基线 | 原函数与行数 | 拆分后结构 |
|---|---|---|---|
| `E1-launcher-remote-commands.diff` | `War3Launcher main@8b79a69` | `AiControlManager::handleRemoteCommand`（`AiControlManager.cpp:453-1623`，1,171 行） | 按原顺序抽为 5 个私有成员移入 `managers/AiRemoteCommands.cpp`（1,341 行）；`AiControlManager.cpp` 4,131 → 2,930 行；`aiControlWar3Window` 留原 TU 并经 `controlWar3Window` 共享进程级静态状态 |
| `E2-bot-main.diff` | `War3Bot main@49d2f28` | `main()`（`src/main.cpp:383-1557`，1,175 行，含 472 行 `processCommand` lambda） | `processCommand` 抽至 `src/main_commands.cpp`（499 行）+ `include/main_commands.h`（`MainCommandContext`）；其余 8 个独立阶段抽为 `src/main.cpp` 文件内 `static` 函数；`main()` 栈对象生命周期、提前 `return` 与退出钩子顺序 100% 不变 |

交付补丁与完整核对表位于 `D:\Qt\workspace\War3Analysis\patches\refactor-batch6e\`。

---

## 2. 关键技术要点与安全守则

1. **判断顺序即语义**：E1 保留 `stop`、`items`、`startgame`/`/start` 等多处出现命令的严格先后顺序；E2 保留全部 41 个命令/子命令分支的严格顺序。
2. **共享静态状态不分裂**：`aiControlWar3Window` 内部持有 `s_savedHwnd` / `s_isBorderless` 静态状态，经私有静态方法 `AiControlManager::controlWar3Window` 跨 TU 共享，避免双份状态漂移。
3. **零口令字面量泄漏**：`War3Bot/src/main.cpp` 的默认配置文件生成段（基线 L535–610）原位不动且 `static` 辅助定义置于 `main()` 之后，确保 `E2-bot-main.diff` 敏感串扫描 **0 命中**。
4. **四重门禁 100% 通过**：
   - E1：`Move equiv 967/967 (diff=0)`、`Str literals 572/572`、`Branch order 203/203 (exact_match=True)`、`Preproc blks (exact_match=True)`；MSVC `ENABLE_TEST_HOOKS=ON/OFF` 双配置编译通过。
   - E2：`Move equiv 324/324 (diff=0)`、`Str literals 151/151`、`Branch order 41/41 (exact_match=True)`、`Preproc blks (exact_match=True)`；MSVC Release 编译通过。
