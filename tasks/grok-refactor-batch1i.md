# Grok 任务：重构 Grok Batch 1i：War3Launcher `managers/ReplayManager.cpp` 按职责拆分（零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-18
- 用户原话：「继续给 Gemini 和 Grok 安排下一批重构任务。」
- 同时进行：Gemini 做 Batch 6j（War3Launcher `hooker/war3hook_gfx.cpp` 拆文件，见 `gemini-refactor-batch6j.md`）。**同一个仓库**，文件不重叠：你只动 `managers/`，Gemini 只动 `hooker/`；`CMakeLists.txt` 各改各的块，补丁上下文 3 行，互不冲突。
- 前一批：你的 Grok Batch 1h（`SettingsManager.cpp` 拆 8 个文件）已合入 `2251e4e`；Claude 独立复核 205 块逐字节一致，设置读写、改键方案切换、重启读回与房间测试全过。
- 编号：Grok 单独编号，本批是 **Grok Batch 1i**，提交标题会写「重构 Grok Batch 1i：…」。见 `refactor-batch-numbering.md`。
- 风格同 1h：**纯机械搬移、零可见行为变化、每步编译与脚本校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是这个文件

`managers/ReplayManager.cpp`（2,840 行）是启动器的录像管理：录像列表模型（QML 用）、勾选 / 删除 / 导入 / 播放、版本兼容判断、搜索排序与目录树、异步解析、对局结束与定时自动保存、W3G 文件头解析与修复。最近 14 天只改过 1 次，冲突风险低。文件开头有一个匿名命名空间（33–406：W3G 字节读写、CRC、zlib 解压、字符串解码、英雄识别），只被两处用到，拆分时要让它和用户待在同一个文件。

## 基线

- War3Launcher `main@d22b8b9`（已推送）。
- 工作区有**用户自己的未提交改动**（`hooker/war3hook_ai_*.inl`、`tester/...`），不要带进补丁。从基线取干净文件（`git archive d22b8b9` 只解编译需要的目录到 `C:\War3Build\g1i`），**别从主工作区复制**。C: 只剩约 2.5 GB，结束删除临时目录。
- 在 `core.autocrlf=true` 的检出里用 `git diff` 生成补丁（1h 就是这样做的，`git apply --cached` 可用）。

## 要做的

### I1：`ReplayManager.cpp` 拆成 5 个文件

下表是 Claude 在基线上按方法量的分法（首尾方法名是切点锚点，行号仅参考；可按实际依赖微调，调整写进 `DESIGN.md`）：

| 文件 | 从哪个方法到哪个方法（基线行号约） | 内容 |
|---|---|---|
| `managers/ReplayManager.cpp`（保留） | 文件头 include（1–32）；`instance`（408）… `selectedDetail`（631–725） | 单例、目录路径、列表模型（`rowCount` / `data` / `roleNames`）、选中项详情 |
| `managers/ReplayManager_Actions.cpp` | `refresh`（726）… `formatFileSize`（1161–1169） | 刷新、打开目录、勾选、删除、导入、播放、版本兼容、复制、格式化（含 `#ifdef Q_OS_WIN` 806–812） |
| `managers/ReplayManager_Tree.cpp` | `setSearchText`（1170）… `toggleExpanded`（1218–1266）；`rebuildFiltered`（1354）… `applyParsedResult`（1652–1682） | 搜索 / 排序 / 选中 / 展开、过滤重建、目录树、状态设置、按路径查找、异步解析与结果应用 |
| `managers/ReplayManager_AutoSave.cpp` | `onGamePathChanged`（1267）… `requestAutoSaveAfterMatch`（1343–1353）；`findLastReplayCandidate`（1683）… `stopIntervalSaveTimer`（1888–1907）；`scheduleAutoSaveRetries`（2031）… `tryAutoSaveIntervalReplay`（2253–2331） | 游戏 / 场景状态回调、对局录像会话、定时保存倒计时与定时器、自动保存重试、文件命名、保存最近录像 |
| `managers/ReplayManager_W3g.cpp` | 匿名命名空间（33–406）；`copyReplayFileShared`（1908–2030）；`parseW3gHeader`（2332）… 文件末尾（2840） | W3G 字节与 CRC 辅助、共享读取复制并修复文件头、W3G 头部 / 玩家 / 英雄解析 |

