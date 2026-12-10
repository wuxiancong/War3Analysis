# 崩溃分析：`crash_20261205_122950_220.dmp`（启动中按回车 / JoinMyRoom）

- **分析模型**：Composer（Cursor Agent）
- **分析目的**：定位启动进房阶段按回车触发的 minidump 根因
- **命名方式**：`crash-<日期时间毫秒>-<触发场景>`
- **分析时间**：2026-12-05

## 结论（置顶）

| 项 | 值 |
|---|---|
| Dump | `D:\War3Run\War3Launcher\crash_20261205_122950_220.dmp`（138052 字节，`MiniDumpNormal`） |
| 时刻 | 2026-12-05 **12:29:50.220**（与 Hook 日志 `JoinMyRoom 处理完毕` 同一毫秒） |
| 版本 | War3 **1.26.0.6401**；`game.dll` 基址 **0x027B0000** |
| 异常 | `EXCEPTION_ACCESS_VIOLATION`（`0xC0000005`），**写** `0xF233ECF1` |
| 故障点 | `game.dll+0x62BBD4` = **`CEventTimer::CEventTimer`** 内 `mov [eax+4], ecx` |
| 调用点 | `game.dll+0x5774A1` → `call CEventTimer`；返回址 `+0x5774A6` |
| 父对象 | **`CBattleNetMain` 构造函数**中初始化成员 `this+0x16C`（`CEventTimer` 子对象） |
| 触发链 | 回车 → **`GameCustomGameJoinMyRoom` Hook**（房名 `[[AP83] AI_B5DBL4]`，局域网重定向成功）→ Hook 返回后原函数继续 → **重建/切入战网主界面时构造 `CBattleNetMain`** → `CEventTimer` 的 `this` 已损坏 → 写 AV → VEH 落盘 + `FatalAppExit` |

**根因定性**：不是「回车键本身」的输入钩子崩了，而是进房（JoinMyRoom）原逻辑在 UI 切换时走进了 `CBattleNetMain` 构造；构造到 `CEventTimer` 子对象时 **`this`（ECX/EAX）已是野指针 `0xF233ECED`**（约等于 `~EBP` 一类毒值），在 `mov [eax+4], 0` 处写崩溃。

该 `call CEventTimer` 紧挨 **`BattleNetMainVtable` 内联 Hook 点之后 +0x10**，所有 1.22–1.26 同构。优先怀疑：JoinMyRoom 触发的主界面重建与 `BattleNetMainVtable` Hook/静默修补之间的交互，或进房路径上的对象生命周期损坏——**不是**单纯空指针。

---

## 1. Dump 摘录

```
ExceptionCode     = 0xC0000005
ExceptionAddress  = 0x02DDBBD4   (= game.dll+0x62BBD4)
AV                = write @ 0xF233ECF1
ThreadId          = 12948
Eip=0x02DDBBD4  Esp=0x0019F5F4  Ebp=0x0DCC1314
Eax=0xF233ECED  Ebx=0x0DCA035C  Ecx=0x00000000  (ctor 内已 xor ecx)
Esi=0x07F700C0  Edi=0x0019F61C
```

- `EAX = 0xF233ECED` 为进入 ctor 时的 `this`（`mov eax, ecx` 之后）。
- `EAX + 4 = 0xF233ECF1` 即崩溃写地址。
- `EAX ≈ ~0x0DCC1312`，而 `EBP=0x0DCC1314`，呈典型损坏/毒化指针形态，**不是** `ESI+0x16C`（若 `ESI=0x07F700C0` 则合法子对象应为 `0x07F7022C`）。

栈顶：

| ESP+ | 值 | 含义 |
|---|---|---|
| +00 | `game.dll+0x5774A6` | `CEventTimer` 调用返回址 |
| +08/+14 | `0x07F700C0` | 疑似正在构造的 `CBattleNetMain*` |
| +28… | ASCII `You must specify a game to join.` | `NETERROR_NOGAMESPECIFIED` 文案残留（进房校验/提示路径上下文） |

模块（节选）：`war3.exe`、`game.dll@0x27B0000`、`Storm.dll`、`D:\War3Run\War3Launcher\hook.dll`、`load.dll`；另有第三方 `ZTEGuestOS\...\HookDemo.dll`。

