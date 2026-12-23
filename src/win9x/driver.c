/*
 * PreVGA for Windows 95, 98 and ME - the functions GDI and USER call.
 */
#include "prevga.h"
#include "ddk/valmode.h"
#include <string.h>

#define STOP_IO_TRAP    0x4000
#define START_IO_TRAP   0x4007

UINT WINAPI GlobalSmartPageLock(HGLOBAL hglb);
UINT WINAPI AllocCStoDSAlias(UINT selCode);
extern void __far SWHook(void);
extern void __far * __based(__segname("_TEXT")) OldInt2Fh;
extern char __based(__segname("_TEXT")) *pText;

LPDIBENGINE  lpDriverPDevice;
RGBQUAD FAR *lpColorTable;
WORD  wPalettized, wBpp = 4, wEnabled, wDpi = 96;
WORD  OurVMHandle;
DWORD VDDEntryPoint;
WORD  wShadowSel, wPitch;
#ifdef SCR_CY
WORD  wDeskCY = FULL_CY;
#endif
static HGLOBAL hShadow;
static WORD wShadowBpp, bReEnabling, wDibPdevSize, bHooked;

/* The 16 Windows colours, and the fixed colours of a 256-colour palette. */
static const DIBColorEntry aclr4[16] = {
    { 0, 0, 0, 0 }, { 0, 0, 0x80, 0 }, { 0, 0x80, 0, 0 }, { 0, 0x80, 0x80, 0 },
    { 0x80, 0, 0, 0 }, { 0x80, 0, 0x80, 0 }, { 0x80, 0x80, 0, 0 }, { 0xC0, 0xC0, 0xC0, MAPTOWHITE },
    { 0x80, 0x80, 0x80, MAPTOWHITE }, { 0, 0, 0xFF, 0 }, { 0, 0xFF, 0, MAPTOWHITE },
    { 0, 0xFF, 0xFF, MAPTOWHITE }, { 0xFF, 0, 0, 0 }, { 0xFF, 0, 0xFF, 0 },
    { 0xFF, 0xFF, 0, MAPTOWHITE }, { 0xFF, 0xFF, 0xFF, MAPTOWHITE }
};
static const DIBColorEntry aclr8[4] = {
    { 0xC0, 0xDC, 0xC0, MAPTOWHITE | NONSTATIC }, { 0xF0, 0xCA, 0xA6, MAPTOWHITE | NONSTATIC },
    { 0xF0, 0xFB, 0xFF, MAPTOWHITE | NONSTATIC }, { 0xA4, 0xA0, 0xA0, MAPTOWHITE | NONSTATIC }
};

/* ------------------------------------------------------------------------ */
#ifdef PVLOG                    /* test builds: C:\PREVGA.LOG, with plain DOS calls */
int DosOpen(const char *p);
#pragma aux DosOpen = "mov ax,3D02h" "int 21h" "jnc ok" "xor cx,cx" "mov ah,3Ch" "int 21h" "jnc ok" \
    "mov ax,-1" "ok:" parm [dx] value [ax] modify [cx];
void DosAppend(int h, const char *p, int n);
#pragma aux DosAppend = "push cx" "push dx" "mov ax,4202h" "xor cx,cx" "xor dx,dx" "int 21h" \
    "pop dx" "pop cx" "mov ah,40h" "int 21h" "mov ah,3Eh" "int 21h" parm [bx] [dx] [cx] modify [ax];
void Log(const char *sz, DWORD dw)
{
    static char ac[80];
    int n = 0, i, h;
    while (sz[n] && n < 60) { ac[n] = sz[n]; n++; }
    ac[n++] = ' ';
    for (i = 28; i >= 0; i -= 4) ac[n++] = "0123456789ABCDEF"[(int)(dw >> i) & 15];
    ac[n++] = '\r'; ac[n++] = '\n';
    h = DosOpen("C:\\PREVGA.LOG");
    if (h != -1) DosAppend(h, ac, n);
}
#else
void Log(const char *sz, DWORD dw) { (void)sz; (void)dw; }
#endif

/* ------------------------------------------------------------------------ */
/* The virtual display device (VDD).                                         */

