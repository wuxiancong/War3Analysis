# Gemini 任务：重构 Batch 4b：Client 广播槽改定向派发、私网 IP 判定统一、SettingsManager 表驱动（RF-09 + RF-08 遗留，出补丁，不直接改源码）

- 派发人：Claude（Opus 5.5）
- 时间：2026-12-11
- 用户原话：「开始 Batch 4b」。`isPrivateOrLocalIp` 的统一语义已由用户选定（见 G2）。

## 背景

- 审查报告：`analyses/war3-refactor-audit.md` 的 **RF-09**（§R4：`Client` 23 个广播槽、`SettingsManager` 81 个 setter）与 **RF-08** 第 2 条（`isPrivateOrLocalIp`）。**报告里的行号已经过时**，一律以下面的基线重新定位。
- Batch 4a 已完成并推送（拆文件、`W3GSWriter`、`sendError`、`FloatingPulseButton`、`DarkModalDialog`）。它把会改变行为的部分留给本批：
  - RF-09 的 23 个 `onClient*` 广播槽改定向派发；
  - `SettingsManager` 表驱动；
  - War3Bot 两份 `isPrivateOrLocalIp` 语义不一致，4a 没有合并（对比表见 `patches/refactor-batch4a/DESIGN.md` 的 F8 节）。
- **本批的标准**：
  - G1、G3、G4 仍是**零可见行为变化**（日志文本、协议字节、指令结果、UI、ini 内容一律不变），只改派发方式和代码组织。
  - **只有 G2 有意改变行为**，而且只能改成下面规定的语义。
  - 做不到"完全一致"的地方不要硬改，写进 `DESIGN.md` 的"未合并项"交给 Claude 决定。
- 不在本批：
  - `loadAllSettingsFromIni`（467 行加载逻辑）；
  - War3Launcher 的 `isPrivateOrLocalIp`（只对比，不改）；
  - `LogTreeBuilder`；
  - RF-12 / RF-13 / RF-15 / RF-16；
  - 安全相关（签名密钥存放、6120 鉴权、`bindemail`）。

  **不要顺手改。**
- 基线（均已推送到 GitHub）：
  - War3Bot `main` **`06b133e`**
  - War3Launcher `main` **`f54fa5d`**
  - workspace `main` `c644a4f`：本批不改 workspace。
- **测试脚本已搬家**：现在在 `War3Bot/test/scripts/`（`Test-StateRefactor.ps1`、`Test-Batch2Concurrency.ps1`、`Test-Batch3b.ps1`、`Test-RoomFlow.ps1`、`Test-Batch1Refactor.ps1`、`Check-ProtocolSync.ps1`）。运行时位于 `C:\War3Run\War3Bot\test\scripts`，结果写 `C:\War3Run\War3Bot\test\results`，在 War3Bot「测试项目」页显示。

## 硬性约束（先读）

1. **编译用独立的 sparse worktree，放在 C: 盘，在 PowerShell 里建**。在 Git Bash 里 `'!/versions/'` 会被改写；非用不可时，先 `export MSYS_NO_PATHCONV=1`。
   ```powershell
   git -C D:\Qt\workspace\War3Launcher worktree add --no-checkout --detach C:\War3Build\b4b\War3Launcher f54fa5d
   git -C C:\War3Build\b4b\War3Launcher sparse-checkout set --no-cone '/*' '!/versions/'
   git -C C:\War3Build\b4b\War3Launcher checkout --detach f54fa5d

   git -C D:\Qt\workspace\War3Bot worktree add --no-checkout --detach C:\War3Build\b4b\War3Bot 06b133e
   git -C C:\War3Build\b4b\War3Bot sparse-checkout set --no-cone '/*' '!/updates/' '!/deploy/'
   git -C C:\War3Build\b4b\War3Bot checkout --detach 06b133e
   ```
   - 建好后用 `git sparse-checkout list` 确认规则原样，并确认 `versions/`、`updates/`、`deploy/` 不存在。
   - 配置参照各自 `build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\CMakeCache.txt`（Ninja、`CMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019`、MSVC x86）。
     - Launcher 先加 `-DENABLE_TEST_HOOKS=ON` 逐步验证；删掉 ON 构建目录后，再以 OFF 全叠编一次。
     - War3Bot 用 `GLOB_RECURSE`，新增 `.cpp` 要重新 configure。
   - **每个 diff 叠完都单独编译通过**，任何一步不过就停下写明原因。
   - C: 当前约 9.9 GB 可用。开工前和每次编译前看一下，**低于 1 GB 就停下报告**。不要清理任何不是你创建的文件（`C:\War3Build` 下已有别人的文件）。
   - 完成后两个 worktree 都 `git worktree remove`，删掉 `C:\War3Build\b4b`。
