/*
 * UniEGA - Universal EGA video miniport for Windows NT (XDDM)
 *
 * Mode: 640x350, 16 colors, planar (BIOS mode 10h).
 * The mode is set by writing the EGA/VGA registers directly (no BIOS call), and
 * the VGA DAC is loaded with the 64 EGA colours, so it works on VGA-compatible
 * adapters; a real IBM EGA ignores the DAC ports.
 *
 * Built with WDK 7.1. One binary for NT 4.0 to Windows 7 (x86):
 *   - 2000 to Windows 7: Plug and Play registration (W2K-size init data, power callbacks)
 *   - NT 4.0: falls back to SIZE_OF_NT4_VIDEO_HW_INITIALIZATION_DATA
 *   - only VideoPort calls that exist in NT 4.0
 *
 * With UNICGA defined the same source builds UniCGA (unicga.sys): 640x200
 * black and white (BIOS mode 6) on a real CGA, an EGA or a VGA.
 *
 * UNIHERC builds UniHerc (uniherc.sys): 720x348 black and white on a Hercules
 * card, or the same picture on a VGA. UNIMDA builds UniMDA (unimda.sys): 80x25
 * text (BIOS mode 7) on an MDA or Hercules card, or on a VGA. Both use the video
 * memory at B0000 on every card.
 *
 * UNIPCP builds UniPCP (unipcp.sys) for the Plantronics ColorPlus and UNITGA
 * builds UniTGA (unitga.sys) for Tandy 1000 graphics: 640x200 in black, cyan, red
 * and white, or the same picture on an EGA or VGA. UNISEGA builds UniSEGA
 * (unisega.sys): 640x480 with 16 colours on a SuperEGA or a VGA.
 *
 * UNIDUAL builds UniDual (unidual.sys) for two cards and two monitors: an EGA or
 * VGA as in UniEGA, and a Hercules card next to it. Windows sees one adapter.
 */

#include "dderror.h"
#include "devioctl.h"
#include "miniport.h"
#include "ntddvdeo.h"
#include "video.h"

#if defined(UNIHERC) || defined(UNIMDA)
#define UNI_B0000                    /* the monochrome cards: 3B0h, B0000 */
#endif
#if defined(UNI_B0000) || defined(UNIDUAL)
#define UNI_MONOIO                   /* uses the ports of a monochrome card */
#endif
#if defined(UNIPCP) || defined(UNITGA)
#define UNI_4COLOR                   /* 640x200, two bits per pixel */
#endif
#if defined(UNICGA) || defined(UNI_4COLOR) || defined(UNI_B0000)
#define UNI_FIXED                    /* fixed colours; not UniEGA or UniSEGA */
#endif

#ifdef UNIHERC
#define EGA_WIDTH        720
#else
#define EGA_WIDTH        640
#endif
#if defined(UNIHERC)
#define EGA_HEIGHT       348
#define EGA_BIOS_MODE    0x0012   /* only used to leave a VESA mode */
#elif defined(UNIMDA)
#define EGA_HEIGHT       400
#define EGA_BIOS_MODE    0x0003
#elif defined(UNICGA)
#define EGA_HEIGHT       200
#define EGA_BIOS_MODE    0x0006
#elif defined(UNI_4COLOR)
#define EGA_HEIGHT       200
#define EGA_BIOS_MODE    0x000E
#elif defined(UNIEGA_TEST480) || defined(UNISEGA)
#define EGA_HEIGHT       480
#define EGA_BIOS_MODE    0x0012   /* VGA 640x480x16 */
#else
#define EGA_HEIGHT       350
#define EGA_BIOS_MODE    0x0010
#endif
#ifdef UNIMDA
#define EGA_STRIDE       160         /* bytes per text row */
#else
#define EGA_STRIDE       (EGA_WIDTH / 8)  /* bytes per scanline per plane */
#endif
#define EGA_DESKTOP      480         /* lines of the scrolling desktop */
#if defined(UNIHERC)
#define EGA_FB_PHYS      0x000B0000
#define EGA_FB_LENGTH    0x00008000  /* 32K: 4 banks of 8K, or linear on a VGA */
#elif defined(UNIMDA)
#define EGA_FB_PHYS      0x000B0000
#define EGA_FB_LENGTH    0x00001000  /* 80x25 characters and attributes */
#elif defined(UNICGA)
#define EGA_FB_PHYS      0x000B8000
#define EGA_FB_LENGTH    0x00004000  /* 16K: even scanlines, odd ones at +2000h */
#elif defined(UNI_4COLOR)
#define EGA_FB_PHYS      0x000B8000
#define EGA_FB_LENGTH    0x00008000  /* 32K: both bits of every pixel */
#else
#define EGA_FB_PHYS      0x000A0000
#define EGA_FB_LENGTH    0x00010000  /* one 64K window, 4 planes behind it */
#endif
#ifdef UNIDUAL
#define EGA_MAP_LENGTH   0x00018000  /* and the Hercules card's 32K at B0000 */
#define HERC_WIDTH       720         /* to the right of the EGA's picture */
#define HERC_FB_PHYS     0x000B0000
#define HERC_FB_LENGTH   0x00008000
#else
#define EGA_MAP_LENGTH   EGA_FB_LENGTH
#define HERC_WIDTH       0
#endif
#define EGA_NUM_MODES    1
#if !defined(UNI_FIXED) && defined(UNIEGA_NT4)
#define UNI_FULLSCR                  /* full-screen text on an EGA, see fullscr.h */
#endif
#if defined(UNISEGA) || defined(UNI_FULLSCR)
#define UNI_ATI                      /* knows the ATI EGA Wonder 800+ */
#endif

/* Mode flag NT 4.0+ may OR into RequestedMode. */
#define MODE_NO_ZERO_MEMORY_FLAG 0x80000000

#ifdef UNI_FULLSCR
/* The registers of the EGA as last written; it cannot be asked for them. */
typedef struct _FS_STATE {
    UCHAR   Misc, SeqIx, CrtcIx, GcIx, AcIx;
    BOOLEAN AcData;     /* the next write to 3C0 is data, not an index */
    UCHAR   Seq[5], Crtc[25], Gc[9], Ac[21];
} FS_STATE;
#endif

typedef struct _HW_DEVICE_EXTENSION {
    ULONG CurrentMode;
    ULONG MemoryKB;     /* EGA memory reported by the BIOS */
    BOOLEAN ModeSet;
    PUCHAR  IoBase;     /* mapped 3C0h */
    UCHAR   Palette[16]; /* attribute palette in use (UniEGA) */
    ULONG   Card;       /* CARD_xxx */
#ifdef UNIPCP
    ULONG   SwapPlanes; /* registry: the card has red in its first plane */
#endif
#ifndef UNI_FIXED
    ULONG   Lines;      /* scanlines video memory can hold, 0 = not known yet */
    ULONG   Height;     /* scanlines on the screen */
    const struct _EGA_REGS *Regs;
#endif
#ifdef UNI_ATI
    PUCHAR  AtiIo;      /* mapped 1CEh on an ATI EGA Wonder 800+, else NULL */
    UCHAR   AtiBe;      /* its register BEh as the BIOS left it */
#endif
#ifdef UNI_FULLSCR
    BOOLEAN FullScreen; /* we are NT's full-screen driver */
    ULONG   TextMode;   /* FS_TEXT_xxx, 0 = desktop */
    ULONG   FontHeight;
    ULONG   PlaneSize;  /* video memory per plane, in bytes */
    VIDEO_CURSOR_ATTRIBUTES Cursor;
    FS_STATE Fs;
#endif
} HW_DEVICE_EXTENSION, *PHW_DEVICE_EXTENSION;

/*
 * EGA attribute-controller palette (6-bit rgbRGB values) matching the
 * standard Windows 16-colour palette order used by the display driver.
 * Bits 0-2 = B,G,R at 2/3 intensity, bits 3-5 = b,g,r at 1/3 intensity.
 */
static const UCHAR EgaPalette[16] = {
    0x00, /*  0 black        */
    0x04, /*  1 dark red     */
    0x02, /*  2 dark green   */
    0x06, /*  3 dark yellow  */
    0x01, /*  4 dark blue    */
    0x05, /*  5 dark magenta */
    0x03, /*  6 dark cyan    */
    0x07, /*  7 light gray   */
    0x38, /*  8 dark gray    */
    0x24, /*  9 red          */
    0x12, /* 10 green        */
    0x36, /* 11 yellow       */
    0x09, /* 12 blue         */
    0x2D, /* 13 magenta      */
    0x1B, /* 14 cyan         */
    0x3F  /* 15 white        */
};

/* VGA/EGA register and memory ranges. Shareable: the VgaSave driver claims them too. */
static VIDEO_ACCESS_RANGE EgaAccessRanges[] = {
#ifdef UNI_MONOIO
    /* Not 3BC-3BE: the printer port of these cards. */
    { 0x000003B0, 0x00000000, 0x0000000C, 1, 1, 1 },
    { 0x000003BF, 0x00000000, 0x00000001, 1, 1, 1 },
#endif
    { 0x000003C0, 0x00000000, 0x00000020, 1, 1, 1 },  /* 3C0-3DF ports        */
    { 0x000A0000, 0x00000000, 0x00020000, 0, 0, 1 }   /* A0000-BFFFF memory   */
};
#define NUM_ACCESS_RANGES (sizeof(EgaAccessRanges) / sizeof(EgaAccessRanges[0]))

/*
 * Register values for the 16-colour graphics modes, as the BIOS programs them
 * on a VGA. Writing the registers directly keeps the mode set out of the
 * BIOS (VideoPortInt10), which runs in the caller's V86 context.
 */
typedef struct _EGA_REGS {
    UCHAR Misc;
    UCHAR Seq[5];
    UCHAR Crtc[25];
    UCHAR Gc[9];
    UCHAR Ac[21];
} EGA_REGS;

