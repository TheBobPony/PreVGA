/*
 * uniconfig.exe - chooses the colours and the size of the PreVGA desktop. The same
 * source makes two programs, to save room on the floppy: uniconf3.exe (NT3X defined) for
 * NT 3.1 to 3.51, and uniconfig.exe for the others. build.cmd marks them for version
 * 3.10, because Windows NT 3.x refuses programs marked for a later one.
 *
 *   NT 4.0 and later   colours and size, changed at once, except that NT 4.0 must restart
 *                      between 16 colours and full colour. The same as the Settings page
 *                      of Display Properties, which does not fit on 350 or 200 lines.
 *   NT 3.1 to 3.51     size only, from the registry, used after a restart. These Windows
 *                      versions have no full colour here. The fonts change with the size.
 *   95, 98 and ME      colours (not on a CGA, which has only 16 there) and size. The size is in SYSTEM.INI, used after a restart.
 *                      Colours change at once if Windows can do it, which it never does
 *                      to or from 16 colours. The driver tells who it is.
 *
 * On 95 to ME and NT 3.x the file is called uniconfg.exe: NT 3.1 has no long names on
 * FAT disks, and the INF installer of 95 does not know them.
 *
 * Without scrolling, window parts and text are smaller too: fonts3.h for NT 3.x, sizes.h
 * for the others.
 *
 * It stays on top, and works only while a PreVGA driver runs. No C runtime.
 */
#include <windows.h>
#include <shellapi.h>
#include "uniconfig.h"

#define TITLE "PreVGA UniConfig"

typedef struct {
    const char *name;           /* service and driver file */
    DWORD cx;
    DWORD cyPlain;              /* lines on the screen; 0: only the 480 line desktop */
} DRIVER;

static const DRIVER gaDrivers[] = {     /* order: see PV_QUERY in src\win9x\driver.c */
    { "uniega", 640, 350 }, { "unisega", 640, 0 }, { "unicga", 640, 200 }, { "unipcp", 640, 200 },
    { "unitga", 640, 200 }, { "uniherc", 720, 348 }, { "unimda", 640, 0 }
};
#define DRIVERS (sizeof(gaDrivers) / sizeof(gaDrivers[0]))

static const DWORD gaBpp[3] = { 32, 16, 4 };    /* order of the buttons */
static const DRIVER *gDrv;
#ifdef NT3X
#define gNt3   TRUE
#define gWin9x FALSE
#define gNt4   FALSE
#else
#define gNt3   FALSE
static BOOL gWin9x, gNt4;
#endif
static DWORD gcyListed;         /* height of the plain desktop in the list of modes */

/* Windows NT 3.1 does not have these, so they are looked up. */
typedef BOOL (WINAPI *PFN_ENUM)(LPCSTR, DWORD, DEVMODEA *);
typedef LONG (WINAPI *PFN_CHANGE)(DEVMODEA *, DWORD);
static PFN_ENUM gpfnEnum;
static PFN_CHANGE gpfnChange;

static void Clear(void *p, DWORD n)
{
    volatile BYTE *b = (volatile BYTE *)p;
    while (n--) *b++ = 0;
}

/*
 * Keeps our windows above all others. MB_TOPMOST cannot do it: in a program marked for
 * 3.10 it means a service's message.
 */