2. **不碰主工作区**：
   - War3Launcher 主工作区有别人未提交的 `hooker/*` 改动（打野 AI）和用户的 `stash@{0}`：都**不要碰**，worktree 从 `f54fa5d` 建。
   - 不在 `D:\Qt\workspace\War3Launcher`、`D:\Qt\workspace\War3Bot` 里做任何 git 写操作。
3. **密钥与口令**：签名密钥不得打印，也不得出现在任何交付文件、diff、日志或终端输出里。账号密码（ini 里的 `Password`、`TestPassword` 等）同理。G4 的设置转储必须屏蔽这些键（见 G4）。
4. **不启动、停止、重启 bnetd / War3Bot / War3Launcher / war3，不跑实机测试，不截图。** 实机验证由 Claude 做；你写出步骤、命令和预期结果。
5. 不 commit、不 push、不改用户 ini、不改本地数据库。
6. 兼容 MSVC 与 MinGW。保持文件原有编码和换行（War3Bot `src/main.cpp` 是 **LF**，其余多为 CRLF，逐个看）；含中文的 PowerShell 脚本 UTF-8 **带 BOM**。
7. 不改对外可见的任何东西（**G2 规定的语义变化除外**）：
   - 日志文本（测试脚本靠它断言）；
   - RemoteControl 与 Bot IPC 命令集合和回复格式（**新增**测试命令除外，见 G4）；
   - `probe` / `room` / `status` 输出；
   - 协议封包字节；
   - UI 外观、文本、交互；
   - `Q_PROPERTY` / `Q_INVOKABLE` 名字；
   - QML 能看到的信号。

## 要做的步骤（每步一个 diff，按顺序叠加）

### A. War3Bot（基于 `06b133e`）

#### G1. `Client` 广播槽改定向派发（RF-09 第 1 条）

**现状**：
- `Client` 构造时把自己连到 `BotManager` 的 21 个信号和 `NetManager` 的 2 个信号（`client.cpp` 约 163–186 行，全部 `Qt::QueuedConnection`）。
- `BotManager` 要对某个 Bot 发指令时 `emit xxx(targetClient, ...)`，**所有** `Client` 的工作线程都会被唤醒，然后在槽开头执行：
  ```cpp
  if (targetClient && this != targetClient) return;
  ```
- 当前一共 23 处这样的守卫（`grep -n "this != targetClient" src/client*.cpp`）。

**要做**：
1. 新增一个派发辅助，只把调用投递到目标 `Client` 所在线程：
   - 形式不限，例如 `BotManager` 私有模板 `dispatchToClient(const Client *target, Fn&&)`，内部用 `QMetaObject::invokeMethod(target, functor, Qt::QueuedConnection)`；
   - functor 里用 `QPointer<Client>` 防目标析构；
   - 参数**按值捕获**，与现在排队信号复制参数的语义一致。
2. 把这 23 个信号的**每一个** `emit` 点改成调用派发辅助（包括 `war3bot.cpp` 里 `emit bm->getGameCreateInfo(...)` 这种写法，别漏）。然后：
   - 删掉对应的 `connect` 行和槽开头的守卫；
   - 不再有任何 `emit` 的信号从 `botmanager.h` / `netmanager.h` 删除。
3. 槽的**名字保留**；可以从 `public slots` 改成普通成员函数。`targetClient` 参数可以去掉，但要全部一致，并在 `DESIGN.md` 说明取舍。
4. 真正需要全员广播的保留信号不动：`controlPortChanged`，以及 `War3Bot` 的 5 个日志开关信号。

**必须逐条说明（`DESIGN.md` 的 G1 表，必交）**：

| 列 | 内容 |
|---|---|
| 信号 / 槽 | 名字 |
| `emit` 点 | 每一处的文件:行 |
| 目标来源 | `bot->client`、`targetClient` 局部变量…… |
| 目标会不会是空 | 给出证明：前面的判空 / 来源保证 |
| 处理 | 改了还是保留 |

1. **空目标**：现在 `targetClient == nullptr` 时守卫放行，**所有** `Client` 都会执行这个槽（实际是广播）。
   - 每个 `emit` 点都要判定目标能不能为空。
   - 能证明不为空的，直接定向。
   - 可能为空的，**保持现有语义**：空目标时仍然投递给全部现存 `Client`，并在表里标注出来，交 Claude 决定以后要不要收紧。**不要**悄悄改成"空目标什么都不做"。
