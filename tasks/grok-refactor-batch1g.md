# Grok 任务：重构 Grok Batch 1g：War3Launcher `managers/RoomManager.cpp` 按职责拆分（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6h（War3Launcher `hooker/war3hook_jass.cpp` 拆文件，见 `gemini-refactor-batch6h.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块，补丁上下文 3 行，互不冲突。
- 前一批：你的 Grok Batch 1f（`NetworkManager.cpp` 拆 5 个文件）已合入 `fa895c0`；Claude 独立复核 135 块逐字节一致，实机心跳与 6 个房间 / 聊天测试全过。
- 编号：Grok 单独编号，本批是 **Grok Batch 1g**，提交标题会写「重构 Grok Batch 1g：…」。见 `refactor-batch-numbering.md`。
- 风格同 1f：**纯机械搬移、零可见行为变化、每步编译与脚本校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/RoomManager.cpp`（4,613 行，142 个方法）是 Launcher 房间生命周期的全部实现：建房 / 进房请求、房间 TCP 收包、房间 ID 与离房保护、玩家与战绩、建房 / 启动状态机、几十个属性 setter、排位与天梯查询。和 `NetworkManager.cpp` 不同，它**没有段落标记**，但方法按职责成片排列，边界清楚；没有文件级 `static`、匿名命名空间或条件编译块（Claude 粗查过，你再核）。

## 基线

- War3Launcher `main@503ce7a`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai_*.inl`、`tester/...`），不要带进补丁。从基线取干净文件（`git archive 503ce7a` 只解编译需要的目录到 `C:\War3Build\g1g`），**别从主工作区复制**。C: 只剩约 3 GB，结束删除临时目录。
- `RoomManager.cpp` 改动频繁（最近 14 天 15 次提交），所以要交付**按方法名切分**的生成脚本（见下）。
- 仓库 `core.autocrlf=true`（库里 LF、工作区 CRLF）。请在 autocrlf=true 的检出里用 `git diff` 生成补丁，`README.md` 写明设置。（1f 的补丁就是这样做的，`git apply --cached` 也能用。）

## 要做的

### G1：`RoomManager.cpp` 拆成 6 个文件

沿用 `NetworkManager_Xxx.cpp` 的命名。下表是 Claude 在基线上按方法量的分法（首尾方法名是切点锚点，行号仅参考；可按实际依赖微调，调整写进 `DESIGN.md`）：

| 文件 | 从哪个方法到哪个方法（基线行号约） | 内容 |
|---|---|---|
| `managers/RoomManager.cpp`（保留） | 文件头 include … `instance`（39）、构造函数（44–242，含大量 `connect`）、析构、`setLaunchProtecting`、`cleanup`、`onMapCheckTimeout`、`onAppQuitCleanup`（到 716） | 生命周期与清理 |
| `managers/RoomManager_Requests.cpp` | `requestPreJoin`（717）… `isRoomInCooldown`（953–960）；`sendCreateRoomCommand`（3769）… `verifyMapCrc`（4005–4097） | 进房 / 离房 / 换位请求、建房与房间设置命令、进房、游戏路径与地图 CRC 校验 |
| `managers/RoomManager_Receive.cpp` | `onConnected`（961）… `onHostCommandReceived`（1951–2034）；`retireRoomIdLocked`（2035）… `onBotChanged`（2132–2140） | 房间 TCP 收包与分派、各 `handle*`、聊天包、断线 / 换服、准备状态与 ping 回包、主机命令；房间 ID 与离房保护 |
| `managers/RoomManager_Players.cpp` | `onStatsReplyFinished`（2141）… `setIsChatPopupVisible`（2488–2509）；`logReadyStatesTree`（4098）… 文件末尾（`onLeaderboardReplyFinished`，4554–4613） | 玩家信息、战绩、主机判定、弹窗可见性；准备状态日志、排位称号、天梯 / 详细战绩 / 在线状态 / 排行榜查询 |
| `managers/RoomManager_State.cpp` | `createSubStateToString`（2510）… `expireLaunchProtection`（3285–3299） | 建房子状态、启动子状态、`phase` / `transition` 状态机、进入 / 退出游戏通知 |
| `managers/RoomManager_Properties.cpp` | `setIsCreating`（3300）… `lastRoomName`（3763–3768） | 属性 setter（`setIsInRoom`、`setLaunchProgress`、`setRoomName`、`setGameMode`、`setSelectedMap` 等）与 `effectiveMode` / `clearRuntimeMode` |

规则：

1. 切点只能落在两个方法之间（方法前紧贴的说明注释跟着方法走）；每个方法**整段原样**搬走，在新文件里保持原相对顺序。
2. **`managers/RoomManager.h` 零改动**（声明、成员、信号槽、`Q_PROPERTY` 都不动）。
3. 如发现文件级辅助函数 / 常量被多个新文件使用，放进内部头 `managers/RoomManager_p.h`，逐个列进 `DESIGN.md`；没有就不建。
4. 每个新文件的 `#include` 只能是原文件已有 include 的子集（照 1f 的做法整块复制也可以，但不得加原文件没有的头），第一行 `#include "../managers/RoomManager.h"` 或原文件的写法。
5. 函数名、成员名、日志字符串（含 emoji、`├─ │ └─`）、信号发射顺序、定时器间隔一律不变。
6. `CMakeLists.txt`：新文件登记在 `managers/RoomManager.cpp` 下面（主程序 `PROJECT_SOURCES` 块），只改这一块。
7. 编码与换行：UTF-8 无 BOM + CRLF（工作区）。

