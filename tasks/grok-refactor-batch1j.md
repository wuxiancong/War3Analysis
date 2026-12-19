# Grok 任务：重构 Grok Batch 1j：Launcher `managers/ClientManager.cpp` 按职责拆文件（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6k（War3Launcher `hooker/war3hook_proto_bncs.cpp` 拆分，见 `gemini-refactor-batch6k.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块（你在主程序 `PROJECT_SOURCES`，Gemini 在 `War3Hook` 目标），补丁上下文 3 行，互不冲突。
- 前一批：Grok 1i（`ReplayManager.cpp` 拆 5 个文件）已合入 `4099613`；实机录像页、间隔保存都正常。补丁在 `core.autocrlf=true` 下生成、`git apply --cached` 直接可用，**本批照旧**。
- 编号：Grok 自己的序列（1a … 1i、**1j**）；Gemini 是 6x。提交标题会写「重构 Grok Batch 1j：…」。见 `refactor-batch-numbering.md`。
- 风格同 1g / 1h / 1i：**纯机械搬移、零可见行为变化、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/ClientManager.cpp`（2,495 行）是 Launcher 连战网（bnetd :6112）的 BNCS 客户端：连接 / 登录 / 注册、房间列表与 Ping、聊天与频道、`SID_AUTH_*` 认证流程、BNFTP 文件预下载与 `bncache.dat`。最近一个月只改过几次，用户没在动。

结构（Claude 在基线上量的行号，开工前自己再核）：

- 1–36：`#include`（含 14–18 的 `#ifdef ENABLE_PERFORMANCE_MONITOR … #else … #endif`）。
- 两个文件内 `static` 自由函数：
  - `displayedBotServerName`（37–40），只被 `onBotInfosUpdated`（680 行）用。
  - `applyDirectConnectForLocalHost`（160–179，含上面 3 行注释），被 `login`（215）、`registerAccount`（268）、`startBnftpDownload`（2292）用——**跨两个目标文件**。
- 57 个 `ClientManager::` 成员函数定义（按行首 `… ClientManager::名字(` 粗数，自己再核），没有匿名命名空间。
- 1952–1954 一个 `// ====` 横幅：「战网文件预下载与 bncache.dat 缓存同步模块 (BNFTP 0x02)」，跟它后面的 `requestBnetFileTime` 走。
- 文件末尾**没有换行**（最后一行 `}` 后直接 EOF），按原样保留在最后一个搬到的位置，或在 `DESIGN.md` 说明怎么处理。

## 基线

