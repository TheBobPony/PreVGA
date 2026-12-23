/*
 * UniEGA display driver - shared definitions.
 *
 * Design: GDI draws into an engine-managed 4bpp shadow bitmap (the primary
 * surface, hooked). After each hooked call we copy the touched rectangle from
 * the shadow to the four EGA planes. EGA registers are write-only, so we never
 * read video memory: the shadow is the only copy of the picture.
 *
 * With UNICGA defined the same source builds UniCGA (unicga.dll, 640x200
 * black and white): only the screen size, the names and the copy step
 * (screencga.c instead of screen.c) differ.
 */

#include <stddef.h>
#include <stdarg.h>
#include <windef.h>
#include <wingdi.h>
#include <winddi.h>
#include <devioctl.h>
#include <ntddvdeo.h>

/*
 * Also: UNIHERC = UniHerc, 720x348 black and white (copy step screencga.c too),
 * UNIMDA = UniMDA, 80x25 text (screenmda.c), UNIPCP = UniPCP and UNITGA = UniTGA,
 * 640x200 in four colours (screen4c.c). UNI_MONO: any of these, where the driver
 * has fixed colours and copies the desktop itself when it scrolls.
 *
 * UNISEGA = UniSEGA, 640x480 in 16 colours, otherwise like UniEGA.
 *
 * UNIDUAL = UniDual, two cards and monitors with one wide desktop: the left 640
 * columns are UniEGA's screen (screen.c), the 720 right of them a Hercules
 * card's (screencga.c). 16 colours only.
 */
#if defined(UNIPCP) || defined(UNITGA)
#define UNI_4COLOR
#endif
#if defined(UNICGA) || defined(UNIHERC) || defined(UNIMDA) || defined(UNI_4COLOR)
#define UNI_MONO
#endif

#ifdef UNIHERC
#define SCR_CX          720
#elif defined(UNIDUAL)
#define SCR_CX          (EGA_CX + HERC_CX)
#else
#define SCR_CX          640
#endif
#if defined(UNIHERC)
#define SCR_CY          348
#elif defined(UNIMDA)                       /* one letter = 6x13 pixels     */
#define CELL_CX         6
#define CELL_CY         13
#define MDA_COLS        80
#define MDA_ROWS        25
#define SCR_CY          (MDA_ROWS * CELL_CY)
#define GRID_CX         ((SCR_CX + CELL_CX - 1) / CELL_CX)  /* cells of the desktop */
#define GRID_CY         ((PAN_CY + CELL_CY - 1) / CELL_CY)
#elif defined(UNICGA) || defined(UNI_4COLOR)  /* 640x200 */
#define SCR_CY          200                 /* lines the hardware shows     */
#elif defined(UNIEGA_TEST480) || defined(UNISEGA)
#define SCR_CY          480
#else
#define SCR_CY          350
#endif
#define PAN_CY          480                 /* height of the scrolling desktop */
#define EGA_PLANE_DELTA 80                  /* bytes per plane scanline   */
#define EGA_CX          640                 /* UniDual: columns on the EGA  */
#define HERC_CX         720                 /* and on the Hercules card     */
#define HERC_CY         348                 /* two lines less than the EGA  */
#define HERC_OFFSET     0x10000             /* its memory in pjScreen       */
#ifdef UNIEGA_SHADOW8
#define SHADOW_BPP      8                   /* 8bpp shadow, low 4 bits used */
#define SHADOW_FORMAT   BMF_8BPP
#define SHADOW_DELTA    SCR_CX
#else
#define SHADOW_BPP      4                   /* 4bpp packed shadow          */
#define SHADOW_FORMAT   BMF_4BPP
#define SHADOW_DELTA    (SCR_CX / 2)
#endif

#define ALLOC_TAG       'agEU'

/* 16 and 32 bits per pixel, dithered (dither.c): NT 4.0 and later. */
#if !defined(UNIEGA_NT3) && !defined(UNIDUAL)
#define UNI_HICOLOR
#endif

#ifdef UNIEGA_NT3
/*
 * NT 3.x: the display driver is a user-mode DLL inside CSRSS. GDI (winsrv.dll)
 * has no EngAllocMem/EngFreeMem/EngDeviceIoControl/EngLineTo; NT 3.x drivers
 * use kernel32 for memory and for talking to the miniport.
 */
DECLSPEC_IMPORT HLOCAL WINAPI LocalAlloc(UINT uFlags, SIZE_T uBytes);
DECLSPEC_IMPORT HLOCAL WINAPI LocalFree(HLOCAL hMem);
DECLSPEC_IMPORT BOOL   WINAPI DeviceIoControl(HANDLE hDevice, DWORD dwIoControlCode,
                                              PVOID pvIn, DWORD cbIn, PVOID pvOut,
                                              DWORD cbOut, PDWORD pcbReturned,
                                              PVOID pOverlapped);