#if defined(UNIHERC)

/*
 * 720x348 on a VGA: the 350-line timing of mode 10h, two lines shorter, with the
 * 28 MHz clock and 90 characters per line. One plane at B0000, line after line.
 * (A VGA can imitate the four banks of a Hercules card, but emulators do not.)
 */
static const EGA_REGS HercRegsVga = {
    0xA7,
    { 0x03, 0x01, 0x01, 0x00, 0x06 },
    { 0x6B, 0x59, 0x5A, 0x8E, 0x5E, 0x8A, 0xBF, 0x1F, 0x00, 0x40, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x83, 0x85, 0x5B, 0x2D, 0x00, 0x63, 0xBA, 0xE3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09, 0x0F, 0xFF },
    { 0x00, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F,
      0x3F, 0x3F, 0x3F, 0x3F, 0x01, 0x00, 0x01, 0x00, 0x00 }
};

/* A real Hercules card in graphics mode: 720x348, 50 Hz. */
static const UCHAR Mono6845[16] = {
    0x35, 0x2D, 0x2E, 0x07, 0x5B, 0x02, 0x57, 0x57,
    0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

#elif defined(UNIMDA)

#include "mdafont.h"

/*
 * 80x25 text on a VGA, 720x400: BIOS mode 7, but with the CRTC left at 3D4h.
 * The attributes become black, light gray and white (DAC table loaded below).
 */
static const EGA_REGS MdaRegsVga = {
    0x67,
    { 0x03, 0x00, 0x03, 0x00, 0x02 },
    { 0x5F, 0x4F, 0x50, 0x82, 0x55, 0x81, 0xBF, 0x1F, 0x00, 0x4F, 0x20, 0x0E,
      0x00, 0x00, 0x00, 0x00, 0x9C, 0x8E, 0x8F, 0x28, 0x0D, 0x96, 0xB9, 0xA3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0A, 0x0F, 0xFF },
    { 0x00, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x00, 0x3F, 0x3F, 0x3F,
      0x3F, 0x3F, 0x3F, 0x3F, 0x0E, 0x00, 0x0F, 0x08, 0x00 }
};

/* A real MDA (or Hercules) card in text mode, cursor off. */
static const UCHAR Mono6845[16] = {
    0x61, 0x50, 0x52, 0x0F, 0x19, 0x06, 0x19, 0x19,
    0x02, 0x0D, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00
};

#elif defined(UNI_4COLOR)

/* 640x200 with planes 0 and 1 only. Pixels 0-3: black, cyan, red, white. */
static const EGA_REGS Color4RegsVga = {
    0x63,
    { 0x03, 0x01, 0x03, 0x00, 0x06 },
    { 0x5F, 0x4F, 0x50, 0x82, 0x54, 0x80, 0xBF, 0x1F, 0x00, 0xC0, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x9C, 0x8E, 0x8F, 0x28, 0x00, 0x96, 0xB9, 0xE3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0D, 0x0F, 0xFF },
    { 0x00, 0x3B, 0x3C, 0x3F, 0x00, 0x3B, 0x3C, 0x3F, 0x00, 0x3B, 0x3C, 0x3F,
      0x00, 0x3B, 0x3C, 0x3F, 0x01, 0x00, 0x03, 0x00, 0x00 }
};

static const EGA_REGS Color4RegsEga = {   /* 200-line timing, RGBI colours */
    0x23,
    { 0x03, 0x01, 0x03, 0x00, 0x06 },
    { 0x70, 0x4F, 0x59, 0x2D, 0x5E, 0x06, 0x04, 0x11, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0xE0, 0x23, 0xC7, 0x28, 0x00, 0xDF, 0xEF, 0xE3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0D, 0x0F, 0xFF },
    { 0x00, 0x13, 0x14, 0x17, 0x00, 0x13, 0x14, 0x17, 0x00, 0x13, 0x14, 0x17,
      0x00, 0x13, 0x14, 0x17, 0x01, 0x00, 0x03, 0x00, 0x00 }
};

#ifdef UNIPCP
/* The ColorPlus runs a CGA's graphics timing. */
static const UCHAR Color6845[16] = {
    0x38, 0x28, 0x2D, 0x0A, 0x7F, 0x06, 0x64, 0x70,
    0x02, 0x01, 0x06, 0x07, 0x00, 0x00, 0x00, 0x00
};
#define P_PCP_MODE  0x1D   /* 3DD: 20h = 640x200x4, 40h = swap the planes */
#else
/* What the Tandy 1000's BIOS loads for its modes 9 and 0Ah. */
static const UCHAR Color6845[16] = {
    0x71, 0x50, 0x59, 0x10, 0x3F, 0x06, 0x32, 0x38,
    0x02, 0x03, 0x06, 0x07, 0x00, 0x00, 0x00, 0x00
};
#define P_TGA_INDEX 0x1A   /* 3DA */
#define P_TGA_DATA  0x1E   /* 3DE */
#define P_TGA_PAGE  0x1F   /* 3DF */
#endif
#define P_CGA_MODE  0x18   /* 3D8 */
#define P_CGA_COLOR 0x19   /* 3D9 */

#elif !defined(UNICGA)

#ifdef UNIDUAL
/* The Hercules card: 720x348 graphics, 50 Hz, and 80x25 text, cursor off. */
static const UCHAR HercGraphics[16] = {
    0x35, 0x2D, 0x2E, 0x07, 0x5B, 0x02, 0x57, 0x57,
    0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const UCHAR HercText[16] = {
    0x61, 0x50, 0x52, 0x0F, 0x19, 0x06, 0x19, 0x19,
    0x02, 0x0D, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00
};
#endif

static const EGA_REGS EgaRegs350 = {   /* mode 10h, 640x350 */
    0xA3,
    { 0x03, 0x01, 0x0F, 0x00, 0x06 },
    { 0x5F, 0x4F, 0x50, 0x82, 0x54, 0x80, 0xBF, 0x1F, 0x00, 0x40, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x83, 0x85, 0x5D, 0x28, 0x0F, 0x63, 0xBA, 0xE3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0F, 0xFF },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3A, 0x3B,
      0x3C, 0x3D, 0x3E, 0x3F, 0x01, 0x00, 0x0F, 0x00, 0x00 }
};

/*
 * The same mode on a real EGA. Its clocks and its horizontal counters differ
 * from a VGA's, so it needs the values of its own BIOS.
 */
static const EGA_REGS EgaRegs350Ega = {
    0xA7,
    { 0x03, 0x01, 0x0F, 0x00, 0x06 },
    { 0x5B, 0x4F, 0x53, 0x37, 0x52, 0x00, 0x6C, 0x1F, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x5E, 0x2B, 0x5D, 0x28, 0x0F, 0x5F, 0x0A, 0xE3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0F, 0xFF },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3A, 0x3B,
      0x3C, 0x3D, 0x3E, 0x3F, 0x01, 0x00, 0x0F, 0x00, 0x00 }
};

#ifdef UNISEGA
/*
 * 640x480 on a SuperEGA (Chips & Technologies 82C434/435), as its BIOS sets it:
 * 25.1 MHz clock, 30.2 kHz, 60 Hz, 501 lines in all. It needs a multisync monitor.
 */
static const EGA_REGS SegaRegs480 = {
    0xAF,
    { 0x03, 0x11, 0x0F, 0x00, 0x06 },
    { 0x66, 0x4F, 0x53, 0x26, 0x54, 0x1F, 0xF3, 0x1F, 0x00, 0x00, 0x0B, 0x0D,
      0x00, 0x00, 0x00, 0x00, 0xE3, 0x2F, 0xDF, 0x28, 0x0F, 0xE2, 0x12, 0xE3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0F, 0xFF },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3A, 0x3B,
      0x3C, 0x3D, 0x3E, 0x3F, 0x01, 0x00, 0x0F, 0x00, 0x00 }
};

/* The same on an ATI EGA Wonder 800+, from its BIOS: 25.175 MHz, 499 lines. */
static const EGA_REGS SegaRegs480Ati = {
    0xA3,
    { 0x03, 0x01, 0x0F, 0x00, 0x06 },
    { 0x68, 0x4F, 0x52, 0x24, 0x55, 0x04, 0xF1, 0x1F, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0xE0, 0x2C, 0xDF, 0x28, 0x0F, 0xE0, 0x10, 0xE3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0F, 0xFF },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3A, 0x3B,
      0x3C, 0x3D, 0x3E, 0x3F, 0x01, 0x00, 0x0F, 0x00, 0x00 }
};
#endif

static const EGA_REGS EgaRegs480 = {   /* mode 12h, 640x480 */
    0xE3,
    { 0x03, 0x01, 0x0F, 0x00, 0x06 },
    { 0x5F, 0x4F, 0x50, 0x82, 0x54, 0x80, 0x0B, 0x3E, 0x00, 0x40, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0xEA, 0x8C, 0xDF, 0x28, 0x00, 0xE7, 0x04, 0xE3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0F, 0xFF },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3A, 0x3B,
      0x3C, 0x3D, 0x3E, 0x3F, 0x01, 0x00, 0x0F, 0x00, 0x00 }
};

#else /* UNICGA */

static const EGA_REGS CgaRegsVga = {   /* mode 6 on a VGA (400 lines, doubled) */
    0x63,
    { 0x03, 0x01, 0x01, 0x00, 0x06 },
    { 0x5F, 0x4F, 0x50, 0x82, 0x54, 0x80, 0xBF, 0x1F, 0x00, 0xC1, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x9C, 0x8E, 0x8F, 0x28, 0x00, 0x96, 0xB9, 0xC2, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0D, 0x0F, 0xFF },
    /* 3Fh = white in the DAC table loaded below */
    { 0x00, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F,
      0x3F, 0x3F, 0x3F, 0x3F, 0x01, 0x00, 0x01, 0x00, 0x00 }
};