规则：

1. 切点只能落在两个顶层定义之间（方法前紧贴的说明注释跟着方法走）；每个方法**整段原样**搬走，在新文件里保持原相对顺序。
2. **`managers/ReplayManager.h` 零改动**。
3. 匿名命名空间（33–406，含 `kMagic`、`readU32`、`readU16`、`writeU32`、`computeW3gCrc32`、`inflateBlock`、`lookupHeroName`、`scanDotaHeroActions` 等）**整块**进 `ReplayManager_W3g.cpp`，保持匿名、一行不改。Claude 查过它只被 `copyReplayFileShared`（1958–2021）和 `parseW3gHeader`（2345–2776）用到。你再核一遍：若别的方法也用到，停下来写进 `DESIGN.md`，不要把它改成外部链接，也不要复制两份。
4. 每个新文件的 `#include` 只能是原文件已有 include（29 个）的子集，第一个 include 照原文件写法；不得加原文件没有的头。
5. 函数名、成员名、QML 角色名、文件名模板、日志字符串（含 emoji、`├─ │ └─`）、信号发射顺序、定时器间隔一律不变。
6. `CMakeLists.txt`：新文件登记在 `managers/ReplayManager.cpp` 下面（主程序 `PROJECT_SOURCES` 块），只改这一块。
7. 编码与换行：UTF-8 无 BOM + CRLF（工作区）。

### 生成脚本

交付 `tools/split_batch1i.py`：输入干净的 War3Launcher 根目录与 diff 输出路径，按**方法签名**（`ReplayManager::<名字>(` 所在的定义行；`autoSaveFolderPath` 有两个重载，要连参数一起匹配）和匿名命名空间的 `namespace {` / `} // 匿名命名空间` 两行定位切点，写出全部新文件和 diff；任一锚点找不到或出现两次就报错退出，不要猜。

## 硬性约束

- **只动**：`managers/ReplayManager.cpp`、上面 4 个新 `.cpp`、`CMakeLists.txt`（只改主程序块）。
- **严禁改动**：`hooker/`（Gemini 的范围）、`managers/ReplayManager.h`、其他 manager（含 `SettingsManager*`、`RoomManager*`、`NetworkManager*`）、`components/`、任何 `.qml`、`tester/`、`translations*/`、`shared/`。不碰 `stash@{0}`，不 `git stash`。
- **零可见行为变化**；不做「顺手修复」，疑似 bug 只记进 `DESIGN.md`。
- 补丁与文档里不得出现任何密码 / 密钥 / 账号原文，也不要把本机录像里的玩家名写进文档。
- 编译 `-j2`。**不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120，不复制任何 exe / dll 到 `C:\War3Run`。

## 每步校验（结果写进 `MOVE-CHECK.md`）

`tools/verify_batch1i.py`（参考 1h 的 `verify_batch1h.py`），任何一项失败退出码非 0：