### 生成脚本

交付 `tools/split_batch1g.py`：输入干净的 War3Launcher 根目录与 diff 输出路径，按**方法签名**（`RoomManager::<名字>(` 所在的定义行）定位切点，写出全部新文件和 diff；任一锚点方法找不到或出现两次就报错退出，不要猜。基线前进后 Claude 重跑 + `verify_batch1g.py` 即可。

## 硬性约束

- **只动**：`managers/RoomManager.cpp`、上面 5 个新 `.cpp`、（如需要）`managers/RoomManager_p.h`、`CMakeLists.txt`（只改主程序块）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/RoomManager.h`、其他 manager（含 `NetworkManager*`）、`components/`、任何 `.qml`、`tester/`、`translations*/`、`shared/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑似 bug 只记进 `DESIGN.md`。
- 房间密码相关代码（`setSendPassword`、`clearPendingRoomSettingsPassword` 等）只搬不改；补丁与文档里不得出现任何密码 / 密钥 / 账号原文。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1g.py`（参考你 1f 的 `verify_batch1f.py`），任何一项失败退出码非 0：

1. **方法表**：原文件定义的 142 个 `RoomManager::` 方法（及文件内自由函数 / lambda 所在方法）拆分后恰好定义一次，输出「方法 → 新文件」表。
2. **函数体逐字节**：每个方法（含紧贴的前置注释）拆分前后逐字节相同。
3. **行多重集**：原文件全部行 ⊆ 拆分后全部行；多出的只允许新文件 `#include` / 头注释，逐行列出。
4. **字符串字面量多重集**：完全相同。
5. **include 子集**：每个新文件的 include 都在原文件出现过。
6. **编译**：MSVC 32-bit Release 编整个 `War3Launcher`；MinGW 32-bit Release 把动过的 `.cpp` 单独编成 `.obj`（`503ce7a` 起 MinGW 的 hook 也能整体编过，可顺带全量）。0 error、0 新增警告，原样输出写进 `README.md`。
7. 干净基线上 `git apply --check` / `git apply` 原样输出；`split_batch1g.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1g\`：

- `G1-launcher-roommanager-split.diff`
- `tools/split_batch1g.py`、`tools/verify_batch1g.py`
- `MOVE-CHECK.md`、`DESIGN.md`（分组理由、include 清单、未合并项、实机清单）、`README.md`（命令与原样输出）

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- `War3Bot\test\scripts\` 下 `Test-RoomFlow`（建房 / 进房 / 离房三轮）、`Test-RoomCommands`、`Test-HoldSlot`（换位）、`Test-ReadyColor`（准备状态）、`Test-ChatTranslate`。
- `Scripts\Start-AiGame.ps1 -Hero cm`（启动状态机走完：建房 → 倒计时 → 进局 → 退出）。
- 启动器「战绩 / 天梯」界面打开一次（`Scripts\Show-LauncherPage.ps1 -Tab stats` 截图），确认排位称号与战绩正常。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1g-launcher-roommanager-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `onReadyRead`（约 164 行）、`transition`（约 190 行）函数内部拆分：先拆文件，函数内部另排。
- 构造函数里的大段 `connect`（约 200 行）抽成 `setupConnections()`：属于结构改动，另排。
- `managers/SettingsManager.cpp`（5,120 行）：下批候选。
- War3Bot：本批不动。

## 完成说明

已完成。基线 War3Launcher `main@503ce7a`。主仓库未改、未提交、未推送。用户原有的 `hooker/`、`tester/` 未提交改动没有带进补丁。

交付目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1g\`：

- `G1-launcher-roommanager-split.diff` 322528
- `tools/split_batch1g.py` 9955
- `tools/verify_batch1g.py` 10792
- `MOVE-CHECK.md` 2837
- `DESIGN.md` 3290
- `README.md` 158969

分析文档：`analyses/refactor-batch1g-launcher-roommanager-split.md` 1163，`analyses/refactor-batch1g-launcher-roommanager-split-mindmap.md` 993。

校验摘要：基线实际 155 个 `RoomManager::` 定义，拆分后仍是 155 个，函数体差异 0，字符串字面量 869 条不变。`RoomManager.h` 未改。MSVC 32-bit Release 编出 `War3Launcher.exe`，新增警告 0。六个动过的 `.cpp` 用 MinGW 编成 `.obj`，退出码 0。干净基线上 `git apply --check` 和 `git apply` 都成功，重跑 `split_batch1g.py` 得到同一份 diff。实机清单在 `DESIGN.md`，留给审核人。

## Claude 复核与合入（2026-12-18）

- 复核：干净基线 `503ce7a` 上 `git apply --cached --check` 与 `git apply` 都通过，与 Gemini 6h 依次应用不冲突。155 个方法逐字节各在一个文件，原文件没有丢行，876 条字符串不变；6 个文件用真实 MSVC 参数单编 0 警告；`split_batch1g.py` 重放与交付 diff 逐字节相同。
- 编译：MSVC 全量 0 警告；MinGW 6 个文件单编 0 警告。
- 实机：Test-RoomFlow 6/6、RoomCommands 25/25、HoldSlot 17/17、ReadyColor 7/7、ChatTranslate 8/8；`Start-AiGame` 建房到进局正常；战绩页排位称号与基础统计正常。
- 未覆盖：战绩页在线数据请求 `127.0.0.1:4000`（本地没有这个服务，12-17 旧版本同样 Connection refused），所以详细战绩、天梯、排行榜查询的回包处理没测到。
- 合入：War3Launcher `303f902`。
