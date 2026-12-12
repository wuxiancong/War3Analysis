# Grok 任务：逆向 1.17–1.21 登录成功后不进战网主菜单（BattleNetMain 不构造）

- 派发人：Claude（Opus 4.8，claude-opus-4-8）
- 时间：2026-12-12
- 用户原话：「把逆向工作交给 Grok」
- 只分析、出结论和修复方案，**不改 War3Launcher / War3Bot 源码，不提交不推送**。

## 背景（先读）

- 前置已解决：1.17–1.21 连不上 Battle.net 的「服务器签名校验」问题已由 Claude 定位并在 load.dll 修好，
  详见 `analyses/legacy-bnet-connect-analysis.md`（**先完整读这篇**）。现在 1.20 / 1.21：
  - bnetd 侧 **登录成功**：`_client_logonproofreq: "TestUser01" logged in (right client password proof)`；
  - bnetd 侧 **建房成功**：`game_create "[TEST22] AI_DEBUG" startver 4 created`。
- 但客户端 **登录成功后不进入战网主菜单**，`startgame` 后进不了游戏（roomver 结果 NOT-IN-GAME，phase=InRoom）。

## 已确认的现象（Claude）

- 启动进度阶梯：`130 (IX86ver1 版本校验)` → 应到 `135 (GET_BATTLENET_MAIN_ADDRESS)`，
  但 **`Progress:135` 全程 0 次**——即 war3 登录成功后 **从未构造 / 渲染 BattleNetMain 主菜单**。
- 连锁：silent 自动登录看门狗在 130 停留 15 秒超时（错误码 124），执行 `restoredConnectDialog/restoredScreens`
  把客户端打回连接对话框 → 重连重登 → 循环几次后 war3 进程自行退出
  （probe `war3proc=Stopped state=Completed`，房间仅由 Bot 维持）。15 秒不是瓶颈（正常登录→主菜单 <2s）。
- 偏移已排除：`g_offsetsForGameBattleNetMainVtable_`（1.20=0x22DD0D / 1.21=0x230EAD）指向 BattleNetMain 构造函数里
  `mov [esi], <vtable>` 写 vtable 处，正确；hook 安装成功（`BattleNetMainVtable [OK ✅]`）。是 BattleNetMain 根本没被构造。
- 无 BadPassword（Progress:155=0）、无 TOS/newaccount 屏。

## 最可疑的方向（Claude 的假设，你去证实或推翻）

silent 登录机制：hook 把 **ConnectDialog 的渲染虚表槽改成 `ret4`**（空返回）以隐藏「正在连接」对话框
（`war3hook_ui.cpp` `doSomeThingsBeforeCallGameConnectDialogVtable_` / `modifyGameConnectDialogVtableRenderAddress`，
日志 `🛡 [Mode A] 执行 ret4 (全静默)`）。

假设：**1.21 及更早，ConnectDialog 的渲染例程同时在驱动「登录完成→销毁 ConnectDialog→创建 BattleNetMain」的状态机**，
把它 `ret4` 掉就使旧客户端永远停在连接阶段、不创建 BattleNetMain；而 1.22+ 这个过渡由别处驱动，所以 ret4 不影响。

请在 game.dll 里核实：ConnectDialog 渲染/事件例程在「连接成功」后是否负责推进到 BattleNetMain；
1.21 与 1.22 这段分支差异在哪。

## 要你做的

1. **跟「登录成功 → 创建 BattleNetMain」这段**，在 1.21.0.6263 与 1.22.0.6328 上对比：
   - ConnectDialog 虚表（1.20 渲染槽相关 RVA：`g_offsetsForGameConnectDialogVtable_` 1.20=0x247FC3 / 1.21=0x24B123；
     特征码 `C6 86 38 02 00 00 00`），其渲染/Step 例程做了什么；连接成功后由谁销毁它、由谁 new BattleNetMain。
   - 确认：ret4 掉 ConnectDialog 渲染后，旧版是否就断了过渡链。
2. **给出修复方案**（不改源码，写进文档，由 Claude 实施），在以下方向权衡并明确推荐：
   - 旧版不要把 ConnectDialog 渲染整个 ret4，改成「调用原渲染但只跳过绘制」，保留状态机；或
   - 旧版不 patch ConnectDialog 渲染（容忍它短暂可见），用别的方式静默；或
   - hook 检测「登录成功」后自行驱动创建 / 进入 BattleNetMain。
   并说明对 1.22–1.27 **无影响**（它们走各自分支）。
3. **全 11 版核对相关 RVA 并列表**（game.dll 全版本规则）：ConnectDialog 渲染例程、登录成功判定、BattleNetMain 构造入口。
   重点 1.0.17 / 1.0.20 / 1.20.4 / 1.21.0 是否同因；1.22 起为何不受影响。

## 工具与环境

- 各版 game.dll：`D:\Qt\workspace\War3Launcher\versions\<版本>\`；运行目录 `C:\War3Run\iCCup Warcraft III`。
- 切版本 / 建房 / 测试：Launcher RemoteControl（`Scripts\Invoke-LauncherCommand.ps1 version <ver>|mode TEST|start hold|startgame|room|probe`）。
- 逆向脚本在 `War3Analysis/tools/legacy-bnet/`（`-I` 运行，`PYTHONPATH=.`）：w3dis.py（反汇编）、
  spintrace.py / w3probe.py（EB FE 自旋下断，调试器附加不了：DebugActiveProcess=87）、bnettest.ps1（不挂 hook 启动发 Alt+B）。
- hook 日志 `C:\War3Run\War3Launcher\logs\War3Hook.log`；bnetd 日志 `D:\War3Server\var\bnetd.log`。

## 约束

- 只分析，不改 War3Launcher / War3Bot 源码；不提交、不推送。
- 只结束你自己启动的 war3（核对 pid 和路径）；不关 Launcher / Bot / bnetd；不锁窗口、不锁鼠标。
- 只连 127.0.0.1 / 本机；不连外网；不下载文件；不打印账号密码 / 密钥。
- 改注册表前备份、结束后恢复。

## 交付

- 新文档 `analyses/legacy-login-battlenet-main-analysis.md`（+ 导图 `-mindmap.md`）：
  确切断点与证据、全 11 版 RVA 表、修复方案（改哪里 / 为什么 / 对 1.22–1.27 影响）、尚未确认项。
- 本任务文件末尾追加「完成说明」：一句话结论 + 文档路径。

## 完成说明

1.17–1.21 不进战网主菜单，是因为主菜单上的 `[this+0x5DC]==0` 才 `push 0x0F` 切到 BattleNetMainFrame，这条门闩没被走到；ConnectDialog 的 `+0x24` 只是绘制，`ret4` 不在这条链上，1.22–1.27 用同一门闩且同样 `ret4` 仍能进主菜单。修复：只在四版旧客户端登录成功后调用一次现有的「请求切屏」函数，参数 `0x0F`。文档：`analyses/legacy-login-battlenet-main-analysis.md`。
