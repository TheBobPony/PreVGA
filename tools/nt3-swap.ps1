# Test cycle for the NT 3.51 VM once UniEGA is installed. Two phases, so the
# screen can be checked in between (after logon NT sometimes shows a display
# notice and opens the Display applet, which must be closed first):
#   -Phase vga  : insert -Iso, reset, boot the "[VGA mode]" boot.ini entry
#                 (UniEGA not loaded), log on as Administrator (no password).
#   -Phase copy : copy uniega.dll/uniega.sys from the CD over the installed
#                 ones, reset into the normal entry, and print UniEGA's
#                 debug-log summary for that boot.
# Screenshots: nt3swap_<phase>.png in -ShotDir.
param(
    [Parameter(Mandatory = $true)][ValidateSet('vga', 'copy')][string]$Phase,
    [string]$Iso,
    [string]$Vm = 'Windows NT 3.51',
    [string]$ShotDir = "$env:TEMP",
    [int]$BootWait = 75
)
$vb   = 'C:\Program Files\Oracle\VirtualBox\VBoxManage.exe'
$keys = Join-Path $PSScriptRoot 'vmkeys.ps1'
$log  = Join-Path ([Environment]::GetFolderPath('UserProfile')) "VirtualBox VMs\$Vm\Logs\VBox.log"

if ($Phase -eq 'vga') {
    if ($Iso) {
        & $vb storageattach $Vm --storagectl SCSI --port 1 --device 0 --type dvddrive --medium $Iso --forceunmount | Out-Null
    }
    & $vb controlvm $Vm reset | Out-Null
    Start-Sleep 12
    & $keys -Vm $Vm 'key:down' 'wait:300' 'key:enter' "wait:$($BootWait * 1000)"
    & $vb controlvm $Vm keyboardputscancode 1d 38 e0 53 e0 d3 b8 9d | Out-Null    # Ctrl+Alt+Del
    Start-Sleep 3
    & $keys -Vm $Vm 'key:enter' 'wait:15000' -Shot "$ShotDir\nt3swap_vga.png"
    'logged on in VGA mode; check nt3swap_vga.png'
    return
}

# Program Manager > File > Run: a command window that copies the files.
& $keys -Vm $Vm 'key:alt+f' 'wait:800' 'text:r' 'wait:2000' 'text:cmd' 'key:enter' 'wait:3000' `
    'text:copy D:\uniega.dll C:\WINNT35\system32' 'key:enter' 'wait:2000' `
    'text:copy D:\uniega.sys C:\WINNT35\system32\drivers' 'key:enter' 'wait:3000' -Shot "$ShotDir\nt3swap_copy.png"
& $keys -Vm $Vm 'text:exit' 'key:enter' 'wait:15000'
$n0 = (Get-Content $log).Count
& $vb controlvm $Vm reset | Out-Null
Start-Sleep 100
& $vb controlvm $Vm screenshotpng "$ShotDir\nt3swap_boot.png" | Out-Null
Get-Content $log | Select-Object -Skip $n0 | Select-String -Pattern 'uniega: ' |
    ForEach-Object { $_.Line -replace '.*uniega: (\w+).*', '$1' } |
    Group-Object | Format-Table Name, Count -AutoSize | Out-String
