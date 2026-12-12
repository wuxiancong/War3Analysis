# 低版本（≤1.25）无法进房的原因分析

- 模型：Claude Opus 5.5
- 时间：2026-12-12
- 目的：查明为什么只有 1.26 / 1.27 能看到游戏列表、加入 Bot 房间并开局，并给出让更多版本可用的方案。

## 结论

问题不在 bnetd，也不在虚拟客户端的版本号上报。1.24–1.25 卡在 hook 偏移表；≤1.23 还多卡在地图和 j 脚本上。

| 环节 | 现状 | 是否限制版本 |
|---|---|---|
| bnetd `versioncheck.json` | 收录了 1.17–1.28 的全部条目；`allow_unknown_version = true`、`allow_bad_version = true` | 不限制 |
| bnetd 游戏列表过滤（`handle_bnet.cpp` `_glist_cb`） | 只有房主和玩家**都**匹配到 versiontag、且两者 tag 不同时才隐藏房间。Bot 上报的 versionid=0x1B、exeVersion=0x011A0001（1.26a），与任何条目都不符，bnetd 走 `skipping versioncheck`，Bot 连接没有 versiontag，所以所有版本都能看到 Bot 的房间 | 不限制 |
| Launcher 虚拟客户端（`ClientManager::onConnected`） | 上报**所选版本**的 version byte，不是固定的 1.27。实测 1.25.1 → versionid=0x19，bnetd 匹配 `W3XP_125B` | 不限制 |
| Bot `war3files` | Bot 只拿根目录的 War3.exe / Game.dll / Storm.dll 登录战网，用 common.j / blizzard.j 算地图 CRC。common.j / blizzard.j 在 1.24.1–1.27 完全相同（MD5 0A508F20 / CAD98705），1.17–1.23 是另一套（57694BD8 / 6AEBE743） | 只限制 ≤1.23 |
| 地图 DotA v6.83d | 需要 1.24+ 的 native；≤1.23 建房报 ERR_MAP_NOT_SUPPORTED | 只限制 ≤1.23 |
| **hook 偏移表** | 见下节 | **限制 ≤1.25** |

## 根因：GetFirstVisibleIndex 的偏移表是 FillMyList 的复制品

`hooker/war3hook_offsets.cpp` 中，1.17–1.25.1 这 9 个版本的 `g_offsetsForGameGetFirstVisibleIndex[0]` / `[1]` 与 `g_offsetsForGameCustomGameFillMyList[0]` / `[1]` 数值完全一样，只有 1.26 / 1.27 是各自的真实地址：

| 版本 | FillMyList[0] | GetFirstVisibleIndex[0] | FillMyList[1] | GetFirstVisibleIndex[1] |
|---|---|---|---|---|
| 1.0.17.5988 | 0x22712A | 0x22712A（复制） | 0x2278B0 | 0x2278B0（复制） |
| 1.0.20.6048 | 0x22712A | 0x22712A（复制） | 0x2278B0 | 0x2278B0（复制） |
| 1.20.4.6074 | 0x22723A | 0x22723A（复制） | 0x2279C0 | 0x2279C0（复制） |
| 1.21.0.6263 | 0x22A40A | 0x22A40A（复制） | 0x22AB90 | 0x22AB90（复制） |
| 1.22.0.6328 | 0x5AAE8A | 0x5AAE8A（复制） | 0x5764F0 | 0x5764F0（复制） |
| 1.23.0.6352 | 0x5AC9AA | 0x5AC9AA（复制） | 0x5781B0 | 0x5781B0（复制） |
| 1.24.1.6374 | 0x5BB39A | 0x5BB39A（复制） | 0x5B56A0 | 0x5B56A0（复制） |
| 1.24.4.6387 | 0x5BB44A | 0x5BB44A（复制） | 0x586C20 | 0x586C20（复制） |
| 1.25.1.6397 | 0x5BAA7A | 0x5BAA7A（复制） | 0x5B4D80 | 0x5B4D80（复制） |
| 1.26.0.6401 | 0x5BACAA | **0x56C305** | 0x5861B0 | **0x55DBE0** |
| 1.27.0.52240 | 0x2D091A | **0x28C058** | 0x2D5070 | **0x291B10** |

