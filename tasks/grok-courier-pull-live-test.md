# 任务：接手「小鸡独立拉野 -cpull」实机测试与改进（给 Grok）

**给**：Cursor Grok　**布置时间**：2026-11-29　**布置人**：Claude Opus 5.5　**工作目录**：`D:\Qt\workspace`
**用户原话**：「请把这个任务交给 Grok，并告诉它如何自动启动，应该注意什么？当前在测试什么？」
前情（用户 2026-11-28~29）：「编写小鸡拉野的程序……拉野成功率百分百，并且小鸡不会死亡的情况下，才加入辅助斧王打野项目」「巨魔野怪不要用小鸡拉野，巨魔会攻击小鸡致死」「把每个野点除了有巨魔的每个点位拉 3 波」「改成停留式再试」。

> **这次允许**：开游戏、连 RemoteControl 6120、改 `War3Launcher/hooker/war3hook_ai_courier_pull.inl`（和它的路线表 `war3hook_ai_courier_fly_routes.inl`）、编 hook、复制 hook.dll。
> Claude 交接后不再在这台机器上跑测试（同一台机器同时只能有一个实机测试）。

---

## 1. 目标与验收

- 地面小鸡（动物信使 75 血、移速 350、视野 350，**不带圣殿指环**）独立把近卫野点拉出封野盒，整分刷新 = 囤一波。
- 近卫 5 个野点 I5 / F5 / W5 / E5 / B5，**每个点囤到 3 波**（原有 1 波 + 拉成功 2 次）；有巨魔 / 有危险远程 / 有跑得和小鸡一样快的野怪的那一波跳过。
- **验收**：拉野成功率 100%（按真正出手的次数算，跳过单独统计）、**小鸡 0 死亡**。达不到就如实写清楚为什么、差在哪里。

## 2. 当前在测试什么（截至 2026-11-29 14:27）

命令 `-cpull tour`：I5 → F5 → W5 → E5 → B5 轮流，每点拉 3 次或成功 2 次就换下一个。代码 `War3Launcher/hooker/war3hook_ai_courier_pull.inl`（Gemini 写主体，Claude 改了轮拉 / 跳过 / 停留式）。

每个野点的流程：
1. **step 7 英雄侦察**（:01.5~:43）：英雄走到观察点（`kAiCPullWatch`）看清这一波 → 有巨魔 / 远程（萨特欺诈者 `nsat` 除外）/ 快怪 → 跳过这个野点（`aiCPullTourNext`）；安全就把看到的野怪存成 `heroSnap*`，英雄 :43 退到盒外安全点。
2. **step 1 出发**：小鸡在起点 P（离出生点 ~460，在索敌 300 外）等，用此刻可见的野怪或英雄这一分钟的侦察结果，挑「擦过距离」最接近 280（240~298）的路过线（`kAiCPullFlyLines`），按 :hitSec 倒推出发。
3. **step 2 停留式路过**：沿 P→E 直线走，到离最近野怪 ≤ 298 **或离出生点 ≤ 280** 且过了最近点时停住（hold），最多 2.5 s 等野怪发现小鸡；野怪一动（快照位置移动 > 45）就沿原方向往前走（不掉头）→ E → 出口 X。
4. **step 3/4**：出口外甩开追兵，整分后结算（目前只看「有没有拉到仇恨」）。

### 已有实测结论（务必先读，别重复踩坑）

