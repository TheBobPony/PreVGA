/*
 * UniCGA and UniHerc display drivers - shadow-to-screen copy, 1 bit per pixel.
 *
 * The desktop is still 16 colours to GDI. Each colour becomes a 4x4 dither
 * pattern on the black-and-white screen. The patterns are chosen for legible
 * text rather than exact brightness: light gray (dialogs, buttons) is plain
 * white, dark blue (title bars, selections) is plain black.
 *
 * The desktop may be taller than the screen: see pointer.c. The part in view is
 * redrawn when it scrolls.
 *
 * CGA memory: even scanlines at B8000, odd scanlines 2000h above them, 80
 * bytes per scanline, leftmost pixel in bit 7, 1 = white. A Hercules card has
 * four such banks at B0000 and 90 bytes per scanline; UniHerc on a VGA has all
 * scanlines in order.
 *
 * UniDual uses this for the right part of its desktop, on the Hercules card.
 */

#include "driver.h"

#if defined(UNICGA) || defined(UNIHERC) || defined(UNIDUAL)

/* The part of the desktop that is on this card. */
#ifdef UNIDUAL
#define MONO_X0      EGA_CX
#define MONO_CY      HERC_CY
#else
#define MONO_X0      0
#define MONO_CY      SCR_CY
#endif
#define CGA_DELTA    ((SCR_CX - MONO_X0) / 8)
#define CGA_BANK     0x2000

/* Where scanline ys of the screen starts in video memory. */
#if defined(UNIDUAL)
#define LINE_OFFSET(ppdev, ys)  (HERC_OFFSET + ((ys) >> 2) * CGA_DELTA + ((ys) & 3) * CGA_BANK)
#elif defined(UNIHERC)
#define LINE_OFFSET(ppdev, ys)  ((ppdev)->bLinear ? (ys) * CGA_DELTA : \
                                 ((ys) >> 2) * CGA_DELTA + ((ys) & 3) * CGA_BANK)
#else
#define LINE_OFFSET(ppdev, ys)  (((ys) >> 1) * CGA_DELTA + ((ys) & 1) * CGA_BANK)
#endif

/*
 * White pixels out of 16 for each Windows colour. The dark colours stay well
 * under half, because Windows puts white text on them (icon labels on the
 * desktop, title bars, XP's taskbar) and it vanishes in a 50% pattern.
 */
static const BYTE gajLevel[16] = {
     0,  2,  4,  6,     /* black, dk red, dk green, dk yellow      */
     0,  4,  4, 16,     /* dk blue, dk magenta, dk cyan, lt gray   */
     4,  4,  8, 14,     /* dk gray, red, green, yellow             */
     2,  6, 12, 16      /* blue, magenta, cyan, white              */
};

/*
 * Ordered-dither matrix: a pixel is white if its entry < level. Not the usual
 * Bayer matrix, whose low entries share a diagonal and so break up thin
 * diagonal lines in the dark colours. Here entries 0-3 fall one on each row
 * and one on each diagonal, and level 8 is a checkerboard of 2x1 cells, which
 * are about square with CGA's tall pixels.
 */
static const BYTE gajMatrix[4][4] = {
    {  0, 12,  8,  4 },
    { 10,  6,  2, 14 },
    {  1, 13,  9,  5 },
    { 11,  7,  3, 15 }
};

/*
 * [scanline & 3][0 = pixels 0-1 of a group of 4, 1 = pixels 2-3][shadow byte]
 * -> 2 screen bits (bit 1 = left pixel, from the shadow byte's high nibble).
 */
static BYTE gajDither[4][2][256];

#ifdef UNI_HICOLOR
static VOID vInitThresholds(VOID);
#endif

#ifdef UNIDUAL
VOID vInitMonoTables(VOID)
#else
VOID vInitPlaneTables(VOID)
#endif
{
    ULONG y, h, b;
    for (y = 0; y < 4; y++)
        for (h = 0; h < 2; h++)
            for (b = 0; b < 256; b++)
                gajDither[y][h][b] = (BYTE)
                    (((gajMatrix[y][h * 2]     < gajLevel[b >> 4]) ? 2 : 0) |
                     ((gajMatrix[y][h * 2 + 1] < gajLevel[b & 15]) ? 1 : 0));
#ifdef UNI_HICOLOR
    vInitThresholds();
#endif
}

#ifdef UNI_HICOLOR
/*
 * 16 and 32bpp desktops: brightness goes through an 8x8 ordered dither. Same
 * idea as above: light grays are plain white and the middle tones stay at most
 * half white, so that black and white text both remain legible.
 */
static BYTE gajThresh8[8][8];