void __far *int_2F_GetEP(unsigned ax, unsigned bx);
#pragma aux int_2F_GetEP = "xor di,di" "mov es,di" "int 2Fh" parm [ax] [bx] value [es di];
WORD int_2F_GetVMID(unsigned ax);
#pragma aux int_2F_GetVMID = "int 2Fh" parm [ax] value [bx];

void VddCallRaw(unsigned fn);
#pragma aux VddCallRaw = ".386" "pushad" "movzx eax,ax" "movzx ebx,OurVMHandle" \
    "call dword ptr VDDEntryPoint" "popad" parm [ax];
DWORD VddConfigRaw(WORD fn, WORD cb, LPVOID p);
#pragma aux VddConfigRaw = ".386" "movzx eax,ax" "movzx ecx,cx" "movzx ebx,OurVMHandle" \
    "movzx edi,di" "xor edx,edx" "call dword ptr VDDEntryPoint" "mov edx,eax" "shr edx,16" \
    parm [ax] [cx] [es di] value [dx ax] modify [bx cx di];
DWORD VddRegisterRaw(WORD fn, WORD cb, void __far *pfn);
#pragma aux VddRegisterRaw = ".386" "movzx eax,ax" "movzx ecx,cx" "movzx ebx,OurVMHandle" \
    "movzx edi,di" "xor edx,edx" "call dword ptr VDDEntryPoint" "mov edx,eax" "shr edx,16" \
    parm [ax] [cx] [es di] value [dx ax] modify [bx cx di];

static void CallVDD(unsigned fn)
{
    if (VDDEntryPoint)
        VddCallRaw(fn);
}

#if defined(PVLOG) && !defined(UNI_PLANAR)
extern char __far _B000H[];
/* Emulated 6845s can be read back: note every change of registers 0-7 and 9. */
void Probe(const char *sz)
{
    static DWORD o0, o1;
    DWORD a = 0, b = 0;
    int i;
    WORD port = wCard == CARD_CGA && wVideoSel == (WORD)(DWORD)(void __far *)_B000H ? 0x3B4 : wCard == CARD_CGA ? 0x3D0 : 0x3D4;
    for (i = 0; i < 4; i++) { outb(port, (BYTE)i); a = a << 8 | inb(port + 1); }
    for (i = 4; i < 8; i++) { outb(port, (BYTE)i); b = b << 8 | inb(port + 1); }
    if (a == o0 && b == o1) return;
    o0 = a; o1 = b;
    Log(sz, a); Log("   4-7", b);
}
#else
#define Probe(s)
#endif

/*
 * Tells the VDD that the registers are those of Windows now. It takes any card for a
 * VGA: with a CGA or Hercules alone it would keep the 6845's registers to itself.
 */
static void SaveState(void)
{
#ifdef UNI_PLANAR
    /*
     * An EGA's registers cannot be read: prevga.vxd takes them from the BIOS's mode. With
     * another one there the EGA got the clock of 200 lines when it came back to Windows.
     */
    if (wCard == CARD_EGA)
        *(BYTE __far *)(0x40 :> 0x49) = 0x10;
#endif
    if (wCard != CARD_CGA)
        CallVDD(VDD_SAVE_DRIVER_STATE);
}

/* Reads the depth chosen in Control Panel. The size is always the same there. */
static void ReadConfig(void)
{
    static DISPLAYINFO di;
    WORD w = GetPrivateProfileInt("display", "bpp", 0, "system.ini");
    DWORD rc;

    wDpi = GetPrivateProfileInt("display", "dpi", 96, "system.ini");
    if (VDDEntryPoint && !GetPrivateProfileInt("display", "IgnoreRegistry", 0, "system.ini")) {
        rc = VddConfigRaw(VDD_GET_DISPLAY_CONFIG, sizeof(di), &di);
        Log("config rc", rc);
        /* An older VDD does not know this call and returns its number. */
        if (rc == 0) {
            Log("config flags", di.diInfoFlags);
            Log("config bpp", di.diBpp);
            if (!(di.diInfoFlags & REGISTRY_BPP_NOT_VALID) && di.diBpp)
                w = di.diBpp;
            if (!(di.diInfoFlags & REGISTRY_DPI_NOT_VALID) && di.diDPI)
                wDpi = di.diDPI;
        }
    }
    if (w == 24)
        w = 32;
    if (w != 4 && w != 8 && w != 16 && w != 32)
        w = 4;
#if defined(UNICGA) || defined(UNIMDA)
    w = 4;          /* CGA: with more, DOS windows have gray text of single dots. MDA: text only */
#endif
    wBpp = w;
    wPalettized = w == 8;
    Log("bpp", wBpp);
}

