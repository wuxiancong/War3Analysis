# 静默进房会被哪些弹窗挡住

- 分析模型：Grok 4.7
- 分析目的：找出从进程启动到进入房间之间会挡住静默进房的模态框，钉死截图里的声音失败框，并给出挂在现有 Glue `DialogShow` 上的白名单方案。只分析，不改源码。
- 命名方式：RVA 是各版 `game.dll` 默认基址 `0x6F000000` 下的偏移。现有钩子符号 `GameBnetBadPassDialog__`（24 字符）已经挂在 `DialogShow` 上。建议把白名单做进这个钩子，不另开入口。若要新符号，用等长的 `GameStartupPopupFilter__`。
- 分析时间：2026-12-13
- 截图：`War3Analysis/tasks/grok-startup-popups-sound-init.webp`（1.27.0.52240 主菜单，黄三角，「不能初始化声音设备，声音将被取消。」，一个「确定」）
- 英文文案来源：`artifacts/wc3-native-ui/UI__FrameDef__GlobalStrings.fdf`、`UI__FrameDef__NetworkStrings.fdf`。中文 MPQ 没有解出来，下表中文除截图原文外都是空的。

## 结论

截图是 Glue `DialogShow`，键是 `SOUND_BASESERVICES_FAILED`。中文句子没有从 MPQ 对上字节，这是按英文「Unable to initialize base sound services, sound is disabled.」和截图不提 3D 做出的对应，标为推测。触发条件是声音状态字的 bit 0 为 0：基础声音服务没初始化成功。点「确定」没有单独回调。调用点不读 `DialogShow` 的返回值，调用返回后状态机继续，声音保持关闭。

`game.dll` / `war3.exe` 里没有 `-nosound` 这个启动参数。注册表 `HKCU\Software\Blizzard Entertainment\Warcraft III\Sound` 里能读到 `nosoundwarn`（本机当前是 `1`），偏好表默认也是字符串 `"1"`，但两个弹窗调用点只测声音状态位，不读这个键。所以不能靠改注册表从源头消掉这个框。这件事没有改过注册表。

静默进房要拦的框，走现在这一个 `DialogShow` 钩子，按调用点前的 `mov ecx, &键名` 分三类动作。1.22–1.26 的入口是 6 字节，不能再叠一个 5 字节钩子。非静默和录像 `-loadfile` 用现成的 `isSilentMode()`：`replayMode` 为真时它直接返回假，框照常显示。

## 截图这一项

### 静态看到的（1.27.0.52240）

声音状态字在 `0xBE5D74`。读函数 `0x339D80`：`mov eax, [0x6FBE5D74]; ret`。初始化函数 `0x339DF0` 先在 `0x339E6F` 把该字清 0；基础服务成功才在 `0x33A00B` `or` 上 bit 0；`0x32B0C0` 非 0 才在 `0x33A033` `or` 上 bit 1（3D）。失败时对应位保持 0，后面播放请求被丢掉。`war3.exe` 里有 Miles 字符串 “Sound disabled, ignored play request…”，那是禁用之后的日志，不是这个黄框。

主菜单状态机 `0x2980F4` 起：

- `test al, 1` 为 0 → 键 `SOUND_BASESERVICES_FAILED`（字符串 RVA `0x979838`，`mov ecx` 在 `0x2980F8`）
- 否则 `test al, 2` 为 0 → `SOUND_3D_PROVIDER_FAILED`（`0x979854`，`mov ecx` 在 `0x298103`）
- 两位都在，再看 `0x339510`（另一全局的 bit 0）→ `SOUND_BASESERVICES_FELLBACK`（`0x979870`，`mov ecx` 在 `0x298155`）

三条都是：解析字符串，然后 `push 1; push 4; push 0; push 0; push 0; lea edx, buf; mov ecx, 1; call DialogShow`（`DialogShow` = `0x29E8F0`）。返回后不读 EAX，写 `[edi+0x168] = 3`，状态机继续。

