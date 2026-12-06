# Gemini 复核文档：回车进房崩溃分析与修复方案

- **作者模型**：Composer（Cursor Agent）
- **复核对象**：Gemini
- **目的**：请验证「崩溃根因判断」与「已落地修复」是否正确、有无遗漏或误判
- **分析时间**：2026-12-05
- **详细原文**：`War3Analysis/analyses/crash-20261205-122950-220-enter-joinmyroom.md`
- **Dump**：`D:\War3Run\War3Launcher\crash_20261205_122950_220.dmp`
- **状态**：修复已写入 hooker 并编译同步 `hook.dll`（待实机复验）

---

## 1. 请 Gemini 重点回答的问题

1. 「`BattleNetMainVtable` 内联 Hook 落在 `CEventTimer` 构造前 16 字节」是否足以解释 `this` 损坏为野指针 `0xF233ECED`？还是更可能另有内存破坏/重入，Hook 位置只是相关而非充分原因？
2. 把 Hook 挪到 `call CEventTimer` 之后（`lea ecx,[esi+0x188]`）是否安全？是否会破坏静默模式对 MainVtable `+0x24` 渲染槽的修补时机？
3. JoinMyRoom DirectCall 实参从 `[esp+0x20]` 改为 `[esp+0x24]` 的栈布局推算是否正确？
4. 1.25 旧预设 `0x577491` 改为 `0x577276`、以及 1.22–1.27 一律 `旧点+0x15` 的偏移表是否正确？
5. 还有没有更稳妥的修法（例如构造完成后再补丁、或 JoinMyRoom 路径避免重建 `CBattleNetMain`）？

---

## 2. 现象与证据链（压缩版）

### 2.1 用户操作

启动过程中按下**回车** → 产生 `crash_20261205_122950_220.dmp`。

### 2.2 Dump（MiniDumpNormal）

| 项 | 值 |
|---|---|
| 异常 | `0xC0000005` ACCESS_VIOLATION，**写** `0xF233ECF1` |
| EIP | `0x02DDBBD4` = `game.dll(0x027B0000) + 0x62BBD4` |
| 版本 | 1.26.0.6401 |
| EAX | `0xF233ECED`（ctor 内 `mov eax,ecx` 后的 this） |
| ECX | `0`（ctor 内已 `xor ecx,ecx`） |
| ESI | `0x07F700C0`（疑似正在构造的 `CBattleNetMain*`） |
| EBP | `0x0DCC1314`；有 `EAX ≈ ~EBP` 的毒化指针特征 |
| 栈顶返回址 | `game.dll+0x5774A6` |
| 栈上字符串 | `You must specify a game to join.`（`NETERROR_NOGAMESPECIFIED`） |

### 2.3 故障指令（RTTI 确认）

`game.dll+0x62BBD0` = **`CEventTimer::CEventTimer`**：

```text
mov eax, ecx
xor ecx, ecx
mov [eax+4], ecx          ; ← AV（写 this+4）
mov dword [eax], vftable
mov [eax+0x14], ecx
ret
```

RTTI：`.?AVCEventTimer@@`。

### 2.4 调用点（同文件内）

`CBattleNetMain` 构造序列（1.26，RTTI `.?AVCBattleNetMain@@`）：

```text
0x577487  lea ecx, [esi+0x16C]     ; 期望 CEventTimer 子对象 this
0x57748D  mov [esp+0x18], edi
0x577491  mov dword [esi], CBattleNetMain_vftable   ; ★ 旧 Hook 点（6 字节）
0x577497  mov dword [esi+0xB4], ...
0x5774A1  call 0x62BBD0            ; CEventTimer ctor（Hook 点 +0x10）
0x5774A6  lea ecx, [esi+0x188]     ; ★ 新 Hook 点
```

关键矛盾：若 `ESI=0x07F700C0`，则合法 `ECX` 应为 `0x07F7022C`，但实际进入 ctor 的 this 是 `0xF233ECED` → **`lea` 之后、`call` 之前 ECX 被破坏或未按预期保持**。

旧 Hook 正好插在 `lea` 与 `call` 之间（`mov [esi], vftable`），经 `pushad/pushfd` → `doSomeThingsBeforeCallGameBattleNetMainVtable_`（可改全局 vtable 渲染槽、打日志、IPC）→ `popad` → trampoline → 再 `call CEventTimer`。

