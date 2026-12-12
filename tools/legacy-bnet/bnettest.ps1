param([int]$MenuWait = 15, [int]$ConnWait = 20, [string]$Shot = (Join-Path $env:TEMP 'bnettest.png'), [switch]$NoKey)
# 不注入 hook 直接启动 war3 -window，主菜单按 Alt+B 进战网，记录 TCP 连接并截图，最后结束进程
$g = 'C:\War3Run\iCCup Warcraft III'
$p = Start-Process "$g\war3.exe" -ArgumentList '-window' -WorkingDirectory $g -PassThru
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public class W3K {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
}
'@
$end = (Get-Date).AddSeconds($MenuWait); while ((Get-Date) -lt $end) { Start-Sleep -Milliseconds 500 }
$p.Refresh(); $h = $p.MainWindowHandle
"pid=$($p.Id) hwnd=$h alive=$(-not $p.HasExited)"
if (-not $NoKey) {
[W3K]::SetForegroundWindow($h) | Out-Null; Start-Sleep -Milliseconds 300
[W3K]::keybd_event(0x12, 0x38, 0, [UIntPtr]::Zero); [W3K]::keybd_event(0x42, 0x30, 0, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 80
[W3K]::keybd_event(0x42, 0x30, 2, [UIntPtr]::Zero); [W3K]::keybd_event(0x12, 0x38, 2, [UIntPtr]::Zero)
}
$seen = @{}; $end = (Get-Date).AddSeconds($ConnWait)
while ((Get-Date) -lt $end) {
    Get-NetTCPConnection -OwningProcess $p.Id -EA SilentlyContinue | % { $k = "$($_.RemoteAddress):$($_.RemotePort) $($_.State)"; if (-not $seen[$k]) { $seen[$k] = 1; "{0} {1}" -f (Get-Date -Format HH:mm:ss.fff), $k } }
    Start-Sleep -Milliseconds 300
}
if (-not $p.HasExited) {
    $r = New-Object W3K+RECT; [W3K]::GetWindowRect($h, [ref]$r) | Out-Null
    $bmp = New-Object Drawing.Bitmap ([Math]::Max(1, $r.R - $r.L)), ([Math]::Max(1, $r.B - $r.T))
    $gr = [Drawing.Graphics]::FromImage($bmp); $gr.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size); $gr.Dispose(); $bmp.Save($Shot); $bmp.Dispose()
    Stop-Process -Id $p.Id -Force
}