结果：在 ≤1.25 上，两个 inline hook 装在同一条指令上，后装的 GetFirstVisibleIndex 覆盖了 FillMyList 的跳转。

另外，`hook-5c-latent-bugs.md` 已经记录：1.25.1 的 FillMyList[1]（0x5B4D80）与实际 E8 调用目标 0x585F80 不符，1.24.1 的 0x5B56A0 也可疑。也就是说 ≤1.25 的 FillMyList[1] 本身也要重核。

## 实机现象（1.25.1，2026-12-12 01:51–02:01）

1. `start hold`：Bot 7 秒内建房，虚拟客户端进房（Bot 收到 W3GS 0x1E）。bnetd 和 Bot 两侧都正常。
2. `startgame`：war3 启动，hook 装载，进入自定义游戏列表（scene=3）。之后每 8 秒收到一次 SID_GETADVLISTEX，列表里有 Bot 的房间。
3. `[GetFirstVisibleIndex] ❌ 终止: 关键 UI 指针为空 (ListBox:00000000)`，随后 `[FindRoom] 非法指针`，上报错误码 428。FillMyList 一次都没触发（日志 0 行）。自动进房中止。
4. 3 分钟后的 JoinMyRoom 是手动点击触发的，Bot 没有收到 war3 的连接。

第一次尝试时 war3 弹出 “unable to initialize DirectX”，与之前 1.0.17 的 D3D 设备为空属于同一类偶发问题，第二次没有复现。

## 同类可疑表

扫描 `war3hook_offsets.cpp` 的 173 张表，下面这组在 ≤1.25 完全相同、只在 1.26 / 1.27 不同：

- `g_offsetsForGameLobbySendChatMessage[0]` / `[1]` 与 `g_offsetsForGameRoom_SendChatMessage[0]` / `[1]`。在 ≤1.25 上这会影响房间内聊天（例如 `/start`、命令回显）。

## 修复方案

1. **1.24.1 / 1.24.4 / 1.25.1（无需改 Bot）**
   - 以 1.26 的 0x56C305 / 0x55DBE0 和 1.27 的 0x28C058 / 0x291B10 为参照，在这三版 Game.dll 中按特征码或调用关系找出 GetFirstVisibleIndex 的真实地址。
   - 同时重核这三版的 FillMyList[1] 和 Room_SendChatMessage。
   - 回填偏移表，再实机跑建房 → 进房 → 开局 → 进游戏。
2. **1.17–1.23（Bot 也要改）**
   - 同样补齐上述偏移，覆盖这 6 个版本。
   - Bot `war3files` 增加按版本区分的 common.j / blizzard.j（例如 `war3files/1.23/`）；CRC 计算按房间版本选取。
   - 准备一张支持 ≤1.23 的地图（DotA 6.83d 不行）。
   - 房间要按版本分开：同一个房间只能接收同一套脚本的客户端。

## 第 1 步修复结果（2026-12-12）

### 定位方法

全部地址都在 `War3Launcher/versions/<版本>/Game.dll` 上用 capstone 反汇编核对，并以 1.26 / 1.27 的已知地址为参照：

- **GetFirstVisibleIndex**：调用点特征是 `mov [edi+1FCh], …; mov ecx, edi; call X`，被调函数开头读 `[ecx+238h]`。每个版本恰好命中 1 处；1.26、1.27 的命中结果与原表一致。
- **Room_SendChatMessage**：被调函数会检查以 `/` 开头的输入（`cmp al, 2Fh`），随后比较 `'BNET'` 标记（`cmp eax, 424E4554h`），并读 `[edi+200h]`（聊天输入框）。调用点在消息分派 switch 的一个 case 中：`push eax; mov ecx, esi; call X; mov eax, 1; pop esi; … ret 4`。1.22–1.26 另外用“SEH 帧 + `sub esp, 36Ch`”的函数开头核对了一遍，两种方法结果一致。1.17–1.21 的编译器不生成这种帧，这几个版本的函数开头是 `push ebp; mov ebp, esp; sub esp, 938h; push esi; mov esi, ecx; mov ecx, [esi+200h]`。
- **FillMyList[1] / NetEventBroadcasting[1] / NetEventSlotInfoJoin**：取 `[0]` 处 `E8` 指令的实际调用目标。
- **BnetMainUIHideFrames**：1.24.1、1.24.4、1.25.1、1.26 在各自地址处的指令序列完全相同：`mov ecx, [esi+1D4h]; mov edx, [ecx]; mov eax, [edx+0D0h]; call eax; mov ecx, esi; call …`。
- `getListBoxWar3()` 用的 `JoinPanel+208h`、`doSomeThingsBeforeCallGameGetFirstVisibleIndex` 用的 `ListBox+1F0h`，在全部 11 个版本里都相同，handler 不用改。