另一处只跑一次：`0x2F1560`。先把 `[0x6FBE56C0]` 置 1，再测同样的 bit 0 / bit 1。这里 `DialogShow` 的 `ecx` 是 0，不是 1。基础失败返回后 `push 1; push 0x21; call 0x25A70`（发一个 UI 事件）。3D 失败没有这条事件。`FELLBACK` 不在这一处。

1.20.4.6074 对过同一形态：`0x20E16D` 和 `0x245871` 都是 `test al, 1`，失败则 `mov ecx, &SOUND_BASESERVICES_FAILED`，同样五个栈参数，`call DialogShow`（`0x203B50`）。早路径返回后 `push 1; push 0x20`。其余 9 个版本只核了字符串立即数（下表），没有逐条反汇编，结构按这两版推断。

截图背后已经是主菜单，所以更像状态机那一处（`ecx = 1`），不是启动早期那一处。两处都会出同一句文案。哪一处打出了这张图，没有动态确认。

### 点「确定」之后

`DialogShow` 收尾是 `ret 0x14`（5 个栈参数）。这两个调用点都不读返回值。钩子里直接 `ret 0x14` 会回到 `call` 的下一条，状态字该写的已经写过（失败位没置上，一次标志在 `call` 之前就置了）。这和点掉「确定」是同一条后续代码。不需要再调按钮回调。

Yes/No 框不能这么做。`WEB_WARNING`、`SKIP_TUTORIAL`、`BNET_TOURNAMENT_WARNING`、`NETMESSAGE_CONFIRMNOEMAILBIND` 的调用点会看返回值，裸 `ret 0x14` 不等于点了某一颗按钮。这几条不进「当作确定」名单，返回值语义本轮没从 `DialogShow` 收尾读出来。

### 能不能从源头不弹

静态看到的：

- 1.27 `Game.dll` 和 `War3.exe` 的命令行表里有 `d3d`、`opengl`、`swtnl`、`classic`、`datadir`、`loadfile`、`gametype`、`fullscreen`、`window`。没有 `nosound`。
- 偏好表（1.27 `.rdata`，步长 `0x10`）有 `nosoundwarn`，槽 RVA `0x951008`，名字 RVA `0x9514C8`，类型 1，默认字符串 `"1"`。相邻键：`nomidi` 默认 `"0"`，`softwaremidi` 默认 `"1"`，`donotusewaveout` 默认 `"0"`。`.text` 里没有把这个字符串地址当立即数用，只有表项指向它。
- 本机只读：`HKCU\Software\Blizzard Entertainment\Warcraft III\Sound` 下 `provider = 1`，`nomidi = 0`，`softwaremidi = 1`，`nosoundwarn = 1`。弹窗调用点不读这些值。`1` 是「不再警告」还是「仍要警告」，代码里没看到判断，不能从「默认是 1」推出来。

推测、未核实：没有声卡、设备被独占、远程桌面会话，都会让基础初始化返回非 0，从而清掉 bit 0。本轮没有改音频设备，也没有在这些环境下启动游戏。

## 清单

中文列除截图外留空。英文来自上面两个 fdf。「会不会在静默进房出现」没有实机，能从调用阶段判断的写阶段，其余标待验证。按钮个数：声音三条在截图和栈参数上是一颗确定；其余 Yes/No 只根据英文文案，没有逐个反汇编按钮常量。

### A. 启动 / 引擎