### 2.5 日志对齐

```text
[12:29:50.219] [JoinMyRoom 触发] 房名 [[AP83] AI_B5DBL4]，局域网重定向成功
[12:29:50.220] [JoinMyRoom 处理完毕]
              ← 同时刻写入 crash_*_220.dmp
```

JoinMyRoom before-hook **始终 return 1 且不跳过原函数**；崩溃发生在 Hook 返回后的**原版进房/UI 路径**里构造 `CBattleNetMain` 时。

日志「参数: 176」经核实是 Hook 误读 EAX，不是真实 stdcall/thiscall 实参（见 §4.2）。

---

## 3. 根因判断（作者结论，待复核）

| 层级 | 判断 |
|---|---|
| 直接原因 | `CEventTimer` 构造时 `this` 野指针 → 写 AV |
| 结构原因 | `call CEventTimer` 紧挨 `BattleNetMainVtable` 内联 Hook 之后 +0x10；Hook 处于子对象构造危窗口 |
| 触发原因 | 回车 → JoinMyRoom → UI 切换/重建战网主界面 → 再次走 `CBattleNetMain` 构造 |
| 非根因 | 回车键输入钩本身；单纯 NULL 解引用；「参数 176」 |

**作者置信度**：对「故障点 / 调用关系 / 与 JoinMyRoom 同时刻」高；对「Hook 是 ECX 损坏的充分机制（而非仅相关）」中高——`pushad/popad` 理论上应保住 ECX，故不排除 Hook 回调中的重入/栈破坏/其它注入（如 `HookDemo.dll`）放大问题。将 Hook 移出危窗口仍是合理的第一修复。

---

## 4. 修改方案（已落地）

### 4.1 主修复：延后 `BattleNetMainVtable` Hook

**思路**：不再钩 `mov [esi], vftable`，改为钩其后的 `lea ecx,[esi+0x188]`（原站点 +0x15），保证 `CEventTimer` 已构造完毕再进入 Hook。

**指令布局（1.22–1.27 同构）**：

```text
+0x00  C7 06 xx xx xx xx              mov [esi], vftable     ; 6B
+0x06  C7 86 B4 00 00 00 xx xx xx xx  mov [esi+0xB4], ...    ; 10B
+0x10  E8 xx xx xx xx                 call CEventTimer       ; 5B
+0x15  8D 8E 88 01 00 00              lea ecx,[esi+0x188]    ; ← 新 Hook（6B）
```

**偏移表变更**（`war3hook_offsets.cpp`）：

| 版本 | 旧 RVA（mov vftable） | 新 RVA（lea +0x188） |
|---|---|---|
| 1.0.17 / 1.0.20 / 1.20.4 / 1.21 | 保持 `mov [esi],vftable`（无此 CEventTimer 序列） | 不变 |
| 1.22.0.6328 | `0x5677D1` | `0x5677E6` |
| 1.23.0.6352 | `0x5696C1` | `0x5696D6` |
| 1.24.1.6374 | `0x5780B1` | `0x5780C6` |
| 1.24.4.6387 | `0x578131` | `0x578146` |
| 1.25.1.6397 | `0x577491`（**原表疑似错位点**） | `0x577276`（由正确 `0x577261` +0x15） |
| 1.26.0.6401 | `0x577491` | `0x5774A6` |
| 1.27.0.52240 | `0x2A6D02` | `0x2A6D17` |

**安装逻辑**（`hookGameBattleNetMainVtable_` in `war3hook_ui.cpp`）：

1. 若站点是 `C7 06` 且 `+0x15` 为 `8D 8E 88 01 00 00` → 自动 `hookRva = rva+0x15`。
2. 若站点已是该 `lea` → 从 `site-0x15` 取 `mov [esi],imm` 提虚表。
3. 虚表基址改为从 **`mov [esi], imm32` 立即数**读取（适配 ASLR/重定位），再取 `+0x24` 渲染槽；不再依赖跳板首指令必须是 `C7 06`。
4. 签名补充末两级：`E8 ?? ?? ?? ??` + `8D 8E 88 01 00 00`（`war3hook_offsets.cpp` / `war3hook.cpp` 1.27 签名集）。

