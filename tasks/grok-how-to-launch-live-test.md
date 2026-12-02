# Grok 实机启动 War3 DotA 6.83d 测试操作手册

本手册用于指导 Grok（及其他 Agent）在本地环境**安全编译、部署 `hook.dll`、一键启动 War3 DotA 6.83d 实机测试并监控 `AiUnit.log`**。

---

## 一、铁律与红线（操作前必读）

1. **禁止在 `war3.exe` 运行期间编译或覆盖 `hook.dll`**（会被文件锁占用导致链接失败）：编译前先执行 `Stop-Process -Name war3 -Force -ErrorAction SilentlyContinue`。
2. **修改 `.inl` 头文件后必须 touch `war3hook_ai.cpp`**，否则 CMake/Ninja 增量编译可能跳过重编。
3. **严禁执行 `git commit` / `git push`**。
4. **所有包含中文的 `.ps1` 脚本必须保存为 UTF-8 with BOM**（Windows PowerShell 5.1 无 BOM 会把中文解析为乱码导致语法错误或正则永远不命中）。
5. **监控日志必须按行号（`$startLine`）过滤，禁止按时间字符串（`HH:mm:ss`）比较**（跨午夜 `23:xx` > `00:xx` 会误判历史日志）。
6. **测试局禁止玩家接管英雄**（2026-11-30）：`TestMode`、`Start-AiGame.ps1`、`axe_test_game.ps1`、Grok 小鸡拉野和斧王打野实测期间，AI 保持全程控制。不要在 war3 窗口右键或点地。`AiUnit.log` 出现 `玩家接管` 的那一局作废重开，不把控制权交给真人，也不记成绩。同一批测试局不锁窗口、不锁鼠标：不要锁定 war3 窗口，不要锁定鼠标。窗口保持解锁，鼠标保持解锁，玩家可以自由操作鼠标和窗口。

---

## 二、前置常驻服务检查（3 个端口）

开局前确认以下 3 个本地服务在线：

```powershell
# 1. 检查 3 个核心进程与端口
Get-Process bnetd, War3Bot, War3Launcher -ErrorAction SilentlyContinue | Select-Object Name, Id
Test-NetConnection 127.0.0.1 -Port 6112 -InformationLevel Quiet   # bnetd
Test-NetConnection 127.0.0.1 -Port 6116 -InformationLevel Quiet   # War3Bot
Test-NetConnection 127.0.0.1 -Port 6120 -InformationLevel Quiet   # War3Launcher 远控端口
```

若缺失某服务，按顺序拉起（注意 `War3Bot` **不要加 `--silent`**，否则容易建房超时）：
- `bnetd`（6112）：`Start-Process "D:\War3Server\bnetd.exe" -WorkingDirectory "D:\War3Server"`
- `War3Bot`（6116）：`Start-Process "C:\War3Run\War3Bot\War3Bot.exe" -ArgumentList "--ai-autostart --ai-local" -WorkingDirectory "C:\War3Run\War3Bot"`（启动后需等 **15 秒** 机器人登录空闲才能建房）
- `War3Launcher`（6120）：通常以管理员身份常驻；若未运行启动 `C:\War3Run\War3Launcher\War3Launcher.exe`。

---

## 三、编译与部署 `hook.dll`（32 位 MSVC）

> 修改了 `D:\Qt\workspace\War3Launcher\hooker\` 下的 `.cpp` 或 `.inl` 后执行；若未改代码可直接跳到第四节。

```powershell
# 1. 停止正在运行的 war3.exe
Stop-Process -Name war3 -Force -ErrorAction SilentlyContinue

# 2. 修改了任意 .inl 时，先 touch war3hook_ai.cpp 触发重新编译
(Get-Item "D:\Qt\workspace\War3Launcher\hooker\war3hook_ai.cpp").LastWriteTime = Get-Date

# 3. 使用 MSVC 32 位环境编译 War3Hook
cmd /c 'call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" && cmake --build D:\Qt\workspace\War3Launcher\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release --target War3Hook -j 4'
if ($LASTEXITCODE -ne 0) { throw "编译失败" }