| 结论 | 证据 |
|---|---|
| **夜晚 4:00~8:00、12:00~16:00 野怪睡觉，小鸡靠近叫不醒**，只能白天拉 | Gemini `analyses/dota-683d-courier-pull-safety.md` §5；实测夜里全部「睡觉跳过」 |
| 小鸡迎面走进去再掉头 → 转身 0.3s 被近战追上打死（熊怪 I5 75→32→死、黑暗巨魔 1s 75→18） | 2026-11-28/29 多局 |
| 小鸡自己侦察不行：视野 350 被树挡，走到离野怪 222 才看到 → 已在索敌圈里 | 2026-11-28 22:50 |
| **路过式（不停）拉不动**：擦过 ~230 时在索敌圈里只待 ~1.1s，石头人 3 次、狼 1 次都没反应 | 2026-11-29 tour：0/6 |
| **石头人 `n026`（F5/E5）路过 229 码完全不理小鸡** | 同上，F5 3 次 |
| **停留式第一次成功**：I5 萨特 1:54.7 拉到仇恨，2:00 多刷一波半人马，`units` 核实 I5 有 5 只；小鸡最低 63 血、0 死亡 | 2026-11-29 14:23 |
| 快怪（`n00S` `nwlg` `ncen` `npfl` `nbdk`，移速 350 = 小鸡）停留式拉到后跑不掉 → 已跳过 | `aiCPullFastCreep` |
| 远程名单以 Gemini 核对的 6.83d SLK 为准；两只豺狼刺客 `ngns` 一轮 ~54 伤害 | `dota-683d-courier-pull-safety.md` §3 |

### 已知问题（下一步要做的）

1. **I5 的路过线太短**（Gemini 写的 V 形线 P→E 只有 ~270 码）：14:23 那次小鸡最近只到离野怪 322，停留没触发，靠萨特在稍远处发现才拉到。需要更长、擦过距离 ~280 的线（离线脚本 `War3Analysis/artifacts/neutral-stack/fly_by.py` 能算可走直线 + 视线，可改参数重算；I5 / E5 / W5 树密，直线很难找）。
2. **结算只看「拉到仇恨」**（`case 4` 的 `ok = s.aggro`），没数整分后野点多了几只。要改成：整分后英雄 / 友方视野数野点只数 > 出手前 = 成功。
3. 石头人路过不追：停留式对石头人是否有效**还没测到**（F5 这几局刷的是萨特 / 狼）。
4. 英雄观察点（`kAiCPullWatch`）和盒外安全点、小鸡等待点是手写坐标，E5 / B5 的**没实测过**；英雄走不到、被树挡看不见时会一直「看不到野怪跳过」（2026-11-29 F5 实测两次走不到）。
5. 停留阶段被打（萨特欺诈者 / 漏网远程）的保护：现在挨打会继续往前走，没另外处理。

## 3. 怎么自动启动（照 `.agents/rules/ai-autostart.md`，下面是这几天踩出来的要点）

**每次开局前先查**（单独运行，别和别的输出拼一条）：
```powershell
Get-Process war3,War3Launcher,War3Bot,bnetd -EA SilentlyContinue | % { "$($_.Name) $($_.Id) $($_.StartTime)" }
Get-NetTCPConnection -State Listen -LocalPort 6112,6116,6120 -EA SilentlyContinue | % { "port $($_.LocalPort) pid=$($_.OwningProcess)" }
```

1. **bnetd + War3Bot**：`powershell -NoProfile -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Start-LocalServers.ps1`（WMI 启动，不挂在 shell 下；先等 6112，再起 Bot 等 6116，再等 10s 机器人空闲）。已在监听的不会重复开。
2. **War3Launcher（管理员）**：`powershell -NoProfile -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Start-War3LauncherAdmin-SoftGL.ps1`，**要用户点 UAC「是」**。
   - 2026-11-29 虚拟机重启后没有 3D 加速，Launcher 报「Failed to create OpenGL context」退出 → 这个脚本设了 `QT_OPENGL=software`（用目录里的 `opengl32sw.dll`），只对本次启动生效。
   - Launcher 是管理员进程，Agent 结束不了；要关请用户在任务管理器里关。
3. **开局 + 开测**（一条命令，后台跑）：
   ```bash
   cp /d/Qt/workspace/War3Launcher/build/Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release/hook.dll /c/War3Run/War3Launcher/hook.dll
   powershell -NoProfile -ExecutionPolicy Bypass -File D:/Qt/workspace/War3Launcher/scripts/axe_test_game.ps1 -Task -CloseRunning
   ```
   `axe_test_game.ps1`：建房 → 9 个电脑 → 开局 → 选斧王 → `-ai on` → `-task axe`（买出门装和小鸡）→ 核对出门金币；卡住会自己重开（最多 3 次，会结束 war3、重启 War3Bot）。成功后再用 RemoteControl 发：
   `say -task off` → `say -cpull tour`（或单点 `say -cpull F5`；`say -cpull hold` 英雄原地保持；`say -cpull off` 停；`say -cpull` 看状态）。
   RemoteControl 发命令：127.0.0.1:6120 一行一条（脚本里的 `Send-Ai`，或 `War3Launcher/scripts/ai_control.ps1`）。
