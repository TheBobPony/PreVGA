/*
 * UniEGA display driver - drawing hooks.
 *
 * The screen is a device-managed surface (GDI cannot touch its bits), so GDI
 * sends every drawing operation on it to these hooks. Each hook swaps the
 * screen SURFOBJ for the locked 4bpp shadow bitmap, lets the engine draw
 * there (Eng* call), and then pushes the affected area to the EGA planes.
 */

#include "driver.h"

/* PDEV if pso is our screen (device) surface, else NULL. */
static __inline PPDEV ppdevScreen(SURFOBJ *pso)
{
    if (pso != NULL && pso->iType == STYPE_DEVICE && pso->dhsurf != NULL)
        return (PPDEV)pso->dhsurf;
    return NULL;
}

/* The surface the engine should really draw on. */
static __inline SURFOBJ *psoReal(SURFOBJ *pso)
{
    PPDEV ppdev = ppdevScreen(pso);
#ifdef MDA_BITMAPS
    if (pso != NULL && pso->iType == STYPE_DEVBITMAP && pso->dhsurf != NULL)
        return ((DSURF *)pso->dhsurf)->psoShadow;
#endif
    return ppdev ? ppdev->psoShadow : pso;
}

#ifdef UNIEGA_VBOXLOG
#define NUM_HOOKS 14
static ULONG gacCalls[NUM_HOOKS];
static const CHAR *gapszHook[NUM_HOOKS] = {
    "BitBlt", "CopyBits", "TextOut", "StrokePath",
    "FillPath", "StrokeAndFillPath", "Paint", "StretchBlt", "LineTo",
    "AlphaBlend", "TransparentBlt", "GradientFill", "StretchBltROP", "PlgBlt"
};

/* Log the first 40 calls of each hook, then every 500th. */
static VOID vTrace(ULONG i, SURFOBJ *pso, const RECTL *prcl, CLIPOBJ *pco)
{
    ULONG c = ++gacCalls[i];
    if (c > 40 && (c % 500) != 0)
        return;
    vDbg("%s #%d type=%d scr=%x clip=%d rc=%d,%d,%d,%d",
         gapszHook[i], c, pso ? (LONG)pso->iType : -1,
         (ULONG)ppdevScreen(pso), pco ? (LONG)pco->iDComplexity : -1,
         prcl ? prcl->left : 0, prcl ? prcl->top : 0,
         prcl ? prcl->right : 0, prcl ? prcl->bottom : 0);
}
#define TRACE(i, pso, prcl, pco) vTrace(i, pso, prcl, pco)
#else
#define TRACE(i, pso, prcl, pco)
#endif

static VOID vOrder(RECTL *prcl)
{
    LONG t;
    if (prcl->left > prcl->right)  { t = prcl->left; prcl->left = prcl->right; prcl->right = t; }
    if (prcl->top  > prcl->bottom) { t = prcl->top;  prcl->top  = prcl->bottom; prcl->bottom = t; }
}

static VOID vUnion(RECTL *pDst, const RECTL *pSrc)
{
    if (pSrc->left   < pDst->left)   pDst->left   = pSrc->left;
    if (pSrc->top    < pDst->top)    pDst->top    = pSrc->top;
    if (pSrc->right  > pDst->right)  pDst->right  = pSrc->right;
    if (pSrc->bottom > pDst->bottom) pDst->bottom = pSrc->bottom;
}

/* Update prcl (or the whole screen if NULL), limited by the clip bounds. */
static VOID vUpdateClipped(PPDEV ppdev, const RECTL *prcl, CLIPOBJ *pco)
{
    RECTL rcl;

#ifdef UNIEGA_FULLREFRESH
    vUpdateAll(ppdev);      /* diagnostic: show the whole shadow every time */
    return;
#endif

    if (prcl) {
        rcl = *prcl;
        vOrder(&rcl);
    } else {
        rcl.left = 0; rcl.top = 0; rcl.right = SCR_CX; rcl.bottom = PDEV_CY(ppdev);
    }

    if (pco && pco->iDComplexity != DC_TRIVIAL) {
        if (pco->rclBounds.left   > rcl.left)   rcl.left   = pco->rclBounds.left;
        if (pco->rclBounds.top    > rcl.top)    rcl.top    = pco->rclBounds.top;
        if (pco->rclBounds.right  < rcl.right)  rcl.right  = pco->rclBounds.right;
        if (pco->rclBounds.bottom < rcl.bottom) rcl.bottom = pco->rclBounds.bottom;
    }

    vUpdateRect(ppdev, &rcl);
}

