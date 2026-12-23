/*
 * PreVGA for Windows 95, 98 and ME - from the shadow to the screen, the mouse
 * pointer, and the scrolling desktop.
 *
 * MoveCursor comes from the mouse interrupt, in the middle of anything. While
 * the screen is being drawn on (bLocked) it only leaves the new position, and
 * whoever holds the lock draws the pointer there before letting go.
 */
#define PV_SCREEN_C
#include "prevga.h"
#include <string.h>

int yPan;
static volatile WORD bLocked, bMoved;
static volatile int xNew, yNew;             /* where the mouse is */
static int xPtr, yPtr;
static WORD bPtr;                           /* the pointer is on the screen */
#ifndef UNIMDA
static int xHot, yHot, cxPtr, cyPtr;
static WORD awPtr[PTR_MAX][PTR_MAX];        /* its pixels, as in awLine */
static BYTE abKind[PTR_MAX][PTR_MAX];       /* 0 as awPtr, 1 clear, 2 invert */
#endif
static int nAccess;
static int lDirty, tDirty, rDirty, bDirty;

#define PAN_MARGIN 16
#define C555(r, g, b) ((((r) & 0xF8) << 7) | (((g) & 0xF8) << 2) | ((b) >> 3))

static void Unlock(void);

#ifdef UNIMDA
#include "screenmda.c"
#else

/* Copies desktop pixels l..r-1, lines t..b-1 to the screen. Only when locked. */
static void Update(int l, int t, int r, int b)
{
    int y, yBase, yEnd, i, x, iy, ys, cb, xb;
    BOOL bOver;
    WORD off;

    if (!wEnabled)
        return;
    yBase = wHwPan ? 0 : yPan;
    yEnd  = wHwPan ? DESK_CY : yPan + wViewCY;
    if (l < 0) l = 0;
    if (r > SCR_CX) r = SCR_CX;
    if (t < yBase) t = yBase;
    if (b > yEnd) b = yEnd;
    if (l >= r || t >= b)
        return;
    l &= ~7;
    r = (r + 7) & ~7;
    wCount = r - l;
    xb = l >> 3;
    cb = wCount >> 3;
    bOver = bPtr && xPtr - xHot < r && xPtr - xHot + cxPtr > l;
    dwFetch = (DWORD)t * wPitch + (wBpp == 32 ? l * 4 : wBpp == 16 ? l * 2 : wBpp == 8 ? l : l >> 1);

#ifdef UNI_PLANAR
    outb(0x3C4, 4); outb(0x3C5, 6);             /* bytes in a row, not odd and even */
    outb(0x3CE, 6); outb(0x3CF, 5);
    outb(0x3CE, 1); outb(0x3CF, 0);
    outb(0x3CE, 3); outb(0x3CF, 0);
    outb(0x3CE, 5); outb(0x3CF, 0);
    outb(0x3CE, 8); outb(0x3CF, 0xFF);
#endif

    for (y = t; y < b; y++, dwFetch += wPitch) {
        FetchLine();
        iy = y - (yPtr - yHot);
        if (bOver && iy >= 0 && iy < cyPtr) {
            for (i = 0; i < cxPtr; i++) {
                x = xPtr - xHot + i - l;
                if (x < 0 || x >= wCount)
                    continue;
                if (abKind[iy][i] == 0)
                    awLine[x] = awPtr[iy][i];
#ifdef UNI_LEVELS
                else if (abKind[iy][i] == 2)
                    awLine[x] = 0x4040 - awLine[x];
#endif
            }
        } else {
            iy = -1;
        }
        wRow = y;
        ys = y - yBase;
#ifdef UNI_PLANAR
        DitherLine();
        if (iy >= 0)
            for (i = 0; i < cxPtr; i++) {
                x = xPtr - xHot + i - l;
                if (x >= 0 && x < wCount && abKind[iy][i] == 2)
                    abPix[x] ^= wBpp == 4 ? 15 : 1;     /* 0 and 1: black, white */
            }
        PlanesLine();
        off = ys * LINE_BYTES + xb;
        PutPlanes(off);
#else
        BitsLine(0);
#ifdef UNI_4COLOR
        BitsLine(1);
        if (wCard != CARD_CGA) {                /* planes 0 and 1 of an EGA */
            off = ys * LINE_BYTES + xb;
            outb(0x3C4, 2);
            outb(0x3C5, 1); _fmemcpy(wVideoSel :> off, abOut[0], cb);
            outb(0x3C5, 2); _fmemcpy(wVideoSel :> off, abOut[1], cb);
            outb(0x3C5, 3);
        } else {
#ifdef UNITGA
            BYTE __far *p;
            off = (ys & 3) * 0x2000 + (ys >> 2) * 160 + xb * 2;
            p = (BYTE __far *)(wVideoSel :> off);
            for (i = 0; i < cb; i++) {
                *p++ = abOut[0][i];
                *p++ = abOut[1][i];
            }
#else
            off = (ys & 1) * 0x2000 + (ys >> 1) * LINE_BYTES + xb;
            _fmemcpy(wVideoSel :> off, abOut[0], cb);
            _fmemcpy(wVideoSel :> (off + 0x4000), abOut[1], cb);
#endif
        }
#else
#ifdef UNIHERC
        off = wCard == CARD_VGA ? ys * LINE_BYTES
                                : (ys & 3) * 0x2000 + (ys >> 2) * LINE_BYTES;
#else
        off = (ys & 1) * 0x2000 + (ys >> 1) * LINE_BYTES;
#endif
        _fmemcpy(wVideoSel :> (off + xb), abOut[0], cb);
#endif
#endif
    }
#ifdef UNI_PLANAR
    outb(0x3C4, 2); outb(0x3C5, 0x0F);
#endif
}

