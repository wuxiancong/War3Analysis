# Gemini 任务：War3Launcher 非 AI 部分代码审查（只读）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-07
- 用户原话：「Gemini 现在很闲，你可以根据我War3Launcher的代码，安排一个任务给它吗？或者检查一下我的War3Launcher 有缺点没有？」

## 背景

之前派给 Gemini 的任务几乎都是 AI 打野 / 逆向分析，War3Launcher 本体（Qt 客户端 + hook.dll 的网络 / IPC / 进程 / 设置部分）还没人系统审查过。
代码在 `D:\Qt\workspace\War3Launcher`，约 17 万行，其中大文件：

- `managers/NetworkManager.cpp`（~12000 行）、`managers/SettingsManager.cpp`（~5000）、`managers/RoomManager.cpp`、`managers/ClientManager.cpp`、`managers/ReplayManager.cpp`、`managers/GameManager.cpp`、`managers/AiControlManager.cpp`
- `hooker/war3hook_ipc.cpp`、`war3hook_net.cpp`、`war3hook_proto.cpp`、`war3hook_lobby.cpp`、`war3hook_process.cpp`、`war3hook_threads.cpp`
- `shared/SharedMemory.h`、`Protocol.h`、`helpers/ProcessHelper.cpp`、`main.cpp`、`SingleApplication.cpp`
- 已有报告：`DIAGNOSIS_REPORT.md`（房间页卡顿，已修）、`PERFORMANCE_OPTIMIZATION.md`，先读，不要重复。

## 要做的事

只看 **非 AI 部分**（排除 `hooker/war3hook_ai*.cpp`、`hooker/*.inl`）。每条发现必须给 `文件:行号` + 代码片段 + 触发条件 + 后果 + 建议修法，没有具体触发场景的不要写。

1. **网络协议解析的健壮性**：`Protocol.h`、`war3hook_proto.cpp`、`war3hook_net.cpp`、`NetworkManager.cpp` 中解析收到的包时，长度字段是否先校验再读（越界读、整数溢出、负长度、未以 `\0` 结尾的字符串）。远端（bnetd / Bot / 其他玩家）可控的数据重点看。
2. **IPC / 共享内存**：`shared/SharedMemory.h`、`war3hook_ipc.cpp` —— Launcher 与 hook.dll 之间的同步（锁、读写竞争、结构体版本不一致时会怎样）、缓冲区大小是否被校验。
3. **线程安全**：`war3hook_threads.cpp`、各 Manager 里跨线程访问的成员（非 Qt 主线程直接改 UI 对象 / 无锁共享容器 / `QTimer` 在错误线程）。
4. **本地监听端口**：`AiControlManager.cpp` RemoteControl（127.0.0.1:6120）及其它 `QTcpServer` / socket 监听：是否都只绑 localhost、命令是否有长度上限、有没有可被本机其他进程利用的危险命令（Launcher 以管理员运行，这点重要）。
5. **资源泄漏 / 错误处理**：句柄（`OpenProcess`、`CreateFile`、`VirtualAllocEx`）、`QNetworkReply` 未 `deleteLater`、失败分支提前 return 漏释放。
6. **敏感信息**：日志（`logger/`、`D:\var\log`、`C:\War3Run\War3Launcher\logs` 写入点）里是否打印密码 / token / 凭据（`main.cpp` 有凭据注入）；凭据在 `SettingsManager` / ini 中是否明文。
7. **可维护性（只列最重要 5 条以内）**：例如 1 万行的 `NetworkManager.cpp` 怎么拆分比较合理，给出按职责拆分的建议清单（不要动手拆）。

最后按严重程度排序：🔴 会崩溃 / 可被利用 → 🟠 偶发错误 / 泄漏 → 🟡 可维护性。

## 输出

按 `.agents/rules/war3-analysis-save.md`：

- 正文：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-code-review.md`
- 导图：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-code-review-mindmap.md`
- 文档开头注明：模型 / 目的 / 命名 / 时间。
- 做完在本任务文件末尾追加「已完成 + 文件名」。

## 红线（不要做的）

- **只读，不改任何源码**。尤其 `War3Launcher` 目前有未提交改动（`GlobalConfig.cpp`、`Protocol.h`、`functions/MainUIFunction.cpp`、`hooker/war3hook.cpp`、`managers/NetworkManager.cpp`、`managers/SettingsManager.cpp`、`workers/DebugWorker.cpp`、`scripts/axe_test_game.ps1`），绝对不要动，也不要 `git checkout` / `git stash` / 提交。
- 不要启动 / 关闭 war3，不要连 RemoteControl 6120，不要编译，不要复制 hook.dll，不要运行 `Sync-War3Run.ps1`。
- 不要访问远程服务器；需要数据库只看本地 `D:\War3Server\var\users.db`（本任务应该用不到）。
- 不要把可利用漏洞的完整利用代码写进文档，写清触发条件和修法即可。

---

## 完成记录

- **已完成**（2026-12-07，Gemini 4 Neon (Medium)）：
  - 正文：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-code-review.md`
  - 导图：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-code-review-mindmap.md`

