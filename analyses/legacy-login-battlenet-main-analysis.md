# 1.17–1.21 登录成功后不构造 BattleNetMain

- 分析模型：Grok 4.7
- 分析目的：解释 1.0.17 / 1.0.20 / 1.20.4 / 1.21.0 在 bnetd 登录成功后为什么不进入战网主菜单，并给出由别人实施的修复方案
- 命名方式：RVA 基于各版 `game.dll` 默认基址 `0x6F000000`；「屏幕 id」是 Glue 屏幕表里的序号，`0x0F` = `BattleNetMainFrame`
- 分析时间：2026-12-12
- 前情：`legacy-bnet-connect-analysis.md` 已让这四版连上 bnetd 并完成登录。本篇只解决「登录成功后不构造 BattleNetMain」。

## 一句话结论

BattleNetMain 只由 Glue 切屏产生：主菜单对象上的连接标志 `[this+0x5DC]` 变成 0 之后，代码 `push 0x0F` 调用「请求切屏」函数，随后 `ChangeScreen(0x0F)` 才执行 `BattleNetMainFrame` 的工厂和构造函数。ConnectDialog 虚表 `+0x24` 是基类绘制函数，里面没有这条切屏链。1.22–1.27 用同一条 `+0x5DC == 0` 再 `push 0x0F` 的门闩，而且同样把 `+0x24` 换成 `ret4` 仍能进主菜单。所以「旧版把 ConnectDialog 渲染整个 ret4，状态机就断了」不成立。旧版是这条门闩没有被走到。

## 调用链（1.20.4.6074）

屏幕表在 `.data` `0x80A938`，每项 12 字节：名字、工厂、屏幕 id。`0x0F` 的名字是 `BattleNetMainFrame`，工厂 `0x22DC40`，分配 `0x2A8` 字节后调用构造函数 `0x22DCA0`。构造函数在 `0x22DD0D` 写虚表 `0x6F71C5E8`。hook 的 `g_offsetsForGameBattleNetMainVtable_` 打在这一条 `mov [esi], vtable` 上，所以 Progress 135 等于「BattleNetMain 构造函数已执行」。它为 0，就是这条工厂没被调用。

`ChangeScreen` 是 `0x23EDC0`（`ecx` = 屏幕 id，`edx` = 标志）。它按 id 查上面的表并调用工厂。全 `.text` 里请求 id `0x0F` 的直接调用只有一处：

```
0x248BCA  mov eax, [ecx+0x5DC]
0x248BD0  test eax, eax
0x248BD2  jne 0x248BDB          ; 标志还在，不切屏
0x248BD4  push 0x0F
0x248BD6  call 0x247760         ; 请求切到 BattleNetMainFrame
```

`0x247760` 是主菜单的「请求切屏」：

- `[this+0x5D0] != 0` 则直接 `ret 4`，什么都不做
- 否则把参数写入 `[this+0x250]`，置 `[this+0x4AC] = 1`
- 若 `[this+0x5FC]`（ConnectDialog 子对象）非空，拆掉它
- 主菜单事件里再读 `[this+0x250]`，调用 `0x23EDC0`

`0x248AB0`（上面这段门闩所在的函数）由主菜单事件 `0x1F` 进入。主菜单事件分发是虚表槽 `+0x0C` = `0x2458F0`（虚表 `0x71DB10`，构造函数 `0x245560`，即 `g_offsetsForGameMainMenuFrameVtable_`）。`[msg+8] == 0x1F` 时 `0x246003 call 0x248AB0`。

标志字本身在 `BNET_CONNECT_DOWNLOAD`（主菜单事件 `0x1B` → `0x248400`，内层消息码 1）里赋值：

- `0x2484F5 mov [esi+0x5DC], 0xB`（bit 1、2、8）
- 三个文件检查（参数 1、2、8，函数 `0x248DB0`）都成功，再 `or [esi+0x5DC], 4`
- `0x248AB0` 每收到一个完成 id（1 / 2 / 4 / 8）就清对应 bit
- 清到 0，且当前 id 是 8，才 `push 0x0F`

