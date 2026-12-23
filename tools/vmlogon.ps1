# Log on to an NT VM: send Ctrl+Alt+Del until the screen really changes (the
# first one after boot is often missed), then press Enter (empty password).
param([string]$Vm, [int]$Tries = 6, [int]$DesktopWaitMs = 10000)
Add-Type -AssemblyName System.Drawing
$vb = 'C:\Program Files\Oracle\VirtualBox\VBoxManage.exe'

function Get-Samples {
    $f = [IO.Path]::GetTempFileName()
    & $vb controlvm $Vm screenshotpng $f
    $b = New-Object Drawing.Bitmap $f
    $o = New-Object Collections.Generic.List[int]
    for ($y = 3; $y -lt $b.Height; $y += 7) {
        for ($x = 3; $x -lt $b.Width; $x += 13) { $o.Add($b.GetPixel($x, $y).ToArgb()) }
    }
    $b.Dispose(); Remove-Item $f
    , $o.ToArray()
}

for ($t = 1; $t -le $Tries; $t++) {
    $a = Get-Samples
    & $vb controlvm $Vm keyboardputscancode 1d 38 e0 53 e0 d3 b8 9d
    Start-Sleep 3
    $c = Get-Samples
    $diff = 0
    for ($i = 0; $i -lt [Math]::Min($a.Length, $c.Length); $i++) { if ($a[$i] -ne $c[$i]) { $diff++ } }
    if ($diff -gt $a.Length * 0.02) {
        "${Vm}: logon box after try $t"
        & $vb controlvm $Vm keyboardputscancode 1c 9c
        Start-Sleep -Milliseconds $DesktopWaitMs
        exit 0
    }
}
"${Vm}: no logon box after $Tries tries"
exit 1