/* Bounds of a path, in pixels, grown by cPad for cosmetic pens. */
static VOID vPathBounds(PATHOBJ *ppo, LONG cPad, RECTL *prcl)
{
    RECTFX rcfx;
    PATHOBJ_vGetBounds(ppo, &rcfx);
    prcl->left   = (rcfx.xLeft   >> 4) - cPad;
    prcl->top    = (rcfx.yTop    >> 4) - cPad;
    prcl->right  = (rcfx.xRight  >> 4) + cPad + 1;
    prcl->bottom = (rcfx.yBottom >> 4) + cPad + 1;
}

#ifdef MDA_BITMAPS
/*
 * XP's Start menu copies its parts to a bitmap of its own before they come back
 * to us, so the text of one such bitmap is remembered too, until it is used.
 */
static MDAGLYPH gagOther[MDA_BITMAP_GLYPHS];
static DSURF gdsOther;
static PVOID gpvOther;              /* which: its bits */

/*
 * After drawing in prcl: keeps track of the text in our bitmaps. psoSrc: where
 * it was copied from, unchanged, or NULL.
 */
static VOID vBitmapText(SURFOBJ *psoTrg, const RECTL *prcl, CLIPOBJ *pco,
                        SURFOBJ *psoSrc, const POINTL *pptlSrc)
{
    DSURF *pdsTrg = NULL, *pdsSrc = NULL;
    PPDEV ppdev = ppdevScreen(psoTrg);
    RECTL rcl;
    LONG dx = 0, dy = 0;

    if (psoTrg->iType == STYPE_DEVBITMAP)
        pdsTrg = (DSURF *)psoTrg->dhsurf;
    if (psoSrc != NULL && psoSrc->iType == STYPE_DEVBITMAP)
        pdsSrc = (DSURF *)psoSrc->dhsurf;
    if (pdsTrg == NULL && ppdev == NULL && pdsSrc != NULL &&
        psoTrg->iType == STYPE_BITMAP) {
        if (gpvOther != psoTrg->pvBits) {
            gpvOther = psoTrg->pvBits;
            gdsOther.cGlyphs = 0;
        }
        gdsOther.pGlyphs = gagOther;
        pdsTrg = &gdsOther;
    } else if (pdsSrc == NULL && psoSrc != NULL && psoSrc->iType == STYPE_BITMAP &&
               psoSrc->pvBits == gpvOther && gdsOther.cGlyphs != 0) {
        pdsSrc = &gdsOther;
    }
    if (pdsTrg == NULL && (pdsSrc == NULL || ppdev == NULL))
        return;
    if (prcl != NULL) {
        rcl = *prcl;
        vOrder(&rcl);
    } else {
        rcl.left = 0; rcl.top = 0;
        rcl.right = psoTrg->sizlBitmap.cx; rcl.bottom = psoTrg->sizlBitmap.cy;
    }
    if (pdsSrc != NULL) {
        dx = rcl.left - pptlSrc->x;
        dy = rcl.top - pptlSrc->y;
    }
    if (pco && pco->iDComplexity != DC_TRIVIAL) {
        if (pco->rclBounds.left   > rcl.left)   rcl.left   = pco->rclBounds.left;
        if (pco->rclBounds.top    > rcl.top)    rcl.top    = pco->rclBounds.top;
        if (pco->rclBounds.right  < rcl.right)  rcl.right  = pco->rclBounds.right;
        if (pco->rclBounds.bottom < rcl.bottom) rcl.bottom = pco->rclBounds.bottom;
    }
    if (pdsTrg != NULL) {
        vMdaBitmapForget(pdsTrg, &rcl);
        if (pdsSrc != NULL)
            vMdaBitmapToBitmap(pdsTrg, pdsSrc, &rcl, dx, dy);
    } else {
        vMdaBitmapToScreen(ppdev, pdsSrc, pco, &rcl, dx, dy);
    }
    if (pdsSrc == &gdsOther) {
        gdsOther.cGlyphs = 0;
        gpvOther = NULL;
    }
}
#define BITMAP_TEXT(trg, prcl, pco, src, pptl) vBitmapText(trg, prcl, pco, src, pptl)
#else
#define BITMAP_TEXT(trg, prcl, pco, src, pptl)
#endif