static VOID vInitThresholds(VOID)
{
    static const BYTE aj2[2][2] = { { 0, 2 }, { 3, 1 } };
    ULONG x, y;
    for (y = 0; y < 8; y++)
        for (x = 0; x < 8; x++)
            gajThresh8[y][x] = (BYTE)(gajMatrix[y & 3][x & 3] * 4 + aj2[y >> 2][x >> 2]);
}

/* One scanline, screen bytes xl..xr-1. */
static VOID vHiLine(PPDEV ppdev, volatile BYTE *d, LONG xl, LONG xr, LONG y, BOOL bPtr)
{
    BYTE ajLevel[SCR_CX];
    const BYTE *t = gajThresh8[y & 7], *s = ajLevel;
    LONG xb, x, ix;

    vHiLevels(ppdev->cBpp, ppdev->pjShadow + y * ppdev->lDelta, ajLevel, xl * 8, xr * 8);
    if (bPtr) {
        LONG iy = y - (ppdev->yPtr - ppdev->yHot);
        for (ix = 0; ix < ppdev->cxPtr; ix++) {
            x = ppdev->xPtr - ppdev->xHot + ix;
            if (x < xl * 8 || x >= xr * 8)
                continue;
            x -= xl * 8;
            if (!ppdev->aajAnd[iy][ix])
                ajLevel[x] = ppdev->aajXor[iy][ix];         /* a level here */
            else if (ppdev->aajXor[iy][ix])
                ajLevel[x] = (BYTE)(64 - ajLevel[x]);       /* invert */
        }
    }
    for (xb = xl; xb < xr; xb++, s += 8) {
        BYTE j = 0;
        for (ix = 0; ix < 8; ix++)
            j = (BYTE)((j << 1) | (t[ix] < s[ix]));
        *d++ = j;
    }
}
#endif

/* Copies a desktop rectangle to the screen, as far as it is in view. */
#ifdef UNIDUAL
VOID vUpdateMono(PPDEV ppdev, RECTL *prcl)
#else
VOID vUpdateRect(PPDEV ppdev, RECTL *prcl)
#endif
{
    LONG xl, xr, yt, yb, y, xb, yPtrTop;
    BYTE ajLine[SHADOW_DELTA];

    if (!ppdev->bEnabled || ppdev->pjScreen == NULL)
        return;

    xl = prcl->left;  xr = prcl->right;
    yt = prcl->top;   yb = prcl->bottom;
    if (xl < MONO_X0) xl = MONO_X0;
    if (yt < ppdev->yPan) yt = ppdev->yPan;
    if (xr > SCR_CX) xr = SCR_CX;
    if (yb > ppdev->yPan + MONO_CY) yb = ppdev->yPan + MONO_CY;
    if (xl >= xr || yt >= yb)
        return;

    /* Whole bytes only: the shadow holds every pixel, so rounding out is safe. */
    xl >>= 3;
    xr = (xr + 7) >> 3;
    yPtrTop = ppdev->yPtr - ppdev->yHot;

    for (y = yt; y < yb; y++) {
        const BYTE *pj0 = gajDither[y & 3][0];
        const BYTE *pj1 = gajDither[y & 3][1];
        const BYTE *s = ppdev->pjShadow + y * SHADOW_DELTA + xl * 4;
        LONG ys = y - ppdev->yPan;
        volatile BYTE *d = (volatile BYTE *)
            (ppdev->pjScreen + LINE_OFFSET(ppdev, ys) + xl - MONO_X0 / 8);

#ifdef UNI_HICOLOR
        if (PDEV_HICOLOR(ppdev)) {
            vHiLine(ppdev, d, xl, xr, y, ppdev->bPtr && y >= yPtrTop &&
                                         y < yPtrTop + ppdev->cyPtr);
            continue;
        }
#endif
        if (ppdev->bPtr && y >= yPtrTop && y < yPtrTop + ppdev->cyPtr) {
            vCopy(ajLine, s, (xr - xl) * 4);
            vOverlayPointer(ppdev, ajLine, xl * 8, xr * 8, y);
            s = ajLine;
        }
        for (xb = xl; xb < xr; xb++) {
            *d++ = (BYTE)((pj0[s[0]] << 6) | (pj1[s[1]] << 4) |
                          (pj0[s[2]] << 2) |  pj1[s[3]]);
            s += 4;
        }
    }
}

#ifndef UNIDUAL
VOID vUpdateAll(PPDEV ppdev)
{
    RECTL rcl;
    rcl.left = 0; rcl.top = 0; rcl.right = SCR_CX; rcl.bottom = PDEV_CY(ppdev);
    vUpdateRect(ppdev, &rcl);
}
#endif

#endif /* UNICGA || UNIHERC || UNIDUAL */