| 键 | 英文 | 窗口 | 调用 | 按钮 | 静默进房 |
| --- | --- | --- | --- | --- | --- |
| `SOUND_BASESERVICES_FAILED` | Unable to initialize base sound services, sound is disabled. | Glue `DialogShow` | 见上，bit 0 为 0 | 一颗确定。返回后继续，声音保持关 | 会。截图就是它（中文对应为推测） |
| `SOUND_3D_PROVIDER_FAILED` | Unable to initialize 3D sound provider, 3D sound is disabled. | 同上 | bit 0 在、bit 1 不在 | 同上 | 会，若只是 3D 失败 |
| `SOUND_BASESERVICES_FELLBACK` | The selected 3D provider could not be installed, reverted to next best provider. | 同上 | 仅主菜单那一处 | 同上。返回后还会再调 `0x339CD0`（仅 1.27 看到） | 会，若提供程序回退 |
| （无键） | war3.exe：Error, cannot open Miles digital sound driver! / Cannot open primary provider! | 未反汇编到 Glue 或 `MessageBox` | Miles | 未知 | 待验证。不像截图那句 |
| （无键） | 1.27 `MessageBoxA` 唯一 IAT 调用 `0x14DA32`，`uType = 3`（Yes/No/Cancel），标题回退串是 `CGlueButtonWar3.h` 路径 | 原生 `MessageBoxA`，返回值有分支 | 断言形态，不是声音框 | Yes/OK 与 No 走不同分支 | 静默进房正常路径不会走到。其余 10 版没逐条列 `MessageBox` |

显卡、分辨率、CD-Key 安装路径、MPQ 打开失败、权限，本轮没有在 `DialogShow` 前找到单独的启动期键。CD-Key 错误出现在登录回包，归到 C。

### B. 主菜单

| 键 | 英文 | 窗口 | 静默进房 |
| --- | --- | --- | --- |
| `SKIP_TUTORIAL` | The prologue campaign contains story elements. Are you sure you want to skip ahead to the Human Campaign? | Glue，Yes/No | 首次档案可能出现。不能裸吞 |
| `PROFILE_NEEDS_A_NAME` | Please give your profile a name. | Glue | 无档案时可能挡住进战网。待验证 |
| `PROFILE_NEEDDISKSPACE` | There is not enough space left on disk to save this profile. | Glue | 磁盘满时。待验证 |
| `BNET_CONNECT_INIT` | Initiating connection to Battle.net... | 进度文案，不是模态框 | 不挡 |
| `BNET_CONNECT_DOWNLOAD` | Downloading data files... | 同上 | 不挡 |

### C. 战网连接 / 登录

这些键的英文在 `NetworkStrings.fdf`。1.20 登录回包 switch 和现有 `GameBnetBadPassDialog__` 说明它们经字符串键进 `DialogShow`。1.27 上 `DialogShow` 约有 184 个 `call`，按调用点前的 `B9` 反扫会漏掉「先加载键、再 `mov ecx, 样式`」的点（声音键就被少计过），所以下表不写「只有 N 处」。

