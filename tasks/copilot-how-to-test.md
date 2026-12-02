# 给 VSCode Copilot：怎么启动测试局、怎么下命令、怎么看结果（一步一步）

- 写给：VSCode Copilot　**写的人**：Claude Opus 5.5　**时间**：2026-12-01
- 用户原话：「详细告诉 VSCode Copilot 如何启动进行测试，它现在连如何输入命令都不知道。」
- 机器：Win10 虚拟机，工作区 `D:\Qt\workspace`（D: 是慢速 U 盘，只放源码 / 编译），运行目录 `C:\War3Run`。
- 总规则：`.agents/rules/ai-autostart.md`（本文是它的操作版）。卡 84% 看 `copilot-launch-stuck-84.md`。

---

## 0. 先认清三个程序和三个端口

| 程序 | 路径 | 端口 | 谁启动 |
|---|---|---|---|
| bnetd（战网服务器） | `D:\War3Server\bnetd.exe` | 6112 | 第 1 步脚本 |
| War3Bot（开房的机器人） | `C:\War3Run\War3Bot\War3Bot.exe` | 6116 | 第 1 步脚本 |
| War3Launcher（启动器，管理员） | `C:\War3Run\War3Launcher\War3Launcher.exe` | RemoteControl 6120 | 第 2 步脚本，**要用户点 UAC「是」** |
| war3.exe（游戏） | `C:\War3Run\iCCup Warcraft III\war3.exe` | — | Launcher 开局时自己拉起 |

所有命令都在 **PowerShell** 里运行（VSCode 终端选 PowerShell）。下面每个代码块都是**一条完整命令**，原样复制执行。

---

## 1. 每次开始前：查谁在运行（单独运行这两条，不要和别的拼在一起）

```powershell
Get-Process war3,War3Launcher,War3Bot,bnetd -EA SilentlyContinue | ForEach-Object { "$($_.Name) pid=$($_.Id) start=$($_.StartTime)" }
```

```powershell
Get-NetTCPConnection -State Listen -LocalPort 6112,6116,6120 -EA SilentlyContinue | ForEach-Object { "port $($_.LocalPort) pid=$($_.OwningProcess)" }
```

- 已经有 war3 在跑：**先问用户**是不是别的智能体（Claude / Gemini / Grok）在测。同一台机器同时只能有一个测试。
- 6112 / 6116 / 6120 都在：直接跳到第 3 步。

## 2. 启动服务器和启动器（只在端口不在时做）

**2.1 bnetd + War3Bot**（脚本会按顺序等：先 6112，再起 Bot 等 6116，再等 10 秒机器人空闲；已在跑的不会重复开）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Start-LocalServers.ps1
```

看到最后一行 `ready: 6112 + 6116 (bots idle; rooms may be created now)` 才算好。bnetd 第一次启动要 1~2 分钟。

**2.2 War3Launcher（管理员）**：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File D:\Qt\workspace\Scripts\Start-War3LauncherAdmin-SoftGL.ps1
```

- 会弹 UAC，**请用户点「是」**（Copilot 点不了）。
- 这个脚本设了 `QT_OPENGL=software`：虚拟机没有 3D 加速，不设会报「Failed to create OpenGL context」直接退出。
- 等 6120 开始监听（再跑一次第 1 步第二条命令看 `port 6120`）。
- Launcher 是管理员进程，Copilot 结束不了；要关请用户在任务管理器里结束。

## 3. 开一局测试（斧王打野，一条命令）

先把刚编好的 hook 复制到运行目录（**war3 没在运行时才能复制**，运行中文件被锁）：

```powershell
Copy-Item D:\Qt\workspace\War3Launcher\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\hook.dll C:\War3Run\War3Launcher\hook.dll -Force
```

