/*
 * UniEGA display driver - the remaining DDI entry points.
 *
 * None of these do real work (the pointer is in pointer.c): brushes are
 * realized by the engine, and the palette is fixed. They are exported because
 * NT 4.0's own drivers export them, and each logs its first calls.
 */

#include "driver.h"

#ifdef UNIEGA_VBOXLOG
static ULONG gacMisc[10];
#define MISC_LOG(i, args) do { if (++gacMisc[i] <= 20) vDbg args; } while (0)
#else
#define MISC_LOG(i, args)
#endif

BOOL APIENTRY DrvRealizeBrush(BRUSHOBJ *pbo, SURFOBJ *psoTarget,
                              SURFOBJ *psoPattern, SURFOBJ *psoMask,
                              XLATEOBJ *pxlo, ULONG iHatch)
{
    MISC_LOG(2, ("RealizeBrush hatch=%d", iHatch));
    return FALSE;               /* the engine realizes brushes on the shadow */
}

ULONG APIENTRY DrvDitherColor(DHPDEV dhpdev, ULONG iMode, ULONG rgb,
                              ULONG *pul)
{
    MISC_LOG(3, ("DitherColor rgb=%x", rgb));
    return DCR_HALFTONE;        /* NT 4.0 has no EngDitherColor */
}

ULONG_PTR APIENTRY DrvSaveScreenBits(SURFOBJ *pso, ULONG iMode,
                                     ULONG_PTR ident, RECTL *prcl)
{
    MISC_LOG(4, ("SaveScreenBits mode=%d", iMode));
    return 0;                   /* not supported: USER repaints instead */
}

BOOL APIENTRY DrvSetPalette(DHPDEV dhpdev, PALOBJ *ppalo, FLONG fl,
                            ULONG iStart, ULONG cColors)
{
    MISC_LOG(5, ("SetPalette start=%d count=%d", iStart, cColors));
    return TRUE;
}

ULONG APIENTRY DrvEscape(SURFOBJ *pso, ULONG iEsc, ULONG cjIn, PVOID pvIn,
                         ULONG cjOut, PVOID pvOut)
{
    MISC_LOG(6, ("Escape esc=%d", iEsc));
    return 0;
}

BOOL APIENTRY DrvOffset(SURFOBJ *pso, LONG x, LONG y, FLONG flReserved)
{
    MISC_LOG(7, ("Offset x=%d y=%d", x, y));
    return TRUE;
}

VOID APIENTRY DrvDisableDriver(VOID)
{
    MISC_LOG(8, ("DisableDriver"));
}
