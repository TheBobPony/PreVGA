# Makes a 1.44 MB floppy image (FAT12) from a folder. Names that are not 8.3 also get
# a long name, as Windows 95 and later and NT 3.5 and later show it. To save room, the
# INF files in nt4 and nt5 go there without their comments and empty lines.
param([Parameter(Mandatory = $true)][string]$Source,
      [Parameter(Mandatory = $true)][string]$Img,
      [string]$Label = 'PREVGA',
      [string[]]$Exclude = @())
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

public static class Floppy144 {
    const int Sectors = 2880, FatSectors = 9, RootEntries = 224;
    const int FirstData = 1 + 2 * FatSectors + RootEntries * 32 / 512;
    static byte[] img, fat;
    static int next;

    static void W16(byte[] b, int o, int v) { b[o] = (byte)v; b[o + 1] = (byte)(v >> 8); }
    static void W32(byte[] b, int o, long v) { W16(b, o, (int)(v & 0xFFFF)); W16(b, o + 2, (int)(v >> 16)); }

    static void SetFat(int n, int v) {
        int o = n * 3 / 2;
        if ((n & 1) == 0) { fat[o] = (byte)v; fat[o + 1] = (byte)((fat[o + 1] & 0xF0) | (v >> 8)); }
        else { fat[o] = (byte)((fat[o] & 0x0F) | (v << 4)); fat[o + 1] = (byte)(v >> 4); }
    }

    static int Alloc(int bytes) {
        int n = (bytes + 511) / 512, first = next;
        if (n == 0) return 0;
        if (next - 2 + n > Sectors - FirstData)
            throw new Exception("The files do not fit on a 1.44 MB floppy.");
        for (int i = 0; i < n; i++) SetFat(next + i, i == n - 1 ? 0xFFF : next + i + 1);
        next += n;
        return first;
    }

    static void Put(int cluster, byte[] data) {
        if (cluster != 0) Array.Copy(data, 0, img, (FirstData + cluster - 2) * 512, data.Length);
    }

    static byte[] Entry(string name11, int attr, DateTime t, int cluster, long size) {
        byte[] e = new byte[32];
        Encoding.ASCII.GetBytes(name11).CopyTo(e, 0);
        e[11] = (byte)attr;
        W16(e, 22, t.Hour << 11 | t.Minute << 5 | t.Second / 2);
        W16(e, 24, (t.Year - 1980) << 9 | t.Month << 5 | t.Day);
        W16(e, 26, cluster);
        W32(e, 28, size);
        return e;
    }

    static byte[] Read(string file) {
        string dir = Path.GetFileName(Path.GetDirectoryName(file)).ToLowerInvariant();
        byte[] data = File.ReadAllBytes(file);
        if (Path.GetExtension(file).ToLowerInvariant() != ".inf" || dir != "nt4" && dir != "nt5") return data;
        Encoding ansi = Encoding.GetEncoding(28591);    /* keeps every byte */
        StringBuilder text = new StringBuilder();
        foreach (string line in ansi.GetString(data).Replace("\r\n", "\n").Split('\n'))
            if (line.Trim() != "" && !line.TrimStart().StartsWith(";"))
                text.Append(line).Append("\r\n");
        return ansi.GetBytes(text.ToString());
    }

    /* The 8.3 name in 11 characters; the long name's entries go to the list first. */
    static string Name(string name, List<byte[]> list, HashSet<string> used) {
        string up = name.ToUpperInvariant();
        int dot = up.LastIndexOf('.');
        string b = dot < 0 ? up : up.Substring(0, dot), x = dot < 0 ? "" : up.Substring(dot + 1);
        foreach (char c in b + x)
            if (!(c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '_' || c == '-'))
                throw new Exception(name + ": this character is not supported");
        bool lfn = b.Length > 8 || x.Length > 3;
        if (x.Length > 3) x = x.Substring(0, 3);
        string s = null;
        if (!lfn) s = b.PadRight(8) + x.PadRight(3);
        else for (int i = 1; i < 10; i++) {
            s = (b.Length > 6 ? b.Substring(0, 6) : b) + "~" + i;
            s = s.PadRight(8) + x.PadRight(3);
            if (!used.Contains(s)) break;
        }
        if (!used.Add(s)) throw new Exception(name + ": no free short name");
        if (lfn) {
            int sum = 0;
            foreach (char c in s) sum = (((sum & 1) << 7) + (sum >> 1) + c) & 0xFF;
            int[] pos = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
            int parts = (name.Length + 12) / 13;
            for (int p = parts; p > 0; p--) {
                byte[] e = new byte[32];
                e[0] = (byte)(p | (p == parts ? 0x40 : 0));
                e[11] = 0x0F;
                e[13] = (byte)sum;
                for (int i = 0; i < 13; i++) {
                    int k = (p - 1) * 13 + i;
                    W16(e, pos[i], k < name.Length ? name[k] : k == name.Length ? 0 : 0xFFFF);
                }
                list.Add(e);
            }
        }
        return s;
    }