4. **看结果**：`C:\War3Run\War3Launcher\logs\AiUnit.log` 里 `[拉野]` / `🐔` 开头的行（每次出发、停留、拉到仇恨、到出口、结算、跳过原因）。`units` 命令把英雄 1200 内单位写进 AiUnit.log（核实野点只数用）。
5. **编译**（只改 .inl 要 touch .cpp，否则 ninja 不重编）：
   ```powershell
   (Get-Item D:\Qt\workspace\War3Launcher\hooker\war3hook_ai.cpp).LastWriteTime = Get-Date
   cmd /c "chcp 65001 >nul && D:\Qt\workspace\War3Launcher\scripts\build_hook.cmd"
   ```
   两个退出码（build / check）都是 0 才能用。war3 运行时 hook.dll 被锁，复制前先关测试局。

## 4. 注意（红线和这几天的坑）

- **测试局禁止玩家接管，且不锁窗口、不锁鼠标**（2026-11-30）：AI 保持全程控制。不要在 war3 窗口右键或点地；日志出现 `玩家接管` 的局作废重开，不把英雄交给真人，也不记成绩。不要锁定 war3 窗口，不要锁定鼠标。窗口保持解锁，鼠标保持解锁，玩家可以自由操作鼠标和窗口。
- **启动进度卡 84%** → 先按 `ai-autostart.md`「常见失败」逐项查：`C:\War3Run\War3Launcher\DebugConfig.ini` 应 ~7.5 KB 以上（2026-11-29 被截断成 341 字节，只剩 `[AiControl]`；已用 D: 编译目录那份补全，截断版备份在 Claude 草稿目录）；`[AiControl] Host=` 是本机 IPv4（现在 `172.16.0.4`）；`CustomServerIp`、`GameConfig.ini custom_ip`、两份 `war3bot.ini control_addr` 一致。改 Launcher 的 ini 要先关 Launcher。
- **读图卡在 27% / 6% / 84%**：`axe_test_game.ps1` 会自动重开（2026-11-29 第 2 次就进去了）；连续 3 次失败再查 Bot 是否「在线 11/11」（`C:\War3Run\War3Bot\logs\war3bot.log` 的「机器人概览」）。
- **War3Bot 刚启动很慢**：2026-11-29 实测启动后 ~3 分钟才监听 6116、日志只有一行，不是卡死，别急着杀。
- **虚拟机时钟会跳**（2026-11-29 从 11/30 05:xx 跳回 11/29 13:xx）：日志时间戳可能乱，按游戏钟（日志里的 `m:ss`）看。
- **不要关用户在用的东西**；只结束自己开的测试局 war3。不要改 `AutoStart=true`。
- **不要自动 commit / push**。当前 hooker 下的改动都没提交。
- 不要改 `war3hook_ai_axe_jungle.inl`（斧王主线，`-cpull` 在 `-task axe` 运行时会拒绝启动）。
- 地图数据核对（远程名单、移速、索敌）见 Gemini `analyses/dota-683d-courier-pull-safety.md`；但它说「F5 石头人最适合小鸡」与实测不符（石头人路过不追），以实测为准。

## 5. 输出

- 每轮改动后跑一局 `-cpull tour`，记录：每个野点每次的「刷的怪 / 跳过原因 / 是否停留 / 是否拉到 / 整分后只数 / 小鸡最低血」。
- 结论写到 `War3Analysis/analyses/dota-683d-courier-pull-live-test.md` + `-mindmap.md`（注明模型 / 目的 / 命名 / 时间 / 验证状态，规则 `.agents/rules/war3-analysis-save.md`）。
- 做完在本文件末尾写「已完成 + 文件名」，以及「是否达到 100% 成功 / 0 死亡」。