static const EGA_REGS CgaRegsEga = {   /* mode 6 on an EGA (200-line timing) */
    0x23,
    { 0x03, 0x01, 0x01, 0x00, 0x06 },
    { 0x70, 0x4F, 0x59, 0x2D, 0x5E, 0x06, 0x04, 0x11, 0x00, 0x01, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0xE0, 0x23, 0xC7, 0x28, 0x00, 0xDF, 0xEF, 0xC2, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0D, 0x0F, 0xFF },
    /* 17h = intense white (RGBI) in 200-line modes */
    { 0x00, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17,
      0x17, 0x17, 0x17, 0x17, 0x01, 0x00, 0x01, 0x00, 0x00 }
};

/* A real CGA's 6845, graphics modes. */
static const UCHAR Cga6845[16] = {
    0x38, 0x28, 0x2D, 0x0A, 0x7F, 0x06, 0x64, 0x70,
    0x02, 0x01, 0x06, 0x07, 0x00, 0x00, 0x00, 0x00
};

#define P_CGA_MODE  0x18   /* 3D8 */
#define P_CGA_COLOR 0x19   /* 3D9 */
#endif /* UNICGA */

#define CARD_VGA 0
#define CARD_EGA 1
#define CARD_CGA 2              /* no EGA or VGA: a CGA, or our mono card */

#ifdef UNI_MONOIO
/* The mono cards' ports lie below IoBase. */
#define MONO_IO(hw, port) ((hw)->IoBase - (0x3C0 - (port)))
#endif

#define P_AC     0x00   /* 3C0 */
#define P_MISC_W 0x02   /* 3C2 */
#define P_SEQ    0x04   /* 3C4 */
#define P_DAC_MASK 0x06 /* 3C6 */
#define P_DAC_RIDX 0x07 /* 3C7 */
#define P_DAC_WIDX 0x08 /* 3C8 */
#define P_DAC_DATA 0x09 /* 3C9 */
#define P_GC     0x0E   /* 3CE */
#define P_CRTC   0x14   /* 3D4 */
#define P_STAT   0x1A   /* 3DA */

static VOID EgaWriteRegs(PHW_DEVICE_EXTENSION hw, const EGA_REGS *r)
{
    PUCHAR io = hw->IoBase;
    ULONG i;

    /* Sequencer: synchronous reset while the clock changes. */
    VideoPortWritePortUchar(io + P_SEQ, 0x00);
    VideoPortWritePortUchar(io + P_SEQ + 1, 0x01);
    VideoPortWritePortUchar(io + P_MISC_W, r->Misc);
    for (i = 1; i < 5; i++) {
        VideoPortWritePortUchar(io + P_SEQ, (UCHAR)i);
        VideoPortWritePortUchar(io + P_SEQ + 1, r->Seq[i]);
    }
    VideoPortWritePortUchar(io + P_SEQ, 0x00);
    VideoPortWritePortUchar(io + P_SEQ + 1, 0x03);   /* end reset */

    /* CRTC: unlock 0-7 (VGA), then load. */
    VideoPortWritePortUchar(io + P_CRTC, 0x11);
    VideoPortWritePortUchar(io + P_CRTC + 1, (UCHAR)(r->Crtc[0x11] & 0x7F));
    for (i = 0; i < 25; i++) {
        VideoPortWritePortUchar(io + P_CRTC, (UCHAR)i);
        VideoPortWritePortUchar(io + P_CRTC + 1, r->Crtc[i]);
    }

    for (i = 0; i < 9; i++) {
        VideoPortWritePortUchar(io + P_GC, (UCHAR)i);
        VideoPortWritePortUchar(io + P_GC + 1, r->Gc[i]);
    }

    /* Attribute controller: reading 3DA resets the index/data flip-flop. */
    VideoPortReadPortUchar(io + P_STAT);
    for (i = 0; i < 21; i++) {
        UCHAR v = r->Ac[i];
#ifndef UNI_FIXED
        if (i < 16)
            v = hw->Palette[i];       /* our palette in place of the BIOS one */
        else if (i == 0x11)
            v = 0x00;                 /* black border */
#endif
        VideoPortWritePortUchar(io + P_AC, (UCHAR)i);
        VideoPortWritePortUchar(io + P_AC, v);
    }
    VideoPortWritePortUchar(io + P_AC, 0x20);         /* video on */

    /*
     * VGA DAC: on a VGA, attribute values index the DAC. The BIOS loads the
     * 64 EGA colours there on a mode 10h set; we set the mode ourselves, so
     * load them too (each 2-bit channel 0..3 -> 6-bit 0, 15h, 2Ah, 3Fh).
     * A real EGA has no DAC and ignores these ports.
     */
    VideoPortWritePortUchar(io + P_DAC_MASK, 0xFF);
    VideoPortWritePortUchar(io + P_DAC_WIDX, 0x00);
    for (i = 0; i < 64; i++) {
        UCHAR r = (UCHAR)((((i >> 2) & 1) << 1) | ((i >> 5) & 1));
        UCHAR g = (UCHAR)((((i >> 1) & 1) << 1) | ((i >> 4) & 1));
        UCHAR b = (UCHAR)((( i       & 1) << 1) | ((i >> 3) & 1));
        VideoPortWritePortUchar(io + P_DAC_DATA, (UCHAR)(r * 0x15));
        VideoPortWritePortUchar(io + P_DAC_DATA, (UCHAR)(g * 0x15));
        VideoPortWritePortUchar(io + P_DAC_DATA, (UCHAR)(b * 0x15));
    }
}

/*
 * What card is it? A VGA's graphics-controller registers read back, and so does
 * its colour table, which an EGA does not have (a SuperEGA reads back only the
 * registers). The BIOS data area tells an EGA from a CGA: byte 40:87 is nonzero
 * when an EGA (or later) BIOS runs the display.
 */
static BOOLEAN DacPresent(PUCHAR io)
{
    static const UCHAR test[3] = { 0x15, 0x2A, 0x3F };
    UCHAR old[3];
    ULONG i;
    BOOLEAN ok = TRUE;

    VideoPortWritePortUchar(io + P_DAC_RIDX, 0xFF);     /* save the last entry */
    for (i = 0; i < 3; i++)
        old[i] = VideoPortReadPortUchar(io + P_DAC_DATA);
    VideoPortWritePortUchar(io + P_DAC_WIDX, 0xFF);
    for (i = 0; i < 3; i++)
        VideoPortWritePortUchar(io + P_DAC_DATA, test[i]);
    VideoPortWritePortUchar(io + P_DAC_RIDX, 0xFF);
    for (i = 0; i < 3; i++)
        if ((VideoPortReadPortUchar(io + P_DAC_DATA) & 0x3F) != test[i])
            ok = FALSE;
    VideoPortWritePortUchar(io + P_DAC_WIDX, 0xFF);
    for (i = 0; i < 3; i++)
        VideoPortWritePortUchar(io + P_DAC_DATA, old[i]);
    return ok;
}

static ULONG EgaDetectCard(PHW_DEVICE_EXTENSION hw, PUCHAR pInfo)
{
    PUCHAR io = hw->IoBase, bda;
    PHYSICAL_ADDRESS phys;
    UCHAR old, a, b, info = 0;

    VideoPortWritePortUchar(io + P_GC, 0x08);
    old = VideoPortReadPortUchar(io + P_GC + 1);
    VideoPortWritePortUchar(io + P_GC + 1, 0x5A);
    a = VideoPortReadPortUchar(io + P_GC + 1);
    VideoPortWritePortUchar(io + P_GC + 1, 0xA5);
    b = VideoPortReadPortUchar(io + P_GC + 1);
    VideoPortWritePortUchar(io + P_GC + 1, old);
    *pInfo = 0;
    if (a == 0x5A && b == 0xA5 && DacPresent(io))
        return CARD_VGA;

    phys.LowPart = 0x400;
    phys.HighPart = 0;
    bda = (PUCHAR)VideoPortGetDeviceBase(hw, phys, 0x100, FALSE);
    if (bda != NULL) {
        info = VideoPortReadRegisterUchar(bda + 0x87);
        VideoPortFreeDeviceBase(hw, bda);
    }
    *pInfo = info;
    return info ? CARD_EGA : CARD_CGA;
}

#ifdef UNI_MONOIO

/*
 * Is there a real monochrome card, perhaps next to a VGA? A Hercules card says
 * so itself: bit 7 of its status port follows the vertical retrace, which no
 * other card does. An MDA is recognised by its CRTC cursor registers, which read
 * back. A VGA that is itself at the mono addresses does not count.
 */
static BOOLEAN MonoCardPresent(PHW_DEVICE_EXTENSION hw, BOOLEAN bVga)
{
#if defined(UNIHERC) || defined(UNIDUAL)
    UCHAR first;
    ULONG i;
    if (bVga && !(VideoPortReadPortUchar(hw->IoBase + 0x0C) & 1))
        return FALSE;
    first = (UCHAR)(VideoPortReadPortUchar(MONO_IO(hw, 0x3BA)) & 0x80);
    for (i = 0; i < 10000; i++) {               /* 0.1 s: five frames */
        if ((VideoPortReadPortUchar(MONO_IO(hw, 0x3BA)) & 0x80) != first)
            return TRUE;
        VideoPortStallExecution(10);
    }
    return FALSE;
#else
    UCHAR old, a, b;
    if (bVga && !(VideoPortReadPortUchar(hw->IoBase + 0x0C) & 1))
        return FALSE;
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B4), 0x0F);
    old = VideoPortReadPortUchar(MONO_IO(hw, 0x3B5));
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B5), 0x5A);
    a = VideoPortReadPortUchar(MONO_IO(hw, 0x3B5));
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B5), 0xA5);
    b = VideoPortReadPortUchar(MONO_IO(hw, 0x3B5));
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B5), old);
    return (BOOLEAN)(a == 0x5A && b == 0xA5);
