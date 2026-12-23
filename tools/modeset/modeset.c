/* modeset W H HZ [BPP]: switches the display mode (test tool). No CRT. */
#include <windows.h>
void Start(void)
{
    DEVMODEA dm;
    CHAR *p = GetCommandLineA(), msg[128];
    DWORD v[4], i;
    LONG r;
    while (*p && *p != ' ') p++;
    for (i = 0; i < 4; i++) {
        v[i] = 0;
        while (*p == ' ') p++;
        while (*p >= '0' && *p <= '9') v[i] = v[i] * 10 + *p++ - '0';
    }
    for (i = 0; i < sizeof(dm); i++) ((volatile CHAR *)&dm)[i] = 0;
    dm.dmSize = sizeof(dm);
    dm.dmBitsPerPel = v[3] ? v[3] : 4; dm.dmPelsWidth = v[0]; dm.dmPelsHeight = v[1];
    dm.dmDisplayFrequency = v[2];
    dm.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
    r = ChangeDisplaySettingsA(&dm, CDS_UPDATEREGISTRY);
    wsprintfA(msg, "result %ld, desktop now %d x %d", r,
              GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    MessageBoxA(NULL, msg, "modeset", MB_OK);
    ExitProcess(0);
}