2. **顺序**：`QueuedConnection` 信号和 `invokeMethod(..., QueuedConnection)` 都是往接收者线程投递事件，同一发送线程发往同一接收者的事件保持先后顺序。要确认：
   - 改完以后，同一个 `Client` 收到的指令顺序与之前相同；
   - 尤其是同一处代码先后发出的两个指令、以及定向指令与保留的广播信号交错时。
   有例外就列出来。
3. **线程**：`emit` 点所在的线程（主线程 / 网络线程）一一列出；确认 `invokeMethod` 的上下文对象就是目标 `Client`（它在自己的工作线程里），不会在发送线程同步执行。
4. **元类型**：原来排队信号依赖 `qRegisterMetaType` 的参数类型（`PreJoinData`、`CSUpdateProgressPacket`、`DisconnectFlag`、`QHash<QString,QPointer<QTcpSocket>>` 等），改成 functor 后不再需要。注册调用如果还有别处在用，就保留；没用了也**保留**，不在本批删。

**验证**：
- 编译；
- `grep "this != targetClient"` 结果为 0；
- 写出 Claude 跑哪些测试能覆盖这 23 类指令（见"验证材料"）。

#### G2. War3Bot `isPrivateOrLocalIp` 统一（RF-08 第 2 条，**有意改变行为**）

War3Bot 现在有两份，结果不一致：
- `Client::isPrivateOrLocalIp`（`client.cpp`，唯一调用在 `getListenAddr` 一带，判断公网模式下 `m_listenAddr` 能不能直接用）；
- `src/main.cpp` 的 `isPrivateOrLocalIpAddress`（`resolveAndSyncControlAddr` 里两处）。

**用户选定的统一语义**（一份实现，两处都调它）：

| 输入 | 新结果 | 说明 |
|---|---|---|
| 空串、主机名（如 `bot.example.com`、`localhost`）、任何非法 IP 文本 | **false**（不是私网） | 公网模式下配置成主机名会被保留，不再触发外网探测 |
| `127.0.0.0/8`、`::1` | true | |
| `10/8`、`172.16/12`、`192.168/16`、`169.254/16` | true | |
| `100.64.0.0/10`（CGNAT） | false | 与现在三份一致，不改 |
| `0.0.0.0`、其它公网 IPv4 | false | |
| IPv6 链路本地 `fe80::/10`、ULA `fc00::/7` | **true** | |
| IPv4 映射 IPv6 `::ffff:a.b.c.d` | **按其中的 IPv4 判断** | 例如 `::ffff:192.168.1.1` → true，`::ffff:8.8.8.8` → false |
| 其它公网 IPv6 | false | |

**要做**：
1. 一份实现：放在新文件（例如 `include/netaddress.h` + `src/netaddress.cpp` 的自由函数，或 `Client` 的静态函数），写清理由。`main.cpp` 和 `Client` 都调它，删掉多余的那份。
2. **行为影响说明（`DESIGN.md` 必交）**：逐个调用点写出改动前后的不同表现。至少覆盖：
   - `main.cpp` 本地模式（`is_local=true`）下 `control_addr` 是主机名：原来沿用主机名，现在改用探测到的物理网卡并写回 ini；
   - 公网模式下 `control_addr` 是主机名：原来进入外网探测，现在直接沿用；
   - IPv6 私网地址在两种模式下的变化；
   - `Client` 一侧哪些输入的结果变了（对照 4a 的 F8 表）。
3. **判定测试（必交）**：写一个不进仓库的独立测试程序（源码放交付目录 `tools/`），链接新实现，对上表每一行至少 2 个输入断言结果。同时把**旧的两份实现**原样拷进测试程序跑同一组输入，输出"旧 Client / 旧 main / 新"三列对照表写进 `PRIVATE-IP.md`，让变化一目了然。
4. War3Launcher 的 `NetworkManager::isPrivateOrLocalIp` **不改**，只在 `PRIVATE-IP.md` 里加一列对照，并在 `DESIGN.md` 列出它和新语义的差别（以后是否跟进由用户决定）。

### B. War3Launcher（基于 `f54fa5d`）

#### G3. `SettingsManager` setter 收口（RF-09 第 2 条）

