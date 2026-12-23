# Completes out\prevga, which the build scripts filled with drivers, and makes the disc and,
# with -Img, the 1.44 MB floppy. Floppies do not start by themselves: no autorun.inf there.
param([Parameter(Mandatory = $true)][string]$Iso, [string]$Img)
$ErrorActionPreference = 'Stop'
$proj = Split-Path $PSScriptRoot
$out = Join-Path $proj 'out\prevga'

Copy-Item "$PSScriptRoot\setup\setup.exe", "$PSScriptRoot\readme.txt", "$PSScriptRoot\autorun.inf" $out -Force
$text = [IO.File]::ReadAllText("$proj\LICENSE").TrimEnd() + "`n`n`nParts of the Windows 95/98/ME drivers come from vmdisp9x " +
        "(JHRobotics) and boxv9x (Michal Necasek):`n`n" + [IO.File]::ReadAllText("$proj\src\win9x\ddk\LICENSE").TrimEnd() + "`n"
[IO.File]::WriteAllText("$out\license.txt", ($text -replace "`r?`n", "`r`n"), [Text.Encoding]::ASCII)
Copy-Item "$proj\inf\win9x\prevga.inf" "$out\win9x" -Force
Copy-Item "$proj\inf\nt3\oemsetup.inf" "$out\nt3" -Force
Copy-Item "$proj\inf\nt3\*.fon" "$out\nt3" -Force
Copy-Item "$out\nt3\disk1" $out -Force      # NT 3.x's own setup looks for it there on a floppy
Copy-Item "$proj\inf\nt4\prevga.inf" "$out\nt4" -Force
# PreVGA UniConfig: short names where Windows may not know long ones.
foreach ($x in 'exe', 'cpl') {
    foreach ($d in 'nt4', 'nt5') { Copy-Item "$PSScriptRoot\uniconfig\uniconfig.$x" "$out\$d" -Force }
    foreach ($d in 'nt3', 'win9x') { Copy-Item "$PSScriptRoot\uniconfig\uniconfig.$x" "$out\$d\uniconfg.$x" -Force }
}

Copy-Item "$PSScriptRoot\uniconfig\uniconf3.exe" "$out\nt3\uniconfg.exe" -Force     # its own version

# Every card must be there for every Windows.
foreach ($card in 'ega', 'sega', 'cga', 'pcp', 'tga', 'herc', 'mda') {
    foreach ($f in "win9x\uni$card.drv", "nt3\uni$card.dll", "nt3\uni$card.sys", "nt4\uni$card.dll",
                   "nt4\uni$card.sys", "nt5\uni$card.dll", "nt5\uni$card.sys", "nt5\uni$card.inf") {
        if (-not (Test-Path "$out\$f")) { throw "$f is missing: build that driver first" }
    }
}
if (-not (Test-Path "$out\win9x\prevga.vxd")) { throw "win9x\prevga.vxd is missing: build a Windows 95 driver first" }
& "$PSScriptRoot\make-iso.ps1" -Source $out -Iso $Iso -Label PREVGA
if ($Img) { & "$PSScriptRoot\make-floppy.ps1" -Source $out -Img $Img -Label PREVGA -Exclude 'autorun.inf' }
