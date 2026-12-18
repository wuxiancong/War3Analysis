# Grok 任务：重构 Grok Batch 1e：War3Bot `MatchStatsProvider::loadMatch` 拆分（先建等价校验，零行为变化，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-17
- 用户原话：「分别给Gemini 和Grok 写任务」
- 同时进行：Gemini 做 Batch 6f（War3Launcher `hooker/war3hook_lobby.cpp` / `war3hook_ui.cpp` 拆文件，见 `gemini-refactor-batch6f.md`）。两批不在同一个仓库，互不影响。
- 前一批：你做的 1a–1d（`client.cpp` / `botmanager.cpp` / `netmanager.cpp` / `StatsPage.qml`）已合入 War3Bot `main@3a3f813`。
- 风格同 1a：**纯机械搬移、零可见行为变化、每步编译与脚本校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交、不推送**。

## 为什么是 `loadMatch`

双仓里剩下最长的函数（2,751 行，`src/matchstatsprovider.cpp:657-3407`），战绩页每打开一局都调它（`components/StatsPage.qml` 205 / 217 / 272 / 284 行的 `matchStats.loadMatch(path)`）。它读一个 `match_*.dat`，返回一个 `QVariantMap`：**输入是文件，输出是纯数据**。所以可以先做一个「同一批 `.dat`，拆分前后输出逐字节相同」的校验工具，拆完一跑就知道有没有改坏。这是本批的关键，**先交工具，再拆**。

函数内部的阶段（Claude 在基线上粗量，开工前自己核）：

| 段 | 行（约） | 内容 |
|---|---|---|
| P0 | 657–722 | 读文件、解析 JSON、取 `actions` / `players`、准备 `out` |
| P1 | 723–840 | 反作弊审计辅助统计（同坐标重复、瞬移接秒控、`teleportBreakdown`） |
| P2 | 841–1223 | 主循环要用的 lambda：`formatActor`、`buildInvSnapshot`、`applyInventoryAcquire`（≈180 行）、`applyInventoryRemove`、`advanceSimTo`，以及泉水坐标、运动学、仙女龙 / 舰队统帅状态 |
| P3 | 1224–2700 | **主事件循环**（≈1,480 行），逐条动作解码：物品、技能、移动、DotA 同步… |
| P4 | 2702–2830 | 时间序列：`ensureSeriesInit`、按秒前向填充、DotA 同步字段展开 |
| P5 | 2832–3118 | 经济：槽位 / 电脑份额、购买支出、600 ms 自增金钱序列、`isPausedAtMs`、面板顺序 |
| P6 | 3119–3357 | 操作统计与反作弊报告：APM、间隔变异系数 / 连击 / 熵、峰值与挂机、合并主机 L2 + 离线 L3 |
| P7 | 3358–3407 | 移动距离累计序列、组装返回 |

## 基线

- War3Bot `main@3a3f813`（已推送，工作区干净）。
- 用干净 worktree / 浅检出到 `C:\War3Build\b6k`，**不要直接改 `D:\Qt\workspace\War3Bot`**。

## 要做的

### K0：等价校验工具（先交这个，单独可用）

`tools/loadmatch_dump/`：一个 Qt 5.15.2 MSVC 32-bit **控制台**程序，对给定目录下所有 `match_*.dat` 调 `MatchStatsProvider::loadMatch`，把结果写成规范化 JSON（键排序、浮点固定格式 `%.9g`、`QVariantList` 保序），每局一个文件，再写一个汇总 `index.txt`（文件名 + 输出 SHA-256）。

