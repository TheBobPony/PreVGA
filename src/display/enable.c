/*
 * UniEGA display driver - enable/disable and mode handling.
 *
 * Built against WDK 7.1 headers but limited to the NT 4.0 DDI:
 *   - reports DDI_DRIVER_VERSION_NT4 / GDI_DRIVER_VERSION 0x4000
 *   - copies only as much GDIINFO/DEVINFO as GDI asks for (NT 4.0's are smaller)
 */

#include "driver.h"

/* winddi.h declares DrvDisableDriver() without (VOID). */
#pragma warning(disable: 4276)

#if defined(UNIHERC)
#define DEVICE_NAME L"uniherc"
#elif defined(UNIMDA)
#define DEVICE_NAME L"unimda"
#elif defined(UNICGA)
#define DEVICE_NAME L"unicga"
#elif defined(UNIPCP)
#define DEVICE_NAME L"unipcp"
#elif defined(UNITGA)
#define DEVICE_NAME L"unitga"
#elif defined(UNISEGA)
#define DEVICE_NAME L"unisega"
#elif defined(UNIDUAL)
#define DEVICE_NAME L"unidual"
#else
#define DEVICE_NAME L"uniega"
#endif

/* NT 4.0: listed height that marks the plain, not scrolling desktop. */
#define NT4_PLAIN_CY 481
#ifdef UNIMDA
#define NUM_DESKTOPS 1              /* always scrolls */
#elif defined(UNISEGA)
#define NUM_DESKTOPS 1              /* 640x480 fits the screen */
#else
#define NUM_DESKTOPS 2
#endif

static DRVFN gadrvfn[] = {
    { INDEX_DrvEnablePDEV,         (PFN)DrvEnablePDEV         },
    { INDEX_DrvCompletePDEV,       (PFN)DrvCompletePDEV       },
    { INDEX_DrvDisablePDEV,        (PFN)DrvDisablePDEV        },
    { INDEX_DrvEnableSurface,      (PFN)DrvEnableSurface      },
    { INDEX_DrvDisableSurface,     (PFN)DrvDisableSurface     },
    { INDEX_DrvAssertMode,         (PFN)DrvAssertMode         },
    { INDEX_DrvGetModes,           (PFN)DrvGetModes           },
    { INDEX_DrvBitBlt,             (PFN)DrvBitBlt             },
    { INDEX_DrvCopyBits,           (PFN)DrvCopyBits           },
    { INDEX_DrvTextOut,            (PFN)DrvTextOut            },
    { INDEX_DrvStrokePath,         (PFN)DrvStrokePath         },
    { INDEX_DrvFillPath,           (PFN)DrvFillPath           },
    { INDEX_DrvStrokeAndFillPath,  (PFN)DrvStrokeAndFillPath  },
    { INDEX_DrvPaint,              (PFN)DrvPaint              },
    { INDEX_DrvStretchBlt,         (PFN)DrvStretchBlt         },
#ifndef UNIEGA_NT3
    { INDEX_DrvLineTo,             (PFN)DrvLineTo             },
#endif
    { INDEX_DrvSetPointerShape,    (PFN)DrvSetPointerShape    },
    { INDEX_DrvMovePointer,        (PFN)DrvMovePointer        },
    { INDEX_DrvRealizeBrush,       (PFN)DrvRealizeBrush       },
    { INDEX_DrvDitherColor,        (PFN)DrvDitherColor        },
    { INDEX_DrvSaveScreenBits,     (PFN)DrvSaveScreenBits     },
    { INDEX_DrvSetPalette,         (PFN)DrvSetPalette         },
    { INDEX_DrvEscape,             (PFN)DrvEscape             },
    { INDEX_DrvOffset,             (PFN)DrvOffset             },
    { INDEX_DrvDisableDriver,      (PFN)DrvDisableDriver      },
#ifdef UNIEGA_NT5
    { INDEX_DrvAlphaBlend,         (PFN)DrvAlphaBlend         },
    { INDEX_DrvTransparentBlt,     (PFN)DrvTransparentBlt     },
    { INDEX_DrvGradientFill,       (PFN)DrvGradientFill       },
    { INDEX_DrvStretchBltROP,      (PFN)DrvStretchBltROP      },
    { INDEX_DrvPlgBlt,             (PFN)DrvPlgBlt             },
#endif
#ifdef UNIEGA_NT3
    { 9,                           (PFN)DrvGetResourceId      },    /* NT 3.x only */
#endif
#ifdef MDA_BITMAPS
    { INDEX_DrvCreateDeviceBitmap, (PFN)DrvCreateDeviceBitmap },
    { INDEX_DrvDeleteDeviceBitmap, (PFN)DrvDeleteDeviceBitmap },
#endif
};

/* Standard Windows 16-colour palette; the miniport maps it to EGA values. */
static const ULONG gaulPalette[16] = {
    0x000000, 0x000080, 0x008000, 0x008080,   /* black, dk red, dk green, dk yellow */
    0x800000, 0x800080, 0x808000, 0xC0C0C0,   /* dk blue, dk magenta, dk cyan, lt gray */
    0x808080, 0x0000FF, 0x00FF00, 0x00FFFF,   /* dk gray, red, green, yellow */
    0xFF0000, 0xFF00FF, 0xFFFF00, 0xFFFFFF    /* blue, magenta, cyan, white */
};
/* (values above are 0x00BBGGRR as PAL_INDEXED expects PALETTEENTRY order R,G,B,flags) */