| 键 | 英文（截断） | 建议动作 | 理由 |
| --- | --- | --- | --- |
| `ERROR_ID_BADPASSWORD` | The password you have provided is incorrect. | 已实现：吞掉并上报 `LSC_ERR_BATTLENET_BAD_PASSWORD` | 现有钩子。继续吞 |
| `NETERROR_CANTCONNECTBNET` | Unable to connect to Battle.net. | 吞掉并上报，让 Launcher 重试 | 可重试。现有代码在连接阶段（进度 120–129）遇到非密码框会还原连接弹窗虚表并上报，但 `return 0`，框仍然显示 |
| `NETERROR_COULDNOTCONNECT` | Could not connect to the network. | 同上 | 可重试 |
| `NETERROR_DEFAULTERROR` | There was an error in handling the request. | 吞掉并上报 | 连接阶段当可重试；进房阶段要单独看，不能一律当连接失败 |
| `ERROR_ID_BADSERVER` | the specified server is invalid. | 吞掉并上报 | 网关配错，重试同一地址没用，上报即可 |
| `ERROR_ID_NOTINITIALIZED` | network provider has not been initialized. | 吞掉并上报 | 连接阶段可重试 |
| `ERROR_ID_VERSION_BAD` | Unable to validate game version. | 不吞，上报 | 打补丁前重试无意义 |
| `ERROR_ID_CDKEY_INVALID` / `INUSE` / `DISABLED` / `LANGUAGE` / `MISMATCH` | CD key invalid / in use / disabled / language / mismatch | 不吞，上报 | 账号或序列号问题 |
| `ERROR_ID_DOWNLOADFAILED_WRITE` | error writing to your hard drive | 不吞，上报 | 磁盘，重试会再写失败 |
| `ERROR_ID_DISCONNECT` | Your connection to Battle.net has been lost. | 吞掉并上报重试 | 登录后掉线。是否在静默进房窗口内出现：待验证 |
| `ERROR_ID_NOTCONNECTED` | you are not connected. | 吞掉并上报 | 操作时已断线 |
| `NETERROR_NOUSERNAME` / `NETERROR_LOGINNOUSERNAME` | Please enter an account name. | 不吞，上报 | 自动填号失败，吞掉会停在空登录框 |
| `NETMESSAGE_CONFIRMNOEMAILBIND` | Without a registered email address... | 不放进本白名单 | 任务写明邮箱绑定已有别的拦截。Yes/No，裸 `ret 0x14` 不安全 |
| `NETMESSAGE_PASSWORDCHANGE` | Your password has been changed. | 不吞，上报 | 信息框，自动点掉会让玩家不知道密码已变 |
| `BNET_TOURNAMENT_WARNING` | tournament finals... Do you wish to continue? | 不吞 | Yes/No，返回值未读 |
| `WEB_WARNING` 及 `_MAC` / `_LADDER` / `_TOURN` / `_CLAN` | 打开网页确认 | 不吞 | 静默进房不该点到外链。若出现，上报而不是替玩家点是 |
| `ERROR_ID_FLOODDETECTED` | A network flood was detected. You have been disconnected | 不吞，上报 | 再立刻重连会加重 |

### D. 进房

| 键 | 英文（截断） | 建议动作 |
| --- | --- | --- |
| `ERROR_ID_GAMEFULL` | game is full or slots closed | 吞掉并上报，换房或重试。点确定的效果是留下，不是重试本身 |
| `ERROR_ID_GAMENOTFOUND` | The game was not found. | 同上 |
| `NETERROR_JOINGAMEFAILED` | Unable to join the specified game. | 吞掉并上报重试 |
| `NETERROR_MAPLOADERROR` | map is unavailable or corrupted. | 不吞，上报 |
| `NETERROR_BADMAP` | official Blizzard maps are missing or corrupt | 不吞，上报 |
| `NETERROR_MAPAUTHFAILED` | Failed to authorize map. | 不吞，上报 |
| `NETERROR_CORRUPTSAVE` | save file is unavailable or corrupted. | 不吞。静默进房通常不读档 |
| `NETERROR_CANTLOADREPLAYFILE` | replay file could not be loaded. | 不吞。录像模式本来就不是静默 |
| `NETERROR_CUSTOMGAMEDISABLED` | Custom games are currently disabled. | 不吞，上报 |
| `NETERROR_MISSINGMMDATA` | problem receiving required matchmaking data | 吞掉并上报，可稍后重试 |
| 房间密码错误 | 与 `ERROR_ID_BADPASSWORD` 同一句 | 已被现有钩子吞掉。进房阶段也会上报成密码错误，Launcher 要按当时进度区分登录和进房 |

封禁类键本轮没有在 fdf 里单列出一条稳定的 `ERROR_ID_BAN*`。看到未知键时不要吞，上报原文键名。

## 统一拦截

挂在已经装好的 `GameBnetBadPassDialog__` 上，不要再对 `DialogShow` 写第二个 inline hook。

现有判定（`war3hook_lobby.cpp`）：`call` 前 `0xA0` 字节内有 `B9` + `ERROR_ID_BADPASSWORD` 的地址则 `return 1`，汇编里 `ret 0x14`；否则 `return 0`，走原函数。连接阶段的其他框现在是显示出来并 `sendLaunchProgress(..., LSC_ERR_BATTLENET_CONNECT_FAILED)`。

