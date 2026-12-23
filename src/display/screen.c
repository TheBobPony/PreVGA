/*
 * UniEGA display driver - shadow-to-EGA plane copy.
 */

#include "driver.h"

#define SEQ_INDEX   0x3C4
#define SEQ_DATA    0x3C5
#define CRTC_INDEX  0x3D4
#define CRTC_DATA   0x3D5
#define GC_INDEX    0x3CE
#define GC_DATA     0x3CF

/*
 * For each plane: shadow byte (two 4bpp pixels, left pixel in the high
 * nibble) -> 2 bits (bit 1 = left pixel, bit 0 = right pixel).
 */
static BYTE gajPlane[4][256];

static __inline VOID vOut(USHORT usPort, BYTE jVal)
{
    __asm {
        mov dx, usPort
        mov al, jVal
        out dx, al
    }
}

VOID vInitPlaneTables(VOID)
{
    ULONG p, b;
    for (p = 0; p < 4; p++) {
        for (b = 0; b < 256; b++) {
            gajPlane[p][b] = (BYTE)((((b >> (4 + p)) & 1) << 1) |
                                     ((b >> p) & 1));
        }
    }
#ifdef UNIDUAL
    vInitMonoTables();
#endif
}

VOID vUpdateRect(PPDEV ppdev, RECTL *prcl)
{
    LONG xl, xr, yt, yb, y, xb, cBytes, yBase, yEnd, yPtrTop;
    BOOL bPtr;
    ULONG p;
    const BYTE *pjPacked = ppdev->pjShadow;     /* 4bpp picture to show */

    if (!ppdev->bEnabled || ppdev->pjScreen == NULL) {
#ifdef UNIEGA_VBOXLOG
        static ULONG cSkip;
        if ((++cSkip & 63) == 1)
            vDbg("update skipped #%d ppdev=%x enabled=%d screen=%x", cSkip, (ULONG)ppdev, (LONG)ppdev->bEnabled, (ULONG)ppdev->pjScreen);
#endif
        return;
    }

#ifdef UNIDUAL
    vUpdateMono(ppdev, prcl);
#endif
    xl = prcl->left;  xr = prcl->right;
    yt = prcl->top;   yb = prcl->bottom;
    if (xl < 0) xl = 0;
    if (xr > EGA_CX) xr = EGA_CX;
    /* Desktop lines that video memory holds: all of them, or those in view. */
    yBase = ppdev->bHwPan ? 0 : ppdev->yPan;
    yEnd  = ppdev->bHwPan ? PDEV_CY(ppdev) : ppdev->yPan + VIEW_CY(ppdev);
    if (yt < yBase) yt = yBase;
    if (yb > yEnd) yb = yEnd;
    if (xl >= xr || yt >= yb)
        return;

    /* Whole bytes only: the shadow holds every pixel, so rounding out is safe. */
    xl >>= 3;
    xr = (xr + 7) >> 3;
    cBytes = xr - xl;

    yPtrTop = ppdev->yPtr - ppdev->yHot;
    bPtr = ppdev->bPtr && ppdev->xPtr - ppdev->xHot < xr * 8 &&
           ppdev->xPtr - ppdev->xHot + ppdev->cxPtr > xl * 8;

#ifdef UNI_HICOLOR
    if (PDEV_HICOLOR(ppdev)) {
        vDitherRect(ppdev, xl * 8, xr * 8, yt, yb);
        pjPacked = ppdev->pjDither;
    }
#endif

    /* Write mode 0, no set/reset, no ALU, all bits. */
    vOut(GC_INDEX, 0x01); vOut(GC_DATA, 0x00);
    vOut(GC_INDEX, 0x03); vOut(GC_DATA, 0x00);
    vOut(GC_INDEX, 0x05); vOut(GC_DATA, 0x00);
    vOut(GC_INDEX, 0x08); vOut(GC_DATA, 0xFF);

    for (p = 0; p < 4; p++) {
        const BYTE *pjTab = gajPlane[p];

        vOut(SEQ_INDEX, 0x02);
        vOut(SEQ_DATA, (BYTE)(1 << p));

        for (y = yt; y < yb; y++) {
#if SHADOW_BPP == 8
            const BYTE *s = pjPacked + y * SHADOW_DELTA + xl * 8;
            volatile BYTE *d = (volatile BYTE *)
                (ppdev->pjScreen + (y - yBase) * EGA_PLANE_DELTA + xl);

            for (xb = 0; xb < cBytes; xb++) {
                *d++ = (BYTE)((((s[0] >> p) & 1) << 7) | (((s[1] >> p) & 1) << 6) |
                              (((s[2] >> p) & 1) << 5) | (((s[3] >> p) & 1) << 4) |
                              (((s[4] >> p) & 1) << 3) | (((s[5] >> p) & 1) << 2) |
                              (((s[6] >> p) & 1) << 1) |  ((s[7] >> p) & 1));
                s += 8;
            }
            (void)pjTab;
#else
            BYTE ajLine[SHADOW_DELTA];
            const BYTE *s = pjPacked + y * SHADOW_DELTA + xl * 4;
            volatile BYTE *d = (volatile BYTE *)
                (ppdev->pjScreen + (y - yBase) * EGA_PLANE_DELTA + xl);

            if (bPtr && y >= yPtrTop && y < yPtrTop + ppdev->cyPtr) {
                vCopy(ajLine, s, cBytes * 4);
                vOverlayPointer(ppdev, ajLine, xl * 8, xr * 8, y);
                s = ajLine;
            }
            for (xb = 0; xb < cBytes; xb++) {
                *d++ = (BYTE)((pjTab[s[0]] << 6) |
                              (pjTab[s[1]] << 4) |
                              (pjTab[s[2]] << 2) |
                               pjTab[s[3]]);
                s += 4;
            }
#endif
        }
    }

    /* Leave all planes enabled, as the BIOS does. */
    vOut(SEQ_INDEX, 0x02);
    vOut(SEQ_DATA, 0x0F);
}

VOID vUpdateAll(PPDEV ppdev)
{
    RECTL rcl;
    rcl.left = 0; rcl.top = 0; rcl.right = SCR_CX; rcl.bottom = PDEV_CY(ppdev);
    vUpdateRect(ppdev, &rcl);
}

/* Points the card at the part of video memory to show, starting at line yPan. */
VOID vSetView(PPDEV ppdev)
{
    ULONG ul = ppdev->bHwPan ? ppdev->yPan * EGA_PLANE_DELTA : 0;

    if (!ppdev->bEnabled)
        return;
    vOut(CRTC_INDEX, 0x0C); vOut(CRTC_DATA, (BYTE)(ul >> 8));
    vOut(CRTC_INDEX, 0x0D); vOut(CRTC_DATA, (BYTE)ul);
}