/* ------------------------------------------------------------------------ */
/* Full-screen DOS programs.                                                 */

/* The VDD calls this when the screen comes back to Windows. */
#pragma aux RestoreDesktop loadds;
void __far RestoreDesktop(void)
{
    ScreenShow(FALSE);
    Log("RestoreDesktop", 0);
    int_2Fh(STOP_IO_TRAP);
    CardSetMode();
    SaveState();
    CardSetMode();
    /* Set while a DOS program had the screen; the DIB engine draws nothing until it is clear. */
    lpDriverPDevice->deFlags &= ~BUSY;
    ScreenShow(TRUE);
}

/*
 * What windows drew while a DOS program had the screen is lost: USER's RepaintScreen has
 * them do it again. At times USER does not want that call: it tells UserRepaintDisable.
 */
#define USER_REPAINTSCREEN 275
static void (WINAPI *pfnRepaint)(void);
static WORD bNoRepaint, bRepaintDue;

static void Repaint(void)
{
    bRepaintDue = bNoRepaint;
    if (!bNoRepaint && pfnRepaint != NULL)
        pfnRepaint();
}

/* From the interrupt 2Fh hook. */
void __far SwitchToBgnd(void)
{
    if (pfnRepaint == NULL)
        pfnRepaint = (void (WINAPI *)(void))GetProcAddress(GetModuleHandle("USER"),
                                                          MAKEINTRESOURCE(USER_REPAINTSCREEN));
    ScreenShow(FALSE);
    Log("to background", 0);
}

void __far SwitchToFgnd(void)
{
    Log("to foreground", 0);
    if (!wEnabled)
        RestoreDesktop();
    Repaint();
}

void __far *DosGetVect(BYTE n);
#pragma aux DosGetVect = "mov ah,35h" "int 21h" parm [al] value [es bx];
void DosSetVect(BYTE n, void __far *p);
#pragma aux DosSetVect = "mov ah,25h" "push ds" "push es" "pop ds" "int 21h" "pop ds" parm [al] [es dx];

static void HookInt2Fh(void)
{
    WORD sel;
    void __far * __far *pp;
    if (bHooked)
        return;
    sel = AllocCStoDSAlias((__segment)&OldInt2Fh);
    pp = sel :> (WORD)&OldInt2Fh;
    *pp = DosGetVect(0x2F);
    DosSetVect(0x2F, SWHook);
    FreeSelector(sel);
    bHooked = 1;
}

/* ------------------------------------------------------------------------ */

extern const WORD __far awIndex0[16384], __far awIndex1[16384];
WORD wIndexSel;                         /* both halves in one segment */

static BOOL AllocIndex(void)
{
    HGLOBAL h;
    LPBYTE p;

    if (wIndexSel)
        return TRUE;
    h = GlobalAlloc(GMEM_FIXED | GMEM_SHARE, 0x10000L);
    if (!h)
        return FALSE;
    p = GlobalLock(h);
    _fmemcpy(p, awIndex0, 0x8000);
    _fmemcpy(p + 0x8000, awIndex1, 0x8000);
    GlobalPageLock(h);
    wIndexSel = (WORD)((DWORD)p >> 16);
    return TRUE;
}

