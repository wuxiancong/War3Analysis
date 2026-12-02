param(
    [int]$StartLine = 0,
    [int]$TimeoutSec = 1080,
    [string]$LogPath = "C:\War3Run\War3Launcher\logs\AiUnit.log"
)

$start = Get-Date
$lastClock = -1
while ($true) {
    $all = Get-Content -Path $LogPath -Encoding UTF8 -ErrorAction SilentlyContinue
    $lines = @()
    if ($all -and $all.Count -gt $StartLine) {
        $lines = $all[$StartLine..($all.Count - 1)] | Where-Object {
            $_ -notmatch '镜头锁定跟随中' -and
            $_ -match '\[任务\]|\[小鸡\]|\[小鸡拉野\]|\[技巧\]|\[打野\]|跳刀|静谧|速度之鞋|借给|还给|小鸡死了|小鸡死亡|10:00|出门装|游戏钟'
        }
        foreach ($ln in $lines) {
            if ($ln -match '游戏钟\s+(\d+):(\d+)') {
                $lastClock = [int]$Matches[1] * 60 + [int]$Matches[2]
            }
        }
    }

    if (@($lines | Where-Object { $_ -match '小鸡死了|小鸡死亡' }).Count -gt 0) {
        Stop-Process -Name war3 -Force -ErrorAction SilentlyContinue
        Write-Host "=== COURIER_DIED (war3 stopped) clock=$lastClock ==="
        $lines | Select-Object -Last 80
        exit 2
    }
    if (@($lines | Where-Object { $_ -match '跳刀到手|排行已记录|10:00 ❌' }).Count -gt 0) {
        # ignore fake early blink: clock<180 or 清野 0
        $hit = @($lines | Where-Object { $_ -match '跳刀到手|排行已记录|10:00 ❌' } | Select-Object -Last 5)
        $fake = $false
        foreach ($h in $hit) {
            if ($h -match '游戏钟\s+(\d+):(\d+)') {
                $c = [int]$Matches[1]*60+[int]$Matches[2]
                if ($c -lt 180 -and $h -match '跳刀|排行') { $fake = $true }
            }
            if ($h -match '清野 0 |清0野') { $fake = $true }
        }
        if (-not $fake) {
            Write-Host "=== RUN_FINISHED clock=$lastClock ==="
            $lines | Select-Object -Last 100
            exit 0
        }
    }
    if (-not (Get-Process -Name war3 -ErrorAction SilentlyContinue)) {
        Write-Host "=== WAR3_EXITED clock=$lastClock ==="
        $lines | Select-Object -Last 80
        exit 4
    }
    if (((Get-Date) - $start).TotalSeconds -ge $TimeoutSec) {
        Write-Host "=== TIMEOUT clock=$lastClock ==="
        $lines | Select-Object -Last 100
        exit 5
    }
    $elapsed = [int]((Get-Date) - $start).TotalSeconds
    if ($elapsed % 30 -lt 6) { Write-Host "... alive clock=$lastClock real=${elapsed}s lines=$($lines.Count)" }
    Start-Sleep -Seconds 5
}