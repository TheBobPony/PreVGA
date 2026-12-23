# Make an ISO 9660 + Joliet image from a folder (uses Windows' IMAPI2).
param(
    [Parameter(Mandatory = $true)][string]$Source,
    [Parameter(Mandatory = $true)][string]$Iso,
    [string]$Label = 'UNIEGA'
)
$ErrorActionPreference = 'Stop'

$fsi = New-Object -ComObject IMAPI2FS.MsftFileSystemImage
$fsi.FileSystemsToCreate = 3          # ISO9660 | Joliet
$fsi.VolumeName = $Label
$fsi.Root.AddTree((Resolve-Path $Source).Path, $false)
$img = $fsi.CreateResultImage()
$stream = $img.ImageStream

if (-not ('IsoWriter' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
public static class IsoWriter {
    public static void Save(object comStream, string path, int blockSize, int blocks) {
        IStream s = (IStream)comStream;
        byte[] buf = new byte[blockSize];
        using (FileStream f = File.Create(path)) {
            for (int i = 0; i < blocks; i++) {
                s.Read(buf, blockSize, IntPtr.Zero);
                f.Write(buf, 0, blockSize);
            }
        }
    }
}
'@
}
[IsoWriter]::Save($stream, [IO.Path]::GetFullPath($Iso), $img.BlockSize, $img.TotalBlocks)
"Wrote $Iso ($($img.TotalBlocks) blocks)"