static LRESULT CALLBACK OnTop(int code, WPARAM wp, LPARAM lp)
{
    if (code == HCBT_ACTIVATE)
        SetWindowPos((HWND)wp, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return CallNextHookEx(NULL, code, wp, lp);
}

static int Say(HWND hwnd, const char *text, UINT flags)
{
    HWND owner = NULL;
    int r;

    /* A message without an owner does not stay on top on newer systems. */
    if (hwnd == NULL)
        hwnd = owner = CreateWindowExA(WS_EX_TOPMOST, "STATIC", "", WS_POPUP,
                                       GetSystemMetrics(SM_CXSCREEN) / 2,
                                       GetSystemMetrics(SM_CYSCREEN) / 2, 0, 0,
                                       NULL, NULL, NULL, NULL);
    r = MessageBoxA(hwnd, text, TITLE, flags | MB_SETFOREGROUND);
    if (owner)
        DestroyWindow(owner);
    return r;
}

/* ------------------------------------------------------------------------ */
/* Windows NT 4.0 and later: the list of modes.                              */

static BOOL Mode(DWORD i, DEVMODEA *dm)
{
    Clear(dm, sizeof(*dm));
    dm->dmSize = sizeof(*dm);
    return gpfnEnum != NULL && gpfnEnum(NULL, i, dm);
}

/* 95, 98 and ME: the colours in use, and those chosen for the next start. */
static DWORD Bpp9x(void)
{
    HDC hdc = GetDC(NULL);
    DWORD bpp = GetDeviceCaps(hdc, BITSPIXEL) * GetDeviceCaps(hdc, PLANES);

    ReleaseDC(NULL, hdc);
    return bpp;
}

static DWORD SavedBpp9x(void)
{
    char text[16];
    DWORD bpp = 0, cb = sizeof(text), i;
    HKEY hKey;

    Clear(text, sizeof(text));
    if (RegOpenKeyExA(HKEY_CURRENT_CONFIG, "Display\\Settings", 0, KEY_READ, &hKey) == 0) {
        if (RegQueryValueExA(hKey, "BitsPerPixel", NULL, NULL, (BYTE *)text, &cb) == 0)
            for (i = 0; text[i] >= '0' && text[i] <= '9' && i < 4; i++)
                bpp = bpp * 10 + text[i] - '0';
        RegCloseKey(hKey);
    }
    return bpp ? bpp : Bpp9x();
}

static LONG SaveBpp9x(DWORD bpp)
{
    char text[16];
    HKEY hKey;
    LONG err = RegCreateKeyA(HKEY_CURRENT_CONFIG, "Display\\Settings", &hKey);

    if (err)
        return err;
    wsprintfA(text, "%lu", bpp);
    err = RegSetValueExA(hKey, "BitsPerPixel", 0, REG_SZ, (BYTE *)text, lstrlenA(text) + 1);
    if (err == 0) {
        wsprintfA(text, "%lu,480", gDrv->cx);
        err = RegSetValueExA(hKey, "Resolution", 0, REG_SZ, (BYTE *)text, lstrlenA(text) + 1);
        /* ME does not give the driver these values once the card has been changed. */
        wsprintfA(text, "%lu", bpp);
        WritePrivateProfileStringA("display", "bpp", text, "system.ini");
        WritePrivateProfileStringA(NULL, NULL, NULL, "system.ini");
    }
    RegCloseKey(hKey);
    return err;
}

static BOOL Available(DWORD bpp, DWORD cy)
{
    DEVMODEA dm;
    DWORD i;

    for (i = 0; Mode(i, &dm); i++)
        if (dm.dmBitsPerPel == bpp && dm.dmPelsWidth == gDrv->cx && dm.dmPelsHeight == cy)
            return TRUE;
    return FALSE;
}

/* ------------------------------------------------------------------------ */
/* The driver and its saved settings.                                        */

/* Is there no choice of colours? */
static BOOL SizeOnly(void)
{
    return gNt3 || (gWin9x && (lstrcmpA(gDrv->name, "unicga") == 0 ||
                               lstrcmpA(gDrv->name, "unimda") == 0));
}

#define DEVICE_KEY "System\\CurrentControlSet\\Services\\%s\\Device0"

/* Is there \name\ in text? Ignores case. */
static BOOL Contains(const char *text, const char *name)
{
    char part[16];
    int n = lstrlenA(name), i;

    for (; *text; text++) {
        for (i = 0; i < n + 2 && text[i]; i++)
            part[i] = text[i];
        if (i < n + 2)
            return FALSE;
        part[n + 1] = 0;
        if (part[0] == '\\' && text[n + 1] == '\\' && lstrcmpiA(part + 1, name) == 0)
            return TRUE;
    }
    return FALSE;
}

/* The PreVGA driver that runs the screen now, or NULL. */
static const DRIVER *Running(void)
{
    static char service[512];
    DEVMODEA dm;
    DWORD i, cb = sizeof(service);
    HKEY hKey;
    HDC hdc;
    int n;

    if (gWin9x) {                       /* a private question to the driver itself */
        i = PV_QUERY;
        hdc = GetDC(NULL);
        n = ExtEscape(hdc, QUERYESCSUPPORT, sizeof(i), (LPCSTR)&i, 0, NULL);
        ReleaseDC(NULL, hdc);
        n -= PV_ANSWER;
        return n >= 0 && n < DRIVERS ? &gaDrivers[n] : NULL;
    }
    if (gNt3) {                         /* which service drives the screen */
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Hardware\\DeviceMap\\Video", 0, KEY_READ, &hKey))
            return NULL;
        if (RegQueryValueExA(hKey, "\\Device\\Video0", NULL, NULL, (BYTE *)service, &cb))
            service[0] = 0;
        RegCloseKey(hKey);
        for (i = 0; i < DRIVERS; i++)
            if (Contains(service, gaDrivers[i].name))
                return &gaDrivers[i];
        return NULL;
    }
    if (Mode(ENUM_CURRENT_SETTINGS, &dm))
        for (i = 0; i < DRIVERS; i++)
            if (lstrcmpiA((char *)dm.dmDeviceName, gaDrivers[i].name) == 0)
                return &gaDrivers[i];
    return NULL;
}

/* 95, 98, ME and NT 3.x: is the plain desktop chosen? */
static BOOL PlainSaved(void)
{
    char key[80];
    DWORD y = 480, cb = sizeof(y);
    HKEY hKey;

    if (gWin9x)
        return GetPrivateProfileIntA("PreVGA", "Scroll", 1, "system.ini") == 0;
    wsprintfA(key, DEVICE_KEY, gDrv->name);
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &hKey))
        return FALSE;
    RegQueryValueExA(hKey, "DefaultSettings.YResolution", NULL, NULL, (BYTE *)&y, &cb);
    RegCloseKey(hKey);
    return y != 480;
}