/*
 * Standard hatch patterns (HS_HORIZONTAL .. HS_DIAGCROSS), 8x8 1bpp,
 * scanlines padded to 4 bytes. 0 bits are the hatch lines (foreground),
 * 1 bits the background. NT 3.x/4.0 GDI requires the driver to supply these.
 */
#ifndef UNIEGA_NT3
#define PATROW(b) (BYTE)(b), 0, 0, 0
static BYTE gaajPat[HS_DDI_MAX][32] = {
    { PATROW(0xFF), PATROW(0xFF), PATROW(0xFF), PATROW(0x00),
      PATROW(0xFF), PATROW(0xFF), PATROW(0xFF), PATROW(0xFF) },     /* horizontal */
    { PATROW(0xEF), PATROW(0xEF), PATROW(0xEF), PATROW(0xEF),
      PATROW(0xEF), PATROW(0xEF), PATROW(0xEF), PATROW(0xEF) },     /* vertical   */
    { PATROW(0x7F), PATROW(0xBF), PATROW(0xDF), PATROW(0xEF),
      PATROW(0xF7), PATROW(0xFB), PATROW(0xFD), PATROW(0xFE) },     /* fdiagonal  */
    { PATROW(0xFE), PATROW(0xFD), PATROW(0xFB), PATROW(0xF7),
      PATROW(0xEF), PATROW(0xDF), PATROW(0xBF), PATROW(0x7F) },     /* bdiagonal  */
    { PATROW(0xEF), PATROW(0xEF), PATROW(0xEF), PATROW(0x00),
      PATROW(0xEF), PATROW(0xEF), PATROW(0xEF), PATROW(0xEF) },     /* cross      */
    { PATROW(0x7E), PATROW(0xBD), PATROW(0xDB), PATROW(0xE7),
      PATROW(0xE7), PATROW(0xDB), PATROW(0xBD), PATROW(0x7E) }      /* diagcross  */
};
#endif

#ifdef UNIEGA_NT3
/*
 * NT 3.x: 1 bits are the hatch lines (as in the vga.dll of NT 3.1 and 3.51).
 * NT 3.5/3.51 ask for the first 6 patterns, NT 3.1 for all 19.
 */
static const BYTE gaajPat3[NUM_PATTERNS][8] = {
    { 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00 },     /* horizontal    */
    { 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08 },     /* vertical      */
    { 0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01 },     /* fdiagonal     */
    { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80 },     /* bdiagonal     */
    { 0x08, 0x08, 0x08, 0xFF, 0x08, 0x08, 0x08, 0x08 },     /* cross         */
    { 0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81 },     /* diagcross     */
    { 0xC0, 0x30, 0x0C, 0x03, 0xC0, 0x30, 0x0C, 0x03 },     /* fdiagonal1    */
    { 0x03, 0x0C, 0x30, 0xC0, 0x03, 0x0C, 0x30, 0xC0 },     /* bdiagonal1    */
    { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },     /* solid         */
    { 0xFF, 0x77, 0xFF, 0xDD, 0xFF, 0x77, 0xFF, 0xDD },     /* dense1 (most) */
    { 0xFF, 0x55, 0xFF, 0x55, 0xFF, 0x55, 0xFF, 0x55 },     /* dense2        */
    { 0xDD, 0x55, 0x77, 0xAA, 0xDD, 0x55, 0x77, 0xAA },     /* dense3        */
    { 0xAA, 0x55, 0xEE, 0x55, 0xAA, 0x55, 0xEE, 0x55 },     /* dense4        */
    { 0xAA, 0x55, 0xAA, 0x44, 0xAA, 0x55, 0xAA, 0x44 },     /* dense5        */
    { 0xAA, 0x11, 0xAA, 0x44, 0xAA, 0x11, 0xAA, 0x44 },     /* dense6        */
    { 0xAA, 0x00, 0xAA, 0x00, 0xAA, 0x00, 0xAA, 0x00 },     /* dense7        */
    { 0x88, 0x00, 0x22, 0x00, 0x88, 0x00, 0x22, 0x00 },     /* dense8 (least)*/
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },     /* no shade      */
    { 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55 }      /* halftone      */
};
#endif

static BOOL bInitPatterns(PPDEV ppdev, ULONG cPat, HSURF *phsurfPatterns)
{
    SIZEL sizl;
    ULONG i;
    PVOID pvBits;
#ifdef UNIEGA_NT3
    /* User-mode GDI keeps pointing at these bits, so they must stay around. */
    static BYTE aajBits[NUM_PATTERNS][32];
    ULONG y;
#endif

    sizl.cx = 8;
    sizl.cy = 8;
    for (i = 0; i < NUM_PATTERNS && i < cPat; i++) {
#ifdef UNIEGA_NT3
        for (y = 0; y < 8; y++)
            aajBits[i][y * 4] = gaajPat3[i][y];
        pvBits = aajBits[i];
#else
        pvBits = gaajPat[i];
#endif
        ppdev->ahbmPat[i] = EngCreateBitmap(sizl, 4, BMF_1BPP, BMF_TOPDOWN,
                                            pvBits);
        if (ppdev->ahbmPat[i] == NULL)
            return FALSE;
        phsurfPatterns[i] = (HSURF)ppdev->ahbmPat[i];
    }
    return TRUE;
}

