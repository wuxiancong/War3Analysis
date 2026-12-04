# 退出 war3 崩溃：静默模式拦截过的主菜单子树在 MasterCleanup 里被递归注销，帧名节点为空读 [null+8]

| 项 | 内容 |
| :--- | :--- |
| **分析模型** | Claude Opus 5.5 |
| **分析目的** | 用户 2026-12-03 22:02 在大厅正常退出 war3 后崩溃（`crash_20261203_220201_435.dmp`），找出原因并修复 |
| **命名方式** | `war3-exit-crash-mainmenu-stale-subtree` |
| **分析时间** | 2026-12-03 |
| **验证状态** | dump 栈 + 寄存器 + `War3Hook.log` 时间线 + dumpbin 反汇编（`War3Launcher/versions` 全部 11 个 `game.dll`）。修复已编译并同步到 `C:\War3Run`，实机退出复测见文末 |
| **结论** | 静默模式下，hook 在 21:48:21 拦截过一次主菜单注销（引用计数 16→17，跳过 `Unregister`），主菜单子树留在根帧树里，但子帧的帧名注册之后已失效。退出时 `MasterCleanupProcess` 遍历根帧、递归调用每个帧的 `vfunc+0xD8`，进入这棵子树。某个深层子帧的 `[+0x160]` 帧名仍非空，但帧名表里已找不到它的节点，查找返回 NULL，unlink 时读 `[NULL+8]`。与 hook 卸载时机有关：hook 先卸掉了 `MainMenuUIUnregister` 钩子；而 `destroyMainMenuFrame()` 只看「当前」`silentMode`，Launcher 早已把它同步成 false，所以也没做任何处理 |

## 1. 现场

- `game.dll` 1.26.0.6401，基址 `0x6F000000`，异常 `0xC0000005` 读 `0x00000008`，EIP `game.dll+0x5F83F5`（`cmp dword ptr [edi+8],0`，`edi=0`），主线程。
- 其它线程都是 hook.dll / Storm / 系统线程在等待，栈顶没有 hook.dll 代码。
- 栈（栈扫描 + 保存的 esi）：

| 深度 | 返回地址 | 帧（保存的 esi） |
| :--- | :--- | :--- |
| `MasterCleanupProcess` | `+0x7A6F`（`0x7A50` 内第 4 个 call） | |
| 根帧遍历 `0x601160` | `+0x60118D`（`vfunc+0xD8(1)`） | 根帧 `0x0F6200B0` |
| 1 | `+0x60691D` / `+0x6016EA` / `+0x5FF8BF` | **主菜单 `0x0FCA00B0`**（就是 21:48:19 构造、21:48:21 被拦截的那个） |
| 2 | 同上 | `0x0FE90088` |
| 3 | 同上 | `0x101B00B8` |
| 4 | `+0x60692E` → `+0x5FA7C6` | 崩溃帧：帧名注销 |

- `War3Hook.log`：
  - `21:48:19.939 [MainMenu] 构造: 主菜单指针已更新 [0x0FCA00B0]`
  - `21:48:21.372 🛡 [SilentMode] 拦截 MainMenu 销毁。引用计数: 16 -> 17`
  - 21:48:30 之后不再出现「静默模式触发」：Launcher QML（`LoginComponent.qml` / `MatchComponent.qml` 的 `GlobalConfig.setSilentMode(false)`）关掉了静默，`IpcManager` 把 `silentMode=false` 同步进共享内存。
  - `22:02:00.840 线程停止信号已发送`：`doSomeThingsBeforeCallGameMasterCleanupProcess` 里 `destroyMainMenuFrame()` 先执行，但因 `!isSilentMode()` 直接 return（连无条件的「🏁 流程结束」都没写）。
  - `22:02:01.059~.063` 卸载全部钩子（含 `Game: MainMenuUIUnregister`）。
  - `22:02:01.435` dump。

## 2. 1.26 反汇编

- `0x606910`（帧 `vfunc+0xD8` 的注销/销毁体，`__thiscall`，1 参）：
  - `0x606918 call 0x601520`（hook 安装点 `g_offsetsForGameMainMenuUIUnregister[0]`，返回 `0x60691D`）
  - `0x60691D mov edx,[esi+0x164]` / `mov ecx,[esi+0x160]` / `call 0x5FA790`：按帧名注销
  - `0x60692E` 若 `[esi+0x160]` 非空则 Storm 释放，`0x60694A mov [esi+0x160],0`
- `0x601520`（Unregister）：清焦点 / 捕获等全局指针（`0x6FACE66C..678`），调 `vfunc+0x6C/+0x10`，最后 `0x6016E5 call 0x5FF890`
- `0x5FF890`：遍历子帧链表（`[this+0x1C]` 头），对每个子帧 `vfunc+0xD8(0)` → 递归
- `0x5FA790`：`ecx`=帧名，`edx`=`[+0x164]`；`0x5FA630` 在帧名哈希表 `0x6FACE608` 找桶 → `esi=bucket+0x18` → `0x5F9260` 按帧指针找节点 → `0x5F83F0(node)` unlink。**节点不存在时 `0x5F9260` 返回 NULL，`0x5F83F0` 不判空，`cmp [edi+8],0` 读 `[NULL+8]`**
- hook 静默拦截路径（`jumpWhenCallGameMainMenuUIUnregister` 返回 1）：跳过 `0x601520`（即不递归子帧），直接回 `0x60691D` 注销主菜单自己的帧名并清 `+0x160`。主菜单本身安全，但**子帧既没注销也没销毁**，留在帧树里。

