/*
 * PVTEST - exercises the display driver on Windows 95, 98 and ME. Draws a test
 * picture, checks pixels, moves the pointer, and writes C:\PVTEST.TXT.
 *   PVTEST [seconds to wait first] [m: ask for other depths] [d: full-screen DOS program] [o: turn off at the end]
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *f;
static int bad;
static void Note(const char *s, long v) { fprintf(f, "%-28s %ld (%lX)\n", s, v, v); fflush(f); }
static void Check(const char *s, int ok) { fprintf(f, "%-28s %s\n", s, ok ? "ok" : "FAILED"); fflush(f); if (!ok) bad++; }
static void Pump(DWORD ms)
{
    DWORD t = GetTickCount(); MSG m;
    while (GetTickCount() - t < ms) {
        while (PeekMessage(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
        Sleep(10);
    }
}

static void Paint(HDC dc)
{
    static const COLORREF c16[16] = { 0, 0x80, 0x8000, 0x8080, 0x800000, 0x800080, 0x808000, 0xC0C0C0,
        0x808080, 0xFF, 0xFF00, 0xFFFF, 0xFF0000, 0xFF00FF, 0xFFFF00, 0xFFFFFF };
    int i, x; RECT r; HBRUSH b, o; HPEN pen; HFONT h; char s[80];
    struct { BITMAPINFOHEADER h; DWORD c[4]; } bi; static DWORD px[64 * 256];

    for (i = 0; i < 16; i++) {
        SetRect(&r, 8 + i * 32, 8, 40 + i * 32, 32);
        b = CreateSolidBrush(c16[i]); FillRect(dc, &r, b); DeleteObject(b);
    }
    for (i = 0; i < 64; i++) for (x = 0; x < 256; x++)
        px[i * 256 + x] = i < 16 ? x * 0x10101 : i < 32 ? x << 16 : i < 48 ? x << 8 : x;
    memset(&bi, 0, sizeof bi); bi.h.biSize = 40; bi.h.biWidth = 256; bi.h.biHeight = -64; bi.h.biPlanes = 1; bi.h.biBitCount = 32;
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, 8, 40, 512, 64, 0, 0, 256, 64, px, (BITMAPINFO *)&bi, DIB_RGB_COLORS, SRCCOPY);
    for (i = 0; i < 6; i++) {
        b = CreateHatchBrush(i, 0xFF); o = SelectObject(dc, b);
        Rectangle(dc, 8 + i * 44, 112, 48 + i * 44, 150); SelectObject(dc, o); DeleteObject(b);
    }
    pen = CreatePen(PS_SOLID, 3, 0xFF0000); pen = SelectObject(dc, pen);
    Ellipse(dc, 280, 112, 340, 150); MoveToEx(dc, 350, 112, 0); LineTo(dc, 420, 150); DeleteObject(SelectObject(dc, pen));
    SetBkMode(dc, TRANSPARENT);
    for (i = 0; i < 4; i++) {
        h = CreateFont(-(11 + i * 4), 0, 0, 0, i & 1 ? 700 : 400, 0, 0, 0, 0, 0, 0, 0, 0, i & 2 ? "Times New Roman" : "Arial");
        h = SelectObject(dc, h); SetTextColor(dc, i == 2 ? 0x800000 : 0);
        TextOut(dc, 8, 154 + i * 22, "The quick brown fox jumps over 1234567890", 41); DeleteObject(SelectObject(dc, h));
    }
    sprintf(s, "%dx%d, %d bits", GetDeviceCaps(dc, HORZRES), GetDeviceCaps(dc, VERTRES), GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES));
    SetTextColor(dc, 0); TextOut(dc, 380, 160, s, strlen(s));
    /* copies on the screen, overlapping */
    BitBlt(dc, 430, 112, 90, 38, dc, 280, 112, SRCCOPY);
    BitBlt(dc, 380, 184, 128, 40, dc, 8, 8, NOTSRCCOPY);
}

