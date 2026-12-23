/*
 * sizes.h - Windows 95 and later and NT 4.0 and later: smaller window parts and text for
 * desktops of less than 480 lines. These Windows versions draw the parts themselves, from
 * sizes and fonts that are the user's settings, so the driver has no say in it.
 *
 *   the user     sizes and fonts of title bars, menus, scroll bars and icons. They change
 *                at once. The old ones are kept in HKCU\Software\PreVGA\Sizes.
 *   the machine  our small font, and the names in FontSubstitutes that dialogs use for
 *                theirs: a dialog is as large as its font. The old ones are kept in
 *                HKLM\Software\PreVGA\Substitutes. Needs an administrator, and programs
 *                see it after a restart.
 *
 * Setup does the same through this program: uniconfig /small 350, /normal, or /fonts for
 * the machine's part alone.
 *
 * The font has only Western letters. With other code pages Small Fonts is used for the
 * parts, and dialogs stay as they are.
 */
#include "small.h"

#define SIZES_KEY "Software\\PreVGA\\Sizes"
#define SUBST_KEY "Software\\PreVGA\\Substitutes"
#define SMALL_FACE "PreVGA Small"
#define SMALL_NAME "PreVGA Small (All res)"

static const char *gaSubst[] = { "MS Shell Dlg", "MS Shell Dlg 2", "MS Sans Serif", "Helv" };
#define SUBSTS (sizeof(gaSubst) / sizeof(gaSubst[0]))

static const char *gaSmallFile[2] = { "pvsmal10.fon", "pvsmal8.fon" };  /* 10 and 8 lines */

static const char *NtKey(const char *sub)
{
    static char key[80];

    wsprintfA(key, "Software\\Microsoft\\Windows%s\\CurrentVersion\\%s", gWin9x ? "" : " NT", sub);
    return key;
}

static void FontPath(char *path, int i)
{
    GetWindowsDirectoryA(path, MAX_PATH - 24);
    lstrcatA(path, "\\Fonts\\");
    lstrcatA(path, gaSmallFile[i]);
}

/* Writes the font file if it is not there. */
static LONG WriteFont(const char *path, int i)
{
    static BYTE ajFonts[SMALL_10 + SMALL_8];
    const BYTE *pj = gajSmall;
    BYTE *pjOut = ajFonts, *pjEnd = ajFonts + sizeof(ajFonts);
    DWORD cb = i ? SMALL_8 : SMALL_10, done, flags = 1, v, n;
    HANDLE hFile;
    LONG err = 0;

    while (pjOut < pjEnd) {                     /* LZSS */
        if (flags == 1)
            flags = *pj++ | 0x100;
        if (flags & 1) {
            v = pj[0] | (pj[1] << 8);
            pj += 2;
            for (n = (v & 15) + 3; n && pjOut < pjEnd; n--, pjOut++)
                *pjOut = pjOut[-(int)(v >> 4) - 1];
        } else {
            *pjOut++ = *pj++;
        }
        flags >>= 1;
    }
    if (GetFileAttributesA(path) != 0xFFFFFFFF)
        return 0;
    hFile = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
        return GetLastError();
    if (!WriteFile(hFile, ajFonts + (i ? SMALL_10 : 0), cb, &done, NULL) || done != cb)
        err = GetLastError() ? GetLastError() : ERROR_DISK_FULL;
    CloseHandle(hFile);
    if (err)
        DeleteFileA(path);
    return err;
}

/* One name in FontSubstitutes. value NULL: remove it. */
static void Substitute(HKEY hKey, const char *name, const char *value)
{
    if (gWin9x)
        WriteProfileStringA("FontSubstitutes", name, value);
    else if (value)
        RegSetValueExA(hKey, name, 0, REG_SZ, (const BYTE *)value, lstrlenA(value) + 1);
    else
        RegDeleteValueA(hKey, name);
}

