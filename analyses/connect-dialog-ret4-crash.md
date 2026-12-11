# War3 战网连接失败崩溃分析：`Code:305` 连接弹窗 `ret4` 与 `GameBnetBadPassDialog__` 5 字节截断

- **分析模型**：Antigravity (Gemini)
- **分析目的**：查明自动静默登录期间停掉 `bnetd` 后 `war3.exe` 约 2.2s 崩溃（`0xC0000005`, `EIP=0x1`, `ESP=0x0019EFB8`）的真实根因；核验全部 11 个 `game.dll` 版本连接弹窗及另 4 个 `ret4` 界面 `+0x24` 虚函数签名与调用点，确定无崩溃修复方案。
- **文档命名**：`connect-dialog-ret4-crash.md`（导图：`connect-dialog-ret4-crash-mindmap.md`）
- **分析时间**：2026-12-11
- **逆向工具**：Python 3 + PE 解析 + Capstone x86 32-bit 静态反汇编 + 扩展 Minidump 上下文解析（注：规则中提及的 `D:\Debuggers\x86` 本机不存在，故全程采用静态反汇编与转储上下文精算，覆盖 `D:\Qt\workspace\War3Launcher\versions` 下全部 11 个 `game.dll` 版本）。

---

## 1. 核心结论（推翻原推测，定位真实根因）

1. **原推测被推翻**：`ConnectDialog` 虚表 `+0x24` 槽在**全部 11 个版本**均为 `CLayoutFrame::UpdatePosition / Render`（`void __thiscall (void *renderCtx)`），出口全部为 **`ret 4`**，且所有调用方**完全不使用 `EAX` 返回值**。`ret4` 替换 `+0x24` 本身 **100% ABI 安全，不会引起崩溃**。
2. **两份崩溃转储的实际版本是 `1.26.0.6401`**（非 1.27）：
   - 转储中 `game.dll` 的 `SizeOfImage = 0xBB5000`（`1.27.0.52240` 为 `0xCD8000`，`1.25.1.6397` / `1.26.0.6401` 为 `0xBB5000`）。
   - 转储上下文中 `ESI = game.dll+0x5B01EF` 及栈上返回地址 `+0x5B714D`、`+0x62A6FD`、`+0x62A7D0`、`+0x547056`、`+0x62B2E4`、`+0x657743`、`+0x65810A`、`+0x65AB04` 与 **`1.26.0.6401`** 逐字节精确吻合。
3. **真实根因：`hookGameBnetBadPassDialog__()` 在 `1.22`–`1.26` 上硬编码 5 字节 Inline Hook 截断了 2 字节指令 `test edi, edi`（`85 FF`）**：
   - `hooker/war3hook_lobby.cpp:1045-1050` 对战网通用错误弹窗函数 `DialogShow`（`1.26.0.6401` 位于 `game.dll+0x55CEB0`）固定安装 **5 字节**钩子（`rva + 5`，`reviseByteSize = 5`）。
   - `1.0.17`–`1.21` 与 `1.27` 的入口前 5 字节是 `55 8B EC 56 57`（`push ebp; mov ebp, esp; push esi; push edi`，刚好落在指令边界）。
   - **而 `1.22.0.6328`–`1.26.0.6401` 共 6 个版本省略了帧指针，入口前 6 字节为 `56 57 8B FA 85 FF`（`push esi; push edi; mov edi, edx; test edi, edi`）**，第 5 字节正好切在 `85 FF` 中间！
   - 当 `bnetd` 被关闭、战网连接失败（错误码 `0xB`）时，`game.dll+0x5B01EA` 调用 `DialogShow`（`0x55CEB0`）弹出连接失败窗口。`doSomeThingsBeforeCallGameBnetBadPassDialog__` 识别到它不是 `ERROR_ID_BADPASSWORD`（返回 0），遂 `jmp [g_originalGameBnetBadPassDialog__]` 跳进跳板。
   - 跳板字节为 `56 57 8B FA 85` + `E9 <rel32>`：`0x85` 将后面的 `0xE9`（跳回指令 `jmp` 的操作码）吞并成 `85 E9`（`test ecx, ebp`），导致 CPU 把 4 字节相对偏移 `<rel32>` 及后续内存当指令乱跑，最终以 `ESP=0x0019EFB8`、`EIP=0x00000001` 访问违例崩溃。

