# Grok 任务：逆向 War3 启动阶段所有可能弹出的对话框，给出静默进房时的统一拦截 / 自动确认方案（只分析、出结论和修复方案，不改源码）

- 派发人：Claude（Opus 5.5，claude-opus-5-5）
- 时间：2026-12-13
- 用户原话：「给Grok安排一个逆向任务，找出所有魔兽争霸3启动阶段可能会弹出的窗口，以防止静默阶段弹出窗口，导致自动进入房间被阻止，如果有窗口弹出就默认执行阻止弹出和确认或采取跳转以继续允许进入房间，我提供了类似的弹窗截图。」
- 截图：[grok-startup-popups-sound-init.webp](grok-startup-popups-sound-init.webp)。1.27.0.52240 主菜单弹出「不能初始化声音设备，声音将被取消。」+「确定」。这时静默流程（自动 Alt+B 进战网 → 登录 → 进房）卡在这个模态框上，房间进不去。

## 背景

- **静默模式**：Launcher 启动 war3 并注入 `hook.dll` 后，hook 拦截主菜单 UI，自动进战网、登录、进房，玩家看不到中间界面。入口和判断见 `War3Launcher/hooker/war3hook_ipc.cpp`（搜「静默模式」，约 1689–1712 行），主菜单拦截见 `war3hook_engine.cpp`（搜「静默模式拦截过主菜单」）。
- **已有的单点拦截，先读，别重做**：
  - `analyses/warcraft-iii-battlenet-badpassword-dialog.md`：`ERROR_ID_BADPASSWORD` 通过字符串表键解析后交给通用 Glue `DialogShow` 显示；hook 用 `GameBnetBadPassDialog__`（`war3hook_lobby.cpp` 约 964 行起）拦截 `DialogShow`，看调用栈前方是不是 `mov ecx, &"ERROR_ID_BADPASSWORD"` 来决定吞不吞。特征码见 `war3hook_offsets.cpp` 约 2290 行。
  - `analyses/connect-dialog-ret4-crash.md`：连接弹窗（`ConnectDialog` 虚表 `+0x24` 槽）和另外 4 个 `ret4` 界面在全部 11 个版本的 RVA，**以及空渲染 `ret4` 会崩溃的教训**。拦截方式必须遵守那里的调用约定结论。
  - `analyses/hook-old-version-room-join-analysis.md`：旧版本进房链路。
- 截图里的弹窗**发生在主菜单阶段，在战网登录之前**，很可能不走 `ERROR_ID_BADPASSWORD` 那条 Glue 路径。声音初始化失败可能由 `game.dll` 的声音子系统（Miles / `SND` 相关）在启动时发出，用的可能是另一个字符串键。先查清是哪条路径。

## 要做的

1. **全量清单**：在 `game.dll`（及必要时 `war3.exe`、`Storm.dll`）里找出从进程启动到「进入房间」之间可能弹出的所有对话框 / 模态框，按阶段分组：
   - A. 进程启动 / 引擎初始化（声音设备、显卡 / D3D / OpenGL、分辨率、CD-Key / 安装路径、MPQ 缺失或损坏、版本校验、权限、注册表）；
   - B. 主菜单（截图这类 Glue 提示框、首次运行提示、补丁 / 更新提示等）；
   - C. 战网连接 / 登录（连接失败、无效服务器、版本检查失败、账号不存在、密码错误（已拦）、CD-Key 被占用、邮箱绑定（已拦）、服务条款 / 公告 / MOTD、频道进入失败）；
   - D. 进房（房间已满、找不到房间、房间密码错误、版本或地图不匹配、地图下载提示、被踢等）。
   每一项给出：字符串表键（如 `ERROR_ID_xxx`，查 `war3.mpq` / `war3x.mpq` / `war3patch.mpq` 里的 `UI\FrameDef\GlobalStrings.fdf` 或同类文件，中文与英文文案都列出来）、是 Glue `DialogShow` 还是原生 `MessageBox` / 其他窗口、谁调用它、按钮有几个以及各自后果（继续 / 退出 / 回上一页）、在静默进房时会不会真的出现。