**现状**：`managers/SettingsManager.cpp` 约 5,000 行，81 个 `set*`，大部分是同一个样板：
```cpp
void SettingsManager::setFpsLimit(int v)
{
    if(m_fpsLimit != v) {
        m_fpsLimit = v;
        emit displaySettingsChanged();
        saveRequest("Display/fpsLimit", true);
    }
}
```
另有一部分 setter 带额外动作，例如 `setCameraDistance` 的阈值判断和 IPC 下发，或者夹取、校验、联动别的字段。

**要做**：
1. **先分类（`DESIGN.md` 的 G3 表，必交）**：81 个 setter 逐个列出：

   | 列 | 内容 |
   |---|---|
   | setter | 名字 |
   | 字段 / 类型 | |
   | 比较方式 | `!=` / `qFuzzyCompare` / 阈值…… |
   | 信号 | 发了哪些，顺序 |
   | `saveRequest` | 键与 `isWar3Settings` 参数 |
   | 额外动作 | |
   | 归类 | "纯样板"或"有额外动作" |

2. 只收口"**纯样板**"的 setter：用一个私有模板辅助（例如 `template<class T> bool applySetting(T &field, const T &value, void (SettingsManager::*signal)(), const char *key, bool war3)`），或一张 `SettingSpec { key, iniGroup, iniKey, war3 }` 元数据表，由你选，写清楚理由。

   每个被收口的 setter，必须与原来**完全一致**：
   - 比较语义（原来是 `!=` 就仍是 `!=`；float 原来怎么比就怎么比）；
   - 赋值；
   - 发哪些信号、按什么顺序；
   - `saveRequest` 的键字符串和 war3 标志；
   - "值没变时什么都不做"的行为。

3. "**有额外动作**"的 setter：可以只把其中样板的那一段换成辅助、额外动作原样保留在前后。做不到逐行等价的整个保留原样，列进"未合并项"。
4. 头文件里的 `Q_PROPERTY`、`Q_INVOKABLE`、信号**一个都不改名、不删**；setter 的公开签名不变。

#### G4. `getSettingValueByName` 表驱动 + 设置转储测试命令

**现状**：`getSettingValueByName(group, prop)`（约 2332 行起）用一长串 `if (group == ...) if (prop == ...) return m_xxx;` 把 ini 键映射回字段，供 `saveSetting` 写 ini 用。它和 G3 的 `saveRequest` 键是同一套键。

**要做**：
1. 如果 G3 选了元数据表，让同一张表也承担这里的"键 → 当前值"查询；否则用单独的查找表（`QHash<QString, std::function<QVariant()>>` 或类似结构）替换 if 链。
   - **返回的 `QVariant` 类型和值必须与原来逐键相同**：比如原来返回 `int` 的不能变成 `qint64`，原来返回 `QString` 的不能变成 `QByteArray`。
   - 原来没覆盖的键，仍然返回原来的默认（无效 `QVariant` 或原来的兜底值）。
2. **新增测试命令（放在 `ENABLE_TEST_HOOKS` 内）**：RemoteControl `settingsdump [路径]`。
   - 把 `getSettingValueByName` 覆盖的**全部键**（按 `group/key` 排序）及其当前值、`QVariant` 类型名写进一个文本文件，回复 `OK <路径> <键数>`。
   - 键名中含 `password`、`token`、`secret`、`key`（不分大小写）的，值一律写成 `<redacted>`。
   - 这是 Claude 验证 G3 / G4 等价性的主要手段：改前、改后各转储一次，加载同一个 ini，逐行对比必须完全相同。
   - 所以**这个命令要先单独做成一个 diff（G4a），叠在基线上**，让 Claude 能先拿基线版本转储一次；然后才是 G3（setter 收口）和 G4b（查询表驱动）。
3. 给出"键全集"的来源：把源码里所有 `saveRequest("…")` 的键和 `getSettingValueByName` 覆盖的键两边对比。两边不一致的列出来（这本身可能是现存 bug：有 `saveRequest` 却查不到值，就写不进 ini）。**只报告，不修**。

## 验证材料（你写，Claude 执行）

在 `README.md` 里写清楚：

1. **编译**：两仓的 configure / build 命令；Launcher 的 ON / OFF 两种。
2. **G1**：
   - 对照 `DESIGN.md` 的 G1 表，写出每类指令被哪个现有测试覆盖。现有测试：
     - `Test-Batch2Concurrency.ps1` S1–S8：多房间、`/roomset`、开局 / 解散竞态；
     - `Test-StateRefactor.ps1`：房间流程、踢人、换位、开局；
     - `Test-Batch3b.ps1`；
     - `Test-RoomFlow.ps1`。
   - 没被覆盖的，写出怎么手动触发（RemoteControl / Bot IPC / 假玩家 `War3Analysis/tools/fake_player.py`），需要新测试命令的说明加在哪里（Bot 侧沿用 `main.cpp` 现有测试命令写法）。
   - 再写一个**定向的直接证据**：多 Bot 同时在线时，对一个 Bot 发指令，别的 Bot 的槽没有执行。可以加一个测试用的计数日志，只在已有的测试开关下输出，日志行格式写清楚；也可以给出别的可观察手段。