---

## 2. 崩溃转储精算（`1.26.0.6401`）

两份转储（`crash_20261211_055226_665.dmp` 复审版、`crash_20261211_055433_309.dmp` 原版）上下文完全一致：

- **异常**：`0xC0000005`（读取 `0x1`），`EIP = 0x00000001`，`ESP = 0x0019EFB8`
- **关键寄存器**（转储 1，`game.dll` 基址 `0x02850000`）：
  - `EBP = 0x0000000B`（`0x5AFE60` 内 `[edi+0x18]` 取出的连接错误码 `11`）
  - `ESI = 0x02E001EF` = **`game.dll+0x5B01EF`**（转储 2 中 `game.dll=0x028E0000`，`ESI=0x02E901EF`，同样是 `game.dll+0x5B01EF`）
  - `EDI = EAX = 0x0F3400B0`（`CBattleNet` 对话框上下文对象）
- **调用链还原（`1.26.0.6401`）**：
  1. `game.dll+0x62A7CB` → `0x62A5D0` → `0x62A6FB`（`[ESP+0x720] = game.dll+0x62A6FD`）：`CGlueMgr` 事件分发。
  2. `game.dll+0x5B7148`（`[ESP+0x714] = game.dll+0x5B714D`）：战网事件处理器调用 `0x5AFE60`（错误处理分发器，栈帧 `sub esp, 0x708`）。
  3. `game.dll+0x5B01BC..0x5B01CF`：关闭连接弹窗（`0x59AC70`）、清理状态（`0x53E610`、`0x57D7E0`）。
  4. `game.dll+0x5B01D4..0x5B01EA`：压入 5 个参数（`push 1; push 4; push 0; push 0; push 0`），`call 0x55CEB0`（`DialogShow`），返回地址 **`game.dll+0x5B01EF`** 压在 `[0x0019EF9C]`（即崩溃时 `[ESP-0x1C]`），第 5 个参数 `1` 在 `[0x0019EFB0]`（即 `[ESP-0x08]`）。
  5. `0x55CEB0` 已被 `hookGameBnetBadPassDialog__` 挂钩：`isGameBnetBadPassDialog__Caller(0x5B01EF)` 向前扫描 `0xA0` 字节未找到 `ERROR_ID_BADPASSWORD`（`0x6F961A38`），返回 `0`，跳往 5 字节截断跳板 `56 57 8B FA 85 E9 <rel32>`，跳板指令流彻底失控，随后从受损栈中弹出 `EDI=[0x19EF98]=0x0F3400B0`、`ESI=[0x19EF9C]=game.dll+0x5B01EF`，`EIP` 落入 `0x00000001`。

---

## 3. 全版本逆向总表（全部 11 个 `game.dll` 版本）

### 3.1 `ConnectDialog` 虚表、`+0x24` 槽与 `DialogShow`（`GameBnetBadPassDialog__`）入口字节

