# hook.dll 延迟注入崩溃：隐式 TLS（thread_local / 线程安全局部静态）

- 模型：Claude Opus 5.5（Claude Code）
- 时间：2026-12-11
- 目的：查明并修复 war3 在「精确注入失败 → 延迟注入」路径上的崩溃（Test-StateRefactor L-1）
- 范围：只涉及 hook.dll / load.dll 自身代码，不涉及 game.dll 偏移，因此不需要逐版本 RVA

## 现象

- 1.27 上延迟注入启动 8 次失败 6 次；1.26 偶发（全量回归 L-1 ×2）。
- 崩溃转储：`0xC0000005`，读地址 `0x24`，位置 `hook.dll+0x34d7f`
  = `HookPerformanceScope::HookPerformanceScope`（`m_previous(g_currentHookPerformanceScope)`），即第一次读 `thread_local`。

## 原因

MSVC 读隐式 TLS 的代码：

```
mov ecx, [__tls_index]
mov eax, fs:[2Ch]          ; TEB->ThreadLocalStoragePointer
mov ecx, [eax+ecx*4]       ; 本线程 hook.dll 的 TLS 块
mov eax, [ecx+偏移]        ; 变量
```

延迟注入是在 war3 已运行后用 `CreateRemoteThread(LoadLibraryW)` 装 hook.dll。已有（或在注入期间正好创建的）
游戏线程可能没有拿到 hook.dll 的 TLS 块，`[eax+ecx*4]` 为 0，再读 `[0+偏移]` 就崩。精确注入是在进程初始化时加载，
所以不受影响。

hook.dll 的隐式 TLS 用户：

- 10 个 `thread_local`（性能作用域链、帧号、SEH 软调用深度、内部聊天标志、native 调用记录、I2S 记录）。
- 编译器的线程安全局部静态（`/Zc:threadSafeInit`，默认开）：每次访问局部静态都读 `_Init_thread_epoch`，也在 TLS 里。
  hook.dll 里有 24 处，load.dll 里有 1 处（`writeLogTo` 的 `static SyncLogManager`）。
- 触发面很大：`vectoredExceptionHandler` 开头就是 `PERF_FUNCTION()` 并读 `g_softSehDepth`，任何 war3 线程上的任何异常
  都会进这里；`GetQueuedCompletionStatus` 钩子在 war3 的网络 IO 线程上跑。

## 修复（War3Launcher）

1. `thread_local` 全部改为一个 FLS 槽位里的 `HookThreadLocals`（`war3hook_internal_state.h` / `war3hook_globals.cpp`）。
   - 槽位第一次用时 `FlsAlloc`，每个线程第一次访问时分配；线程退出由 FLS 回调释放（`DisableThreadLibraryCalls` 下照样生效）。
   - 访问函数保存并恢复 `GetLastError`（钩子不能改游戏看到的错误码）。
   - 原变量名保留为宏（`#define g_softSehDepth (hookThreadLocals().softSehDepth)`），调用处不动。
   - VEH 只用 `hookThreadLocalsIfPresent()` 查深度，不在异常现场分配堆。
   - 卸载（非进程退出）时 `hookThreadLocalsShutdown()` → `FlsFree`，之后只用兜底实例，避免回调指向已卸载的代码。
2. hook.dll / load.dll 编译加 `/Zc:threadSafeInit-`。
   - 会被多个线程首次调用的局部静态改为在单线程阶段先建好：`hookPerformanceStore()` / `hookPerformanceQueueState()`
     在 `DllMain`；`isCommand` / `isTargetBotCommand` / `isTargetMapCommand` / `isCommonWar3Version` /
     `isDotaItemShopUnitId` 在 `prepareHookEnvironment()`（装钩子之前）。
   - `writeLogTo` 的临界区改用 `InitOnceExecuteOnce`。
   - 其余局部静态（AI、绘制、聊天命令）只在游戏主线程上首次调用。
3. 结果：两个 DLL 都没有 TLS 目录（`dumpbin /headers`：Thread Storage Directory = 0），反汇编里没有 `__tls_index` /
   `fs:[2Ch]` / `_Init_thread_header`。

## 第二个原因：延迟注入取到基地址 0（Launcher）

TLS 修好后 1.27 还有 2/8 失败，没有崩溃转储，war3 退出码 1：

- `getQProcessBaseAddress` 用 `CreateToolhelp32Snapshot(TH32CS_SNAPMODULE)` 找 war3.exe 模块。延迟注入在进程刚起来
  约 0.2 秒时调用，快照有时失败，返回基地址 0（日志 `捕获进程信息 [PID: …, 基地址: 0x00000000]`）。
- `depPatching` 用 `0 + 偏移` 读内存，全部「无法读取内存」，然后 `TerminateProcess(hProcess, 1)`。
- 1.27 的 war3.exe 开了 ASLR（基址 0x320000），1.26 是固定 0x400000，所以两版都可能遇到，只是时机不同。

修复：`ProcessHelper::getQProcessBaseAddress` 快照没取到时用 `PEB->ImageBaseAddress`
（`getProcessBaseAddressByWinApi`，进程创建时就有），日志记一行「改用 PEB 映像基址」。

## 验证（2026-12-11）

| 项 | 修复前 | 修复后 |
|---|---|---|
| 1.27 injectfallback（L-1） | 8 次失败 6 次（TLS 崩溃） | 只修 TLS：8 次失败 2 次（都是基地址 0，无转储）；再修基地址：10/10 |
| 1.26 injectfallback | 偶发失败 | 8/8 |
| 全量回归（1.26） | StateRefactor 81/83 | 213/213（StateRefactor 83/83） |

修复后 10 次 1.27 里模块快照都没失败，PEB 兜底这条分支没有在实机上触发过，只确认了它不影响正常路径。

回归里还见到一次精确注入失败：war3 恢复主线程约 0.2 秒后自己退出（CrashMonitor 留下 0 字节 dump），
Launcher 回退延迟注入后进局成功。2026-12-07 的日志里有同样时序的一次，早于本次修改，原因另查。

## 以后写代码

- hooker / loader 里不要写 `thread_local` 或 `__declspec(thread)`；每线程状态加到 `HookThreadLocals`。
- 会被多个线程首次访问的函数内静态对象，要在 `DllMain` 或 `prepareHookEnvironment()` 里先调用一次，或改用 `InitOnce`。
- 复查：`dumpbin /headers hook.dll | findstr /i "thread storage"` 应为 0。