# 4. 部署到运行目录并核对 SHA256
Copy-Item "D:\Qt\workspace\War3Launcher\build\Desktop_Qt_5_15_2_VSCode_MSVC_32bit_Release\hook.dll" "C:\War3Run\War3Launcher\hook.dll" -Force
(Get-FileHash "C:\War3Run\War3Launcher\hook.dll" -Algorithm SHA256).Hash
```

---

## 四、关键原理：如何添加 9 个电脑 & 为什么开局金钱会异常

### 1. 为什么必须加满 9 个电脑（满 10 人开局）？
- DotA 6.83d `-ap` 模式下，**标准满 10 人开局每人初始金钱为 `625` 金**（买圆盾 250 + 补刀斧 225 + 小鸡 120 = 595 金，**剩 30 金**）。
- 如果房间里**少加了电脑（有空位）**，DotA 地图脚本会把空位玩家的初始金钱平分给在场玩家，导致你开局拿到 **1000~4000+ 金**——**这种对局经济失真，必须立刻作废重开！**
- 校验标准：买完出门装后查看 `AiUnit.log` 的 `出门装买齐（…剩 X 金）`，**只有 `X ≤ 300`（正常为 `30` 金）才算有效局**；若 `X > 300` 说明电脑没进齐，必须关闭 `war3.exe` 重来。

### 2. 添加 9 个电脑的标准协议（通过 `127.0.0.1:6120` TCP）
> **前置开关（必查）**：`C:\War3Run\War3Bot\config\war3bot.ini` 的 `[bots]` 段必须有 `debug_mode=true`（否则 `War3Bot` 会拦截 `/comp` 报 `Insufficient permissions` / `非调试模式不允许添加电脑`，导致开局报 `Not enough players to start the game`！改完后需重启 `War3Bot` 并等 15 秒）。

**最推荐直接调用现成脚本 `axe_test_game.ps1`（默认 `-Computers 9`，已自动封装下面全部步骤与超时重试）**；如果需要手动通过 TCP `6120` 建房并加 9 个电脑，必须严格按以下顺序执行：

```powershell
# 1) 先清场并建房停在房间里（必须用 start hold，不能直接 start，否则没机会加电脑！）
Send-War3Cmd "stop"
Start-Sleep 4
Send-War3Cmd "start hold"

# 2) 等待 C:\War3Run\War3Launcher\logs\ai_control.log 新增 "isInRoom=true"（约 2~10 秒）
#    确认进房后再等 2 秒

# 3) （可选）若要换边到天灾 7 号位：Send-War3Cmd "swap 1 7"; Start-Sleep 3

# 4) 依次给其余 9 个空位（2~10 号位）添加普通电脑，每次间隔 1.2 秒，且每条必须返回 OK
foreach ($slot in 2..10) {
    $r = Send-War3Cmd "comp $slot normal"
    Write-Host "[comp $slot] $r"
    if ($r -notmatch '^OK') { throw "comp $slot 被拒：$r（需重启 War3Bot 重来）" }
    Start-Sleep -Milliseconds 1200
}

# 5) 9 个电脑全部加完后等 2 秒，再发 startgame 正式开局
Start-Sleep 2
Send-War3Cmd "startgame"
```

> **注意**：不要自己手写建房循环！直接运行下面第五节的 `axe_test_game.ps1`（它默认 `-Computers 9`，内置了 `start hold` → `comp 2..10 normal` → `startgame` → 选英雄 → 金钱校验 → 失败自动重启 `War3Bot` 重试 3 次）。

### 3. 如何修改「测试人员」名称（游戏界面显示 `[测试者] Grok`）
游戏界面 AI 图标右侧会显示当前测试者名称，方便区分是谁发起的测试局，修改方式有两种：

1. **开局脚本参数（推荐）**：启动 `axe_test_game.ps1` 时加上 `-Tester Grok`（想改其他名字直接替换，如 `-Tester Gemini` / `-Tester Claude`）：
   ```powershell
   & D:\Qt\workspace\War3Launcher\scripts\axe_test_game.ps1 -Hero axe -Task -CloseRunning -Tester Grok
   ```
2. **对局中随时修改（TCP `6120` 或游戏聊天框）**：
   ```powershell
   Send-War3Cmd "say -tester Grok"    # 立刻切换显示为 [测试者] Grok
   ```
   （也可在游戏内直接按回车输入 `-tester Grok` 修改，输入 `-tester off` 清除显示。）

---

## 五、启动实机测试对局（推荐直接用 `axe_test_game.ps1`）

> **强烈建议开局前先记下 `AiUnit.log` 当前行数 `$startLine`**，后续所有日志过滤都从 `$startLine` 之后读取。

```powershell
$log = "C:\War3Run\War3Launcher\logs\AiUnit.log"
$startLine = if (Test-Path $log) { (Get-Content $log -ErrorAction SilentlyContinue).Count } else { 0 }
Write-Host "START_LINE=$startLine"
```

### 模式 A：斧王 10 分钟跳刀 + 小鸡借鞋囤野（完整自动任务）

```powershell
& D:\Qt\workspace\War3Launcher\scripts\axe_test_game.ps1 -Hero axe -Task -CloseRunning -Tester Grok
```

该脚本会自动完成全部流程（约 40~60 秒）：
1. 关闭旧 `war3.exe` → 启动房间 → 添加 9 个普通电脑 → 自动开局读图；
2. 自动选斧王并停留在基地商店 `(-6900, -6800)`（不会误跑中路）；
3. 自动执行 `-lock on`、`-ai on`、`-tester Grok`、`-rec jungle`、`-task axe`、`-ai panel task`；
4. 自动校验日志出现 `出门装买齐` 且剩余金币 `≤ 300`（确认 9 个电脑已进房、无空位分钱作废），看到 `OK 第 N 次启动成功` 即开局完成。

### 模式 B：纯小鸡拉野测试（`-cpull tour`，不启动斧王自动打野）

```powershell
# 1. 不带 -Task 参数启动（选斧王留在商店，不开 -task axe）
& D:\Qt\workspace\War3Launcher\scripts\axe_test_game.ps1 -Hero axe -CloseRunning -Tester Grok
```

开局成功后，通过 `War3Launcher` 本地 TCP 端口 `127.0.0.1:6120` 发送控制指令（每条命令换行结尾）：

```powershell
function Send-War3Cmd([string]$cmd) {
    $c = New-Object System.Net.Sockets.TcpClient("127.0.0.1", 6120)
    $s = $c.GetStream()
    $b = [System.Text.Encoding]::UTF8.GetBytes("$cmd`n")
    $s.Write($b, 0, $b.Length)
    $s.Flush()
    Start-Sleep -Milliseconds 300
    $r = New-Object System.IO.StreamReader($s, [System.Text.Encoding]::UTF8)
    $out = $r.ReadLine()
    $c.Close()
    return $out
}