static BOOL AllocShadow(void)
{
    DWORD cb;

    wPitch = (SCR_CX / 8) * wBpp;
    if (hShadow && wShadowBpp == wBpp)
        return TRUE;
    ScreenShow(FALSE);
    if (hShadow) {
        GlobalPageUnlock(hShadow);
        GlobalFree(hShadow);
        hShadow = 0;
    }
    cb = (DWORD)wPitch * DESK_CY + 64;  /* the MDA reads a little further */
    /* The first selector of a large block reaches all of it. */
    hShadow = GlobalAlloc(GMEM_FIXED | GMEM_ZEROINIT | GMEM_SHARE, cb);
    if (!hShadow)
        return FALSE;
    wShadowSel = (WORD)((DWORD)GlobalLock(hShadow) >> 16);
    GlobalPageLock(hShadow);            /* the mouse interrupt reads it */
    wShadowBpp = wBpp;
    Log("shadow sel", wShadowSel);
    Log("shadow limit", GetSelectorLimit(wShadowSel));
    return TRUE;
}

static void DefaultColors(void)
{
    int i;
    if (wBpp != 8) {                    /* bitmaps of 4 bits need them at any depth */
        _fmemcpy(lpColorTable, aclr4, sizeof(aclr4));
    } else if (wBpp == 8) {
        _fmemset(lpColorTable, 0, 256 * 4);
        for (i = 10; i < 246; i++)
            ((DIBColorEntry FAR *)lpColorTable)[i].dceFlags = NONSTATIC;
        _fmemcpy(lpColorTable, aclr4, 8 * 4);
        _fmemcpy(lpColorTable + 8, aclr8, 2 * 4);
        _fmemcpy(lpColorTable + 246, aclr8 + 2, 2 * 4);
        _fmemcpy(lpColorTable + 248, aclr4 + 8, 8 * 4);
    }
}