/* The machine's part; which: 0 or 1 for the small font, -1 for what was before. */
static LONG SetDialogFont(int which)
{
    static char path[MAX_PATH], text[LF_FACESIZE * 2 + 8];
    HKEY hSub = NULL, hOld, hFonts;
    DWORD i, n, cb, disp;
    LONG err;

    if (which < 0 && RegOpenKeyExA(HKEY_LOCAL_MACHINE, SUBST_KEY, 0, KEY_READ, &hOld))
        return 0;                               /* never changed */
    if (which < 0)
        RegCloseKey(hOld);
    err = RegOpenKeyExA(HKEY_LOCAL_MACHINE, NtKey("Fonts"), 0, KEY_SET_VALUE, &hFonts);
    if (err)
        return err;
    if (!gWin9x)
        err = RegOpenKeyExA(HKEY_LOCAL_MACHINE, NtKey("FontSubstitutes"), 0,
                            KEY_QUERY_VALUE | KEY_SET_VALUE, &hSub);
    if (err == 0 && which >= 0) {
        FontPath(path, which);
        err = WriteFont(path, which);
    }
    if (err == 0)
        err = RegCreateKeyExA(HKEY_LOCAL_MACHINE, SUBST_KEY, 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                              &hOld, &disp);
    if (err == 0) {
        for (i = 0; i < SUBSTS; i++) {
            text[0] = 0;
            cb = sizeof(text);
            if (which >= 0) {
                if (gWin9x)
                    GetProfileStringA("FontSubstitutes", gaSubst[i], "", text, sizeof(text));
                else if (RegQueryValueExA(hSub, gaSubst[i], NULL, NULL, (BYTE *)text, &cb))
                    text[0] = 0;
                if (lstrcmpiA(text, SMALL_FACE) == 0)
                    continue;
                RegSetValueExA(hOld, gaSubst[i], 0, REG_SZ, (BYTE *)text, lstrlenA(text) + 1);
                Substitute(hSub, gaSubst[i], SMALL_FACE);
            } else if (RegQueryValueExA(hOld, gaSubst[i], NULL, NULL, (BYTE *)text, &cb) == 0) {
                Substitute(hSub, gaSubst[i], text[0] ? text : NULL);
            }
        }
        RegCloseKey(hOld);
        for (i = 0; i < 2; i++)                 /* only one of the two at a time */
            if ((int)i != which) {
                FontPath(path, i);
                for (n = 0; n < 8 && RemoveFontResourceA(path); n++) ;
            }
        if (which >= 0) {
            FontPath(path, which);
            RegSetValueExA(hFonts, SMALL_NAME, 0, REG_SZ, (const BYTE *)gaSmallFile[which],
                           lstrlenA(gaSmallFile[which]) + 1);
            RemoveFontResourceA(path);
            AddFontResourceA(path);
        } else {
            RegDeleteValueA(hFonts, SMALL_NAME);
            RegDeleteKeyA(HKEY_LOCAL_MACHINE, SUBST_KEY);
        }
    }
    if (hSub)
        RegCloseKey(hSub);
    RegCloseKey(hFonts);
    return err;
}

static void SmallFont(LOGFONTA *lf, int lines, BOOL ours)
{
    lf->lfHeight = lines;
    lf->lfWidth = 0;
    if (lf->lfWeight > 400)
        lf->lfWeight = 700;
    if (ours)
        lf->lfCharSet = ANSI_CHARSET;
    lf->lfPitchAndFamily = FF_SWISS | VARIABLE_PITCH;
    lstrcpyA(lf->lfFaceName, ours ? SMALL_FACE : "Small Fonts");
}

/* Without the field that Vista added, which older versions refuse. */
#define NC_SIZE (FIELD_OFFSET(NONCLIENTMETRICSA, lfMessageFont) + sizeof(LOGFONTA))
/* Not with SPIF_SENDCHANGE: that waits for every window, also one that hangs. */
static void Tell(UINT what)
{
    DWORD_PTR r;

    SendMessageTimeoutA(HWND_BROADCAST, WM_SETTINGCHANGE, what, (LPARAM)"WindowMetrics",
                        SMTO_ABORTIFHUNG, 2000, &r);
}

static void Set(NONCLIENTMETRICSA *nc, ICONMETRICSA *ic)
{
    SystemParametersInfoA(SPI_SETNONCLIENTMETRICS, NC_SIZE, nc, SPIF_UPDATEINIFILE);
    SystemParametersInfoA(SPI_SETICONMETRICS, sizeof(*ic), ic, SPIF_UPDATEINIFILE);
    Tell(SPI_SETNONCLIENTMETRICS);
    Tell(SPI_SETICONMETRICS);
}