3. **G2**：`tools/` 测试程序的编译与运行命令；实机上 Claude 会在本地模式（`is_local=true`）下启动 War3Bot，确认 `[网络地址预决议]` 日志和 ini 里的 `control_addr` 与 `DESIGN.md` 预期一致。
4. **G3 / G4**：
   - `settingsdump` 改前 / 改后对比步骤；
   - 再列出 5–10 个有代表性的 setter（纯样板与带额外动作各几个），写出通过 UI 或 RemoteControl 改它们、再看 `GameConfig.ini` / 设置 ini 的步骤和预期（值写进去了、键名和原来一样、改回原值后文件不变）。
5. **回归**（Claude 跑，你写出推理说明为什么应保持全过）：
   - `War3Bot\test\scripts\Test-StateRefactor.ps1 -Tester Claude`（83 条）
   - `War3Bot\test\scripts\Test-Batch3b.ps1`（31 条）
   - `War3Bot\test\scripts\Test-Batch2Concurrency.ps1`（32 条）
   - `War3Bot\test\scripts\Test-RoomFlow.ps1`（6 条）
   - `War3Bot\test\scripts\Check-ProtocolSync.ps1`（2 条）
   - `Scripts\Start-AiGame.ps1 -Hero cm -NoLock`
6. 回滚方法。

## 交付

全部放在 `D:\Qt\workspace\War3Analysis\patches\refactor-batch4b\`：

| 文件 | 内容 |
|---|---|
| `g1-bot-targeted-dispatch.diff` | War3Bot，基于 `06b133e` |
| `g2-bot-private-ip.diff` | 叠在 G1 之上 |
| `g4a-launcher-settingsdump.diff` | War3Launcher，基于 `f54fa5d`（只加测试命令） |
| `g3-launcher-setters.diff` | 叠在 G4a 之上 |
| `g4b-launcher-setting-lookup.diff` | 叠在 G3 之上 |
| `PRIVATE-IP.md` | G2 三列 + Launcher 列对照表 |
| `tools/` | G2 判定测试程序源码 |
| `DESIGN.md` | G1 表（含空目标、顺序、线程结论）、G2 行为影响、G3 分类表、G4 键全集对比、**未合并项**、受影响文件、残留风险 |
| `README.md` | 应用顺序（`git apply`）、编译、验证步骤、回归、回滚 |

完成后在本文件末尾追加"## 完成说明"：时间、交付清单、编译结果、未合并项摘要、偏离说明、清理确认。另外**执行 `Get-ChildItem -Recurse` 列出交付目录全部文件（名字 + 字节数），原样贴进去**，作为文件确实落盘的证明。

## 验收标准（Claude 审核时会逐条检查）

1. 5 个 diff 按顺序干净应用；每一步单独编译通过（War3Bot 每步；Launcher 每步 ON，全叠再 OFF）。
2. G1：
   - `this != targetClient` 守卫为 0；
   - 所有 `emit` 点都在表里，没有遗漏（Claude 会 grep 核对）；
   - 可能为空的目标保持了广播语义；
   - 删掉的信号确实再无引用；
   - 回归测试全过；
   - 定向证据显示其它 Bot 不再被唤醒。
3. G2：
   - War3Bot 只剩一份实现；
   - 测试程序全部断言通过；
   - 对照表与 `DESIGN.md` 的行为影响一致；
   - 实机本地模式日志符合预期。
4. G3 / G4：
   - 基线与改后的 `settingsdump` 逐行相同；
   - 抽查的 setter 写 ini 行为相同；
   - `Q_PROPERTY` / `Q_INVOKABLE` / 信号零改动；
   - 未合并项都有理由。
5. 除 G2 外，日志文本、RemoteControl / IPC 命令与回复（新增的 `settingsdump` 除外）、`probe` 字段、协议字节、UI 全部没有变化。
6. 交付文件、diff、转储、终端输出里不出现签名密钥与账号密码。
7. 两个 worktree 已移除，`C:\War3Build\b4b` 已删除；两仓主工作区（含别人的 `hooker/*` 改动）与 War3Launcher `stash@{0}` 未被改动。