然后开局：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File D:\Qt\workspace\War3Launcher\scripts\axe_test_game.ps1 -Task -CloseRunning -Tester Copilot
```

这条命令自动做完：建房 → 加 9 个电脑（满 10 人金钱才对）→ 开局 → 读图 → 选斧王 → `-ai on` → `-tester Copilot`（游戏左上 AI 图标旁显示「[测试人员] Copilot」）→ `-rec jungle` → `-task axe`（斧王打野开始）→ 核对出门装买齐。
- 最后一行 `OK 第 N 次启动成功` = 开局成功，斧王已经在自己打野。
- 卡住会自己重来（结束 war3、重启 War3Bot、等 15 秒），最多 3 次；3 次都失败看 `copilot-launch-stuck-84.md`。
- `-CloseRunning`：上一局测试 war3 还开着就先结束它（**只用于自己开的测试局**）。
- 这条命令要跑 2~5 分钟，在 VSCode 终端里等它结束即可。

## 4. 给游戏下命令（RemoteControl，127.0.0.1:6120，一行一条）

**方法 A（推荐）**：用现成脚本，每次一条：

```powershell
powershell -NoProfile -File D:\Qt\workspace\War3Launcher\scripts\ai_control.ps1 status
```

（`ai_control.ps1` 开头注释列了全部子命令：`status` `start` `stop` `heroes` `pick -- axe` `move -- "-1500" 1200` `bag` `items` …）

**方法 B**：在同一个 PowerShell 窗口里先定义一次函数，之后直接 `Send-Ai '…'`：

```powershell
function Send-Ai([string]$line) { $c = [Net.Sockets.TcpClient]::new('127.0.0.1', 6120); try { $s = $c.GetStream(); $s.ReadTimeout = 15000; $b = [Text.Encoding]::UTF8.GetBytes("$line`n"); $s.Write($b, 0, $b.Length); [IO.StreamReader]::new($s, [Text.Encoding]::UTF8).ReadLine() } finally { $c.Close() } }
```

```powershell
Send-Ai 'status'
```

**游戏里的聊天命令**一律用 `say` 包一层发（等于在游戏里打字回车）：

| 要做的事 | 发什么 |
|---|---|
| 打开 AI 托管（其他托管命令的前提） | `Send-Ai 'say -ai on'` |
| 显示测试者名字 | `Send-Ai 'say -tester Copilot'` |
| 斧王打野开始 / 停止 / 看状态 | `Send-Ai 'say -task axe'` / `Send-Ai 'say -task off'` / `Send-Ai 'say -task'` |
| 小鸡独立拉野（斧王任务要先 `-task off`） | `Send-Ai 'say -cpull tour'`（I5→F5→W5→E5→B5 各 3 波，有巨魔跳过）、`Send-Ai 'say -cpull F5'`、`Send-Ai 'say -cpull off'`、`Send-Ai 'say -cpull'`（状态） |
| 英雄原地保持（测试小鸡拉野时英雄站远处） | `Send-Ai 'say -cpull hold'` |
| 英雄周围单位写进日志（核实野点有几只怪） | `Send-Ai 'units'` |
| 英雄走到某点（负数坐标要加引号） | `Send-Ai 'move 1584 -5256'` |

RemoteControl 回 `OK …` 只代表命令发出去了，**有没有生效要看日志**（第 5 步）。

## 5. 看结果（日志都在 `C:\War3Run\War3Launcher\logs`，很大，只看尾部）

斧王打野关键事件（出鞋、10:00 金币、跳刀、排行）：

```powershell
Select-String -Path C:\War3Run\War3Launcher\logs\AiUnit.log -Pattern '\[任务\]' -Encoding UTF8 | Select-Object -Last 20
```

打野过程（清野、拉野、换区、回血）：

```powershell
Select-String -Path C:\War3Run\War3Launcher\logs\AiUnit.log -Pattern '🪓' -Encoding UTF8 | Select-Object -Last 40
```

小鸡拉野 / 小鸡死亡：

```powershell
Select-String -Path C:\War3Run\War3Launcher\logs\AiUnit.log -Pattern '拉野\]|🐔|小鸡死了' -Encoding UTF8 | Select-Object -Last 30
```

玩家接管（出现 = 本局作废）：

```powershell
Select-String -Path C:\War3Run\War3Launcher\logs\AiUnit.log -Pattern '玩家接管' -Encoding UTF8 | Select-Object -Last 3
```

启动流程（建房 / 开局 / 失败原因）：

```powershell
Get-Content C:\War3Run\War3Launcher\logs\ai_control.log -Tail 20 -Encoding UTF8
```

机器人在不在线、有没有开房（应看到「在线: 11/11」，开局后「游戏中: 1」）：

```powershell
Select-String -Path C:\var\log\War3Bot\war3bot.log -Pattern '机器人概览|游戏中:' -Encoding UTF8 | Select-Object -Last 4
```

历史成绩排行：

```powershell
Get-Content C:\War3Run\War3Launcher\jungle_rankings.tsv -Encoding UTF8
```

- 一局斧王打野：开局后约 13~17 分钟到游戏钟 10:00（游戏比现实慢），`[任务] 10:00 ✅/❌` 那一行就是结果。
- 游戏钟以日志里的 `m:ss`（地图计时器）为准，虚拟机系统时钟会跳。

## 6. 改代码后编译（只编 hook）

斧王打野代码在 `War3Launcher\hooker\war3hook_ai_axe_jungle.inl`，小鸡拉野在 `war3hook_ai_courier_pull.inl`。**只改 `.inl` 时 ninja 不会重编**，先 touch `.cpp`：

```powershell
(Get-Item D:\Qt\workspace\War3Launcher\hooker\war3hook_ai.cpp).LastWriteTime = Get-Date
```

```powershell
cmd /c "chcp 65001 >nul && D:\Qt\workspace\War3Launcher\scripts\build_hook.cmd"
```

- 看到 `build exit=0` 且没有 `error C` = hook 编好了（`check exit=1` 可能是 War3Launcher.exe 有别人没编的改动，与 hook 无关）。
- 编好后回到第 3 步：先复制 hook.dll，再开局。

## 7. 红线（必须遵守）

1. **测试局禁止玩家接管**：不要在 war3 窗口里右键 / 点地面。日志出现 `玩家接管` → 这局作废，关掉重开，不记成绩。
2. **小鸡死亡 = 本轮结束**：日志出现 `小鸡死了` → 这局作废，修好原因再开。
3. **同一时间只能一个测试**；不关用户或别的智能体在用的 war3 / Launcher。
4. 不要把 `DebugConfig.ini` 的 `AutoStart` 改成 `true`；改 Launcher 的 ini 要先关 Launcher（它会回写）。
5. 不要用 `Scripts\Restart-AiGame.ps1`（按进程名强杀、会改房名）。
6. 不要自动 commit / push；不要在输出里贴 ini 里的密码。