| 版本 | `ConnectDialog` Hook RVA | `ConnectDialog` 虚表 RVA | `+0x24` 原函数 RVA | 调用约定 / `ret N` / 返回值 | `+0x24` 调用点 RVA（根渲染 / 子帧递归） | `DialogShow` (`BadPassDialog`) RVA | `DialogShow` 入口字节与真实长度 | 5 字节 Hook 是否截断指令 |
|---|---|---|---|---|---|---|---|---|
| `1.0.17.5988` | `0x247EA3` | `0x71CD28` | `0x00BFC0` | `__thiscall` / `ret 4` / `void`（无用） | `0x00BF50` / `0x00C236` | `0x203A40` | `55 8B EC 56 57`（5 字节） | 否 |
| `1.0.20.6048` | `0x247EA3` | `0x71DD28` | `0x00BFC0` | `__thiscall` / `ret 4` / `void`（无用） | `0x00BF50` / `0x00C236` | `0x203A40` | `55 8B EC 56 57`（5 字节） | 否 |
| `1.20.4.6074` | `0x247FC3` | `0x71DD28` | `0x00BFC0` | `__thiscall` / `ret 4` / `void`（无用） | `0x00BF50` / `0x00C236` | `0x203B50` | `55 8B EC 56 57`（5 字节） | 否 |
| `1.21.0.6263` | `0x24B123` | `0x71EDF8` | `0x00BFC0` | `__thiscall` / `ret 4` / `void`（无用） | `0x00BF50` / `0x00C236` | `0x206D10` | `55 8B EC 56 57`（5 字节） | 否 |
| `1.22.0.6328` | `0x56E061` | `0x950BFC` | `0x5ED6D0` | `__thiscall` / `ret 4` / `void`（无用） | `0x5EE6AE` / `0x5ED909` | `0x54D1F0` | `56 57 8B FA 85 FF`（**6 字节**） | **是（截断 `85 FF`）** |
| `1.23.0.6352` | `0x56FF51` | `0x964D3C` | `0x5EF350` | `__thiscall` / `ret 4` / `void`（无用） | `0x5F032E` / `0x5EF589` | `0x54EFA0` | `56 57 8B FA 85 FF`（**6 字节**） | **是（截断 `85 FF`）** |
| `1.24.1.6374` | `0x57E941` | `0x9752A4` | `0x5FDD40` | `__thiscall` / `ret 4` / `void`（无用） | `0x5FED1E` / `0x5FDF79` | `0x55D930` | `56 57 8B FA 85 FF`（**6 字节**） | **是（截断 `85 FF`）** |
| `1.24.4.6387` | `0x57E9C1` | `0x9752BC` | `0x5FDDF0` | `__thiscall` / `ret 4` / `void`（无用） | `0x5FEDCE` / `0x5FE029` | `0x55D9B0` | `56 57 8B FA 85 FF`（**6 字节**） | **是（截断 `85 FF`）** |
| `1.25.1.6397` | `0x57DAF1` | `0x963184` | `0x5FD420` | `__thiscall` / `ret 4` / `void`（无用） | `0x5FE3FE` / `0x5FD659` | `0x55CC80` | `56 57 8B FA 85 FF`（**6 字节**） | **是（截断 `85 FF`）** |
| `1.26.0.6401` | `0x57DD21` | `0x963184` | `0x5FD650` | `__thiscall` / `ret 4` / `void`（无用） | `0x5FE62E` / `0x5FD889` | `0x55CEB0` | `56 57 8B FA 85 FF`（**6 字节**） | **是（截断 `85 FF`）** |
| `1.27.0.52240` | `0x2A6482` | `0x9837E0` | `0x099210` | `__thiscall` / `ret 4` / `void`（无用） | `0x09BF29` / `0x09947A` | `0x29E8F0` | `55 8B EC 56 57`（5 字节） | 否 |

**`+0x24` 原函数行为说明**：
- 入口检查 `[this + 0xB0]` 的标志位（`test al, 3; je ...; test al, 0x20; jne epilogue`），若已隐藏或无需重绘则直接跳到出口 `ret 4`。
- 否则计算裁剪矩形、递归遍历子帧链表（`[this + 0x1C]`）调用每个子帧的 `[child->vtable + 0x24](renderCtx)`，最后置位 `[this + 0xB0] |= 0x20` 并调用 `[this->vtable + 0x78]()`，出口 `ret 4`（无返回值）。
- **连接成功路径**：`ConnectDialog` 渲染被 `ret4` 跳过，战网连接成功后游戏销毁 `ConnectDialog` 并进入 `BattleNetMain`（进度 150），全程不调用 `DialogShow`。
- **连接失败路径**：`0x5AFE60` 先关闭 `ConnectDialog`，再调用 `DialogShow`（`0x55CEB0`，创建/显示 `"DialogWar3"` 弹窗）。此路径会穿过 `hookGameBnetBadPassDialog__`，在 `1.22`–`1.26` 上触发 5 字节截断跳板崩溃。

---

## 4. 另外 4 个 `ret4` 界面的风险评估（全部 11 版本核验）

已对全部 11 个版本提取以下 5 个虚表（对应 4 个阶段界面）的 `+0x24` 槽：

