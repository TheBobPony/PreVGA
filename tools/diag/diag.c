/*
 * diag.exe - records what Windows NT thinks of the display, for debugging
 * the UniEGA driver. Writes C:\uniega_diag.txt. No C runtime (runs on NT 3.x/4.0).
 */
#include <windows.h>

static HANDLE ghFile;

/* No CRT: the compiler may emit memset calls for zeroing. */
#pragma function(memset)
void * __cdecl memset(void *d, int c, size_t n) { unsigned char *p = (unsigned char *)d; while (n--) *p++ = (unsigned char)c; return d; }

static void Out(const char *fmt, ...)
{
    char buf[1024];
    DWORD cb;
    va_list ap;
    va_start(ap, fmt);
    cb = (DWORD)wvsprintfA(buf, fmt, ap);
    va_end(ap);
    WriteFile(ghFile, buf, cb, &cb, NULL);
}

static BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lParam)
{
    char cls[64], title[64];
    RECT rc;
    cls[0] = title[0] = 0;
    GetClassNameA(hwnd, cls, sizeof(cls));
    GetWindowTextA(hwnd, title, sizeof(title));
    GetWindowRect(hwnd, &rc);
    Out("  hwnd=%08lx vis=%d min=%d rc=(%ld,%ld,%ld,%ld) style=%08lx class=\"%s\" title=\"%s\"\r\n",
        (DWORD)hwnd, IsWindowVisible(hwnd), IsIconic(hwnd),
        rc.left, rc.top, rc.right, rc.bottom,
        (DWORD)GetWindowLongA(hwnd, GWL_STYLE), cls, title);
    return TRUE;
}

static void DumpKey(HKEY root, const char *rootName, const char *path)
{
    HKEY hk;
    char name[128];
    BYTE data[256];
    DWORD i, cbName, cbData, type;

    if (RegOpenKeyExA(root, path, 0, KEY_READ, &hk) != 0) {
        Out("[%s\\%s] (not found)\r\n", rootName, path);
        return;
    }
    Out("[%s\\%s]\r\n", rootName, path);
    for (i = 0; ; i++) {
        cbName = sizeof(name); cbData = sizeof(data);
        if (RegEnumValueA(hk, i, name, &cbName, NULL, &type, data, &cbData) != 0)
            break;
        if (type == REG_SZ || type == REG_EXPAND_SZ)
            Out("  %s = \"%s\"\r\n", name, (char *)data);
        else if (type == REG_DWORD)
            Out("  %s = dword %lu\r\n", name, *(DWORD *)data);
        else
            Out("  %s type=%lu cb=%lu\r\n", name, type, cbData);
    }
    for (i = 0; ; i++) {
        cbName = sizeof(name);
        if (RegEnumKeyExA(hk, i, name, &cbName, NULL, NULL, NULL, NULL) != 0)
            break;
        Out("  <subkey> %s\r\n", name);
    }
    RegCloseKey(hk);
}

/* "diag hkcc": write the uniega DefaultSettings under HKEY_CURRENT_CONFIG. */
static void WriteHkcc(void)
{
    HKEY hk;
    DWORD disp, v;
    LONG r = RegCreateKeyExA(HKEY_CURRENT_CONFIG,
        "System\\CurrentControlSet\\Services\\uniega\\Device0", 0, NULL, 0,
        KEY_ALL_ACCESS, NULL, &hk, &disp);
    Out("RegCreateKeyEx HKCC uniega = %ld disp=%lu\r\n", r, disp);
    if (r != 0)
        return;
    v = 4;   RegSetValueExA(hk, "DefaultSettings.BitsPerPel", 0, REG_DWORD, (BYTE *)&v, 4);
    v = 640; RegSetValueExA(hk, "DefaultSettings.XResolution", 0, REG_DWORD, (BYTE *)&v, 4);
    v = 350; RegSetValueExA(hk, "DefaultSettings.YResolution", 0, REG_DWORD, (BYTE *)&v, 4);
    v = 60;  RegSetValueExA(hk, "DefaultSettings.VRefresh", 0, REG_DWORD, (BYTE *)&v, 4);
    v = 0;   RegSetValueExA(hk, "DefaultSettings.Flags", 0, REG_DWORD, (BYTE *)&v, 4);
             RegSetValueExA(hk, "DefaultSettings.XPanning", 0, REG_DWORD, (BYTE *)&v, 4);
             RegSetValueExA(hk, "DefaultSettings.YPanning", 0, REG_DWORD, (BYTE *)&v, 4);
    RegCloseKey(hk);
}