    static List<byte[]> Dir(string path, HashSet<string> skip, int parent, bool root, string label, out int cluster) {
        List<byte[]> list = new List<byte[]>();
        HashSet<string> used = new HashSet<string>();
        DateTime now = DateTime.Now;
        string[] files = Directory.GetFiles(path), dirs = Directory.GetDirectories(path);
        Array.Sort(files, StringComparer.OrdinalIgnoreCase);
        Array.Sort(dirs, StringComparer.OrdinalIgnoreCase);
        cluster = 0;
        if (root) list.Add(Entry(label.ToUpperInvariant().PadRight(11), 0x08, now, 0, 0));
        else {      /* its own size must be known first: long names need more entries */
            int n = 2;
            foreach (string f in files) n += Name(Path.GetFileName(f), new List<byte[]>(), new HashSet<string>()) == null ? 0 : 4;
            cluster = Alloc(n * 32);
            list.Add(Entry(".".PadRight(11), 0x10, now, cluster, 0));
            list.Add(Entry("..".PadRight(11), 0x10, now, parent, 0));
        }
        foreach (string f in files) {
            string name = Path.GetFileName(f);
            if (root && skip.Contains(name.ToLowerInvariant())) continue;
            byte[] data = Read(f);
            string s = Name(name, list, used);
            int c = Alloc(data.Length);
            Put(c, data);
            list.Add(Entry(s, 0x20, File.GetLastWriteTime(f), c, data.Length));
        }
        foreach (string d in dirs) {
            string s = Name(Path.GetFileName(d), list, used);
            int c;
            List<byte[]> sub = Dir(d, skip, cluster, false, null, out c);
            byte[] all = new byte[sub.Count * 32];
            for (int i = 0; i < sub.Count; i++) sub[i].CopyTo(all, i * 32);
            Put(c, all);
            list.Add(Entry(s, 0x10, now, c, 0));
        }
        return list;
    }

    public static int Make(string source, string file, string label, string[] exclude) {
        img = new byte[Sectors * 512];
        fat = new byte[FatSectors * 512];
        next = 2;
        SetFat(0, 0xFF0);
        SetFat(1, 0xFFF);

        /* Not a system disk: if left in the drive, show a text, wait for a key, retry. */
        byte[] code = { 0x31, 0xC0, 0x8E, 0xD0, 0xBC, 0x00, 0x7C, 0x8E, 0xD8, 0xFC, 0xBE, 0x5E, 0x7C,
                        0xAC, 0x08, 0xC0, 0x74, 0x09, 0xB4, 0x0E, 0xBB, 0x07, 0x00, 0xCD, 0x10, 0xEB, 0xF2,
                        0x31, 0xC0, 0xCD, 0x16, 0xCD, 0x19 };
        new byte[] { 0xEB, 0x3C, 0x90 }.CopyTo(img, 0);
        Encoding.ASCII.GetBytes("MSDOS5.0").CopyTo(img, 3);
        W16(img, 11, 512); img[13] = 1; W16(img, 14, 1); img[16] = 2; W16(img, 17, RootEntries);
        W16(img, 19, Sectors); img[21] = 0xF0; W16(img, 22, FatSectors); W16(img, 24, 18); W16(img, 26, 2);
        img[38] = 0x29;
        W32(img, 39, (uint)DateTime.Now.Ticks);
        Encoding.ASCII.GetBytes(label.ToUpperInvariant().PadRight(11)).CopyTo(img, 43);
        Encoding.ASCII.GetBytes("FAT12   ").CopyTo(img, 54);
        code.CopyTo(img, 62);
        img[62 + 11] = (byte)(62 + code.Length);    /* where the text is */
        Encoding.ASCII.GetBytes("\r\nThis is the PreVGA driver disk. Remove it and press a key.\r\n\0").CopyTo(img, 62 + code.Length);
        img[510] = 0x55; img[511] = 0xAA;

        int none;
        HashSet<string> skip = new HashSet<string>();
        foreach (string x in exclude) skip.Add(x.ToLowerInvariant());
        List<byte[]> root = Dir(source, skip, 0, true, label, out none);
        if (root.Count > RootEntries) throw new Exception("Too many files in the main folder.");
        for (int i = 0; i < root.Count; i++) root[i].CopyTo(img, (1 + 2 * FatSectors) * 512 + i * 32);
        fat.CopyTo(img, 512);
        fat.CopyTo(img, 512 * (1 + FatSectors));
        File.WriteAllBytes(file, img);
        return (Sectors - FirstData - (next - 2)) * 512;
    }
}
'@
$full = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Img)
$free = [Floppy144]::Make((Resolve-Path $Source).Path, $full, $Label, $Exclude)
"$full ($free bytes free)"