### 修正后的地址（RVA）

GetFirstVisibleIndex（`[0]` 为调用点，`[1]` 为被调函数）：

| 版本 | [0] | [1] |
|---|---|---|
| 1.0.17.5988 | 0x2062C3 | 0x206060 |
| 1.0.20.6048 | 0x2062C3 | 0x206060 |
| 1.20.4.6074 | 0x2063D3 | 0x206170 |
| 1.21.0.6263 | 0x209593 | 0x209330 |
| 1.22.0.6328 | 0x55C645 | 0x54DF20 |
| 1.23.0.6352 | 0x55E3F5 | 0x54FCD0 |
| 1.24.1.6374 | 0x56CD85 | 0x55E660 |
| 1.24.4.6387 | 0x56CE05 | 0x55E6E0 |
| 1.25.1.6397 | 0x56C0D5 | 0x55D9B0 |
| 1.26.0.6401 | 0x56C305（原值，已核对） | 0x55DBE0（原值，已核对） |
| 1.27.0.52240 | 0x28C058（原值，已核对） | 0x291B10（原值，已核对） |

Room_SendChatMessage：

| 版本 | [0] | [1] |
|---|---|---|
| 1.0.17.5988 | 0x23D1FD | 0x23D6B0 |
| 1.0.20.6048 | 0x23D1FD | 0x23D6B0 |
| 1.20.4.6074 | 0x23D30D | 0x23D7C0 |
| 1.21.0.6263 | 0x2404BD | 0x240970 |
| 1.22.0.6328 | 0x5A6F14 | 0x59F8B0 |
| 1.23.0.6352 | 0x5A8A34 | 0x5A13D0 |
| 1.24.1.6374 | 0x5B7424 | 0x5AFDC0 |
| 1.24.4.6387 | 0x5B74D4 | 0x5AFE70 |
| 1.25.1.6397 | 0x5B6B04 | 0x5AF4A0 |
| 1.26.0.6401 | 0x5B6D34（原值，已核对） | 0x5AF6D0（原值，已核对） |
| 1.27.0.52240 | 0x2D1C7A（原值，已核对） | 0x2DC3E0（原值，已核对） |

其余修正：

| 表 | 版本 | 原值 | 新值 | 原值的问题 |
|---|---|---|---|---|
| CustomGameFillMyList[1] | 1.24.1 | 0x5B56A0 | 0x586BA0 | 抄成了 JoinMyRoom[1] |
| CustomGameFillMyList[1] | 1.25.1 | 0x5B4D80 | 0x585F80 | 抄成了 JoinMyRoom[1] |
| BnetMainUIHideFrames | 1.24.4 | 0x5FE6B1 | 0x5BC2B0 | 抄成了上一张表（MainMenuACEndAddress）的 1.24.4 值 |
| NetEventBroadcasting[1] | 1.24.4 | 0x672B20 | 0x6683B0 | 等于 [0]（调用点本身） |
| NetEventSlotInfoJoin[0] | 1.24.4 | 0x682384 | 0x682B24 | 抄成了 1.26 的值，该处不是 call |
| NetEventSlotInfoJoin[1] | 1.24.4 | 0x67D040 | 0x67D7E0 | 抄成了 1.26 的值 |
| NetEventSlotInfoJoin[0] | 1.25.1 | 0x682384 | 0x682154 | 抄成了 1.26 的值，该处不是 call |
| NetEventSlotInfoJoin[1] | 1.25.1 | 0x682384 | 0x67CE10 | 等于 [0] |

其他版本在这几张表里的值，都用 `[0]` 处 `E8` 调用目标等于 `[1]` 的方法逐一核对过（共 33 + 22 项）。

### 1.24.4 开局即崩（与本次地址修正无关，原本就存在）

