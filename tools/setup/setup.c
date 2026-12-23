/*
 * setup.exe - installs a PreVGA driver on Windows 95, 98, ME, NT 3.x, NT 4.0,
 * 2000, XP and later. The disc has a folder for each kind of Windows (win9x, nt3,
 * nt4, nt5) with the drivers for all cards; the program finds the folder and asks
 * which card there is.
 *
 * Windows 2000 and later: puts the INF on the system's VGA-compatible display
 * adapter with UpdateDriverForPlugAndPlayDevices from newdev.dll. Windows shows
 * its usual "driver not signed" question; answer Continue/Yes to install.
 *
 * Windows NT 4.0 has no Plug and Play, so there the program does what Control
 * Panel > Display > Display Type > Have Disk does: it runs the INF's sections
 * through SetupAPI and disables the display driver used before.
 *
 * Windows 98 and ME: puts the chosen model on the display adapter Windows
 * already has, through SetupAPI's device installer, like Update Driver does.
 * (UpdateDriverForPlugAndPlayDevices exists only on ME.)
 *
 * Windows 95 has no SetupAPI before Internet Explorer 4, so there the program
 * copies the files and writes the settings of prevga.inf itself. SetupAPI is
 * loaded on demand (/delayload), or the program would not start there.
 *
 * Windows NT 3.1, 3.5 and 3.51 have no SetupAPI either: there it does what the
 * scripts in oemsetup.inf do. They refuse programs marked for Windows 4.0, so
 * build.cmd marks this one for 3.10.
 *
 * Windows 95, 98, ME and 2000 to 7 start with a picture made for VGA. The program
 * offers to start them with text: Logo=0 in MSDOS.SYS, /noguiboot /sos in boot.ini,
 * or the same options with bcdedit. The old files stay as *.pvg.
 *
 * Windows 8 and later have no support for these drivers: there it only says so.
 *
 * Setup leaves a copy of itself, prevga.exe, in the Windows folder, and an entry in
 * Add/Remove Programs (not on NT 3.x, which has none). Without the driver folders
 * next to it, it can only uninstall. HKLM\Software\PreVGA holds what uninstalling
 * must put back:
 *   BootScreen   what was changed for the text mode boot screen
 *   Previous     NT 3.x and 4.0: the display drivers setup disabled, with their
 *                start type; 95, 98 and ME: the adapter's old settings
 * On 2000 and later the adapter is removed, and Windows finds it again.
 *
 * Options: /q uniega   installs that driver without questions (scrolling desktop,
 *                      no restart, start screen not changed)
 *          /u          uninstalls; with /q without questions
 * Exit codes: 0 done, 4 done and needs a restart, 5 Windows 8 or newer or 64-bit, others failed.
 *
 * No C runtime.
 */
#include <windows.h>
#include <setupapi.h>
#include "setup.h"

typedef struct {
    const char *prod;     /* name, and the INF's section; also the service */
    const char *card;     /* NULL: one desktop, nothing to choose */
    const char *cols;
    const char *lines;    /* also names the plain desktop: uniega350.inf, [UniEGA350] */
    const char *shades;   /* NULL: text mode */
    const char *model;    /* its name in prevga.inf, for 95, 98 and ME */
} PRODUCT;

static const PRODUCT gaProducts[] = {
    { "UniEGA",  "EGA",          "640", "350", "",
      "PreVGA - EGA" },
    { "UniSEGA", NULL,           NULL,  NULL,  "",
      "PreVGA - SuperEGA, 640x480 on screen" },
    { "UniCGA",  "CGA",          "640", "200", " to black and white",
      "PreVGA - CGA, black and white 640x200" },
    { "UniPCP",  "ColorPlus",    "640", "200", " to 4 colors",
      "PreVGA - Plantronics ColorPlus, 4 colors 640x200" },
    { "UniTGA",  "A Tandy 1000", "640", "200", " to 4 colors",
      "PreVGA - Tandy TGA, 4 colors 640x200" },
    { "UniHerc", "Hercules",     "720", "348", " to black and white",
      "PreVGA - Hercules, 720x348" },
    { "UniMDA",  NULL,           NULL,  NULL,  NULL,
      "PreVGA - MDA, 80x25 text" },
};
#define PRODUCTS (sizeof(gaProducts) / sizeof(gaProducts[0]))

/* {4D36E968-E325-11CE-BFC1-08002BE10318} Display class */
static const GUID gGuidDisplay =
    { 0x4d36e968, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };

#define INSTALLFLAG_FORCE 0x00000001

/* Vista/7 open later windows behind the driver warning's; keep ours in front. */

typedef BOOL (WINAPI *PFN_UPDATE)(HWND, LPCSTR, LPCSTR, DWORD, PBOOL);

#pragma function(memset)
void * __cdecl memset(void *d, int c, size_t n)
{
    unsigned char *p = (unsigned char *)d;
    while (n--) *p++ = (unsigned char)c;
    return d;
}

/* lstrcpyn, which Windows NT 3.1 does not have. */
static void CopyText(char *to, const char *from, int cch)
{
    while (--cch > 0 && *from)
        *to++ = *from++;
    *to = 0;
}

static const PRODUCT *gProd;
static BOOL gQuiet;
static BOOL gNt3;         /* does not know the newer window flags */
static BOOL gWin9x;
static const char *gszWait = "\nInstalling the driver, please wait...";
static char gszTitle[64] = "PreVGA Setup";
static char gszMsg[1024];

/* Hardware/compatible IDs the INF installs on, most specific first. */
static const char *gaszIds[] = { "PCI\\CC_0300", "*PNP0900" };

static WNDPROC gpfnStatic;

/* Windows makes notices white in a program marked for 3.10; make ours grey. */
static LRESULT CALLBACK OwnerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    static HBRUSH brush;

    if (msg == WM_CTLCOLORSTATIC) {
        if (brush == NULL)
            brush = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        SetBkColor((HDC)wp, GetSysColor(COLOR_BTNFACE));
        SetTextColor((HDC)wp, GetSysColor(COLOR_BTNTEXT));
        return (LRESULT)brush;
    }
    return CallWindowProcA(gpfnStatic, hwnd, msg, wp, lp);
}

/*
 * Keeps every box of ours above all other windows, also after a click elsewhere.
 * MB_TOPMOST cannot do it: in a program marked for 3.10 it means a service's
 * message.
 */
static LRESULT CALLBACK OnTop(int code, WPARAM wp, LPARAM lp)
{
    if (code == HCBT_ACTIVATE &&
        (GetWindowLongA((HWND)wp, GWL_STYLE) & WS_CAPTION) == WS_CAPTION)
        SetWindowPos((HWND)wp, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return CallNextHookEx(NULL, code, wp, lp);
}

/*
 * Windows 8 or later? In compatibility mode GetVersion gives an older version, so
 * this reads the real one, which NT keeps at a fixed address in every program
 * (KUSER_SHARED_DATA, NtMajorVersion and NtMinorVersion). Windows 95, 98 and ME
 * have nothing there, and NT 3.x has something else.
 */
static BOOL TooNew(void)
{
    DWORD v[2], n = 0;

    if (LOBYTE(LOWORD(GetVersion())) < 4)
        return FALSE;
    if (!ReadProcessMemory(GetCurrentProcess(), (void *)0x7FFE026C, v, sizeof(v), &n) ||
        n != sizeof(v)) {
        n = GetVersion();
        v[0] = (n & 0x80000000) ? 0 : LOBYTE(LOWORD(n));
        v[1] = HIBYTE(LOWORD(n));
    }
    return v[0] > 6 || (v[0] == 6 && v[1] >= 2);
}

/* 64-bit Windows (XP to 7) runs this program, but cannot load a 32-bit driver. */
static BOOL Is64Bit(void)
{
    typedef BOOL (WINAPI *PFN_WOW64)(HANDLE, BOOL *);
    PFN_WOW64 pfn = (PFN_WOW64)GetProcAddress(GetModuleHandleA("kernel32.dll"), "IsWow64Process");
    BOOL wow = FALSE;

    return pfn != NULL && pfn(GetCurrentProcess(), &wow) && wow;
}

/*
 * An invisible window kept in front for as long as setup runs. It owns our
 * boxes and Windows' driver warnings, which otherwise can open behind other
 * windows (2000) or without the focus (Vista/7). Joining the active window's
 * input queue allows us to take over from another process.
 */
static HWND Owner(void)
{
    static HWND owner;
    DWORD me = GetCurrentThreadId(), other;
    HWND fg = GetForegroundWindow();

    if (owner == NULL) {
        owner = CreateWindowExA(WS_EX_TOPMOST | (gNt3 ? 0 : WS_EX_TOOLWINDOW), "STATIC", "",
                                WS_POPUP, GetSystemMetrics(SM_CXSCREEN) / 2,
                                GetSystemMetrics(SM_CYSCREEN) / 2, 0, 0,
                                NULL, NULL, NULL, NULL);
        if (owner == NULL)
            return NULL;
        gpfnStatic = (WNDPROC)SetWindowLongA(owner, GWL_WNDPROC, (LONG)OwnerProc);
        ShowWindow(owner, SW_SHOW);
    }
    if (fg != owner) {
        other = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
        if (other && other != me) AttachThreadInput(me, other, TRUE);
        BringWindowToTop(owner);
        SetForegroundWindow(owner);
        if (other && other != me) AttachThreadInput(me, other, FALSE);
    }
    return owner;
}

static int Ask(const char *text, UINT flags)
{
    return gQuiet ? 0 : MessageBoxA(Owner(), text, gszTitle, flags | MB_SETFOREGROUND);
}

/*
 * A small notice for the time NT 4.0 keeps us waiting: the service list stays
 * locked until all startup services have loaded, a minute or more after logon.
 */
static HWND Wait(void)
{
    int cx = 340, cy = 90;
    HWND hwnd;

    if (gQuiet)
        return NULL;
    hwnd = CreateWindowExA(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, "STATIC",
                           gszWait,
                           WS_POPUP | WS_BORDER | SS_CENTER,
                           (GetSystemMetrics(SM_CXSCREEN) - cx) / 2,
                           (GetSystemMetrics(SM_CYSCREEN) - cy) / 2, cx, cy,
                           Owner(), NULL, NULL, NULL);
    if (hwnd) {
        SendMessageA(hwnd, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), 0);
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd);
    }
    return hwnd;
}

static void Fail(const char *text, UINT code)
{
    Ask(text, MB_ICONERROR);
    ExitProcess(code);
}

static DWORD LastError(void)
{
    DWORD err = GetLastError();
    return err ? err : ERROR_GEN_FAILURE;
}

/* Is /c or -c on the command line? */
static BOOL Option(char letter)
{
    const char *c = GetCommandLineA();
    BOOL quoted = FALSE;

    /* Skip the program's own path, which may hold "-q" as well. */
    for (; *c && (quoted || *c != ' '); c++)
        if (*c == '"') quoted = !quoted;
    for (; *c; c++)
        if (c[0] == ' ' && (c[1] == '/' || c[1] == '-') && (c[2] | 32) == letter &&
            (c[3] == ' ' || c[3] == 0))
            return TRUE;
    return FALSE;
}

/* TRUE if the multi-string list contains one of our IDs (case-insensitive). */
static BOOL ListHasOurId(const char *list)
{
    DWORD i;
    for (; *list; list += lstrlenA(list) + 1)
        for (i = 0; i < sizeof(gaszIds) / sizeof(gaszIds[0]); i++)
            if (lstrcmpiA(list, gaszIds[i]) == 0)
                return TRUE;
    return FALSE;
}

/*
 * Finds a present display device whose hardware or compatible IDs include
 * one of ours and returns its first hardware ID (on Windows 2000 the
 * install API below matches only hardware IDs, not compatible IDs).
 */