- War3Launcher `main@4099613`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai*.cpp/.inl`、`war3hook_memhud.cpp`、`war3hook_ui_ingame.cpp`、`tester/...`），不是你的，不要带进补丁。从基线取干净文件（`git archive 4099613` 到 `C:\War3Build\b1j`），**别从主工作区复制**。C: 只剩约 2.5 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。

## 要做的

### J1：`ClientManager.cpp` 拆成 5 个文件

每个方法连同它**正上方紧贴的注释块**一起搬（从上一个函数的 `}` 之后的第一行非空注释算起）。分组（函数名 + 基线行）：

| 文件 | 放哪些 |
|---|---|
| `managers/ClientManager.cpp`（保留） | includes（1–36）；`instance`（42）… `cleanup`（128–159）；`applyDirectConnectForLocalHost`（160–179）；`login`（180）、`logout`（219）、`registerAccount`（244–271）；`setEmail`（477）… `onReadyRead`（621–654），即 `setEmail` / `disconnect` / `onConnected` / `onDisconnected` / `onError` / `onReadyRead`；`sendPacket`（847）、`processBNCSPacket`（866）、`processForwardedBNCSPacket`（935–977） |
| `managers/ClientManager_Rooms.cpp` | `displayedBotServerName`（37–40，保持 `static`）；`makeRoomKey`（272）、`refreshAllRoomPings`（277–330）；`setAutoRefresh`（358）、`applyConnectRedirectForRoom`（382）、`removeRoomFromList`（396）、`requestGameList`（416–476）；`onBotInfosUpdated`（655）、`onRoomPongReceived`（717–846）；`publishGameList`（978）、`roomRequiresPassword`（994）、`verifyRoomPassword`（1003）、`handleGameList`（1016–1435）；`decodeStatString`（2384）、`extractModeFromName`（2415–2449）；`parseStatus`（2462）、`statusToString`（2487–末尾） |
| `managers/ClientManager_Chat.cpp` | `createChatCommandPacket`（331–357）；`handleChatEvent`（1436）… `joinChannel`（1586–1604），即 `handleChatEvent` / `handleChannelList` / `channelListText` / `enterChat` / `requestChannelList` / `requestOnlineCount` / `start/stopOnlineCountPolling` / `joinChannel` |
| `managers/ClientManager_Auth.cpp` | `handleAuthInfo`（1664）… `beginAccountAuthentication`（1896–1951），即 `handleAuthInfo` / `handleAuthCheck` / `handleAccountCreate` / `handleAccountLogon` / `handleLogonProof` / `handleSetEmail` / `failAuthentication` / `authFlowToString` / `beginAccountAuthentication`；`checkRevisionFlat`（2297–2383）；`extractMPQNumber`（2450–2461） |
| `managers/ClientManager_Bnftp.cpp` | `handleGetIconData`（1605）、`handleGetFileTime`（1635–1663）；BNFTP 横幅（1952）+ `requestBnetFileTime`（1955）、`requestBnetIconData`（1979）、`ensureBnetFileCached`（1992）、`startBnftpDownload`（2078–2296） |

规则：

1. 方法体一字不改；各文件内的方法相对顺序与原文件一致。
2. **`applyDirectConnectForLocalHost`**：唯一需要跨文件共享的自由函数。去掉 `static`，声明放进新头 `managers/ClientManager_internal.h`（`#pragma once`，只放这一个声明和它需要的前置声明 / include），保留文件与 `ClientManager_Bnftp.cpp` 都 `#include` 它。先 `grep` 全仓库确认这个名字在别处没有定义。`displayedBotServerName` 只在 Rooms 用，跟着走、保持 `static`。
3. **`ClientManager.h` 不改**。
4. 新文件开头一行注释 `// 由 ClientManager.cpp 按职责切分。函数体保持原样。`（同 1i），然后放该文件真正需要的 `#include`（从原 1–36 里挑；挑不准就全带，`DESIGN.md` 写清楚）；`ENABLE_PERFORMANCE_MONITOR` 那段条件 include 哪个文件用到 `PERF_*` 宏就带到哪个文件，块内一行不改。
5. 函数名、日志文件名、日志字符串（含 emoji、`├─ │ └─`）、`tr()` 文本、`PERF_FUNCTION()` 位置一律不变。`tr()` 的上下文仍是 `ClientManager`，翻译不受影响——在 `DESIGN.md` 里确认一下 `lupdate` 的 `.ts` 里 `<location filename=…>` 会变但 `context` 不变。
6. `CMakeLists.txt`：4 个新 `.cpp` 登记在主程序 `PROJECT_SOURCES` 里 `managers/ClientManager.cpp` 下面，按文件名排序；新头如果该列表登记头文件就同样登记。只改这一处。
7. 编码与换行：UTF-8（无 BOM）+ CRLF，与原文件一致。

### 生成脚本

交付 `tools/split_batch1j.py`：输入干净的 War3Launcher 根目录，按**函数签名锚点**（不按行号）切分，写出新文件与 diff；任一锚点找不到或出现两次就报错退出。

## 硬性约束