2. **截图这一项要钉死**：「不能初始化声音设备，声音将被取消。」的字符串键、触发条件（没有声卡、设备被独占、远程桌面等）、调用链、点「确定」后游戏做什么（禁用声音后继续？）。确认它能不能用 `-nosound` 之类的启动参数或注册表项（`HKCU\Software\Blizzard Entertainment\Warcraft III` 下的 `Sound` 相关值）从源头避免，并在本机核实参数名和值。
3. **统一拦截方案**：评估能不能在通用入口（`DialogShow` 或下面的 Glue 弹窗创建函数）上按「白名单字符串键 → 动作」一次处理所有项，而不是每个弹窗写一个钩子：
   - 动作分三类：**吞掉并当作点了确定**（如声音失败：继续无声运行）、**吞掉并跳转**（如可重试的连接失败 → 回到上一步重试，或上报 Launcher）、**不能吞，必须上报 Launcher 让玩家知道**（如版本不匹配、MPQ 损坏、账号封禁）。给每一项建议归类和理由。
   - 吞掉后游戏状态要和点了按钮一样，说清楚按钮回调怎么等效触发（直接调用回调、发 UI 事件，或返回什么值），别只是不显示，否则游戏会卡在等待模态框关闭。
   - 非静默模式（玩家自己操作、录像模式 `-loadfile`）必须照常弹，写明怎么区分。
4. **全版本 RVA**：按 `.agents/rules/war3-gamedll-all-versions.md`，通用入口和每个需要单独处理的调用点，列出 `War3Launcher\versions` 下**全部 11 个版本**的 RVA（1.0.17.5988、1.0.20.6048、1.20.4.6074、1.21.0.6263、1.22.0.6328、1.23.0.6352、1.24.1.6374、1.24.4.6387、1.25.1.6397、1.26.0.6401、1.27.0.52240）以及推荐的特征码。某个版本找不到就写明，不要用别的版本的值顶替。
5. **复现方法**：每类至少给一种能在本机人为触发的方法（例如禁用默认音频设备、改注册表网关为无效地址），供 Claude 实机验证。只写方法，**不要自己去改系统设置**。

## 输出

- `D:\Qt\workspace\War3Analysis\analyses\war3-startup-popup-dialogs.md`：正文（清单总表、截图那一项的详细链路、统一拦截方案、全版本 RVA 表、复现方法）。
- `D:\Qt\workspace\War3Analysis\analyses\war3-startup-popup-dialogs-mindmap.md`：思维导图。
- 文档头注明 模型 / 目的 / 命名（hook 命名沿用 `GameBnetBadPassDialog__` 这种等长风格，并给出建议名）/ 时间。
- 做完在本文件末尾「完成说明」写「已完成 + 文件名」，并列出没有核实的地方。

## 不要做的（红线）

- **不改任何源码**，不编译，不复制 `hook.dll` / `load.dll` / exe 到 `C:\War3Run`。
- **不启动 / 关闭 war3、War3Launcher、War3Bot、bnetd**，不连 RemoteControl 6120 / 6116。同一台机器同时只能有一个实机测试，Claude 可能正在跑。需要动态调试的地方写成待验证点，交给 Claude。
- 不改系统设置（音频设备、显卡、注册表）。只读注册表可以；确实要改的，写进复现方法。
- `War3Launcher/hooker/war3hook_ui.cpp`、`war3hook_lobby.cpp` 有另一会话的未提交修改，只读。
- 结论先区分「静态看到的」和「推测的」，不确定的地方标出来。

## 完成说明

已完成。正文 `War3Analysis/analyses/war3-startup-popup-dialogs.md`，导图 `War3Analysis/analyses/war3-startup-popup-dialogs-mindmap.md`。

截图是 Glue `DialogShow`，键推测为 `SOUND_BASESERVICES_FAILED`（中文 MPQ 未解，未做字节对应）。11 个版本的 `DialogShow` RVA 和三条声音键的 `mov ecx` 都列了。没有 `-nosound`。本机 `Sound\nosoundwarn` 当前是 1，调用点不读它。方案是扩展现有 `GameBnetBadPassDialog__`，建议名 `GameStartupPopupFilter__`。未改源码，未编译，未启动进程，未改注册表和音频设备。

没有核实：截图中文与键的字节对应；两处声音调用点哪一处打出截图；`nosoundwarn` 的含义；除 1.20 与 1.27 外声音框返回值是否被读取；Yes/No 的按钮返回值；除声音和密码框外哪些键会在静默进房时真的弹出；`war3.exe` / `Storm.dll` 的其他 `MessageBox`；封禁专用键。复现步骤写在正文里，留给实机。