#endif
}
#endif /* UNI_MONOIO */

#ifdef UNIDUAL

/*
 * Puts the Hercules card in its graphics mode (only its first 32K, so B8000
 * stays free) or in text mode, with an empty screen if asked to.
 */
static VOID HercProgram(PHW_DEVICE_EXTENSION hw, BOOLEAN bGraphics, BOOLEAN bClear)
{
    const UCHAR *regs = bGraphics ? HercGraphics : HercText;
    PHYSICAL_ADDRESS phys;
    PUCHAR fb;
    ULONG i;

    VideoPortWritePortUchar(MONO_IO(hw, 0x3BF), (UCHAR)(bGraphics ? 0x01 : 0x00));
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B8), (UCHAR)(bGraphics ? 0x02 : 0x01));
    for (i = 0; i < 16; i++) {
        VideoPortWritePortUchar(MONO_IO(hw, 0x3B4), (UCHAR)i);
        VideoPortWritePortUchar(MONO_IO(hw, 0x3B5), regs[i]);
    }
    phys.LowPart = HERC_FB_PHYS;
    phys.HighPart = 0;
    if (bClear &&
        (fb = (PUCHAR)VideoPortGetDeviceBase(hw, phys, HERC_FB_LENGTH, FALSE)) != NULL) {
        for (i = 0; i < (ULONG)(bGraphics ? HERC_FB_LENGTH : 0x1000); i++)
            VideoPortWriteRegisterUchar(fb + i, (UCHAR)(bGraphics ? 0 : (i & 1) ? 0x07 : 0x20));
        VideoPortFreeDeviceBase(hw, fb);
    }
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B8), (UCHAR)(bGraphics ? 0x0A : 0x29));
}

/*
 * Are both cards there? An EGA can also have a monochrome monitor; it then
 * uses the Hercules card's ports, so that pair does not work.
 *
 * Without the Hercules card, NT's own driver takes over on a VGA. But it has none
 * for an EGA and would stop with a blue screen, so on an EGA start anyway: the
 * right part of the desktop is then nowhere to be seen, but setup can be run.
 */
static BOOLEAN DualPresent(PHW_DEVICE_EXTENSION hw)
{
    PHYSICAL_ADDRESS phys;
    PUCHAR bda;
    UCHAR info;
    BOOLEAN bVga, bMono;

    switch (EgaDetectCard(hw, &info)) {
    case CARD_VGA:
        bVga  = TRUE;
        bMono = (BOOLEAN)!(VideoPortReadPortUchar(hw->IoBase + 0x0C) & 1);
        break;
    case CARD_EGA:                      /* 40:87 bit 1: monochrome monitor */
        bVga  = FALSE;
        bMono = (BOOLEAN)((info & 2) != 0);
        break;
    default:
        return FALSE;
    }
    if (bMono)
        return FALSE;
    /*
     * The BIOS may have started only the first card. A Hercules card shows its
     * retrace only when it runs, so start it before looking for that.
     */
    HercProgram(hw, FALSE, FALSE);
    return (BOOLEAN)(MonoCardPresent(hw, bVga) || !bVga);
}
#endif

#ifdef UNI_B0000

#ifdef UNIMDA
/* Loads the text font into plane 2 of a VGA; graphics modes overwrite it. */
static VOID MdaLoadFont(PHW_DEVICE_EXTENSION hw)
{
    static const UCHAR on[7][3] = {     /* port, index, value */
        { P_SEQ, 0x02, 0x04 }, { P_SEQ, 0x04, 0x06 }, { P_GC, 0x03, 0x00 },
        { P_GC, 0x04, 0x02 }, { P_GC, 0x05, 0x00 }, { P_GC, 0x06, 0x04 },
        { P_GC, 0x08, 0xFF } };
    static const UCHAR off[5][3] = {
        { P_SEQ, 0x02, 0x03 }, { P_SEQ, 0x04, 0x02 }, { P_GC, 0x04, 0x00 },
        { P_GC, 0x05, 0x10 }, { P_GC, 0x06, 0x0A } };
    PHYSICAL_ADDRESS phys;
    PUCHAR fb;
    ULONG i, j;

    phys.LowPart = 0xA0000;
    phys.HighPart = 0;
    fb = (PUCHAR)VideoPortGetDeviceBase(hw, phys, 0x2000, FALSE);
    if (fb == NULL)
        return;
    for (i = 0; i < 7; i++) {
        VideoPortWritePortUchar(hw->IoBase + on[i][0], on[i][1]);
        VideoPortWritePortUchar(hw->IoBase + on[i][0] + 1, on[i][2]);
    }
    for (i = 0; i < 256; i++)
        for (j = 0; j < 32; j++)
            VideoPortWriteRegisterUchar(fb + i * 32 + j,
                                        (UCHAR)(j < 16 ? MdaFont[i * 16 + j] : 0));
    for (i = 0; i < 5; i++) {
        VideoPortWritePortUchar(hw->IoBase + off[i][0], off[i][1]);
        VideoPortWritePortUchar(hw->IoBase + off[i][0] + 1, off[i][2]);
    }
    VideoPortFreeDeviceBase(hw, fb);
}
#endif

static VOID EgaProgramMode(PHW_DEVICE_EXTENSION hw)
{
    ULONG i;

    if (hw->Card == CARD_VGA) {
#ifdef UNIHERC
        EgaWriteRegs(hw, &HercRegsVga);
#else
        EgaWriteRegs(hw, &MdaRegsVga);
        MdaLoadFont(hw);
#endif
        return;
    }
#ifdef UNIHERC
    VideoPortWritePortUchar(MONO_IO(hw, 0x3BF), 0x01);  /* graphics allowed, 32K */
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B8), 0x02);  /* graphics, video off */
#else
    VideoPortWritePortUchar(MONO_IO(hw, 0x3BF), 0x00);  /* Hercules: text only */
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B8), 0x01);  /* text, video off */
#endif
    for (i = 0; i < 16; i++) {
        VideoPortWritePortUchar(MONO_IO(hw, 0x3B4), (UCHAR)i);
        VideoPortWritePortUchar(MONO_IO(hw, 0x3B5), Mono6845[i]);
    }
#ifdef UNIHERC
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B8), 0x0A);  /* video on */
#else
    VideoPortWritePortUchar(MONO_IO(hw, 0x3B8), 0x29);  /* video and blinking on */
#endif
}

#elif defined(UNICGA)

static VOID EgaProgramMode(PHW_DEVICE_EXTENSION hw)
{
    PUCHAR io = hw->IoBase;
    ULONG i;

    if (hw->Card != CARD_CGA) {
        EgaWriteRegs(hw, hw->Card == CARD_EGA ? &CgaRegsEga : &CgaRegsVga);
        return;
    }
    VideoPortWritePortUchar(io + P_CGA_MODE, 0x16);    /* 640x200, video off */
    for (i = 0; i < 16; i++) {
        VideoPortWritePortUchar(io + P_CRTC, (UCHAR)i);
        VideoPortWritePortUchar(io + P_CRTC + 1, Cga6845[i]);
    }
    VideoPortWritePortUchar(io + P_CGA_COLOR, 0x0F);   /* bright white pixels */
    VideoPortWritePortUchar(io + P_CGA_MODE, 0x1E);    /* video on */
}

#elif defined(UNI_4COLOR)

#ifdef UNITGA
static VOID TgaWrite(PUCHAR io, UCHAR index, UCHAR value)
{
    VideoPortWritePortUchar(io + P_TGA_INDEX, index);
    VideoPortWritePortUchar(io + P_TGA_DATA, value);
}
#endif

static VOID EgaProgramMode(PHW_DEVICE_EXTENSION hw)
{
    PUCHAR io = hw->IoBase;
    ULONG i;

    if (hw->Card != CARD_CGA) {
        EgaWriteRegs(hw, hw->Card == CARD_EGA ? &Color4RegsEga : &Color4RegsVga);
        return;
    }
#ifdef UNIPCP
    VideoPortWritePortUchar(io + P_CGA_MODE, 0x16);    /* 640x200, video off */
#else
    VideoPortWritePortUchar(io + P_CGA_MODE, 0x33);    /* 640x200x4, video off */
#endif
    for (i = 0; i < 16; i++) {
        VideoPortWritePortUchar(io + P_CRTC, (UCHAR)i);
        VideoPortWritePortUchar(io + P_CRTC + 1, Color6845[i]);
    }
#ifdef UNIPCP
    VideoPortWritePortUchar(io + P_CGA_COLOR, 0x10);   /* bright, on black */
    VideoPortWritePortUchar(io + P_PCP_MODE, (UCHAR)(hw->SwapPlanes ? 0x60 : 0x20));
    VideoPortWritePortUchar(io + P_CGA_MODE, 0x1E);    /* cyan/red/white, video on */
#else
    TgaWrite(io, 0x01, 0x0F);                          /* palette mask */
    TgaWrite(io, 0x02, 0x00);                          /* black border */
    TgaWrite(io, 0x03, 0x0C);                          /* 640x200x4 */
    TgaWrite(io, 0x10, 0x00);
    TgaWrite(io, 0x11, 0x0B);                          /* light cyan */
    TgaWrite(io, 0x12, 0x0C);                          /* light red */
    TgaWrite(io, 0x13, 0x0F);
    VideoPortWritePortUchar(io + P_TGA_INDEX, 0x00);   /* leave the palette */
    VideoPortWritePortUchar(io + P_TGA_PAGE, 0xF6);    /* 32K at B8000 */
    VideoPortWritePortUchar(io + P_CGA_MODE, 0x3B);    /* video on */
#endif
}