#ifdef UNIMDA
/* The screen was copied to another place on the screen: take the text along. */
static VOID vMoveText(PPDEV ppdev, const RECTL *prcl, POINTL *pptlSrc, CLIPOBJ *pco)
{
    RECTL rcl = *prcl, rclClip;

    vOrder(&rcl);
    rclClip = rcl;
    if (pco && pco->iDComplexity != DC_TRIVIAL) {
        if (pco->rclBounds.left   > rclClip.left)   rclClip.left   = pco->rclBounds.left;
        if (pco->rclBounds.top    > rclClip.top)    rclClip.top    = pco->rclBounds.top;
        if (pco->rclBounds.right  < rclClip.right)  rclClip.right  = pco->rclBounds.right;
        if (pco->rclBounds.bottom < rclClip.bottom) rclClip.bottom = pco->rclBounds.bottom;
    }
    vMdaMoveText(ppdev, &rcl, pptlSrc, &rclClip);
}
#endif

BOOL APIENTRY DrvBitBlt(SURFOBJ *psoTrg, SURFOBJ *psoSrc, SURFOBJ *psoMask,
                        CLIPOBJ *pco, XLATEOBJ *pxlo, RECTL *prclTrg,
                        POINTL *pptlSrc, POINTL *pptlMask, BRUSHOBJ *pbo,
                        POINTL *pptlBrush, ROP4 rop4)
{
    PPDEV ppdev = ppdevScreen(psoTrg);
    BOOL b;

    TRACE(0, psoTrg, prclTrg, pco);
    b = EngBitBlt(psoReal(psoTrg), psoReal(psoSrc), psoMask, pco, pxlo,
                  prclTrg, pptlSrc, pptlMask, pbo, pptlBrush, rop4);
#ifdef UNIMDA
    if (ppdev && rop4 == 0xCCCC && ppdevScreen(psoSrc) == ppdev)
        vMoveText(ppdev, prclTrg, pptlSrc, pco);
    /* Not for what leaves the picture recognizable, like inverting it. */
    if (rop4 == 0xCCCC)
        BITMAP_TEXT(psoTrg, prclTrg, pco, psoSrc, pptlSrc);
    else if (rop4 == 0xF0F0 || rop4 == 0x0000 || rop4 == 0xFFFF)
        BITMAP_TEXT(psoTrg, prclTrg, pco, NULL, NULL);
#endif
    if (ppdev)
        vUpdateClipped(ppdev, prclTrg, pco);
    return b;
}

BOOL APIENTRY DrvCopyBits(SURFOBJ *psoDst, SURFOBJ *psoSrc, CLIPOBJ *pco,
                          XLATEOBJ *pxlo, RECTL *prclDst, POINTL *pptlSrc)
{
    PPDEV ppdev = ppdevScreen(psoDst);
    BOOL b;

    TRACE(1, psoDst, prclDst, pco);
    b = EngCopyBits(psoReal(psoDst), psoReal(psoSrc), pco, pxlo, prclDst, pptlSrc);
#ifdef UNIMDA
    if (ppdev && ppdevScreen(psoSrc) == ppdev)
        vMoveText(ppdev, prclDst, pptlSrc, pco);
    BITMAP_TEXT(psoDst, prclDst, pco, psoSrc, pptlSrc);
#endif
    if (ppdev)
        vUpdateClipped(ppdev, prclDst, pco);
    return b;
}

