# Batch 6q 拆分设计文档（`DESIGN.md`）

- 任务：`Q1` — 将 `War3Launcher/hooker/war3hook_net.cpp`（2,261 行）按钩子拆分为 3 个 `.cpp` 文件
- 基线：`War3Launcher main@f45da94`
- 原则：纯机械搬移、零可见行为变化、**不新建头文件**、不改 `war3hook_internal*.h` / `war3hook.h`、不顺手修逻辑

---

## 1. 拆分方案与规模分布

原文件 `hooker/war3hook_net.cpp` 包含 8 段网络钩子（CheckRevision `GetProcAddress`、`ws2_32` 的 `connect`/`send`/`WSARecv`/`closesocket`/`select`/`getsockname`，以及 `kernel32` 的 `GetQueuedCompletionStatus`），其中 `Select` 与 `GetSockname` 两段整体包在 `#ifndef DISABLED_HOOK … #endif`（L1488..1985）之内。全文件无文件级 `static`、无匿名命名空间，全部非 naked 函数均已在 `hooker/war3hook*.h` 中声明，无需新建头文件。

开工前已检查 `hooker/war3hook_net*`，仅存在原文件，新增 2 个文件零撞名。按 2 个唯一锚点（`// WSARecv Hook 实现` 横幅首行、`#ifndef DISABLED_HOOK`）切分后，单文件体量从 2,261 行降至 620–872 行：

| 文件 | 基线行区间 | 拆分后行数 | 包含段（8 段） | 顶层定义数（含 MSVC/GNUC 双分支） |
|---|---|---:|---|---:|
| `hooker/war3hook_net.cpp`（保留） | L1..872 | 872 | `CheckRevision GetProcAddress`、`Connect`（含 `getConnectResultDescription`）、`Send` | 13（9 普通 + 2 MSVC naked + 2 GNUC naked） |
| `hooker/war3hook_net_recv.cpp` | L873..1487 | 620 | `WSARecv`、`CloseSocket` | 10（6 普通 + 2 MSVC naked + 2 GNUC naked） |
| `hooker/war3hook_net_poll.cpp` | L1488..2261 | 779 | `#ifndef DISABLED_HOOK` 整块（`Select`、`GetSockname`）+ `GetQueuedCompletionStatus` | 15（9 普通 + 3 MSVC naked + 3 GNUC naked） |

---

## 2. 后续重构可行性建议：8 段 hook / unhook / jump 样板

> 本批严格执行零行为变化，未改动任何函数体或内联汇编；以下评估供后续批次参考。

1. **`hook*` / `unhook*` 样板**：8 段均共享「解析模块导出地址 → 备份原始字节 → 分配 Trampoline → 写入跳转指令 → 记录日志」与单行恢复逻辑，可复用类似 `LobbyInlineHookDesc` 的描述符结构体（`NetInlineHookDesc`）+ 统一 `installNetInlineHook` / `uninstallNetInlineHook` 辅助函数，预计可消除 ~450 行重复安装代码。
2. **MSVC / GNUC 双分支 naked `jumpWhenCall*`**：与 x86 调用约定（`__stdcall` 栈参数个数、寄存器保存顺序）强绑定，**不建议**强行宏化，保持独立 naked 函数最稳妥、易排查。

---

## 3. `CMakeLists.txt` 变更边界

- 仅修改 `War3Hook` 目标块：在 `hooker/war3hook_net.cpp` 下按字母序新增 `hooker/war3hook_net_poll.cpp` 与 `hooker/war3hook_net_recv.cpp`。
- 完全不触碰 `PROJECT_SOURCES` 与 `managers/`，与同期 Grok Batch 1p（`managers/HookManager.cpp` 拆分）零上下文冲突。

---

## 4. 实机验证清单（供 Claude 合入后执行）

1. **三版本注入与钩子安装验证**：
   - 分别启动 War3 **1.27**、**1.24.4**、**1.26** 各一次；
   - 检查启动器 / `hook.dll` 日志：钩子安装段 **0 失败**，钩子个数与 `f45da94` 基线一致；确认 `connect` / `send` / `WSARecv` / `closesocket` / `GetQueuedCompletionStatus` 三版全部装上（`Select`、`GetSockname` 在 `DISABLED_HOOK` 下原本不装）。
2. **联机日志与房间流程回归**：
   - 登录战网、进大厅、建房进房（运行 `Test-RoomFlow.ps1`、`Test-RoomCommands.ps1`、`Test-ReadyColor.ps1`），确认 `logs\Ws2_32hook_*.log` 正常写出；
   - 运行 `Scripts\Start-AiGame.ps1 -Hero cm` 正常进局。
3. **卸载路径与退出稳定性**：
   - 正常退出 Launcher 一次（走 `unhook*` 卸载路径），确认无崩溃转储（crash dump）。
