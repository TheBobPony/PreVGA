# Move (and optionally click) the guest mouse through the VirtualBox COM API,
# without touching the host mouse. Coordinates are guest screen pixels.
# Usage: vmmouse.ps1 -Points "100,100","200,150" [-Click] [-Vm "Windows NT 4"]
param(
    [string]$Vm = 'Windows NT 4',
    [string[]]$Points = @('100,100'),
    [switch]$Click,
    [switch]$Relative,           # Points are movements, sent as a PS/2 mouse would
    [int]$DelayMs = 400
)
$ErrorActionPreference = 'Stop'
$client = New-Object -ComObject VirtualBox.VirtualBoxClient
$machine = $client.VirtualBox.FindMachine($Vm)
$session = $client.Session
$machine.LockMachine($session, 1)   # LockType_Shared
try {
    $mouse = $session.Console.Mouse
    foreach ($p in $Points) {
        $x, $y = $p -split ',' | ForEach-Object { [int]$_ }
        if ($Relative) {
            $mouse.PutMouseEvent($x, $y, 0, 0, 0)
            Start-Sleep -Milliseconds $DelayMs
            if ($Click) {
                $mouse.PutMouseEvent(0, 0, 0, 0, 1); Start-Sleep -Milliseconds 80
                $mouse.PutMouseEvent(0, 0, 0, 0, 0); Start-Sleep -Milliseconds $DelayMs
            }
            continue
        }
        # Absolute coordinates are 1-based.
        $mouse.PutMouseEventAbsolute($x + 1, $y + 1, 0, 0, 0)
        Start-Sleep -Milliseconds $DelayMs
        if ($Click) {
            $mouse.PutMouseEventAbsolute($x + 1, $y + 1, 0, 0, 1)
            Start-Sleep -Milliseconds 80
            $mouse.PutMouseEventAbsolute($x + 1, $y + 1, 0, 0, 0)
            Start-Sleep -Milliseconds $DelayMs
        }
    }
    "absolute supported: $($mouse.AbsoluteSupported)"
} finally {
    $session.UnlockMachine()
}
