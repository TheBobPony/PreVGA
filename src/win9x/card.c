/*
 * PreVGA for Windows 95, 98 and ME - the cards: which one is it, and its mode.
 * The register tables and the detection are those of the NT miniport.
 */
#include "prevga.h"

#ifndef UNIMDA
#define NO_FONT
#endif
#include "cardregs.h"

/* Real-mode segments that KERNEL exports as selectors. */
extern char __far _A000H[], __far _B000H[], __far _B800H[], __far _C000H[];

#define SELECTOR(p) ((WORD)(DWORD)(void __far *)(p))

WORD wCard, wViewCY, wHwPan, wVideoSel;
#ifdef UNI_PLANAR
static const EGA_REGS *pRegs;
static BYTE bAti, jAtiBe;

/* What the dithered depths use instead of the 16 Windows colours. */
static const UCHAR ajHiPalette[16] = {
    0x00, 0x3F, 0x07, 0x38, 0x1F, 0x11, 0x08, 0x04, 0x19, 0x0F, 0x37, 0x34, 0x06, 0x2B, 0x10, 0x18
};
#endif
#ifdef UNIPCP
static WORD wSwapPlanes;
#endif

static void WriteRegs(const EGA_REGS *r)
{
    int i;
    BYTE v;

    outb(0x3C4, 0); outb(0x3C5, 1);
    outb(0x3C2, r->Misc);
    for (i = 1; i < 5; i++) { outb(0x3C4, (BYTE)i); outb(0x3C5, r->Seq[i]); }
    outb(0x3C4, 0); outb(0x3C5, 3);
    outb(0x3D4, 0x11); outb(0x3D5, (BYTE)(r->Crtc[0x11] & 0x7F));
    for (i = 0; i < 25; i++) { outb(0x3D4, (BYTE)i); outb(0x3D5, r->Crtc[i]); }
    outb(0x3CC, 0); outb(0x3CA, 1);             /* EGA: graphics positions */
    for (i = 0; i < 9; i++) { outb(0x3CE, (BYTE)i); outb(0x3CF, r->Gc[i]); }
    inb(0x3DA);
    for (i = 0; i < 21; i++) {
        v = r->Ac[i];
#ifdef UNI_PLANAR
        if (i < 16)
            v = wBpp == 4 ? EgaPalette[i] : ajHiPalette[i];
        else if (i == 0x11)
            v = 0;
#endif
        outb(0x3C0, (BYTE)i); outb(0x3C0, v);
    }
    outb(0x3C0, 0x20);
    if (wCard != CARD_VGA)
        return;
    /* The 64 colours of an EGA in the VGA's table. */
    outb(0x3C6, 0xFF); outb(0x3C8, 0);
    for (i = 0; i < 64; i++) {
        outb(0x3C9, (BYTE)((((i >> 2) & 1) * 2 + ((i >> 5) & 1)) * 0x15));
        outb(0x3C9, (BYTE)((((i >> 1) & 1) * 2 + ((i >> 4) & 1)) * 0x15));
        outb(0x3C9, (BYTE)(((i & 1) * 2 + ((i >> 3) & 1)) * 0x15));
    }
}

/* ------------------------------------------------------------------------ */

static BOOL DacPresent(void)
{
    static const BYTE test[3] = { 0x15, 0x2A, 0x3F };
    BYTE old[3];
    int i;
    BOOL ok = TRUE;

    outb(0x3C7, 0xFF);
    for (i = 0; i < 3; i++) old[i] = inb(0x3C9);
    outb(0x3C8, 0xFF);
    for (i = 0; i < 3; i++) outb(0x3C9, test[i]);
    outb(0x3C7, 0xFF);
    for (i = 0; i < 3; i++) if ((inb(0x3C9) & 0x3F) != test[i]) ok = FALSE;
    outb(0x3C8, 0xFF);
    for (i = 0; i < 3; i++) outb(0x3C9, old[i]);
    return ok;
}

static BYTE DetectCard(void)            /* returns the BIOS byte 40:87 */
{
    BYTE old, a, b, info;

    /*
     * No EGA or VGA BIOS runs the display. This must come first: without such a
     * card the VDD answers for a VGA's ports as if there were one.
     */
    info = *(BYTE __far *)(0x40 :> 0x87);
    if (info == 0) {
        wCard = CARD_CGA;
        return 0;
    }
    outb(0x3CE, 8);
    old = inb(0x3CF);
    outb(0x3CF, 0x5A); a = inb(0x3CF);
    outb(0x3CF, 0xA5); b = inb(0x3CF);
    outb(0x3CF, old);
    if (a == 0x5A && b == 0xA5 && DacPresent())
        wCard = CARD_VGA;
    else
        wCard = CARD_EGA;
    return info;
}