static VOID vFreePatterns(PPDEV ppdev)
{
    ULONG i;
    for (i = 0; i < NUM_PATTERNS; i++) {
        if (ppdev->ahbmPat[i]) {
            EngDeleteSurface((HSURF)ppdev->ahbmPat[i]);
            ppdev->ahbmPat[i] = NULL;
        }
    }
}
#ifdef UNIEGA_NT3
/* EngDeviceIoControl for NT 3.x: same contract (0 = success, else error). */
DWORD Nt3DeviceIoControl(HANDLE h, DWORD code, PVOID pvIn, DWORD cbIn,
                         PVOID pvOut, DWORD cbOut, PDWORD pcbRet)
{
    DWORD cb = 0;
    if (DeviceIoControl(h, code, pvIn, cbIn, pvOut, cbOut, &cb, NULL)) {
        if (pcbRet) *pcbRet = cb;
        return 0;
    }
    if (pcbRet) *pcbRet = cb;
    cb = GetLastError();
    return cb ? cb : 1;
}
#endif

/* DDI version GDI reported in DrvEnableDriver (NT 4.0 = 0x20000). */
static ULONG gulEngineVersion = DDI_DRIVER_VERSION_NT4;

static VOID vSetFont(LOGFONTW *plf, LONG lHeight, LONG lWidth, LONG lWeight,
                     BYTE jClip, BYTE jQuality, BYTE jPitch, const WCHAR *pwszFace)
{
    ULONG i;
    vZero(plf, sizeof(*plf));
    plf->lfHeight         = lHeight;
    plf->lfWidth          = lWidth;
    plf->lfWeight         = lWeight;
    plf->lfCharSet        = ANSI_CHARSET;
    plf->lfOutPrecision   = OUT_DEFAULT_PRECIS;
    plf->lfClipPrecision  = jClip;
    plf->lfQuality        = jQuality;
    plf->lfPitchAndFamily = jPitch;
    for (i = 0; pwszFace[i] && i < LF_FACESIZE - 1; i++)
        plf->lfFaceName[i] = pwszFace[i];
}

#ifdef UNIEGA_NT3
/* vFillGdiInfo writes NT 3.x's fields through the WDK names at 0xFC-0x104. */
C_ASSERT(FIELD_OFFSET(GDIINFO, ulBltAlignment)   == 0xFC);
C_ASSERT(FIELD_OFFSET(GDIINFO, ulPanningHorzRes) == 0x100);
C_ASSERT(FIELD_OFFSET(GDIINFO, ulPanningVertRes) == 0x104);
#endif

static VOID vFillGdiInfo(GDIINFO *pgi)
{
    vZero(pgi, sizeof(*pgi));
#ifdef UNIEGA_NT3
    /* As the OS's own vga.dll: 0x1000 on NT 3.1, 0x3500 on NT 3.5/3.51. */
    pgi->ulVersion    = gulEngineVersion < 0x10002 ? 0x1000 : 0x3500;
#else
    pgi->ulVersion    = GDI_DRIVER_VERSION;     /* 0x4000 */
#endif
    pgi->ulTechnology = DT_RASDISPLAY;
#ifdef UNIDUAL
    pgi->ulHorzSize   = 640;                    /* mm, two monitors */
#else
    pgi->ulHorzSize   = 320;                    /* mm */
#endif
    pgi->ulVertSize   = 240;
    pgi->ulHorzRes    = SCR_CX;
    pgi->ulVertRes    = SCR_CY;
    /* Same as NT's own VGA driver: 4 bits per pixel, 1 plane. */
    pgi->cBitsPixel   = SHADOW_BPP;
    pgi->cPlanes      = 1;
    pgi->ulNumColors  = 16;
    pgi->flRaster     = 0;
    pgi->ulLogPixelsX = 96;
    pgi->ulLogPixelsY = 96;
#ifdef UNIEGA_NT3
    pgi->flTextCaps   = TC_RA_ABLE | TC_SCROLLBLT;  /* as NT 3.51's vga.dll */
#else
    pgi->flTextCaps   = TC_RA_ABLE;
#endif
    pgi->ulDACRed     = 8;
    pgi->ulDACGreen   = 8;
    pgi->ulDACBlue    = 8;
    pgi->ulAspectX    = 0x24;
    pgi->ulAspectY    = 0x24;
    pgi->ulAspectXY   = 0x33;
    pgi->xStyleStep   = 1;
    pgi->yStyleStep   = 1;
    pgi->denStyleStep = 3;
    pgi->ptlPhysOffset.x = 0;
    pgi->ptlPhysOffset.y = 0;
    pgi->szlPhysSize.cx  = SCR_CX;
    pgi->szlPhysSize.cy  = SCR_CY;
    pgi->ulNumPalReg  = 0;

    pgi->ciDevice.Red.x            = 6700;  pgi->ciDevice.Red.y     = 3300;
    pgi->ciDevice.Green.x          = 2100;  pgi->ciDevice.Green.y   = 7100;
    pgi->ciDevice.Blue.x           = 1400;  pgi->ciDevice.Blue.y    = 800;
    pgi->ciDevice.Cyan.x           = 1750;  pgi->ciDevice.Cyan.y    = 3950;
    pgi->ciDevice.Magenta.x        = 4050;  pgi->ciDevice.Magenta.y = 2050;
    pgi->ciDevice.Yellow.x         = 4400;  pgi->ciDevice.Yellow.y  = 5200;
    pgi->ciDevice.AlignmentWhite.x = 3127;  pgi->ciDevice.AlignmentWhite.y = 3290;
    pgi->ciDevice.RedGamma   = 20000;
    pgi->ciDevice.GreenGamma = 20000;
    pgi->ciDevice.BlueGamma  = 20000;

    pgi->ulDevicePelsDPI  = 0;
    pgi->ulPrimaryOrder   = PRIMARY_ORDER_CBA;
    pgi->ulHTPatternSize  = HT_PATSIZE_4x4_M;
#if SHADOW_BPP == 8
    pgi->ulHTOutputFormat = HT_FORMAT_8BPP;
#else
    pgi->ulHTOutputFormat = HT_FORMAT_4BPP_IRGB;
#endif
    pgi->flHTFlags        = HT_FLAG_ADDITIVE_PRIMS;
    pgi->ulVRefresh       = 60;
#ifdef UNIEGA_NT3
    /*
     * NT 3.x's GDIINFO ends (offsets 0xF8-0x104) with ulVRefresh,
     * ulDesktopHorzRes, ulDesktopVertRes, ulBltAlignment: NT 3.51's vga.dll
     * writes the resolution at 0xFC/0x100 and 8 at 0x104. USER sizes the
     * desktop from these, so with the WDK order (ulBltAlignment = 0 at 0xFC)
     * the desktop was 0 pixels wide and nothing was ever painted.
     */
    pgi->ulBltAlignment   = SCR_CX;             /* NT 3.x ulDesktopHorzRes */
    pgi->ulPanningHorzRes = SCR_CY;             /* NT 3.x ulDesktopVertRes */
    pgi->ulPanningVertRes = 8;                  /* NT 3.x ulBltAlignment   */
#else
    pgi->ulBltAlignment   = 0;
    pgi->ulPanningHorzRes = SCR_CX;
    pgi->ulPanningVertRes = SCR_CY;
#endif
}