/* The user's part. lines: the height of the desktop; 480: back to what was before. */
static void SetParts(DWORD lines, BOOL ours)
{
    NONCLIENTMETRICSA nc;
    ICONMETRICSA ic;
    DWORD cb = NC_SIZE, cbIc = sizeof(ic), disp;
    BOOL cga = lines < 300, saved;
    HKEY hKey;
    int h = cga ? 8 : 10;

    if (RegCreateKeyExA(HKEY_CURRENT_USER, SIZES_KEY, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hKey, &disp))
        return;
    saved = RegQueryValueExA(hKey, "Parts", NULL, NULL, (BYTE *)&nc, &cb) == 0 && cb == NC_SIZE &&
            RegQueryValueExA(hKey, "Icons", NULL, NULL, (BYTE *)&ic, &cbIc) == 0 && cbIc == sizeof(ic);
    if (lines >= 480) {
        if (saved)
            Set(&nc, &ic);
        RegCloseKey(hKey);
        RegDeleteKeyA(HKEY_CURRENT_USER, SIZES_KEY);
        RegDeleteKeyA(HKEY_CURRENT_USER, "Software\\PreVGA");
        return;
    }
    if (!saved) {
        nc.cbSize = NC_SIZE;
        ic.cbSize = sizeof(ic);
        if (SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, NC_SIZE, &nc, 0) &&
            SystemParametersInfoA(SPI_GETICONMETRICS, sizeof(ic), &ic, 0)) {
            RegSetValueExA(hKey, "Parts", 0, REG_BINARY, (BYTE *)&nc, NC_SIZE);
            RegSetValueExA(hKey, "Icons", 0, REG_BINARY, (BYTE *)&ic, sizeof(ic));
            saved = TRUE;
        }
    }
    RegCloseKey(hKey);
    if (!saved)
        return;
    nc.iBorderWidth = 1;
    nc.iScrollWidth = cga ? 14 : 13;
    nc.iScrollHeight = cga ? 9 : 12;
    nc.iCaptionWidth = cga ? 14 : 14;
    nc.iCaptionHeight = cga ? 10 : 13;
    nc.iSmCaptionWidth = 12;
    nc.iSmCaptionHeight = cga ? 9 : 11;
    nc.iMenuWidth = nc.iCaptionWidth;
    nc.iMenuHeight = cga ? 9 : 12;
    SmallFont(&nc.lfCaptionFont, h, ours);
    SmallFont(&nc.lfSmCaptionFont, h, ours);
    SmallFont(&nc.lfMenuFont, h, ours);
    SmallFont(&nc.lfStatusFont, h, ours);
    SmallFont(&nc.lfMessageFont, h, ours);
    ic.iVertSpacing = cga ? 44 : 56;
    SmallFont(&ic.lfFont, h, ours);
    Set(&nc, &ic);
}

static LONG SetDialogs(DWORD lines)
{
    if (lines >= 480)
        return SetDialogFont(-1);
    return GetACP() == 1252 ? SetDialogFont(lines < 300) : 0;
}

/* Vista and 7: the machine's part, by us started again as administrator. Windows asks. */
static LONG ElevateDialogs(HWND hwnd, DWORD lines)
{
    typedef BOOL (WINAPI *PFN_EXEC)(SHELLEXECUTEINFOA *);
    static char self[MAX_PATH], args[24];
    PFN_EXEC pfn = (PFN_EXEC)GetProcAddress(LoadLibraryA("shell32.dll"), "ShellExecuteExA");
    SHELLEXECUTEINFOA se;
    DWORD code = ERROR_ACCESS_DENIED;

    Clear(&se, sizeof(se));
    se.cbSize = sizeof(se);
    se.fMask = SEE_MASK_NOCLOSEPROCESS;
    se.hwnd = hwnd;
    se.lpVerb = "runas";
    GetModuleFileNameA(NULL, self, sizeof(self));
    wsprintfA(args, "/fonts %lu", lines);
    se.lpFile = self;
    se.lpParameters = args;
    if (pfn && pfn(&se) && se.hProcess) {
        WaitForSingleObject(se.hProcess, 30000);
        GetExitCodeProcess(se.hProcess, &code);
        CloseHandle(se.hProcess);
    }
    return code;
}

/* Both parts. hwnd NULL: ask nothing. Returns the error of the machine's part. */
static LONG SetSizes(HWND hwnd, DWORD lines)
{
    LONG err;

    if (lines >= 480)                           /* before the font goes */
        SetParts(480, FALSE);
    err = SetDialogs(lines);
    if (err == ERROR_ACCESS_DENIED && hwnd && !gWin9x && LOBYTE(LOWORD(GetVersion())) >= 6)
        err = ElevateDialogs(hwnd, lines);
    if (lines < 480)
        SetParts(lines, err == 0 && GetACP() == 1252);
    return err;
}

/* Has this user small parts now? */
static BOOL SmallNow(void)
{
    HKEY hKey;

    if (RegOpenKeyExA(HKEY_CURRENT_USER, SIZES_KEY, 0, KEY_READ, &hKey))
        return FALSE;
    RegCloseKey(hKey);
    return TRUE;
}