- 现象：`startgame` 启动 war3 约 2 秒后出现 0xC00000FD（栈溢出）。完整扫描崩溃线程的栈，hook.dll 的同一组帧重复约 1150 次，循环链为 Game.dll+0x5BC2DF → 0x593C90 → Storm → ntdll → hook.dll。日志在崩溃前同一毫秒内刷出几千行 “静默模式触发”。
- A/B 验证：把 1.24.4 的 GetFirstVisibleIndex 和 Room_SendChatMessage 改回旧值后重编，照样崩，说明这个崩溃早就存在。
- 根因：`g_offsetsForGameBnetMainUIHideFrames` 的 1.24.4 值是抄错的 0x5FE6B1，与 MainMenuACEndAddress 是同一个地址，两个 inline hook 叠在同一条指令上，互相跳转形成递归。改成 0x5BC2B0 后不再崩溃。

### 实机结果

修正后的构建，每个版本都走同一流程：`version` 切换 → `start hold` → `startgame` → 等到 `inGame=1`，再等 30 秒确认 war3 仍在运行、仍在游戏中：

| 版本 | 结果 | 从建房到进游戏 | 30 秒后 | 列表匹配 | 崩溃 dump |
|---|---|---|---|---|---|
| 1.24.1.6374 | 进入游戏 | 32 s | 存活 | 命中 | 0 |
| 1.24.4.6387 | 进入游戏 | 32 s | 存活 | 命中 | 0 |
| 1.25.1.6397 | 进入游戏 | 32 s | 存活 | 命中 | 0 |
| 1.26.0.6401 | 进入游戏 | 32 s | 存活 | 命中 | 0 |
| 1.27.0.52240 | 进入游戏 | 31 s | 存活 | 命中 | 0 |

每局开始时仍会出现一次 “GetFirstVisibleIndex 关键 UI 指针为空”：这是房间列表还没加载时的第一次调用，1.26 / 1.27 也一样，不影响进房。

### 尚未核对的可疑项（只影响非本次目标的版本）

- `g_offsetsForGameMainMenuBnetDisabled` 的 1.22 值 0x009E50，与相邻一张表相同（这个 hook 只在 1.27 安装）。
- `g_offsetsForGameBnetBadPassDialog__` 的 1.0.20（第 5 组）和 1.27（第 15 组），与前一组相同。
- 1.17–1.23 还需要换地图、Bot 端加按版本区分的 j 脚本，才能真正进游戏（第 2 步）。

## 第 2 步：1.17–1.23 用测试图建房进游戏（2026-12-12，Claude Opus 5.5）

目的：DotA 6.83d 用到 1.24 才有的 native，1.17–1.23 加载不了；另做一张全版本通用的测试图，并让 Bot 按玩家版本选 common.j / blizzard.j。

### 测试图 W3Test.w3x

- 由 `War3Bot/tools/make_testmap.py` 生成：64×64 Lordaeron 平地、无装饰物，MPQ v1 不压缩。
- 玩家与势力布局照搬 DotA 6.83d：玩家 1–5 近卫、7–11 天灾，共两个势力。每个在场玩家出生时给一个农民。
- `war3map.j` 只用 1.17 就有的 native。注意 `SetPlayerRacePreference` 的参数要用 `RACE_PREF_*`，写成 `RACE_*` 会让脚本编译失败，war3 静默退回主菜单。
- 直接 `war3.exe -loadfile` 加载：1.17、1.23、1.26 都能进游戏。

### 版本脚本与地图 CRC

- 1.17–1.23 的 common.j / blizzard.j 完全相同（MD5 57694BD8 / 6AEBE743），但和 1.24–1.27 的不同（0A508F20 / CAD98705）。地图 CRC 由这两个脚本加上 war3map.j 算出，所以同一张图在两组版本下 CRC 不同。
- Bot：`war3files/1.23/` 放 1.23 War3Patch.mpq 里的两个脚本。`War3Map::load(path, scriptDir)` 优先从 scriptDir 读，缓存键带上 scriptDir。
- 建房模式：`test` 用 W3Test.w3x 和 1.24+ 脚本，`test23` 用 W3Test.w3x 和 `war3files/1.23` 脚本。房名前缀 [TEST] / [TEST23] 同时标明该房适用的版本。
- Launcher：
  - RemoteControl 新增 `mode <ModeAndMap>|default`，只在本次运行有效。
  - `mode TEST` 时按已装游戏版本自动取 TEST23（第二段 ≤23）或 TEST。
  - W3Test.w3x 内置在 qrc（`:/maps/W3Test.w3x`），建房前缺失时复制到 `<游戏>/Maps/Download`。
  - RoomManager、NetworkManager_Responses、RoomComponent.qml 和 hook 的 `/host` 模式白名单都认 TEST / TEST23。