/* ------------------------------------------------------------------------ */

BOOL APIENTRY DrvEnableDriver(ULONG iEngineVersion, ULONG cj,
                              DRVENABLEDATA *pded)
{
    gulEngineVersion = iEngineVersion;
    DBG_PRINT(("EnableDriver engine=%x", iEngineVersion));

    if (cj < sizeof(ULONG))
        return FALSE;
#ifdef UNIEGA_NT3
    /* Claim the engine's own DDI version: NT 3.x GDI rejects newer ones. */
    pded->iDriverVersion = iEngineVersion;
#elif defined(UNIEGA_NT5)
    pded->iDriverVersion = DDI_DRIVER_VERSION_NT5;
#else
    pded->iDriverVersion = DDI_DRIVER_VERSION_NT4;
#endif
    if (cj >= FIELD_OFFSET(DRVENABLEDATA, c) + sizeof(ULONG))
        pded->c = sizeof(gadrvfn) / sizeof(DRVFN);
    if (cj >= sizeof(DRVENABLEDATA))
        pded->pdrvfn = gadrvfn;

    vInitPlaneTables();
    return TRUE;
}

DHPDEV APIENTRY DrvEnablePDEV(DEVMODEW *pdm, LPWSTR pwszLogAddress,
                              ULONG cPat, HSURF *phsurfPatterns,
                              ULONG cjCaps, ULONG *pdevcaps,
                              ULONG cjDevInfo, DEVINFO *pdi,
                              HDEV hdev, LPWSTR pwszDeviceName,
                              HANDLE hDriver)
{
    PPDEV ppdev;
    GDIINFO gi;
    DEVINFO di;
    PALETTEENTRY ape[1 << SHADOW_BPP];
    ULONG i;

    UNREFERENCED_PARAMETER(pwszLogAddress);
    UNREFERENCED_PARAMETER(hdev);
    UNREFERENCED_PARAMETER(pwszDeviceName);

    ppdev = (PPDEV)EngAllocMem(FL_ZERO_MEMORY, sizeof(PDEV), ALLOC_TAG);
    if (ppdev == NULL)
        return NULL;
    ppdev->hDriver = hDriver;
    ppdev->ulMode  = 0;
    DBG_PRINT(("EnablePDEV ppdev=%x cjCaps=%d cjDevInfo=%d hdev=%x", (ULONG)ppdev, cjCaps, cjDevInfo, (ULONG)hdev));
    if (pdm != NULL) {
        DBG_PRINT(("pdm size=%d extra=%d fields=%x logpix=%d", pdm->dmSize, pdm->dmDriverExtra, pdm->dmFields, pdm->dmLogPixels));
        DBG_PRINT(("pdm bpp=%d w=%d h=%d freq=%d", pdm->dmBitsPerPel, pdm->dmPelsWidth, pdm->dmPelsHeight, pdm->dmDisplayFrequency));
        DBG_PRINT(("pdm specver=%x drvver=%x flags=%x", pdm->dmSpecVersion, pdm->dmDriverVersion, pdm->dmDisplayFlags));
    } else {
        DBG_PRINT(("pdm NULL"));
    }

    /*
     * Which desktop? 350 (UniCGA 200) lines means the plain one, anything else the
     * scrolling one. NT 4.0 knows the plain one as 640x481 (see DrvGetModes).
     */
    ppdev->cyDesk = PAN_CY;
#ifndef UNIMDA
    if (pdm != NULL && (pdm->dmPelsHeight == SCR_CY ||
#ifdef UNIEGA_NT3
                        0))
#else
                        (gulEngineVersion < DDI_DRIVER_VERSION_NT5 &&
                         pdm->dmPelsHeight == NT4_PLAIN_CY)))
#endif
        ppdev->cyDesk = SCR_CY;
    ppdev->yPan = (ppdev->cyDesk - SCR_CY) / 2;
#ifdef UNISEGA
    ppdev->cyView = SCR_CY;
#endif
#else
    bMdaPan(ppdev, SCR_CX / 2, PAN_CY / 2);
#endif

