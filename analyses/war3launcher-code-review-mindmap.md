# War3Launcher 非 AI 部分代码审查导图

- **元信息**
  - 模型：Gemini 4 Neon (Medium)
  - 日期：2026-12-07
  - 范围：`War3Launcher` 非 AI 源码（排除 `war3hook_ai*.cpp`、`*.inl`；已排除既有报告中的 QML 卡顿）
  - 总计：🔴 17 严重 · 🟠 9 中等 · 🟡 5 可维护性

## 🔴 严重（会崩溃 / 可被利用）
- **本地监听与管理员提权**
  - 🔴-1 `AiControlManager.cpp:343,632,1885,1933` — `127.0.0.1:6120` 无鉴权（UIPI 绕过、提权 `loadmap`/`killgame`/`quit`/`version`、`DebugConfig.ini` 绕过构建开关）
  - 🔴-2 `AiControlManager.cpp:1902-1924` — `6120` 端口无单行读取上限、无连接数上限、无空闲超时（OOM/DoS）
- **网络协议解析健壮性**
  - 🔴-3 `ClientManager.cpp:624-640` — BNCS TCP 拆包漏检 `len < 4`（越界读 + 主线程死循环）
  - 🔴-4 `RoomManager.cpp:874-889` — W3GS TCP 拆包漏检 `len < 4`（越界读 + 死循环）
  - 🔴-5 `war3hook_net.cpp:769-826` — `SID_STARTADVEX3` 改色钩子未限定 `strlen`（越界读 + 堆溢出/`bad_alloc`）
  - 🔴-6 `war3hook_net.cpp:1087-1089` — `WSARecv` 钩子未判空解引用 `lpNumberOfBytesRecvd`
  - 🔴-7 `war3hook_net.cpp:2205-2236` — `SID_CHATEVENT` 未终止远端字符串越界读 + `msg.size` 未截断
  - 🔴-8 `NetworkManager.cpp:10149-10158` — TURN `STUN_ATTR_ERROR_CODE` 未校验 `attrLength >= 4`
  - 🔴-9 `NetworkManager.cpp:3947,4301` — `S_C_UPLOADRESULT`/`S_C_CHECKMAPCRC` 无界 `QString::fromUtf8`
- **IPC / 共享内存**
  - 🔴-10 `war3hook_ipc.cpp:146-181` — `writeToSharedMemory` 漏锁 `g_ipcBufferMutex`，与 `sendIpcBufferMessage` 竞争 D2L 环形缓冲
  - 🔴-11 `SharedMemory.h:856` / `IpcManager.cpp:109` — 无魔数/版本/结构体大小校验 + 双端初始化清零竞争
  - 🔴-12 `war3hook_ipc.cpp:1557,1592,122` / `IpcManager.cpp:43,530` — `slot.size` 未截断 + 单槽 `direct_*` 撕裂读 + 清理期 UAF
- **线程安全**
  - 🔴-13 `NetworkManager.cpp:8284` / `GameManager.cpp:71` / `RoomManager.cpp:2582` / `ReplayManager.cpp:2040` — `networkThread` 跨线程直调主线程 `QTimer::stop()`、修改 `QSet`/`QString` 及发 QML 信号
  - 🔴-14 `war3hook_ipc.cpp:1158` / `war3hook_threads.cpp:14,2177` — `g_uiMap`/`g_panelMap`/`g_textureMap` 无锁跨线程修改 + `shared_lock` 下写 `g_nativeFuncMap`
- **资源句柄与错误处理**
  - 🔴-15 `ProcessHelper.cpp:167-189` — `getProcessNameById` 关闭句柄后复用并双重 `CloseHandle`
  - 🔴-16 `ProcessHelper.cpp:542-581` — `getProcessBaseAddressByWinApi` `sizeof(PPROCESS_BASIC_INFORMATION)` 写错致必现 `HeapAlloc` 泄漏及空指针风险
- **敏感信息泄露**
  - 🔴-17 `DebugHelper.cpp:580` / `war3hook_proto.cpp:511,1389,2427,4028` — `--ai-password` 明文写入重启日志；房间明文密码、账号哈希与 SRP 凭证写入 Hook 日志

## 🟠 中等（偶发错误 / 泄漏 / 局部风险）
- **本地端口与协议**
  - 🟠-1 `SingleApplication.cpp:20,42` — 命名管道抢注 DoS + 未 `nextPendingConnection()` 泄漏连接
  - 🟠-2 `NetworkManager.cpp:643,685` — UDP `ShareAddress | ReuseAddressHint` 本机端口劫持风险
  - 🟠-3 `NetworkManager.cpp:3391-3398` — `S_C_PONG` 误用 `return` 替代 `continue` 导致 TCP 粘包卡死
  - 🟠-4 `NetworkManager.cpp:10355` / `RoomManager.cpp:1208` / `war3hook_proto.cpp:5545` — TURN 刷新下溢、W3GS `numSlots` 未校验、日志 1 字节越界读
- **IPC 与线程**
  - 🟠-5 `SharedMemory.h:12,837` / `IpcManager.cpp:616` / `war3hook_ipc.cpp:1020` — 双向共用自动复位事件、`pack(1)` 非对齐原子变量、读端索引/载荷边界缺失
  - 🟠-6 `RoomManager.cpp:49` / `ClientManager.cpp:54` / `war3hook_threads.cpp:886,2077` / `ReplayManager.cpp:1615` — 构造 `moveToThread` 顺序错、TOCTOU 重复起线程、`QtConcurrent` 非原子代数与裸 `this`
- **资源泄漏与敏感配置**
  - 🟠-7 `CrashWorker.cpp:47` / `HookManager.cpp:624` / `MainUIFunction.cpp:977` — 调试事件 `hFile` 泄漏、`LoadLibraryExW` 未释放、`QProcess` 启动失败未释放
  - 🟠-8 `TranslateManager.h:76` / `GlobalConfig.cpp:126` — 源码硬编码百度翻译 API Key 与平台签名 `appSecret`
  - 🟠-9 `IpcManager.cpp:109,250` / `AiControlManager.cpp:1950` — 明文密码常驻共享内存（默认 DACL）及 `DebugConfig.ini`

## 🟡 可维护性（Top 5）
- 🟡-1 `NetworkManager.cpp`（12,075 行）→ 拆为 `ProtocolCodec` / `TurnNatClient` / `IpcMessageRouter` / `ChatCommandRouter` / `ServerResponseHandler` / `ProtocolStrings`
- 🟡-2 `SettingsManager.cpp`（5,023 行，111 属性）→ 拆出配置同步后端、显示模式、改键方案、喊话宏
- 🟡-3 `war3hook_overlay.cpp`（7,412 行）→ 按 D3D8/D3D9/OpenGL 后端拆分并收拢 `war3hook_internal.h`
- 🟡-4 `war3hook_proto.cpp`（7,211 行）→ 抽象带边界检查与自动脱敏的 `PacketReader` 并拆分 BNCS/W3GS
- 🟡-5 `war3hook_lobby.cpp`（7,163 行）& `RoomManager.cpp`（3,471 行）→ 按认证/房间/弹窗与 HTTP 战绩/W3GS 解析拆分
