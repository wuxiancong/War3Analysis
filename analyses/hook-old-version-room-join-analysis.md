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