static BOOL FindAdapterId(char *pszId, DWORD cch)
{
    HDEVINFO hdi;
    SP_DEVINFO_DATA dd;
    char ids[2048], hw[1024];
    DWORD i;
    BOOL found = FALSE;

    hdi = SetupDiGetClassDevsA(&gGuidDisplay, NULL, NULL, DIGCF_PRESENT);
    if (hdi == INVALID_HANDLE_VALUE)
        return FALSE;
    for (i = 0; !found; i++) {
        dd.cbSize = sizeof(dd);
        if (!SetupDiEnumDeviceInfo(hdi, i, &dd))
            break;
        hw[0] = hw[1] = 0;
        if (!SetupDiGetDeviceRegistryPropertyA(hdi, &dd, SPDRP_HARDWAREID, NULL,
                                               (BYTE *)hw, sizeof(hw) - 2, NULL))
            continue;
        if (ListHasOurId(hw)) {
            found = TRUE;
        } else {
            ids[0] = ids[1] = 0;
            if (SetupDiGetDeviceRegistryPropertyA(hdi, &dd, SPDRP_COMPATIBLEIDS, NULL,
                                                  (BYTE *)ids, sizeof(ids) - 2, NULL) &&
                ListHasOurId(ids))
                found = TRUE;
        }
        if (found && (DWORD)lstrlenA(hw) < cch)
            lstrcpyA(pszId, hw);
        else
            found = FALSE;
    }
    SetupDiDestroyDeviceInfoList(hdi);
    return found;
}

/* Windows 2000 and later. Returns 0 or an error code. */
static DWORD InstallPnp(PFN_UPDATE pfnUpdate, const char *inf, BOOL *reboot)
{
    static char id[1024];
    HWND hwnd = gQuiet ? NULL : Owner();
    DWORD i, err = 0;

    if (FindAdapterId(id, sizeof(id))) {
        if (pfnUpdate(hwnd, id, inf, INSTALLFLAG_FORCE, reboot))
            return 0;
        err = GetLastError();
    }
    for (i = 0; i < sizeof(gaszIds) / sizeof(gaszIds[0]); i++) {
        if (pfnUpdate(hwnd, gaszIds[i], inf, INSTALLFLAG_FORCE, reboot))
            return 0;
        if (err == 0)
            err = GetLastError();
    }
    return err ? err : ERROR_GEN_FAILURE;
}

#define STATE "Software\\PreVGA"
#define PREVIOUS STATE "\\Previous"
/* Exists from uninstalling until the restart (NT only, 95 has no such keys). */
#define PENDING "Software\\PreVGA restart"
#define UNINSTALL "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PreVGA"

/* Deletes a key with everything in it. */
static BOOL DeleteTree(HKEY parent, const char *sub)
{
    char name[256];
    DWORD cb = sizeof(name);
    HKEY hKey;

    if (RegOpenKeyExA(parent, sub, 0, KEY_ALL_ACCESS, &hKey))
        return FALSE;
    while (RegEnumKeyExA(hKey, 0, name, &cb, NULL, NULL, NULL, NULL) == 0) {
        if (!DeleteTree(hKey, name))
            break;
        cb = sizeof(name);
    }
    RegCloseKey(hKey);
    return RegDeleteKeyA(parent, sub) == 0;
}

/* Deletes everything in a key. */
static void ClearKey(HKEY hKey)
{
    char name[256];
    DWORD cb = sizeof(name);

    while (RegEnumKeyExA(hKey, 0, name, &cb, NULL, NULL, NULL, NULL) == 0) {
        if (!DeleteTree(hKey, name))
            break;
        cb = sizeof(name);
    }
    cb = sizeof(name);
    while (RegEnumValueA(hKey, 0, name, &cb, NULL, NULL, NULL, NULL) == 0) {
        if (RegDeleteValueA(hKey, name))
            break;
        cb = sizeof(name);
    }
}

static BOOL CopyTree(HKEY from, HKEY to)
{
    static BYTE data[32768];
    char name[256];
    DWORD i, cb, size, type, disp;
    HKEY hFrom, hTo;
    BOOL ok = TRUE;

    for (i = 0; ; i++) {
        cb = sizeof(name);
        size = sizeof(data);
        type = RegEnumValueA(from, i, name, &cb, NULL, &disp, data, &size);
        if (type == ERROR_NO_MORE_ITEMS)
            break;
        if (type || RegSetValueExA(to, name, 0, disp, data, size))
            return FALSE;
    }
    for (i = 0; ok; i++) {
        cb = sizeof(name);
        if (RegEnumKeyExA(from, i, name, &cb, NULL, NULL, NULL, NULL))
            break;
        if (RegOpenKeyExA(from, name, 0, KEY_READ, &hFrom))
            return FALSE;
        ok = RegCreateKeyExA(to, name, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hTo, &disp) == 0;
        if (ok) {
            ok = CopyTree(hFrom, hTo);
            RegCloseKey(hTo);
        }
        RegCloseKey(hFrom);
    }
    return ok;
}

/* Copies the key fromRoot\from into toRoot\to; replaces what is there. */
static BOOL CopyKey(HKEY fromRoot, const char *from, HKEY toRoot, const char *to)
{
    HKEY hFrom, hTo;
    DWORD disp;
    BOOL ok;

    if (RegOpenKeyExA(fromRoot, from, 0, KEY_READ, &hFrom))
        return FALSE;
    ok = RegCreateKeyExA(toRoot, to, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hTo, &disp) == 0;
    if (ok) {
        ClearKey(hTo);
        ok = CopyTree(hFrom, hTo);
        RegCloseKey(hTo);
    }
    RegCloseKey(hFrom);
    return ok;
}

static BOOL KeyExists(const char *key)
{
    HKEY hKey;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &hKey))
        return FALSE;
    RegCloseKey(hKey);
    return TRUE;
}

/* A value under HKEY_LOCAL_MACHINE: text, or a number if text is NULL. */
static BOOL SetValue(const char *key, const char *name, const char *text, DWORD number)
{
    HKEY hKey;
    DWORD disp, err = RegCreateKeyExA(HKEY_LOCAL_MACHINE, key, 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                                      &hKey, &disp);
    if (err == 0) {
        err = text ? RegSetValueExA(hKey, name, 0, REG_SZ, (const BYTE *)text, lstrlenA(text) + 1)
                   : RegSetValueExA(hKey, name, 0, REG_DWORD, (const BYTE *)&number, 4);
        RegCloseKey(hKey);
    }
    return err == 0;
}

static BOOL GetValue(const char *key, const char *name, void *data, DWORD cb)
{
    HKEY hKey;
    BOOL ok;

    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &hKey))
        return FALSE;
    ok = RegQueryValueExA(hKey, name, NULL, NULL, (BYTE *)data, &cb) == 0;
    RegCloseKey(hKey);
    return ok;
}

/* The name of an install section's model, as Display Type shows it. */
static BOOL ModelName(HINF hInf, const char *section, char *name, DWORD cch)
{
    INFCONTEXT ctx;
    char field[64];

    if (!SetupFindFirstLineA(hInf, "Mfg", NULL, &ctx))
        return FALSE;
    do {
        if (SetupGetStringFieldA(&ctx, 1, field, sizeof(field), NULL) &&
            lstrcmpiA(field, section) == 0)
            return SetupGetStringFieldA(&ctx, 0, name, cch, NULL);
    } while (SetupFindNextLine(&ctx, &ctx));
    return FALSE;
}

/* NT 3.x: "Vga" and its relatives stay, one of them is the way back. */
static BOOL IsVga(const char *service)
{
    char start[4];
    CopyText(start, service, sizeof(start));
    return lstrcmpiA(start, "vga") == 0;
}

static const PRODUCT *Product(const char *name)
{
    DWORD i;
    for (i = 0; i < PRODUCTS; i++)
        if (lstrcmpiA(gaProducts[i].prod, name) == 0)
            return &gaProducts[i];
    return NULL;
}

/*
 * Disables every other display driver, like the Display applet: NT 4.0 starts
 * all of them and could pick the wrong one. VGA mode has its own (group "Video
 * Save"), so it stays as the way back.
 */
static DWORD DisableOthers(SC_HANDLE hScm, const char *service)
{
    static union { ENUM_SERVICE_STATUSA s[1]; char b[32768]; } list;
    static union { QUERY_SERVICE_CONFIGA c; char b[8192]; } cfg;
    DWORD need, count, i, resume = 0, err = 0;
    BOOL more;

    do {
        more = FALSE;
        if (!EnumServicesStatusA(hScm, SERVICE_DRIVER, SERVICE_STATE_ALL, list.s,
                                 sizeof(list), &need, &count, &resume)) {
            if (GetLastError() != ERROR_MORE_DATA)
                return LastError();
            more = TRUE;
        }
        for (i = 0; i < count; i++) {
            SC_HANDLE h;
            if (lstrcmpiA(list.s[i].lpServiceName, service) == 0)
                continue;
            h = OpenServiceA(hScm, list.s[i].lpServiceName,
                             SERVICE_QUERY_CONFIG | SERVICE_CHANGE_CONFIG);
            if (h == NULL)
                continue;
            if (QueryServiceConfigA(h, &cfg.c, sizeof(cfg), &need) &&
                cfg.c.lpLoadOrderGroup && lstrcmpiA(cfg.c.lpLoadOrderGroup, "Video") == 0 &&
                cfg.c.dwStartType != SERVICE_DISABLED && !(gNt3 && IsVga(list.s[i].lpServiceName))) {
                if (!Product(list.s[i].lpServiceName))      /* for uninstalling */
                    SetValue(PREVIOUS, list.s[i].lpServiceName, NULL, cfg.c.dwStartType);
                if (!ChangeServiceConfigA(h, SERVICE_NO_CHANGE, SERVICE_DISABLED, SERVICE_NO_CHANGE,
                                          NULL, NULL, NULL, NULL, NULL, NULL, NULL))
                    err = LastError();
            }
            CloseServiceHandle(h);
        }
    } while (more && count);
    return err;
}

/*
 * Windows NT 4.0. dir is the folder of the INF. The driver used before is
 * disabled last, so that it stays in use if anything goes wrong earlier.
 */
static DWORD InstallNt4(HINF hInf, const char *dir, const char *section)
{
    HWND hwnd = gQuiet ? NULL : Owner(), wait;
    SC_HANDLE hScm;
    HKEY hKey;
    PVOID ctx;
    DWORD err = 0, disp;
    char name[128];

    hScm = OpenSCManagerA(NULL, NULL, SC_MANAGER_ENUMERATE_SERVICE | SC_MANAGER_CREATE_SERVICE);
    if (hScm == NULL)
        return LastError();

    ctx = gQuiet ? SetupInitDefaultQueueCallbackEx(NULL, INVALID_HANDLE_VALUE, 0, 0, NULL)
                 : SetupInitDefaultQueueCallback(hwnd);
    if (ctx == NULL ||
        !SetupInstallFromInfSectionA(hwnd, hInf, section, SPINST_FILES, NULL, dir, SP_COPY_NOSKIP,
                                     SetupDefaultQueueCallbackA, ctx, NULL, NULL))
        err = LastError();
    if (ctx)
        SetupTermDefaultQueueCallback(ctx);
    wait = err ? NULL : Wait();

    if (err == 0) {
        wsprintfA(name, "%s.Services", section);
        if (!SetupInstallServicesFromInfSectionA(hInf, name, 0) &&
            GetLastError() != ERROR_SUCCESS_REBOOT_REQUIRED)
            err = LastError();
    }
    if (err == 0) {
        wsprintfA(name, "System\\CurrentControlSet\\Services\\%s\\Device0", gProd->prod);
        err = RegCreateKeyExA(HKEY_LOCAL_MACHINE, name, 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                              &hKey, &disp);
        if (err == 0) {
            wsprintfA(name, "%s.SoftwareSettings", section);
            if (!SetupInstallFromInfSectionA(hwnd, hInf, name, SPINST_REGISTRY, hKey, NULL, 0,
                                             NULL, NULL, NULL, NULL))
                err = LastError();
            else if (ModelName(hInf, section, name, sizeof(name)))
                RegSetValueExA(hKey, "Device Description", 0, REG_SZ, (BYTE *)name,
                               lstrlenA(name) + 1);
            RegCloseKey(hKey);
        }
    }
    if (err == 0)
        err = DisableOthers(hScm, gProd->prod);
    CloseServiceHandle(hScm);
    if (wait)
        DestroyWindow(wait);
    return err;
}

/*
 * PreVGA UniConfig and its Control Panel item. On NT 3.x and 95 to ME they have short
 * names: see tools\uniconfig\uniconfig.c.
 */