BOOL APIENTRY DrvTextOut(SURFOBJ *pso, STROBJ *pstro, FONTOBJ *pfo,
                         CLIPOBJ *pco, RECTL *prclExtra, RECTL *prclOpaque,
                         BRUSHOBJ *pboFore, BRUSHOBJ *pboOpaque,
                         POINTL *pptlOrg, MIX mix)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL b;

    TRACE(2, pso, &pstro->rclBkGround, pco);
    b = EngTextOut(psoReal(pso), pstro, pfo, pco, prclExtra, prclOpaque,
                   pboFore, pboOpaque, pptlOrg, mix);
#ifdef MDA_BITMAPS
    if (pso->iType == STYPE_DEVBITMAP && pso->dhsurf != NULL) {
        RECTL rcl;
        rcl.left = 0; rcl.top = 0;
        rcl.right = pso->sizlBitmap.cx; rcl.bottom = pso->sizlBitmap.cy;
        if (prclOpaque)
            BITMAP_TEXT(pso, prclOpaque, pco, NULL, NULL);
        if (pco && pco->iDComplexity != DC_TRIVIAL)
            rcl = pco->rclBounds;
        vMdaBitmapText((DSURF *)pso->dhsurf, pstro, pfo, &rcl);
    }
#endif

    if (ppdev) {
        RECTL rcl = pstro->rclBkGround;
#ifdef UNIMDA
        vMdaText(ppdev, pstro, pfo, pco, &pstro->rclBkGround);
#endif
        if (prclOpaque)
            vUnion(&rcl, prclOpaque);
        if (prclExtra) {
            /* Underline/strike-out rectangles; the list ends with an empty one. */
            ULONG i;
            for (i = 0; i < 8; i++) {
                if (prclExtra[i].left >= prclExtra[i].right ||
                    prclExtra[i].top  >= prclExtra[i].bottom)
                    break;
                vUnion(&rcl, &prclExtra[i]);
            }
        }
        vUpdateClipped(ppdev, &rcl, pco);
    }
    return b;
}

BOOL APIENTRY DrvStrokePath(SURFOBJ *pso, PATHOBJ *ppo, CLIPOBJ *pco,
                            XFORMOBJ *pxo, BRUSHOBJ *pbo, POINTL *pptlBrushOrg,
                            LINEATTRS *plineattrs, MIX mix)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL b;

    TRACE(3, pso, NULL, pco);
    b = EngStrokePath(psoReal(pso), ppo, pco, pxo, pbo, pptlBrushOrg,
                      plineattrs, mix);

    if (ppdev) {
        if (plineattrs && (plineattrs->fl & LA_GEOMETRIC)) {
            vUpdateClipped(ppdev, NULL, pco);   /* wide pen: be generous */
        } else {
            RECTL rcl;
            vPathBounds(ppo, 2, &rcl);
            vUpdateClipped(ppdev, &rcl, pco);
        }
    }
    return b;
}

BOOL APIENTRY DrvFillPath(SURFOBJ *pso, PATHOBJ *ppo, CLIPOBJ *pco,
                          BRUSHOBJ *pbo, POINTL *pptlBrushOrg, MIX mix,
                          FLONG flOptions)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL b;

    TRACE(4, pso, NULL, pco);
    b = EngFillPath(psoReal(pso), ppo, pco, pbo, pptlBrushOrg, mix, flOptions);

    if (ppdev) {
        RECTL rcl;
        vPathBounds(ppo, 1, &rcl);
        vUpdateClipped(ppdev, &rcl, pco);
    }
    return b;
}