#ifdef UNI_HICOLOR
    ppdev->cBpp    = SHADOW_BPP;
    ppdev->iFormat = SHADOW_FORMAT;
    ppdev->lDelta  = SHADOW_DELTA;
    if (pdm != NULL &&
        (pdm->dmBitsPerPel == 16 || pdm->dmBitsPerPel == 32)) {
        ppdev->cBpp    = pdm->dmBitsPerPel;
        ppdev->iFormat = pdm->dmBitsPerPel == 16 ? BMF_16BPP : BMF_32BPP;
        ppdev->lDelta  = SCR_CX * (pdm->dmBitsPerPel / 8);
    }
#endif

    /*
     * Windows 2000 and later take the desktop size from this DEVMODE, not from
     * GDIINFO. If it names a mode we do not have (e.g. 800x600 written to the
     * registry by another program), drawing would run past our
     * surface and crash win32k. Fail instead: Windows then falls back to a
     * mode from DrvGetModes. NT 4.0 asks for the 640x480 alias on purpose.
     */
    if (pdm != NULL && gulEngineVersion >= DDI_DRIVER_VERSION_NT5 &&
        ((pdm->dmPelsWidth  != 0 && pdm->dmPelsWidth  != SCR_CX) ||
         (pdm->dmPelsHeight != 0 && pdm->dmPelsHeight != (DWORD)PDEV_CY(ppdev)) ||
         (pdm->dmBitsPerPel != 0 && pdm->dmBitsPerPel != PDEV_BPP(ppdev)))) {
        DBG_PRINT(("EnablePDEV: mode %dx%dx%d not supported", pdm->dmPelsWidth, pdm->dmPelsHeight, pdm->dmBitsPerPel));
        EngFreeMem(ppdev);
        return NULL;
    }

    /* 8bpp: every entry repeats the 16 colours, so any index shows correctly. */
    for (i = 0; i < (1 << SHADOW_BPP); i++) {
        ape[i].peRed   = (BYTE)(gaulPalette[i & 15]);
        ape[i].peGreen = (BYTE)(gaulPalette[i & 15] >> 8);
        ape[i].peBlue  = (BYTE)(gaulPalette[i & 15] >> 16);
        ape[i].peFlags = 0;
    }
#ifdef UNI_HICOLOR
    if (ppdev->cBpp == 16)
        ppdev->hpalDefault = EngCreatePalette(PAL_BITFIELDS, 0, NULL, 0xF800, 0x07E0, 0x001F);
    else if (ppdev->cBpp == 32)
        ppdev->hpalDefault = EngCreatePalette(PAL_BITFIELDS, 0, NULL, 0xFF0000, 0x00FF00, 0x0000FF);
    else
#endif
    ppdev->hpalDefault = EngCreatePalette(PAL_INDEXED, 1 << SHADOW_BPP, (ULONG *)ape, 0, 0, 0);
    if (ppdev->hpalDefault == NULL) {
        EngFreeMem(ppdev);
        return NULL;
    }

    if (phsurfPatterns != NULL && !bInitPatterns(ppdev, cPat, phsurfPatterns)) {
        vFreePatterns(ppdev);
        EngDeletePalette(ppdev->hpalDefault);
        EngFreeMem(ppdev);
        return NULL;
    }
    DBG_PRINT(("patterns cPat=%d", cPat));

    vFillGdiInfo(&gi);
#ifdef UNIEGA_NT3
    /*
     * As the Windows 3.x drivers: on a desktop of less than 480 lines, window
     * parts and fonts are smaller. The vertical density makes the fonts right.
     * NT 3.5 and 3.51 only ask the driver for window parts if the horizontal
     * density is not a common one, so that is 97 instead of 96.
     */
    if (bLoadResources(ppdev->cyDesk < 480)) {
        gi.ulLogPixelsX = 97;
        gi.ulLogPixelsY = ppdev->cyDesk < 300 ? 48 : 72;
    }
#endif
    gi.ulVertRes        = ppdev->cyDesk;        /* the desktop's height */
    gi.szlPhysSize.cy   = ppdev->cyDesk;
#ifdef UNIEGA_NT3
    gi.ulPanningHorzRes = ppdev->cyDesk;        /* NT 3.x ulDesktopVertRes */
#else
    gi.ulPanningVertRes = ppdev->cyDesk;
#endif
#ifdef UNI_HICOLOR
    if (PDEV_HICOLOR(ppdev)) {
        gi.cBitsPixel       = ppdev->cBpp;
        gi.ulNumColors      = (ULONG)-1;
        gi.ulHTOutputFormat = ppdev->cBpp == 16 ? HT_FORMAT_16BPP : HT_FORMAT_32BPP;
    }
#endif
    vCopy(pdevcaps, &gi, min(cjCaps, sizeof(gi)));

    vZero(&di, sizeof(di));
    di.flGraphicsCaps = GCAPS_OPAQUERECT;
    vSetFont(&di.lfDefaultFont, 16, 7, 700, CLIP_DEFAULT_PRECIS,
             DEFAULT_QUALITY, VARIABLE_PITCH | FF_DONTCARE, L"System");
    vSetFont(&di.lfAnsiVarFont, 12, 9, 400, CLIP_STROKE_PRECIS,
             PROOF_QUALITY, VARIABLE_PITCH | FF_DONTCARE, L"MS Sans Serif");
    vSetFont(&di.lfAnsiFixFont, 12, 9, 400, CLIP_STROKE_PRECIS,
             PROOF_QUALITY, FIXED_PITCH | FF_DONTCARE, L"Courier");
    di.cFonts        = 0;
    di.iDitherFormat = SHADOW_FORMAT;
    di.cxDither      = 8;
    di.cyDither      = 8;
    di.hpalDefault   = ppdev->hpalDefault;
