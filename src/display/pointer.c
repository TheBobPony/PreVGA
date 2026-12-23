/*
 * UniEGA/UniCGA display driver - mouse pointer and scrolling desktop.
 *
 * The desktop may be taller than the screen (640x480 against 350 or 200
 * lines). The screen then shows the part around the mouse pointer. To hear
 * about every pointer movement on all NT versions, the driver draws the pointer
 * itself: it is laid over the shadow's pixels while they are copied to the
 * screen, so it never touches the shadow and needs no hiding while GDI draws.
 */

#include "driver.h"

/*
 * White in the pointer's colours. 4bpp: palette index. 16/32bpp: UniCGA's dither
 * level (see vHiLine), or white in UniEGA's own palette (gausHiPalette), where
 * XORing with it swaps black and white too.
 */
#ifndef UNI_HICOLOR
#define PTR_WHITE(ppdev) 15
#elif defined(UNI_MONO)
#define PTR_WHITE(ppdev) ((LEVEL)(PDEV_HICOLOR(ppdev) ? LEVEL_WHITE : 15))
#else
#define PTR_WHITE(ppdev) ((BYTE)(PDEV_HICOLOR(ppdev) ? 1 : 15))
#endif

/* Lays the pointer over desktop pixels x0..x1-1 of line y; pj is a 4bpp copy of them. */
VOID vOverlayPointer(PPDEV ppdev, BYTE *pj, LONG x0, LONG x1, LONG y)
{
    LONG xLeft = ppdev->xPtr - ppdev->xHot;
    LONG iy = y - (ppdev->yPtr - ppdev->yHot);
    LONG ix, x;

    for (ix = 0; ix < ppdev->cxPtr; ix++) {
        BYTE *p, c;
        x = xLeft + ix;
        if (x < x0 || x >= x1)
            continue;
        p = pj + ((x - x0) >> 1);
        c = (BYTE)((x & 1) ? (*p & 15) : (*p >> 4));
        if (!ppdev->aajAnd[iy][ix])
            c = 0;
        c ^= (BYTE)ppdev->aajXor[iy][ix];
        *p = (BYTE)((x & 1) ? ((*p & 0xF0) | c) : ((*p & 0x0F) | (c << 4)));
    }
}

/* Scrolling starts when the hot spot is this close to the screen's edge. */
#define PAN_MARGIN 16

static VOID vPointerRect(PPDEV ppdev, RECTL *prcl)
{
#ifdef UNIMDA                       /* just the character at the hot spot */
    prcl->left   = ppdev->xPtr;
    prcl->top    = ppdev->yPtr;
    prcl->right  = prcl->left + 1;
    prcl->bottom = prcl->top + 1;
    return;
#endif
    prcl->left   = ppdev->xPtr - ppdev->xHot;
    prcl->top    = ppdev->yPtr - ppdev->yHot;
    prcl->right  = prcl->left + ppdev->cxPtr;
    prcl->bottom = prcl->top  + ppdev->cyPtr;
}

/* Moves (or hides, x = -1) the pointer and scrolls the screen after it. */
static VOID vMovePointer(PPDEV ppdev, LONG x, LONG y, RECTL *prcl)
{
    RECTL rclOld, rclNew;
    BOOL bOld = ppdev->bPtr;
    LONG yPan = ppdev->yPan;

    vPointerRect(ppdev, &rclOld);
    ppdev->bPtr = FALSE;
    if (x != -1 && ppdev->cxPtr != 0) {
        ppdev->bPtr = TRUE;
        ppdev->xPtr = x;
        ppdev->yPtr = y;
#ifdef UNIMDA
        if (bMdaPan(ppdev, x, y)) {
            vPointerRect(ppdev, &rclNew);
            if (prcl != NULL)
                *prcl = rclNew;
            vUpdateAll(ppdev);
            return;
        }
        yPan = ppdev->yPan;
#else
        if (y < yPan + PAN_MARGIN)
            yPan = y - PAN_MARGIN;
        if (y >= yPan + VIEW_CY(ppdev) - PAN_MARGIN)
            yPan = y - VIEW_CY(ppdev) + PAN_MARGIN + 1;
        if (yPan > PDEV_CY(ppdev) - VIEW_CY(ppdev))
            yPan = PDEV_CY(ppdev) - VIEW_CY(ppdev);
        if (yPan < 0)
            yPan = 0;
#endif
    }
    vPointerRect(ppdev, &rclNew);
    if (prcl != NULL)
        *prcl = rclNew;

    if (yPan != ppdev->yPan) {
        ppdev->yPan = yPan;
#ifndef UNI_MONO
        if (ppdev->bHwPan) {
            vSetView(ppdev);            /* the card scrolls, nothing to redraw */
#ifdef UNIDUAL
            {                           /* a Hercules card cannot */
                RECTL rcl;
                rcl.left = EGA_CX;  rcl.right = SCR_CX;
                rcl.top = 0;        rcl.bottom = PDEV_CY(ppdev);
                vUpdateMono(ppdev, &rcl);
            }
#endif
        } else
#endif
        {
            vUpdateAll(ppdev);
            return;
        }
    }
    if (ppdev->bPtr)
        vUpdateRect(ppdev, &rclNew);
    if (bOld)
        vUpdateRect(ppdev, &rclOld);
}