#ifdef UNI_B0000
/* A real monochrome card, perhaps next to a VGA? See the NT miniport. */
static BOOL MonoCard(void)
{
#ifdef UNIHERC
    BYTE first;
    WORD i, j;
    if (wCard == CARD_VGA && !(inb(0x3CC) & 1))
        return FALSE;
    first = (BYTE)(inb(0x3BA) & 0x80);
    for (j = 0; j < 4; j++)
        for (i = 0; i < 60000; i++)
            if ((inb(0x3BA) & 0x80) != first)
                return TRUE;
    return FALSE;
#else
    BYTE old, a, b;
    if (wCard == CARD_VGA && !(inb(0x3CC) & 1))
        return FALSE;
    outb(0x3B4, 0x0F); old = inb(0x3B5);
    outb(0x3B5, 0x5A); a = inb(0x3B5);
    outb(0x3B5, 0xA5); b = inb(0x3B5);
    outb(0x3B5, old);
    return a == 0x5A && b == 0xA5;
#endif
}
#endif

#if defined(UNISEGA)
/* Length of a frame in port reads, 0 if the card shows none. */
static DWORD FrameTime(void)
{
    DWORD i, t[2], best = 0;
    int n, k;

    for (n = 0; n < 4; n++) {
        for (k = 0, i = 0; k < 2; k++) {
            while ((inb(0x3DA) & 8) && i < 300000) i++;
            while (!(inb(0x3DA) & 8) && i < 300000) i++;
            t[k] = i;
        }
        if (i >= 300000)
            return 0;
        if (best == 0 || t[1] - t[0] < best)    /* interrupts only make it longer... */
            best = t[1] - t[0];
    }
    return best;
}

static void FindAti(void)
{
    static const char sig[] = "761295520";
    const char __far *rom = SELECTOR(&_C000H) :> 0;
    int i;

    for (i = 0; i < 9; i++)
        if (rom[0x31 + i] != sig[i])
            return;
    if (rom[0x40] != '3' || rom[0x41] != '2')
        return;
    bAti = 1;
    outb(0x1CE, 0xBE);
    jAtiBe = inb(0x1CF);
}
#endif

#ifdef UNI_PLANAR
static void ProgramPlanar(void)
{
    if (bAti) {
        outb(0x1CE, 0xBE);
        outb(0x1CF, (BYTE)(wViewCY == 480 ? jAtiBe & ~0x10 : jAtiBe));
    }
    WriteRegs(pRegs);
}
#endif

/*
 * When a DOS window opens, the VDD of Windows 98 puts ordinary memory in the place of an
 * EGA's, in our address space too, and does not tell: the picture froze from there on.
 * So we reach the card through a mapping of our own. Without one, all is as before.
 */
#define VIDEO_BYTES 0x10000L

DWORD MapPhysical(WORD wHigh, WORD wLow);       /* VIDEO_BYTES long; 0 if it fails */
#pragma aux MapPhysical = "mov si,1" "xor di,di" "mov ax,800h" "int 31h" "jnc ok" \
    "xor bx,bx" "xor cx,cx" "ok: xchg bx,cx" parm [bx] [cx] value [cx bx] modify [ax si di];

static void MapVideo(WORD wSegment)
{
    static WORD sel;
    DWORD dw;

    if (sel == 0) {
        dw = MapPhysical(wSegment >> 12, wSegment << 4);
        Log("video memory at", dw);
        if (dw == 0 || (sel = AllocSelector(wVideoSel)) == 0)
            return;
        SetSelectorBase(sel, dw);
        SetSelectorLimit(sel, VIDEO_BYTES - 1);
    }
    wVideoSel = sel;
}