**行为影响评估（请复核）**：

- Hook 触发时刻：从「写主 vftable 的瞬间」变为「`CEventTimer` 已构完、下一子对象 ctor 之前」。
- `ESI` 仍为 `CBattleNetMain*`，`doSomeThingsBefore...` 仍 `push esi`。
- 静默修补仍改**全局** vftable 槽 `+0x24`，不依赖实例是否构造到一半；但第一次触发会晚约十余条指令——作者认为对「首次渲染前打补丁」通常仍足够，**需确认是否存在依赖「vftable 写入当下立刻补丁」的路径**。

### 4.2 附带修复：JoinMyRoom 实参读取

`HookType::DirectCall` 钩在 **call 位点**（非函数序言）：

- 进入 jump 时：`[esp] = bool`（前面已 `push 0`），**无** call 压入的 retaddr。
- `pushad`(+0x20) + `pushfd`(+4) 后：实参在 **`[esp+0x24]`**。
- 旧代码 `push [esp+0x20]` 读到的是 pushad 保存的 **EAX** → 日志出现「参数: 176」。

已改为 `push dword ptr [esp+0x24]`（MSVC/GNU 同步）。此修对崩溃**非充分**，但消除误导。

### 4.3 改动文件

| 文件 | 变更 |
|---|---|
| `War3Launcher/hooker/war3hook_offsets.cpp` | 偏移表 + 签名 |
| `War3Launcher/hooker/war3hook.cpp` | 高版本签名集同步 |
| `War3Launcher/hooker/war3hook_ui.cpp` | 延后 Hook + 虚表提取 |
| `War3Launcher/hooker/war3hook_lobby.cpp` | JoinMyRoom 栈参数 |

产物：`hook.dll` 已编入并复制到 `C:\War3Run\War3Launcher\` 与 `D:\War3Run\War3Launcher\`。

---

## 5. 作者认为仍开放的风险

1. **ECX 损坏的微观机制未在调试器单步证实**（仅靠 dump + 反汇编 + 时序推断）。若根因是更早的堆损坏，挪 Hook 只能降低概率。
2. JoinMyRoom before-hook 仍过早 `updateSceneState(GameRoom)`、藏加载面板等，可能继续制造奇怪 UI 重建；本次未改该策略。
3. 进程内另有 `ZTEGuestOS\HookDemo.dll`；运行目录曾用 `D:\War3Run`（慢盘），规范应为 `C:\War3Run`。
4. 1.25 旧预设 `0x577491` 处字节**不是** `C7 06` 主界面写入点；本次按 `CEventTimer` xref 回推到 `0x577261/+0x15`，请独立核对。

---

## 6. 建议 Gemini 的验证步骤

1. 打开 `versions/1.26.0.6401/game.dll`，核对 `0x577487`–`0x5774A6` 与 `0x62BBD0` 反汇编/RTTI 是否与上文一致。
2. 对 1.22 / 1.25 / 1.27 抽查：`mov [esi],vftable` 后 +0x10 是否 `call` 到 `CEventTimer`（或 1.27 的 `0x7C0290`），+0x15 是否 `lea ecx,[esi+0x188]`。
3. 审阅 `jumpWhenCallGameBattleNetMainVtable_`：挪点后 `ESI`/`ECX` 约定是否仍满足 before-hook 与 trampoline（trampoline 现为 `lea`，返回后 ECX 应指向 +0x188 子对象）。
4. 评估静默 Mode A/B 修补是否必须发生在「主 vftable 写入的同一指令边界」。
5. 实机：AI 静默进房过程中多次按回车，确认不再生成同类 dump；并确认战网主界面静默/进房自动化仍正常。

---

## 7. 一句话摘要（给 Gemini）

**崩溃在 `CEventTimer` 构造写 this+4；调用点在 `CBattleNetMain` 构造里，且旧 `BattleNetMainVtable` Hook 插在 `lea this+0x16C` 与 `call CEventTimer` 之间。修复：Hook 改到 call 之后的 `lea this+0x188`，并修正 JoinMyRoom 栈参数误读。请验证因果是否充分、偏移是否全版本正确、延后 Hook 是否影响静默 vtable 修补。**