## 3. 全版本 RVA（基址均为 `0x6F000000`）

| 版本 | MasterCleanup | 根帧遍历 | Unregister 调用点 → 返回 | Unregister | 子帧递归 | 帧名注销 | 找节点 | unlink（读 [node+8]） |
| :--- | ---: | ---: | :--- | ---: | ---: | ---: | ---: | :--- |
| 1.0.17.5988 | `006720` | `00DDA0` | `01F87A` → `01F87F` | `00E210` | `00E3A0` | `011190` | 内联 | 内联 `01126C xor esi,esi` → **`01126E mov eax,[esi+8]`** |
| 1.0.20.6048 | `006720` | `00DDA0` | `01F87A` → `01F87F` | `00E210` | `00E3A0` | `011190` | 内联 | 内联 **`01126E`** |
| 1.20.4.6074 | `006720` | `00DDA0` | `01F87A` → `01F87F` | `00E210` | `00E3A0` | `011190` | 内联 | 内联 **`01126E`** |
| 1.21.0.6263 | `006720` | `00DDA0` | `01F87A` → `01F87F` | `00E210` | `00E3A0` | `011190` | 内联 | 内联 **`01126E`** |
| 1.22.0.6328 | `007A50` | `5F11E0` | `5F6998` → `5F699D` | `5F15A0` | `5EF910` | `5EA810` | `5E92E0` | `5E8470`（`+5` 读） |
| 1.23.0.6352 | `007A50` | `5F2E60` | `5F8618` → `5F861D` | `5F3220` | `5F1590` | `5EC490` | `5EAF60` | `5EA0F0` |
| 1.24.1.6374 | `007A50` | `601850` | `607008` → `60700D` | `601C10` | `5FFF80` | `5FAE80` | `5F9950` | `5F8AE0` |
| 1.24.4.6387 | `007A50` | `601900` | `6070B8` → `6070BD` | `601CC0` | `600030` | `5FAF30` | `5F9A00` | `5F8B90` |
| 1.25.1.6397 | `007A50` | `600F30` | `6066E8` → `6066ED` | `6012F0` | `5FF660` | `5FA560` | `5F9030` | `5F81C0` |
| **1.26.0.6401** | `007A50` | `601160` | `606918` → `60691D` | `601520` | `5FF890` | `5FA790` | `5F9260` | **`5F83F0`（崩溃 `5F83F5`）** |
| 1.27.0.52240 | `027700` | `09D4D0` | `0A1879` → `0A187E` | `098F50` | `0991A0` | `09EF60` | `0A01D0` | `0A08A0`（`+7 cmp [esi+8],0`） |

- 全部版本帧名都在 `[frame+0x160]`、`[frame+0x164]`；子帧递归都在 Unregister 末尾（`test [esi+0xB0],10h` 之后）。
- 所有版本「找不到节点」时都会读 `[NULL+8]`：1.22~1.27 是独立 unlink 函数不判空，1.0.17~1.21 是内联 `xor esi,esi` 后直接 `mov eax,[esi+8]`。**这个崩溃与版本无关**，只要拦截过主菜单、退出时又让 game.dll 递归注销这棵子树就会触发。

## 4. 修复（`War3Launcher/hooker`，未提交）

思路：拦截过的主菜单子树在退出时**继续拦截，不递归**（进程马上退出，泄漏无所谓）；不再依赖「当前」`silentMode`。

| 文件 | 改动 |
| :--- | :--- |
| `war3hook_offsets.cpp` / `war3hook_internal.h` | 新增 `std::atomic<bool> g_mainMenuDestroyIntercepted` |
| `war3hook_ui.cpp` `doSomeThingsBeforeCallGameMainMenuUIUnregister` | 静默拦截时置 `g_mainMenuDestroyIntercepted=true`；`g_isExiting && 拦截过` 时对 `g_mainMenu` 继续 `refcount++ / return 1`（日志 `🛡 [Exit] 退出时继续拦截 MainMenu 注销`） |
| `war3hook.cpp` `uninstallAllHooks` | `g_isExiting && 拦截过` 时保留 `MainMenuUIUnregister` 钩子（日志 `🛡 [Exit] 保留 MainMenuUIUnregister 钩子到进程退出`）。进程退出时 `TrampolineAllocator::uninitialize(true)` 只清列表不 `VirtualFree`，hook.dll 也不卸载，钩子代码一直有效 |
| `war3hook_engine.cpp` `destroyMainMenuFrame` | 拦截过就跳过（它走 `vfunc+0xD8` → hook PathDestroy → `0x601520` 也会递归进同一棵失效子树） |

`FreeLibrary` / 手动卸载（`g_isExiting=false`）照旧卸掉全部钩子，不受影响。

## 5. 待办 / 未覆盖

- 子帧帧名为何失效（谁在 21:48~22:02 之间删了这些节点：换界面 / 进游戏时帧名表清理，或同名帧重新注册）未逐一追，修复不依赖它。
- Launcher QML 21:40 崩溃（`Qt5Qml.dll+0x1CADFB`，`0xBBADBEEF`）是另一件事，未处理。