### 实机结果（roomver：version → mode TEST → start hold → startgame → 等 inGame=1 + 30 秒）

| 版本 | 有效模式 | 结果 | 说明 |
|---|---|---|---|
| 1.0.17.5988 | TEST23 | 未进游戏 | 自动登录跳转（Return 2）后 war3 不再有任何 Battle.net 动作，停在登录阶段 |
| 1.0.20.6048 | TEST23 | 未进游戏 | 与 1.17 相同 |
| 1.20.4.6074 | TEST23 | 未建房 | Launcher 没进到房间（NO-ROOM） |
| 1.21.0.6263 | TEST23 | 崩溃 | 装完钩子后崩溃：0xC0000005，EIP = game.dll+0x24200A，栈上是 hook.dll 的调用 |
| 1.22.0.6328 | TEST23 | 未进游戏 | 收到游戏列表、命中房间（fill=1、matched=1），但没有发出加入；LaunchWatchdog 在 progress=215 / stateCode=325 超时，界面还原后回到主菜单 |
| 1.23.0.6352 | TEST23 | **进入游戏** | 28 s 进游戏，30 s 后仍存活 |
| 1.24.1.6374 | TEST | **进入游戏** | 28 s |
| 1.26.0.6401 | TEST | **进入游戏** | 25 s；DotA（AP83）回归同样能进游戏，34 s |

结论：

- 地图和脚本这条链路已经通了：1.23 用 1.23 脚本算出的 CRC 能通过地图校验，并进入游戏。
- 1.17–1.22 卡在更前面的 hook 流程：登录、加入房间、启动期崩溃。这些都是各版本 game.dll 偏移的问题，和地图无关，需要逐个版本继续逆向：
  - 1.17 / 1.0.20：登录后不进 Battle.net 界面；
  - 1.20：没能建房；
  - 1.21：game.dll+0x24200A 处崩溃；
  - 1.22：加入房间那一步失效。

## 第 3 步：1.17–1.22 逐版逆向（2026-12-12，Claude Opus 5.5）

目的：查清第 2 步里 1.17–1.22 失败的原因并修复。工具：`w3dis.py`（capstone 反汇编各版 game.dll）、`spintrace.py`（在 game.dll 指令处临时写 `EB FE`，轮询线程上下文确认执行路径）、minidump 寄存器和栈、hook.pdb 符号解析。

### 1.22：游戏列表与 MAPCHECK 里的地图 SHA1（1.23 才有）

- **列表解码**：1.22 的游戏信息解码函数 `0x644580` 要求数据恰好读完；1.23 的 `0x646210` 把末尾 20 字节 SHA1 当可选项，没有就填默认值。Bot 的 StatString 末尾总带 SHA1，1.22 解码失败。
- 解码失败后，加入函数 `0x5A5190` 读到未初始化的标志：`[esp+0xAC] & 0x200`（`0x5A5258`）被当成“存档游戏”，走存档分支报 `NETERROR_SAVEGAMENOTFOUND` 并静默退出，所以不发 W3GS 连接。
  - spintrace 路径：entry → gate（`0x5661C0` 检查 panel+0x204 编辑框非空）→ 取节点（ListBox vtable+0x148、`0x54E040` 读 +0x1F4）→ 解析（`0x5AE7B0`）→ 退出；正常路径应为 `0x5A533E` → `0x5A4ED0`（按节点加入）或 `0x565E20`（按名字加入）。
  - 1.23 对应：`0x5A6CB0` / `0x5680B0` / `0x54FDF0` / `0x5B02D0` / `0x646210`。