事件 `0x1F` 由 `0x248DB0` 在检查返回 1 时经 `0x290E60` 投递（`edx = 0x1F`），目标就是这个主菜单对象，不是 ConnectDialog。

## ConnectDialog 渲染不在这条链上

`g_offsetsForGameConnectDialogVtable_` 打在构造函数写虚表的指令上，不是打在渲染函数上。1.20 该指令是 `0x247FC3 mov [esi], 0x6F71DD28`。虚表 `+0x24` = `0xBFC0`。

`0xBFC0` 是 ConnectDialog 与其父类共用的绘制函数（1.0.17、1.0.20、1.20.4、1.21.0 的 `+0x24` 都是这个 RVA）。它按 `[this+0xB0]` 的 bit 4/8 决定是否绘制，调用虚表 `+0xB8/+0xBC/+0xC0` 取矩形，再调绘制 helper（`0xC8DC0`、`0x6375E8` 等）。函数内没有 `call 0x247760`，没有 `call 0x23EDC0`，也没有读写 `+0x5DC`。

ConnectDialog 相对父类真正改写的槽只有：

| 槽 | 1.20 RVA | 作用 |
|---|---|---|
| `+0x04` | `0x247FE0` | 析构 |
| `+0xDC` | `0x248030` | 取三份字符串后调用 `0x654800` |
| `+0xEC` | `0x1EA60` | 把一块矩形交给父对象 |
| `+0xF0` | `0x13DE0` | 短的矩形 helper |

`+0x0C` 仍是父类 `0x654820`，只处理两个固定消息 id，不处理战网登录结果。

hook 的 `ret4` 只替换 ConnectDialog 自己的 `+0x24`。主菜单的 `+0x0C` 事件分发、`0x248AB0` 的门闩、`0x247760` 都不经过这个槽。

1.22 的 ConnectDialog `+0x24` 换成了重写后的绘制函数 `0x5ED6D0`（`fldz` 代替逐个写 0，bit 测试和 `+0xB8/+0xBC` 调用还在），同样不是切屏函数。1.22 的门闩仍在：

```
0x5A05E3  cmp dword ptr [ebx+0x5DC], 0
0x5A05EA  jne 0x5A05F5
0x5A05EC  push 0x0F
0x5A05EE  mov ecx, ebx
0x5A05F0  call 0x590C20
```

`0x590C20` 与 `0x247760` 同构：检查 `+0x5D0`，把参数写入 `+0x250`，拆掉 `+0x5FC`。1.23 到 1.27 都有同一形态的 `push 0x0F`。1.22 能进主菜单，不是因为它改由别处创建 BattleNetMain，而是它的门闩会被走到。旧版在同样的 `ret4` 之下门闩没有被走到。

## 全版本 RVA

`渲染` 是 ConnectDialog 虚表 `+0x24`。`门闩` 是 `push 0x0F` 那条指令。`请求切屏` 是门闩调用的函数（写 `[this+0x250]`）。`构造` 是 `BattleNetMainFrame` 的 `mov [esi], vtable`。1.22 及以后 hook 表里的偏移比这条 `mov` 晚 `0x15`（落在 `lea ecx, [esi+0x188]`），下表给的是 `mov` 本身。