- **只动**：`managers/ClientManager.cpp`、上面 4 个新 `.cpp`、新头 `managers/ClientManager_internal.h`、`CMakeLists.txt`（只改主程序源文件列表）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/ClientManager.h`、其他 `managers/*`（`NetworkManager*`、`RoomManager*`、`SettingsManager*`、`ReplayManager*`、`AiControlManager*`、`AiRemoteCommands.cpp`）、`main.cpp`、`helpers/`、`functions/`、任何 `.qml`、`tester/`、`translations*/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑点（`checkRevisionFlat` / `extractMPQNumber` 在本文件里没有调用者，查一下别处有没有；越界读等）只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文，不贴登录报文样本。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1j.py`，任何一项失败退出码非 0：

1. **行多重集**：原文件全部行（去行尾空白）与拆分后全部行比较；只允许多出文件头注释、`#include`、新头内容，以及 `applyDirectConnectForLocalHost` 定义行去掉 `static`。
2. **定义完整**：每个 `ClientManager::` 定义（基线实际数目，自己数）和 2 个自由函数在新文件里各出现一次、函数体逐字节相同，输出「函数名 → 新文件 → 起止行」。
3. **头文件**：`ClientManager.h` 字节不变；`git diff --stat` 只列允许的文件。
4. **字符串字面量多重集**：完全相同。
5. **编译**：MSVC 32-bit Release（`ENABLED_AI_CONTROL=ON` + `ENABLE_TEST_HOOKS=ON`）编整个 `War3Launcher` 并链接；MinGW 32-bit Release 单编 5 个文件。0 error、0 新增警告，原样输出写进 `README.md`。
6. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1j.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1j\`：

- `J1-launcher-clientmanager-split.diff`
- `tools/split_batch1j.py`、`tools/verify_batch1j.py`
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- 启动 Launcher 自动登录本地 bnetd（`ClientManager` 日志里认证流程 `AUTH_INFO → AUTH_CHECK → ACCOUNTLOGON → LOGONPROOF` 走完、进聊天）。
- 房间页出现房间列表、各房间 Ping 有值（`Test-RoomFlow.ps1`）；`Test-RoomCommands.ps1` 全过。
- 大厅聊天收发一句（`Test-ChatTranslateSend.ps1` 或 RemoteControl `say`）。
- BNFTP：日志里 `bncache.dat` / 图标文件检查走完，无下载失败。
- 退出 Launcher 一次，无崩溃转储。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1j-launcher-clientmanager-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `handleGameList`（约 420 行）内部拆小函数：本批只搬不拆，可在 `DESIGN.md` 写建议。
- `AiControlManager.cpp`（2,935 行）：用户正在改，不排。
- `NetworkManager_Ipc.cpp`（2,540 行）、`NetworkManager_Responses.cpp`（2,454 行）、`GameManager.cpp`（1,829 行）：下批候选。

## 完成说明

已完成。基线 War3Launcher `main@4099613`。本批没有改主仓库、没有提交、没有推送。工作区里原有的未提交改动没有带进补丁。

交付目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1j\`：

- `J1-launcher-clientmanager-split.diff` 181214
- `tools/split_batch1j.py` 15966
- `tools/verify_batch1j.py` 15918
- `MOVE-CHECK.md` 3827
- `DESIGN.md` 4281
- `README.md` 8993

分析文档：`analyses/refactor-batch1j-launcher-clientmanager-split.md` 1396，`analyses/refactor-batch1j-launcher-clientmanager-split-mindmap.md` 1088。

校验摘要：基线实际 59 个 `ClientManager::` 定义和 2 个自由函数，拆分后数量不变，函数体差异 0，字符串字面量 466 条不变。`applyDirectConnectForLocalHost` 去掉 `static` 并声明在 `ClientManager_internal.h`。`ClientManager.h` 未改。MSVC 32-bit Release 编出 `War3Launcher.exe`，本批文件新增警告 0。五个动过的 `.cpp` 用 MinGW 编成 `.obj`，退出码 0。干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 都成功，重跑 `split_batch1j.py` 得到同一份 diff。实机清单在 `DESIGN.md`，留给审核人。

## Claude 复核与合入（2026-12-18）

- 复核：基线 `4099613`，在 Gemini 6k 之后 `git apply --cached --check` 与 `git apply` 都通过。把 `applyDirectConnectForLocalHost` 定义行的 `static` 去掉后，61 个块（59 个成员函数 + 2 个自由函数）逐字节各在一个文件，守卫一致，470 条字符串不变，无 BOM、全 CRLF；`ClientManager.h` 未改；原文件末尾无换行，留在 `ClientManager_Rooms.cpp` 末尾；`split_batch1j.py` 重跑与交付补丁逐字节相同。
- 小瑕疵（不影响）：每个新文件都带了原文件里被 `/* … */` 注释掉的 `ENABLE_PERFORMANCE_MONITOR` include 块（任务允许拿不准时全带 include）。
- 编译：5 个文件 MSVC 单编与 MinGW 单编都 0 警告；MSVC 全量通过。
- 实机：每次重连认证 `AUTH_INFO → AUTH_CHECK → ACCOUNTLOGON → LOGONPROOF → 认证成功` 走完；文件时间 / 图标数据检查无错误；`Test-RoomFlow` 6/6、`Test-RoomCommands` 25/25、`Test-ChatTranslateSend` 10/10（首跑 1 项首条翻译 5,452 ms 超过 5 s 门限，外部翻译服务延迟，重跑 0.9–1.5 s 通过）；退出 Launcher 无崩溃转储，线程按顺序停（IPC 最后）。
- 合入：War3Launcher `2b5bc73`。