#ifdef UNI_HICOLOR
/*
 * A pointer with an alpha channel. In 16 and 32bpp Windows gives every pointer
 * a drop shadow this way, and unless the driver takes such pointers
 * (GCAPS2_ALPHACURSOR) draws them itself, without telling us where they are.
 * Pixels are either drawn or not: the shadow is left out.
 */
static BOOL bSetAlphaShape(PPDEV ppdev, SURFOBJ *psoColor)
{
    LONG cx, cy, ix, iy;

    if (psoColor == NULL || !PDEV_HICOLOR(ppdev))
        return FALSE;
    cx = psoColor->sizlBitmap.cx;
    cy = psoColor->sizlBitmap.cy;
    if (cx > PTR_MAX || cy > PTR_MAX || psoColor->pvScan0 == NULL ||
        psoColor->iBitmapFormat != BMF_32BPP)
        return FALSE;

    for (iy = 0; iy < cy; iy++) {
        const BYTE *pj = (const BYTE *)psoColor->pvScan0 + iy * psoColor->lDelta;
#ifdef UNI_MONO
        vHiLevels(32, pj, ppdev->aajXor[iy], 0, cx);
#else
        vHiPixels(ppdev, 32, pj, ppdev->aajXor[iy], cx, iy);
#endif
        for (ix = 0; ix < cx; ix++) {
            ppdev->aajAnd[iy][ix] = (BYTE)(pj[ix * 4 + 3] < 128);
            if (ppdev->aajAnd[iy][ix])
                ppdev->aajXor[iy][ix] = 0;
        }
    }
    ppdev->cxPtr = cx;
    ppdev->cyPtr = cy;
    return TRUE;
}
#endif

