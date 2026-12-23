/*
 * UniPCP and UniTGA display drivers - shadow-to-screen copy, 640x200, 4 colours.
 *
 * Every pixel has two bits: one lights it cyan, the other red, both white. The
 * two are dithered on their own with the same pattern, so a gray turns into black
 * and white dots and only real colours get colour. As in UniCGA (screencga.c) the
 * levels are chosen for legible text: light gray is plain white, and the dark
 * colours stay dark enough for white text.
 *
 * The desktop may be taller than the screen: see pointer.c. The part in view is
 * redrawn when it scrolls.
 *
 * Memory at B8000, 80 bytes per scanline for each of the two bits:
 *   ColorPlus  cyan in the first 16K, red in the second, each laid out as on a
 *              CGA: even scanlines, odd ones 2000h above them
 *   Tandy      four banks of 2000h for scanlines 0-3, 4-7..., 160 bytes per
 *              scanline: even bytes cyan, odd bytes red
 *   EGA, VGA   scanline after scanline, cyan in plane 0 and red in plane 1
 */

#include "driver.h"

#ifdef UNI_4COLOR

#define LINE_BYTES   (SCR_CX / 8)
#define BANK         0x2000

/* Pixels out of 16 for each Windows colour: cyan, red. */
static const BYTE gajLevel[2][16] = {
    {  0,  0,  5,  4,       /* black, dk red, dk green, dk yellow      */
       4,  3,  6, 16,       /* dk blue, dk magenta, dk cyan, lt gray   */
       4,  0, 10, 10,       /* dk gray, red, green, yellow             */
       8,  6, 16, 16 },     /* blue, magenta, cyan, white              */
    {  0,  6,  0,  6,
       0,  6,  0, 16,
       4, 16,  0, 16,
       0, 16,  0, 16 }
};

/* Ordered-dither matrix: a pixel is on if its entry < level. See screencga.c. */
static const BYTE gajMatrix[4][4] = {
    {  0, 12,  8,  4 },
    { 10,  6,  2, 14 },
    {  1, 13,  9,  5 },
    { 11,  7,  3, 15 }
};

/*
 * [cyan, red][scanline & 3][0 = pixels 0-1 of a group of 4, 1 = pixels 2-3]
 * [shadow byte] -> 2 screen bits (bit 1 = left pixel, from the high nibble).
 */
static BYTE gajDither[2][4][2][256];

#ifdef UNI_HICOLOR
/* 16 and 32bpp desktops: 8x8 ordered dither, as in screencga.c. */
static BYTE gajThresh8[8][8];
#endif

static __inline VOID vOut(USHORT usPort, BYTE jVal)
{
    __asm {
        mov dx, usPort
        mov al, jVal
        out dx, al
    }
}

/* Which planes of an EGA or VGA take the bytes we write. */
static VOID vMapMask(BYTE j)
{
    vOut(0x3C4, 0x02);
    vOut(0x3C5, j);
}

VOID vInitPlaneTables(VOID)
{
    ULONG p, y, h, b;
    for (p = 0; p < 2; p++)
        for (y = 0; y < 4; y++)
            for (h = 0; h < 2; h++)
                for (b = 0; b < 256; b++)
                    gajDither[p][y][h][b] = (BYTE)
                        (((gajMatrix[y][h * 2]     < gajLevel[p][b >> 4]) ? 2 : 0) |
                         ((gajMatrix[y][h * 2 + 1] < gajLevel[p][b & 15]) ? 1 : 0));
#ifdef UNI_HICOLOR
    {
        static const BYTE aj2[2][2] = { { 0, 2 }, { 3, 1 } };
        for (y = 0; y < 8; y++)
            for (b = 0; b < 8; b++)
                gajThresh8[y][b] = (BYTE)(gajMatrix[y & 3][b & 3] * 4 + aj2[y >> 2][b >> 2]);
    }
#endif
}