| 版本 | `BattleNetMain` (150) 虚表 | `BattleNetChat1` (175) 虚表 | `BattleNetChat2` (175) 虚表 | `BattleNetJoin` (210) 虚表 | `BattleNetRoom` (245) 虚表 | `+0x24` 原函数是否与 `ConnectDialog` 同一函数 |
|---|---|---|---|---|---|---|
| `1.0.17.5988` | `0x71B5E8` | `0x71AA98` | `0x71A838` | `0x71B230` | `0x71BF88` | 是（`0x00BFC0`） |
| `1.0.20.6048` | `0x71C5E8` | `0x71BA98` | `0x71B838` | `0x71C230` | `0x71CF88` | 是（`0x00BFC0`） |
| `1.20.4.6074` | `0x71C5E8` | `0x71BA98` | `0x71B838` | `0x71C230` | `0x71CF88` | 是（`0x00BFC0`） |
| `1.21.0.6263` | `0x71D6B8` | `0x71CB68` | `0x71C908` | `0x71D300` | `0x71E058` | 是（`0x00BFC0`） |
| `1.22.0.6328` | `0x94F14C` | `0x94E214` | `0x951CC4` | `0x94ED94` | `0x94FF74` | 是（`0x5ED6D0`） |
| `1.23.0.6352` | `0x96328C` | `0x962354` | `0x965B3C` | `0x962ED4` | `0x9640B4` | 是（`0x5EF350`） |
| `1.24.1.6374` | `0x9737F4` | `0x9728BC` | `0x9760A4` | `0x97343C` | `0x97461C` | 是（`0x5FDD40`） |
| `1.24.4.6387` | `0x97380C` | `0x9728D4` | `0x9760BC` | `0x973454` | `0x974634` | 是（`0x5FDDF0`） |
| `1.25.1.6397` | `0x9616D4` | `0x96079C` | `0x96424C` | `0x96131C` | `0x9624FC` | 是（`0x5FD420`） |
| `1.26.0.6401` | `0x9616D4` | `0x96079C` | `0x96424C` | `0x96131C` | `0x9624FC` | 是（`0x5FD650`） |
| `1.27.0.52240` | `0x9809E4` | `0x97D1A0` | `0x97E340` | `0x98023C` | `0x982F7C` | 是（`0x099210`） |

**结论**：
- **ABI / 崩溃风险：全部安全**。4 个界面（5 个虚表）在全部 11 个版本均继承同一个 `CLayoutFrame` `+0x24` 方法（`void __thiscall (void *)`, `ret 4`, 返回值无用），`ret4` 不会造成栈失衡或 `EAX` 误用崩溃。
- **可见性风险（仅影响交互体验，非崩溃）**：若流水线卡在 150 / 175 / 210 / 245，对应界面被 `ret4` 隐藏且看门狗目前仅还原 `ConnectDialog`；另注 `war3hook_ui.cpp:4555` 遗漏 `g_gameBattleNetChatVtable2Patched = true`。按任务约束本批不改这 4 个界面，留待后续决定。

---

## 5. 修复策略（根因修复 + 方案 B 联动）

1. **修复 `hookGameBnetBadPassDialog__()` 字节截断（根因）**：
   - `g_currentBytesForCallGameBnetBadPassDialog__` / `g_originalBytesForCallGameBnetBadPassDialog__` 扩为 6 字节，增加 `g_reviseSizeForGameBnetBadPassDialog__`。
   - 安装时检查入口首字节：`0x56`（`1.22`–`1.26`）按 **6 字节**安装（`rva + 6`，完整覆盖 `56 57 8B FA 85 FF`）；`0x55`（`1.0.17`–`1.21`、`1.27`）按 **5 字节**安装（`rva + 5`，完整覆盖 `55 8B EC 56 57`）。
2. **方案 B 联动（在 `doSomeThingsBeforeCallGameBnetBadPassDialog__` 中立即还原并上报错误）**：
   - 当非 `ERROR_ID_BADPASSWORD` 的战网错误弹窗出现且 `g_gameConnectDialogVtablePatched == true`（处于静默登录连接阶段）时：
     - 立即调用 `modifyGameConnectDialogVtableRenderAddress(false)` 还原连接弹窗虚表；
     - 新增 `LSC_ERR_BATTLENET_CONNECT_FAILED = 439`（`shared/SharedMemory.h` + `NetworkManager.cpp` 文案 `"连接战网服务器失败"`），调用 `sendLaunchProgress(120, LSC_ERR_BATTLENET_CONNECT_FAILED, true)` 立即通知 Launcher 并解除 15s 看门狗；
     - 放行原 `DialogShow` 让玩家直接看到真实的 `"DialogWar3"` 连接失败弹窗。
   - **连接成功流程**：不会触发 `DialogShow`，进度序列 `100 → 105 → 120 → ... → 250` 保持完全不变。