- **W3GS_MAPCHECK (0x3D)**：去掉 StatString 的 SHA1 后，1.22 能加入，但收到带 SHA1 的 MAPCHECK 时立即断开（Bot 日志：玩家客户端主动关闭）。而 1.23 的 MAPCHECK **必须**带 SHA1，不带会停在加载。
- 修复（Bot）：新增模式 `test22` = W3Test.w3x + `war3files/1.23` 脚本 + StatString 与 MAPCHECK 都不带 SHA1（`Client::setOmitMapSha1`）。`test23` 只给 1.23 用，仍带 SHA1。
- 修复（Launcher）：`mode TEST` 按已装版本取 TEST22（第二段 ≤22）、TEST23（=23）或 TEST（≥24）。hook 的 `/host` 白名单加 `test22`。

### 1.21：启动崩溃（game.dll+0x24200A）

- dump：`ebx = 0x6F70EB94`（game.dll 里的指针）被当成画面索引传给 `0x241F70`，`mov ecx,[edi+0x6F80BA50]` 越界。调用者是登录面板事件 case 25（`0x23114D`：`mov ecx,[esi+0x168]; call 0x241F70`），栈上是 `jumpWhenCallGameMainMenuUIInitFrames+0x1F`。
- 根因：`g_offsetsForGameBnetMainUIHideFrames` 的 1.21 项是 `0x248923`，误抄自 `g_offsetsForGameMainMenuLockingCount`。同一地址挂了两个钩子，主菜单代码被接到登录面板逻辑上。
  - 正确值是登录面板事件 case 22 的 `0x23112E`（`mov ecx,[esi+0x1D4]; mov edx,[ecx]; call [edx+0xD0]`），与 1.20 的 `0x22DF8E`、1.22 的 `0x5ABCF0`、1.23 的 `0x5AD810` 同一位置。
  - 登录面板跳转表：1.21 `0x23116C`、1.20 `0x22DFCC`，均为 26 项，case 22 / 25 位置一致。
- 次生问题：部分钩子失败时 `installAllHooks` 把状态退回 IDLE，d3d8 加载后 `startupHookSystem` 会再整套安装一遍。重装时 `hookGameGlobalFrameDefLookup` 从已改成 `E9 rel32 90` 的位置取表基址，读出 `0x90936CED`（DataPatch 报 415）。`hookGameMinimapPreferencePtr` 也有同样的问题。
  - 修复：这两处只在指针为空时取值。

### 1.17–1.21：一个“该版本没有”的钩子让整套安装判为部分失败

- `g_offsetsForGameNetCommandAllyPingXY` 的 1.17–1.21 项本来就是 `kNoOffset`，但 `hookGameNetCommandAllyPingXY` 返回 false，于是 `allOk = false`：
  - 不上报 105；
  - 不清理初始化数据；
  - 不启动静默 Alt+B 线程；
  - 状态退回 IDLE，引发上面的整套重装。
- 修复：版本标志为 0（≤1.21）且表中无偏移时按“该版本不支持”返回 true，函数指针仍为空（调用处已判空）。修复后 1.20 / 1.21 首轮即“全部成功”。

### 1.20：Launcher 账号认证失败

- 1.20 版本包的 `War3.exe` 是改过的，没有版本资源（原版是同目录的 `War3.org`，FileVersion 1.20.4.6074）。`BnetVersionCheckHelper::buildResponse` 读不到版本，报“无法读取 war3.exe 版本信息”，Launcher 不发建房（NO-ROOM）。
- 修复：读不到时依次退到 game.dll 的版本资源、所选版本号；校验和仍按实际运行的 war3.exe / Storm.dll / game.dll 计算。修复后版本校验通过 (0x51)，房间建好。
- 其余 10 个版本的 war3.exe 都有版本资源（1.0.17 的 game.dll 版本资源是 1.0.18.6030，不影响，因为 exe 有）。

### 同次扫描出的其它复制粘贴偏移

在全部偏移表里找“同一版本两个不同表 [0] 项同址”：