static const char *gaTools[] = { "uniconfg.exe", "uniconfg.cpl", "uniconfig.exe", "uniconfig.cpl" };
#define SHORT_TOOLS 2           /* the first ones */
#define VXD "prevga.vxd"        /* 95 to ME: colors for DOS programs in a window */

#include "fonts3.h"

/* Copies a file; one that is in use is replaced at the next start. */
static DWORD CopyNt3(const char *from, const char *to)
{
    static char tmp[MAX_PATH];
    int n;

    SetFileAttributesA(to, FILE_ATTRIBUTE_NORMAL);
    if (CopyFileA(from, to, FALSE)) {
        SetFileAttributesA(to, FILE_ATTRIBUTE_NORMAL);      /* not read-only as on a CD */
        return 0;
    }
    if (GetFileAttributesA(from) == 0xFFFFFFFF)
        return LastError();
    lstrcpyA(tmp, to);
    n = lstrlenA(tmp);
    tmp[n - 3] = 'p';                   /* .dll: .pvl, .fon: .pvn */
    tmp[n - 2] = 'v';
    if (!CopyFileA(from, tmp, FALSE))
        return LastError();
    SetFileAttributesA(tmp, FILE_ATTRIBUTE_NORMAL);
    return MoveFileExA(tmp, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_DELAY_UNTIL_REBOOT)
           ? 0 : LastError();
}

static DWORD gErrNt3;

static void SetNt3(HKEY hKey, const char *name, DWORD type, const char *text, DWORD value)
{
    DWORD err = text ? RegSetValueExA(hKey, name, 0, type, (const BYTE *)text,
                                      lstrlenA(text) + (type == REG_MULTI_SZ ? 2 : 1))
                     : RegSetValueExA(hKey, name, 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
    if (err && gErrNt3 == 0)
        gErrNt3 = err;
}

/*
 * Windows NT 3.1, 3.5 and 3.51: what oemsetup.inf does. As on NT 4.0, the driver
 * used before is disabled last.
 */
static DWORD InstallNt3(const char *dir, BOOL plain)
{
    static char from[MAX_PATH], sys[MAX_PATH], to[MAX_PATH], key[128];
    char name[16], multi[16];
    const char *cols = gProd->cols ? gProd->cols : "640";
    DWORD err, i, x = 0, y = 0, disp;
    HWND wait;
    SC_HANDLE hScm, hSvc;
    HKEY hKey;

    hScm = OpenSCManagerA(NULL, NULL, SC_MANAGER_ENUMERATE_SERVICE | SC_MANAGER_CREATE_SERVICE);
    if (hScm == NULL)
        return LastError();
    wait = Wait();

    lstrcpyA(name, gProd->prod);
    CharLowerA(name);
    memset(multi, 0, sizeof(multi));        /* a list of one name */
    lstrcpyA(multi, name);
    GetSystemDirectoryA(sys, sizeof(sys) - 32);
    wsprintfA(from, "%s%s.dll", dir, name);
    wsprintfA(to, "%s\\%s.dll", sys, name);
    err = CopyNt3(from, to);
    if (err == 0) {
        wsprintfA(from, "%s%s.sys", dir, name);
        wsprintfA(to, "%s\\drivers\\%s.sys", sys, name);
        err = CopyNt3(from, to);
    }
    for (i = 0; err == 0 && i < SHORT_TOOLS; i++) {
        wsprintfA(from, "%s%s", dir, gaTools[i]);
        wsprintfA(to, "%s\\%s", sys, gaTools[i]);
        if (gProd->card)
            err = CopyNt3(from, to);
        else                                /* one size and no colors: nothing to choose */
            DeleteFileA(to);
    }
    for (i = 0; err == 0 && gProd->card && i < 4; i++) {
        wsprintfA(from, "%s%s", dir, gaFontSmall[i]);
        wsprintfA(to, "%s\\%s", sys, gaFontSmall[i]);
        err = CopyNt3(from, to);
    }
    wsprintfA(to, "%s\\drivers\\%s.sys", sys, name);

    if (err == 0) {
        hSvc = CreateServiceA(hScm, name, name, SERVICE_ALL_ACCESS, SERVICE_KERNEL_DRIVER,
                              SERVICE_SYSTEM_START, SERVICE_ERROR_IGNORE, to, "Video",
                              NULL, NULL, NULL, NULL);
        if (hSvc == NULL && GetLastError() == ERROR_SERVICE_EXISTS) {
            hSvc = OpenServiceA(hScm, name, SERVICE_CHANGE_CONFIG);
            if (hSvc && !ChangeServiceConfigA(hSvc, SERVICE_KERNEL_DRIVER, SERVICE_SYSTEM_START,
                                              SERVICE_ERROR_IGNORE, to, "Video", NULL, NULL,
                                              NULL, NULL, NULL))
                err = LastError();
        }
        if (hSvc)
            CloseServiceHandle(hSvc);
        else
            err = LastError();
    }
    if (err == 0) {
        /* The place in the group: before the VGA driver. */
        wsprintfA(key, "System\\CurrentControlSet\\Services\\%s", name);
        err = RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_ALL_ACCESS, &hKey);
        if (err == 0) {
            SetNt3(hKey, "Tag", REG_DWORD, NULL, 12);
            /* The service manager wrote C:\...; at startup there are no drive letters yet. */
            wsprintfA(to, "\\SystemRoot\\System32\\drivers\\%s.sys", name);
            SetNt3(hKey, "ImagePath", REG_EXPAND_SZ, to, 0);
            RegCloseKey(hKey);
        }
    }
    if (err == 0) {
        for (i = 0; cols[i]; i++)
            x = x * 10 + cols[i] - '0';
        for (i = 0; plain && gProd->lines[i]; i++)
            y = y * 10 + gProd->lines[i] - '0';
        lstrcatA(key, "\\Device0");
        err = RegCreateKeyExA(HKEY_LOCAL_MACHINE, key, 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                              &hKey, &disp);
        if (err == 0) {
            SetNt3(hKey, "InstalledDisplayDrivers", REG_MULTI_SZ, multi, 0);
            SetNt3(hKey, "VgaCompatible", REG_DWORD, NULL, 0);
            SetNt3(hKey, "DefaultSettings.BitsPerPel", REG_DWORD, NULL, 4);
            SetNt3(hKey, "DefaultSettings.XResolution", REG_DWORD, NULL, x);
            SetNt3(hKey, "DefaultSettings.YResolution", REG_DWORD, NULL, plain ? y : 480);
            SetNt3(hKey, "DefaultSettings.VRefresh", REG_DWORD, NULL, 60);
            SetNt3(hKey, "DefaultSettings.Interlaced", REG_DWORD, NULL, 0);
            RegCloseKey(hKey);
        }
    }
    if (err == 0) {
        wsprintfA(key, "System\\CurrentControlSet\\Services\\EventLog\\System\\%s", name);
        err = RegCreateKeyExA(HKEY_LOCAL_MACHINE, key, 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                              &hKey, &disp);
        if (err == 0) {
            SetNt3(hKey, "EventMessageFile", REG_EXPAND_SZ,
                   "%SystemRoot%\\System32\\IoLogMsg.dll", 0);
            SetNt3(hKey, "TypesSupported", REG_DWORD, NULL, 7);
            RegCloseKey(hKey);
        }
    }
    if (err == 0)
        err = gErrNt3;
    if (err == 0)
        err = SetFonts3(plain ? y : 480);
    if (err == 0)
        err = DisableOthers(hScm, name);
    CloseServiceHandle(hScm);
    if (wait)
        DestroyWindow(wait);
    return err;
}

static void Restart(void)
{
    HANDLE hTok;
    TOKEN_PRIVILEGES tp;

    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hTok)) {
        LookupPrivilegeValueA(NULL, "SeShutdownPrivilege", &tp.Privileges[0].Luid);
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(hTok, FALSE, &tp, 0, NULL, NULL);
        CloseHandle(hTok);
    }
    ExitWindowsEx(EWX_REBOOT, 0);
}

#define MDA_WARNING "An MDA card has no graphics, only 80x25 characters.\n\n" \
    "Windows will be drawn with letters, lines and shades. Text can be read, " \
    "but icons and pictures cannot. This is an experiment, just for fun.\n\n" \
    "Install it?"

static const char *gszStep;     /* what failed, for the error message */

/* The card dialog; returns the index in gaProducts, or -1. */
static INT_PTR CALLBACK CardDlg(HWND hDlg, UINT msg, WPARAM wp, LPARAM lp)
{
    HWND hList = GetDlgItem(hDlg, IDC_CARDS);
    DWORD i;
    RECT rc;

    switch (msg) {
    case WM_INITDIALOG:
        for (i = 0; i < PRODUCTS; i++)      /* the names without "PreVGA - " */
            SendMessageA(hList, LB_ADDSTRING, 0, (LPARAM)(gaProducts[i].model + 9));
        SendMessageA(hList, LB_SETCURSEL, 0, 0);
        GetWindowRect(hDlg, &rc);           /* NT 3.x has no DS_CENTER */
        SetWindowPos(hDlg, NULL, (GetSystemMetrics(SM_CXSCREEN) - (rc.right - rc.left)) / 2,
                     (GetSystemMetrics(SM_CYSCREEN) - (rc.bottom - rc.top)) / 2, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER);
        SetForegroundWindow(hDlg);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK ||
            (LOWORD(wp) == IDC_CARDS && HIWORD(wp) == LBN_DBLCLK))
            EndDialog(hDlg, SendMessageA(hList, LB_GETCURSEL, 0, 0));
        else if (LOWORD(wp) == IDCANCEL)
            EndDialog(hDlg, -1);
        return TRUE;
    }
    return FALSE;
}

/* The card named on the command line, for /q. */
static const PRODUCT *CardOption(void)
{
    const char *c = GetCommandLineA();
    char word[16];
    DWORD i, n = lstrlenA(c);

    while (n > 0 && c[n - 1] == ' ')
        n--;
    for (i = 0; i < PRODUCTS; i++) {
        DWORD l = lstrlenA(gaProducts[i].prod);
        if (n > l && c[n - l - 1] == ' ') {
            CopyText(word, c + n - l, l + 1);
            if (lstrcmpiA(word, gaProducts[i].prod) == 0)
                return &gaProducts[i];
        }
    }
    return NULL;
}

/* 95, 98 and ME: does this driver have 16 colors only? See prevga.inf. */
static BOOL Only16(void)
{
    return lstrcmpA(gProd->prod, "UniCGA") == 0 || lstrcmpA(gProd->prod, "UniMDA") == 0;
}

/*
 * In ME SYSTEM.INI has to name our driver itself, and the registry the VxD. The driver
 * belongs to the card that was there during setup. With an older card in its place ME
 * finds no adapter and takes its own VGA driver, which stops at a black screen on a CGA.
 */
#define ME_VXD "System\\CurrentControlSet\\Services\\VxD\\PREVGA"

static BOOL IsMe(void)
{
    WORD ver = LOWORD(GetVersion());

    return gWin9x && LOBYTE(ver) == 4 && HIBYTE(ver) == 90;
}

/*
 * SYSTEM.INI may name a driver from Windows 3.1 days, such as ega.drv with its
 * own vddega.386. pnpdrvr.drv stands for the driver set for the adapter.
 */