#ifdef UNI_HICOLOR
    if (PDEV_HICOLOR(ppdev)) {
        di.iDitherFormat = ppdev->iFormat;
        di.cxDither = di.cyDither = 0;          /* we dither, not GDI */
        di.flGraphicsCaps2 = GCAPS2_ALPHACURSOR;    /* 2000 and later, see pointer.c */
    }
#endif
#ifdef UNIEGA_NT3
    {
        /*
         * NT 3.x DEVINFO declares cxDither/cyDither as USHORTs (NT 3.51's
         * vga.dll stores them as one ULONG 0x00080008; GDI passes 296 bytes,
         * not 300). Lay the tail out that way, or GDI reads cyDither = 0 and
         * a bogus hpalDefault, and draws nothing.
         */
        struct {
            FLONG    flGraphicsCaps;
            LOGFONTW lfDefaultFont, lfAnsiVarFont, lfAnsiFixFont;
            ULONG    cFonts, iDitherFormat;
            USHORT   cxDither, cyDither;
            HPALETTE hpalDefault;
        } di3;
        di3.flGraphicsCaps = di.flGraphicsCaps;
        di3.lfDefaultFont  = di.lfDefaultFont;
        di3.lfAnsiVarFont  = di.lfAnsiVarFont;
        di3.lfAnsiFixFont  = di.lfAnsiFixFont;
        di3.cFonts         = di.cFonts;
        di3.iDitherFormat  = di.iDitherFormat;
        di3.cxDither       = (USHORT)di.cxDither;
        di3.cyDither       = (USHORT)di.cyDither;
        di3.hpalDefault    = di.hpalDefault;
        vCopy(pdi, &di3, min(cjDevInfo, sizeof(di3)));
    }
#else
    vCopy(pdi, &di, min(cjDevInfo, sizeof(di)));
#endif

    return (DHPDEV)ppdev;
}

VOID APIENTRY DrvCompletePDEV(DHPDEV dhpdev, HDEV hdev)
{
    ((PPDEV)dhpdev)->hdevEng = hdev;
    DBG_PRINT(("CompletePDEV ppdev=%x hdev=%x", (ULONG)dhpdev, (ULONG)hdev));
}

VOID APIENTRY DrvDisablePDEV(DHPDEV dhpdev)
{
    PPDEV ppdev = (PPDEV)dhpdev;
    DBG_PRINT(("DisablePDEV ppdev=%x", (ULONG)ppdev));
    vFreePatterns(ppdev);
    if (ppdev->hpalDefault)
        EngDeletePalette(ppdev->hpalDefault);
    EngFreeMem(ppdev);
}

BOOL bSetMode(PPDEV ppdev)
{
    VIDEO_MODE vm;
    ULONG cbRet;
#if !defined(UNI_MONO) && !defined(UNIEGA_NT3) && !defined(UNIEGA_NT5)
    VIDEO_NUM_MODES vnm;

    /* On a real EGA the miniport lists text modes for full screens before ours. */
    if (EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_QUERY_NUM_AVAIL_MODES,
                           NULL, 0, &vnm, sizeof(vnm), &cbRet) == 0 && vnm.NumModes)
        ppdev->ulMode = vnm.NumModes - 1;
#endif

    vm.RequestedMode = ppdev->ulMode;
    if (EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_SET_CURRENT_MODE,
                           &vm, sizeof(vm), NULL, 0, &cbRet) != 0)
        return FALSE;
#if defined(UNI_HICOLOR) && !defined(UNI_MONO)
    if (PDEV_HICOLOR(ppdev))
        vSetHiPalette(ppdev);   /* setting the mode loads the standard one */
#endif
    return TRUE;
}

HSURF APIENTRY DrvEnableSurface(DHPDEV dhpdev)
{
    PPDEV ppdev = (PPDEV)dhpdev;
    VIDEO_MEMORY vmIn;
    VIDEO_MEMORY_INFORMATION vmi;
    ULONG cbRet;
    SIZEL sizl;
    HBITMAP hbm;
    HSURF hsurf;

    if (!bSetMode(ppdev))
        return NULL;

    vmIn.RequestedVirtualAddress = NULL;
    if (EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_MAP_VIDEO_MEMORY,
                           &vmIn, sizeof(vmIn), &vmi, sizeof(vmi), &cbRet) != 0)
        return NULL;
    ppdev->pjScreen = (PBYTE)vmi.FrameBufferBase;

#ifdef UNISEGA
    /* 640x480, or 350 lines of it if this EGA has no clock for more. */
    {
        VIDEO_MODE_INFORMATION mi;
        vZero(&mi, sizeof(mi));
        if (EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_QUERY_CURRENT_MODE,
                               NULL, 0, &mi, sizeof(mi), &cbRet) == 0 &&
            mi.VisScreenHeight != 0 && mi.VisScreenHeight < SCR_CY) {
            ppdev->cyView = mi.VisScreenHeight;
            ppdev->yPan   = (ppdev->cyDesk - ppdev->cyView) / 2;
            ppdev->bHwPan = mi.VideoMemoryBitmapHeight >= (ULONG)ppdev->cyDesk;
        }
        DBG_PRINT(("lines on the screen=%d", ppdev->cyView));
    }