| 表 | 版本 | 旧值 | 新值 | 依据 |
|---|---|---|---|---|
| `g_offsetsForGameBnetMainUIHideFrames` | 1.21.0.6263 | 0x248923 | **0x23112E** | 见上 |
| `g_offsetsForGameBattleNetPanelCreate` | 1.0.20.6048 | 0x21FF05（= BattleNetChatVtable1） | **0x220C50** | 与 1.0.17 同址同字节（`55 8B EC 81 EC 00 02 00 00`），1.20 为 0x220D60 |
| `g_offsetsForGameGlobalConstStringGet` | 1.22.0.6328 | 0x009E50（= GlobalConfigFloatGet） | **0x5B96D0** | 1.23 `0x5BB350` 前 24 字节在 1.22 唯一匹配；同法得到 1.24.1 的 `0x5C9D40`，与表中一致；1.22 标志=1，钩 6 字节（`53 56 8B F1 85 F6`），边界正确 |
| `g_offsetsForGameNetRouterGlobalAddress` | 1.17–1.21 | 与 NetClientGlobalObject 同址（1.17 的 0x6E6ADF 甚至不是指令起点） | 未改 | 只用于 `GameNetEventBroadcasting` 里的一行调试日志；旧版对应全局（1.22 为 `[0x6FABC924]`，对象 0x6FABC910）无法可靠定位，留作已知问题 |

`[1]` 项（调用目标）同址的是共享函数，属正常：LogPasswordMixedCase / RegPasswordMixedCase、IniNetRouterToClient / SetNetRouterToClient；1.27 两个 ChatEditBarUIVtable 同址也是同一函数。

### 1.17–1.21：游戏自身连不上 Battle.net（未解决）

- 现象：自动登录跳转、ConnectDialog 静默（Mode A）之后，war3 从不调用 `connect()`（hook 的 ws2_32 connect 无日志，netwatch 无任何 TCP）。15 s 后 watchdog 报 124。
- **不挂 hook** 直接 `war3.exe -window` 再按 Alt+B，1.20 同样弹出“不能连接到 Battle.net……无效的 Battle.net 服务器”，也没有 TCP。所以这是旧版客户端本身和当前网关 / 环境的问题，不是钩子问题。
- 1.20 已确认的部分：
  - 主菜单 Battle.net 分支 `0x245B5D` → 登录起点 `0x248310` 会执行（spintrace 命中）。
  - `0x248310` 取 `[esi+0x4A0]` 网关列表里选中项的 host（+4），调 `0x28F4C0`（ecx='BNET'，edx=host）启动 BNET 提供者，之后异步失败。
  - 失败不经过 `NETERROR_COULDNOTCONNECT`（`0x247AC8`）、`NETERROR_CANTCONNECTBNET`（`0x24852C`），也不经过 `ERROR_ID_BADSERVER` / `ERROR_ID_CANTCONNECT` 的 7 个引用点（spintrace 均未命中）。
  - 注册表网关解析 `0x22A420`：要求格式号 ≥ 1001（`0x22A507`）。索引从 0 起、越界钳位（`0x22A650`），所以 `1001 / 00 / host / zone / name` 合法。网关名换成纯 ASCII 仍失败，排除名字编码。
  - 进 Battle.net 前还要加载 `termsofservice-<locale>.txt`、`newaccount-<locale>.txt`、`chathelp-war3-<locale>.txt`（`0x248DB0`，1.22 的 `0x597960` 逻辑相同），本次失败没走到这一步。
- 下一步：跟进 `0x28F4C0` 的 BNET 提供者初始化（可能在 Storm.dll 的 SNet 里），看在 connect 之前因何失败（DNS、UDP 测试、bncache.dat 等）。1.0.17 / 1.0.20 预计同因。

### 第 3 步实机结果（roomver，mode TEST 自动选版本）

| 版本 | 有效模式 | 结果 |
|---|---|---|
| 1.0.17.5988 / 1.0.20.6048 | TEST22 | 未复测（预计与 1.20 同：游戏自身连不上 Battle.net） |
| 1.20.4.6074 | TEST22 | 认证通过、建房成功；war3 连不上 Battle.net（不挂 hook 同样） |
| 1.21.0.6263 | TEST22 | 不再崩溃、无 dump；连不上 Battle.net（同 1.20） |
| 1.22.0.6328 | TEST22 | **进入游戏**，25 s，30 s 后存活 |
| 1.23.0.6352 | TEST23 | **进入游戏**，25 s |
| 1.24.1 / 1.24.4 / 1.25.1 / 1.26 / 1.27 | TEST | **进入游戏**，25–26 s |
