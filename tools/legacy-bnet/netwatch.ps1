param([int]$Sec = 150)
$end = (Get-Date).AddSeconds($Sec); $seen = @{}
while ((Get-Date) -lt $end) {
    $p = Get-Process war3 -EA SilentlyContinue | Select-Object -First 1
    if ($p) {
        Get-NetTCPConnection -OwningProcess $p.Id -EA SilentlyContinue | ForEach-Object {
            $k = "$($_.RemoteAddress):$($_.RemotePort) $($_.State)"
            if (-not $seen[$k]) { $seen[$k] = 1; "{0} pid={1} {2} local={3}" -f (Get-Date -Format HH:mm:ss.fff), $p.Id, $k, $_.LocalPort }
        }
    }
    Start-Sleep -Milliseconds 300
}