改判定，不改入口：

1. `isSilentMode()` 为假（含 `replayMode`，即 `-loadfile`）→ 一律 `return 0`。录像和非静默都照常弹。`isSilentMode` 在 `war3hook_ipc.cpp`。
2. 静默时用同一段 `B9` 扫描，对上白名单键再分支。键地址按现有 `findGameBnetBadPassDialog__Key` 的方式在 `game.dll` 里找以 0 结尾的键名，每个键缓存一次。声音键的 `mov ecx, &键` 在 `call` 前大约 `0x30`–`0x40` 字节，`0xA0` 窗口够用；密码键注释写最大约 151 字节，窗口保持 `0xA0` 时要再量一遍最远的 `B9`，不够再加大，不要为每个键写新钩子。
3. 动作：
   - 当作确定：`SOUND_BASESERVICES_FAILED`、`SOUND_3D_PROVIDER_FAILED`、`SOUND_BASESERVICES_FELLBACK`。`return 1` → `ret 0x14`。调用点不读 EAX。声音位保持失败值，后面就是无声继续。
   - 吞掉并跳转：`NETERROR_CANTCONNECTBNET`、`NETERROR_COULDNOTCONNECT`、`NETERROR_DEFAULTERROR`（仅连接阶段）、`ERROR_ID_BADSERVER`、`ERROR_ID_NOTINITIALIZED`、`ERROR_ID_DISCONNECT`、`ERROR_ID_NOTCONNECTED`、`ERROR_ID_GAMEFULL`、`ERROR_ID_GAMENOTFOUND`、`NETERROR_JOINGAMEFAILED`、`NETERROR_MISSINGMMDATA`。同样 `ret 0x14`，并 `sendLaunchProgress` 带对应错误码。连接阶段现在的「还原虚表 + 上报」保留。`ret 0x14` 只保证 Glue 认为对话框函数返回了；若某个调用点把 EAX 当成按钮 id，这一类在实机前要先看那一处 `call` 后面有没有 `test eax`。本轮只对三条声音键确认了「不读 EAX」。
   - 不吞，必须上报：`ERROR_ID_VERSION_BAD`、五条 `ERROR_ID_CDKEY_*`、`ERROR_ID_DOWNLOADFAILED_WRITE`、`ERROR_ID_FLOODDETECTED`、`NETERROR_MAPLOADERROR`、`NETERROR_BADMAP`、`NETERROR_MAPAUTHFAILED`、`NETERROR_CORRUPTSAVE`、`NETERROR_CUSTOMGAMEDISABLED`、`NETERROR_NOUSERNAME`、`NETERROR_LOGINNOUSERNAME`、`NETMESSAGE_PASSWORDCHANGE`。`return 0` 让框显示，同时上报。未知键同样不吞、上报键名。
4. `ERROR_ID_BADPASSWORD` 保持现在的吞掉加密码错误上报。

`DialogShow` 空文本早退（1.27 `0x29EAA2`）也是 `pop edi/esi/ebp; ret 0x14`，不写 EAX。这不能当成 Yes/No 的「确定」返回值。

## 全版本 RVA

`DialogShow` 与 `war3hook_offsets.cpp` 里 `g_offsetsForGameBnetBadPassDialog__` 一致。本轮用入口字节复核过，没有拿邻版填空。

