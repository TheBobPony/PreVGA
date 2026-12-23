/*
 * alphatest: shows where 32bpp pictures lose their colour on a 16-colour
 * desktop. Colour used: a light title-bar blue (B9D1EA). No CRT.
 *  A AlphaBlend to the screen      B AlphaBlend to a compatible bitmap, then copy
 *  C 32bpp bitmap BitBlt to screen D theme title bar to the screen
 *  E theme title bar to a compatible bitmap   F theme title bar to a 32bpp bitmap
 */
#include <windows.h>
#define N 6
typedef HANDLE (WINAPI *OPENTHEME)(HWND, LPCWSTR);
typedef HRESULT (WINAPI *DRAWBG)(HANDLE, HDC, int, int, const RECT *, const RECT *);
static CHAR msg[N][100];
static HBITMAP Dib(HDC hdc, DWORD **bits)
{
    BITMAPINFO bi; DWORD i;
    for (i = 0; i < sizeof(bi); i++) ((volatile CHAR *)&bi)[i] = 0;
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = 200;
    bi.bmiHeader.biHeight = 30; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    return CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, (void **)bits, NULL, 0);
}
static void Draw(HDC hdc)
{
    HDC m = CreateCompatibleDC(hdc), c = CreateCompatibleDC(hdc), f = CreateCompatibleDC(hdc);
    DWORD *src, *dst, i;
    HBITMAP hs = Dib(hdc, &src), hd = Dib(hdc, &dst), hc = CreateCompatibleBitmap(hdc, 200, 30);
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    HMODULE ux = LoadLibraryA("uxtheme.dll");
    OPENTHEME ot = ux ? (OPENTHEME)GetProcAddress(ux, "OpenThemeData") : NULL;
    DRAWBG db = ux ? (DRAWBG)GetProcAddress(ux, "DrawThemeBackground") : NULL;
    HANDLE th = ot ? ot(NULL, L"WINDOW") : NULL;
    RECT r = { 0, 0, 200, 30 }, s = { 10, 125, 210, 155 };
    HRESULT hr = -1; BOOL b; RECT w = { 0, 0, 200, 30 };
    HBRUSH white = GetStockObject(WHITE_BRUSH);
    SelectObject(m, hs); SelectObject(c, hc); SelectObject(f, hd);
    for (i = 0; i < 6000; i++) { src[i] = 0xFFB9D1EA; dst[i] = 0xFFFFFFFF; }
    b = AlphaBlend(hdc, 10, 5, 200, 30, m, 0, 0, 200, 30, bf);
    wsprintfA(msg[0], "A blend>screen ok=%d px=%06lX", b, GetPixel(hdc, 100, 20));
    FillRect(c, &w, white);
    b = AlphaBlend(c, 0, 0, 200, 30, m, 0, 0, 200, 30, bf);
    wsprintfA(msg[1], "B blend>compat ok=%d px=%06lX", b, GetPixel(c, 100, 15));
    BitBlt(hdc, 10, 45, 200, 30, c, 0, 0, SRCCOPY);
    BitBlt(hdc, 10, 85, 200, 30, m, 0, 0, SRCCOPY);
    wsprintfA(msg[2], "C 32bpp blt>screen px=%06lX", GetPixel(hdc, 100, 100));
    if (th) hr = db(th, hdc, 1, 1, &s, NULL);
    wsprintfA(msg[3], "D theme>screen th=%d hr=%lX px=%06lX", th != NULL, hr, GetPixel(hdc, 100, 140));
    FillRect(c, &w, white);
    if (th) hr = db(th, c, 1, 1, &r, NULL);
    wsprintfA(msg[4], "E theme>compat hr=%lX px=%06lX", hr, GetPixel(c, 100, 15));
    BitBlt(hdc, 10, 165, 200, 30, c, 0, 0, SRCCOPY);
    if (th) hr = db(th, f, 1, 1, &r, NULL);
    GdiFlush();
    wsprintfA(msg[5], "F theme>32bpp hr=%lX raw=%08lX", hr, dst[15 * 200 + 100]);
    BitBlt(hdc, 10, 205, 200, 30, f, 0, 0, SRCCOPY);
    for (i = 0; i < N; i++) TextOutA(hdc, 225, 12 + 40 * i, msg[i], lstrlenA(msg[i]));
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT) { PAINTSTRUCT ps; Draw(BeginPaint(h, &ps)); EndPaint(h, &ps); return 0; }
    if (m == WM_DESTROY || m == WM_KEYDOWN) { ExitProcess(0); }
    return DefWindowProcA(h, m, w, l);
}
void Start(void)
{
    WNDCLASSA wc = { 0, Proc, 0, 0, 0, 0, 0, 0, 0, "alphatest" }; MSG q;
    wc.hInstance = GetModuleHandleA(NULL); wc.hbrBackground = GetStockObject(WHITE_BRUSH);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); RegisterClassA(&wc);
    CreateWindowExA(WS_EX_TOPMOST, "alphatest", "", WS_POPUP | WS_VISIBLE, 0, 0, 640, 245, 0, 0, wc.hInstance, 0);
    while (GetMessageA(&q, 0, 0, 0)) DispatchMessageA(&q);
}