| 版本 | ConnectDialog 写虚表 | 渲染 `+0x24` | 登录成功门闩 | 请求切屏 | BattleNetMain 写虚表 |
|---|---|---|---|---|---|
| 1.0.17.5988 | `0x247EA3` | `0xBFC0` | `0x248AB4` | `0x247640` | `0x22DBFD` |
| 1.0.20.6048 | `0x247EA3` | `0xBFC0` | `0x248AB4` | `0x247640` | `0x22DBFD` |
| 1.20.4.6074 | `0x247FC3` | `0xBFC0` | `0x248BD4` | `0x247760` | `0x22DD0D` |
| 1.21.0.6263 | `0x24B123` | `0xBFC0` | `0x24BD34` | `0x24A8C0` | `0x230EAD` |
| 1.22.0.6328 | `0x56E061` | `0x5ED6D0` | `0x5A05EC` | `0x590C20` | `0x5677D1` |
| 1.23.0.6352 | `0x56FF51` | `0x5EF350` | `0x5A210C` | `0x592720` | `0x5696C1` |
| 1.24.1.6374 | `0x57E941` | `0x5FDD40` | `0x5B0AFC` | `0x5A1110` | `0x5780B1` |
| 1.24.4.6387 | `0x57E9C1` | `0x5FDDF0` | `0x5B0BAC` | `0x5A1190` | `0x578131` |
| 1.25.1.6397 | `0x57DAF1` | `0x5FD420` | `0x5B01DC` | `0x5A07C0` | `0x577261` |
| 1.26.0.6401 | `0x57DD21` | `0x5FD650` | `0x5B040C` | `0x5A09F0` | `0x577491` |
| 1.27.0.52240 | `0x2A6482` | `0x99210` | `0x2CEF49` | `0x2E4470` | `0x2A6D02` |

1.0.17 与 1.0.20 的渲染、门闩、请求切屏 RVA 与彼此相同，和 1.20/1.21 是同一段逻辑（渲染甚至是同一个 `0xBFC0`）。四版同因。

`ChangeScreen` 只在 1.20 上定位为 `0x23EDC0`。其它版本要切屏应走上表的「请求切屏」，不要另找 `ChangeScreen`。

## 修复方案

推荐：只在四版旧客户端上，登录证明已经成功、且 BattleNetMain 还没构造时，对主菜单对象调用一次「请求切屏」，参数为 `0x0F`。

| 版本 | 调用 |
|---|---|
| 1.0.17 / 1.0.20 | `ecx = MainMenu, push 0x0F, call 0x247640` |
| 1.20.4 | `ecx = MainMenu, push 0x0F, call 0x247760` |
| 1.21.0 | `ecx = MainMenu, push 0x0F, call 0x24A8C0` |

主菜单实例就是 `g_offsetsForGameMainMenuFrameVtable_` 那次构造的对象，也是拥有 `[this+0x5FC]`（ConnectDialog）和 `[this+0x250]` 的对象。这个函数会拆掉连接对话框并安排 `ChangeScreen(0x0F)`，从而走到现有的 BattleNetMain 构造函数，Progress 135 会自然出现。不要在 hook 里自己 `new` 一个 BattleNetMain。

调用时机用现有的「登录证明成功」信号（bnetd 已记 `right client password proof`，或客户端进度停在 130）。每个登录过程只调用一次。

`[this+0x5D0] != 0` 时该函数直接返回。实施时先看这个字段；若登录成功后它仍非 0，这次调用不会切屏，需要先确认是谁把它设成非 0，而不是改去 `ret4`。

不推荐把 ConnectDialog 的 `+0x24` 从 `ret4` 改回原绘制。1.22–1.27 也是 `ret4`，门闩照样能走到，绘制函数里又没有切屏。改回去只会让连接框闪一下，四版旧客户端的门闩仍可能不触发。

对 1.22–1.27：不要调用上表后七行的函数，也不要改它们的 `+0x24`。它们的门闩地址不同，而且现有路径已经会 `push 0x0F`。

## 尚未确认

- 没有在活进程上读 `[MainMenu+0x5DC]` / `+0x5D0`。静态结论是门闩没被满足，还没看到是「事件 `0x1F` 没投递」「某个 bit 清不掉」还是「`+0x5D0` 把请求切屏挡掉」。
- 三个文件检查（1.20 的 `0x248DB0`，参数 1、2、8）分别对应哪个 BNFTP 文件，没有逐个对上。检查失败会走到错误框 `0x203B50`；实测没有 BadPassword / TOS 屏，所以更像是完成事件没跑到，而不是检查失败后弹了错。
- 1.0.17 与 1.0.20 只做了静态对齐（渲染、门闩、请求切屏与 1.20 同形），没有跑登录。

