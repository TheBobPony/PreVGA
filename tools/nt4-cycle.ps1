# Test cycle for the NT 4.0 VM: restore the clean snapshot, insert the driver
# ISO, install through Display Properties > Have Disk, reboot, wait for logon.
param(
    [Parameter(Mandatory = $true)][string]$Iso,
    [string]$Vm = 'Windows NT 4',
    [string]$Snapshot = 'Before UniEGA',
    [string]$ShotDir = "$env:TEMP"
)
$vb = 'C:\Program Files\Oracle\VirtualBox\VBoxManage.exe'
$keys = Join-Path $PSScriptRoot 'vmkeys.ps1'

& $vb controlvm $Vm poweroff 2>$null | Out-Null
Start-Sleep 3
& $vb snapshot $Vm restore $Snapshot | Out-Null
& $vb startvm $Vm | Out-Null
Start-Sleep 8
& $vb storageattach $Vm --storagectl IDE --port 1 --device 0 --type dvddrive --medium (Resolve-Path $Iso).Path --forceunmount
Start-Sleep 2

& $keys -Vm $Vm -Shot "$ShotDir\cycle_install.png" key:enter wait:500 key:ctrl+esc wait:500 text:r wait:800 `
    "text:control desk.cpl" key:enter wait:3000 key:ctrl+tab key:ctrl+tab key:ctrl+tab key:ctrl+tab wait:800 `
    key:alt+t wait:1500 key:alt+c wait:3000 key:alt+h wait:1500 "text:D:\" key:enter wait:3000 key:enter wait:2500 `
    key:alt+y wait:4000 key:enter wait:1500 key:enter wait:1000 key:enter wait:2500

# Restart now? -> Yes. The boot menu waits 30 s, so press Enter there.
& $keys -Vm $Vm key:alt+y
Start-Sleep 35
& $keys -Vm $Vm key:enter
Start-Sleep 60
& $vb controlvm $Vm screenshotpng "$ShotDir\cycle_boot.png"
"done"