| 版本 | DialogShow | 入口 | 钩子长度 | `SOUND_BASESERVICES_FAILED` | 两处 `mov ecx` | `SOUND_3D_PROVIDER_FAILED` | 两处 `mov ecx` | `SOUND_BASESERVICES_FELLBACK` | `mov ecx` | `nosoundwarn` 字符串 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1.0.17.5988 | `0x203A40` | `55 8B EC 56 57` | 5 | `0x808BE4` | `0x20E061`, `0x245770` | `0x808BC8` | `0x20E0AC`, `0x2457B0` | `0x808BAC` | `0x20E0C7` | `0x7E5EE8` |
| 1.0.20.6048 | `0x203A40` | 同上 | 5 | `0x809C24` | `0x20E061`, `0x245770` | `0x809C08` | `0x20E0AC`, `0x2457B0` | `0x809BEC` | `0x20E0C7` | `0x7E6F28` |
| 1.20.4.6074 | `0x203B50` | 同上 | 5 | `0x809C24` | `0x20E171`, `0x245880` | `0x809C08` | `0x20E1BC`, `0x2458C0` | `0x809BEC` | `0x20E1D7` | `0x7E6F28` |
| 1.21.0.6263 | `0x206D10` | 同上 | 5 | `0x80AD3C` | `0x211331`, `0x248A00` | `0x80AD20` | `0x21137C`, `0x248A40` | `0x80AD04` | `0x211397` | `0x7E7F28` |
| 1.22.0.6328 | `0x54D1F0` | `56 57 8B FA 85 FF` | 6 | `0x9493C8` | `0x5561C4`, `0x56DBFE` | `0x9493AC` | `0x5561CF`, `0x56DC4B` | `0x949390` | `0x55621B` | `0x864354` |
| 1.23.0.6352 | `0x54EFA0` | 同上 | 6 | `0x95D528` | `0x557F74`, `0x56FAEE` | `0x95D50C` | `0x557F7F`, `0x56FB3B` | `0x95D4F0` | `0x557FCB` | `0x878444` |
| 1.24.1.6374 | `0x55D930` | 同上 | 6 | `0x96DA90` | `0x566904`, `0x57E4DE` | `0x96DA74` | `0x56690F`, `0x57E52B` | `0x96DA58` | `0x56695B` | `0x887474` |
| 1.24.4.6387 | `0x55D9B0` | 同上 | 6 | `0x96DAA8` | `0x566984`, `0x57E55E` | `0x96DA8C` | `0x56698F`, `0x57E5AB` | `0x96DA70` | `0x5669DB` | `0x887474` |
| 1.25.1.6397 | `0x55CC80` | 同上 | 6 | `0x95B950` | `0x565C54`, `0x57D68E` | `0x95B934` | `0x565C5F`, `0x57D6DB` | `0x95B918` | `0x565CAB` | `0x875364` |
| 1.26.0.6401 | `0x55CEB0` | 同上 | 6 | `0x95B950` | `0x565E84`, `0x57D8BE` | `0x95B934` | `0x565E8F`, `0x57D90B` | `0x95B918` | `0x565EDB` | `0x875364` |
| 1.27.0.52240 | `0x29E8F0` | `55 8B EC 56 57` | 5 | `0x979838` | `0x2980F8`, `0x2F15C3` | `0x979854` | `0x298103`, `0x2F160D` | `0x979870` | `0x298155` | `0x9514C8` |

`mov ecx` 是 `B9 imm32` 的指令地址（立即数扫描地址减 1）。每个版本 `BASE` 和 `3D` 都是两处，`FELLBACK` 都是一处。`nosoundwarn` 在 11 个版本里都有字符串，`.text` 立即数为 0。

声音状态函数只反汇编了 1.27（读 `0x339D80`，初始化 `0x339DF0`，置 bit 0 在 `0x33A00B`，置 bit 1 在 `0x33A033`）和 1.20 的两处 `test al, 1`。其余版本不要抄这两个 RVA。

特征码沿用现有表，安装时看第一个字节：

- 1.0.17–1.21 和 1.27：`55 8B EC 56 57`，钩 5 字节。1.27 的 `initializeSigns` 使用 `55 8B EC 56 57 8B FA 85 FF 8B F1 0F 84 C2 01 00 00`。
- 1.22–1.26：`56 57 8B FA 85 FF`，钩 6 字节。默认特征 `56 57 8B FA 85 FF 8B F1 0F 84 DB 01 00 00`。5 字节会把 `85 FF` 截断，跳板崩溃（见 `connect-dialog-ret4-crash.md`）。现有安装代码已经按入口 `== 0x56` 选 6 字节。

