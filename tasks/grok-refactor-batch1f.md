# Grok 任务：重构 Grok Batch 1f：War3Launcher `managers/NetworkManager.cpp` 按职责拆分（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6g（War3Launcher `hooker/war3hook_process.cpp` 拆文件，见 `gemini-refactor-batch6g.md`）。**同一个仓库**，但文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；两人都改 `CMakeLists.txt`，但在不同的块（Gemini 在 `War3Hook` 目标 ~372 行，你在主程序 ~567 行），补丁上下文只取 3 行，互不冲突。
- 前几批：你做的 Grok Batch 1a–1e（War3Bot `client.cpp` / `botmanager.cpp` / `netmanager.cpp` / `StatsPage.qml` / `loadMatch`）都已合入；1e 合入后实机数据统计页正常。
- 编号：Grok 单独编号，本批是 **Grok Batch 1f**；提交标题会写「重构 Grok Batch 1f：…」。见 `refactor-batch-numbering.md`。
- 风格同 1c（War3Bot `netmanager.cpp` 拆分）：**纯机械搬移、零可见行为变化、每步编译与脚本校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

War3Launcher 的 `managers/NetworkManager.cpp`（5,412 行，约 150 个方法）是 Launcher 与 War3Bot 之间 TCP / UDP 通信的全部实现。已经拆出过 `NetworkManager_Turn.cpp`、`_Ipc.cpp`、`_Chat.cpp`、`_Responses.cpp`，剩下的主文件仍然很大，但已经有清楚的段落标记：

| 段落标记（基线行号） | 内容 |
|---|---|
| 82 `// ==================== 初始化函数 ====================` | `initializeServer` … `switchServerForRoom`、`setupConnections` |
| 576 `Socket管理` | `createAndBind*Socket` … `ensure*SocketCreated` |
| 731 `核心网络功能` | `changeServerAddress` … `gracefulExit`（连接、清理、换服、退出清理） |
| 1166 `二进制协议核心发送逻辑` | `preparePacket`、`sendTcpPacket` / `sendUdpPacket` / `sendTcpRaw` / `sendUdpRaw` |
| 1378 `业务指令实现` | `registerToServer` … `sendTranslatedMessage`（约 1,530 行：注册、ping、房间、商店、匹配、换位、进度、选英雄、局内聊天、CRC、翻译） |
| 2909 `接收与处理` | `onTcpConnected` … `handleIncomingDatagram`（含 354 行的 `onTcpReadyRead`） |
| 3764 `响应处理具体实现` | `compareCreatedRoomInfo`、`rollbackMismatchedRoomCreation`、`dispatchValidatedHostEnterRoom` |
| 3866 `定时器与心跳` | `startHeartbeat` … `onGlobalConstStringDumpTimeout` |
| 4164 / 4168 / 4192 | `IPC 复杂逻辑`、`文件上传`（`uploadDebugScripts`）、`NAT 检测` |
| 4195 `辅助函数` | `getUserNameAndClientId` … `injectTestGameState`（约 1,217 行：地址、状态、枚举转字符串、Bot 状态文本、错误码、Socket 错误槽、调试注入） |

（行号是 Claude 在基线上量的，开工前自己再核一遍。）

## 基线

- War3Launcher `main@04c2b28`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai_*.inl`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 04c2b28` 解到 `C:\War3Build\g1f`），**别从主工作区复制**。
- C: 盘只剩约 3 GB：只解出编译需要的部分，不要整仓复制；结束删除 `C:\War3Build\g1f`。
- `NetworkManager.cpp` 改动频繁（最近 14 天 19 次提交）。所以要交付**生成脚本**（见下），基线前进时 Claude 重跑即可。

## 要做的

### F1：`NetworkManager.cpp` 拆成 5 个文件

沿用已有的 `NetworkManager_Xxx.cpp` 命名：