同秒空文件：`logs\dumps\crash_20261205_122926_141_pid7896.dmp`（0 字节，Hook 初始化时刻，可忽略）。下一进程 `准备初始化` 在 **12:30:56**。

---

## 2. 故障反汇编（1.26.0.6401）

### 2.1 `CEventTimer::CEventTimer` — RVA `0x62BBD0`

RTTI：`.?AVCEventTimer@@`（COL → TypeDescriptor）。

```
0x62BBD0  mov eax, ecx
0x62BBD2  xor ecx, ecx
0x62BBD4  mov [eax+4], ecx          ; ← AV 写 this+4
0x62BBD7  mov dword [eax], CEventTimer_vftable  ; 盘上立即数 0x6F9707AC
0x62BBDD  mov [eax+0x14], ecx
0x62BBE0  ret
```

### 2.2 `CBattleNetMain` 构造中的调用 — Hook 点与 `call` 间距

RTTI：`.?AVCBattleNetMain@@`。Vtable 写入处即 Hook 偏移 **`0x577491`**：

```
0x577487  lea ecx, [esi+0x16C]      ; 期望 = CEventTimer 子对象
0x57748D  mov [esp+0x18], edi
0x577491  mov dword [esi], CBattleNetMain_vftable   ; ★ BattleNetMainVtable Hook（6 字节）
0x577497  mov dword [esi+0xB4], ...
0x5774A1  call 0x62BBD0             ; CEventTimer ctor（Hook 点 +0x10）
0x5774A6  lea ecx, [esi+0x188]      ; 下一子对象
```

`War3Hook` 在 `0x577491` 安装 6 字节内联钩 → `jumpWhenCallGameBattleNetMainVtable_`（`war3hook_ui.cpp`），再经跳板执行原 `mov [esi], vftable` 后回到 `0x577497`。

---

## 3. 日志对齐（`War3Hook.log`）

```
[12:29:26.xxx] Hook 初始化，版本 1.26.0.6401，game.dll=0x027B0000
[12:29:28.813] BattleNetMain 实例更新 @ 0x114000B8；MainVtable 静默修补
... 持续 SID_GETADVLISTEX / 静默重定向 ...
[12:29:50.219] [Scene] → 4
[12:29:50.219] [JoinMyRoom 触发] 参数: 176   ; 见下文「参数假象」
              房名 [[AP83] AI_B5DBL4]，槽位0 局域网命中 172.16.0.4:6280
[12:29:50.220] [JoinMyRoom 处理完毕] + Window-Restore
              ← 同时刻写入 crash_*_220.dmp
[12:30:56.539] 下一进程再次「准备初始化 War3Hook」
```

`doSomeThingsBeforeCallGameCustomGameJoinMyRoom`（`war3hook_lobby.cpp`）在进原函数前：`updateSceneState(GameRoom)`、路由表重定向、`resetFindRoomState`、藏加载面板；**始终 `return 1` 且 naked 跳板不根据返回值跳过原函数**，故崩溃发生在 **原版 `JoinMyRoom`（RVA `0x5B4FB0`）继续执行之后**。

### 参数「176」是假象

```asm
; jumpWhenCallGameCustomGameJoinMyRoom
pushad
pushfd
push [esp+0x20]   ; pushad+pushfd 之后此处是保存的 EAX，不是 stdcall 实参
call doSomeThingsBeforeCallGameCustomGameJoinMyRoom
```

实参槽在 `[esp+0x28]`；`176` 只是当时 `EAX`。调用点常见 `push 0`。属日志缺陷，不是崩溃主因。

---

## 4. 全版本 RVA 表（`versions/**/game.dll`）

### 4.1 `CEventTimer` 构造 / `CBattleNetMain` 内调用点

| 版本 | `CEventTimer` ctor | `call` 自 `CBattleNetMain` | `BattleNetMainVtable` Hook | Hook→call |
|---|---|---|---|---|
| 1.0.17.5988 | （无此类/RTTI） | — | — | — |
| 1.0.20.6048 | （无） | — | — | — |
| 1.20.4.6074 | （无） | — | — | — |
| 1.21.0.6263 | （无 RTTI） | — | `0x21CECB` | — |
| 1.22.0.6328 | `0x61BC50` | `0x5741CF` | `0x5741BF` | +0x10 |
| 1.23.0.6352 | `0x61D8D0` | `0x575EAF` | `0x575E9F` | +0x10 |
| 1.24.1.6374 | `0x62C2C0` | `0x58489F` | `0x58488F` | +0x10 |
| 1.24.4.6387 | `0x62C370` | `0x58491F` | `0x58490F` | +0x10 |
| 1.25.1.6397 | `0x62B9A0` | `0x583C5F` | `0x583C4F` | +0x10 |
| **1.26.0.6401** | **`0x62BBD0`** | **`0x5774A1`** | **`0x577491`** | **+0x10** |
| 1.27.0.52240 | `0x7C0290`（码形变为先写 `[ecx+4]`） | `0x2A6D12` | `0x2A6D02` | +0x10 |