不需要为声音框单独再找一个调用点钩子。`MessageBoxA` 不是这条链。1.27 的 IAT 在 `0x94E75C`，唯一 `call` 在 `0x14DA32`。

## 复现（只写方法，本轮没有做）

- 声音框：在 Windows「声音」里禁用默认播放设备，或拔掉该设备，再开 1.27，停在主菜单。预期黄框，句中不出现「3D」则是 `SOUND_BASESERVICES_FAILED`。只禁用 3D 提供程序、保留基础设备时，预期是 `SOUND_3D_PROVIDER_FAILED`。远程桌面会话可以作为第二种触发，未验证。
- `nosoundwarn`：本机当前已是 `1`。若要验证它管不管这个框，在测试档里分别写成 `0` 和 `1` 再启动。不要在正在跑的对局机器上改。代码路径不读它，预期两种值都会弹。
- 连接失败：把网关指到本机未监听的端口，或停掉 bnetd 再走静默登录。预期 `NETERROR_CANTCONNECTBNET` 或 `NETERROR_COULDNOTCONNECT`。
- 版本不符：用与 bnetd 不一致的 `game.dll` 登录。预期 `ERROR_ID_VERSION_BAD`，这个框不要吞。
- 进房：加入一个已满的房间，或把地图文件改名让校验失败。预期 `ERROR_ID_GAMEFULL` 或 `NETERROR_MAPLOADERROR` / `NETERROR_MAPAUTHFAILED`。
- 录像：`war3.exe -loadfile <replay>`。`isSilentMode()` 应为假，上面任何一个框都要显示。

## 没有核实的

- 截图中文与 `SOUND_BASESERVICES_FAILED` 的字节对应。中文 fdf 没从 MPQ 解出。
- 截图来自两处调用点的哪一处。主菜单已经画出来，倾向状态机那一处。
- `nosoundwarn = 1` 的含义。调用点不读它。
- 除 1.20 和 1.27 以外，声音框的 `test al` 和 `call` 后是否读 EAX。字符串引用位置是实的。
- Yes/No 框的按钮返回值。
- 除声音三条和密码框以外，哪些键在静默进房时间窗里真的会弹出。
- `war3.exe` / `Storm.dll` 里是否还有别的 `MessageBox`。1.27 `game.dll` 只看到一处，且不是截图。
- 封禁专用字符串键。

## 补核与实现（Claude Opus 5.5，2026-12-13）

- 目的：把「声音三条当作确定」从 1.20 / 1.27 两版推广到全部 11 版前先逐版核对，并落地到现有钩子。
- 方法：capstone 从每版 `game.dll` 的 `mov ecx, &键` 往后找到 `call DialogShow`，看后面 4 条指令；再找含启动路径 3D 分支那个函数的调用者，看调用返回后的第一条。

### 11 版 `call DialogShow` 之后

| 版本 | BASE 主菜单 call | BASE 启动 call | 3D 主菜单 call | 3D 启动 call | FELLBACK call |
| --- | --- | --- | --- | --- | --- |
| 1.0.17.5988 | `0x20E08B` | `0x24578C` | `0x20E0E6` | `0x2457CC` | `0x20E0E6` |
| 1.0.20.6048 | `0x20E08B` | `0x24578C` | `0x20E0E6` | `0x2457CC` | `0x20E0E6` |
| 1.20.4.6074 | `0x20E19B` | `0x24589C` | `0x20E1F6` | `0x2458DC` | `0x20E1F6` |
| 1.21.0.6263 | `0x21135B` | `0x248A1C` | `0x2113B6` | `0x248A5C` | `0x2113B6` |
| 1.22.0.6328 | `0x5561F5` | `0x56DC18` | `0x5561F5` | `0x56DC65` | `0x556238` |
| 1.23.0.6352 | `0x557FA5` | `0x56FB08` | `0x557FA5` | `0x56FB55` | `0x557FE8` |
| 1.24.1.6374 | `0x566935` | `0x57E4F8` | `0x566935` | `0x57E545` | `0x566978` |
| 1.24.4.6387 | `0x5669B5` | `0x57E578` | `0x5669B5` | `0x57E5C5` | `0x5669F8` |
| 1.25.1.6397 | `0x565C85` | `0x57D6A8` | `0x565C85` | `0x57D6F5` | `0x565CC8` |
| 1.26.0.6401 | `0x565EB5` | `0x57D8D8` | `0x565EB5` | `0x57D925` | `0x565EF8` |
| 1.27.0.52240 | `0x29812D` | `0x2F15DF` | `0x29812D` | `0x2F1629` | `0x298174` |

