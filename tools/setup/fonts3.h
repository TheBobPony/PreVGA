/*
 * fonts3.h - Windows NT 3.x: the system fonts for the size of the desktop. Used by
 * setup.c and uniconfig.c; inf\nt3\oemsetup.inf does the same.
 *
 * On a desktop of less than 480 lines the driver has smaller window parts, which need
 * smaller fonts: pvsys12.fon and pvfix12.fon, or pvsys8.fon and pvfix8.fon for 200
 * lines. Windows reads their names at startup. The names it had before are kept in
 * HKLM\Software\PreVGA\Fonts.
 */
#define GRE_KEY   "Software\\Microsoft\\Windows NT\\CurrentVersion\\GRE_Initialize"
#define FONTS_KEY "Software\\PreVGA\\Fonts"

static const char *gaFontValue[2] = { "FONTS.FON", "FIXEDFON.FON" };
static const char *gaFontUsual[2] = { "vgasys.fon", "vgafix.fon" };
static const char *gaFontSmall[4] = { "pvsys12.fon", "pvfix12.fon", "pvsys8.fon", "pvfix8.fon" };

static BOOL FontIsOurs(const char *name)
{
    int i;

    for (i = 0; i < 4; i++)
        if (lstrcmpiA(name, gaFontSmall[i]) == 0)
            return TRUE;
    return FALSE;
}

/* lines: the height of the desktop. Small fonts are only set if their files exist. */
static LONG SetFonts3(DWORD lines)
{
    static char now[MAX_PATH], path[MAX_PATH];
    const char *want[2];
    DWORD cb, type, disp;
    HKEY hGre, hOld;
    LONG err;
    int i;

    for (i = 0; i < 2 && lines < 480; i++) {
        want[i] = gaFontSmall[(lines < 300 ? 2 : 0) + i];
        GetSystemDirectoryA(path, sizeof(path) - 16);
        lstrcatA(path, "\\");
        lstrcatA(path, want[i]);
        if (GetFileAttributesA(path) == 0xFFFFFFFF)
            lines = 480;
    }
    err = RegOpenKeyExA(HKEY_LOCAL_MACHINE, GRE_KEY, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &hGre);
    if (err)
        return err;
    err = RegCreateKeyExA(HKEY_LOCAL_MACHINE, FONTS_KEY, 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                          &hOld, &disp);
    if (err) {
        RegCloseKey(hGre);
        return err;
    }
    for (i = 0; i < 2 && err == 0; i++) {
        cb = sizeof(now);
        if (RegQueryValueExA(hGre, gaFontValue[i], NULL, &type, (BYTE *)now, &cb))
            now[0] = 0;
        if (lines < 480) {
            if (now[0] && !FontIsOurs(now))         /* Windows' own: remember it */
                err = RegSetValueExA(hOld, gaFontValue[i], 0, REG_SZ, (BYTE *)now, lstrlenA(now) + 1);
        } else {
            if (!FontIsOurs(now))
                continue;
            cb = sizeof(now);
            if (RegQueryValueExA(hOld, gaFontValue[i], NULL, &type, (BYTE *)now, &cb) ||
                now[0] == 0 || FontIsOurs(now))
                lstrcpyA(now, gaFontUsual[i]);
            want[i] = now;
        }
        if (err == 0)
            err = RegSetValueExA(hGre, gaFontValue[i], 0, REG_SZ, (const BYTE *)want[i],
                                 lstrlenA(want[i]) + 1);
    }
    RegCloseKey(hOld);
    RegCloseKey(hGre);
    return err;
}