#ifdef NT3X
#include "..\setup\fonts3.h"
#else
#define SetFonts3(lines) 0
#endif

static LONG SavePlain(BOOL plain)
{
    char key[80];
    DWORD y = plain ? gDrv->cyPlain : 480;
    HKEY hKey;
    LONG err;

    if (gWin9x) {
        if (!WritePrivateProfileStringA("PreVGA", "Scroll", plain ? "0" : "1", "system.ini"))
            return ERROR_ACCESS_DENIED;
        WritePrivateProfileStringA(NULL, NULL, NULL, "system.ini");
        return 0;
    }
    wsprintfA(key, DEVICE_KEY, gDrv->name);
    err = RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_SET_VALUE, &hKey);
    if (err)
        return err;
    err = RegSetValueExA(hKey, "DefaultSettings.YResolution", 0, REG_DWORD, (BYTE *)&y, sizeof(y));
    RegCloseKey(hKey);
    if (err == 0)
        err = SetFonts3(y);
    return err;
}

#ifndef NT3X
#include "sizes.h"
#else
#define SetDialogs(lines)     0
#define SetSizes(hwnd, lines) 0
#define SmallNow()            FALSE
#endif

/* setup.exe starts us with /small <lines> or /normal; /fonts: see sizes.h. No windows. */
static void Command(void)
{
    const char *p = GetCommandLineA();
    DWORD lines = 0;
    char cmd;

    for (; *p && !(p[0] == ' ' && p[1] == '/'); p++) ;
    if (*p == 0)
        return;
    cmd = p[2];
    if (cmd != 's' && cmd != 'n' && cmd != 'f')
        return;
    for (; *p; p++)
        if (*p >= '0' && *p <= '9')
            lines = lines * 10 + *p - '0';
    if (lines == 0)
        lines = 480;
    ExitProcess(gNt3 ? 0 : cmd == 'f' ? SetDialogs(lines) : SetSizes(NULL, lines));
}

/* ------------------------------------------------------------------------ */