- `matchstatsprovider.cpp` 依赖 `botmanager.h` / `logger.h`：先看 `loadMatch` 到底用到它们的什么。只用到日志宏的，在工具里提供最小桩；用到 `BotManager` 的，在 `DESIGN.md` 写清楚是哪几处、怎么桩，**不改产品代码去迁就工具**。实在桩不了，就把 War3Bot 构建目录里除 `main.cpp.obj` 外的目标文件一起链接。
- 输出里如果有随时间 / 随机变化的字段（`QDateTime::currentDateTime` 之类），列出来并在比较时排除，写进 `DESIGN.md`；Claude 初看没找到，但要你确认。
- 样本：`C:\War3Run\War3Bot\data\player_actions\` 下约 100 个 `.dat`（本机测试局）。**只读**：复制到 `C:\War3Build\b6k\samples\` 再用，不改原文件；样本里有账号名和对局数据，**不要放进补丁或交付目录**，交付里只放 `index.txt`（文件名 + 哈希）。
- 用法：`loadmatch_dump.exe <样本目录> <输出目录>`；`tools/compare_dumps.py <基线输出> <新输出>` 逐文件比较，任何差异退出码非 0 并打印第一处不同的 JSON 路径。
- 先在**基线**上跑一遍，把基线输出留着；之后每拆一步都重跑、比较。

### K1：拆分 `loadMatch`

1. 新文件 `src/matchstatsprovider_load.cpp`（照 1a 的办法：同一个类的成员实现）。`loadMatch` 本身留在原文件，只剩：P0 读文件 → 依次调用各段 → 返回。
2. 段之间共享的大量局部状态（`actions`、`playersObj`、`slotMap`、`seriesEvents`、`series`、库存 / 运动学状态…）收进一个文件内 `struct LoadMatchState`（定义在 `src/matchstatsprovider_load.cpp` 或新私有头 `include/matchstatsprovider_load.h`），各段写成 `static void loadMatchP1_xxx(LoadMatchState &st)` 一类的文件内函数，或 `MatchStatsProvider` 的私有成员（需要访问成员时）。**不新增成员变量。**
3. P2 的 lambda：被主循环按引用捕获了很多状态。可以变成 `LoadMatchState` 的成员函数，或接受 `LoadMatchState &` 的 `static` 函数；捕获的每个变量都要落在 `LoadMatchState` 里，`DESIGN.md` 列出「lambda → 新函数 → 用到的字段」。
4. **P3 主循环**：循环体按动作类型的大分支拆成若干 `static` 函数（以代码里的注释 / `if` 分支为准），循环本身留在一个函数里。分支之间有落空、`continue`、提前 `break` 的，拆出的函数用返回值保留同样的控制流，在 `DESIGN.md` 列出这些位置。**拆不干净的分支整体保留**，别硬拆；P3 拆完单个函数仍超过 300 行可以接受，写明原因。
5. 求值顺序是语义：浮点累加顺序、`QVariantMap` 插入顺序、`QHash` 遍历（如果输出依赖 `QHash` 遍历顺序，要指出来，**不要顺手改成 `QMap`**）。
6. 每拆完一段（P1、P2、P3、P4–P7）就编译 + 跑 K0 比较一次，结果按步写进 `MOVE-CHECK.md`。

## 必须遵守的代码风格

- 跟 `src/matchstatsprovider.cpp` 现有风格一致：4 空格缩进、`{` 不换行、中文注释、`qAsConst` / `QStringLiteral` 用法照旧。
- 文件编码 UTF-8（无 BOM）+ CRLF，新文件同样。
- 原注释跟着代码走，不删不改；新加的注释只写「这段做什么」，用中文。
- 不改函数签名（`Q_INVOKABLE QVariantMap loadMatch(const QString &path)`），不改 QML。

## 硬性约束（红线）

- **只动**：`src/matchstatsprovider.cpp`、新 `src/matchstatsprovider_load.cpp`、可选新 `include/matchstatsprovider_load.h`、`include/matchstatsprovider.h`（只加私有声明）。War3Bot 的 `CMakeLists.txt` 用 `GLOB_RECURSE src/*.cpp`，新文件不用登记（核实一下；改了 CMake 要说明）。
- **严禁改动**：War3Bot 其余 `src/`、`components/`、`main.qml`、`test/`、`updates/`；War3Launcher 全部。
- **零可见行为变化**：K0 比较全部样本 0 差异才算完成。
- 不做「顺手修复」：疑似 bug（例如注释里说的支出高估、份额算法）只记进 `DESIGN.md`。
- 本机内存小：编译 `-j2`；临时目录 `C:\War3Build\b6k`，结束删除（基线输出和样本也删，只留交付目录里的 `index.txt`）。
- **不跑实机**：不启动 / 关闭 bnetd、War3Bot、War3Launcher、war3，不连 6112 / 6116 / 6120 / `war3bot_ipc`，不复制 exe / dll 到 `C:\War3Run`。实机由 Claude 做。

## 每步校验（写进 `MOVE-CHECK.md`）

1. K0：基线输出 vs 每一步输出，全部样本 0 差异（列样本数、每步结果）。
2. 字符串字面量多重集：原 `loadMatch` 与拆分后全部新代码完全相同（标签文案、JSON 键名靠这条兜住）。
3. 编译：MSVC 32-bit Release 编整个 War3Bot（构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`），原样输出写进 `README.md`。
4. 在干净基线上 `git apply --check` 再 `git apply`，原样输出写进 `README.md`。

## 交付

目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1e\`：

- `K0-loadmatch-dump-tool/`（工具源码 + `compare_dumps.py` + 构建说明；不含样本、不含 exe）
- `K1-loadmatch-split.diff`
- `index-baseline.txt`、`index-after.txt`（文件名 + SHA-256，两份应完全相同）
- `MOVE-CHECK.md`、`DESIGN.md`、`README.md`

**实机验证清单**（写进 `DESIGN.md`，Claude 照做）：

- Claude 自己在本机重跑 K0（基线 vs 补丁）。
- War3Bot 战绩页打开历史对局 3 局、实时对局 1 局，与改前截图逐项一致。
- `Test-BotPages`、War3Bot 全部 `Test-*.ps1`。

分析总结另存 `D:\Qt\workspace\War3Analysis\analyses\refactor-batch1e-loadmatch-split.md` + `refactor-batch1e-loadmatch-split-mindmap.md`（注明模型 / 目的 / 命名 / 时间）。

做完在本文件末尾「完成说明」写「已完成 + 基线 + 交付清单（含文件名与字节大小）+ 校验结果摘要」。

## 不在本批

- War3Bot 其余 300～530 行函数（`Client::handleBNETTcpPacket`、`NetManager::setupDatabase`、`processMainCommand`、`Bot::setupClient`、`War3Map::load`、`DbManager::useShopItem`）：另排。
- War3Launcher：本批不碰（Gemini 在拆 `hooker/`）。

## 完成说明

已完成。基线 War3Bot `main@3a3f813ae376e42761075c116ffbe6c849eb49dc`。主仓库未改、未提交、未推送。

交付目录 `D:\Qt\workspace\War3Analysis\patches\refactor-batch1e\`：

- `K0-loadmatch-dump-tool/CMakeLists.txt` 1546
- `K0-loadmatch-dump-tool/main.cpp` 6672
- `K0-loadmatch-dump-tool/bot_stubs.cpp` 1047
- `K0-loadmatch-dump-tool/compare_dumps.py` 1981
- `K0-loadmatch-dump-tool/README.md` 1400
- `K1-loadmatch-split.diff` 357007
- `index-baseline.txt` 12300
- `index-after.txt` 12300
- `MOVE-CHECK.md` 1993
- `DESIGN.md` 5890
- `README.md` 51260

分析文档：`analyses/refactor-batch1e-loadmatch-split.md` 1246，`analyses/refactor-batch1e-loadmatch-split-mindmap.md` 987。

校验摘要：K0 对 100 个样本，P1、P2、P3、P4–P7 每一步都与基线相同，两份 index 字节相同。原 `loadMatch` 字符串字面量 953 条，拆分后仍是 953 条。MSVC 32-bit Release 编整个 War3Bot，0 error，没有 `warning C`。干净基线上 `git apply --check` 退出码 0，`git apply` 退出码 0，应用后的四个源文件与拆分工作树逐字节相同。`git apply` 只报告了原文里已有的行尾空白。实机战绩页和 `Test-*.ps1` 按任务留给审核人，清单在 `DESIGN.md`。

## Claude 复核与合入（2026-12-17）

- 复核：K1 在 `3a3f813` 上应用；用 K0 工具分别编译基线与拆分后版本，对 100 个当前样本（`QT_HASH_SEED=0`）输出全部相同。与 Grok 的 index 哈希不同只因输出含样本路径、且有 15 个样本更新。
- 小改：`matchstatsprovider.h` 把 `struct LoadMatchState;` 前置声明移到类注释之前。
- 合入 War3Bot，MSVC 编译通过。
- 实机：数据统计页打开历史对局，关键事件（含物品价格）、时间轴、地图轨迹、战绩统计表、技能与物品栏都正常；Test-BotPages 11/12，唯一失败 P5 是测试阈值问题（游戏列表空状态截图 19KB < 20KB），与本批无关；切换 9 页无 QML 报错。
- 编号：原 Batch 6k 改为 Grok Batch 1e（见 `refactor-batch-numbering.md`）。
