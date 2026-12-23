# Send keystrokes to a VirtualBox VM, then save a screenshot.
# Steps: "text:...", "key:enter|esc|tab|alt+X|ctrl+esc|...", "wait:ms"
[CmdletBinding(PositionalBinding = $false)]
param(
    [string]$Vm = 'Windows NT 4',
    [string]$Shot,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Steps
)
$vb = 'C:\Program Files\Oracle\VirtualBox\VBoxManage.exe'
$keys = @{
    'enter' = '1c 9c'; 'esc' = '01 81'; 'tab' = '0f 8f'; 'space' = '39 b9'
    'up' = 'e0 48 e0 c8'; 'down' = 'e0 50 e0 d0'; 'left' = 'e0 4b e0 cb'; 'right' = 'e0 4d e0 cd'
    'ctrl+esc' = '1d 01 81 9d'; 'shift+tab' = '2a 0f 8f aa'; 'f4' = '3e be'
    'ctrl+tab' = '1d 0f 8f 9d'; 'alt+f4' = '38 3e be b8'; 'bksp' = '0e 8e'; 'alt+space' = '38 39 b9 b8'
}
# letter scan codes for alt+letter
$letters = @{ a='1e'; b='30'; c='2e'; d='20'; e='12'; f='21'; g='22'; h='23'; i='17'; j='24'; k='25'; l='26'; m='32'; n='31'; o='18'; p='19'; q='10'; r='13'; s='1f'; t='14'; u='16'; v='2f'; w='11'; x='2d'; y='15'; z='2c' }

foreach ($s in $Steps) {
    if ($s -like 'text:*') {
        & $vb controlvm $Vm keyboardputstring $s.Substring(5)
    } elseif ($s -like 'wait:*') {
        Start-Sleep -Milliseconds ([int]$s.Substring(5))
    } elseif ($s -like 'key:alt+?') {
        $c = $letters[$s.Substring(8, 1)]
        $up = '{0:x2}' -f ([Convert]::ToInt32($c, 16) -bor 0x80)
        & $vb controlvm $Vm keyboardputscancode 38 $c $up b8
    } elseif ($s -like 'key:*') {
        $codes = $keys[$s.Substring(4)] -split ' '
        & $vb controlvm $Vm keyboardputscancode @codes
    }
    Start-Sleep -Milliseconds 300
}
if ($Shot) {
    Start-Sleep -Milliseconds 800
    & $vb controlvm $Vm screenshotpng $Shot
}
