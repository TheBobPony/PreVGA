/*
 * UniEGA display driver - 16 and 32 bits per pixel modes (NT 4.0 and later).
 *
 * GDI draws in true colour in the shadow; what is shown is a dithered version
 * of it. The patterns are worked out beforehand (dithertab.h), so this is
 * only table lookups. A colour's pattern depends on nothing but the colour and
 * the position, so partial updates always fit together.
 */

#include "driver.h"

#ifdef UNI_HICOLOR

#include "dithertab.h"
#ifndef UNI_MONO
#include "dithidx.h"            /* gausHiIndex of dithertab.h, packed */
#endif

/* Pixels to 5:5:5. */
#define C15_16(p)   ((((p) >> 1) & 0x7FE0) | ((p) & 0x001F))
#define C15_32(p)   ((((p) >> 9) & 0x7C00) | (((p) >> 6) & 0x03E0) | (((p) >> 3) & 0x001F))

#ifndef UNI_MONO

/* Loads the palette the patterns are made for (16-colour mode has its own). */
VOID vSetHiPalette(PPDEV ppdev)
{
    ULONG aul[(sizeof(VIDEO_PALETTE_DATA) + 16 * sizeof(USHORT) + 3) / 4];
    VIDEO_PALETTE_DATA *pvpd = (VIDEO_PALETTE_DATA *)aul;
    ULONG cbRet;

    pvpd->NumEntries = 16;
    pvpd->FirstEntry = 0;
    vCopy(pvpd->Colors, gausHiPalette, sizeof(gausHiPalette));
    EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_SET_PALETTE_REGISTERS,
                       pvpd, sizeof(aul), NULL, 0, &cbRet);
}

/* Gets the memory full colour needs. DrvDisableSurface frees it. */
BOOL bInitHiColor(PPDEV ppdev)
{
    const BYTE *pj = gajHiPacked;
    USHORT *pus;
    ULONG i, k, n = 0;

    ppdev->pjDither = (PBYTE)EngAllocMem(FL_ZERO_MEMORY, SHADOW_DELTA * PDEV_CY(ppdev), ALLOC_TAG);
    ppdev->pusIndex = pus = (USHORT *)EngAllocMem(FL_ZERO_MEMORY, 32768 * sizeof(USHORT), ALLOC_TAG);
    if (ppdev->pjDither == NULL || pus == NULL)
        return FALSE;

    /* What the bits mean: see tools\dither\pack-index.ps1. */
#define BIT() (n++, (pj[(n - 1) >> 3] >> (7 - ((n - 1) & 7))) & 1)
    for (i = 0; i < 32768; i++) {
        if (!BIT())
            pus[i] = (USHORT)(i >= 1024 ? pus[i - 1024] : 0);
        else if (!BIT())
            pus[i] = (USHORT)(i >= 1 ? pus[i - 1] : 0);
        else if (!BIT())
            pus[i] = (USHORT)(i >= 32 ? pus[i - 32] : 0);
        else
            for (k = 0; k < 11; k++) {
                ULONG b = BIT();
                pus[i] = (USHORT)((pus[i] << 1) | b);
            }
    }
#undef BIT
    return TRUE;
}

/* Dithers part of the shadow into pjDither (4bpp). x0 and x1 are multiples of 8. */
VOID vDitherRect(PPDEV ppdev, LONG x0, LONG x1, LONG y0, LONG y1)
{
    const USHORT *pus = ppdev->pusIndex;
    LONG x, y;

    for (y = y0; y < y1; y++) {
        const BYTE *pj = ppdev->pjShadow + y * ppdev->lDelta;
        BYTE *d = ppdev->pjDither + y * SHADOW_DELTA + x0 / 2;
        ULONG r = (y & 3) * 2;

#define PAT(c, i)   gajHiPat[pus[c]][r + (i)]
        if (ppdev->cBpp == 16) {
            const USHORT *s = (const USHORT *)pj + x0;
            for (x = x0; x < x1; x += 4, s += 4, d += 2) {
                d[0] = (BYTE)((PAT(C15_16(s[0]), 0) & 0xF0) | (PAT(C15_16(s[1]), 0) & 0x0F));
                d[1] = (BYTE)((PAT(C15_16(s[2]), 1) & 0xF0) | (PAT(C15_16(s[3]), 1) & 0x0F));
            }
        } else {
            const ULONG *s = (const ULONG *)pj + x0;
            for (x = x0; x < x1; x += 4, s += 4, d += 2) {
                d[0] = (BYTE)((PAT(C15_32(s[0]), 0) & 0xF0) | (PAT(C15_32(s[1]), 0) & 0x0F));
                d[1] = (BYTE)((PAT(C15_32(s[2]), 1) & 0xF0) | (PAT(C15_32(s[3]), 1) & 0x0F));
            }
        }
#undef PAT
    }
}

/* A line of the mouse pointer: true-colour pixels -> palette entries. */
VOID vHiPixels(PPDEV ppdev, ULONG cBpp, const BYTE *pj, BYTE *pjIdx, LONG cx, LONG y)
{
    LONG x;

    for (x = 0; x < cx; x++) {
        ULONG c = cBpp == 16 ? C15_16(((const USHORT *)pj)[x])
                                    : C15_32(((const ULONG *)pj)[x]);
        BYTE b = gajHiPat[ppdev->pusIndex[c]][(y & 3) * 2 + ((x >> 1) & 1)];
        pjIdx[x] = (BYTE)((x & 1) ? (b & 15) : (b >> 4));
    }
}

#else /* UNI_MONO */

/*
 * Pixels x0..x1-1 of a true-colour scanline -> white pixels out of 64. With four
 * colours: cyan pixels, from green and blue, and red ones, each out of 64. Both
 * use the same pattern, so grays come out in black and white only.
 */
VOID vHiLevels(ULONG cBpp, const BYTE *pj, LEVEL *pjLevel, LONG x0, LONG x1)
{
    LONG x;
    ULONG r, g, b;

    for (x = x0; x < x1; x++) {
        if (cBpp == 16) {
            ULONG c = ((const USHORT *)pj)[x];
            r = (c >> 8) & 0xF8;  r |= r >> 5;
            g = (c >> 3) & 0xFC;  g |= g >> 6;
            b = (c << 3) & 0xF8;  b |= b >> 5;
        } else {
            ULONG c = ((const ULONG *)pj)[x];
            r = (c >> 16) & 0xFF;
            g = (c >> 8) & 0xFF;
            b = c & 0xFF;
        }
#ifdef UNI_4COLOR
        *pjLevel++ = (LEVEL)(gajLumLevel[(5 * g + 3 * b) >> 3] |
                             (gajLumLevel[r] << 8));
#else
        *pjLevel++ = gajLumLevel[(77 * r + 150 * g + 29 * b) >> 8];
#endif
    }
}

#endif /* UNI_MONO */
#endif /* UNI_HICOLOR */