## Claude 复核（Opus 5.5，2026-12-12）

**反汇编结论成立**：抽查 1.0.17 / 1.0.20 / 1.20.4 / 1.21.0 / 1.22.0 的门闩（`[+0x5DC]` 为 0 才 `push 0x0F`）与 1.20「请求切屏」`0x247760`（查 `+0x5D0`、写 `+0x250`、置 `+0x4AC`、拆 `+0x5FC`），与文中一致。1.0.17 与 1.0.20 的 `game.dll` MD5 不同，但相关 RVA 确实相同。推翻「ret4 断了状态机」的假设也成立。

**但修复方案的触发时机不成立。前提错了，错在 Claude 派任务时写的背景**：

- 任务里说的「bnetd 侧登录成功」是误读。今日 bnetd 日志里两条 `TestUser01 logged in`（09:55:22、10:22:38）都是 `language=enUS localip=0`、AUTH_INFO 到登录同一秒完成的脚本化连接。
- 真实旧版客户端会话（`versionid=0x14/0x15`、`zhCN`、带 localip：09:39:13、09:39:50、09:52:45、09:55:35）里**一次 `loginreqw3` 都没有**。
- 所以门闩卡在**登录之前**：BattleNetMain（登录面板所在屏）还没出现，账号密码根本没机会提交。「登录证明成功后调用一次请求切屏」这个时机永远不会到。

**门闩为什么不清零，bnetd 日志给了直接线索**（正好对应文中「三个文件检查」）：

| 会话 | fileinforeq（TOS / newaccount / chathelp） | 文件连接 file_send |
|---|---|---|
| 09:39:13 | 有 | 只发了 `icons-WAR3.bni`，三个文本都没发 |
| 09:39:50 | 有 | **无** |
| 09:52:45 | 有 | **无** |
| 09:55:35 | 有 | 三个都发了，随后连接关闭；仍无登录 |

即：要么客户端没为这三个文件开 BNFTP 连接，要么开了、收完，检查（1.20 `0x248DB0`）仍没返回 1。

**建议**：

1. 先补文中「尚未确认」第 1 条：卡住时在活进程读 `[MainMenu+0x5DC]`，看剩下哪几个 bit。由此确定是哪个文件没完成。
2. 根因优先在 bnetd / BNFTP 一侧找：旧版对 `SID_GETFILETIME` 回复、或 BNFTP 请求格式的期望可能不同。修好后门闩自然走通，不用强制切屏。
3. 若要先做绕过：触发时机改为「130（版本校验通过）后，门闩仍非 0 持续 N 秒」，而不是「登录成功后」。另外要确认后到的 `0x1F` 完成事件再次调用请求切屏时不会出问题（`+0x5D0` 已非 0，应直接返回）。

## 实机定位与修复（Claude Opus 5.5，2026-12-12）

### 活进程读数（1.20，主菜单对象 vtable `0x6F71DB10`）

卡住时：`[+0x5DC]=0`（门闩**已清零**，四项检查都完成）、`[+0x250]=0x0F`（**已请求**切到 BattleNetMain）、`[+0x4AC]=1`（请求挂起、**一直没被消费**）、`[+0x5D0]=0`、`[+0x5FC]` 仍是 ConnectDialog。上一节「门闩没走到」由此推翻：门闩走到了，卡在后面。

### 切屏链（1.20）

1. 请求切屏 `0x247760`：写 `+0x250`、置 `+0x4AC`，以 `ControlFadeDuration` 启动 `[+0x21C]`（ControlLayer）的淡出动画，完成事件 **0x17**。
2. 事件 0x17（`0x245961`）→ `0x247A20` → 计时器，完成事件 **0x19**。
3. 事件 0x19（`0x245ACF`）：`[+0x250]==0x0F` → ChangeScreen → 构造 BattleNetMain。