BOOL APIENTRY DrvStrokeAndFillPath(SURFOBJ *pso, PATHOBJ *ppo, CLIPOBJ *pco,
                                   XFORMOBJ *pxo, BRUSHOBJ *pboStroke,
                                   LINEATTRS *plineattrs, BRUSHOBJ *pboFill,
                                   POINTL *pptlBrushOrg, MIX mixFill,
                                   FLONG flOptions)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL b;

    TRACE(5, pso, NULL, pco);
    b = EngStrokeAndFillPath(psoReal(pso), ppo, pco, pxo, pboStroke, plineattrs,
                             pboFill, pptlBrushOrg, mixFill, flOptions);

    if (ppdev) {
        if (plineattrs && (plineattrs->fl & LA_GEOMETRIC)) {
            vUpdateClipped(ppdev, NULL, pco);
        } else {
            RECTL rcl;
            vPathBounds(ppo, 2, &rcl);
            vUpdateClipped(ppdev, &rcl, pco);
        }
    }
    return b;
}

BOOL APIENTRY DrvPaint(SURFOBJ *pso, CLIPOBJ *pco, BRUSHOBJ *pbo,
                       POINTL *pptlBrushOrg, MIX mix)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL b;

    TRACE(6, pso, pco ? &pco->rclBounds : NULL, pco);
    b = EngPaint(psoReal(pso), pco, pbo, pptlBrushOrg, mix);

    if (ppdev)
        vUpdateClipped(ppdev, pco ? &pco->rclBounds : NULL, NULL);
    return b;
}

BOOL APIENTRY DrvStretchBlt(SURFOBJ *psoDest, SURFOBJ *psoSrc, SURFOBJ *psoMask,
                            CLIPOBJ *pco, XLATEOBJ *pxlo, COLORADJUSTMENT *pca,
                            POINTL *pptlHTOrg, RECTL *prclDest, RECTL *prclSrc,
                            POINTL *pptlMask, ULONG iMode)
{
    PPDEV ppdev = ppdevScreen(psoDest);
    BOOL b;

    TRACE(7, psoDest, prclDest, pco);
    b = EngStretchBlt(psoReal(psoDest), psoReal(psoSrc), psoMask, pco, pxlo,
                      pca, pptlHTOrg, prclDest, prclSrc, pptlMask, iMode);
    BITMAP_TEXT(psoDest, prclDest, pco, NULL, NULL);
    if (ppdev)
        vUpdateClipped(ppdev, prclDest, pco);
    return b;
}

#ifndef UNIEGA_NT3     /* NT 3.x GDI has no DrvLineTo/EngLineTo */
BOOL APIENTRY DrvLineTo(SURFOBJ *pso, CLIPOBJ *pco, BRUSHOBJ *pbo,
                        LONG x1, LONG y1, LONG x2, LONG y2,
                        RECTL *prclBounds, MIX mix)
{
    PPDEV ppdev = ppdevScreen(pso);
    BOOL b;

    TRACE(8, pso, prclBounds, pco);
    b = EngLineTo(psoReal(pso), pco, pbo, x1, y1, x2, y2, prclBounds, mix);

    if (ppdev) {
        RECTL rcl;
        rcl.left   = min(x1, x2) - 1;
        rcl.top    = min(y1, y2) - 1;
        rcl.right  = max(x1, x2) + 2;
        rcl.bottom = max(y1, y2) + 2;
        vUpdateClipped(ppdev, &rcl, pco);
    }
    return b;
}
#endif

#ifdef UNIEGA_NT5
/*
 * Windows 2000 and later. Left unhooked, GDI's generic versions of these work
 * on a copy of the screen; hooked, they blend straight into the shadow.
 */
BOOL APIENTRY DrvAlphaBlend(SURFOBJ *psoDest, SURFOBJ *psoSrc, CLIPOBJ *pco,
                            XLATEOBJ *pxlo, RECTL *prclDest, RECTL *prclSrc,
                            BLENDOBJ *pBlendObj)
{
    PPDEV ppdev = ppdevScreen(psoDest);
    BOOL b;

    TRACE(9, psoDest, prclDest, pco);
    b = EngAlphaBlend(psoReal(psoDest), psoReal(psoSrc), pco, pxlo, prclDest,
                      prclSrc, pBlendObj);
#ifdef UNIMDA
    /* Menus fade in this way. */
    if (ppdev && psoSrc->iType == STYPE_DEVBITMAP &&
        prclDest->right - prclDest->left == prclSrc->right - prclSrc->left &&
        prclDest->bottom - prclDest->top == prclSrc->bottom - prclSrc->top)
        BITMAP_TEXT(psoDest, prclDest, pco, psoSrc, (POINTL *)prclSrc);
#endif
    if (ppdev)
        vUpdateClipped(ppdev, prclDest, pco);
    return b;
}