static void UsePnpDriver(void)
{
    static char path[MAX_PATH];
    char old[64];
    HKEY hKey;
    DWORD n;

    GetPrivateProfileStringA("boot", "display.drv", "", old, sizeof(old), "system.ini");
    if (lstrcmpiA(old, "pnpdrvr.drv") != 0) {
        WritePrivateProfileStringA("boot", "display.drv", "pnpdrvr.drv", "system.ini");
        WritePrivateProfileStringA("386Enh", "display", "*vdd,*vflatd", "system.ini");
        GetSystemDirectoryA(path, sizeof(path) - 16);
        lstrcatA(path, "\\vgafull.3gr");
        if (GetFileAttributesA(path) != 0xFFFFFFFF)
            WritePrivateProfileStringA("boot", "386Grabber", "vgafull.3gr", "system.ini");
    }
    if (IsMe()) {
        wsprintfA(old, "%s.drv", gProd->prod);
        WritePrivateProfileStringA("boot", "display.drv", old, "system.ini");
        SetValue(ME_VXD, "StaticVxD", VXD, 0);
    }
    WritePrivateProfileStringA("boot.description", "display.drv", gProd->model, "system.ini");
    WritePrivateProfileStringA(NULL, NULL, NULL, "system.ini");

    /* After a driver from Windows 3.1 days no mode is set. Windows would then start
       once with vga.drv, which no EGA can show. */
    if (RegCreateKeyExA(HKEY_CURRENT_CONFIG, "Display\\Settings", 0, NULL, 0, KEY_ALL_ACCESS,
                        NULL, &hKey, &n) == 0) {
        if (Only16() || RegQueryValueExA(hKey, "Resolution", NULL, NULL, NULL, &n) != 0 ||
            RegQueryValueExA(hKey, "BitsPerPixel", NULL, NULL, NULL, &n) != 0) {
            const char *mode = gProd->cols && lstrcmpA(gProd->cols, "720") == 0 ? "720,480"
                                                                                : "640,480";
            RegSetValueExA(hKey, "Resolution", 0, REG_SZ, (const BYTE *)mode, 8);
            RegSetValueExA(hKey, "BitsPerPixel", 0, REG_SZ, (const BYTE *)"4", 2);
        }
        /* The driver takes the colors from here when ME finds no adapter. */
        n = sizeof(old) - 1;
        if (IsMe() && RegQueryValueExA(hKey, "BitsPerPixel", NULL, NULL, (BYTE *)old, &n) == 0) {
            old[n] = 0;
            WritePrivateProfileStringA("display", "bpp", old, "system.ini");
        }
        RegCloseKey(hKey);
    }
}

/* Selects the display adapter: a VGA-compatible one, else the first there is. */
static BOOL FindDisplay(HDEVINFO hdi, SP_DEVINFO_DATA *found)
{
    static char ids[2048];
    SP_DEVINFO_DATA dd;
    BOOL any = FALSE;
    DWORD i, prop;

    for (i = 0; ; i++) {
        dd.cbSize = sizeof(dd);
        if (!SetupDiEnumDeviceInfo(hdi, i, &dd))
            return any;
        if (!any)
            *found = dd;
        any = TRUE;
        for (prop = SPDRP_HARDWAREID; prop <= SPDRP_COMPATIBLEIDS; prop++) {
            ids[0] = ids[1] = 0;
            if (SetupDiGetDeviceRegistryPropertyA(hdi, &dd, prop, NULL, (BYTE *)ids,
                                                  sizeof(ids) - 2, NULL) && ListHasOurId(ids)) {
                *found = dd;
                return TRUE;
            }
        }
    }
}

/* Windows 98 and ME. */
static DWORD Install9x(const char *inf)
{
    HWND hwnd = gQuiet ? NULL : Owner();
    HDEVINFO hdi;
    SP_DEVINFO_DATA dd;
    SP_DEVINSTALL_PARAMS_A ip;
    SP_DRVINFO_DATA_V1_A drv;
    DWORD i, err;

    gszStep = "find the display adapter";
    hdi = SetupDiGetClassDevsA(&gGuidDisplay, NULL, hwnd, DIGCF_PRESENT);
    if (hdi == INVALID_HANDLE_VALUE)
        return LastError();
    if (!FindDisplay(hdi, &dd)) {
        SetupDiDestroyDeviceInfoList(hdi);
        return ERROR_NO_SUCH_DEVINST;
    }

    gszStep = "read prevga.inf";
    ip.cbSize = sizeof(ip);
    if (!SetupDiGetDeviceInstallParamsA(hdi, &dd, &ip))
        goto fail;
    ip.hwndParent = hwnd;
    /* Without DONOTCALLCONFIGMG, 98 tries to restart the adapter at once and asks
       whether it, as it "has a ROM", can be removed safely. */
    ip.Flags |= DI_ENUMSINGLEINF | DI_DONOTCALLCONFIGMG;
    lstrcpyA(ip.DriverPath, inf);
    if (!SetupDiSetDeviceInstallParamsA(hdi, &dd, &ip) ||
        !SetupDiBuildDriverInfoList(hdi, &dd, SPDIT_CLASSDRIVER))
        goto fail;

    gszStep = "choose the driver";
    for (i = 0; ; i++) {
        drv.cbSize = sizeof(drv);
        if (!SetupDiEnumDriverInfoA(hdi, &dd, SPDIT_CLASSDRIVER, i, (SP_DRVINFO_DATA_A *)&drv))
            goto fail;
        if (lstrcmpiA(drv.Description, gProd->model) == 0)
            break;
    }
    if (!SetupDiSetSelectedDriverA(hdi, &dd, (SP_DRVINFO_DATA_A *)&drv))
        goto fail;

    gszStep = "install the driver";
    if (!SetupDiCallClassInstaller(DIF_INSTALLDEVICE, hdi, &dd))
        goto fail;
    UsePnpDriver();
    SetupDiDestroyDriverInfoList(hdi, &dd, SPDIT_CLASSDRIVER);
    SetupDiDestroyDeviceInfoList(hdi);
    return 0;

fail:
    err = LastError();
    SetupDiDestroyDeviceInfoList(hdi);
    return err;
}

/*
 * The display adapter Windows 95 is using: its key under HKLM\Enum. Running
 * devices are listed in HKEY_DYN_DATA.
 */
static BOOL FindDisplay95(char *key, char *driver, DWORD cchDriver)
{
    static const char list[] = "Config Manager\\Enum";
    char name[64], sub[128], cls[32];
    HKEY hList, hDev;
    DWORD i, cb, cbDrv, type;
    BOOL found = FALSE;

    if (RegOpenKeyExA(HKEY_DYN_DATA, list, 0, KEY_READ, &hList))
        return FALSE;
    for (i = 0; !found; i++) {
        cb = sizeof(name);
        if (RegEnumKeyExA(hList, i, name, &cb, NULL, NULL, NULL, NULL))
            break;
        wsprintfA(sub, "%s\\%s", list, name);
        if (RegOpenKeyExA(HKEY_DYN_DATA, sub, 0, KEY_READ, &hDev))
            continue;
        lstrcpyA(key, "Enum\\");
        cb = MAX_PATH - 5;
        type = RegQueryValueExA(hDev, "HardWareKey", NULL, NULL, (BYTE *)key + 5, &cb);
        RegCloseKey(hDev);
        if (type || RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &hDev))
            continue;
        cb = sizeof(cls);
        cbDrv = cchDriver;
        found = RegQueryValueExA(hDev, "Class", NULL, NULL, (BYTE *)cls, &cb) == 0 &&
                lstrcmpiA(cls, "Display") == 0 &&
                RegQueryValueExA(hDev, "Driver", NULL, NULL, (BYTE *)driver, &cbDrv) == 0;
        RegCloseKey(hDev);
    }
    RegCloseKey(hList);
    return found;
}

/* Copies a file; one that is in use is replaced at the next start. */
static DWORD Copy95(const char *from, const char *to)
{
    static char tmp[MAX_PATH];
    int n = lstrlenA(to);

    SetFileAttributesA(to, FILE_ATTRIBUTE_NORMAL);
    if (CopyFileA(from, to, FALSE)) {
        SetFileAttributesA(to, FILE_ATTRIBUTE_NORMAL);
        return 0;
    }
    lstrcpyA(tmp, to);
    tmp[n - 3] = 'p';                   /* .drv: .pvv */
    tmp[n - 2] = 'v';
    if (!CopyFileA(from, tmp, FALSE))
        return LastError();
    SetFileAttributesA(tmp, FILE_ATTRIBUTE_NORMAL);
    WritePrivateProfileStringA("rename", to, tmp, "wininit.ini");
    return 0;
}

static DWORD gErr95;

static void Set95(HKEY hKey, const char *sub, const char *name, const char *value)
{
    HKEY h;
    DWORD disp, err = RegCreateKeyExA(hKey, sub, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &h, &disp);

    if (err == 0) {
        if (value)
            err = RegSetValueExA(h, name, 0, REG_SZ, (const BYTE *)value, lstrlenA(value) + 1);
        RegCloseKey(h);
    }
    if (err && gErr95 == 0)
        gErr95 = err;
}

/* Copies the files that prevga.inf names, without an installer. */
static DWORD CopyFiles95(const char *dir)
{
    static char from[MAX_PATH], to[MAX_PATH], buf[MAX_PATH];
    char drv[16], drv4[16];
    DWORD i, n, err;

    gszStep = "copy the driver";
    wsprintfA(drv, "%s.drv", gProd->prod);
    wsprintfA(drv4, "%s4.drv", gProd->prod);
    CharLowerA(drv);
    CharLowerA(drv4);
    n = GetSystemDirectoryA(buf, sizeof(buf) - 32);
    if (n == 0)
        return LastError();
    wsprintfA(from, "%s%s", dir, drv);
    wsprintfA(to, "%s\\%s", buf, drv);
    if ((err = Copy95(from, to)) != 0)
        return err;
    wsprintfA(to, "%s\\%s", buf, drv4);
    if ((err = Copy95(from, to)) != 0)
        return err;
    for (i = 0; gProd->shades && i < SHORT_TOOLS; i++) {     /* an MDA has nothing to choose */
        wsprintfA(from, "%s%s", dir, gaTools[i]);
        wsprintfA(to, "%s\\%s", buf, gaTools[i]);
        if ((err = Copy95(from, to)) != 0)
            return err;
    }
    wsprintfA(from, "%s%s", dir, VXD);
    wsprintfA(to, "%s\\%s", buf, VXD);
    if ((err = Copy95(from, to)) != 0)
        return err;
    GetWindowsDirectoryA(buf, sizeof(buf) - 32);
    wsprintfA(from, "%sprevga.inf", dir);
    wsprintfA(to, "%s\\INF\\PREVGA.INF", buf);
    return Copy95(from, to);
}

/* Windows 95: what prevga.inf says, without an installer. */
static DWORD Install95(const char *dir)
{
    static char key[MAX_PATH], buf[MAX_PATH];
    char driver[64], drv[16], drv4[16], mode[24];
    const char *cols = gProd->cols && lstrcmpA(gProd->cols, "720") == 0 ? "720" : "640";
    static const char *bpps[] = { "8", "16", "32" };
    HKEY hKey, hDev;
    DWORD i, err;

    gszStep = "find the display adapter";
    if (!FindDisplay95(key, driver, sizeof(driver)))
        return ERROR_NO_SUCH_DEVINST;

    if ((err = CopyFiles95(dir)) != 0)
        return err;
    wsprintfA(drv, "%s.drv", gProd->prod);
    wsprintfA(drv4, "%s4.drv", gProd->prod);
    CharLowerA(drv);
    CharLowerA(drv4);

    gszStep = "write the settings";
    wsprintfA(buf, "System\\CurrentControlSet\\Services\\Class\\%s", driver);
    err = RegOpenKeyExA(HKEY_LOCAL_MACHINE, buf, 0, KEY_ALL_ACCESS, &hKey);
    if (err)
        return err;
    err = RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_ALL_ACCESS, &hDev);
    if (err) {
        RegCloseKey(hKey);
        return err;
    }
    RegDeleteKeyA(hKey, "DEFAULT");     /* on 95 with everything in them */
    RegDeleteKeyA(hKey, "MODES");
    RegDeleteKeyA(hKey, "CURRENT");
    gErr95 = 0;
    Set95(hKey, "", "Ver", "4.0");
    Set95(hKey, "", "DevLoader", "*vdd");
    Set95(hKey, "", "DriverDesc", gProd->model);
    Set95(hKey, "", "ProviderName", "PreVGA");
    Set95(hKey, "", "InfPath", "PREVGA.INF");
    Set95(hKey, "", "InfSection", gProd->prod);
    wsprintfA(mode, "4,%s,480", cols);
    Set95(hKey, "DEFAULT", "Mode", mode);
    Set95(hKey, "DEFAULT", "drv", drv);
    Set95(hKey, "DEFAULT", "vdd", "*vdd");
    Set95(hKey, "DEFAULT", "minivdd", VXD);
    Set95(hKey, "DEFAULT", "RefreshRate", "-1");
    wsprintfA(buf, "MODES\\4\\%s,480", cols);
    Set95(hKey, buf, "drv", drv4);
    Set95(hKey, buf, "vdd", "*vdd");
    for (i = 0; !Only16() && i < 3; i++) {
        wsprintfA(buf, "MODES\\%s\\%s,480", bpps[i], cols);
        Set95(hKey, buf, NULL, NULL);
    }
    Set95(hDev, "", "DeviceDesc", gProd->model);
    Set95(hDev, "", "Mfg", "PreVGA");
    RegCloseKey(hKey);
    RegCloseKey(hDev);
    UsePnpDriver();
    return gErr95;
}