DECLSPEC_IMPORT DWORD  WINAPI GetLastError(VOID);
DECLSPEC_IMPORT BOOL   WINAPI VirtualProtect(PVOID pv, SIZE_T cb, DWORD flNew, PDWORD pflOld);

#define NT3_LMEM_ZEROINIT 0x0040
#define EngAllocMem(fl, cb, tag) \
    ((PVOID)LocalAlloc(((fl) & FL_ZERO_MEMORY) ? NT3_LMEM_ZEROINIT : 0, (cb)))
#define EngFreeMem(pv)          ((VOID)LocalFree((HLOCAL)(pv)))
#define EngDeviceIoControl      Nt3DeviceIoControl
DWORD Nt3DeviceIoControl(HANDLE h, DWORD code, PVOID pvIn, DWORD cbIn,
                         PVOID pvOut, DWORD cbOut, PDWORD pcbRet);
#endif

/* Hatch patterns GDI can ask for: 19 on NT 3.1, 6 (HS_DDI_MAX) later. */
#ifdef UNIEGA_NT3
#define NUM_PATTERNS 19
#else
#define NUM_PATTERNS HS_DDI_MAX
#endif

/*
 * Desktop height. There are two desktops: the plain one, 640x350 (UniCGA
 * 640x200), all of it visible, and 640x480, of which the screen shows the part
 * around the mouse pointer.
 */
#define PDEV_CY(ppdev)  ((ppdev)->cyDesk)
/* Lines on the screen. UniSEGA learns it from the miniport: 480, or 350 on an
 * EGA that cannot do more. */
#ifdef UNISEGA
#define VIEW_CY(ppdev)  ((ppdev)->cyView)
#else
#define VIEW_CY(ppdev)  SCR_CY
#endif
#define PTR_MAX         64                  /* largest pointer we draw      */

/*
 * Colour depth of the desktop. On NT 4.0 and later it can also be 16 or 32
 * bits per pixel: the shadow then holds true colour and dither.c turns it into
 * what the card can show. NT 3.x knows only the 4bpp shadow.
 */
#ifdef UNI_HICOLOR
#define PDEV_FORMAT(ppdev)  ((ppdev)->iFormat)
#define PDEV_DELTA(ppdev)   ((ppdev)->lDelta)
#define PDEV_BPP(ppdev)     ((ppdev)->cBpp)
#define PDEV_HICOLOR(ppdev) ((ppdev)->cBpp > SHADOW_BPP)
#else
#define PDEV_BPP(ppdev)     SHADOW_BPP
#define PDEV_FORMAT(ppdev)  SHADOW_FORMAT
#define PDEV_DELTA(ppdev)   SHADOW_DELTA
#endif

/*
 * A colour as dither levels, 0 (off) to 64 (on). UniPCP and UniTGA keep two of
 * them: cyan in the low byte and red in the high one.
 */
#ifdef UNI_4COLOR
typedef USHORT LEVEL;
#define LEVEL_WHITE  0x4040
#else
typedef BYTE LEVEL;
#define LEVEL_WHITE  64
#endif

#ifdef UNIMDA
typedef struct _MDACELL {
    ULONG       ulNow;          /* checksum of the cell's pixels         */
    ULONG       ulText;         /* the same when ch was put there        */
    BYTE        ch;             /* its text, code page 437               */
    BYTE        jAttr;          /* and attribute                         */
    BYTE        bValid;         /* ch is what the pixels show            */
    BYTE        bLoose;         /* ch stands beside its own pixels       */
    SHORT       yText;          /* desktop line in the middle of ch      */
    BYTE        ajOld[4];       /* earlier texts, to come back when what */
    BYTE        ajOldAttr[4];   /* covered them (a menu) goes away       */
    ULONG       aulOld[4];
} MDACELL;

/* A character that was drawn, and where. */
#define GLYPH_START  1          /* first of a string        */
#define GLYPH_SYMBOL 2          /* from a font like Marlett */
typedef struct _MDAGLYPH {
    SHORT       x, xNext;       /* it, and the next one     */
    SHORT       yTop, yBottom;  /* of the string            */
    BYTE        ch, fl;
} MDAGLYPH;

/*
 * Windows 2000 and later draw menus, title bars and more in a bitmap first and
 * then copy that to the screen. So UniMDA supplies the bitmaps for it, to learn
 * the text in them: the drawing itself is done by GDI on psoShadow.
 */
#ifdef UNIEGA_NT5
#define MDA_BITMAPS
#define MDA_BITMAP_GLYPHS 600
typedef struct _DSURF {
    SURFOBJ    *psoShadow;
    HBITMAP     hbmShadow;
    ULONG       cGlyphs;
    MDAGLYPH   *pGlyphs;        /* MDA_BITMAP_GLYPHS of them, or NULL    */
} DSURF;
#endif
#endif