/* "diag dll=<name>": set uniega's InstalledDisplayDrivers. */
static void SetDisplayDll(const char *name)
{
    HKEY hk;
    char buf[64];
    DWORD n = 0;
    LONG r;
    while (name[n] && name[n] != ' ' && n < 60) { buf[n] = name[n]; n++; }
    buf[n++] = 0;
    buf[n++] = 0;
    r = RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Services\\uniega\\Device0",
                      0, KEY_ALL_ACCESS, &hk);
    if (r == 0) {
        r = RegSetValueExA(hk, "InstalledDisplayDrivers", 0, REG_MULTI_SZ, (BYTE *)buf, n);
        RegCloseKey(hk);
    }
    Out("SetDisplayDll %s = %ld\r\n", buf, r);
}
void __stdcall Start(void)
{
    HDC hdc;
    TEXTMETRICA tm;
    RECT rc;
    DWORD dbu;
    BOOL b;
    HBRUSH hbr;
    int i;
    static const int sm[] = { SM_CXSCREEN, SM_CYSCREEN, SM_CYCAPTION, SM_CXFRAME,
                              SM_CYMENU, SM_CXICON, SM_CYICON, SM_CXCURSOR };
    static const char *smName[] = { "CXSCREEN", "CYSCREEN", "CYCAPTION", "CXFRAME",
                                    "CYMENU", "CXICON", "CYICON", "CXCURSOR" };
    static const int dc[] = { TECHNOLOGY, HORZRES, VERTRES, BITSPIXEL, PLANES,
                              NUMCOLORS, NUMBRUSHES, NUMPENS, NUMFONTS, RASTERCAPS,
                              TEXTCAPS, LOGPIXELSX, LOGPIXELSY, SIZEPALETTE, HORZSIZE, VERTSIZE };
    static const char *dcName[] = { "TECHNOLOGY", "HORZRES", "VERTRES", "BITSPIXEL", "PLANES",
                                    "NUMCOLORS", "NUMBRUSHES", "NUMPENS", "NUMFONTS", "RASTERCAPS",
                                    "TEXTCAPS", "LOGPIXELSX", "LOGPIXELSY", "SIZEPALETTE", "HORZSIZE", "VERTSIZE" };

    ghFile = CreateFileA("C:\\uniega_diag.txt", GENERIC_WRITE, FILE_SHARE_READ, NULL,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (ghFile == INVALID_HANDLE_VALUE)
        ExitProcess(1);

    Out("UniEGA diag, tick %lu\r\n", GetTickCount());
    {
        const char *c = GetCommandLineA();
        while (*c) { if (c[0] == 'h' && c[1] == 'k' && c[2] == 'c' && c[3] == 'c') { WriteHkcc(); break; }
                       if (c[0] == 'd' && c[1] == 'l' && c[2] == 'l' && c[3] == '=') { SetDisplayDll(c + 4); break; } c++; }
    }

    for (i = 0; i < sizeof(sm) / sizeof(sm[0]); i++)
        Out("SM_%s = %d\r\n", smName[i], GetSystemMetrics(sm[i]));

    hdc = GetDC(NULL);
    Out("GetDC(NULL) = %08lx  err=%lu\r\n", (DWORD)hdc, GetLastError());
    if (hdc) {
        for (i = 0; i < sizeof(dc) / sizeof(dc[0]); i++)
            Out("%s = %d\r\n", dcName[i], GetDeviceCaps(hdc, dc[i]));

        SelectObject(hdc, GetStockObject(SYSTEM_FONT));
        b = GetTextMetricsA(hdc, &tm);
        Out("GetTextMetrics(SYSTEM_FONT) ok=%d height=%ld avecx=%ld maxcx=%ld err=%lu\r\n",
            b, tm.tmHeight, tm.tmAveCharWidth, tm.tmMaxCharWidth, GetLastError());

        SetLastError(0);
        b = PatBlt(hdc, 0, 0, 100, 40, WHITENESS);
        Out("PatBlt WHITENESS ok=%d err=%lu\r\n", b, GetLastError());

        SetLastError(0);
        hbr = CreateSolidBrush(RGB(255, 0, 0));
        rc.left = 0; rc.top = 40; rc.right = 100; rc.bottom = 80;
        b = FillRect(hdc, &rc, hbr);
        Out("FillRect red ok=%d err=%lu\r\n", b, GetLastError());
        DeleteObject(hbr);

        SetLastError(0);
        b = TextOutA(hdc, 4, 84, "UniEGA diag", 11);
        Out("TextOut ok=%d err=%lu\r\n", b, GetLastError());
        GdiFlush();
        ReleaseDC(NULL, hdc);
    }

    {
        NONCLIENTMETRICSA ncm;
        ICONMETRICSA im;
        HKEY hk;
        char name[64];
        BYTE data[128];
        DWORD i2, cbName, cbData, type;

        ncm.cbSize = 340;   /* NT 4.0 size: no iPaddedBorderWidth */
        b = SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
        Out("NCM ok=%d border=%d scrollw=%d scrollh=%d capw=%d caph=%d smcapw=%d smcaph=%d menuw=%d menuh=%d capfont.h=%ld menufont.h=%ld msgfont.h=%ld\r\n",
            b, ncm.iBorderWidth, ncm.iScrollWidth, ncm.iScrollHeight, ncm.iCaptionWidth,
            ncm.iCaptionHeight, ncm.iSmCaptionWidth, ncm.iSmCaptionHeight, ncm.iMenuWidth,
            ncm.iMenuHeight, ncm.lfCaptionFont.lfHeight, ncm.lfMenuFont.lfHeight,
            ncm.lfMessageFont.lfHeight);
        im.cbSize = sizeof(im);
        b = SystemParametersInfoA(SPI_GETICONMETRICS, sizeof(im), &im, 0);
        Out("ICM ok=%d hspace=%d vspace=%d font.h=%ld\r\n", b, im.iHorzSpacing, im.iVertSpacing, im.lfFont.lfHeight);

        if (RegOpenKeyExA(HKEY_CURRENT_USER, "Control Panel\\Desktop\\WindowMetrics", 0, KEY_READ, &hk) == 0) {
            for (i2 = 0; ; i2++) {
                cbName = sizeof(name); cbData = sizeof(data);
                if (RegEnumValueA(hk, i2, name, &cbName, NULL, &type, data, &cbData) != 0)
                    break;
                if (type == REG_SZ)
                    Out("WM %s = \"%s\"\r\n", name, (char *)data);
                else
                    Out("WM %s type=%lu cb=%lu\r\n", name, type, cbData);
            }
            RegCloseKey(hk);
        } else {
            Out("WindowMetrics key not opened\r\n");
        }
    }

    {
        int k;
        for (k = 0; k < 42; k++)
            Out("SM[%d]=%d ", k, GetSystemMetrics(k));
        Out("\r\n");
    }
    {
        DEVMODEA dm;
        DWORD m;
        LONG cr;
        for (m = 0; m < 8; m++) {
            { BYTE *z = (BYTE *)&dm; UINT q; for (q = 0; q < sizeof(dm); q++) z[q] = 0; } dm.dmSize = 156;
            if (!EnumDisplaySettingsA(NULL, m, &dm)) { Out("EnumDisplaySettings(%lu) end err=%lu\r\n", m, GetLastError()); break; }
            Out("mode %lu: size=%u spec=%x fields=%08lx %lux%lux%lu @%lu flags=%lx\r\n", m, dm.dmSize, dm.dmSpecVersion, dm.dmFields,
                dm.dmPelsWidth, dm.dmPelsHeight, dm.dmBitsPerPel, dm.dmDisplayFrequency, dm.dmDisplayFlags);
        }
        { BYTE *z = (BYTE *)&dm; UINT q; for (q = 0; q < sizeof(dm); q++) z[q] = 0; } dm.dmSize = 156;
        if (EnumDisplaySettingsA(NULL, (DWORD)-2, &dm)) {
            Out("registry: fields=%08lx %lux%lux%lu @%lu flags=%lx\r\n", dm.dmFields, dm.dmPelsWidth, dm.dmPelsHeight, dm.dmBitsPerPel, dm.dmDisplayFrequency, dm.dmDisplayFlags);
            cr = ChangeDisplaySettingsA(&dm, CDS_TEST);
            Out("CDS_TEST(registry) = %ld\r\n", cr);
        } else Out("ENUM_REGISTRY_SETTINGS failed err=%lu\r\n", GetLastError());
        { BYTE *z = (BYTE *)&dm; UINT q; for (q = 0; q < sizeof(dm); q++) z[q] = 0; } dm.dmSize = 156;
        if (EnumDisplaySettingsA(NULL, (DWORD)-1, &dm))
            Out("current: fields=%08lx %lux%lux%lu @%lu\r\n", dm.dmFields, dm.dmPelsWidth, dm.dmPelsHeight, dm.dmBitsPerPel, dm.dmDisplayFrequency);
        else Out("ENUM_CURRENT_SETTINGS failed err=%lu\r\n", GetLastError());
        dm.dmSize = 156; dm.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT; dm.dmBitsPerPel = 4; dm.dmPelsWidth = 640; dm.dmPelsHeight = 350;
        Out("CDS_TEST(640x350x4) = %ld\r\n", ChangeDisplaySettingsA(&dm, CDS_TEST));
    }

    dbu = GetDialogBaseUnits();
    Out("DialogBaseUnits x=%u y=%u\r\n", LOWORD(dbu), HIWORD(dbu));

    GetWindowRect(GetDesktopWindow(), &rc);
    Out("Desktop window rc=(%ld,%ld,%ld,%ld)\r\n", rc.left, rc.top, rc.right, rc.bottom);
    Out("Foreground hwnd=%08lx\r\n", (DWORD)GetForegroundWindow());

    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\RunOnce");
    DumpKey(HKEY_CURRENT_USER, "HKCU", "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run");
    DumpKey(HKEY_CURRENT_USER, "HKCU", "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\RunOnce");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers\\InvalidDisplay");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers\\NewDisplay");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers\\DetectDisplay");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SYSTEM\\CurrentControlSet\\Services\\VgaSave\\Device0");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\FontDPI");
    DumpKey(HKEY_CURRENT_CONFIG, "HKCC", "Software\\Fonts");
    DumpKey(HKEY_CURRENT_CONFIG, "HKCC", "System\\CurrentControlSet\\Services\\uniega\\Device0");
    DumpKey(HKEY_CURRENT_CONFIG, "HKCC", "System\\CurrentControlSet\\Services\\VBoxVideo\\Device0");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SYSTEM\\CurrentControlSet\\Services\\uniega\\Device0");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SYSTEM\\CurrentControlSet\\Services\\VBoxVideo\\Device0");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "HARDWARE\\DEVICEMAP\\VIDEO");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts");
    DumpKey(HKEY_LOCAL_MACHINE, "HKLM", "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\GRE_Initialize");
    DumpKey(HKEY_CURRENT_USER, "HKCU", "Control Panel\\Desktop\\WindowMetrics");

    Out("Top-level windows:\r\n");
    EnumWindows(EnumProc, 0);
    Out("end\r\n");
    CloseHandle(ghFile);
    ExitProcess(0);
}