#define CLASS_DISPLAY "System\\CurrentControlSet\\Services\\Class\\Display"

/* What UsePnpDriver changes in SYSTEM.INI. */
static const char *gaIni[][2] = {
    { "boot", "display.drv" }, { "386Enh", "display" }, { "boot", "386Grabber" },
    { "boot.description", "display.drv" }
};

/* The PreVGA driver of the adapter with this number in the registry. */
static const PRODUCT *ClassProduct(const char *number)
{
    char key[128], desc[128];
    DWORD i;

    wsprintfA(key, "%s\\%s", CLASS_DISPLAY, number);
    if (GetValue(key, "DriverDesc", desc, sizeof(desc)))
        for (i = 0; i < PRODUCTS; i++)
            if (lstrcmpiA(gaProducts[i].model, desc) == 0)
                return &gaProducts[i];
    return NULL;
}

/* 95, 98 and ME: keeps the settings of the adapter's present driver. */
static void Save9x(void)
{
    static char key[MAX_PATH], from[MAX_PATH], text[128];
    char driver[64], name[8];
    DWORD i;

    if (!FindDisplay95(key, driver, sizeof(driver)))
        return;
    wsprintfA(from, "System\\CurrentControlSet\\Services\\Class\\%s", driver);
    if (!CopyKey(HKEY_LOCAL_MACHINE, from, HKEY_LOCAL_MACHINE, PREVIOUS "\\Class") ||
        !CopyKey(HKEY_LOCAL_MACHINE, key, HKEY_LOCAL_MACHINE, PREVIOUS "\\Enum")) {
        DeleteTree(HKEY_LOCAL_MACHINE, PREVIOUS);
        return;
    }
    CopyKey(HKEY_CURRENT_CONFIG, "Display\\Settings", HKEY_LOCAL_MACHINE, PREVIOUS "\\Mode");
    for (i = 0; i < sizeof(gaIni) / sizeof(gaIni[0]); i++) {
        GetPrivateProfileStringA(gaIni[i][0], gaIni[i][1], "", text, sizeof(text), "system.ini");
        wsprintfA(name, "Ini%lu", i);
        SetValue(PREVIOUS, name, text, 0);
    }
    SetValue(PREVIOUS, "EnumKey", key, 0);
    SetValue(PREVIOUS, "ClassKey", from, 0);
}

/* Deletes a file at the next start; Windows still uses it. */
static void DeleteLater95(const char *file)
{
    typedef DWORD (WINAPI *PFN_SHORT)(LPCSTR, LPSTR, DWORD);   /* not on NT 3.1 */
    PFN_SHORT pfn;
    static char list[16384], path[MAX_PATH];
    DWORD n;

    if (GetFileAttributesA(file) == 0xFFFFFFFF)
        return;
    SetFileAttributesA(file, FILE_ATTRIBUTE_NORMAL);
    pfn = (PFN_SHORT)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetShortPathNameA");
    if (!pfn || !pfn(file, path, sizeof(path)))
        lstrcpyA(path, file);
    n = GetPrivateProfileSectionA("rename", list, sizeof(list) - MAX_PATH - 8, "wininit.ini");
    wsprintfA(list + n, "NUL=%s", path);
    list[n + lstrlenA(list + n) + 1] = 0;
    WritePrivateProfileSectionA("rename", list, "wininit.ini");
}

/* Deletes the files that match; keep names the folder, with \ at its end. */
static void DeleteFiles(const char *folder, const char *pattern)
{
    static char path[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;

    wsprintfA(path, "%s%s", folder, pattern);
    h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        wsprintfA(path, "%s%s", folder, fd.cFileName);
        SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
        DeleteFileA(path);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

/*
 * 95, 98 and ME: gives the adapter its old settings back. If they are not known,
 * it gets Windows' standard VGA driver.
 */
static DWORD Uninstall9x(void)
{
    static char key[MAX_PATH], saved[MAX_PATH], text[128], path[MAX_PATH], win[MAX_PATH];
    char number[32], driver[64], name[8];
    DWORD i, j, cb;
    HKEY hList, hKey;

    saved[0] = 0;
    GetValue(PREVIOUS, "ClassKey", saved, sizeof(saved));
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, CLASS_DISPLAY, 0, KEY_READ, &hList) == 0) {
        for (i = 0; ; i++) {
            cb = sizeof(number);
            if (RegEnumKeyExA(hList, i, number, &cb, NULL, NULL, NULL, NULL))
                break;
            if (!ClassProduct(number))
                continue;
            wsprintfA(key, "%s\\%s", CLASS_DISPLAY, number);
            if (lstrcmpiA(key, saved) == 0) {
                if (!CopyKey(HKEY_LOCAL_MACHINE, PREVIOUS "\\Class", HKEY_LOCAL_MACHINE, key))
                    return ERROR_CANTWRITE;
                if (GetValue(PREVIOUS, "EnumKey", path, sizeof(path)))
                    CopyKey(HKEY_LOCAL_MACHINE, PREVIOUS "\\Enum", HKEY_LOCAL_MACHINE, path);
                CopyKey(HKEY_LOCAL_MACHINE, PREVIOUS "\\Mode", HKEY_CURRENT_CONFIG,
                        "Display\\Settings");
                for (j = 0; j < sizeof(gaIni) / sizeof(gaIni[0]); j++) {
                    wsprintfA(name, "Ini%lu", j);
                    if (GetValue(PREVIOUS, name, text, sizeof(text)))
                        WritePrivateProfileStringA(gaIni[j][0], gaIni[j][1], text[0] ? text : NULL,
                                                   "system.ini");
                }
                continue;
            }
            if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_ALL_ACCESS, &hKey))
                return ERROR_CANTWRITE;
            ClearKey(hKey);
            gErr95 = 0;
            Set95(hKey, "", "Ver", "4.0");
            Set95(hKey, "", "DevLoader", "*vdd");
            Set95(hKey, "", "DriverDesc", "Standard Display Adapter (VGA)");
            Set95(hKey, "", "ProviderName", "Microsoft");
            Set95(hKey, "", "InfPath", "MSDISP.INF");
            Set95(hKey, "", "InfSection", "VGA");
            Set95(hKey, "DEFAULT", "Mode", "4,640,480");
            Set95(hKey, "DEFAULT", "drv", "vga.drv");
            Set95(hKey, "DEFAULT", "vdd", "*vdd");
            Set95(hKey, "MODES\\4\\640,480", NULL, NULL);
            RegCloseKey(hKey);
            if (gErr95)
                return gErr95;
            if (FindDisplay95(path, driver, sizeof(driver)))
                SetValue(path, "DeviceDesc", "Standard Display Adapter (VGA)", 0);
            WritePrivateProfileStringA("boot.description", "display.drv",
                                       "Standard Display Adapter (VGA)", "system.ini");
        }
        RegCloseKey(hList);
    }
    DeleteTree(HKEY_LOCAL_MACHINE, ME_VXD);
    WritePrivateProfileStringA("display", "bpp", NULL, "system.ini");
    GetPrivateProfileStringA("boot", "display.drv", "", text, sizeof(text), "system.ini");
    for (i = 0; i < PRODUCTS; i++) {
        wsprintfA(path, "%s.drv", gaProducts[i].prod);
        if (lstrcmpiA(path, text) == 0) {
            WritePrivateProfileStringA("boot", "display.drv", "pnpdrvr.drv", "system.ini");
            WritePrivateProfileStringA("boot.description", "display.drv",
                                       "Standard Display Adapter (VGA)", "system.ini");
        }
    }
    WritePrivateProfileStringA(NULL, NULL, NULL, "system.ini");

    GetSystemDirectoryA(win, sizeof(win) - 32);
    for (i = 0; i < PRODUCTS; i++) {
        wsprintfA(path, "%s\\%s.drv", win, gaProducts[i].prod);
        DeleteLater95(path);
        wsprintfA(path, "%s\\%s4.drv", win, gaProducts[i].prod);
        DeleteLater95(path);
    }
    for (i = 0; i < SHORT_TOOLS; i++) {
        wsprintfA(path, "%s\\%s", win, gaTools[i]);
        DeleteLater95(path);
    }
    wsprintfA(path, "%s\\%s", win, VXD);
    DeleteLater95(path);
    WritePrivateProfileStringA("PreVGA", NULL, NULL, "system.ini");
    GetWindowsDirectoryA(win, sizeof(win) - 32);
    wsprintfA(path, "%s\\INF\\", win);
    DeleteFiles(path, "*prevga.inf");
    wsprintfA(path, "%s\\INF\\OTHER\\", win);       /* 98 and ME */
    DeleteFiles(path, "*prevga.inf");
    return 0;
}

/* Deletes a file now, or at the next start if it is in use. */
static void DeleteNt(const char *file)
{
    SetFileAttributesA(file, FILE_ATTRIBUTE_NORMAL);
    if (!DeleteFileA(file) && GetLastError() != ERROR_FILE_NOT_FOUND)
        MoveFileExA(file, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
}

/* PreVGA UniConfig, and the categories of its Control Panel item in XP and in Vista and 7. */
static void DeleteTools(const char *sys)
{
    static const char *keys[] = {
        "{305CA226-D286-468e-B848-2B2E8E697B74} 2", "System.ControlPanel.Category"
    };
    char path[MAX_PATH], key[160];
    HKEY hKey;
    int i;

    wsprintfA(path, "%s\\uniconfig.cpl", sys);
    for (i = 0; i < 2; i++) {
        wsprintfA(key, "Software\\Microsoft\\Windows\\CurrentVersion\\Control Panel\\"
                  "Extended Properties\\%s", keys[i]);
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_SET_VALUE, &hKey) == 0) {
            RegDeleteValueA(hKey, path);
            RegCloseKey(hKey);
        }
    }
    for (i = 0; i < sizeof(gaTools) / sizeof(gaTools[0]); i++) {
        wsprintfA(path, "%s\\%s", sys, gaTools[i]);
        DeleteNt(path);
    }
}

/* Before 0.5.3 uniconfig.exe was called unicolor.exe. */
static void DeleteOldTool(void)
{
    char path[MAX_PATH];

    GetSystemDirectoryA(path, sizeof(path) - 16);
    lstrcatA(path, "\\unicolor.exe");
    DeleteNt(path);
}

/* The PreVGA driver of a display adapter; NULL for others. */
static const PRODUCT *DeviceProduct(HDEVINFO hdi, SP_DEVINFO_DATA *dd)
{
    char service[64];

    service[0] = 0;
    if (!SetupDiGetDeviceRegistryPropertyA(hdi, dd, SPDRP_SERVICE, NULL, (BYTE *)service,
                                           sizeof(service), NULL))
        return NULL;
    return Product(service);
}