static LRESULT CALLBACK Proc(HWND w, UINT m, WPARAM a, LPARAM b)
{
    if (m == WM_PAINT) { PAINTSTRUCT ps; Paint(BeginPaint(w, &ps)); EndPaint(w, &ps); return 0; }
    return DefWindowProc(w, m, a, b);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show)
{
    WNDCLASS wc; HWND w; HDC dc, m; HBITMAP bm; int i, n, ok; POINT pt; DWORD t; COLORREF c, c0;
    int full, depth;

    /* WIN.INI cannot pass options: C:\\PVTEST.INI may hold them. */
    if (!*cmd && (f = fopen("C:\\PVTEST.INI", "r")) != 0) { static char s[40]; if (fgets(s, 40, f)) cmd = s; fclose(f); }
    Pump(atoi(cmd) * 1000);
    f = fopen("C:\\PVTEST.TXT", "w");
    memset(&wc, 0, sizeof wc); wc.lpfnWndProc = Proc; wc.hInstance = hi; wc.lpszClassName = "PVTEST";
    wc.hCursor = LoadCursor(0, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); RegisterClass(&wc);
    w = CreateWindowEx(WS_EX_TOPMOST, "PVTEST", "PreVGA test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 50, 540, 290, 0, 0, hi, 0);
    UpdateWindow(w); Pump(500);
    dc = GetDC(w);
    depth = GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES);
    Note("width", GetDeviceCaps(dc, HORZRES)); Note("height", GetDeviceCaps(dc, VERTRES));
    Note("bits", depth); Note("colors", GetDeviceCaps(dc, NUMCOLORS));
    Note("raster caps", GetDeviceCaps(dc, RASTERCAPS)); Note("caps1 (94)", GetDeviceCaps(dc, 94));

    /* Pixels: the plain colours must read back exactly, at any place in a byte. */
    ok = 1;
    for (i = 0; i < 64; i++) {
        c0 = (i & 1 ? 0xFF : 0) | (i & 2 ? 0xFF00 : 0) | (i & 4 ? 0xFF0000 : 0);
        SetPixel(dc, 3 + i, 236, c0); if (GetPixel(dc, 3 + i, 236) != c0) ok = 0;
    }
    Check("SetPixel and GetPixel", ok);
    /* Through a memory bitmap and back. */
    m = CreateCompatibleDC(dc); bm = SelectObject(m, CreateCompatibleBitmap(dc, 100, 24));
    BitBlt(m, 0, 0, 100, 24, dc, 8, 8, SRCCOPY); BitBlt(dc, 100, 230, 100, 24, m, 0, 0, SRCCOPY);
    for (ok = 1, i = 0; i < 100; i++) if (GetPixel(dc, 100 + i, 240) != GetPixel(dc, 8 + i, 18)) ok = 0;
    Check("copy through a bitmap", ok); DeleteObject(SelectObject(m, bm)); DeleteDC(m);
    c = GetPixel(dc, 380 + 40, 184 + 4); c0 = GetPixel(dc, 8 + 40, 8 + 4);
    for (i = 0; i < 4; i++) { Note("color", GetPixel(dc, 48 + i, 12)); Note("inverted", GetPixel(dc, 420 + i, 188)); }
    Check("inverted copy", ((c ^ c0) & 0x808080) == 0x808080);

    /* Speed: fills and scrolls of a 500x200 area. */
    t = GetTickCount(); for (n = 0; GetTickCount() - t < 1500; n++) { PatBlt(dc, 8, 40, 500, 200, n & 1 ? WHITENESS : BLACKNESS); GdiFlush(); }
    Note("fills per second x10", n * 10000L / (GetTickCount() - t));
    InvalidateRect(w, 0, 1); UpdateWindow(w); Pump(200);
    t = GetTickCount(); for (n = 0; n < 40; n++) { BitBlt(dc, 8, 40, 500, 200, dc, 8, 41, SRCCOPY); GdiFlush(); }
    Note("scrolls per second x10", n * 10000L / (GetTickCount() - t + 1));
    InvalidateRect(w, 0, 1); UpdateWindow(w);

    /* The pointer, all over the desktop: scrolls a small screen. */
    t = GetTickCount(); ok = 1;
    for (i = 0; i < 480; i += 7) { SetCursorPos(i, i); GetCursorPos(&pt); if (pt.x != i || pt.y != i) ok = 0; Sleep(5); }
    Check("pointer moves", ok); Note("pointer sweep ms", GetTickCount() - t);
    SetCursorPos(330, 200);
    if (strchr(cmd, 'm')) {
        static const int bpp[] = { 16, 8, 32, 4 };
        DEVMODE dm; HDC s; char t2[40]; int r, d;
        for (i = 0; i < 4; i++) {
            memset(&dm, 0, sizeof dm); dm.dmSize = sizeof dm; dm.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT;
            dm.dmPelsWidth = GetSystemMetrics(SM_CXSCREEN); dm.dmPelsHeight = GetSystemMetrics(SM_CYSCREEN); dm.dmBitsPerPel = bpp[i];
            r = ChangeDisplaySettings(&dm, 0); if (r < 0) { Note("refused live", r); r = ChangeDisplaySettings(&dm, CDS_UPDATEREGISTRY); } Note("change result", r);
            s = GetDC(0); d = GetDeviceCaps(s, BITSPIXEL) * GetDeviceCaps(s, PLANES);
            InvalidateRect(w, 0, 1); Pump(1500);
            SetPixel(s, 300, 200, 0xFF00FF); ok = (r == DISP_CHANGE_RESTART || d == bpp[i]) && GetPixel(s, 300, 200) == 0xFF00FF; ReleaseDC(0, s);
            sprintf(t2, "changed to %d bits (%d)", bpp[i], d); Check(t2, ok);
        }
        Pump(500);
    }
    if (strchr(cmd, 'd')) {
        PROCESS_INFORMATION pi; STARTUPINFO si; char s[] = "C:\\PVDOS.PIF";
        Pump(9000);
        memset(&si, 0, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_RUNFULLSCREEN;
        full = CreateProcess(0, "COMMAND.COM /C C:\\PVDOS.BAT", 0, 0, 0, CREATE_NEW_CONSOLE, 0, 0, &si, &pi);
        (void)s; Check("start a DOS program", full);
        if (full) { t = GetTickCount(); while (WaitForSingleObject(pi.hProcess, 20) == WAIT_TIMEOUT && GetTickCount() - t < 40000) Pump(20);
            Check("DOS program ended", WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0); }
        SetForegroundWindow(w); InvalidateRect(w, 0, 1); Pump(1000);
    }
    ReleaseDC(w, dc);
    Note("failures", bad);
    fprintf(f, "done\n"); fclose(f);
    Pump(12000);
    if (strchr(cmd, 'o')) ExitWindowsEx(EWX_SHUTDOWN | EWX_POWEROFF | EWX_FORCE, 0);
    Pump(strchr(cmd, 'o') ? 60000 : 600000);
    return bad;
}