#ifdef UNI_HICOLOR
/* Bit p of the pixels in screen bytes xl..xr-1 of line y. */
static VOID vHiLine(PPDEV ppdev, ULONG p, BYTE *d, LONG xl, LONG xr, LONG y, BOOL bPtr)
{
    LEVEL aLevel[SCR_CX];
    const BYTE *t = gajThresh8[y & 7];
    const BYTE *s = (const BYTE *)aLevel + p;       /* the bytes for this bit */
    LONG xb, x, ix;

    vHiLevels(ppdev->cBpp, ppdev->pjShadow + y * ppdev->lDelta, aLevel, xl * 8, xr * 8);
    if (bPtr) {
        LONG iy = y - (ppdev->yPtr - ppdev->yHot);
        for (ix = 0; ix < ppdev->cxPtr; ix++) {
            x = ppdev->xPtr - ppdev->xHot + ix;
            if (x < xl * 8 || x >= xr * 8)
                continue;
            x -= xl * 8;
            if (!ppdev->aajAnd[iy][ix])
                aLevel[x] = ppdev->aajXor[iy][ix];
            else if (ppdev->aajXor[iy][ix])
                aLevel[x] = (LEVEL)(LEVEL_WHITE - aLevel[x]);   /* invert */
        }
    }
    for (xb = xl; xb < xr; xb++) {
        BYTE j = 0;
        for (ix = 0; ix < 8; ix++, s += sizeof(LEVEL))
            j = (BYTE)((j << 1) | (t[ix] < *s));
        *d++ = j;
    }
}
#endif

/* Copies a desktop rectangle to the screen, as far as it is in view. */
VOID vUpdateRect(PPDEV ppdev, RECTL *prcl)
{
    LONG xl, xr, yt, yb, y, xb, yPtrTop, cStep = 1;
    ULONG p;
    BYTE ajLine[SHADOW_DELTA], ajOut[LINE_BYTES];

    if (!ppdev->bEnabled || ppdev->pjScreen == NULL)
        return;

    xl = prcl->left;  xr = prcl->right;
    yt = prcl->top;   yb = prcl->bottom;
    if (xl < 0) xl = 0;
    if (yt < ppdev->yPan) yt = ppdev->yPan;
    if (xr > SCR_CX) xr = SCR_CX;
    if (yb > ppdev->yPan + SCR_CY) yb = ppdev->yPan + SCR_CY;
    if (xl >= xr || yt >= yb)
        return;

    /* Whole bytes only: the shadow holds every pixel, so rounding out is safe. */
    xl >>= 3;
    xr = (xr + 7) >> 3;
    yPtrTop = ppdev->yPtr - ppdev->yHot;
#ifdef UNITGA
    if (!ppdev->bPlanar)
        cStep = 2;
#endif

    for (p = 0; p < 2; p++) {
        if (ppdev->bPlanar)
            vMapMask((BYTE)(1 << p));
        for (y = yt; y < yb; y++) {
            LONG ys = y - ppdev->yPan;
            BOOL bPtr = ppdev->bPtr && y >= yPtrTop && y < yPtrTop + ppdev->cyPtr;
            volatile BYTE *d = (volatile BYTE *)ppdev->pjScreen;

            if (ppdev->bPlanar)
                d += ys * LINE_BYTES;
            else
#ifdef UNITGA
                d += (ys & 3) * BANK + (ys >> 2) * (2 * LINE_BYTES) + p;
#else
                d += (ys & 1) * BANK + (ys >> 1) * LINE_BYTES + p * (2 * BANK);
#endif
            d += xl * cStep;

#ifdef UNI_HICOLOR
            if (PDEV_HICOLOR(ppdev))
                vHiLine(ppdev, p, ajOut, xl, xr, y, bPtr);
            else
#endif
            {
                const BYTE *pj0 = gajDither[p][y & 3][0];
                const BYTE *pj1 = gajDither[p][y & 3][1];
                const BYTE *s = ppdev->pjShadow + y * SHADOW_DELTA + xl * 4;

                if (bPtr) {
                    vCopy(ajLine, s, (xr - xl) * 4);
                    vOverlayPointer(ppdev, ajLine, xl * 8, xr * 8, y);
                    s = ajLine;
                }
                for (xb = 0; xb < xr - xl; xb++, s += 4)
                    ajOut[xb] = (BYTE)((pj0[s[0]] << 6) | (pj1[s[1]] << 4) |
                                       (pj0[s[2]] << 2) |  pj1[s[3]]);
            }
            for (xb = 0; xb < xr - xl; xb++, d += cStep)
                *d = ajOut[xb];
        }
    }
    if (ppdev->bPlanar)
        vMapMask(0x03);
}

VOID vUpdateAll(PPDEV ppdev)
{
    RECTL rcl;
    rcl.left = 0; rcl.top = 0; rcl.right = SCR_CX; rcl.bottom = PDEV_CY(ppdev);
    vUpdateRect(ppdev, &rcl);
}

#endif /* UNI_4COLOR */