#elif !defined(UNI_MONO)
    /* Can the card hold the whole desktop (not with 128K) and scroll by itself? */
    if (ppdev->cyDesk > SCR_CY) {
        VIDEO_MODE_INFORMATION mi;
        vZero(&mi, sizeof(mi));
        ppdev->bHwPan = EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_QUERY_CURRENT_MODE,
                                           NULL, 0, &mi, sizeof(mi), &cbRet) == 0 &&
                        mi.VideoMemoryBitmapHeight >= (ULONG)ppdev->cyDesk;
        DBG_PRINT(("hardware scrolling=%d", (LONG)ppdev->bHwPan));
    }
#endif

#ifdef UNIHERC
    {
        VIDEO_MODE_INFORMATION mi;
        vZero(&mi, sizeof(mi));
        /* The miniport gives the number of memory banks here. */
        if (EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_QUERY_CURRENT_MODE,
                               NULL, 0, &mi, sizeof(mi), &cbRet) == 0)
            ppdev->bLinear = mi.NumberOfPlanes == 1;
    }
#endif
#ifdef UNI_4COLOR
    {
        VIDEO_MODE_INFORMATION mi;
        vZero(&mi, sizeof(mi));
        if (EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_QUERY_CURRENT_MODE,
                               NULL, 0, &mi, sizeof(mi), &cbRet) == 0)
            ppdev->bPlanar = mi.NumberOfPlanes == 2;
    }
#endif

    ppdev->pjShadow = (PBYTE)EngAllocMem(FL_ZERO_MEMORY,
                                         PDEV_DELTA(ppdev) * PDEV_CY(ppdev), ALLOC_TAG);
    if (ppdev->pjShadow == NULL)
        goto fail_unmap;
#if defined(UNI_HICOLOR) && !defined(UNI_MONO)
    if (PDEV_HICOLOR(ppdev) && !bInitHiColor(ppdev))
        goto fail_free;
#endif

    sizl.cx = SCR_CX;
    sizl.cy = PDEV_CY(ppdev);
    /* The shadow: an engine bitmap the hooks draw on (not seen by GDI as the screen). */
    hbm = EngCreateBitmap(sizl, PDEV_DELTA(ppdev), PDEV_FORMAT(ppdev), BMF_TOPDOWN,
                          ppdev->pjShadow);
    if (hbm == NULL)
        goto fail_free;
    if (!EngAssociateSurface((HSURF)hbm, ppdev->hdevEng, 0) ||
        (ppdev->psoShadow = EngLockSurface((HSURF)hbm)) == NULL) {
        EngDeleteSurface((HSURF)hbm);
        goto fail_free;
    }
    ppdev->hbmShadow = hbm;

    /* The screen: a device-managed surface, so every drawing call comes to us. */
    hsurf = EngCreateDeviceSurface((DHSURF)ppdev, sizl, PDEV_FORMAT(ppdev));
    if (hsurf == NULL)
        goto fail_shadow;
    if (!EngAssociateSurface(hsurf, ppdev->hdevEng, HOOKS_FLAGS)) {
        EngDeleteSurface(hsurf);
        goto fail_shadow;
    }

    ppdev->hsurfEng = hsurf;
    ppdev->bEnabled = TRUE;
    DBG_PRINT(("EnableSurface ppdev=%x hsurf=%x shadow=%x screen=%x", (ULONG)ppdev, (ULONG)hsurf, (ULONG)hbm, (ULONG)ppdev->pjScreen));
    vUpdateAll(ppdev);
#ifndef UNI_MONO
    vSetView(ppdev);
#endif
    return ppdev->hsurfEng;

fail_shadow:
    EngUnlockSurface(ppdev->psoShadow);
    ppdev->psoShadow = NULL;
    EngDeleteSurface((HSURF)ppdev->hbmShadow);
    ppdev->hbmShadow = NULL;
fail_free:
#if defined(UNI_HICOLOR) && !defined(UNI_MONO)
    if (ppdev->pjDither) {
        EngFreeMem(ppdev->pjDither);
        ppdev->pjDither = NULL;
    }
    if (ppdev->pusIndex) {
        EngFreeMem(ppdev->pusIndex);
        ppdev->pusIndex = NULL;
    }
#endif
    EngFreeMem(ppdev->pjShadow);
    ppdev->pjShadow = NULL;
fail_unmap:
    vmIn.RequestedVirtualAddress = ppdev->pjScreen;
    EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_UNMAP_VIDEO_MEMORY,
                       &vmIn, sizeof(vmIn), NULL, 0, &cbRet);
    ppdev->pjScreen = NULL;
    return NULL;
}

VOID APIENTRY DrvDisableSurface(DHPDEV dhpdev)
{
    PPDEV ppdev = (PPDEV)dhpdev;
    VIDEO_MEMORY vmIn;
    ULONG cbRet;

    DBG_PRINT(("DisableSurface ppdev=%x", (ULONG)ppdev));
    ppdev->bEnabled = FALSE;
    if (ppdev->hsurfEng) {
        EngDeleteSurface(ppdev->hsurfEng);
        ppdev->hsurfEng = NULL;
    }
    if (ppdev->psoShadow) {
        EngUnlockSurface(ppdev->psoShadow);
        ppdev->psoShadow = NULL;
    }
    if (ppdev->hbmShadow) {
        EngDeleteSurface((HSURF)ppdev->hbmShadow);
        ppdev->hbmShadow = NULL;
    }
    if (ppdev->pjShadow) {
        EngFreeMem(ppdev->pjShadow);
        ppdev->pjShadow = NULL;
    }
#if defined(UNI_HICOLOR) && !defined(UNI_MONO)
    if (ppdev->pjDither) {
        EngFreeMem(ppdev->pjDither);
        ppdev->pjDither = NULL;
    }
    if (ppdev->pusIndex) {
        EngFreeMem(ppdev->pusIndex);
        ppdev->pusIndex = NULL;
    }
#endif
    if (ppdev->pjScreen) {
        vmIn.RequestedVirtualAddress = ppdev->pjScreen;
        EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_UNMAP_VIDEO_MEMORY,
                           &vmIn, sizeof(vmIn), NULL, 0, &cbRet);
        ppdev->pjScreen = NULL;
    }
}