/* Which PreVGA driver does Windows use? */
static const PRODUCT *Current(void)
{
    static union { QUERY_SERVICE_CONFIGA c; char b[8192]; } cfg;
    const PRODUCT *prod = NULL;
    char number[32];
    HKEY hKey;
    HDEVINFO hdi;
    SP_DEVINFO_DATA dd;
    SC_HANDLE hScm, hSvc;
    DWORD i, cb;

    if (gWin9x) {
        if (IsMe()) {                       /* the adapter may be gone: see ME_VXD */
            GetPrivateProfileStringA("boot", "display.drv", "", cfg.b, sizeof(cfg.b), "system.ini");
            for (i = 0; i < PRODUCTS; i++) {
                wsprintfA(number, "%s.drv", gaProducts[i].prod);
                if (lstrcmpiA(number, cfg.b) == 0)
                    return &gaProducts[i];
            }
        }
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, CLASS_DISPLAY, 0, KEY_READ, &hKey))
            return NULL;
        for (i = 0; prod == NULL; i++) {
            cb = sizeof(number);
            if (RegEnumKeyExA(hKey, i, number, &cb, NULL, NULL, NULL, NULL))
                break;
            prod = ClassProduct(number);
        }
        RegCloseKey(hKey);
    } else if (LOBYTE(LOWORD(GetVersion())) >= 5) {
        hdi = SetupDiGetClassDevsA(&gGuidDisplay, NULL, NULL, DIGCF_PRESENT);
        if (hdi == INVALID_HANDLE_VALUE)
            return NULL;
        for (i = 0; prod == NULL; i++) {
            dd.cbSize = sizeof(dd);
            if (!SetupDiEnumDeviceInfo(hdi, i, &dd))
                break;
            prod = DeviceProduct(hdi, &dd);
        }
        SetupDiDestroyDeviceInfoList(hdi);
    } else {
        hScm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
        if (hScm == NULL)
            return NULL;
        for (i = 0; prod == NULL && i < PRODUCTS; i++) {
            hSvc = OpenServiceA(hScm, gaProducts[i].prod, SERVICE_QUERY_CONFIG);
            if (hSvc == NULL)
                continue;
            if (QueryServiceConfigA(hSvc, &cfg.c, sizeof(cfg), &cb) &&
                cfg.c.dwStartType != SERVICE_DISABLED)
                prod = &gaProducts[i];
            CloseServiceHandle(hSvc);
        }
        CloseServiceHandle(hScm);
    }
    return prod;
}

/*
 * 2000 and later: removes the adapters with our driver, like Uninstall in Device
 * Manager. At the next start Windows finds them again. Our INF files must be gone
 * by then, or Windows would choose them once more.
 */
static DWORD RemovePnp(void)
{
    static char path[MAX_PATH], win[MAX_PATH], text[8];
    typedef BOOL (WINAPI *PFN_UNINF)(LPCSTR, DWORD, PVOID);
    PFN_UNINF pfn = (PFN_UNINF)GetProcAddress(LoadLibraryA("setupapi.dll"),
                                              "SetupUninstallOEMInfA");    /* not on 2000 */
    SP_REMOVEDEVICE_PARAMS rp;
    SP_DEVINFO_DATA dd;
    WIN32_FIND_DATAA fd;
    HDEVINFO hdi;
    HANDLE h;
    DWORD i, n, err = 0;

    hdi = SetupDiGetClassDevsA(&gGuidDisplay, NULL, NULL, 0);
    if (hdi == INVALID_HANDLE_VALUE)
        return LastError();
    for (i = 0; ; i++) {
        dd.cbSize = sizeof(dd);
        if (!SetupDiEnumDeviceInfo(hdi, i, &dd))
            break;
        if (!DeviceProduct(hdi, &dd))
            continue;
        rp.ClassInstallHeader.cbSize = sizeof(SP_CLASSINSTALL_HEADER);
        rp.ClassInstallHeader.InstallFunction = DIF_REMOVE;
        rp.Scope = DI_REMOVEDEVICE_GLOBAL;
        rp.HwProfile = 0;
        if (!SetupDiSetClassInstallParamsA(hdi, &dd, &rp.ClassInstallHeader, sizeof(rp)) ||
            !SetupDiCallClassInstaller(DIF_REMOVE, hdi, &dd))
            err = LastError();
    }
    SetupDiDestroyDeviceInfoList(hdi);
    if (err)
        return err;

    GetWindowsDirectoryA(win, sizeof(win) - 32);
    wsprintfA(path, "%s\\inf\\oem*.inf", win);
    h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    do {
        wsprintfA(path, "%s\\inf\\%s", win, fd.cFileName);
        for (i = 0; i < PRODUCTS; i++) {
            char sys[16];
            wsprintfA(sys, "%s.sys", gaProducts[i].prod);
            if (GetPrivateProfileStringA("SourceDisksFiles", sys, "", text, sizeof(text), path))
                break;
        }
        if (i == PRODUCTS)
            continue;
        if (pfn == NULL || !pfn(fd.cFileName, 1 /* SUOI_FORCEDELETE */, NULL)) {
            DeleteNt(path);
            n = lstrlenA(path);
            lstrcpyA(path + n - 3, "pnf");
            DeleteNt(path);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return 0;
}

/* NT 3.x and 4.0: enables the drivers again that setup disabled. */
static void EnablePrevious(SC_HANDLE hScm)
{
    char name[256];
    DWORD i, cb, start, size, type;
    SC_HANDLE hSvc;
    HKEY hKey;

    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, PREVIOUS, 0, KEY_READ, &hKey))
        return;
    for (i = 0; ; i++) {
        cb = sizeof(name);
        size = sizeof(start);
        if (RegEnumValueA(hKey, i, name, &cb, NULL, &type, (BYTE *)&start, &size))
            break;
        hSvc = OpenServiceA(hScm, name, SERVICE_CHANGE_CONFIG);
        if (hSvc) {
            ChangeServiceConfigA(hSvc, SERVICE_NO_CHANGE, start, SERVICE_NO_CHANGE,
                                 NULL, NULL, NULL, NULL, NULL, NULL, NULL);
            CloseServiceHandle(hSvc);
        }
    }
    RegCloseKey(hKey);
}

static DWORD UninstallNt(BOOL current)
{
    static char path[MAX_PATH], sys[MAX_PATH], win[MAX_PATH];
    static const char *keys[] = {
        "System\\CurrentControlSet\\Services\\EventLog\\System\\%s",
        "System\\CurrentControlSet\\Hardware Profiles\\Current\\System\\CurrentControlSet\\Services\\%s"
    };
    SC_HANDLE hScm, hSvc;
    DWORD i, j, err = 0;
    HKEY hKey;
    HWND wait;

    hScm = OpenSCManagerA(NULL, NULL, SC_MANAGER_ENUMERATE_SERVICE | SC_MANAGER_CREATE_SERVICE);
    if (hScm == NULL)
        return LastError();
    gszWait = "\nUninstalling the driver, please wait...";
    wait = Wait();
    if (LOBYTE(LOWORD(GetVersion())) >= 5)
        err = RemovePnp();
    else if (current)
        EnablePrevious(hScm);

    GetSystemDirectoryA(sys, sizeof(sys) - 32);
    if (gNt3 && err == 0) {                 /* without its fonts Windows would not start */
        err = SetFonts3(480);
        for (i = 0; err == 0 && i < 4; i++) {
            wsprintfA(path, "%s\\%s", sys, gaFontSmall[i]);
            DeleteNt(path);
        }
    }
    for (i = 0; err == 0 && i < PRODUCTS; i++) {
        const char *prod = gaProducts[i].prod;

        hSvc = OpenServiceA(hScm, prod, SERVICE_CHANGE_CONFIG | DELETE);
        if (hSvc) {
            /* It still runs, so Windows deletes it at the next start, but only after the
               time to load it. */
            ChangeServiceConfigA(hSvc, SERVICE_NO_CHANGE, SERVICE_DISABLED, SERVICE_NO_CHANGE,
                                 NULL, NULL, NULL, NULL, NULL, NULL, NULL);
            if (!DeleteService(hSvc) && GetLastError() != ERROR_SERVICE_MARKED_FOR_DELETE)
                err = LastError();
            CloseServiceHandle(hSvc);
        }
        for (j = 0; j < sizeof(keys) / sizeof(keys[0]); j++) {
            wsprintfA(path, keys[j], prod);
            DeleteTree(HKEY_LOCAL_MACHINE, path);
        }
        wsprintfA(path, "%s\\drivers\\%s.sys", sys, prod);
        DeleteNt(path);
        wsprintfA(path, "%s\\%s.dll", sys, prod);
        DeleteNt(path);
        /* NT 4.0: the step for the first logon, if there was none yet */
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce",
                          0, KEY_ALL_ACCESS, &hKey) == 0) {
            wsprintfA(path, "%sClearNewDisplay", prod);
            RegDeleteValueA(hKey, path);
            RegCloseKey(hKey);
        }
    }
    CloseServiceHandle(hScm);
    if (err == 0) {
        DeleteTools(sys);
        DeleteOldTool();
        GetWindowsDirectoryA(win, sizeof(win) - 32);
        wsprintfA(path, "%s\\inf\\prevga.inf", win);
        DeleteNt(path);
        wsprintfA(path, "%s\\inf\\prevga.pnf", win);
        DeleteNt(path);
    }
    if (wait)
        DestroyWindow(wait);
    return err;
}

/* The copy of this program that uninstalls. */
static void OwnCopy(char *path)
{
    GetWindowsDirectoryA(path, MAX_PATH - 16);
    lstrcatA(path, path[lstrlenA(path) - 1] == '\\' ? "prevga.exe" : "\\prevga.exe");
}

/* Before installing: what is saved belongs to the driver Windows uses now. */
static void Remember(void)
{
    if (Current())
        return;
    DeleteTree(HKEY_LOCAL_MACHINE, PREVIOUS);
    if (gWin9x)
        Save9x();
}

/* After installing: the copy and the entry in Add/Remove Programs. */
static void AddUninstall(void)
{
    static char self[MAX_PATH], copy[MAX_PATH], text[MAX_PATH + 8];

    SetValue(STATE, "Driver", gProd->prod, 0);
    GetModuleFileNameA(NULL, self, sizeof(self));
    OwnCopy(copy);
    if (lstrcmpiA(self, copy) != 0) {
        SetFileAttributesA(copy, FILE_ATTRIBUTE_NORMAL);
        if (!CopyFileA(self, copy, FALSE)) {
            Ask("The driver is installed, but this program could not copy itself to the Windows "
                "folder. To uninstall later, run it from the disc again.", MB_ICONEXCLAMATION);
            return;
        }
        SetFileAttributesA(copy, FILE_ATTRIBUTE_NORMAL);
    }
    if (gNt3)
        return;
    wsprintfA(text, "PreVGA display driver (%s)", gProd->prod);
    SetValue(UNINSTALL, "DisplayName", text, 0);
    SetValue(UNINSTALL, "UninstallString", copy, 0);
    SetValue(UNINSTALL, "Publisher", "PreVGA", 0);
    wsprintfA(text, "%s,0", copy);
    SetValue(UNINSTALL, "DisplayIcon", text, 0);
    SetValue(UNINSTALL, "NoModify", NULL, 1);
    SetValue(UNINSTALL, "NoRepair", NULL, 1);
}

#define MANUAL_9X "\n\nThe driver can also be installed by hand, see readme.txt."

/* Which card's driver to install. */
static void ChooseCard(void)
{
    INT_PTR card;

    gProd = CardOption();
    if (gProd == NULL) {
        if (gQuiet)
            ExitProcess(2);
        card = DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(IDD_CARD), Owner(),
                               CardDlg, 0);
        if (card < 0 || card >= PRODUCTS)
            ExitProcess(1);
        gProd = &gaProducts[card];
    }
    wsprintfA(gszTitle, "PreVGA Setup - %s", gProd->prod);
}

#define BOOT_DONE 4     /* in BootScreen; 1 and 2: options added to boot.ini */

/* What setup changed for the text mode boot screen. */
static DWORD BootScreen(void)
{
    DWORD v = 0;

    if (GetValue(STATE, "BootScreen", &v, sizeof(v)))
        return v;
    /* the first setup with this did not write it down */
    if (GetFileAttributesA(gWin9x ? "C:\\MSDOS.PVG" : "C:\\boot.pvg") != 0xFFFFFFFF)
        return BOOT_DONE | 1 | 2;
    return 0;
}

/*
 * The boot screens of Windows 95 and later, except NT 4.0, are pictures for VGA.
 * On request Windows shows text there instead, which every card can show.
 */
static BOOL AskTextStart(void)
{
    return !gQuiet && !BootScreen() &&
        Ask("Windows shows a picture made for VGA while it boots. Older cards cannot show it "
        "correctly.\n\n"
        "Set the Windows boot screen to text mode?\n\n"
        "This changes only the boot screen, not Windows itself.\n\n"
        "Yes: text mode boot screen (recommended for older cards)\n"
        "No: keep the boot screen as it is", MB_ICONQUESTION | MB_YESNO) == IDYES;
}

