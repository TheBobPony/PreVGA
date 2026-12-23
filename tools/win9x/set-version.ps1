# Marks a 16-bit driver as made for Windows 4.0; the DIB engine insists on it.
param([Parameter(Mandatory)][string]$File)
$b = [IO.File]::ReadAllBytes($File); $n = [BitConverter]::ToInt32($b, 0x3C)
if ($b[$n] -ne 0x4E -or $b[$n + 1] -ne 0x45) { throw "$File is not a 16-bit Windows file" }
$b[$n + 0x3E] = 0; $b[$n + 0x3F] = 4
[IO.File]::WriteAllBytes($File, $b)