BOOL APIENTRY DrvAssertMode(DHPDEV dhpdev, BOOL bEnable)
{
    PPDEV ppdev = (PPDEV)dhpdev;
    ULONG cbRet;

    DBG_PRINT(("AssertMode ppdev=%x enable=%d", (ULONG)ppdev, (LONG)bEnable));
    if (bEnable) {
        if (!bSetMode(ppdev))
            return FALSE;
        ppdev->bEnabled = TRUE;
        vUpdateAll(ppdev);          /* repaint from the shadow */
#ifndef UNI_MONO
        vSetView(ppdev);
#endif
    } else {
        ppdev->bEnabled = FALSE;
        EngDeviceIoControl(ppdev->hDriver, IOCTL_VIDEO_RESET_DEVICE,
                           NULL, 0, NULL, 0, &cbRet);
    }
    return TRUE;
}

ULONG APIENTRY DrvGetModes(HANDLE hDriver, ULONG cjSize, DEVMODEW *pdm)
{
#ifdef UNIEGA_NT3
    /* NT 3.x: DEVMODEW ends at dmDisplayFrequency (no ICM fields yet). */
    const ULONG cbDevmode = FIELD_OFFSET(DEVMODEW, dmICMMethod);
#else
    /* NT 4.0 knows DEVMODEW only up to the Windows 2000 panning fields. */
    const ULONG cbDevmode = (gulEngineVersion < DDI_DRIVER_VERSION_NT5)
                            ? FIELD_OFFSET(DEVMODEW, dmPanningWidth)
                            : sizeof(DEVMODEW);
#endif
    VIDEO_NUM_MODES vnm;
    ULONG cbRet, i, cModes = NUM_DESKTOPS;

#ifdef UNI_HICOLOR
    cModes *= 3;            /* 4, 16 and 32 bits per pixel */
#endif

    DBG_PRINT(("GetModes cjSize=%d pdm=%x", cjSize, (ULONG)pdm));
    if (EngDeviceIoControl(hDriver, IOCTL_VIDEO_QUERY_NUM_AVAIL_MODES,
                           NULL, 0, &vnm, sizeof(vnm), &cbRet) != 0 ||
        vnm.NumModes == 0)
        return 0;

    if (pdm == NULL)
        return cbDevmode * cModes;
    if (cjSize < cbDevmode * cModes)
        return 0;

    vZero(pdm, cbDevmode);
    for (i = 0; DEVICE_NAME[i] && i < CCHDEVICENAME - 1; i++)
        pdm->dmDeviceName[i] = DEVICE_NAME[i];
    pdm->dmSpecVersion      = DM_SPECVERSION;
    pdm->dmDriverVersion    = DM_SPECVERSION;
    pdm->dmSize             = (WORD)cbDevmode;
    pdm->dmDriverExtra      = 0;
    pdm->dmBitsPerPel       = SHADOW_BPP;
    pdm->dmPelsWidth        = SCR_CX;
    pdm->dmPelsHeight       = SCR_CY;
    /*
     * NT 4.0's Display applet (desk.cpl) rejects any mode under 640x480 and
     * then reports "Invalid Display Settings" at every logon. On NT 4.0 the
     * mode list therefore names this mode 640x480; the surface itself (from
     * GDIINFO) stays 640x350, so programs still see the real screen size.
     */
#ifndef UNIEGA_NT3      /* NT 3.x: report the real size (see oemsetup.inf) */
    if (gulEngineVersion < DDI_DRIVER_VERSION_NT5 && pdm->dmPelsHeight < 480)
        pdm->dmPelsHeight = 480;
#endif
    pdm->dmDisplayFrequency = 60;
    pdm->dmDisplayFlags     = 0;
    pdm->dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT |
                    DM_DISPLAYFREQUENCY | DM_DISPLAYFLAGS;
#if NUM_DESKTOPS == 1
    pdm->dmPelsHeight = PAN_CY;
#else
    {
        /*
         * The entry above is the plain desktop; add the scrolling one in
         * front of it. NT 4.0's applet hides modes under 640x480, so there
         * the plain desktop is listed as 640x481. (Two refresh rates do not work:
         * the applet lists only one of them for a 16-colour mode.)
         */
        DEVMODEW *pdm2 = (DEVMODEW *)((BYTE *)pdm + cbDevmode);
        vCopy(pdm2, pdm, cbDevmode);
        pdm->dmPelsHeight = PAN_CY;
#ifndef UNIEGA_NT3
        if (gulEngineVersion < DDI_DRIVER_VERSION_NT5)
            pdm2->dmPelsHeight = NT4_PLAIN_CY;
#endif
    }
#endif
#ifdef UNI_HICOLOR
    for (i = NUM_DESKTOPS; i < cModes; i++) {
        DEVMODEW *pdmNew = (DEVMODEW *)((BYTE *)pdm + i * cbDevmode);
        vCopy(pdmNew, (BYTE *)pdm + (i % NUM_DESKTOPS) * cbDevmode, cbDevmode);
        pdmNew->dmBitsPerPel = i < 2 * NUM_DESKTOPS ? 16 : 32;
    }
#endif
    return cbDevmode * cModes;
}