/* Is text at the start of line, or, if anywhere, somewhere in it? Ignores case. */
static BOOL InLine(const char *line, const char *end, const char *text, BOOL anywhere)
{
    static char part[MAX_PATH * 2];
    int n = lstrlenA(text);

    if (n >= sizeof(part))
        return FALSE;
    for (; line + n <= end; line++) {
        CopyText(part, line, n + 1);
        if (lstrcmpiA(part, text) == 0)
            return TRUE;
        if (!anywhere)
            break;
    }
    return FALSE;
}

/* A small text file as a string; 0 if it cannot be read or is too large. */
static DWORD ReadText(const char *file, char *text, DWORD cb)
{
    HANDLE h = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, 0, NULL);
    DWORD n = 0;

    if (h == INVALID_HANDLE_VALUE)
        return 0;
    if (!ReadFile(h, text, cb, &n, NULL) || n == cb)
        n = 0;
    CloseHandle(h);
    text[n] = 0;
    return n;
}

/*
 * Replaces a start file of Windows in place, so that it keeps its attributes and
 * permissions. The first original stays in backup, and comes back after an error.
 */
static BOOL WriteText(const char *file, const char *backup, const char *text, DWORD cb)
{
    DWORD attr = GetFileAttributesA(file), n;
    HANDLE h;
    BOOL ok;

    CopyFileA(file, backup, TRUE);
    if (attr == 0xFFFFFFFF || GetFileAttributesA(backup) == 0xFFFFFFFF)
        return FALSE;
    SetFileAttributesA(file, FILE_ATTRIBUTE_NORMAL);
    h = CreateFileA(file, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    ok = h != INVALID_HANDLE_VALUE;
    if (ok) {
        ok = WriteFile(h, text, cb, &n, NULL) && n == cb && SetEndOfFile(h) && FlushFileBuffers(h);
        CloseHandle(h);
        if (!ok)
            CopyFileA(backup, file, FALSE);
    }
    SetFileAttributesA(file, attr);
    return ok;
}

/* The end of the line at p, and the start of the next one. */
static const char *LineEnd(const char *p, const char **next)
{
    const char *end;

    while (*p && *p != '\r' && *p != '\n')
        p++;
    for (end = p; *p == '\r' || *p == '\n'; p++)
        ;
    *next = p;
    return end;
}

static char gOld[16384], gText[16384 + 1024];
static DWORD gOut;

static void Add(const char *from, const char *to)
{
    while (from < to && gOut < sizeof(gText))
        ((volatile char *)gText)[gOut++] = *from++;     /* or it becomes memcpy */
}

/*
 * 95, 98 and ME: Logo=0 in MSDOS.SYS, and no pictures for shutting down. With undo
 * the old Logo line, if there was one, comes back.
 */
static BOOL TextStart9x(BOOL undo)
{
    static const char *pics[] = { "logow", "logos" };
    char file[] = "C:\\MSDOS.SYS", backup[] = "C:\\MSDOS.PVG";
    char drive[4], logo[16], old[8], win[MAX_PATH], pic[MAX_PATH + 16], away[MAX_PATH + 16];
    const char *p, *end, *next;
    DWORD i;
    BOOL options = FALSE, added = FALSE;

    /* on a compressed disk, the real file is on the host drive */
    GetPrivateProfileStringA("Paths", "HostWinBootDrv", "C", drive, sizeof(drive), file);
    file[0] = backup[0] = drive[0];
    if (!ReadText(file, gOld, sizeof(gOld)))
        return FALSE;
    lstrcpyA(logo, "Logo=0\r\n");
    if (undo) {
        GetPrivateProfileStringA("Options", "Logo", "", old, sizeof(old), backup);
        logo[0] = 0;
        if (old[0])
            wsprintfA(logo, "Logo=%s\r\n", old);
    }
    /* WritePrivateProfileString refuses this file */
    gOut = 0;
    for (p = gOld; *p; p = next) {
        end = LineEnd(p, &next);
        if (*p == '[')
            options = InLine(p, end, "[Options]", FALSE);
        if (options && InLine(p, end, "Logo=", FALSE))
            continue;
        Add(p, next);
        if (options && *p == '[') {
            Add(logo, logo + lstrlenA(logo));
            added = TRUE;
        }
    }
    if (!added || gOut >= sizeof(gText) || !WriteText(file, backup, gText, gOut))
        return FALSE;

    GetWindowsDirectoryA(win, sizeof(win));
    for (i = 0; i < 2; i++) {
        wsprintfA(pic, "%s\\%s.sys", win, pics[i]);
        wsprintfA(away, "%s\\%s.pvg", win, pics[i]);
        if (undo)
            MoveFileA(away, pic);
        else
            MoveFileA(pic, away);
    }
    if (undo) {
        SetFileAttributesA(backup, FILE_ATTRIBUTE_NORMAL);
        DeleteFileA(backup);
    }
    return TRUE;
}

/*
 * Windows 2000 does not keep the name of its boot.ini entry, so this looks for the
 * one with the same Windows folder (dir, "\\WINNT"). FALSE if entries on different
 * disks have it.
 */
static BOOL FindEntry(const char *ini, const char *dir, char *entry, int cch)
{
    const char *p, *e;
    int n = lstrlenA(dir);

    entry[0] = 0;
    for (p = ini; *p; p = e) {
        for (e = p; *e && *e != '=' && *e != '\r' && *e != '\n'; e++)
            ;
        while (*e == '=' && e > p && e[-1] == ' ')
            e--;
        if ((*e == '=' || *e == ' ') && e - p > n && e - p < cch && InLine(e - n, e, dir, FALSE)) {
            if (entry[0] && !(lstrlenA(entry) == e - p && InLine(p, e, entry, FALSE)))
                return FALSE;
            CopyText(entry, p, (int)(e - p) + 1);
        }
        while (*e && *e != '\r' && *e != '\n')
            e++;
        while (*e == '\r' || *e == '\n')
            e++;
    }
    return entry[0] != 0;
}

/*
 * 2000 and XP: /noguiboot and /sos in boot.ini, for this Windows only. added gets a
 * bit for each option that was not there; with undo it says which to take away.
 */
static BOOL TextStartBootIni(DWORD *added, BOOL undo)
{
    static const char *opts[] = { " /noguiboot", " /sos" };
    static char entry[MAX_PATH * 2], win[MAX_PATH];
    const char *file = "C:\\boot.ini", *backup = "C:\\boot.pvg", *p, *end, *next;
    DWORD i, cb = MAX_PATH;
    BOOL found = FALSE;
    HKEY hKey;

    if (GetWindowsDirectoryA(win, sizeof(win)) < 4 || !ReadText(file, gOld, sizeof(gOld)))
        return FALSE;
    /* the entry: multi(0)disk(0)rdisk(0)partition(1)\WINDOWS */
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Control", 0, KEY_READ, &hKey))
        return FALSE;
    i = RegQueryValueExA(hKey, "SystemBootDevice", NULL, NULL, (BYTE *)entry, &cb);
    RegCloseKey(hKey);
    if (i == 0)
        lstrcatA(entry, win + 2);
    else if (!FindEntry(gOld, win + 2, entry, sizeof(entry)))
        return FALSE;

    gOut = 0;
    for (p = gOld; *p; p = next) {
        end = LineEnd(p, &next);
        if (!InLine(p, end, entry, FALSE) ||
            (p[lstrlenA(entry)] != '=' && p[lstrlenA(entry)] != ' ')) {
            Add(p, next);
            continue;
        }
        found = TRUE;
        while (undo && p < end) {
            for (i = 0; i < 2; i++) {
                const char *after = p + lstrlenA(opts[i]);
                if ((*added & (1 << i)) && InLine(p, end, opts[i], FALSE) &&
                    (after == end || *after == ' '))
                    break;
            }
            if (i < 2) {
                p += lstrlenA(opts[i]);
            } else {
                Add(p, p + 1);
                p++;
            }
        }
        Add(p, end);
        for (i = 0; !undo && i < 2; i++)
            if (!InLine(p, end, opts[i] + 1, TRUE)) {
                Add(opts[i], opts[i] + lstrlenA(opts[i]));
                *added |= 1 << i;
            }
        Add(end, next);
    }
    if (!found || gOut >= sizeof(gText) || !WriteText(file, backup, gText, gOut))
        return FALSE;
    if (undo) {
        SetFileAttributesA(backup, FILE_ATTRIBUTE_NORMAL);
        DeleteFileA(backup);
    }
    return TRUE;
}

/*
 * Vista and 7 have the same options in the boot configuration data. They would draw
 * the text in a graphics mode, so a third option turns those off.
 */
static BOOL Bcdedit(const char *option, BOOL undo)
{
    char cmd[MAX_PATH + 64], sys[MAX_PATH];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 1;

    GetSystemDirectoryA(sys, sizeof(sys));
    wsprintfA(cmd, undo ? "\"%s\\bcdedit.exe\" /deletevalue {current} %s"
                        : "\"%s\\bcdedit.exe\" /set {current} %s on", sys, option);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return FALSE;
    if (WaitForSingleObject(pi.hProcess, 30000) != WAIT_OBJECT_0) {
        TerminateProcess(pi.hProcess, 1);       /* or it could still change something later */
        WaitForSingleObject(pi.hProcess, 5000);
    }
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}

static BOOL TextStartBcd(BOOL undo)
{
    static const char *opts[] = { "quietboot", "sos", "graphicsmodedisabled" };
    DWORD i;

    for (i = 0; i < sizeof(opts) / sizeof(opts[0]); i++)
        if (!Bcdedit(opts[i], undo) && !undo) {
            /* All or nothing: uninstalling only undoes what was recorded as done. */
            do
                Bcdedit(opts[i], TRUE);
            while (i-- > 0);
            return FALSE;
        }
    return TRUE;                                /* undo: an option may be gone already */
}

/* Sets the boot screen to text mode, or back to what it was. */
static BOOL TextStart(BOOL undo)
{
    DWORD bits = undo ? BootScreen() : 0;
    BOOL ok;

    if (undo && bits == 0)
        return TRUE;
    ok = gWin9x ? TextStart9x(undo) :
         LOBYTE(LOWORD(GetVersion())) == 5 ? TextStartBootIni(&bits, undo) : TextStartBcd(undo);
    if (ok && !undo)
        SetValue(STATE, "BootScreen", NULL, bits | BOOT_DONE);
    return ok;
}

#define NO_TEXT_START "The boot screen could not be set to text mode, but the driver is installed."

/* Uninstalled, but not restarted yet? Installing now would lose its files then. */
static BOOL Pending(void);

/*
 * Without scrolling, window parts and text are smaller (not on NT 3.x, see fonts3.h).
 * PreVGA UniConfig does that, for this user and for the dialogs of all. lines NULL:
 * back to the normal ones.
 */
static void Sizes(const char *lines)
{
    static char cmd[MAX_PATH + 24];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HKEY hKey;

    if (gNt3)
        return;
    if (lines == NULL) {                        /* an older UniConfig does not know this */
        if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\PreVGA\\Sizes", 0, KEY_READ, &hKey) == 0)
            RegCloseKey(hKey);
        else if (!KeyExists("Software\\PreVGA\\Substitutes"))
            return;
    }
    cmd[0] = '"';
    GetSystemDirectoryA(cmd + 1, MAX_PATH - 16);
    wsprintfA(cmd + lstrlenA(cmd), "\\%s\" %s%s", gaTools[gWin9x ? 0 : SHORT_TOOLS],
              lines ? "/small " : "/normal", lines ? lines : "");
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        DWORD start = GetTickCount();
        MSG msg;

        /* It sends a message to all windows, so ours must answer. */
        while (MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, 5000, QS_ALLINPUT) != WAIT_OBJECT_0 &&
               GetTickCount() - start < 60000)
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE))
                DispatchMessageA(&msg);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

static BOOL Pending(void)
{
    const char *p;

    if (!gWin9x)
        return KeyExists(PENDING);
    GetPrivateProfileSectionA("rename", gOld, sizeof(gOld), "wininit.ini");
    for (p = gOld; *p; p += lstrlenA(p) + 1)
        if (InLine(p, p + lstrlenA(p), "\\prevga.exe", TRUE))
            return TRUE;
    return FALSE;
}