### 根因：hook 跳回分发时下标寄存器写错

静默模式下 `MainMenuUIHideFrames` 正好挂在事件 0x17 处理入口，跳过淡出，执行 `jumpGameMainMenuUIHideFrames`：`mov ecx, 0x19; jmp [g_mainMenuUIJmpAddress]`，跳回主菜单事件分发的 `jmp [reg*4 + 表]`。**旧版分发用 eax 作下标，1.22+ 用 ecx**。旧版此时 eax 是 hook 返回值 1，于是分发了事件 1，事件 0x19 永远不来。

| 版本 | 0x17 处理入口（hook 点） | 分发指令（JmpAddress） | 下标 | 表[0x19] |
|---|---|---|---|---|
| 1.0.17.5988 | `0x245851` | `0x2457FD jmp [eax*4+0x6F245F5C]` | **eax** | `0x2459BF` |
| 1.0.20.6048 | `0x245851` | `0x2457FD jmp [eax*4+0x6F245F5C]` | **eax** | `0x2459BF` |
| 1.20.4.6074 | `0x245961` | `0x24590D jmp [eax*4+0x6F24606C]` | **eax** | `0x245ACF` |
| 1.21.0.6263 | `0x248AE1` | `0x248A8D jmp [eax*4+0x6F2491E0]` | **eax** | `0x248C4F` |
| 1.22.0.6328 | — | `0x5A701F jmp [ecx*4+0x6F5A7384]` | ecx | — |
| 1.23.0.6352 | — | `0x5A8B3F jmp [ecx*4+0x6F5A8EA4]` | ecx | — |
| 1.24.1.6374 | — | `0x5B752F jmp [ecx*4+0x6F5B7894]` | ecx | — |
| 1.24.4.6387 | — | `0x5B75DF jmp [ecx*4+0x6F5B7944]` | ecx | — |
| 1.25.1.6397 | — | `0x5B6C0F jmp [ecx*4+0x6F5B6F74]` | ecx | — |
| 1.26.0.6401 | — | `0x5B6E3F jmp [ecx*4+0x6F5B71A4]` | ecx | — |
| 1.27.0.52240 | — | `0x2D2421 jmp [ecx*4+0x6F2D27A4]` | ecx | — |

旧版四版的 hook 点都等于各自 0x17 处理入口、首指令 `mov ecx, [esi+0x21C]`（6 字节），表[0x19] 都是 `cmp [esi+0x250], 0x0F` 那段；偏移本身都对。

排除项：`ControlFadeDuration` 拦截实际返回 0.001（`0x3A83126F`），不触发动画函数的「时长为 0 直接返回」；AlphaCheck 在 1.20 / 1.22 打的是同一个 `SetAlpha` 比较，行为一致。

### 修复

`War3Launcher/hooker/war3hook_ui.cpp` `jumpGameMainMenuUIHideFrames`（MSVC / MinGW 两份）改为同时写 `eax = ecx = 0x19`。1.22+ 此处 eax 本是 hook 返回值 1，分支不依赖它；旧版分支只用 esi。

### 实机结果

| 版本 | 结果 |
|---|---|
| 1.20.4.6074 | Progress 135（BattleNetMain）→ 140 → 150 → 155 → 160 → 165，进房、开始读图；随后崩溃（见下） |
| 1.21.0.6263 | 同上，进房后崩溃 |
| 1.22.0.6328 | IN-GAME 27s（无回归） |
| 1.26.0.6401 | IN-GAME 27s（无回归） |

### 新阻塞点（未解决）：进房后玩家加入通知崩溃