static void AskRestart(HWND hwnd)
{
    HANDLE hTok;
    TOKEN_PRIVILEGES tp;

    if (Say(hwnd, "Windows must restart to use all new settings.\n\nRestart now?",
            MB_ICONQUESTION | MB_YESNO) != IDYES)
        return;
    if (!gWin9x && OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hTok)) {
        LookupPrivilegeValueA(NULL, "SeShutdownPrivilege", &tp.Privileges[0].Luid);
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(hTok, FALSE, &tp, 0, NULL, NULL);
        CloseHandle(hTok);
    }
    ExitWindowsEx(EWX_REBOOT, 0);
}

/* NT 4.0 and later: window parts and text for the chosen desktop, if they are not yet. */
static void Resize(HWND hwnd, BOOL plain, BOOL restart)
{
    if (gDrv->cyPlain && plain != SmallNow() && SetSizes(hwnd, plain ? gDrv->cyPlain : 480) == 0)
        restart = TRUE;                         /* for the text in dialogs */
    if (restart)
        AskRestart(hwnd);
}

/* TRUE: done, the window can close. */
static BOOL Apply(HWND hwnd, DWORD bpp, BOOL plain)
{
    DEVMODEA dm;
    LONG r;

    if (gWin9x || gNt3) {
        BOOL size = plain != PlainSaved(), color = gWin9x && bpp != SavedBpp9x();

        if (gWin9x && plain != SmallNow()) {
            SetSizes(hwnd, plain ? gDrv->cyPlain : 480);
            size = TRUE;
        }
        if (!size && !color)
            return TRUE;
        r = 0;
        if (color && !size && bpp != Bpp9x() && gpfnChange) {
            Clear(&dm, sizeof(dm));             /* can Windows do it at once? */
            dm.dmSize = sizeof(dm);
            dm.dmBitsPerPel = bpp;
            dm.dmPelsWidth = gDrv->cx;
            dm.dmPelsHeight = 480;
            dm.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT;
            if (gpfnChange(&dm, CDS_UPDATEREGISTRY) == DISP_CHANGE_SUCCESSFUL && Bpp9x() == bpp)
                return TRUE;
        }
        if (color)
            r = SaveBpp9x(bpp);
        if (r == 0 && size)
            r = SavePlain(plain);
        if (r) {
            Say(hwnd, r == ERROR_ACCESS_DENIED ?
                "The setting could not be saved. Please log on as an administrator." :
                "The setting could not be saved.", MB_ICONERROR);
            return FALSE;
        }
        AskRestart(hwnd);
        return TRUE;
    }

    if (!Mode(ENUM_CURRENT_SETTINGS, &dm) || gpfnChange == NULL)
        return FALSE;
    /* On NT 4.0 another choice may be saved, waiting for a restart. */
    if (!gNt4 && dm.dmBitsPerPel == bpp && (dm.dmPelsHeight != 480) == plain) {
        Resize(hwnd, plain, FALSE);
        return TRUE;
    }
    dm.dmBitsPerPel = bpp;
    dm.dmPelsWidth = gDrv->cx;
    dm.dmPelsHeight = plain ? gcyListed : 480;
    dm.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
    r = gpfnChange(&dm, CDS_UPDATEREGISTRY);
    /* NT 4.0 does not switch between 16 colours and full colour while it runs. */
    if (gNt4 && r == DISP_CHANGE_FAILED &&
        gpfnChange(&dm, CDS_UPDATEREGISTRY | CDS_NORESET) == DISP_CHANGE_SUCCESSFUL)
        r = DISP_CHANGE_RESTART;
    if (r == DISP_CHANGE_SUCCESSFUL || r == DISP_CHANGE_RESTART)
        Resize(hwnd, plain, r == DISP_CHANGE_RESTART);
    else
        Say(hwnd, "The screen could not be changed.", MB_ICONERROR);
    return r == DISP_CHANGE_SUCCESSFUL || r == DISP_CHANGE_RESTART;
}

