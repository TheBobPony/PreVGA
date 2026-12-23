/*
 * uniconfig.cpl - the Control Panel item of uniconfig.exe. It only starts the program.
 * On 95 to ME and NT 3.x both are called uniconfg. Marked for version 3.10 too. No C runtime.
 */
#include <windows.h>
#include <cpl.h>
#include "cplres.h"

static void Run(HWND hwnd)
{
    static STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char path[MAX_PATH];
    int n;

    GetSystemDirectoryA(path, sizeof(path) - 16);
    n = lstrlenA(path);
    lstrcatA(path, "\\uniconfig.exe");
    if (GetFileAttributesA(path) == 0xFFFFFFFF)
        lstrcpyA(path + n, "\\uniconfg.exe");
    si.cb = sizeof(si);
    if (CreateProcessA(path, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        MessageBoxA(hwnd, "PreVGA UniConfig could not be started. Run PreVGA setup again.",
                    "PreVGA UniConfig", MB_ICONERROR);
    }
}

LONG APIENTRY CPlApplet(HWND hwnd, UINT msg, LPARAM lp1, LPARAM lp2)
{
    CPLINFO *info = (CPLINFO *)lp2;
    DWORD ver = GetVersion();

    switch (msg) {
    case CPL_INIT:
    case CPL_GETCOUNT:
        return 1;
    case CPL_INQUIRE:
        info->idIcon = IDI_CPL;
        info->idName = IDS_NAME;
        info->idInfo = !(ver & 0x80000000) && LOBYTE(LOWORD(ver)) < 4 ? IDS_SIZE : IDS_INFO;
        info->lData = 0;
        return 0;
    case CPL_DBLCLK:
        Run(hwnd);
        return 0;
    }
    return 0;
}