/* Before the BIOS sets a text mode: undo what it may not know about. */
static VOID Color4Leave(PHW_DEVICE_EXTENSION hw)
{
    PUCHAR io = hw->IoBase;
#ifdef UNITGA
    ULONG i;
#endif

    if (hw->Card != CARD_CGA)
        return;
#ifdef UNIPCP
    VideoPortWritePortUchar(io + P_PCP_MODE, 0x00);
#else
    TgaWrite(io, 0x03, 0x00);
    for (i = 0; i < 16; i++)
        TgaWrite(io, (UCHAR)(0x10 + i), (UCHAR)i);
    VideoPortWritePortUchar(io + P_TGA_INDEX, 0x00);
#endif
}
#endif

#ifdef UNI_FIXED
static VOID EgaClearPlanes(PHW_DEVICE_EXTENSION hw)
{
    PHYSICAL_ADDRESS phys;
    PUCHAR fb;
    ULONG i;

    phys.LowPart = EGA_FB_PHYS;
    phys.HighPart = 0;
    fb = (PUCHAR)VideoPortGetDeviceBase(hw, phys, EGA_FB_LENGTH, FALSE);
    if (fb == NULL)
        return;
    for (i = 0; i < EGA_FB_LENGTH; i++)
#ifdef UNIMDA
        VideoPortWriteRegisterUchar(fb + i, (UCHAR)((i & 1) ? 0x07 : 0x20));
#else
        VideoPortWriteRegisterUchar(fb + i, 0);
#endif
    VideoPortFreeDeviceBase(hw, fb);
}
#else
static VOID EgaProgramMode(PHW_DEVICE_EXTENSION hw)
{
#ifdef UNI_ATI
    if (hw->AtiIo != NULL) {
        /* Bit 4 of register BEh picks an EGA's clocks; 640x480 needs a VGA's. */
        VideoPortWritePortUchar(hw->AtiIo, 0xBE);
        VideoPortWritePortUchar(hw->AtiIo + 1, (UCHAR)(hw->Height == 480 ?
                                hw->AtiBe & ~0x10 : hw->AtiBe));
    }
#endif
    EgaWriteRegs(hw, hw->Regs);
#ifdef UNIDUAL
    HercProgram(hw, TRUE, FALSE);
#endif
}

/* Clears the four planes through the A0000 window. */
static VOID EgaClearPlanes(PHW_DEVICE_EXTENSION hw)
{
    PUCHAR io = hw->IoBase;
    PHYSICAL_ADDRESS phys;
    PUCHAR fb;
    ULONG i;

    phys.LowPart = EGA_FB_PHYS;
    phys.HighPart = 0;
    fb = (PUCHAR)VideoPortGetDeviceBase(hw, phys, EGA_FB_LENGTH, FALSE);
    if (fb == NULL)
        return;
    VideoPortWritePortUchar(io + P_SEQ, 0x02);
    VideoPortWritePortUchar(io + P_SEQ + 1, 0x0F);
    for (i = 0; i < EGA_STRIDE * EGA_DESKTOP; i++)
        VideoPortWriteRegisterUchar(fb + i, 0);
    VideoPortFreeDeviceBase(hw, fb);
#ifdef UNIDUAL
    HercProgram(hw, TRUE, TRUE);
#endif
}
#endif /* UNI_FIXED */

/* ------------------------------------------------------------------------ */
/* Debug log to the VirtualBox backdoor port (VBox.log "Guest Log:" lines).  */

#ifdef UNIEGA_VBOXLOG
static VOID MpPutc(CHAR c)
{
    __asm {
        mov dx, 0x504
        mov al, c
        out dx, al
    }
}

static VOID MpLog(const CHAR *psz, ULONG ul)
{
    static const CHAR hex[] = "0123456789ABCDEF";
    LONG i;
    const CHAR *pre = "uniega-mp: ";
    while (*pre) MpPutc(*pre++);
    while (*psz) MpPutc(*psz++);
    MpPutc(' ');
    for (i = 28; i >= 0; i -= 4) MpPutc(hex[(ul >> i) & 0xF]);
    MpPutc('\n');
}
#define MP_LOG(s, v) MpLog(s, (ULONG)(v))
#else
#define MP_LOG(s, v)
#endif
ULONG DriverEntry(PVOID Context1, PVOID Context2);
static ULONG EgaLegacyInit(PVOID Context1, PVOID Context2, ULONG cbInit);

static VP_STATUS EgaFindAdapter(PVOID HwDeviceExtension, PVOID HwContext,
                                PWSTR ArgumentString,
                                PVIDEO_PORT_CONFIG_INFO ConfigInfo,
                                PUCHAR Again);
static BOOLEAN EgaInitialize(PVOID HwDeviceExtension);
static VP_STATUS EgaGetPowerState(PVOID HwDeviceExtension, ULONG HwId,
                                  PVIDEO_POWER_MANAGEMENT VideoPowerControl);
static VP_STATUS EgaSetPowerState(PVOID HwDeviceExtension, ULONG HwId,
                                  PVIDEO_POWER_MANAGEMENT VideoPowerControl);
static VP_STATUS EgaGetChildDescriptor(PVOID HwDeviceExtension,
                                       PVIDEO_CHILD_ENUM_INFO ChildEnumInfo,
                                       PVIDEO_CHILD_TYPE VideoChildType,
                                       PUCHAR pChildDescriptor, PULONG UId,
                                       PULONG pUnused);
static BOOLEAN EgaStartIO(PVOID HwDeviceExtension,
                          PVIDEO_REQUEST_PACKET RequestPacket);

/* ------------------------------------------------------------------------ */

static VOID EgaZero(PVOID p, ULONG cb)
{
    volatile UCHAR *pb = (volatile UCHAR *)p;
    while (cb--) *pb++ = 0;
}

static VP_STATUS EgaInt10(PVOID HwDeviceExtension, ULONG Eax, ULONG Ebx,
                          PVIDEO_X86_BIOS_ARGUMENTS Out)
{
    VIDEO_X86_BIOS_ARGUMENTS b;
    VP_STATUS status;

    EgaZero(&b, sizeof(b));
    b.Eax = Eax;
    b.Ebx = Ebx;
    status = VideoPortInt10(HwDeviceExtension, &b);
    if (Out) *Out = b;
    return status;
}

/* TRUE on Windows 2000 and later, where we run as a Plug and Play miniport. */
static BOOLEAN gbPnp;

#ifdef UNI_FULLSCR
static VOID EgaFindAti(PHW_DEVICE_EXTENSION hw);
#include "fullscr.h"
#endif

/*
 * Leaves an extended (VESA) mode. Windows 7 shows its boot screen in one, and
 * the standard registers we program do not switch it off: every SVGA card has
 * its own registers for that, so the card's BIOS must do it. Not on NT 3.x and
 * 4.0, which boot in plain VGA modes and where BIOS calls are not always safe.
 */
static VOID EgaLeaveVesaMode(PHW_DEVICE_EXTENSION hw)
{
    VIDEO_X86_BIOS_ARGUMENTS b;
    VP_STATUS status;

    if (!gbPnp)
        return;
#ifdef UNI_B0000
    if (hw->Card != CARD_VGA)
        return;
#endif
    status = EgaInt10(hw, 0x4F03, 0, &b);       /* get current VBE mode */
    MP_LOG("vbe query status", status);
    MP_LOG("vbe mode", b.Ebx);
    if (status == NO_ERROR && (b.Eax & 0xFFFF) == 0x004F &&
        (b.Ebx & 0x3FFF) < 0x100)
        return;                                 /* already a standard mode */
    status = EgaInt10(hw, EGA_BIOS_MODE, 0, NULL);
    MP_LOG("left vbe mode", status);
}

#ifndef UNI_FIXED

#ifdef UNISEGA
/* Waits up to 0.1 s for a vertical retrace to begin. Returns the time taken. */
static ULONG SegaRetrace(PUCHAR io)
{
    ULONG i;
    for (i = 0; i < 10000 && (VideoPortReadPortUchar(io + P_STAT) & 8); i++)
        VideoPortStallExecution(10);
    for (; i < 10000 && !(VideoPortReadPortUchar(io + P_STAT) & 8); i++)
        VideoPortStallExecution(10);
    return i < 10000 ? i + 1 : 0;
}

/* Time of one frame, 0 if the card shows none. */
static ULONG SegaFrameTime(PUCHAR io)
{
    SegaRetrace(io);
    return SegaRetrace(io) ? SegaRetrace(io) : 0;
}

#endif

#ifdef UNI_ATI
/*
 * The ATI EGA Wonder 800+ says so in its BIOS; it has a VGA's clocks as well.
 * Only from EgaFindAdapter: ports cannot be claimed later. Claims all of ours.
 */
static VOID EgaFindAti(PHW_DEVICE_EXTENSION hw)
{
    static const UCHAR sig[9] = { '7','6','1','2','9','5','5','2','0' };
    static const VIDEO_ACCESS_RANGE ati = { 0x000001CE, 0x00000000, 0x00000002, 1, 1, 1 };
    VIDEO_ACCESS_RANGE ranges[NUM_ACCESS_RANGES + 1];
    PHYSICAL_ADDRESS phys;
    PUCHAR rom;
    ULONG i;
    BOOLEAN found = TRUE;

    phys.LowPart = 0xC0000;
    phys.HighPart = 0;
    rom = (PUCHAR)VideoPortGetDeviceBase(hw, phys, 0x100, FALSE);
    if (rom == NULL)
        return;
    for (i = 0; i < 9; i++)
        if (VideoPortReadRegisterUchar(rom + 0x31 + i) != sig[i])
            found = FALSE;
    if (VideoPortReadRegisterUchar(rom + 0x40) != '3' ||
        VideoPortReadRegisterUchar(rom + 0x41) != '2')
        found = FALSE;
    VideoPortFreeDeviceBase(hw, rom);
    if (!found)
        return;
    for (i = 0; i < NUM_ACCESS_RANGES; i++)
        ranges[i] = EgaAccessRanges[i];
    ranges[i] = ati;
    if (VideoPortVerifyAccessRanges(hw, NUM_ACCESS_RANGES + 1, ranges) != NO_ERROR) {
        VideoPortVerifyAccessRanges(hw, NUM_ACCESS_RANGES, EgaAccessRanges);
        return;
    }
    phys.LowPart = 0x1CE;
    hw->AtiIo = (PUCHAR)VideoPortGetDeviceBase(hw, phys, 2, TRUE);
    if (hw->AtiIo == NULL)
        return;
    VideoPortWritePortUchar(hw->AtiIo, 0xBE);
    hw->AtiBe = VideoPortReadPortUchar(hw->AtiIo + 1);
}
#endif