1.22–1.27：**全版本同构**——`BattleNetMainVtable` 补丁点后固定 **+0x10** 调用 `CEventTimer` 子对象构造。1.21 及更早无 `CEventTimer` RTTI，战网主界面结构不同。

### 4.2 相关 JoinMyRoom（函数体，map `[1]`）

| 版本 | `GameCustomGameJoinMyRoom` |
|---|---|
| 1.0.17 / 1.0.20 | `0x227AF0` |
| 1.20.4.6074 | `0x227C00` |
| 1.21.0.6263 | `0x22ADD0` |
| 1.22.0.6328 | `0x5A5190` |
| 1.23.0.6352 | `0x5A6CB0` |
| 1.24.1.6374 | `0x5B56A0` |
| 1.24.4.6387 | `0x5B5750` |
| 1.25.1.6397 | `0x5B4D80` |
| 1.26.0.6401 | `0x5B4FB0` |
| 1.27.0.52240 | `0x2D68B0` |

---

## 5. 关联代码路径

| 路径 | 角色 |
|---|---|
| `War3Launcher/hooker/war3hook.cpp` ~835 | VEH → `MiniDumpWriteDump` → `FatalAppExitW`（本 dump 来源） |
| `War3Launcher/hooker/war3hook_lobby.cpp` | `jumpWhenCallGameCustomGameJoinMyRoom` / `doSomeThingsBeforeCallGameCustomGameJoinMyRoom` |
| `War3Launcher/hooker/war3hook_ui.cpp` | `GameBattleNetMainVtable_` Hook（恰在 `CEventTimer` 调用前 +0x10） |
| `War3Launcher/hooker/war3hook_offsets.cpp` | 上表偏移来源 |
| 解析脚本 | `War3Analysis/artifacts/parse_minidump_basic.py`、`disasm_rvas.py`、`scan_ceventtimer_ctor.py` |

---

## 6. 次要观察

1. **运行目录**：模块路径为 `D:\War3Run\...`（慢速盘）。规范应使用 `C:\War3Run`。
2. **第三方注入**：`HookDemo.dll`（ZTE GuestOS）同进程，增加不确定性。
3. **JoinMyRoom 过早 `SceneState::GameRoom`**：Hook 开头即切场景，原函数尚未完成进房。
4. **进房失败文案**：栈上 `You must specify a game to join.` 暗示原函数可能同时走了「未选中房间」错误提示分支（与路由表已命中并存，值得对照 UI 选中态）。

---

## 7. 已落地修复（2026-12-05）

1. **`BattleNetMainVtable` Hook 延后到 `CEventTimer` 构造之后**（`lea ecx,[esi+0x188]`，原写入点 +0x15；1.22–1.27）。安装时若仍解析到 `mov [esi],vftable` 也会自动 +0x15。虚表地址改为从该 `mov` 立即数读取，不再依赖跳板首字节为 `C7 06`。
2. **修正 JoinMyRoom DirectCall 实参读取**：`push [esp+0x24]`（原先误读保存的 EAX，日志里的「参数: 176」即此）。
3. 涉及文件：`war3hook_offsets.cpp`、`war3hook.cpp`（签名）、`war3hook_ui.cpp`、`war3hook_lobby.cpp`。

仍建议：从 `C:\War3Run` 启动；注意 GuestOS `HookDemo.dll` 第三方注入。

---

## 8. 一句话

**回车触发 JoinMyRoom → 原版进房/UI 切换构造 `CBattleNetMain` → 在已挂钩的 vtable 写入点之后 16 字节处构造 `CEventTimer` 时 `this` 已野 → `game.dll+0x62BBD4` 写 AV；dump 时间戳与 Hook「JoinMyRoom 处理完毕」对齐。修复：Hook 挪到该 call 之后。**
