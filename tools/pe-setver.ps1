# Set a PE image's OS and subsystem version (e.g. 4.0 for NT 4.0) and
# recompute the image checksum. Also clears the path of the .pdb file, which has the
# name of the folder, and so of the user, where the driver was built.
param(
    [int]$Major = 4,
    [int]$Minor = 0,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Files
)
$ErrorActionPreference = 'Stop'

function Get-PeChecksum([byte[]]$b, [int]$ckOff) {
    [uint64]$sum = 0
    $len = $b.Length
    for ($i = 0; $i -lt $len; $i += 2) {
        if ($i -eq $ckOff -or $i -eq $ckOff + 2) { continue }
        $w = [uint64]$b[$i]
        if ($i + 1 -lt $len) { $w = $w -bor ([uint64]$b[$i + 1] -shl 8) }
        $sum += $w
        $sum = ($sum -band 0xFFFF) + ($sum -shr 16)
    }
    $sum = ($sum -band 0xFFFF) + ($sum -shr 16)
    return [uint32]($sum + $len)
}

function Clear-PdbPath([byte[]]$b, [int]$pe) {
    $dir = [BitConverter]::ToUInt32($b, $pe + 24 + 96 + 6 * 8)      # debug directory
    $size = [BitConverter]::ToUInt32($b, $pe + 24 + 96 + 6 * 8 + 4)
    if ($dir -eq 0) { return }
    $sec = $pe + 24 + [BitConverter]::ToUInt16($b, $pe + 20)
    $at = -1
    for ($i = 0; $i -lt [BitConverter]::ToUInt16($b, $pe + 6); $i++) {
        $s = $sec + 40 * $i
        $va = [BitConverter]::ToUInt32($b, $s + 12)
        if ($dir -ge $va -and $dir -lt $va + [BitConverter]::ToUInt32($b, $s + 16)) {
            $at = $dir - $va + [BitConverter]::ToUInt32($b, $s + 20)
        }
    }
    if ($at -lt 0) { throw 'debug directory not found' }
    for ($e = $at; $e -lt $at + $size; $e += 28) {
        $len = [BitConverter]::ToUInt32($b, $e + 16)
        $o = [BitConverter]::ToUInt32($b, $e + 24)
        # CodeView entry "RSDS": 24 bytes, then the path
        if ([BitConverter]::ToUInt32($b, $e + 12) -eq 2 -and [BitConverter]::ToUInt32($b, $o) -eq 0x53445352) {
            [Array]::Clear($b, $o + 24, $len - 24)
        }
    }
}

foreach ($f in $Files) {
    $b = [IO.File]::ReadAllBytes($f)
    $pe = [BitConverter]::ToInt32($b, 0x3C)
    if ([BitConverter]::ToUInt32($b, $pe) -ne 0x4550) { throw "$f is not a PE file" }
    $opt = $pe + 24
    if ([BitConverter]::ToUInt16($b, $opt) -ne 0x10B) { throw "$f is not PE32" }
    # OptionalHeader: +40 MajorOSVersion, +42 MinorOSVersion,
    #                 +48 MajorSubsystemVersion, +50 MinorSubsystemVersion, +64 CheckSum
    foreach ($o in 40, 48) {
        [BitConverter]::GetBytes([uint16]$Major).CopyTo($b, $opt + $o)
        [BitConverter]::GetBytes([uint16]$Minor).CopyTo($b, $opt + $o + 2)
    }
    Clear-PdbPath $b $pe
    $ck = $opt + 64
    [BitConverter]::GetBytes([uint32]0).CopyTo($b, $ck)
    $sum = Get-PeChecksum $b $ck
    [BitConverter]::GetBytes([uint32]$sum).CopyTo($b, $ck)
    [IO.File]::WriteAllBytes($f, $b)
    "{0}: version {1}.{2}, checksum 0x{3:X8}" -f (Split-Path $f -Leaf), $Major, $Minor, $sum
}