/* First mode set: finds out what the card is and which timing it takes. */
static VOID EgaChooseTiming(PHW_DEVICE_EXTENSION hw)
{
    /*
     * A VGA has 256K, 64K in each plane. For an EGA the BIOS keeps the size
     * in bits 5-6 of its byte 40:87 (64K units, less one). Its memory must
     * hold the desktop in each of the four planes.
     */
    UCHAR info;
    ULONG kb = 256;

    hw->Card = EgaDetectCard(hw, &info);
    if (hw->Card != CARD_VGA)
        kb = (((ULONG)info >> 5) & 3) * 64 + 64;
    hw->Lines = kb * 1024 / 4 / EGA_STRIDE;
    MP_LOG("card (0=VGA 1=EGA)", hw->Card);
    MP_LOG("lines in video memory", hw->Lines);

    if (hw->Card == CARD_VGA) {
        hw->Regs = EGA_HEIGHT == 480 ? &EgaRegs480 : &EgaRegs350;
        return;
    }
    hw->Regs   = &EgaRegs350Ega;
    hw->Height = 350;
#ifdef UNISEGA
    /*
     * Many EGA cards can show 640x480, but only if they have a fast enough
     * clock, and that cannot be asked for. So try it: with the wrong clock (or
     * none) a frame takes much longer than in the 350-line mode, which every
     * EGA has. Such a card stays at 350 lines and scrolls the desktop.
     */
    {
        ULONG normal, fast;
        EgaProgramMode(hw);
        normal = SegaFrameTime(hw->IoBase);
        if (hw->Lines < 480)
            return;
        hw->Height = 480;
        hw->Regs   = hw->AtiIo != NULL ? &SegaRegs480Ati : &SegaRegs480;
        EgaProgramMode(hw);
        fast = SegaFrameTime(hw->IoBase);
        MP_LOG("frame time, 350 lines", normal);
        MP_LOG("frame time, 480 lines", fast);
        if (normal == 0 || fast == 0 || fast > normal + normal / 4) {
            hw->Height = 350;
            hw->Regs   = &EgaRegs350Ega;
        }
    }
#endif
}
#endif /* !UNI_FIXED */

static VOID EgaFillModeInfo(PHW_DEVICE_EXTENSION hw, PVIDEO_MODE_INFORMATION mi)
{
    EgaZero(mi, sizeof(VIDEO_MODE_INFORMATION));
    mi->Length          = sizeof(VIDEO_MODE_INFORMATION);
    mi->ModeIndex       = 0;
    mi->VisScreenWidth  = EGA_WIDTH + HERC_WIDTH;
    mi->VisScreenHeight = EGA_HEIGHT;
    mi->ScreenStride    = EGA_STRIDE;
#if defined(UNIHERC)
    /* Tells the display driver the layout: 4 banks, or 1 = line after line. */
    mi->NumberOfPlanes  = hw->Card == CARD_VGA ? 1 : 4;
#elif defined(UNI_4COLOR)
    /* Likewise: 2 = EGA planes, 1 = the card's own layout. */
    mi->NumberOfPlanes  = hw->Card == CARD_CGA ? 1 : 2;
#elif defined(UNICGA) || defined(UNIMDA)
    mi->NumberOfPlanes  = 1;
#else
    mi->NumberOfPlanes  = 4;
#endif
    mi->BitsPerPlane    = 1;
    mi->Frequency       = 60;
    mi->XMillimeter     = 320;
    mi->YMillimeter     = 240;
    mi->NumberRedBits   = 2;
    mi->NumberGreenBits = 2;
    mi->NumberBlueBits  = 2;
#ifdef UNI_FIXED
    mi->NumberRedBits = mi->NumberGreenBits = mi->NumberBlueBits = 1;
    mi->AttributeFlags  = VIDEO_MODE_GRAPHICS;
#ifdef UNI_4COLOR
    mi->AttributeFlags |= VIDEO_MODE_COLOR;
#endif
#else
    mi->AttributeFlags  = VIDEO_MODE_COLOR | VIDEO_MODE_GRAPHICS;
#endif
    mi->VideoMemoryBitmapWidth  = EGA_WIDTH;
    mi->VideoMemoryBitmapHeight = EGA_HEIGHT;
#ifndef UNI_FIXED
    mi->VisScreenHeight = mi->VideoMemoryBitmapHeight = hw->Height;
    /* The display driver scrolls a taller desktop in video memory if it fits. */
    if (hw->Lines > hw->Height)
        mi->VideoMemoryBitmapHeight = hw->Lines;
#endif
}

#ifndef UNI_FIXED
/*
 * Loads attribute palette registers (6-bit rgbRGB values, as EgaPalette). The
 * display driver uses this for its dithered modes; setting the mode goes back
 * to the standard Windows colours.
 */
static VP_STATUS EgaSetPalette(PHW_DEVICE_EXTENSION hw, PVIDEO_PALETTE_DATA pd,
                               ULONG cb)
{
    PUCHAR io = hw->IoBase;
    ULONG i;

    if (cb < FIELD_OFFSET(VIDEO_PALETTE_DATA, Colors) ||
        (ULONG)pd->FirstEntry + pd->NumEntries > 16 ||
        cb < FIELD_OFFSET(VIDEO_PALETTE_DATA, Colors) + pd->NumEntries * sizeof(USHORT))
        return ERROR_INVALID_PARAMETER;

    VideoPortReadPortUchar(io + P_STAT);              /* index/data flip-flop */
    for (i = 0; i < pd->NumEntries; i++) {
        ULONG n = pd->FirstEntry + i;
        hw->Palette[n] = (UCHAR)(pd->Colors[i] & 0x3F);
        VideoPortWritePortUchar(io + P_AC, (UCHAR)n);
        VideoPortWritePortUchar(io + P_AC, hw->Palette[n]);
    }
    VideoPortWritePortUchar(io + P_AC, 0x20);         /* video on */
    return NO_ERROR;
}
#endif

static VP_STATUS EgaSetMode(PHW_DEVICE_EXTENSION hw, ULONG Mode)
{
    VP_STATUS status;
    ULONG i;

#ifdef UNI_FULLSCR
    if (hw->FullScreen) {
        i = Mode & ~MODE_NO_ZERO_MEMORY_FLAG;
        if (i < FS_DESKTOP) {
            FsSetText(hw, i == 0 ? FS_TEXT_400 : FS_TEXT_350,
                      (BOOLEAN)!(Mode & MODE_NO_ZERO_MEMORY_FLAG));
            return NO_ERROR;
        }
        Mode -= FS_DESKTOP;
    }
#endif
    if ((Mode & ~MODE_NO_ZERO_MEMORY_FLAG) >= EGA_NUM_MODES)
        return ERROR_INVALID_PARAMETER;

#ifndef UNIEGA_BIOSMODE
    MP_LOG("set mode regs", EGA_HEIGHT);
    for (i = 0; i < 16; i++)
        hw->Palette[i] = EgaPalette[i];
    EgaLeaveVesaMode(hw);
#ifndef UNI_FIXED
    if (hw->Regs == NULL)
        EgaChooseTiming(hw);
#endif
#ifdef UNI_FULLSCR
    hw->TextMode = 0;
#endif
    EgaProgramMode(hw);
    if (!(Mode & MODE_NO_ZERO_MEMORY_FLAG))
        EgaClearPlanes(hw);
    hw->CurrentMode = 0;
    hw->ModeSet = TRUE;
    return NO_ERROR;
#endif

    /*
     * INT 10h AH=12h BL=10h: EGA information. BL returns memory size
     * (0=64K .. 3=256K); unchanged BL means no EGA/VGA BIOS. 16-colour
     * 640x350 needs at least 128K.
     */
    {
        VIDEO_X86_BIOS_ARGUMENTS b;
        if (EgaInt10(hw, 0x1200, 0x0010, &b) == NO_ERROR) {
            UCHAR bl = (UCHAR)(b.Ebx & 0xFF);
            if (bl == 0x10 || bl == 0x00)
                return ERROR_DEV_NOT_EXIST;
            hw->MemoryKB = ((ULONG)(bl & 0x03) + 1) * 64;
        }
    }

    /* INT 10h AX=0010h: 640x350 16-colour graphics. */
    MP_LOG("set mode int10", EGA_BIOS_MODE);
    status = EgaInt10(hw, EGA_BIOS_MODE, 0, NULL);
    MP_LOG("set mode int10 done", status);
    if (status != NO_ERROR)
        return status;

    /* INT 10h AX=1000h: set individual palette register BL to BH. */
    for (i = 0; i < 16; i++)
        EgaInt10(hw, 0x1000, ((ULONG)EgaPalette[i] << 8) | i, NULL);

    /* Overscan (border) register 11h = black. */
    EgaInt10(hw, 0x1000, 0x0011, NULL);

    hw->CurrentMode = 0;
    hw->ModeSet = TRUE;
    return NO_ERROR;
}

/* ------------------------------------------------------------------------ */