static void AskRestart(void)
{
    if (Ask(gszMsg, MB_ICONQUESTION | MB_YESNO) == IDYES)
        Restart();
    ExitProcess(4);
}

static void Uninstall(const PRODUCT *prod)
{
    static char copy[MAX_PATH];
    static const char *fonts[] = { "pvsmal10.fon", "pvsmal8.fon" };
    DWORD err, disp;
    BOOL boot;
    HKEY hKey;

    Sizes(NULL);
    err = gWin9x ? Uninstall9x() : UninstallNt(prod != NULL);
    if (err) {
        wsprintfA(gszMsg, "PreVGA could not be uninstalled (error 0x%08lX).%s", err,
                  err == ERROR_ACCESS_DENIED ? "\nPlease log on as an administrator." : "");
        Fail(gszMsg, 1);
    }
    boot = TextStart(TRUE);
    DeleteTree(HKEY_LOCAL_MACHINE, UNINSTALL);
    DeleteTree(HKEY_LOCAL_MACHINE, STATE);
    for (disp = 0; disp < 2; disp++) {
        GetWindowsDirectoryA(copy, sizeof(copy) - 24);
        wsprintfA(copy + lstrlenA(copy), "\\Fonts\\%s", fonts[disp]);
        if (gWin9x)
            DeleteLater95(copy);
        else
            DeleteNt(copy);
    }
    OwnCopy(copy);
    if (gWin9x) {
        DeleteLater95(copy);
    } else {
        DeleteNt(copy);
        if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, PENDING, 0, NULL, REG_OPTION_VOLATILE,
                            KEY_ALL_ACCESS, NULL, &hKey, &disp) == 0)
            RegCloseKey(hKey);
    }
    if (!boot)
        Ask("The boot screen could not be changed back. See readme.txt on the disc.",
            MB_ICONEXCLAMATION);
    lstrcpyA(gszMsg, "PreVGA is uninstalled. Windows must restart to finish.\n\nRestart now?");
    AskRestart();
}

#define ITS_OWN "Windows will use its own display driver again, which needs a VGA or newer card."

/* Uninstall, change the driver, or neither, when there is one already. */
static void CheckInstalled(BOOL drivers)
{
    const PRODUCT *prod;
    const char *name;
    int answer;

    if (Pending()) {
        lstrcpyA(gszMsg, "PreVGA was uninstalled. Windows must restart first.\n\nRestart now?");
        AskRestart();
    }
    prod = Current();
    name = prod ? prod->prod : "PreVGA";
    if (prod == NULL && !KeyExists(STATE)) {
        if (drivers)
            return;
        Fail("No PreVGA driver is installed.\n\nThis program can only uninstall, because the "
             "drivers are not next to it. To install one, run setup.exe from the PreVGA CD or "
             "floppy, or copy the whole disc to a folder.", 2);
    }
    if (drivers) {
        wsprintfA(gszMsg, "%s is already installed. Do you want to uninstall it?\n\n"
                  "Yes: uninstall. " ITS_OWN "\n"
                  "No: change the driver\n"
                  "Cancel: exit", name);
        answer = Ask(gszMsg, MB_ICONQUESTION | MB_YESNOCANCEL | MB_DEFBUTTON3);
        if (answer == IDNO)
            return;
    } else {
        wsprintfA(gszMsg, "Do you want to uninstall %s?\n\n" ITS_OWN, name);
        answer = gQuiet ? IDYES : Ask(gszMsg, MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2);
    }
    if (answer != IDYES)
        ExitProcess(1);
    Uninstall(prod);
}

static void Setup9x(const char *dir, BOOL win95)
{
    static char inf[MAX_PATH];
    DWORD err;
    BOOL text;

    wsprintfA(inf, "%sprevga.inf", dir);
    if (!win95 && LoadLibraryA("setupapi.dll") == NULL)
        Fail("This Windows has no setupapi.dll, which this program needs." MANUAL_9X, 3);

    if (gProd->shades == NULL && !gQuiet && Ask(MDA_WARNING,
            MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON1) != IDYES)
        ExitProcess(1);

    text = AskTextStart();
    Remember();
    WritePrivateProfileStringA("PreVGA", NULL, NULL, "system.ini");     /* scrolling desktop */
    err = win95 ? Install95(dir) : Install9x(inf);
    if (err == ERROR_NO_SUCH_DEVINST && IsMe()) {       /* the card was changed already */
        err = CopyFiles95(dir);
        if (err == 0)
            UsePnpDriver();
    }
    if (err == ERROR_NO_SUCH_DEVINST)
        Fail("Windows has no display adapter in Device Manager, so there is nothing to "
             "install the driver on." MANUAL_9X, 1);
    if (err) {
        wsprintfA(gszMsg, "%s could not be installed: could not %s (error 0x%08lX)."
                  MANUAL_9X, gProd->prod, gszStep, err);
        Fail(gszMsg, 1);
    }
    Sizes(NULL);
    if (gProd->shades == NULL) {                /* UniConfig from another card's driver */
        for (err = 0; err < SHORT_TOOLS; err++) {
            GetSystemDirectoryA(inf, MAX_PATH - 16);
            lstrcatA(inf, "\\");
            lstrcatA(inf, gaTools[err]);
            DeleteFileA(inf);
        }
    }
    if (text && !TextStart(FALSE))
        Ask(NO_TEXT_START, MB_ICONEXCLAMATION);
    AddUninstall();
    wsprintfA(gszMsg, "%s is installed. Windows must restart to use it.\n\n"
              "%s%s%sTo uninstall, run setup again or use Add/Remove Programs.\n\n"
              "Restart now?", gProd->prod,
              gProd->shades == NULL ? "The screen will be in text mode and follow the mouse. "
              : "To change the ", gProd->shades == NULL ? ""
              : !gProd->card ? "colors" : Only16() ? "desktop size" : "colors or the desktop size",
              gProd->shades == NULL ? "" : " later, open PreVGA UniConfig in Control Panel. ");
    if (Ask(gszMsg, MB_ICONQUESTION | MB_YESNO) == IDYES)
        ExitWindowsEx(EWX_REBOOT, 0);
    ExitProcess(4);
}

void __stdcall Start(void)
{
    static char inf[MAX_PATH], dir[MAX_PATH], section[64], hint[320];
    DWORD n, i, err, ver = GetVersion();
    BOOL nt4 = LOBYTE(LOWORD(ver)) < 5, reboot = FALSE, plain = FALSE, text = FALSE, drivers;
    HMODULE hNewdev;
    PFN_UPDATE pfnUpdate = NULL;
    HINF hInf = NULL;

    gQuiet = Option('q');
    gNt3 = LOBYTE(LOWORD(ver)) < 4;
    gWin9x = (ver & 0x80000000) != 0;
    SetWindowsHookExA(WH_CBT, OnTop, NULL, GetCurrentThreadId());
    if (TooNew())
        Fail("PreVGA does not support Windows 8 or newer.\n\n"
             "It works on Windows 95, 98, ME, and 32-bit Windows NT 3.1 to Windows 7.", 5);
    if (Is64Bit())
        Fail("PreVGA does not support 64-bit Windows.\n\n"
             "It works on Windows 95, 98, ME, and 32-bit Windows NT 3.1 to Windows 7.", 5);
    n = GetModuleFileNameA(NULL, dir, sizeof(dir));
    while (n > 0 && dir[n - 1] != '\\')
        n--;
    if (n == 0 || n + 20 > sizeof(dir))
        ExitProcess(2);
    dir[n] = 0;
    lstrcatA(dir, gWin9x ? "win9x\\" : gNt3 ? "nt3\\" : nt4 ? "nt4\\" : "nt5\\");
    wsprintfA(inf, "%s%s", dir, gNt3 ? "oemsetup.inf" : gWin9x || nt4 ? "prevga.inf" : "uniega.inf");
    drivers = GetFileAttributesA(inf) != 0xFFFFFFFF && !Option('u');
    if (!gQuiet || Option('u'))
        CheckInstalled(drivers);
    else if (!drivers || Pending())
        ExitProcess(2);
    ChooseCard();
    if (gWin9x)
        Setup9x(dir, HIBYTE(LOWORD(ver)) < 10);

    if (nt4 && !gNt3) {
        wsprintfA(inf, "%sprevga.inf", dir);
        hInf = SetupOpenInfFileA(inf, NULL, INF_STYLE_WIN4, NULL);
        if (hInf == INVALID_HANDLE_VALUE) {
            err = LastError();
            wsprintfA(gszMsg, "%s could not be read (error 0x%08lX).", inf, err);
            Fail(gszMsg, 2);
        }
    }

    if (gProd->shades == NULL) {
        if (!gQuiet && Ask(MDA_WARNING, MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON1) != IDYES)
            ExitProcess(1);
    } else if (gProd->card) {
        if (!gQuiet) {
            wsprintfA(gszMsg, "%s shows only %s lines, less than many windows need.\n\n"
                "Use a %sx480 desktop that scrolls with the mouse?\n\n"
                "Yes: scrolling %sx480 desktop (recommended)\n"
                "No: plain %sx%s desktop",
                gProd->card, gProd->lines, gProd->cols, gProd->cols, gProd->cols, gProd->lines);
            i = Ask(gszMsg, MB_ICONQUESTION | MB_YESNOCANCEL);
            if (i != IDYES && i != IDNO)
                ExitProcess(1);
            plain = i == IDNO;
        }
    }

    if (!nt4)
        text = AskTextStart();

    Remember();
    if (gNt3) {
        err = InstallNt3(dir, plain);
        reboot = TRUE;
    } else if (nt4) {
        wsprintfA(section, "%s%s", gProd->prod, plain ? gProd->lines : "");
        err = InstallNt4(hInf, dir, section);
        reboot = TRUE;
        SetupCloseInfFile(hInf);
    } else {
        wsprintfA(inf, "%s%s%s.inf", dir, gProd->prod, plain ? gProd->lines : "");
        hNewdev = LoadLibraryA("newdev.dll");
        if (hNewdev)
            pfnUpdate = (PFN_UPDATE)GetProcAddress(hNewdev, "UpdateDriverForPlugAndPlayDevicesA");
        err = pfnUpdate ? InstallPnp(pfnUpdate, inf, &reboot) : LastError();
        if (err == 0)
            DeleteOldTool();
    }

    if (err) {
        wsprintfA(gszMsg, "%s could not be installed (error 0x%08lX).\n%s", gProd->prod, err,
                  err == ERROR_ACCESS_DENIED ? "Please log on as an administrator." :
                  nt4 ? "The installation was cancelled, or a file could not be copied." :
                  "No VGA-compatible display adapter was found, or the installation was "
                  "cancelled.");
        Fail(gszMsg, 1);
    }

    Sizes(plain ? gProd->lines : NULL);
    if (text && !TextStart(FALSE))
        Ask(NO_TEXT_START, MB_ICONEXCLAMATION);
    AddUninstall();

    if (gProd->shades == NULL)
        lstrcpyA(hint, "The screen will be in text mode and follow the mouse. ");
    else if (gNt3)
        lstrcpyA(hint, gProd->card ? "To change the desktop size later, open PreVGA UniConfig in "
                 "Control Panel. " : "");
    else    /* uniconfig.exe comes with the driver */
        wsprintfA(hint, "The screen will show full color, dithered%s. To change the colors%s "
                  "later, open PreVGA UniConfig in Control Panel. ", gProd->shades,
                  gProd->card ? " or the desktop size" : "");
    lstrcatA(hint, gNt3 ? "To uninstall, run setup again."
                        : "To uninstall, run setup again or use Add/Remove Programs.");
    if (reboot) {
        wsprintfA(gszMsg, "%s is installed. Windows must restart to use it.\n\n%s\n\nRestart now?",
                  gProd->prod, hint);
        if (Ask(gszMsg, MB_ICONQUESTION | MB_YESNO) == IDYES)
            Restart();
    } else {
        wsprintfA(gszMsg, "%s is installed.", gProd->prod);
        Ask(gszMsg, MB_ICONINFORMATION);
    }
    ExitProcess(reboot ? 4 : 0);
}