UINT WINAPI __loadds Enable(LPVOID lpDevice, UINT style, LPSTR lpDeviceType,
                            LPSTR lpOutputFile, LPVOID lpStuff)
{
    if (!(style & 1)) {
        LPDIBENGINE pde = lpDevice;
        LPBITMAPINFO pbi;

        Log("Enable, reenabling", bReEnabling);
        lpDriverPDevice = lpDevice;
        if (!AllocIndex() || !AllocShadow())
            return 0;

        CallVDD(VDD_PRE_MODE_CHANGE);
        if (!bHooked)
            CardFind();                 /* stops the VDD's port trapping, too */
        Probe("before mode");
        CardSetMode();
        Probe("after mode");
        if (VDDEntryPoint)
            Log("VDD register", VddRegisterRaw(VDD_DRIVER_REGISTER,
                                               LINE_BYTES * DESK_CY, RestoreDesktop));
        Probe("registered");
        CallVDD(VDD_POST_MODE_CHANGE);
        Probe("post mode");
        SaveState();
        Probe("saved");
        /* The VDD reads registers and writes them back, but an EGA's cannot be read. */
        int_2Fh(STOP_IO_TRAP);
        CardSetMode();
        Log("card", wCard);
        Log("lines", wViewCY);

        DIB_Enable(lpDevice, style, lpDeviceType, lpOutputFile, lpStuff);
        if (wPalettized)
            DIB_SetPaletteTranslateExt(NULL, lpDriverPDevice);

        pbi = (LPVOID)((LPBYTE)lpDevice + wDibPdevSize);
        _fmemset(&pbi->bmiHeader, 0, sizeof(pbi->bmiHeader));
        pbi->bmiHeader.biSize     = sizeof(pbi->bmiHeader);
        pbi->bmiHeader.biWidth    = SCR_CX;
        pbi->bmiHeader.biHeight   = DESK_CY;
        pbi->bmiHeader.biPlanes   = 1;
        pbi->bmiHeader.biBitCount = wBpp;
        lpColorTable = pbi->bmiColors;
        if (!bReEnabling)
            DefaultColors();

        pde->deType         = TYPE_DIBENG;
        pde->deFlags        = MINIDRIVER | VRAM | (wPalettized ? PALETTIZED : 0) |
                              (wBpp == 16 ? FIVE6FIVE : 0);
        pde->deWidth        = SCR_CX;
        pde->deHeight       = DESK_CY;
        pde->deWidthBytes   = wPitch;
        pde->deDeltaScan    = wPitch;
        pde->dePlanes       = 1;
        pde->deBitsPixel    = (BYTE)wBpp;
        pde->deReserved1    = 0;
        pde->delpPDevice    = 0;
        pde->deBitsOffset   = 0;
        pde->deBitsSelector = wShadowSel;
        pde->deBitmapInfo   = pbi;
        pde->deVersion      = VER_DIBENG;
        pde->deBeginAccess  = BeginAccess;
        pde->deEndAccess    = EndAccess;

        ScreenInit();
        if (!bHooked)
            HookInt2Fh();
        ScreenShow(TRUE);
        Probe("enabled");
        Log("Enable done", 0);
        return 1;
    } else {
        LPGDIINFO p = lpDevice;

        _fmemset(p, 0, sizeof(GDIINFO));
        DIB_Enable(lpDevice, style, lpDeviceType, lpOutputFile, lpStuff);
        p->dpVersion    = 0x0400;
        p->dpTechnology = 1;                    /* raster display */
        p->dpHorzSize   = 208;
        p->dpVertSize   = 156;
        p->dpPlanes     = 1;
        p->dpNumFonts   = 0;
        p->dpHorzRes    = SCR_CX;
        p->dpVertRes    = DESK_CY;
        p->dpMLoWin.xcoord = 2080;     p->dpMLoWin.ycoord = 1560;
        p->dpMLoVpt.xcoord = SCR_CX;   p->dpMLoVpt.ycoord = -DESK_CY;
        p->dpMHiWin.xcoord = 20800;    p->dpMHiWin.ycoord = 15600;
        p->dpMHiVpt.xcoord = SCR_CX;   p->dpMHiVpt.ycoord = -DESK_CY;
        p->dpELoWin.xcoord = 325;      p->dpELoWin.ycoord = 325;
        p->dpELoVpt.xcoord = 254;      p->dpELoVpt.ycoord = -254;
        p->dpEHiWin.xcoord = 1625;     p->dpEHiWin.ycoord = 1625;
        p->dpEHiVpt.xcoord = 127;      p->dpEHiVpt.ycoord = -127;
        p->dpTwpWin.xcoord = 2340;     p->dpTwpWin.ycoord = 2340;
        p->dpTwpVpt.xcoord = 127;      p->dpTwpVpt.ycoord = -127;
        p->dpLogPixelsX = wDpi;
        p->dpLogPixelsY = wDpi;
        p->dpBitsPixel  = wBpp;
        p->dpDCManage   = DC_IgnoreDFNP;
        /* Without C1_REINIT_ABLE, Windows 98 lists no depth but the present one. */
        p->dpCaps1     |= C1_COLORCURSOR | C1_REINIT_ABLE | C1_BYTE_PACKED |
                          C1_GLYPH_INDEX | C1_SLOW_CARD;
#ifdef UNIMDA
        p->dpCaps1     &= ~C1_GLYPH_INDEX;      /* we want to see characters */
#endif
        p->dpText      |= TC_CP_STROKE | TC_RA_ABLE;
        p->dpRaster    |= RC_DIBTODEV;
        p->dpNumBrushes = -1;
        wDibPdevSize = p->dpDEVICEsize;
        /* Room for 256 colors at any depth: the depth may change, the record stays. */
        p->dpDEVICEsize += sizeof(BITMAPINFOHEADER) + 8 + 256 * 4;
        if (wBpp == 8) {
            p->dpNumPens     = 16;
            p->dpNumColors   = 20;
            p->dpNumPalReg   = 256;
            p->dpPalReserved = 20;
            p->dpColorRes    = 18;
            p->dpRaster     |= RC_PALETTE | RC_SAVEBITMAP;
        } else if (wBpp == 4) {
            p->dpNumPens = p->dpNumColors = 16;
        } else {
            p->dpNumPens = p->dpNumColors = -1;
        }
        Log("GDIINFO, pdevice size", p->dpDEVICEsize);
        return sizeof(GDIINFO);
    }
}

/*
 * New settings without a restart: only between 8, 16 and 32 bits. For 4 bits the INF
 * names a second copy of the driver, so that Windows restarts.
 */
UINT WINAPI __loadds ReEnable(LPVOID lpDevice, LPGDIINFO lpInfo)
{
    WORD old = wBpp, rc;

    Log("ReEnable", old);
    ReadConfig();
    bReEnabling = old == wBpp;
    ScreenShow(FALSE);
    rc = Enable(lpDevice, 0, NULL, NULL, NULL);
    if (!rc) {
        wBpp = old;
        wPalettized = old == 8;
        Enable(lpDevice, 0, NULL, NULL, NULL);
    } else {
        Enable(lpInfo, 1, NULL, NULL, NULL);
    }
    bReEnabling = 0;
    return rc;
}