ULONG DriverEntry(PVOID Context1, PVOID Context2)
{
    VIDEO_HW_INITIALIZATION_DATA init;
    ULONG status, best;

    EgaZero(&init, sizeof(init));

    init.HwFindAdapter         = EgaFindAdapter;
    init.HwInitialize          = EgaInitialize;
    init.HwStartIO             = EgaStartIO;
    init.HwDeviceExtensionSize = sizeof(HW_DEVICE_EXTENSION);

    /*
     * Windows 2000/XP and later: register as a Plug and Play miniport
     * (bound by the INF to the PCI or PnP VGA-compatible display device).
     * NT 3.x/4.0 reject this larger structure, so fall back to legacy
     * detection with the NT 4.0 layout.
     */
    init.HwInitDataSize            = SIZE_OF_W2K_VIDEO_HW_INITIALIZATION_DATA;
    init.HwGetPowerState           = EgaGetPowerState;
    init.HwSetPowerState           = EgaSetPowerState;
    init.HwGetVideoChildDescriptor = EgaGetChildDescriptor;
    init.HwLegacyResourceList      = EgaAccessRanges;
    init.HwLegacyResourceCount     = NUM_ACCESS_RANGES;
    init.AdapterInterfaceType      = PCIBus;
    status = VideoPortInitialize(Context1, Context2, &init, NULL);
    MP_LOG("VideoPortInitialize PnP", status);
    if (status == NO_ERROR) {
        gbPnp = TRUE;
        return status;
    }

    /*
     * Legacy detection. NT 3.5/3.51/4.0 take the structure up to HwTimer;
     * NT 3.1 knows it only up to StartingDeviceNumber and rejects a larger
     * HwInitDataSize, so try that size last.
     */
    best = EgaLegacyInit(Context1, Context2, SIZE_OF_NT4_VIDEO_HW_INITIALIZATION_DATA);
    MP_LOG("VideoPortInitialize legacy", best);
    if (best != NO_ERROR) {
        status = EgaLegacyInit(Context1, Context2,
                               FIELD_OFFSET(VIDEO_HW_INITIALIZATION_DATA, HwResetHw));
        MP_LOG("VideoPortInitialize NT 3.1", status);
        if (status == NO_ERROR || status < best)
            best = status;
    }
    return best;
}

static ULONG EgaLegacyInit(PVOID Context1, PVOID Context2, ULONG cbInit)
{
    static const INTERFACE_TYPE aBus[] = { Isa, Eisa, MicroChannel, PCIBus };
    VIDEO_HW_INITIALIZATION_DATA init;
    ULONG i, status, best = 0xFFFFFFFF;

    for (i = 0; i < sizeof(aBus) / sizeof(aBus[0]); i++) {
        EgaZero(&init, sizeof(init));
        init.HwInitDataSize        = cbInit;
        init.AdapterInterfaceType  = aBus[i];
        init.HwFindAdapter         = EgaFindAdapter;
        init.HwInitialize          = EgaInitialize;
        init.HwStartIO             = EgaStartIO;
        init.HwDeviceExtensionSize = sizeof(HW_DEVICE_EXTENSION);
        status = VideoPortInitialize(Context1, Context2, &init, NULL);
        if (status == NO_ERROR)
            return status;
        if (status < best)
            best = status;
    }
    return best;
}

#ifdef UNIPCP
static VP_STATUS PcpRegistry(PVOID HwDeviceExtension, PVOID Context, PWSTR Name,
                             PVOID Data, ULONG Length)
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(Name);
    if (Data != NULL && Length == sizeof(ULONG))
        ((PHW_DEVICE_EXTENSION)HwDeviceExtension)->SwapPlanes = *(PULONG)Data;
    return NO_ERROR;
}
#endif

static VP_STATUS EgaFindAdapter(PVOID HwDeviceExtension, PVOID HwContext,
                                PWSTR ArgumentString,
                                PVIDEO_PORT_CONFIG_INFO ConfigInfo,
                                PUCHAR Again)
{
    PHW_DEVICE_EXTENSION hw = (PHW_DEVICE_EXTENSION)HwDeviceExtension;
    VP_STATUS status;
    ULONG memKB;
#if defined(UNIHERC)
    static const WCHAR chip[]    = L"Hercules (720x348)";
    static const WCHAR dac[]     = L"None (black and white)";
    static const WCHAR adapter[] = L"UniHerc compatible";
#elif defined(UNIMDA)
    static const WCHAR chip[]    = L"MDA (text mode)";
    static const WCHAR dac[]     = L"None (monochrome text)";
    static const WCHAR adapter[] = L"UniMDA compatible";
#elif defined(UNIPCP)
    static const WCHAR chip[]    = L"Plantronics ColorPlus (640x200x4)";
    static const WCHAR dac[]     = L"None (4 colors)";
    static const WCHAR adapter[] = L"UniPCP compatible";
#elif defined(UNITGA)
    static const WCHAR chip[]    = L"Tandy 1000 (640x200x4)";
    static const WCHAR dac[]     = L"None (4 colors)";
    static const WCHAR adapter[] = L"UniTGA compatible";
#elif defined(UNISEGA)
    static const WCHAR chip[]    = L"SuperEGA (640x480x16)";
    static const WCHAR dac[]     = L"EGA attribute palette";
    static const WCHAR adapter[] = L"UniSEGA compatible";
#elif defined(UNIDUAL)
    static const WCHAR chip[]    = L"EGA (640x350) and Hercules (720x348)";
    static const WCHAR dac[]     = L"EGA attribute palette";
    static const WCHAR adapter[] = L"UniDual compatible";
#elif defined(UNICGA)
    static const WCHAR chip[]    = L"CGA (BIOS mode 6)";
    static const WCHAR dac[]     = L"None (black and white)";
    static const WCHAR adapter[] = L"UniCGA compatible";
#else
    static const WCHAR chip[]    = L"EGA (BIOS mode 10h)";
    static const WCHAR dac[]     = L"EGA attribute palette";
    static const WCHAR adapter[] = L"UniEGA compatible";
#endif

    UNREFERENCED_PARAMETER(HwContext);
    UNREFERENCED_PARAMETER(ArgumentString);

    *Again = 0;
    MP_LOG("FindAdapter", ConfigInfo->Length);

    /* NT 3.x passes a shorter structure; we only write up to HardwareStateSize. */
    if (ConfigInfo->Length < FIELD_OFFSET(VIDEO_PORT_CONFIG_INFO, HardwareStateSize) + sizeof(ULONG))
        return ERROR_INVALID_PARAMETER;

    status = VideoPortVerifyAccessRanges(hw, NUM_ACCESS_RANGES, EgaAccessRanges);
    if (status != NO_ERROR)
        return status;

    /*
     * The BIOS cannot be called safely this early on NT 3.x/4.0 (int 10h needs
     * the CSRSS V86 context), so the EGA memory size check (INT 10h AH=12h
     * BL=10h) is done on the first mode set instead.
     */
    {
        PHYSICAL_ADDRESS port;
        port.HighPart = 0;
#ifdef UNI_MONOIO
        port.LowPart = 0x3B0;
        hw->IoBase = (PUCHAR)VideoPortGetDeviceBase(hw, port, 0x30, TRUE);
        if (hw->IoBase == NULL)
            return ERROR_INVALID_PARAMETER;
        hw->IoBase += 0x10;
#else
        port.LowPart = 0x3C0;
        hw->IoBase = (PUCHAR)VideoPortGetDeviceBase(hw, port, 0x20, TRUE);
        if (hw->IoBase == NULL)
            return ERROR_INVALID_PARAMETER;
#endif
    }

#ifdef UNI_B0000
    {
        UCHAR info;
        hw->Card = EgaDetectCard(hw, &info);
        if (MonoCardPresent(hw, (BOOLEAN)(hw->Card == CARD_VGA)))
            hw->Card = CARD_CGA;                /* use it, even next to a VGA */
        else if (hw->Card != CARD_VGA)
            return ERROR_DEV_NOT_EXIST;
    }
    MP_LOG("card (0=VGA 2=real mono card)", hw->Card);
    memKB = EGA_FB_LENGTH / 1024;
#elif defined(UNI_FIXED)
    {
        UCHAR info;
        hw->Card = EgaDetectCard(hw, &info);
    }
    MP_LOG("card (0=VGA 1=EGA 2=CGA)", hw->Card);
#ifdef UNIPCP
    /*
     * Descriptions of the ColorPlus do not agree on which plane is red. If red
     * and cyan are exchanged on the screen, set the value SwapPlanes to 1.
     */
    hw->SwapPlanes = 0;
    VideoPortGetRegistryParameters(hw, L"SwapPlanes", FALSE, PcpRegistry, NULL);
#endif
    memKB = EGA_FB_LENGTH / 1024;
#else
#ifdef UNISEGA
    EgaFindAti(hw);
#endif
#ifdef UNIDUAL
    if (!DualPresent(hw))
        return ERROR_DEV_NOT_EXIST;
#endif
    hw->Height = EGA_HEIGHT;
    memKB = 256;
#endif
    hw->MemoryKB = memKB;
    hw->ModeSet = FALSE;

    /* Shown in the Display control panel. */
    VideoPortSetRegistryParameters(hw, L"HardwareInformation.ChipType",
                                   (PVOID)chip, sizeof(chip));
    VideoPortSetRegistryParameters(hw, L"HardwareInformation.DacType",
                                   (PVOID)dac, sizeof(dac));
    VideoPortSetRegistryParameters(hw, L"HardwareInformation.AdapterString",
                                   (PVOID)adapter, sizeof(adapter));
    memKB *= 1024;
    VideoPortSetRegistryParameters(hw, L"HardwareInformation.MemorySize",
                                   &memKB, sizeof(memKB));

    /* No full-screen support, unless FsInit adds it. */
    ConfigInfo->NumEmulatorAccessEntries     = 0;
    ConfigInfo->EmulatorAccessEntries        = NULL;
    ConfigInfo->EmulatorAccessEntriesContext = 0;
    ConfigInfo->VdmPhysicalVideoMemoryAddress.LowPart  = EGA_FB_PHYS;
    ConfigInfo->VdmPhysicalVideoMemoryAddress.HighPart = 0;
    ConfigInfo->VdmPhysicalVideoMemoryLength = 0x00020000;
    ConfigInfo->HardwareStateSize = 0;
#ifdef UNI_FULLSCR
    FsInit(hw, ConfigInfo);
#endif

    return NO_ERROR;
}