# 买信使(#39)、释放信使、买圆盾(#19)、开启小鸡多点轮拉与面板
Send-War3Cmd "say -buy 39"
Start-Sleep 2
Send-War3Cmd "say -use 1"
Start-Sleep 2
Send-War3Cmd "say -buy 19"
Start-Sleep 2
Send-War3Cmd "say -cpull tour"
Send-War3Cmd "say -ai panel pull"
```

---

## 六、日志路径与实时监控脚本

- **核心 AI 日志**：`C:\War3Run\War3Launcher\logs\AiUnit.log`（UTF-8）
- **控台与拉起日志**：`C:\War3Run\War3Launcher\logs\War3Launcher.log`、`C:\var\log\War3Bot\war3bot.log`

### 推荐监控模板（小鸡死亡秒停 + 跳刀/10:00 自动收尾）

将以下脚本以 **UTF-8 with BOM** 写入临时目录后执行（传入开局前记录的 `$startLine`）：

```powershell
param(
    [int]$StartLine = 0,
    [int]$TimeoutSec = 1080,
    [string]$LogPath = "C:\War3Run\War3Launcher\logs\AiUnit.log"
)

$start = Get-Date
while ($true) {
    $all = Get-Content -Path $LogPath -Encoding UTF8 -ErrorAction SilentlyContinue
    $lines = @()
    if ($all -and $all.Count -gt $StartLine) {
        $lines = $all[$StartLine..($all.Count - 1)] | Where-Object {
            $_ -notmatch '镜头锁定跟随中' -and
            $_ -match '\[任务\]|\[小鸡\]|\[小鸡拉野\]|\[技巧\]|\[打野\]|跳刀|静谧|速度之鞋|借给|还给|小鸡死了|小鸡死亡|10:00'
        }
    }

    if (@($lines | Where-Object { $_ -match '小鸡死了|小鸡死亡' }).Count -gt 0) {
        Stop-Process -Name war3 -Force -ErrorAction SilentlyContinue
        Write-Host "=== COURIER_DIED (war3 stopped) ==="
        $lines | Select-Object -Last 80
        exit 2
    }
    if (@($lines | Where-Object { $_ -match '跳刀到手|远程买 科勒的匕首|10:00 ❌' }).Count -gt 0) {
        Write-Host "=== RUN_FINISHED ==="
        $lines | Select-Object -Last 100
        exit 0
    }
    if (-not (Get-Process -Name war3 -ErrorAction SilentlyContinue)) {
        Write-Host "=== WAR3_EXITED ==="
        $lines | Select-Object -Last 80
        exit 4
    }
    if (((Get-Date) - $start).TotalSeconds -ge $TimeoutSec) {
        Write-Host "=== TIMEOUT ==="
        $lines | Select-Object -Last 100
        exit 5
    }
    Start-Sleep -Seconds 5
}
```

---

## 七、常见异常处理

| 现象 | 原因 | 处理方式 |
| :--- | :--- | :--- |
| 读图卡在 84% 超时 | War3 局域网偶发卡读图 | 脚本会自动重试；手动处理则 `Stop-Process -Name war3 -Force` 后重跑 `axe_test_game.ps1` |
| 提示「出门后剩 >300 金，作废」 | 电脑未全部进房导致空位金币平分 | 脚本会自动重开；若反复出现，检查 `bnetd`（6112）与 `War3Bot`（6116）是否在线 |
| `axe_test_game.ps1` 报 PowerShell 语法错 | 编辑 `.ps1` 时丢失了 UTF-8 BOM | 用 `[IO.File]::WriteAllText($path, $text, [Text.UTF8Encoding]::new($true))` 恢复 BOM |
| 编译 `War3Hook` 报 LNK1104 / 无法写入 `hook.dll` | `war3.exe` 仍在运行占用 DLL | 先 `Stop-Process -Name war3 -Force`，再重新编译部署 |
| 改了 `.inl` 但新局日志无变化 | 未 touch `war3hook_ai.cpp` 或忘记复制 `hook.dll` | Touch `war3hook_ai.cpp` → 重编译 → 复制覆盖并比对 `SHA256` |