typedef struct _PDEV {
    HANDLE      hDriver;        /* miniport handle                       */
    HDEV        hdevEng;
    HSURF       hsurfEng;       /* screen: device-managed surface        */
    HBITMAP     hbmShadow;      /* shadow engine bitmap                  */
    SURFOBJ    *psoShadow;      /* locked shadow, what the hooks draw on */
    HPALETTE    hpalDefault;
    HBITMAP     ahbmPat[NUM_PATTERNS]; /* standard hatch patterns          */
    PBYTE       pjScreen;       /* mapped video memory                   */
    PBYTE       pjShadow;       /* 4bpp packed, top-down                 */
    ULONG       ulMode;
    BOOL        bEnabled;       /* FALSE while switched away             */
#ifdef UNI_HICOLOR
    ULONG       cBpp;           /* desktop depth: 4, 16 or 32            */
    ULONG       iFormat;        /* BMF_xxx of the shadow                 */
    LONG        lDelta;         /* bytes per shadow scanline             */
    PBYTE       pjDither;       /* UniEGA, 16/32bpp: dithered 4bpp copy  */
    USHORT     *pusIndex;       /* and the pattern of each 5:5:5 colour  */
#endif
    BOOL        bHwPan;         /* UniEGA: video memory holds the whole  */
                                /* desktop and the card does the scrolling */
    LONG        cyDesk;         /* desktop height: SCR_CY or PAN_CY      */
    LONG        yPan;           /* desktop line at the top of the screen */
    BOOL        bPtr;           /* pointer visible                       */
    LONG        xPtr, yPtr;     /* its hot spot, in desktop coordinates  */
    LONG        xHot, yHot, cxPtr, cyPtr;
    BYTE        aajAnd[PTR_MAX][PTR_MAX];   /* 1 = keep the screen pixel */
    LEVEL       aajXor[PTR_MAX][PTR_MAX];   /* colour XORed on top       */
#ifdef UNIHERC
    BOOL        bLinear;        /* VGA: scanlines in order, not in banks */
#endif
#ifdef UNI_4COLOR
    BOOL        bPlanar;        /* EGA or VGA: planes, not the card's layout */
#endif
#ifdef UNISEGA
    LONG        cyView;         /* lines on the screen                   */
#endif
#ifdef UNIMDA
    LONG        xPan;           /* desktop column at the left edge       */
    MDAGLYPH    aGlyph[200];    /* the string being drawn                */
    MDACELL     aCell[GRID_CY][GRID_CX];
#endif
} PDEV, *PPDEV;

/* debug.c */
#ifdef UNIEGA_VBOXLOG
VOID vDbg(const CHAR *pszFmt, ...);
#define DBG_PRINT(args) vDbg args
#else
#define DBG_PRINT(args)
#endif

/* What GDI calls us for on our surfaces. */
#ifdef UNIEGA_NT5     /* Windows 2000 and later */
#define HOOKS_NT5   (HOOK_ALPHABLEND | HOOK_TRANSPARENTBLT | HOOK_GRADIENTFILL | \
                     HOOK_STRETCHBLTROP | HOOK_PLGBLT)
#else
#define HOOKS_NT5   0
#endif

#ifdef UNIEGA_NT3       /* no DrvLineTo on NT 3.x: GDI must not be told to call it */
#define HOOKS_FLAGS (HOOK_BITBLT | HOOK_COPYBITS | HOOK_TEXTOUT |           \
                     HOOK_STROKEPATH | HOOK_FILLPATH | HOOK_STROKEANDFILLPATH | \
                     HOOK_PAINT | HOOK_STRETCHBLT)
#else
#define HOOKS_FLAGS (HOOK_BITBLT | HOOK_COPYBITS | HOOK_TEXTOUT |           \
                     HOOK_STROKEPATH | HOOK_FILLPATH | HOOK_STROKEANDFILLPATH | \
                     HOOK_PAINT | HOOK_STRETCHBLT | HOOK_LINETO | HOOKS_NT5)
#endif

/* enable.c */
BOOL bSetMode(PPDEV ppdev);

/* screen.c */
VOID vInitPlaneTables(VOID);
VOID vUpdateRect(PPDEV ppdev, RECTL *prcl);
VOID vUpdateAll(PPDEV ppdev);
#ifndef UNI_MONO
VOID vSetView(PPDEV ppdev);
#endif

/* screencga.c: the Hercules part of UniDual's desktop */
#ifdef UNIDUAL
VOID vInitMonoTables(VOID);
VOID vUpdateMono(PPDEV ppdev, RECTL *prcl);
#endif