- 1.20 `game.dll+0x2835A3`、1.21 `+0x286763`：同一函数入口 `mov eax, [ecx+0x24]`，`this` 是野指针。
- 调用链（1.20）：游戏自己的加入通知 `0x23DBF0` 读事件 `[+0x10]`（下标，×`0x304` 进槽位记录数组）和 `[+0x14]`（玩家 id）→ `0x2904D0` → `0x283630`（按 id 查表）→ `0x2835A0` 崩溃。
- 1.21 是第二次 PlayerJoinNotify 时崩（第一次是自己进房，hook 随即发「自动准备 / 位置替换」）。疑为 Bot / Launcher 换位后发给旧版的槽位或玩家 id 超出旧版表的范围。待查。

## 进房后玩家加入通知崩溃：定位与修复（Claude Opus 5.5，2026-12-12）

目的：修完分发下标后，1.20 / 1.21 进房、载入 20% 时崩溃（game.dll+0x2835A3 / +0x286763）。

### 根因 1：hook 假事件被交给游戏的加入通知函数

- 静默模式下 `battleNetRoomEventsDispatch(0x0E)` 用 hook 自己的 0x14 字节 `BNetEventObject`（`g_bnetRoomEventObject`）调用房间事件函数 `RoomEvents`；表[0x0E] → `push eax; mov ecx,esi; call RoomPlayerJoinNotify`，被 `GameRoomPlayerJoinNotify` 钩子截获，用来触发「自动准备 / 位置替换」。
- 钩子返回 1 后原函数照常执行：游戏把事件 +0x10 当槽位下标（×0x304）、+0x14 当玩家 id 字节（1.20 `0x23DBF0` → `0x2904D0` → `0x283630` → `0x2835A0`）。假事件 +0x10 是 eventTime（浮点），+0x14 已在结构体外。dump 里事件 +0x10 = 0x49240C3E，按它算出的对象指针是垃圾（`mov eax,[ecx+0x24]` 读 0x9C93EE5C）。
- 1.22+ 的 `0x53F730` 先查 `[[0xD 号全局]+0x10]+8` 为空就 `or al,0xff` 返回，侥幸不崩，但同样在读垃圾。
- 修复（`war3hook_lobby.cpp`）：`eventObject == &g_bnetRoomEventObject` 时照常发自动准备 / 位置替换，然后返回 0 走跳过分支，不交给原函数，也不做显示名黑名单检查。

### 根因 2：房间虚表 +0xE4 替换桩的栈平衡（仅 1.0.17~1.21）

跳过原函数后，1.20 立即在另一处崩溃：EIP = 0x19F82E（栈上），ESP 不对齐。

| 版本 | 房间虚表 RVA | +0x24 | +0xE4 |
|---|---|---|---|
| 1.0.17.5988 | 0x71BF88 | 0x00BFC0 `ret 4` | 0x01EA60 `ret 4` |
| 1.0.20.6048 | 0x71CF88 | 0x00BFC0 `ret 4` | 0x01EA60 `ret 4` |
| 1.20.4.6074 | 0x71CF88 | 0x00BFC0 `ret 4` | 0x01EA60 `ret 4` |
| 1.21.0.6263 | 0x71E058 | 0x00BFC0 `ret 4` | 0x01EA60 `ret 4` |
| 1.22.0.6328 | 0x94FF74 | 0x5ED6D0 `ret 4` | 虚表外（内容 0x74616843 = "Chat" 字符串） |
| 1.23.0.6352 | 0x9640B4 | 0x5EF350 `ret 4` | 同上 |
| 1.24.1.6374 | 0x97461C | 0x5FDD40 `ret 4` | 同上 |
| 1.24.4.6387 | 0x974634 | 0x5FDDF0 `ret 4` | 同上 |
| 1.25.1.6397 | 0x9624FC | 0x5FD420 `ret 4` | 同上 |
| 1.26.0.6401 | 0x9624FC | 0x5FD650 `ret 4` | 同上 |
| 1.27.0.52240 | 0x982F7C | 0x099210 `ret 4` | 虚表外（0x00A8130C 不是代码） |

