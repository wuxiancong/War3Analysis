# Monitor -task axe until blink @<=10:00, courier death, or timeout. Exit: 0=blink OK, 2=courier dead, 3=timeout/fail, 4=war3 gone
param(
    [string]$AiUnit = 'C:\War3Run\War3Launcher\logs\AiUnit.log',
    [int]$MaxGameSec = 600,
    [int]$PollMs = 2500
)
$ErrorActionPreference = 'Continue'
$startLines = @(Get-Content $AiUnit -Encoding utf8 -ErrorAction SilentlyContinue).Count
$t0 = Get-Date
$lastClock = -1
$reason = 'unknown'

function Send([string]$line) {
    $c = [System.Net.Sockets.TcpClient]::new()
    try {
        $c.Connect('127.0.0.1', 6120)
        $s = $c.GetStream(); $s.ReadTimeout = 5000
        $e = [Text.UTF8Encoding]::new($false)
        $w = [IO.StreamWriter]::new($s, $e); $w.NewLine = "`n"
        $r = [IO.StreamReader]::new($s, $e)
        $w.WriteLine($line); $w.Flush()
        return $r.ReadLine()
    } catch { return "EXC $($_.Exception.Message)" } finally { $c.Close() }
}

function End-Run([int]$code, [string]$why) {
    Write-Host "RESULT code=$code reason=$why lastClock=$lastClock elapsedReal=$((Get-Date)-$t0)"
    try { Send 'say -task off' | Out-Null } catch {}
    try { Send 'killgame' | Out-Null } catch {}
    exit $code
}

Write-Host "WATCH start lines=$startLines maxGameSec=$MaxGameSec"
while ($true) {
    if (-not (Get-Process war3 -ErrorAction SilentlyContinue)) {
        End-Run 4 'war3_exited'
    }
    $all = @(Get-Content $AiUnit -Encoding utf8 -ErrorAction SilentlyContinue)
    $new = if ($all.Count -gt $startLines) { $all[$startLines..($all.Count - 1)] } else { @() }
    $tail = if ($all.Count -gt 0) { $all[-80] } else { @() }
    $scan = $new + $tail

    foreach ($line in $scan) {
        if ($line -match '游戏钟\s+(\d+):(\d+)') {
            $lastClock = [int]$Matches[1] * 60 + [int]$Matches[2]
        }
        if ($line -match '跳刀到手|排行已记录') {
            # 开局异常高金假跳刀：游戏钟 < 3:00 或清野 0 视为无效
            if ($line -match '游戏钟\s+(\d+):(\d+)') {
                $bc = [int]$Matches[1] * 60 + [int]$Matches[2]
                if ($bc -lt 180) { Write-Host "IGNORE early_blink clock=$bc : $line"; continue }
            }
            if ($line -match '清野 0 |清0野|清野0') { Write-Host "IGNORE zero_camp blink: $line"; continue }
            End-Run 0 "blink_ok:$line"
        }
        if ($line -match '小鸡.*(死亡|死了|阵亡)|courier.*(dead|died)|小鸡死') {
            End-Run 2 "courier_dead:$line"
        }
        if ($line -match '斧王打野停止') {
            # may be success stop after blink — check nearby
            if ($line -match '跳刀|出跳') { End-Run 0 "blink_stop:$line" }
        }
    }

    # also parse explicit gold/blink buy lines
    $blinkBuy = $scan | Where-Object { $_ -match '买.*跳刀|Blink|I00K|跳刀\s*\(' }
    if ($blinkBuy) {
        $ok = $scan | Where-Object { $_ -match '排行已记录|跳刀到手|出跳：买|✅.*跳刀' }
        if ($ok) { End-Run 0 "blink_buy:$($ok[-1])" }
    }

    if ($lastClock -ge $MaxGameSec) {
        End-Run 3 "timeout_clock_$lastClock"
    }
    # real-time hard cap ~14 min (loading+game)
    if (((Get-Date) - $t0).TotalMinutes -gt 14) {
        End-Run 3 "timeout_realtime lastClock=$lastClock"
    }

    if (((Get-Date) - $t0).TotalSeconds % 30 -lt ($PollMs / 1000.0 + 0.5)) {
        Write-Host ("... clock={0} newLines={1} real={2:n0}s" -f $lastClock, $new.Count, ((Get-Date)-$t0).TotalSeconds)
    }
    Start-Sleep -Milliseconds $PollMs
}