static void UpdatePointerAt(int x, int y)
{
    Update(x - xHot, y - yHot, x - xHot + cxPtr, y - yHot + cyPtr);
}

/* The pointer goes to xNew, yNew, and the view follows. Only when locked. */
static void MovePointer(void)
{
    int x = xNew, y = yNew, xOld = xPtr, yOld = yPtr, p = yPan;

    if (y < p + PAN_MARGIN)
        p = y - PAN_MARGIN;
    if (y >= p + (int)wViewCY - PAN_MARGIN)
        p = y - (int)wViewCY + PAN_MARGIN + 1;
    if (p > DESK_CY - (int)wViewCY)
        p = DESK_CY - (int)wViewCY;
    if (p < 0)
        p = 0;
    xPtr = x;
    yPtr = y;
    if (p != yPan) {
        yPan = p;
        if (!wHwPan) {
            Update(0, 0, SCR_CX, DESK_CY);
            return;
        }
        if (wEnabled)
            CardSetView();
    }
    if (bPtr && (x != xOld || y != yOld)) {
        int dx = x > xOld ? x - xOld : xOld - x, dy = y > yOld ? y - yOld : yOld - y;
        if (dx < 32 && dy < cyPtr) {            /* both at once: no flicker */
            Update((x < xOld ? x : xOld) - xHot, (y < yOld ? y : yOld) - yHot,
                   (x > xOld ? x : xOld) - xHot + cxPtr, (y > yOld ? y : yOld) - yHot + cyPtr);
        } else {
            UpdatePointerAt(xOld, yOld);
            UpdatePointerAt(x, y);
        }
    }
}

#endif /* !UNIMDA */

/* Lets go of the screen, after what the mouse did meanwhile. */
static void Unlock(void)
{
    do {
        while (bMoved) {
            bMoved = 0;
            MovePointer();
        }
        bLocked = 0;
        if (!bMoved)
            return;
        bLocked = 1;
    } while (1);
}

VOID WINAPI __loadds MoveCursor(int x, int y)
{
    xNew = x;
    yNew = y;
    bMoved = 1;
    if (bLocked)
        return;
    bLocked = 1;
    Unlock();
}

/* USER calls this now and then, outside interrupts. */
#if defined(PVLOG) && !defined(UNI_PLANAR)
void Probe(const char *sz);
#else
#define Probe(s)
#endif
/* Brings the desktop back if a DOS program's BIOS took the card. */
void ScreenRecover(void)
{
#ifndef UNI_PLANAR
    if (wEnabled && !bLocked && CardRecover())
        ScreenUpdateAll();
#endif
}

VOID WINAPI __loadds CheckCursor(void)
{
    ScreenRecover();
    Probe("later");
    if (bMoved && !bLocked) {
        bLocked = 1;
        Unlock();
    }
}

void ScreenUpdateAll(void)
{
    bLocked = 1;
    Update(0, 0, SCR_CX, DESK_CY);
#ifdef UNIMDA
    ShowAllCells();
#endif
    Unlock();
}

void ScreenShow(BOOL bOn)
{
    wEnabled = bOn;
    if (bOn)
        ScreenUpdateAll();
}

/* ------------------------------------------------------------------------ */
/* What the DIB engine says before and after it draws.                       */

VOID WINAPI __loadds BeginAccess(LPPDEVICE lpDevice, WORD wl, WORD wt, WORD wr, WORD wb, WORD wFlags)
{
    int l = wl, t = wt, r = wr, b = wb, i;

    (void)lpDevice;
    if (!(wFlags & CURSOREXCLUDE))
        return;
    if (l > r) { i = l; l = r; r = i; }
    if (t > b) { i = t; t = b; b = i; }
    if (nAccess++ == 0) {
        lDirty = l; tDirty = t; rDirty = r; bDirty = b;
        return;
    }
    if (l < lDirty) lDirty = l;
    if (t < tDirty) tDirty = t;
    if (r > rDirty) rDirty = r;
    if (b > bDirty) bDirty = b;
}

