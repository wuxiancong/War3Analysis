# Gemini 任务：War3Launcher 跨线程直接调用分析（只读，出修改方案）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-07
- 用户原话：「把跨线程那条也派给 Gemini 分析」

## 背景

你上一份报告 `War3Analysis/analyses/war3launcher-code-review.md` 的 🔴-13（以及 🟠-6 前半）指出：`NetworkManager` 跑在 `networkThread` 上，却直接调用主线程对象。Claude 已核实其中一处属实：

- `main.cpp:646-670`：`NetworkManager`、`NetworkDetector` 被 `moveToThread(networkThread)`；`IpcManager` 被 `moveToThread(ipcThread)`（`main.cpp:684`）。
- `managers/NetworkManager.cpp` `case MSG_TYPE_CMD_LEAVE`（约 8280 行）直接调用 `RoomManager::instance().cleanup()`、`GameManager::instance().cleanup()`；`GameManager::cleanup()`（`managers/GameManager.cpp:71` 起）会 `m_waitingHeroTimer->stop()`、清 `QSet`、调 setter 发 NOTIFY 信号。

报告里其余调用点（`NetworkManager.cpp` 2615、5517、5608-5625、5752-5795、8341-8345、8378、8399、8918、8986、9006；`ReplayManager.cpp:2040-2049`；`IpcManager.cpp:204-222`）**还没核实**。行号可能因后来的提交有偏移（提交 `fd4e7a0` 改过 NetworkManager 4 处小地方），以函数名为准。

已提交的修复（不要重复）：`fd4e7a0`（包头长度、PONG、TURN、strnlen、WSARecv、IPC 锁、ProcessHelper、日志脱敏、6120 行上限、SingleApplication）。

## 要做的事

1. **确定线程归属**：列出 `main.cpp` 里每个单例 / Manager 最终所在线程（主线程 / networkThread / ipcThread / 其他），以及 `dispatchIpcBufferMessage` 等入口实际在哪个线程执行（看信号槽连接方式：`Qt::DirectConnection` / `QueuedConnection` / `AutoConnection` + 发送者线程；`QWinEventNotifier` 所在线程）。
2. **找出全部跨线程直接调用**：在 `NetworkManager`、`IpcManager`、`NetworkDetector` 等非主线程对象的代码里，找出直接调用主线程对象（`GameManager`、`RoomManager`、`ReplayManager`、`SettingsManager`、`ClientManager`、`AiControlManager` 等）方法的地方。不只看报告列的那几行，整份文件扫一遍。
3. **逐条判定危险程度**，每条给：`文件:行号`（调用点）+ 被调函数 + 它在里面做了什么（碰 `QTimer` / `QObject` 子对象 / 发 NOTIFY 信号 / 写 `QString`·`QSet`·`QList` 成员 / 只读原子量）+ 主线程同时会不会访问同一成员（QML 绑定、定时器、其他槽）。分三档：
   - 🔴 必改：动 `QTimer` / 创建或删除 `QObject` / 无锁写主线程也在读写的容器或字符串；
   - 🟠 建议改：只发信号、或只写简单类型但无锁；
   - 🟢 无需改：被调函数本身已有 `QMetaObject::invokeMethod` 线程守卫，或只读不可变数据 / 原子量。
4. **给修改方案（不要动手改）**：对 🔴 / 🟠 每条写出建议代码（伪 diff 即可），优先方案：在**被调函数入口**加统一守卫
   ```cpp
   if (QThread::currentThread() != thread()) {
       QMetaObject::invokeMethod(this, [this]{ cleanup(); }, Qt::QueuedConnection);
       return;
   }
   ```
   并逐条说明改成异步后**调用顺序会不会变**：例如 `MSG_TYPE_CMD_LEAVE` 里 `cleanup()` 之后紧接着 `resetLaunchingState()`，如果 cleanup 变成排队执行，后面的代码是否依赖 cleanup 已完成；有依赖的写明要用 `Qt::BlockingQueuedConnection`（并检查会不会死锁：主线程此时是否可能在等 networkThread）。
5. **`ReplayManager` 的 `QtConcurrent::run` 捕获裸 `this`、`m_parseGeneration` 非原子**（报告 🟠-6）：核实是否属实，给修法。
6. **改完怎么验证**：列出实机测试要覆盖的场景（进房 / 离房 / 切模式 / 选人 / 开局 / 退出游戏回大厅 / 关闭 Launcher），以及日志里该看什么（Qt 的 `QObject::killTimer: Timers cannot be stopped from another thread`、`QObject: Cannot create children for a parent that is in a different thread` 等警告——先查现有日志 `C:\War3Run\War3Launcher\logs` 里有没有出现过，有的话贴出时间和上下文，这是最直接的证据）。

## 输出

按 `.agents/rules/war3-analysis-save.md`：

- 正文：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-calls.md`
- 导图：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-calls-mindmap.md`
- 文档开头注明：模型 / 目的 / 命名 / 时间。
- 结论置顶：一共几处、几处 🔴、哪些 Claude 应该先改（按风险和改动量排序）。
- 做完在本任务文件末尾追加「已完成 + 文件名」。

## 红线（不要做的）

- **只读，不改任何源码**，不 `git checkout` / `stash` / `commit`，不切分支。War3Launcher 工作区有别人未提交的改动（`war3hook_ai_jungle_axe.inl`、`war3hook.cpp`、`SettingsManager.cpp`、`NetworkManager.cpp` 等），绝对不要动。
- **现在有一局测试在跑**（war3 + Launcher RemoteControl 6120）：不要启动 / 关闭 war3 或 Launcher，不要连 RemoteControl 6120，不要编译，不要复制 hook.dll，不要运行 `Sync-War3Run.ps1`。读日志可以。
- 不访问远程服务器。
- 没有具体调用点和行号的结论不要写；报告里「未核实」的行号要自己核实后再列。

---

## 完成记录

- **已完成**（2026-12-07，Gemini 4 Neon (Medium)）：
  - 正文：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-calls.md`
  - 导图：`D:\Qt\workspace\War3Analysis\analyses\war3launcher-cross-thread-calls-mindmap.md`