/* Finds the card. Called once, before the first mode. */
void CardFind(void)
{
    BYTE info;

    /* Let the BIOS, and the VDD that watches it, know about a graphics mode. */
#if defined(UNI_PLANAR)
    int_10h(0x10);
#elif defined(UNICGA) || defined(UNI_4COLOR)
    int_10h(6);
#endif
    int_2Fh(0x4000);                    /* the ports are ours from here on */
    info = DetectCard();
    Log("40:87", info);
#ifdef UNI_B0000
    if (MonoCard())
        wCard = CARD_CGA;
#endif

#ifdef UNI_PLANAR
    wVideoSel = SELECTOR(&_A000H);
    {
        WORD kb = 256;
        if (wCard != CARD_VGA)
            kb = ((info >> 5) & 3) * 64 + 64;
        wHwPan = kb >= 256;
#ifdef UNISEGA
        if (wCard == CARD_VGA) {
            pRegs = &EgaRegs480;
            wViewCY = 480;
        } else {
            DWORD slow, fast;
            FindAti();
            pRegs = &EgaRegs350Ega;
            wViewCY = 350;
            ProgramPlanar();
            slow = FrameTime();
            if (wHwPan) {
                pRegs = bAti ? &SegaRegs480Ati : &SegaRegs480;
                wViewCY = 480;
                ProgramPlanar();
                fast = FrameTime();
                Log("frame, 350 lines", slow);
                Log("frame, 480 lines", fast);
                if (slow == 0 || fast == 0 || fast > slow + slow / 4) {
                    pRegs = &EgaRegs350Ega;
                    wViewCY = 350;
                }
            }
        }
#else
        pRegs = wCard == CARD_VGA ? &EgaRegs350 : &EgaRegs350Ega;
        wViewCY = 350;
#endif
    }
#elif defined(UNIMDA)
    wVideoSel = SELECTOR(&_B000H);
    wViewCY = 25;
#else
    wViewCY = SCR_CY;
#ifdef UNIHERC
    wVideoSel = SELECTOR(&_B000H);
#else
    wVideoSel = SELECTOR(&_B800H);
#endif
#endif
#if defined(UNI_PLANAR)
    MapVideo(0xA000);
#elif defined(UNI_B0000)
    MapVideo(0xB000);
#else
    MapVideo(0xB800);
#endif
#ifdef UNIPCP
    wSwapPlanes = GetPrivateProfileInt("display", "SwapPlanes", 0, "system.ini");
#endif
}

#if !defined(UNI_PLANAR)
static void Write6845(WORD port, const UCHAR *r)
{
    int i;
    /* The VDD may believe in a VGA, whose register 11h locks 0 to 7. A 6845 has none. */
    outb(port, 0x11); outb(port + 1, 0);
    for (i = 0; i < 16; i++) { outb(port, (BYTE)i); outb(port + 1, r[i]); }
#if defined(UNICGA) || defined(UNIPCP)
    /*
     * With a CGA the VDD of Windows 98 keeps some of these to itself all the same.
     * The card does not decode address lines 1 and 2, so that the 6845 is at 3D0h
     * as well, where the VDD is not looking.
     */
#ifdef PVLOG
    { extern void Probe(const char *sz); Probe("6845 through 3D4"); }
#endif
    for (i = 0; i < 16; i++) { outb(0x3D0, (BYTE)i); outb(0x3D1, r[i]); }
#endif
}
#endif

#ifdef UNITGA
static void Tga(BYTE i, BYTE v) { outb(0x3DA, i); outb(0x3DE, v); }
#endif

#ifdef UNIMDA
static void LoadFont(void)              /* into plane 2 of a VGA */
{
    static const WORD on[7]  = { 0x0402, 0x0604, 0, 0, 0, 0, 0 };
    BYTE __far *fb = SELECTOR(&_A000H) :> 0;
    int i, j;
    (void)on;
    outb(0x3C4, 2); outb(0x3C5, 4);  outb(0x3C4, 4); outb(0x3C5, 6);
    outb(0x3CE, 3); outb(0x3CF, 0);  outb(0x3CE, 4); outb(0x3CF, 2);
    outb(0x3CE, 5); outb(0x3CF, 0);  outb(0x3CE, 6); outb(0x3CF, 4);
    outb(0x3CE, 8); outb(0x3CF, 0xFF);
    for (i = 0; i < 256; i++)
        for (j = 0; j < 32; j++)
            fb[i * 32 + j] = (BYTE)(j < 16 ? MdaFont[i * 16 + j] : 0);
    outb(0x3C4, 2); outb(0x3C5, 3);  outb(0x3C4, 4); outb(0x3C5, 2);
    outb(0x3CE, 4); outb(0x3CF, 0);  outb(0x3CE, 5); outb(0x3CF, 0x10);
    outb(0x3CE, 6); outb(0x3CF, 0x0A);
}
#endif

#ifndef UNI_PLANAR
/*
 * The VDD knows nothing of a CGA or Hercules: when a DOS program starts, its BIOS sets
 * a text mode on the real card, and nobody tells us. So we leave a mark in the address
 * of the 6845's cursor, which can be read back and isn't used here, and look for it
 * before we draw.
 */
