/*
 * Visual check for UniEGA on every NT version (3.1 and later, no CRT).
 * Draws straight on the screen and exits:
 *   row 1: the six hatch brushes, RED lines on a WHITE background
 *          (white lines on red = the driver's patterns are inverted)
 *   row 2: the system message icons and cursors
 */
#include <windows.h>

void __stdcall Start(void)
{
    static const WORD icons[] = { 32512, 32513, 32514, 32515, 32516 };
    static const WORD curs[]  = { 32512, 32513, 32514, 32515, 32516, 32640,
                                  32641, 32642, 32643, 32644, 32645, 32646, 32648 };
    HDC hdc = GetDC(NULL);
    HBRUSH hbr, hbrOld, ahbr[6];
    RECT rc;
    int i;

    PatBlt(hdc, 0, 0, 640, 170, WHITENESS);
    SetBkMode(hdc, OPAQUE);
    SetBkColor(hdc, RGB(255, 255, 255));
    for (i = 0; i < 6; i++) {
        hbr = CreateHatchBrush(i, RGB(255, 0, 0));
        hbrOld = SelectObject(hdc, hbr);
        Rectangle(hdc, 10 + i * 104, 8, 106 + i * 104, 72);
        SelectObject(hdc, hbrOld);
        DeleteObject(hbr);
    }
    hbrOld = SelectObject(hdc, GetStockObject(LTGRAY_BRUSH));
    PatBlt(hdc, 0, 80, 640, 90, PATCOPY);
    SelectObject(hdc, hbrOld);
    for (i = 0; i < 5; i++)
        DrawIcon(hdc, 10 + i * 46, 84, LoadIcon(NULL, MAKEINTRESOURCE(icons[i])));
    for (i = 0; i < 13; i++)
        DrawIcon(hdc, 10 + i * 46, 128, (HICON)LoadCursor(NULL, MAKEINTRESOURCE(curs[i])));
    /*
     * Rows 3-5: the same six hatches, drawn other ways, to separate the
     * pattern from the drawing call and the order. All must be coloured.
     *   3: PatBlt, red on white    4: PatBlt, blue on yellow, reverse order
     *   5: FillRect, green on white, all brushes made before drawing
     */
    PatBlt(hdc, 0, 170, 640, 180, WHITENESS);
    for (i = 0; i < 6; i++) {
        hbr = CreateHatchBrush(i, RGB(255, 0, 0));
        hbrOld = SelectObject(hdc, hbr);
        PatBlt(hdc, 10 + i * 104, 174, 96, 50, PATCOPY);
        SelectObject(hdc, hbrOld);
        DeleteObject(hbr);
    }
    SetBkColor(hdc, RGB(255, 255, 0));
    for (i = 5; i >= 0; i--) {
        hbr = CreateHatchBrush(i, RGB(0, 0, 255));
        hbrOld = SelectObject(hdc, hbr);
        PatBlt(hdc, 10 + i * 104, 232, 96, 50, PATCOPY);
        SelectObject(hdc, hbrOld);
        DeleteObject(hbr);
    }
    SetBkColor(hdc, RGB(255, 255, 255));
    for (i = 0; i < 6; i++)
        ahbr[i] = CreateHatchBrush(i, RGB(0, 128, 0));
    for (i = 0; i < 6; i++) {
        rc.left = 10 + i * 104; rc.right = rc.left + 96;
        rc.top = 290; rc.bottom = 344;
        FillRect(hdc, &rc, ahbr[i]);
    }
    for (i = 0; i < 6; i++)
        DeleteObject(ahbr[i]);
    ReleaseDC(NULL, hdc);
    ExitProcess(0);
}