static INT_PTR CALLBACK DlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    BOOL live = !gWin9x && !gNt3, plain;
    DEVMODEA cur;
    char sz[64];
    DWORD bpp;
    RECT rc;
    int i;

    switch (msg) {
    case WM_INITDIALOG:
        if (live) {
            if (!Mode(ENUM_CURRENT_SETTINGS, &cur))
                return TRUE;
            plain = cur.dmPelsHeight != 480;
            for (i = 0; i < 3; i++) {
                if (cur.dmBitsPerPel == gaBpp[i])
                    CheckRadioButton(hwnd, IDC_32, IDC_4, IDC_32 + i);
                EnableWindow(GetDlgItem(hwnd, IDC_32 + i), Available(gaBpp[i], 480));
            }
        } else {
            plain = gDrv->cyPlain != 0 && PlainSaved();
            bpp = gWin9x ? SavedBpp9x() : 0;
            for (i = 0; !SizeOnly() && i < 3; i++)   /* none of them: 256 colours */
                if (bpp == gaBpp[i])
                    CheckRadioButton(hwnd, IDC_32, IDC_4, IDC_32 + i);
        }
        if (gDrv->cyPlain) {                    /* else IDD_COLOR, without these */
            CheckRadioButton(hwnd, IDC_480, IDC_PLAIN, plain ? IDC_PLAIN : IDC_480);
            wsprintfA(sz, "%lu x 480, &scrolls with the mouse", gDrv->cx);
            SetDlgItemTextA(hwnd, IDC_480, sz);
            wsprintfA(sz, "%lu x %lu native, &no scrolling", gDrv->cx, gDrv->cyPlain);
            SetDlgItemTextA(hwnd, IDC_PLAIN, sz);
        }
        GetWindowRect(hwnd, &rc);               /* NT 3.x has no DS_CENTER */
        SetWindowPos(hwnd, HWND_TOPMOST, (GetSystemMetrics(SM_CXSCREEN) - (rc.right - rc.left)) / 2,
                     (GetSystemMetrics(SM_CYSCREEN) - (rc.bottom - rc.top)) / 2, 0, 0, SWP_NOSIZE);
        SetForegroundWindow(hwnd);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL)
            EndDialog(hwnd, 0);
        if (LOWORD(wp) == IDOK) {
            bpp = 4;
            if (live && Mode(ENUM_CURRENT_SETTINGS, &cur))
                bpp = cur.dmBitsPerPel;
            if (gWin9x)
                bpp = SavedBpp9x();
            for (i = 0; !SizeOnly() && i < 3; i++)
                if (IsDlgButtonChecked(hwnd, IDC_32 + i))
                    bpp = gaBpp[i];
            if (Apply(hwnd, bpp, gDrv->cyPlain != 0 && IsDlgButtonChecked(hwnd, IDC_PLAIN)))
                EndDialog(hwnd, 0);
        }
        return TRUE;
    }
    return FALSE;
}

void __stdcall Start(void)
{
    DWORD ver = GetVersion();
    HMODULE hUser = GetModuleHandleA("user32.dll");

#ifndef NT3X
    gWin9x = (ver & 0x80000000) != 0;
    gNt4 = !gWin9x && LOBYTE(LOWORD(ver)) == 4;
#endif
    Command();
    gpfnEnum = (PFN_ENUM)GetProcAddress(hUser, "EnumDisplaySettingsA");
    gpfnChange = (PFN_CHANGE)GetProcAddress(hUser, "ChangeDisplaySettingsA");
    SetWindowsHookExA(WH_CBT, OnTop, NULL, GetCurrentThreadId());

    gDrv = Running();
    if (gDrv == NULL) {
        Say(NULL, "No PreVGA display driver is running.\n\n"
            "Install one with PreVGA setup. If you just did, restart Windows first.", MB_ICONERROR);
        ExitProcess(1);
    }
    if (SizeOnly() && gDrv->cyPlain == 0) {           /* setup does not install us for these */
        Say(NULL, "This display driver has nothing to choose on this version of Windows.",
            MB_ICONINFORMATION);
        ExitProcess(0);
    }
    /* NT 4.0's Display applet refuses modes under 640x480: see DrvGetModes. */
    gcyListed = gNt4 ? 481 : gDrv->cyPlain;
    ExitProcess(DialogBoxParamA(GetModuleHandleA(NULL),
                                MAKEINTRESOURCEA(SizeOnly() ? IDD_SIZE : gDrv->cyPlain ? IDD_MAIN : IDD_COLOR),
                                NULL, DlgProc, 0) == -1);
}
