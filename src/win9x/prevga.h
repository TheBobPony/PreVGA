/*
 * PreVGA for Windows 95, 98 and ME - shared definitions.
 *
 * A 16-bit display driver on top of Windows' DIB engine. GDI and the DIB engine
 * draw into a picture in ordinary memory (the shadow). Around each drawing
 * operation the engine calls BeginAccess and EndAccess, which tell us what
 * changed; that part is then dithered and copied to the card.
 *
 * The structure (what to export, how to talk to the VDD) follows the MIT-licensed
 * boxv9x driver by Michal Necasek; see ddk\LICENSE.
 */

/* gdidefs.h and windows.h define the same things: hide those of windows.h. */
#define NOGDI
#define PPOINT  n_PPOINT
#define LPPOINT n_LPPOINT
#define RECT    n_RECT
#define PRECT   n_PRECT
#define LPRECT  n_LPRECT
#include <windows.h>
#undef  PPOINT
#undef  LPPOINT
#undef  RECT
#undef  PRECT
#undef  LPRECT
#pragma pack(push, 1)                /* FONTINFO has shorts at odd places */
#include "ddk/gdidefs.h"
#pragma pack(pop)
#include "ddk/dibeng.h"
#include "ddk/minivdd.h"

/* A mouse pointer; the AND mask follows, then the XOR mask or the colours. */
typedef struct {
    short xHotSpot, yHotSpot, cx, cy, cbWidth;
    BYTE  Planes, BitsPixel;
} CURSORSHAPE;

typedef unsigned char  UCHAR;
typedef unsigned short USHORT;
typedef unsigned long  ULONG;

/* The card families, as in the NT drivers. */
#if defined(UNIHERC)
#define SCR_CX      720
#define SCR_CY      348
#else
#define SCR_CX      640
#if defined(UNICGA) || defined(UNIPCP) || defined(UNITGA)
#define SCR_CY      200
#elif defined(UNIEGA)
#define SCR_CY      350
#endif
#endif
#if defined(UNIPCP) || defined(UNITGA)
#define UNI_4COLOR
#endif
#if defined(UNIHERC) || defined(UNIMDA)
#define UNI_B0000
#endif
#if defined(UNICGA) || defined(UNI_4COLOR) || defined(UNIHERC)
#define UNI_LEVELS                  /* the line buffer holds brightness levels */
#endif
#if !defined(UNI_LEVELS) && !defined(UNIMDA)
#define UNI_PLANAR                  /* EGA: 16 colours in 4 planes */
#endif
#define FULL_CY     480             /* the desktop that scrolls; Windows only knows this one */
#ifdef SCR_CY
#define DESK_CY     ((int)wDeskCY)  /* FULL_CY, or SCR_CY: PreVGA UniConfig sets it */
extern WORD wDeskCY;
#else                               /* SuperEGA shows all of it, MDA always scrolls */
#define DESK_CY     FULL_CY
#endif

/* Asked with QUERYESCSUPPORT, the driver answers PV_ANSWER plus its number. The same
   as in tools\uniconfig\uniconfig.h. */
#define PV_QUERY    0x5056
#define PV_ANSWER   0x5600
#define LINE_BYTES  (SCR_CX / 8)

#define CARD_VGA 0
#define CARD_EGA 1
#define CARD_CGA 2                  /* no EGA or VGA: the card itself */

#define PTR_MAX  32

/* driver.c */
extern LPDIBENGINE lpDriverPDevice;
extern RGBQUAD FAR *lpColorTable;
extern WORD wPalettized;
extern WORD wBpp;
extern WORD wEnabled;               /* the screen is ours to draw on */
extern WORD OurVMHandle;
extern DWORD VDDEntryPoint;
extern WORD wShadowSel;             /* the shadow, addressed with 32-bit offsets */
extern WORD wPitch;
void Log(const char *sz, DWORD dw);

/* card.c */
extern WORD wCard;
extern WORD wViewCY;                /* lines on the screen */
extern WORD wHwPan;                 /* video memory holds the whole desktop */
extern WORD wVideoSel;
void CardFind(void);
void CardSetMode(void);
BOOL CardRecover(void);
void ScreenRecover(void);
void CardLeave(void);
void CardSetView(void);

/* screen.c */
extern int yPan;
void ScreenInit(void);              /* after the depth or the palette changed */
void ScreenUpdateAll(void);
void ScreenFlush(void);
void ScreenShow(BOOL bOn);
void ScreenSetPointer(CURSORSHAPE FAR *lpCursor);
#ifdef PVLOG
void Probe(const char *sz);
#endif
#ifndef PV_SCREEN_C                  /* with a prototype in sight, __loadds does nothing */
VOID WINAPI BeginAccess(LPPDEVICE lpDevice, WORD l, WORD t, WORD r, WORD b, WORD wFlags);
VOID WINAPI EndAccess(LPPDEVICE lpDevice, WORD wFlags);
#endif

/* draw.asm */
extern WORD  awLine[SCR_CX];        /* a line as patterns (EGA) or levels */
extern BYTE  abPix[SCR_CX];         /* EGA: a line as palette entries */
extern BYTE  abOut[4][LINE_BYTES + 2];
extern WORD  awPal[256];            /* 4 and 8 bpp: pixel -> entry of awLine */
extern DWORD dwFetch;               /* shadow offset of the first pixel */
extern WORD  wCount;                /* pixels, a multiple of 8 */
extern WORD  wRow;                  /* desktop line */
void FetchLine(void);               /* shadow -> awLine */
void DitherLine(void);              /* awLine -> abPix */
void PlanesLine(void);              /* abPix -> abOut */
void PutPlanes(WORD wDest);         /* abOut -> the four planes */
void BitsLine(WORD wHigh);          /* awLine -> abOut[wHigh]; 0/1: low/high bytes */
WORD ColorEntry(WORD w555);         /* colour -> entry of awLine */

void int_2Fh(unsigned ax);
#pragma aux int_2Fh = "int 2Fh" parm [ax];
void int_10h(unsigned ax);
#pragma aux int_10h = "int 10h" parm [ax] modify [ax bx cx dx];
void outb(unsigned port, unsigned char v);
#pragma aux outb = "out dx,al" parm [dx] [al] modify exact [];
unsigned char inb(unsigned port);
#pragma aux inb = "in al,dx" parm [dx] value [al] modify exact [al];