1. **方法表**：原文件全部 `ReplayManager::` 定义（Claude 粗数约 80 个，以实际为准）拆分后恰好定义一次，输出「方法 → 新文件」表。
2. **块逐字节**：每个顶层定义（方法、匿名命名空间整块，含紧贴的前置注释）拆分前后逐字节相同。
3. **行多重集**：原文件全部行 ⊆ 拆分后全部行；多出的只允许新文件 `#include` / 头注释，逐行列出。
4. **预处理守卫**：`#ifdef Q_OS_WIN` 块（806–812）在新文件里守卫不变。
5. **字符串字面量多重集**：完全相同。
6. **include 子集**：每个新文件的 include 都在原文件出现过。
7. **编译**：MSVC 32-bit Release 编整个 `War3Launcher`；MinGW 32-bit Release 把动过的 `.cpp` 单独编成 `.obj`。0 error、0 新增警告；`README.md` 只贴命令、退出码和与本批文件有关的行。
8. 干净基线上 `git apply --check`、`git apply --cached --check`、`git apply` 原样输出；`split_batch1i.py` 重放与交付 diff 逐字节相同。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1i\`：

- `I1-launcher-replaymanager-split.diff`
- `tools/split_batch1i.py`、`tools/verify_batch1i.py`
- `MOVE-CHECK.md`、`DESIGN.md`（分组理由、include 清单、匿名命名空间用户核对结果、未合并项、实机清单）、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做；全部用 RemoteControl / 截图，不点界面）：

- 启动器设置 →「录像」子页（`Scripts\Show-LauncherPage.ps1 -Tab settings -SettingsTab 5`）：录像数、目录树正常（W3G 头解析、目录树、异步解析）。
- `Scripts\Start-AiGame.ps1 -Hero cm` 进局，结束后看录像目录里是否新增自动保存的录像、文件名符合命名方式（自动保存、`copyReplayFileShared`、文件名模板）。
- RemoteControl `setting set replaySaveIntervalMinutes …` 开定时保存一局再恢复（定时保存倒计时与定时器）。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1i-launcher-replaymanager-split.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付文件名与大小 + 校验结果摘要」。

## 不在本批

- `parseW3gHeader`（约 500 行）函数内部拆分：先拆文件，函数内部另排。
- 录像解析改成独立的解析类：属于结构改动，另排。
- `ClientManager.cpp`、`AiControlManager.cpp`：下批候选（后者与 AI 相关，先问用户）。
- War3Bot：本批不动。

## 完成说明

已完成。基线 War3Launcher `main@d22b8b9`。本批没有改主仓库、没有提交、没有推送。工作区里原有的 `hooker/`、`tester/` 以及 `main.cpp` 未提交改动没有带进补丁。

交付目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1i\`：

- `I1-launcher-replaymanager-split.diff` 191717
- `tools/split_batch1i.py` 12930
- `tools/verify_batch1i.py` 14392
- `MOVE-CHECK.md` 4080
- `DESIGN.md` 3821
- `README.md` 6572

分析文档：`analyses/refactor-batch1i-launcher-replaymanager-split.md` 1374，`analyses/refactor-batch1i-launcher-replaymanager-split-mindmap.md` 994。

校验摘要：基线实际 82 个 `ReplayManager::` 定义，拆分后仍是 82 个，函数体差异 0，字符串字面量 272 条不变。匿名命名空间整块进入 `ReplayManager_W3g.cpp`，用户是 `finalizeAndRepairW3gFile` 和 `parseW3gHeader`。`ReplayManager.h` 未改。MSVC 32-bit Release 编出 `War3Launcher.exe`，本批文件新增警告 0。五个动过的 `.cpp` 用 MinGW 编成 `.obj`，退出码 0。干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 都成功，重跑 `split_batch1i.py` 得到同一份 diff。实机清单在 `DESIGN.md`，留给审核人。

## Claude 复核与合入（2026-12-18）

- 复核：基线 `d22b8b9`，在当前 `main@6c69a28` 上 `git apply --cached --check` 与 `git apply` 都通过，在 Gemini 6j 之后应用不冲突。83 个顶层块逐字节各在一个文件，`#ifdef Q_OS_WIN` 块完整，277 条字符串不变，无 BOM、全 CRLF；`ReplayManager.h` 未改；`split_batch1i.py` 重跑与交付补丁逐字节相同。
- 任务书更正：直接用匿名命名空间的是 `finalizeAndRepairW3gFile` 和 `parseW3gHeader`（不是 `copyReplayFileShared`），三者都在 `ReplayManager_W3g.cpp`，无需提成共享声明。
- 编译：5 个文件 MSVC 单编与 MinGW 单编都 0 警告；MSVC 全量通过。
- 实机：录像设置页列出 216 个录像，版本与时长解析正确；局中 `setting set replaySaveIntervalMinutes 10` 后间隔计时器启动，10 分钟后按时保存 `TempReplay.w3g`（469 KB）；`killgame` 后游戏结束保存按 800 ms…7 s 重试等待（进程被杀，war3 不写 LastReplay，属预期）。测试后间隔已恢复 0。
- 未覆盖：正常结束一局后的自动保存。
- 合入：War3Launcher `2411da0`。
