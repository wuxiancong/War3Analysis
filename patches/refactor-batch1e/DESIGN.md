# Grok Batch 1e 设计说明

基线 War3Bot `main@3a3f813`。`loadMatch` 签名仍是 `Q_INVOKABLE QVariantMap loadMatch(const QString &path)`。没有新增 `MatchStatsProvider` 成员变量，没有改 QML。`CMakeLists.txt` 用 `file(GLOB_RECURSE SOURCES ... "src/*.cpp")`，新的 `src/matchstatsprovider_load.cpp` 会被自动编进 War3Bot，产品 CMake 没有改。

## 文件

- `loadMatch` 留在 `src/matchstatsprovider.cpp`，做 P0，然后依次调用 P1 到 P7，再返回。
- 跨阶段局部量放在 `LoadMatchState`，定义在 `include/matchstatsprovider_load.h`。
- 各段、动作分支和原来的 lambda 都是 `LoadMatchState` 的成员函数，这样搬过去的语句仍用原来的名字。P1 需要读 `m_cache`、调用 `scanMatches()`，所以 `matchstatsprovider.h` 只加了前置声明和 `friend struct LoadMatchState`。
- 原匿名命名空间里的辅助函数改成头文件里 `matchstats_detail` 的 `inline` 函数，两个编译单元共用。`scanMatches` 仍调用它们。
- 原来的函数内 `static` 正则和面板顺序表改成只初始化一次的访问函数，首次使用时构造，和原来的函数内静态对象一样。

## BotManager 桩

`loadMatch` 和 `scanMatches` 用到的产品调用点：

| 位置 | 调用 |
|---|---|
| 原 `scanMatches` | `BotManager::instance()`、`getAllBots()`、`Client::isLiveMatchActive()`、`Client::liveMatchPlayerPids()`、`Client::buildLiveMatchJsonObject(pid, false)` |
| 原 `loadMatch` 直播路径 | `BotManager::instance()`、`getBotByBotUserName(name, false)`、`Client::isLiveMatchActive()`、`Client::buildLiveMatchJsonObject(pid)` |
| 原 `loadMatch` 补玩家名 | `BotManager::instance()`、`getAllBots()`、`Client::currentMatchId()`、`Client::getDotaPlayerNameMap()` |

工具里的桩让 `instance()` 返回空指针，上面这些循环都不进入。离线档案的玩家名来自 JSON 和 `scanMatches` 填的缓存。`logger.h` 仍被产品源文件包含，`loadMatch` 正文没有调用日志宏，桩里不用实现 Logger。没有改产品代码去迁就工具。

## 时间与随机

`matchstatsprovider.cpp` 里唯一的 `QDateTime` 是 `buildMeta` 的 `QDateTime::fromMSecsSinceEpoch(startMs).toString(...)`。它由档案时间决定，同一台机器上两次运行一致。`loadMatch` 里没有 `currentDateTime`、`qrand`、`QRandomGenerator`、`QUuid`。比较时没有排除字段。

## lambda 改成的函数

| 原 lambda | 新函数 | 用到的状态字段 |
|---|---|---|
| `bumpTpType` | `LoadMatchState::bumpTpType` | `teleportBreakdown` |
| `formatActor` | `LoadMatchState::formatActor` | `out`、`playerPid`、`playerNamesByPid`、`playerHeroesByPid` |
| `buildInvSnapshot` | `LoadMatchState::buildInvSnapshot` | `invSlots` |
| `applyInventoryAcquire` | `LoadMatchState::applyInventoryAcquire` | `invSlots`、`lastUsedInvSlot`、`lastUsedInvSlotT`、`lastAcquiredSlot`、`lastAcquiredSlotT`、`recentMorphHistory`、`inventoryTimeline` |
| `applyInventoryRemove` | `LoadMatchState::applyInventoryRemove` | `puiEvents`、`invSlots`、`lastUsedInvSlot`、`consumedHistory`、`recentMorphHistory`、`inventoryTimeline` |
| `advanceSimTo` | `LoadMatchState::advanceSimTo` | `simX`、`simY`、`simTargetX`、`simTargetY`、`simT`、`simInited`、`simMoving`、`simAngle` |
| `ensureSeriesInit` | `LoadMatchState::ensureSeriesInit` | `seriesEvents` |
| `isPausedAtMs` | `LoadMatchState::isPausedAtMs` | `pauseIntervals` |
| `boardLabelOf` | `LoadMatchState::boardLabelOf` | `labels` |
| `addFinding` | `LoadMatchState::addFinding` | `acFindings`、`riskScore`、`hasStrongFinding` |

`InvSlotItem`、`ConsumedRecord`、`MorphRecord`、`GoldTickEvent` 挪到私有头，字段类型才能写出来。

## P3 控制流

主循环留在 `loadMatchP3`。按原来的 `if` / `else if` 拆出：

- `loadMatchActBuy`、`loadMatchActStop`、`loadMatchActMoveSlot`、`loadMatchActUseSlot`
- `loadMatchActId_10`、`loadMatchActId_11`、`loadMatchActId_12`、`loadMatchActId_13`、`loadMatchActId_66`、`loadMatchActId_01`、`loadMatchActId_02`

这些分支里的 `continue` / `break` 都在内层 `for` 里，没有跳出主循环，所以分支函数是 `void`。

主循环自己的 `continue` 有两处：

- 循环开头 `row.size() < 5` 仍留在 `loadMatchP3`。
- 聊天和 `0x6B` 同步尾段挪到 `loadMatchActChatSync`。这段原来的主循环 `continue` 改成 `return`。调用点是循环体最后一句，返回后进入下一条动作，和 `continue` 相同。内层循环的 `continue` 没有改。

没有主循环 `break`。

`loadMatchP3` 拆完仍有 346 行。留下的是循环头、每条动作的公共解码、数据包拼装、距离累计，以及动作分支之后的计数。这些语句的先后顺序和原来一样，再拆会把同一条动作的后半段拆散。

## 求值顺序

浮点累加、`QVariantMap` 插入顺序都按原语句顺序保留。`QHash` 没有改成 `QMap`。

- `exactCoordCounts` 只做 `value` / `insert`，最大键只在命中次数变大时更新，输出不依赖遍历顺序。
- `entropyBins` 在计算 `intervalEntropy` 时按 `constBegin` 到 `constEnd` 累加。加法顺序可能影响浮点末位。产品代码保持原样。K0 两次运行都设置 `QT_HASH_SEED=0`，所以这次比较是稳定的。

## 没有顺手改的疑点

- 购买支出注释写明：旧逻辑按每次 PUI 全价扣款，会把非消费同步算进去，预估可用金钱被高估支出。现逻辑只统计商店购买指令。这次没有改算法。
- 空位份额注释写的是选人后人均份额 `875 - 选人费`。这次没有改份额算法。

## 实机验证清单（由 Claude 执行）

- 在本机重跑 K0，比较基线和补丁。
- War3Bot 战绩页打开 3 局历史对局和 1 局实时对局，与改前截图逐项对照。
- 跑 `Test-BotPages` 和 War3Bot 的全部 `Test-*.ps1`。