- 1.0.17–1.21：3D 和 FELLBACK 共用一个 call（两条 `mov ecx` 汇到同一处）；1.22 起 BASE 和 3D 在主菜单共用一个 call。
- call 之后：主菜单路径是 `mov [esi/edi+0x168], 3` 再跳走，或 `pop` 后 `mov eax, 1`；启动路径 BASE 是 `push 1; push 0x20/0x21; call 发事件`；FELLBACK 是 `call` 另一个函数后 `mov edi/esi, eax`。都不读 DialogShow 的 EAX。
- 启动路径 3D 分支在 call 后直接返回（1.0.x–1.21 `pop esi; mov esp, ebp; pop ebp; ret`，1.22 起是栈 cookie 检查后返回），EAX 会成为该函数返回值。调用者：1.0.17 / 1.0.20 `0x245806`、1.20 `0x245916`、1.21 `0x248A96`、1.27 `0x2D242A`，返回后第一条都是 `mov ecx, [reg+0x21C]`，覆盖不读 EAX。1.22–1.26 按「前面是 CC/90 填充」找函数头不准，找到的 5 个调用者返回后第一条是 `push` / `test ebx|edi` / `or [..]`，也没有读 EAX，但函数边界没有确认。
- 结论：11 版里三条声音键 `ret 0x14` 跳过是安全的；1.22–1.26 启动路径 3D 分支的外层调用者算「大概率」。

### 当天的卡住现象

`C:\War3Run\War3Launcher\logs\War3Hook.log`，06:59:19 开的那一局（1.27）：钩子全部装好、`START_WAR3_RECIVED` 收到后，到 07:48:46 卸载为止只有「正在发送 Alt+B…（等待 UI 初始化信号）」在重复，一次 `[MainMenu] 构造` 都没有。正常局（08:07:08）同一位置 1.3 秒后就是 `[MainMenu] 构造`。说明卡在主菜单构造之前，像是模态框挡住；但旧钩子对非密码框不写日志，当时到底是哪个框不知道。本机声卡是云电脑的 `ICE-Audio-Driver`，声音初始化失败可信，但没有证实。

### 落地（`War3Launcher/hooker/war3hook_lobby.cpp`）

不加新钩子，改 `doSomeThingsBeforeCallGameBnetBadPassDialog__`：

1. 每次 `DialogShow` 都从调用点前 `0xA0` 字节里取离 call 最近的 `B9 imm32`，立即数指向 `game.dll` 内的全大写键名就当作键，写一行 `🪟 [Dialog] DialogShow 键=… ret=… 静默=…`。
2. 静默（`silentMode` 且不是 `replayMode`）且键是三条声音键之一 → `return 1`（`ret 0x14`），写 `🔇 [Dialog] 静默启动：跳过声音初始化失败弹窗 …`。
3. 其余键完全保持原逻辑（密码框吞掉上报、连接阶段非密码框还原虚表上报）。网络 / 进房类「吞掉并跳转」没有做：那些调用点读不读 EAX 还没逐版核。

静默判断没有调 `isSilentMode()`：它每次调用都会写一行日志。