UINT WINAPI __loadds Disable(LPVOID lpDevice)
{
    LPDIBENGINE pde = lpDevice;

    ScreenShow(FALSE);
    pde->deFlags |= BUSY;
    CardLeave();
    int_2Fh(START_IO_TRAP);
    CallVDD(VDD_DRIVER_UNREGISTER);
    int_10h(3);
    if (bHooked) {
        DosSetVect(0x2F, OldInt2Fh);
        bHooked = 0;
    }
    return 1;
}

UINT WINAPI __loadds SetPalette(UINT wStart, UINT wNum, LPVOID lpPal)
{
    DIB_SetPaletteExt(wStart, wNum, lpPal, lpDriverPDevice);
    if (wBpp == 8) {
        ScreenInit();
        ScreenUpdateAll();
    }
    return 0;
}

/* USER asks whether we have a better version of one of its resources. */
DWORD WINAPI __loadds GetDriverResourceID(WORD wResID, LPSTR lpResType)
{
    (void)lpResType;
    return wResID == 3 && wDpi != 96 ? 2003 : wResID;
}

VOID WINAPI __loadds UserRepaintDisable(BOOL bDisable)
{
    bNoRepaint = bDisable;
    if (!bDisable && bRepaintDue)
        Repaint();
}

#pragma aux ValidateMode loadds;
UINT WINAPI __loadds ValidateMode(DISPVALMODE FAR *p)
{
    if (p->dvmXRes != SCR_CX || p->dvmYRes != FULL_CY)
        return VALMODE_NO_NOMEM;
#if defined(UNICGA) || defined(UNIMDA)
    if (p->dvmBpp != 4)
#else
    if (p->dvmBpp != 4 && p->dvmBpp != 8 && p->dvmBpp != 16 &&
        p->dvmBpp != 24 && p->dvmBpp != 32)
#endif
        return VALMODE_NO_NODAC;
    return VALMODE_YES;
}

/* Escapes. PreVGA UniConfig asks which driver runs; the rest is for the DIB engine. */
LONG WINAPI __loadds Control(LPVOID lpDevice, UINT fn, LPVOID lpIn, LPVOID lpOut)
{
#if defined(UNIEGA)
#define NUMBER 0
#elif defined(UNISEGA)
#define NUMBER 1
#elif defined(UNICGA)
#define NUMBER 2
#elif defined(UNIPCP)
#define NUMBER 3
#elif defined(UNITGA)
#define NUMBER 4
#elif defined(UNIHERC)
#define NUMBER 5
#else
#define NUMBER 6
#endif
    if (fn == QUERYESCSUPPORT && lpIn != NULL && *(WORD FAR *)lpIn == PV_QUERY)
        return PV_ANSWER + NUMBER;
    return DIB_Control(lpDevice, fn, lpIn, lpOut);
}

WORD WINAPI __loadds PvSetCursor(CURSORSHAPE FAR *lpCursor)
{
    ScreenSetPointer(lpCursor);
    return 1;
}

/* The DLL's entry point; DS is ours already. */
#pragma aux DriverInit parm [cx] [di] [es si]
UINT FAR DriverInit(UINT cbHeap, UINT hModule, LPSTR lpCmdLine)
{
    (void)cbHeap; (void)hModule; (void)lpCmdLine;
    GlobalSmartPageLock((__segment)pText);
    Log("DriverInit", hModule);
    VDDEntryPoint = (DWORD)int_2F_GetEP(0x1684, 10);
    OurVMHandle   = int_2F_GetVMID(0x1683);
    Log("VDD entry", VDDEntryPoint);
    ReadConfig();
#ifdef SCR_CY
    /* Only now: the size must stay while Windows runs. */
    if (!GetPrivateProfileInt("PreVGA", "Scroll", 1, "system.ini"))
        wDeskCY = SCR_CY;
#endif
    return 1;
}