| 文件 | 放哪些段 |
|---|---|
| `managers/NetworkManager.cpp`（保留） | 文件头 include、`ShopEvents`、`instance()`、`normalizedProbeAddress`，以及「初始化函数」「Socket管理」「核心网络功能」「二进制协议核心发送逻辑」四段（约 1–1377） |
| `managers/NetworkManager_Commands.cpp` | 「业务指令实现」整段（约 1378–2908） |
| `managers/NetworkManager_Receive.cpp` | 「接收与处理」+「响应处理具体实现」（约 2909–3865） |
| `managers/NetworkManager_Timers.cpp` | 「定时器与心跳」「IPC 复杂逻辑」「文件上传」「NAT 检测」（约 3866–4194） |
| `managers/NetworkManager_Helpers.cpp` | 「辅助函数」整段（约 4195–末尾） |

规则：

1. 以段落标记为切点，每段**整段原样**搬走（段落标记注释行跟着段走），段内函数顺序不变。可以按实际依赖微调分组，调整写进 `DESIGN.md`。
2. 基线里 `NetworkManager.cpp` 没有文件级 `static` / 匿名命名空间（Claude 粗查过，你再核）。如果有文件内辅助函数 / 常量被多个新文件用，放进新头文件 `managers/NetworkManager_p.h`（内部头，只给这几个 `.cpp` 用），逐个列进 `DESIGN.md`；没有就不建。
3. **`managers/NetworkManager.h` 零改动**（方法声明、成员、信号槽都不动），不动 `moc` 相关内容。
4. 每个新文件的 `#include` 只取它实际用到的，顺序照 `NetworkManager_Responses.cpp` 的写法（先 `"../managers/NetworkManager.h"`，再按字母序）。宁多勿缺，但不要加原文件没有的头。
5. 条件编译块（基线里只有 `#ifdef ENABLED_LAUNCHER_RANDOM_CHAT_ACTION`（约 2652）和文件末尾 `#ifdef ENABLE_TEST_HOOKS`（约 5377–5412，`injectTestGameState`））不得切开；切点落在块内时整块跟同一个文件走。
6. 函数名、成员名、日志字符串（含 emoji、`├─ │ └─`）、信号发射顺序、定时器间隔一律不变。
7. `CMakeLists.txt`：新文件登记在 `managers/NetworkManager_Responses.cpp` 下面（~571 行），只改主程序目标块。
8. 编码与换行：照原文件（UTF-8 无 BOM + CRLF），新文件同样。

### 生成脚本（便于重放）

交付 `tools/split_batch1f.py`：输入一个干净的 `NetworkManager.cpp` + `CMakeLists.txt`，按**段落标记文本**（不按行号）切分、写出全部新文件和 diff。锚点找不到时报错退出，不要猜。基线前进后 Claude 重跑脚本 + `verify_batch1f.py` 即可合入。

## 硬性约束

- **只动**：`managers/NetworkManager.cpp`、上面 4 个新 `.cpp`、（如需要）`managers/NetworkManager_p.h`、`CMakeLists.txt`（只改主程序目标块）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/NetworkManager.h`、`managers/NetworkManager_Turn.cpp` / `_Ipc.cpp` / `_Chat.cpp` / `_Responses.cpp`、其他 manager、`components/`、任何 `.qml`、`tester/`、`translations*/`、`shared/Protocol.h`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑似 bug 只记进 `DESIGN.md`。
- 协议签名 / 应用密钥相关代码（如有）只搬不改；补丁与文档里不得出现任何密钥、密码、账号原文。
- 本机内存小：编译 `-j2`。
- **不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。实机由 Claude 做。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1f.py`（参考你 1c 的 `verify_batch1c.py`），任何一项失败退出码非 0：