（虚表地址取自 `g_offsetsForGameBattleNetRoomVtable_` 处 `C7 06 imm32`。）

- 旧版 +0xE4 是带 1 个参数的真方法；hook 写进去的 `battleNetRoomEventsDispatch0E` 和 Mode A 的 `ret` 都只 `ret`，调用方少弹 4 字节，返回后跳到栈上。原先崩在根因 1 里，所以没暴露。
- 修复（`war3hook_engine.cpp` / `war3hook_ui.cpp`）：新增 `battleNetRoomEventsDispatch0E_Ret4`；`modifyGameBattleNetRoomVtable_RenderAddress` 对 1.0.17~1.21 写 `_Ret4` / `ret4`，1.22+ 保持原样。
- 1.22~1.27 的 +0xE4 越界写：已修，见下一节。

### 实机结果（hook 两处修复后）

1.0.17 / 1.0.20 / 1.20 / 1.21 / 1.22 / 1.26 / 1.27 全部 IN-GAME（28~32 s），无新 dump。

## 房间虚表 +0xE4 越界写（1.22~1.27）：定位与修复（Claude Opus 5.5，2026-12-12）

目的：`hookGameBattleNetRoomVtable_` 对所有版本都改写房间虚表 +0x24 和 +0xE4，核实 +0xE4 在 1.22+ 是否越界。

| 版本 | 房间虚表 RVA | 连续代码指针槽数 | +0xE4 原内容 |
|---|---|---|---|
| 1.0.17.5988 | 0x71BF88 | 257 | 0x6F01EA60（.text，基类方法 `ret 4`） |
| 1.0.20.6048 | 0x71CF88 | 257 | 同上 |
| 1.20.4.6074 | 0x71CF88 | 257 | 同上 |
| 1.21.0.6263 | 0x71E058 | 257 | 同上 |
| 1.22.0.6328 | 0x94FF74 | 57（到 +0xE0） | 0x74616843 = 字符串 `"ChatroomTimerTick"` 头 4 字节 |
| 1.23.0.6352 | 0x9640B4 | 57 | 同上 |
| 1.24.1.6374 | 0x97461C | 57 | 同上 |
| 1.24.4.6387 | 0x974634 | 57 | 同上 |
| 1.25.1.6397 | 0x9624FC | 57 | 同上 |
| 1.26.0.6401 | 0x9624FC | 57 | 同上 |
| 1.27.0.52240 | 0x982F7C | 57 | 0x6FA8130C（.rdata，下一张虚表的 RTTI 指针） |

（槽数 = 从虚表起点开始连续指向 .text 的项数；旧版 257 是因为后面紧跟别的虚表，房间类本身多长没再细分。）

- 同一 hook 的另外两张表（Chat2、Join）的 +0xE4 在全 11 版都是 game.dll 代码，不越界（取自 hook 日志「虚表备份成功 (+0xE4)」）。
- 1.22+ 也用不上这一槽：实机日志里房间 0x0E 分发（`ChatDispatch 发起调用` / 假事件）从未出现，`RoomPlayerJoinNotify` 是游戏自己的加入通知触发的。
- 修复（`war3hook_ui.cpp`）：安装时判断备份下来的 +0xE4 原值是否落在 game.dll 内且所在页可执行（`isGameDllCodeAddress`，不写死版本），不是就不打这一槽（打补丁、还原都跳过），只改 +0x24；进度 240 照旧上报。顺带把两次 `VirtualProtect` 的旧保护属性分开保存（原来共用一个变量，+0xE4 会被还原成 +0x24 的属性）。
- 实机：全 11 版 IN-GAME。1.25 那一轮被判 CRASH，实际是 CrashMonitor 误报：版本切换时先起的 war3.exe（PID 7420）很快退出，监控线程停不下来，对已退出进程调 `MiniDumpWriteDump` 失败（0x8007012B），留下 0 字节 dump；真正的游戏进程正常进局。单独重跑 1.25：IN-GAME，无 dump。