VOID WINAPI __loadds EndAccess(LPPDEVICE lpDevice, WORD wFlags)
{
    (void)lpDevice;
    if (!(wFlags & CURSOREXCLUDE))
        return;
    if (nAccess > 0 && --nAccess > 0)
        return;
    ScreenRecover();
    bLocked = 1;
    /* Right and bottom are the last pixel, not the one after it. */
    Update(lDirty, tDirty, rDirty < SCR_CX ? rDirty + 1 : SCR_CX,
           bDirty < DESK_CY ? bDirty + 1 : DESK_CY);
    Unlock();
}

/* ------------------------------------------------------------------------ */

/* Fills awPal for the depth: what each pixel value becomes in awLine. */
void ScreenInit(void)
{
    int i;
#ifdef UNIMDA
    CellsInit();
#endif
    if (wBpp == 8) {
        for (i = 0; i < 256; i++)
            awPal[i] = ColorEntry(C555(lpColorTable[i].rgbRed, lpColorTable[i].rgbGreen,
                                       lpColorTable[i].rgbBlue));
    } else if (wBpp == 4) {
#if defined(UNI_PLANAR)
        extern WORD wSolid;             /* patterns of one palette entry each */
        for (i = 0; i < 16; i++)
            awPal[i] = wSolid + i * 16;
#else
        /* Out of 64, chosen for legible text: see the NT drivers. */
#ifdef UNI_4COLOR
        static const BYTE a[2][16] = {
            { 0, 0, 5, 4, 4, 3, 6, 16, 4, 0, 10, 10, 8, 6, 16, 16 },
            { 0, 6, 0, 6, 0, 6, 0, 16, 4, 16, 0, 16, 0, 16, 0, 16 } };
#else
        static const BYTE a[2][16] = {
            { 0, 2, 4, 6, 0, 4, 4, 16, 4, 4, 8, 14, 2, 6, 12, 16 },
            { 0, 2, 4, 6, 0, 4, 4, 16, 4, 4, 8, 14, 2, 6, 12, 16 } };
#endif
        for (i = 0; i < 16; i++)
            awPal[i] = a[0][i] * 4 | (a[1][i] * 4) << 8;
#endif
    }
}

#ifndef UNIMDA
/* A pixel of a colour pointer. */
static WORD PointerPixel(const BYTE FAR *p, int x)
{
    WORD w;
    const BYTE FAR *q;
    switch (wBpp) {
    case 4:  return awPal[(x & 1) ? p[x >> 1] & 15 : p[x >> 1] >> 4];
    case 8:  return awPal[p[x]];
    case 16: w = ((const WORD FAR *)p)[x];
             return ColorEntry(((w >> 1) & 0x7FE0) | (w & 0x1F));
    }
    q = p + x * 4;
    return ColorEntry(C555((WORD)q[2], (WORD)q[1], (WORD)q[0]));
}

void ScreenSetPointer(CURSORSHAPE FAR *pc)
{
    int x, y, cbAnd, cbXor;
    WORD white = wBpp == 4 ? awPal[15] : ColorEntry(0x7FFF), black = ColorEntry(0);
    BOOL bOld = bPtr;
    const BYTE FAR *pAnd, FAR *pXor;

    if (wBpp <= 8)
        black = awPal[0];
    bLocked = 1;
    bPtr = 0;
    if (bOld)
        UpdatePointerAt(xPtr, yPtr);
    if (pc != NULL && pc->cx > 0 && pc->cx <= PTR_MAX && pc->cy > 0 && pc->cy <= PTR_MAX) {
        BOOL bMono = pc->BitsPixel == 1 && pc->Planes == 1;
        cxPtr = pc->cx;
        cyPtr = pc->cy;
        xHot  = pc->xHotSpot;
        yHot  = pc->yHotSpot;
        cbAnd = ((cxPtr + 15) >> 4) * 2;
        cbXor = bMono ? cbAnd : ((cxPtr * wBpp + 15) >> 4) * 2;
        pAnd  = (const BYTE FAR *)(pc + 1);
        pXor  = pAnd + cbAnd * cyPtr;
        for (y = 0; y < cyPtr; y++, pAnd += cbAnd, pXor += cbXor)
            for (x = 0; x < cxPtr; x++) {
                BOOL a = (pAnd[x >> 3] & (0x80 >> (x & 7))) != 0;
                WORD w = bMono ? ((pXor[x >> 3] & (0x80 >> (x & 7))) ? white : black)
                               : PointerPixel(pXor, x);
                awPtr[y][x]  = w;
                abKind[y][x] = (BYTE)(!a ? 0 : w == black ? 1 : 2);
            }
        bPtr = 1;
        UpdatePointerAt(xPtr, yPtr);
    }
    Unlock();
}

#endif /* !UNIMDA */