BOOL APIENTRY DrvTransparentBlt(SURFOBJ *psoDst, SURFOBJ *psoSrc, CLIPOBJ *pco,
                                XLATEOBJ *pxlo, RECTL *prclDst, RECTL *prclSrc,
                                ULONG iTransColor, ULONG ulReserved)
{
    PPDEV ppdev = ppdevScreen(psoDst);
    BOOL b;

    TRACE(10, psoDst, prclDst, pco);
    b = EngTransparentBlt(psoReal(psoDst), psoReal(psoSrc), pco, pxlo, prclDst,
                          prclSrc, iTransColor, ulReserved);
    if (ppdev)
        vUpdateClipped(ppdev, prclDst, pco);
    return b;
}

BOOL APIENTRY DrvGradientFill(SURFOBJ *psoDest, CLIPOBJ *pco, XLATEOBJ *pxlo,
                              TRIVERTEX *pVertex, ULONG nVertex, PVOID pMesh,
                              ULONG nMesh, RECTL *prclExtents,
                              POINTL *pptlDitherOrg, ULONG ulMode)
{
    PPDEV ppdev = ppdevScreen(psoDest);
    BOOL b;

    TRACE(11, psoDest, prclExtents, pco);
    b = EngGradientFill(psoReal(psoDest), pco, pxlo, pVertex, nVertex, pMesh,
                        nMesh, prclExtents, pptlDitherOrg, ulMode);
    BITMAP_TEXT(psoDest, prclExtents, pco, NULL, NULL);
    if (ppdev)
        vUpdateClipped(ppdev, prclExtents, pco);
    return b;
}

BOOL APIENTRY DrvStretchBltROP(SURFOBJ *psoDest, SURFOBJ *psoSrc,
                               SURFOBJ *psoMask, CLIPOBJ *pco, XLATEOBJ *pxlo,
                               COLORADJUSTMENT *pca, POINTL *pptlHTOrg,
                               RECTL *prclDest, RECTL *prclSrc, POINTL *pptlMask,
                               ULONG iMode, BRUSHOBJ *pbo, DWORD rop4)
{
    PPDEV ppdev = ppdevScreen(psoDest);
    BOOL b;

    TRACE(12, psoDest, prclDest, pco);
    b = EngStretchBltROP(psoReal(psoDest), psoReal(psoSrc), psoMask, pco, pxlo,
                         pca, pptlHTOrg, prclDest, prclSrc, pptlMask, iMode,
                         pbo, rop4);
    if (rop4 == 0xCCCC)
        BITMAP_TEXT(psoDest, prclDest, pco, NULL, NULL);
    if (ppdev)
        vUpdateClipped(ppdev, prclDest, pco);
    return b;
}

BOOL APIENTRY DrvPlgBlt(SURFOBJ *psoTrg, SURFOBJ *psoSrc, SURFOBJ *psoMsk,
                        CLIPOBJ *pco, XLATEOBJ *pxlo, COLORADJUSTMENT *pca,
                        POINTL *pptlBrushOrg, POINTFIX *pptfx, RECTL *prcl,
                        POINTL *pptl, ULONG iMode)
{
    PPDEV ppdev = ppdevScreen(psoTrg);
    BOOL b;

    TRACE(13, psoTrg, NULL, pco);
    b = EngPlgBlt(psoReal(psoTrg), psoReal(psoSrc), psoMsk, pco, pxlo, pca,
                  pptlBrushOrg, pptfx, prcl, pptl, iMode);
    if (ppdev)
        vUpdateClipped(ppdev, NULL, pco);       /* rare: be generous */
    return b;
}
#endif /* UNIEGA_NT5 */