/* screenmda.c */
#ifdef UNIMDA
BOOL bMdaPan(PPDEV ppdev, LONG x, LONG y);
VOID vMdaText(PPDEV ppdev, STROBJ *pstro, FONTOBJ *pfo, CLIPOBJ *pco, RECTL *prcl);
VOID vMdaMoveText(PPDEV ppdev, RECTL *prcl, POINTL *pptlSrc, RECTL *prclClip);
#ifdef MDA_BITMAPS
VOID vMdaBitmapText(DSURF *pds, STROBJ *pstro, FONTOBJ *pfo, RECTL *prclClip);
VOID vMdaBitmapForget(DSURF *pds, const RECTL *prcl);
VOID vMdaBitmapToBitmap(DSURF *pdsDst, DSURF *pdsSrc, const RECTL *prcl, LONG dx, LONG dy);
VOID vMdaBitmapToScreen(PPDEV ppdev, DSURF *pds, CLIPOBJ *pco, const RECTL *prcl,
                        LONG dx, LONG dy);
HBITMAP APIENTRY DrvCreateDeviceBitmap(DHPDEV, SIZEL, ULONG);
VOID APIENTRY DrvDeleteDeviceBitmap(DHSURF);
#endif
#endif

/* pointer.c */
VOID vOverlayPointer(PPDEV ppdev, BYTE *pj, LONG x0, LONG x1, LONG y);

/* dither.c */
#ifdef UNI_HICOLOR
#ifdef UNI_MONO
VOID vHiLevels(ULONG cBpp, const BYTE *pj, LEVEL *pjLevel, LONG x0, LONG x1);
#else
VOID vSetHiPalette(PPDEV ppdev);
BOOL bInitHiColor(PPDEV ppdev);
VOID vHiPixels(PPDEV ppdev, ULONG cBpp, const BYTE *pj, BYTE *pjIdx, LONG cx, LONG y);
VOID vDitherRect(PPDEV ppdev, LONG x0, LONG x1, LONG y0, LONG y1);
#endif
#endif

#ifdef UNIEGA_NT3
/* res3.c: the resources for this desktop; TRUE if they are the small ones. */
BOOL bLoadResources(BOOL bSmall);
ULONG APIENTRY DrvGetResourceId(ULONG iResId, ULONG iResType);
#endif

/* draw.c */
BOOL APIENTRY DrvBitBlt(SURFOBJ*, SURFOBJ*, SURFOBJ*, CLIPOBJ*, XLATEOBJ*,
                        RECTL*, POINTL*, POINTL*, BRUSHOBJ*, POINTL*, ROP4);
BOOL APIENTRY DrvCopyBits(SURFOBJ*, SURFOBJ*, CLIPOBJ*, XLATEOBJ*, RECTL*, POINTL*);
BOOL APIENTRY DrvTextOut(SURFOBJ*, STROBJ*, FONTOBJ*, CLIPOBJ*, RECTL*, RECTL*,
                         BRUSHOBJ*, BRUSHOBJ*, POINTL*, MIX);
BOOL APIENTRY DrvStrokePath(SURFOBJ*, PATHOBJ*, CLIPOBJ*, XFORMOBJ*, BRUSHOBJ*,
                            POINTL*, LINEATTRS*, MIX);
BOOL APIENTRY DrvFillPath(SURFOBJ*, PATHOBJ*, CLIPOBJ*, BRUSHOBJ*, POINTL*,
                          MIX, FLONG);
BOOL APIENTRY DrvStrokeAndFillPath(SURFOBJ*, PATHOBJ*, CLIPOBJ*, XFORMOBJ*,
                                   BRUSHOBJ*, LINEATTRS*, BRUSHOBJ*, POINTL*,
                                   MIX, FLONG);
BOOL APIENTRY DrvPaint(SURFOBJ*, CLIPOBJ*, BRUSHOBJ*, POINTL*, MIX);
BOOL APIENTRY DrvStretchBlt(SURFOBJ*, SURFOBJ*, SURFOBJ*, CLIPOBJ*, XLATEOBJ*,
                            COLORADJUSTMENT*, POINTL*, RECTL*, RECTL*, POINTL*,
                            ULONG);
BOOL APIENTRY DrvLineTo(SURFOBJ*, CLIPOBJ*, BRUSHOBJ*, LONG, LONG, LONG, LONG,
                        RECTL*, MIX);

/* Simple helpers that avoid pulling memset/memcpy from the CRT. */
static __inline VOID vZero(PVOID pv, ULONG cb)
{
    volatile BYTE *pb = (volatile BYTE *)pv;
    while (cb--) *pb++ = 0;
}

static __inline VOID vCopy(PVOID pvDst, const VOID *pvSrc, ULONG cb)
{
    volatile BYTE *d = (volatile BYTE *)pvDst;
    const BYTE *s = (const BYTE *)pvSrc;
    while (cb--) *d++ = *s++;
}