static BOOLEAN EgaInitialize(PVOID HwDeviceExtension)
{
    UNREFERENCED_PARAMETER(HwDeviceExtension);
    return TRUE;
}

/* ------------------------------------------------------------------------ */
/* Windows 2000+ Plug and Play / power callbacks.                           */

static VP_STATUS EgaGetPowerState(PVOID HwDeviceExtension, ULONG HwId,
                                  PVIDEO_POWER_MANAGEMENT VideoPowerControl)
{
    UNREFERENCED_PARAMETER(HwDeviceExtension);
    UNREFERENCED_PARAMETER(HwId);
    /* The adapter itself only does "on"; let videoprt handle the rest. */
    if (VideoPowerControl->PowerState == VideoPowerOn ||
        VideoPowerControl->PowerState == VideoPowerHibernate ||
        VideoPowerControl->PowerState == VideoPowerShutdown)
        return NO_ERROR;
    return ERROR_DEVICE_REINITIALIZATION_NEEDED;
}

static VP_STATUS EgaSetPowerState(PVOID HwDeviceExtension, ULONG HwId,
                                  PVIDEO_POWER_MANAGEMENT VideoPowerControl)
{
    PHW_DEVICE_EXTENSION hw = (PHW_DEVICE_EXTENSION)HwDeviceExtension;
    UNREFERENCED_PARAMETER(HwId);
    /* Coming back on: the BIOS may have reset the card, so reload the mode. */
    if (VideoPowerControl->PowerState == VideoPowerOn && hw->ModeSet) {
        MP_LOG("power on", 0);
        EgaLeaveVesaMode(hw);
        EgaProgramMode(hw);
    }
    return NO_ERROR;
}

static VP_STATUS EgaGetChildDescriptor(PVOID HwDeviceExtension,
                                       PVIDEO_CHILD_ENUM_INFO ChildEnumInfo,
                                       PVIDEO_CHILD_TYPE VideoChildType,
                                       PUCHAR pChildDescriptor, PULONG UId,
                                       PULONG pUnused)
{
    UNREFERENCED_PARAMETER(HwDeviceExtension);
    UNREFERENCED_PARAMETER(ChildEnumInfo);
    UNREFERENCED_PARAMETER(VideoChildType);
    UNREFERENCED_PARAMETER(pChildDescriptor);
    UNREFERENCED_PARAMETER(UId);
    UNREFERENCED_PARAMETER(pUnused);
    /* An EGA monitor has no DDC; report no child devices. */
    return ERROR_NO_MORE_DEVICES;
}

static BOOLEAN EgaStartIO(PVOID HwDeviceExtension,
                          PVIDEO_REQUEST_PACKET rp)
{
    PHW_DEVICE_EXTENSION hw = (PHW_DEVICE_EXTENSION)HwDeviceExtension;
    VP_STATUS status = ERROR_INVALID_FUNCTION;
    ULONG info = 0, modes = EGA_NUM_MODES;

    MP_LOG("ioctl enter", rp->IoControlCode);
#ifdef UNI_FULLSCR
    if (hw->FullScreen) {
        modes = FS_NUM_MODES;
        if (FsStartIO(hw, rp, &status, &info)) {
            MP_LOG("full screen status", status);
            rp->StatusBlock->Status = status;
            rp->StatusBlock->Information = info;
            return TRUE;
        }
    }
#endif
    switch (rp->IoControlCode) {

    case IOCTL_VIDEO_QUERY_NUM_AVAIL_MODES: {
        PVIDEO_NUM_MODES nm = (PVIDEO_NUM_MODES)rp->OutputBuffer;
        if (rp->OutputBufferLength < sizeof(VIDEO_NUM_MODES)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        nm->NumModes = modes;
        nm->ModeInformationLength = sizeof(VIDEO_MODE_INFORMATION);
        info = sizeof(VIDEO_NUM_MODES);
        status = NO_ERROR;
        break;
    }

    case IOCTL_VIDEO_QUERY_AVAIL_MODES:
        if (rp->OutputBufferLength < modes * sizeof(VIDEO_MODE_INFORMATION)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        EgaFillModeInfo(hw, (PVIDEO_MODE_INFORMATION)rp->OutputBuffer);
#ifdef UNI_FULLSCR
        if (hw->FullScreen) {
            PVIDEO_MODE_INFORMATION mi = (PVIDEO_MODE_INFORMATION)rp->OutputBuffer;
            mi[FS_DESKTOP] = mi[0];
            mi[FS_DESKTOP].ModeIndex = FS_DESKTOP;
            FsFillModeInfo(&mi[0], FS_TEXT_400);
            FsFillModeInfo(&mi[1], FS_TEXT_350);
        }
#endif
        info = modes * sizeof(VIDEO_MODE_INFORMATION);
        status = NO_ERROR;
        break;

    case IOCTL_VIDEO_QUERY_CURRENT_MODE:
        if (rp->OutputBufferLength < sizeof(VIDEO_MODE_INFORMATION)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        EgaFillModeInfo(hw, (PVIDEO_MODE_INFORMATION)rp->OutputBuffer);
#ifdef UNI_FULLSCR
        if (hw->TextMode)
            FsFillModeInfo((PVIDEO_MODE_INFORMATION)rp->OutputBuffer, hw->TextMode);
        else if (hw->FullScreen)
            ((PVIDEO_MODE_INFORMATION)rp->OutputBuffer)->ModeIndex = FS_DESKTOP;
#endif
        info = sizeof(VIDEO_MODE_INFORMATION);
        status = NO_ERROR;
        break;

    case IOCTL_VIDEO_SET_CURRENT_MODE:
        if (rp->InputBufferLength < sizeof(VIDEO_MODE)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        status = EgaSetMode(hw, ((PVIDEO_MODE)rp->InputBuffer)->RequestedMode);
        break;

#ifndef UNI_FIXED
    case IOCTL_VIDEO_SET_PALETTE_REGISTERS:
        status = EgaSetPalette(hw, (PVIDEO_PALETTE_DATA)rp->InputBuffer,
                               rp->InputBufferLength);
        break;
#endif

    case IOCTL_VIDEO_MAP_VIDEO_MEMORY: {
        PVIDEO_MEMORY_INFORMATION mem;
        PHYSICAL_ADDRESS phys;
        ULONG inIoSpace = 0;

        if (rp->OutputBufferLength < sizeof(VIDEO_MEMORY_INFORMATION) ||
            rp->InputBufferLength < sizeof(VIDEO_MEMORY)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        mem = (PVIDEO_MEMORY_INFORMATION)rp->OutputBuffer;
        mem->VideoRamBase   = ((PVIDEO_MEMORY)rp->InputBuffer)->RequestedVirtualAddress;
        mem->VideoRamLength = EGA_MAP_LENGTH;
        phys.LowPart  = EGA_FB_PHYS;
        phys.HighPart = 0;
#ifdef UNI_FULLSCR
        if (hw->TextMode)
            mem->VideoRamLength = FS_WINDOW_SIZE;
#endif

        status = VideoPortMapMemory(hw, phys, &mem->VideoRamLength,
                                    &inIoSpace, &mem->VideoRamBase);
        if (status == NO_ERROR) {
            mem->FrameBufferBase   = mem->VideoRamBase;
            mem->FrameBufferLength = mem->VideoRamLength;
#ifdef UNI_FULLSCR
            if (hw->TextMode) {
                mem->FrameBufferBase = (PUCHAR)mem->VideoRamBase + FS_TEXT_PHYS - FS_WINDOW;
                mem->FrameBufferLength = FS_TEXT_LENGTH;
            }
#endif
            info = sizeof(VIDEO_MEMORY_INFORMATION);
        }
        break;
    }

    case IOCTL_VIDEO_UNMAP_VIDEO_MEMORY:
        if (rp->InputBufferLength < sizeof(VIDEO_MEMORY)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        status = VideoPortUnmapMemory(hw,
                    ((PVIDEO_MEMORY)rp->InputBuffer)->RequestedVirtualAddress, 0);
        break;

    case IOCTL_VIDEO_RESET_DEVICE:
        /* Back to 80x25 text. */
#ifdef UNI_4COLOR
        Color4Leave(hw);
#endif
#ifdef UNI_ATI
        if (hw->AtiIo != NULL) {        /* the BIOS expects its own choice of clocks */
            VideoPortWritePortUchar(hw->AtiIo, 0xBE);
            VideoPortWritePortUchar(hw->AtiIo + 1, hw->AtiBe);
        }
#endif
#ifdef UNI_B0000
        EgaInt10(hw, hw->Card == CARD_VGA ? 0x0003 : 0x0007, 0, NULL);
#else
        EgaInt10(hw, 0x0003, 0, NULL);
#endif
#ifdef UNIDUAL
        HercProgram(hw, FALSE, TRUE);
#endif
#ifdef UNI_FULLSCR
        if (hw->FullScreen)
            FsNoteText(hw);             /* what the BIOS has just set */
#endif
        hw->ModeSet = FALSE;
        status = NO_ERROR;
        break;

    default:
        status = ERROR_INVALID_FUNCTION;
        break;
    }

    MP_LOG("ioctl exit status", status);
    rp->StatusBlock->Status = status;
    rp->StatusBlock->Information = info;
    return TRUE;
}