#if defined(UNIHERC) || defined(UNIMDA)
#define P_6845  0x3B4
#elif defined(UNITGA)
#define P_6845  0x3D4
#else
#define P_6845  0x3D0
#endif
#define MARK    0x3A95
static BOOL bMarked;

static WORD ReadMark(void)
{
    WORD w;
    outb(P_6845, 14); w = inb(P_6845 + 1) << 8;
    outb(P_6845, 15); return w | inb(P_6845 + 1);
}

static void SetMark(void)
{
    if (wCard != CARD_CGA)
        return;
    outb(P_6845, 14); outb(P_6845 + 1, MARK >> 8);
    outb(P_6845, 15); outb(P_6845 + 1, MARK & 0xFF);
    bMarked = ReadMark() == MARK;       /* clones may lack it */
}

/* Sets the mode again if it was lost. The picture is, too, then. */
BOOL CardRecover(void)
{
    if (wCard != CARD_CGA || !bMarked || ReadMark() == MARK)
        return FALSE;
    CardSetMode();
    return TRUE;
}
#endif

static void SetMode(void);

void CardSetMode(void)
{
    SetMode();
#ifndef UNI_PLANAR
    SetMark();
#endif
}

static void SetMode(void)
{
#if defined(UNI_PLANAR)
    ProgramPlanar();
    CardSetView();
#elif defined(UNIHERC)
    if (wCard == CARD_VGA) {
        WriteRegs(&HercRegsVga);
        return;
    }
    outb(0x3BF, 0x01);
    outb(0x3B8, 0x02);
    Write6845(0x3B4, Mono6845);
    outb(0x3B8, 0x0A);
#elif defined(UNIMDA)
    if (wCard == CARD_VGA) {
        WriteRegs(&MdaRegsVga);
        LoadFont();
        return;
    }
    outb(0x3BF, 0x00);
    outb(0x3B8, 0x01);
    Write6845(0x3B4, Mono6845);
    outb(0x3B8, 0x29);
#elif defined(UNICGA)
    if (wCard != CARD_CGA) {
        WriteRegs(wCard == CARD_EGA ? &CgaRegsEga : &CgaRegsVga);
        return;
    }
    outb(0x3D8, 0x16);
    Write6845(0x3D4, Cga6845);
    outb(0x3D9, 0x0F);
    outb(0x3D8, 0x1E);
#else
    if (wCard != CARD_CGA) {
        WriteRegs(wCard == CARD_EGA ? &Color4RegsEga : &Color4RegsVga);
        return;
    }
#ifdef UNIPCP
    outb(0x3D8, 0x16);
    Write6845(0x3D4, Color6845);
    outb(0x3D9, 0x10);
    outb(0x3DD, (BYTE)(wSwapPlanes ? 0x60 : 0x20));
    outb(0x3D8, 0x1E);
#else
    outb(0x3D8, 0x33);
    Write6845(0x3D4, Color6845);
    Tga(1, 0x0F); Tga(2, 0); Tga(3, 0x0C);
    Tga(0x10, 0); Tga(0x11, 0x0B); Tga(0x12, 0x0C); Tga(0x13, 0x0F);
    outb(0x3DA, 0);
    outb(0x3DF, 0xF6);
    outb(0x3D8, 0x3B);
#endif
#endif
}

/* Undoes what the BIOS may not know about, before it sets a text mode. */
void CardLeave(void)
{
#ifdef UNITGA
    int i;
#endif
#if defined(UNISEGA)
    if (bAti) { outb(0x1CE, 0xBE); outb(0x1CF, jAtiBe); }
#endif
    if (wCard != CARD_CGA)
        return;
#if defined(UNIPCP)
    outb(0x3DD, 0);
#elif defined(UNITGA)
    Tga(3, 0);
    for (i = 0; i < 16; i++) Tga((BYTE)(0x10 + i), (BYTE)i);
    outb(0x3DA, 0);
#elif defined(UNIHERC)
    outb(0x3B8, 0x20);
    outb(0x3BF, 0x00);
#endif
}

/* Shows the desktop from line yPan on, if video memory holds all of it. */
void CardSetView(void)
{
#ifdef UNI_PLANAR
    WORD w = wHwPan ? yPan * LINE_BYTES : 0;
    outb(0x3D4, 0x0C); outb(0x3D5, (BYTE)(w >> 8));
    outb(0x3D4, 0x0D); outb(0x3D5, (BYTE)w);
#endif
}