1. **方法表**：原文件定义的每个 `NetworkManager::` 方法（及文件内自由函数）在拆分后恰好定义一次，输出「方法 → 新文件」表，数量对得上（原 / 新）。
2. **函数体逐字节**：每个方法体（含紧贴的前置注释）拆分前后逐字节相同，差异 0。
3. **行多重集**：原文件全部行 ⊆ 拆分后全部行；多出来的只允许是新文件的 `#include` / 头注释，逐行列出。
4. **字符串字面量多重集**：拆分前后完全相同。
5. **include 无回退**：每个新文件只含原文件已有的 `#include` 子集（加 `NetworkManager.h`）。
6. **编译**：MSVC 32-bit Release（`vcvarsall x86`，Ninja，`-j2`）编整个 `War3Launcher`；MinGW 32-bit Release 把动过的 `.cpp` 单独编成 `.obj`（构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`）。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check` 再 `git apply`；`split_batch1f.py` 重新生成与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1f\`：

- `F1-launcher-networkmanager-split.diff`
- `tools/split_batch1f.py`、`tools/verify_batch1f.py`
- `MOVE-CHECK.md`、`DESIGN.md`（分组理由、include 清单、未合并项、实机清单）、`README.md`（命令与原样输出）

**实机验证清单**（写进 `DESIGN.md`，Claude 照做；任何一项不过就整批不合入）：

- `Scripts\Start-LocalServers.ps1` 起 bnetd + War3Bot 后启动 Launcher：注册到 Bot、心跳正常（`War3Launcher\logs` 无心跳超时）。
- `Scripts\Start-AiGame.ps1 -Hero cm`（建房、进局、加载进度、选人上报）。
- `War3Bot\test\scripts\` 下 `Test-RoomFlow`、`Test-RoomCommands`、`Test-HoldSlot`、`Test-ReadyColor`、`Test-ChatTranslate`、`Test-ChatTranslateSend`。
- 局内聊天 `-bots` 查询（`replyBotStatusQuery` / `pushBotStatusToGameUi`）回出的 Bot 状态文本与改前一致。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1f-launcher-networkmanager-split.md` + `refactor-batch1f-launcher-networkmanager-split-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `onTcpReadyRead`（354 行）、`handleIncomingDatagram`（约 200 行）函数内部拆分：先拆文件，函数内部另排。
- `managers/SettingsManager.cpp`（5,120 行）、`managers/RoomManager.cpp`（4,613 行）：下一批候选。
- War3Bot：本批不动。

## 完成说明

已完成。基线 War3Launcher `main@04c2b28`。主仓库未改、未提交、未推送。用户原有的 `hooker/`、`tester/` 未提交改动没有带进补丁。

交付目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1f\`：

- `F1-launcher-networkmanager-split.diff` 306581
- `tools/split_batch1f.py` 8053
- `tools/verify_batch1f.py` 12226
- `MOVE-CHECK.md` 2974
- `DESIGN.md` 3759
- `README.md` 92052

分析文档：`analyses/refactor-batch1f-launcher-networkmanager-split.md` 1293，`analyses/refactor-batch1f-launcher-networkmanager-split-mindmap.md` 956。

校验摘要：原文件 135 个定义拆分后仍是 135 个，函数体差异 0，字符串字面量 949 条不变。`NetworkManager.h` 未改。MSVC 32-bit Release 编出 `War3Launcher.exe`，新增警告 0。五个动过的 `.cpp` 用 MinGW 单独编成 `.obj`，退出码 0。干净基线上 `git apply --check` 和 `git apply` 都成功，重跑 `split_batch1f.py` 得到同一份 diff。实机清单在 `DESIGN.md`，留给审核人。

## Claude 复核与合入（2026-12-18）

- 复核：F1 在 `04c2b28` 上与 Gemini 的 G1 依次干净应用。自写脚本核对：原文件行 0 丢失，多出的只有每个新文件的 `#include` 块与一行说明注释；135 个顶层块各在一个文件里逐字节出现，`#if` 守卫栈一致；字符串 950/950；`NetworkManager.h` 未改。5 个文件用真实 MSVC 参数编译 0 警告。`split_batch1f.py` 重放生成的 diff 与交付逐字节相同。
- 合入 War3Launcher：MSVC 全量编译 0 警告；MinGW 5 个文件单独编译通过。
- 实机：Launcher 两次启动后 TCP / UDP 心跳都正常；RoomFlow 0 失败、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7、ChatTranslate 8/8、ChatTranslateSend 10/10；无新崩溃转储。
- 未验到：`-bots` 状态查询（在房间里 `say -bots` 日志无记录，应只在局内处理）。