ULONG APIENTRY DrvSetPointerShape(SURFOBJ *pso, SURFOBJ *psoMask,
                                  SURFOBJ *psoColor, XLATEOBJ *pxlo,
                                  LONG xHot, LONG yHot, LONG x, LONG y,
                                  RECTL *prcl, FLONG fl)
{
    PPDEV ppdev = (PPDEV)pso->dhsurf;
    HBITMAP hbm = NULL;
    SURFOBJ *psoTmp = NULL;
    LONG cx, cy, ix, iy;

    vMovePointer(ppdev, -1, -1, NULL);          /* take the old one away */
    ppdev->cxPtr = ppdev->cyPtr = 0;

#ifdef UNI_HICOLOR
    if (fl & SPS_ALPHA) {
        if (!bSetAlphaShape(ppdev, psoColor))
            return SPS_DECLINE;
        ppdev->xHot = xHot;
        ppdev->yHot = yHot;
        vMovePointer(ppdev, x, y, prcl);
        return SPS_ACCEPT_NOEXCLUDE;
    }
#endif
    if (psoMask == NULL)                        /* no pointer at all */
        return psoColor ? SPS_DECLINE : SPS_ACCEPT_NOEXCLUDE;
    cx = psoMask->sizlBitmap.cx;
    cy = psoMask->sizlBitmap.cy / 2;            /* AND mask above XOR mask */
    if (cx > PTR_MAX || cy > PTR_MAX || psoMask->pvScan0 == NULL ||
        psoMask->iBitmapFormat != BMF_1BPP)
        return SPS_DECLINE;

    if (psoColor != NULL) {
        /* Let the engine turn the colours into the shadow's 16. */
        SIZEL sizl;
        RECTL rcl;
        POINTL ptl;
        sizl.cx = cx;  sizl.cy = cy;
        rcl.left = 0;  rcl.top = 0;  rcl.right = cx;  rcl.bottom = cy;
        ptl.x = 0;     ptl.y = 0;
        hbm = EngCreateBitmap(sizl, PDEV_BPP(ppdev) == 4 ? ((cx + 7) / 8) * 4
                                    : ((cx * PDEV_BPP(ppdev) + 31) / 32) * 4,
                              PDEV_FORMAT(ppdev),
                              BMF_TOPDOWN, NULL);
        if (hbm != NULL)
            psoTmp = EngLockSurface((HSURF)hbm);
        if (psoTmp == NULL ||
            !EngCopyBits(psoTmp, psoColor, NULL, pxlo, &rcl, &ptl)) {
            if (psoTmp != NULL) EngUnlockSurface(psoTmp);
            if (hbm != NULL) EngDeleteSurface((HSURF)hbm);
            return SPS_DECLINE;
        }
    }

    for (iy = 0; iy < cy; iy++) {
        const BYTE *pjAnd = (const BYTE *)psoMask->pvScan0 + iy * psoMask->lDelta;
        const BYTE *pjXor = (const BYTE *)psoMask->pvScan0 + (iy + cy) * psoMask->lDelta;
        const BYTE *pjCol = psoTmp ? (const BYTE *)psoTmp->pvScan0 + iy * psoTmp->lDelta : NULL;
#ifdef UNI_HICOLOR
        if (pjCol != NULL && PDEV_HICOLOR(ppdev)) {
            /*
             * UniCGA: brightness levels, UniEGA: entries of the EGA palette,
             * where the pointer covers the screen; elsewhere black means
             * "leave alone", any other colour "invert".
             */
#ifdef UNI_MONO
            vHiLevels(ppdev->cBpp, pjCol, ppdev->aajXor[iy], 0, cx);
#else
            vHiPixels(ppdev, ppdev->cBpp, pjCol, ppdev->aajXor[iy], cx, iy);
#endif
            for (ix = 0; ix < cx; ix++) {
                BYTE jAnd = (BYTE)((pjAnd[ix >> 3] & (0x80 >> (ix & 7))) != 0);
                ppdev->aajAnd[iy][ix] = jAnd;
                if (jAnd && ppdev->aajXor[iy][ix])
                    ppdev->aajXor[iy][ix] = PTR_WHITE(ppdev);
            }
            continue;
        }
#endif
        for (ix = 0; ix < cx; ix++) {
            BYTE jBit = (BYTE)(0x80 >> (ix & 7));
            ppdev->aajAnd[iy][ix] = (BYTE)((pjAnd[ix >> 3] & jBit) != 0);
            if (pjCol != NULL)
                ppdev->aajXor[iy][ix] = (BYTE)((ix & 1) ? (pjCol[ix >> 1] & 15)
                                                        : (pjCol[ix >> 1] >> 4));
            else
                ppdev->aajXor[iy][ix] = (BYTE)((pjXor[ix >> 3] & jBit) ? PTR_WHITE(ppdev) : 0);
        }
    }
    if (psoTmp != NULL) {
        EngUnlockSurface(psoTmp);
        EngDeleteSurface((HSURF)hbm);
    }

    ppdev->xHot  = xHot;
    ppdev->yHot  = yHot;
    ppdev->cxPtr = cx;
    ppdev->cyPtr = cy;
    vMovePointer(ppdev, x, y, prcl);
    return SPS_ACCEPT_NOEXCLUDE;
}

VOID APIENTRY DrvMovePointer(SURFOBJ *pso, LONG x, LONG y, RECTL *prcl)
{
    vMovePointer((PPDEV)pso->dhsurf, x, y, prcl);
}

