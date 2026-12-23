/*
 * Full-screen text and DOS programs (Alt+Enter) on a real EGA, Windows NT 4.0.
 * Included by uniega.c.
 *
 * NT 4.0 shows full screens through a "VGA compatible" miniport. Its own one does
 * not start on an EGA, so ours takes that part: it offers text modes, draws the
 * console's font and cursor, and saves and restores the card for DOS programs.
 *
 * An EGA's registers cannot be read. The port accesses of a DOS program are
 * therefore trapped and noted here (hw->Fs) on their way to the card.
 *
 * NT's DOS box imitates a VGA: the state it hands over, and the one it expects
 * back, are a VGA's, with 400 lines. FsFromVga and FsToVga translate; only the
 * timings below, all from the IBM EGA's BIOS, are ever sent to the monitor.
 */

#define FS_TEXT_350     1       /* hw->TextMode; 0 is the desktop */
#define FS_TEXT_400     2       /* "720x400": 25, 28 or 50 lines, fonts shortened */

/*
 * The modes in the order reported: "720x400" text, 640x350 text, the desktop.
 * win32k wants to see both text modes but always asks for number 0: it takes the
 * number from a field that the console leaves empty.
 */
#define FS_DESKTOP      2
#define FS_NUM_MODES    3

/* ConfigInfo->Length on NT 4.0 (3.51: 48h, 3.1: 38h). The WDK's macro is wrong. */
#define FS_NT4_CONFIG   0x60

#define FS_TEXT_PHYS    0x000B8000
#define FS_TEXT_LENGTH  0x00008000
#define FS_WINDOW       0x000A0000
#define FS_WINDOW_SIZE  0x00020000
#define FS_PLANE        0x00010000

/*
 * Layout of the saved state, the same as the DOS box uses: the header (NT 4.0's is
 * 156 bytes, two fields shorter than the WDK's), the registers and the four planes.
 */
#define FS_HEADER       FIELD_OFFSET(VIDEO_HARDWARE_STATE_HEADER, VesaInfoOffset)
#define FS_OFF_SEQ      FS_HEADER
#define FS_OFF_CRTC     (FS_OFF_SEQ + 5)
#define FS_OFF_GC       (FS_OFF_CRTC + 25)
#define FS_OFF_AC       (FS_OFF_GC + 9)
#define FS_OFF_DAC      (FS_OFF_AC + 21)
#define FS_OFF_LATCH    (FS_OFF_DAC + 768)
#define FS_OFF_PLANES   (FS_OFF_LATCH + 4)
#define FS_STATE_SIZE   (FS_OFF_PLANES + 4 * FS_PLANE)

static const EGA_REGS FsText80 = {      /* mode 3, 80x25, 350 lines */
    0xA7,
    { 0x03, 0x01, 0x03, 0x00, 0x03 },
    { 0x5B, 0x4F, 0x53, 0x37, 0x51, 0x5B, 0x6C, 0x1F, 0x00, 0x0D, 0x0B, 0x0C,
      0x00, 0x00, 0x00, 0x00, 0x5E, 0x2B, 0x5D, 0x28, 0x0F, 0x5E, 0x0A, 0xA3, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0E, 0x00, 0xFF },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3A, 0x3B,
      0x3C, 0x3D, 0x3E, 0x3F, 0x08, 0x00, 0x0F, 0x00, 0x00 }
};

/* Timings only: Misc, Seq[1] and Crtc 0-7, 10h, 11h, 15h and 16h are used. */
typedef struct _FS_TIMING { UCHAR Misc, Clocking, H[8], V[4]; } FS_TIMING;
static const FS_TIMING FsTiming[8] = {
    /* 350 lines: text 80, text 40, graphics 640, graphics 320 */
    { 0xA7, 0x01, { 0x5B, 0x4F, 0x53, 0x37, 0x51, 0x5B, 0x6C, 0x1F }, { 0x5E, 0x2B, 0x5E, 0x0A } },
    { 0xA7, 0x0B, { 0x2D, 0x27, 0x2B, 0x2D, 0x28, 0x6D, 0x6C, 0x1F }, { 0x5E, 0x2B, 0x5E, 0x0A } },
    { 0xA7, 0x01, { 0x5B, 0x4F, 0x53, 0x37, 0x52, 0x00, 0x6C, 0x1F }, { 0x5E, 0x2B, 0x5F, 0x0A } },
    { 0xA7, 0x0B, { 0x2D, 0x27, 0x2B, 0x2D, 0x28, 0x6D, 0x6C, 0x1F }, { 0x5E, 0x2B, 0x5F, 0x0A } },
    /* 200 lines, in the same order */
    { 0x23, 0x01, { 0x70, 0x4F, 0x5C, 0x2F, 0x5F, 0x07, 0x04, 0x11 }, { 0xE1, 0x24, 0xE0, 0xF0 } },
    { 0x23, 0x0B, { 0x37, 0x27, 0x2D, 0x37, 0x31, 0x15, 0x04, 0x11 }, { 0xE1, 0x24, 0xE0, 0xF0 } },
    { 0x23, 0x01, { 0x70, 0x4F, 0x59, 0x2D, 0x5E, 0x06, 0x04, 0x11 }, { 0xE0, 0x23, 0xDF, 0xEF } },
    { 0x23, 0x0B, { 0x37, 0x27, 0x2D, 0x37, 0x30, 0x14, 0x04, 0x11 }, { 0xE1, 0x24, 0xE0, 0xF0 } }
};

/* Volatile, or the compiler calls memcpy, which there is none of here. */
static VOID FsCopy(UCHAR *d, const UCHAR *s, ULONG n)
{
    volatile UCHAR *v = d;
    while (n--) *v++ = *s++;
}

static VOID FsReg(PHW_DEVICE_EXTENSION hw, ULONG port, UCHAR index, UCHAR value)
{
    VideoPortWritePortUchar(hw->IoBase + port, index);
    VideoPortWritePortUchar(hw->IoBase + port + 1, value);
}

/* Sends all the noted registers to the card. */
static VOID FsLoadCard(PHW_DEVICE_EXTENSION hw)
{
    PUCHAR io = hw->IoBase;
    FS_STATE *s = &hw->Fs;
    ULONG i;

    if (hw->AtiIo != NULL) {            /* an EGA's clocks */
        VideoPortWritePortUchar(hw->AtiIo, 0xBE);
        VideoPortWritePortUchar(hw->AtiIo + 1, hw->AtiBe);
    }
    FsReg(hw, P_SEQ, 0, 0x01);
    VideoPortWritePortUchar(io + P_MISC_W, s->Misc);
    for (i = 1; i < 5; i++)
        FsReg(hw, P_SEQ, (UCHAR)i, s->Seq[i]);
    FsReg(hw, P_SEQ, 0, 0x03);
    FsReg(hw, P_CRTC, 0x11, (UCHAR)(s->Crtc[0x11] & 0x7F));
    for (i = 0; i < 25; i++)
        FsReg(hw, P_CRTC, (UCHAR)i, s->Crtc[i]);
    for (i = 0; i < 9; i++)
        FsReg(hw, P_GC, (UCHAR)i, s->Gc[i]);
    VideoPortReadPortUchar(io + P_STAT);
    for (i = 0; i < 21; i++) {
        VideoPortWritePortUchar(io + P_AC, (UCHAR)i);
        VideoPortWritePortUchar(io + P_AC, s->Ac[i]);
    }

    /* The index registers, and which half of the attribute port is next. */
    VideoPortWritePortUchar(io + P_SEQ, s->SeqIx);
    VideoPortWritePortUchar(io + P_CRTC, s->CrtcIx);
    VideoPortWritePortUchar(io + P_GC, s->GcIx);
    VideoPortWritePortUchar(io + P_AC, s->AcIx);
    if (!s->AcData)
        VideoPortReadPortUchar(io + P_STAT);
}

/* Opens A0000 to one plane, for reading and writing; FsPlaneEnd undoes it. */
static VOID FsPlane(PHW_DEVICE_EXTENSION hw, ULONG plane)
{
    FsReg(hw, P_SEQ, 2, (UCHAR)(1 << plane));
    FsReg(hw, P_SEQ, 4, 0x06);
    FsReg(hw, P_GC, 1, 0x00);
    FsReg(hw, P_GC, 3, 0x00);
    FsReg(hw, P_GC, 4, (UCHAR)plane);
    FsReg(hw, P_GC, 5, 0x00);
    FsReg(hw, P_GC, 6, 0x05);
    FsReg(hw, P_GC, 8, 0xFF);
}

static VOID FsPlaneEnd(PHW_DEVICE_EXTENSION hw)
{
    static const UCHAR gc[6] = { 1, 3, 4, 5, 6, 8 };
    ULONG i;
    FsReg(hw, P_SEQ, 2, hw->Fs.Seq[2]);
    FsReg(hw, P_SEQ, 4, hw->Fs.Seq[4]);
    for (i = 0; i < 6; i++)
        FsReg(hw, P_GC, gc[i], hw->Fs.Gc[gc[i]]);
    VideoPortWritePortUchar(hw->IoBase + P_SEQ, hw->Fs.SeqIx);
    VideoPortWritePortUchar(hw->IoBase + P_GC, hw->Fs.GcIx);
}

static PUCHAR FsMapWindow(PHW_DEVICE_EXTENSION hw)
{
    PHYSICAL_ADDRESS phys;
    phys.LowPart = FS_WINDOW;
    phys.HighPart = 0;
    return (PUCHAR)VideoPortGetDeviceBase(hw, phys, FS_WINDOW_SIZE, FALSE);
}

/* The noted registers become those of the plain text mode. */
static VOID FsNoteText(PHW_DEVICE_EXTENSION hw)
{
    FS_STATE *s = &hw->Fs;

    EgaZero(s, sizeof(*s));
    s->Misc = FsText80.Misc;
    FsCopy(s->Seq,  FsText80.Seq,  5);
    FsCopy(s->Crtc, FsText80.Crtc, 25);
    FsCopy(s->Gc,   FsText80.Gc,   9);
    FsCopy(s->Ac,   FsText80.Ac,   21);
    s->AcIx = 0x20;
}

static VOID FsSetText(PHW_DEVICE_EXTENSION hw, ULONG mode, BOOLEAN bClear)
{
    PUCHAR win;
    ULONG i;

    FsNoteText(hw);
    FsLoadCard(hw);
    hw->TextMode = mode;
    if (bClear && (win = FsMapWindow(hw)) != NULL) {
        for (i = 0; i < FS_TEXT_LENGTH; i += 2)
            VideoPortWriteRegisterUshort(
                (PUSHORT)(win + FS_TEXT_PHYS - FS_WINDOW + i), 0x0720);
        VideoPortFreeDeviceBase(hw, win);
    }
}

/* ------------------------------------------------------------------------ */
/* Fonts. A VGA has 400 lines for text and an EGA 350, seven eighths of that.  */

static ULONG FsShortHeight(ULONG h)
{
    return h == 16 ? 14 : h == 14 ? 12 : h == 8 ? 7 : (h * 7 + 7) / 8;
}

/* One row of a character shortened from h to n rows. */
static UCHAR FsShortRow(const UCHAR *ch, ULONG h, ULONG n, ULONG row)
{
    if (n == h)
        return ch[row];
    if (h - n == 2)                     /* the outer rows are empty, or repeat */
        return ch[row + 1];
    if (h == 8 && row == 6)             /* keep the tails of g, p and y */
        return (UCHAR)(ch[6] | ch[7]);
    return ch[row * h / n];
}

static VP_STATUS FsLoadFont(PHW_DEVICE_EXTENSION hw, PVIDEO_LOAD_FONT_INFORMATION f,
                            ULONG cb)
{
    const ULONG head = FIELD_OFFSET(VIDEO_LOAD_FONT_INFORMATION, Font);
    ULONG h, n, i, j, last;
    PUCHAR win;

    if (!hw->TextMode || cb < head)
        return ERROR_INVALID_PARAMETER;
    h = f->HeightInPixels;
    if (f->WidthInPixels != 8 || h < 4 || h > 16 || f->FontSize != 256 * h ||
        cb - head < 256 * h)
        return ERROR_INVALID_PARAMETER;
    n = hw->TextMode == FS_TEXT_400 ? FsShortHeight(h) : h;

    win = FsMapWindow(hw);
    if (win == NULL)
        return ERROR_NOT_ENOUGH_MEMORY;
    FsPlane(hw, 2);
    for (i = 0; i < 256; i++)
        for (j = 0; j < 32; j++)
            VideoPortWriteRegisterUchar(win + i * 32 + j,
                (UCHAR)(j < n ? FsShortRow(f->Font + i * h, h, n, j) : 0));
    FsPlaneEnd(hw);
    VideoPortFreeDeviceBase(hw, win);

    last = (hw->TextMode == FS_TEXT_400 ? 400 : 350) / h * n - 1;
    hw->FontHeight = n;
    hw->Fs.Crtc[0x09] = (UCHAR)(n - 1);
    hw->Fs.Crtc[0x12] = (UCHAR)last;
    hw->Fs.Crtc[0x07] = (UCHAR)((hw->Fs.Crtc[0x07] & ~0x02) | (last >> 8 & 1) << 1);
    FsReg(hw, P_CRTC, 0x09, hw->Fs.Crtc[0x09]);
    FsReg(hw, P_CRTC, 0x12, hw->Fs.Crtc[0x12]);
    FsReg(hw, P_CRTC, 0x07, hw->Fs.Crtc[0x07]);
    return NO_ERROR;
}

/* ------------------------------------------------------------------------ */
/* The text cursor. An EGA stops it before the end row; 0 = the last row too.  */

static VOID FsShowCursor(PHW_DEVICE_EXTENSION hw)
{
    ULONG h = (ULONG)hw->Fs.Crtc[0x09] + 1, start, end, full;

    /* The console counts in the rows of its own font, 16 or 8. */
    full  = h > 8 ? 16 : 8;
    start = hw->Cursor.Height;
    end   = hw->Cursor.Width;
    if (end >= full) end = full - 1;
    if (start > end) start = end;
    start = start * h / full;
    end   = end * h / full + 1;
    if (end >= h) end = 0;
    if (start == 0) end = h - 1;        /* 0 to 0 would be a single row */
    if (!hw->Cursor.Enable) {           /* below the character: nothing to see */
        start = 0x1F;
        end   = 0x1E;
    }
    hw->Fs.Crtc[0x0A] = (UCHAR)start;
    hw->Fs.Crtc[0x0B] = (UCHAR)end;
    FsReg(hw, P_CRTC, 0x0A, (UCHAR)start);
    FsReg(hw, P_CRTC, 0x0B, (UCHAR)end);
}

static VOID FsMoveCursor(PHW_DEVICE_EXTENSION hw)
{
    ULONG at = (ULONG)hw->Cursor.Row * ((ULONG)hw->Fs.Crtc[0x01] + 1) +
               hw->Cursor.Column;
    hw->Fs.Crtc[0x0E] = (UCHAR)(at >> 8);
    hw->Fs.Crtc[0x0F] = (UCHAR)at;
    FsReg(hw, P_CRTC, 0x0E, (UCHAR)(at >> 8));
    FsReg(hw, P_CRTC, 0x0F, (UCHAR)at);
}

/* ------------------------------------------------------------------------ */
/* Trapped port accesses of a DOS program.                                   */

static VOID FsOut(PHW_DEVICE_EXTENSION hw, ULONG port, UCHAR v)
{
    FS_STATE *s = &hw->Fs;

    if (port - 0x1CE < 2 && hw->AtiIo != NULL)
        VideoPortWritePortUchar(hw->AtiIo + port - 0x1CE, v);
    port -= 0x3C0;
    if (port >= 0x20)
        return;
    VideoPortWritePortUchar(hw->IoBase + port, v);
    switch (port) {
    case P_AC:
    case P_AC + 1:                      /* an EGA answers at both */
        if (!s->AcData)
            s->AcIx = v;
        else if ((s->AcIx & 0x1F) < 21)
            s->Ac[s->AcIx & 0x1F] = v;
        s->AcData = (BOOLEAN)!s->AcData;
        break;
    case P_MISC_W:   s->Misc = v;    break;
    case P_SEQ:      s->SeqIx = v;   break;
    case P_SEQ + 1:  if (s->SeqIx < 5)   s->Seq[s->SeqIx] = v;    break;
    case P_GC:       s->GcIx = v;    break;
    case P_GC + 1:   if (s->GcIx < 9)    s->Gc[s->GcIx] = v;      break;
    case P_CRTC:     s->CrtcIx = v;  break;
    case P_CRTC + 1: if (s->CrtcIx < 25) s->Crtc[s->CrtcIx] = v;  break;
    }
}

static UCHAR FsIn(PHW_DEVICE_EXTENSION hw, ULONG port)
{
    if (port - 0x1CE < 2 && hw->AtiIo != NULL)
        return VideoPortReadPortUchar(hw->AtiIo + port - 0x1CE);
    port -= 0x3C0;
    if (port >= 0x20)
        return 0xFF;
    if (port == P_STAT)
        hw->Fs.AcData = FALSE;
    if (port == 0x0C)                   /* 3CC: the DOS box asks it whether the */
        return hw->Fs.Misc;             /* card is colour, an EGA cannot say    */
    return VideoPortReadPortUchar(hw->IoBase + port);
}

static VP_STATUS FsPortUchar(ULONG_PTR ctx, ULONG port, UCHAR mode, PUCHAR data)
{
    PHW_DEVICE_EXTENSION hw = (PHW_DEVICE_EXTENSION)ctx;
    if (mode & EMULATOR_WRITE_ACCESS)
        FsOut(hw, port, *data);
    else
        *data = FsIn(hw, port);
    return NO_ERROR;
}

static VP_STATUS FsPortUshort(ULONG_PTR ctx, ULONG port, UCHAR mode, PUSHORT data)
{
    PHW_DEVICE_EXTENSION hw = (PHW_DEVICE_EXTENSION)ctx;
    if (mode & EMULATOR_WRITE_ACCESS) {
        FsOut(hw, port, (UCHAR)*data);
        FsOut(hw, port + 1, (UCHAR)(*data >> 8));
    } else {
        UCHAR low = FsIn(hw, port);
        *data = (USHORT)(low | (USHORT)FsIn(hw, port + 1) << 8);
    }
    return NO_ERROR;
}

static VP_STATUS FsPortUcharString(ULONG_PTR ctx, ULONG port, UCHAR mode,
                                   PUCHAR data, ULONG count)
{
    while (count--)
        FsPortUchar(ctx, port, mode, data++);
    return NO_ERROR;
}

static VP_STATUS FsPortUshortString(ULONG_PTR ctx, ULONG port, UCHAR mode,
                                    PUSHORT data, ULONG count)
{
    while (count--)
        FsPortUshort(ctx, port, mode, data++);
    return NO_ERROR;
}

#define FS_RW (EMULATOR_READ_ACCESS | EMULATOR_WRITE_ACCESS)
static EMULATOR_ACCESS_ENTRY FsPorts[] = {
    { 0x3C0, 0x20, Uchar,  FS_RW, FALSE, (PVOID)FsPortUchar },
    { 0x3C0, 0x20, Uchar,  FS_RW, TRUE,  (PVOID)FsPortUcharString },
    { 0x3C0, 0x10, Ushort, FS_RW, FALSE, (PVOID)FsPortUshort },
    { 0x3C0, 0x10, Ushort, FS_RW, TRUE,  (PVOID)FsPortUshortString },
    /* The BIOS of an ATI EGA Wonder 800+ sets no graphics mode without these. */
    { 0x1CE, 2,    Uchar,  FS_RW, FALSE, (PVOID)FsPortUchar },
    { 0x1CE, 1,    Ushort, FS_RW, FALSE, (PVOID)FsPortUshort }
};
#define FS_ATI_PORTS 2                  /* the last ones, for that card only */

/* ------------------------------------------------------------------------ */
/* Saving and restoring the card for a DOS program.                          */

static ULONG FsLastLine(const UCHAR *crtc)
{
    return crtc[0x12] | (crtc[0x07] & 0x02) << 7 | (crtc[0x07] & 0x40) << 3;
}

/*
 * The registers in *s are a VGA's; make them an EGA's. Returns the height of the
 * characters in the VGA's font if it is to be shortened, else 0.
 */
static ULONG FsFromVga(FS_STATE *s)
{
    const FS_TIMING *t;
    BOOLEAN bGraphics = (BOOLEAN)(s->Gc[6] & 1);
    ULONG lines = FsLastLine(s->Crtc) + 1, h = (s->Crtc[0x09] & 0x1F) + 1;
    ULONG n = h, i, start, end, shorten = 0;

    if (s->Crtc[0x09] & 0x80)
        lines /= 2;                     /* a VGA shows 200 lines twice */
    else if (bGraphics && h == 2 && (s->Crtc[0x17] & 3) == 3) {
        lines /= 2;
        h = n = 1;
    }
    if (!bGraphics && lines > 350) {
        shorten = h;
        n = FsShortHeight(h);
        lines = lines / h * n;
    }
    if (lines > 350)
        lines = 350;
    if (lines == 0)
        lines = 1;

    t = &FsTiming[(lines <= 200 ? 4 : 0) + (bGraphics ? 2 : 0) +
                  (s->Crtc[0x01] < 60 ? 1 : 0)];
    s->Misc = t->Misc;
    s->Seq[1] = t->Clocking;
    s->Seq[4] = (UCHAR)(bGraphics ? (s->Seq[4] & 0x04) | 0x02 : 0x03);
    for (i = 0; i < 8; i++)
        s->Crtc[i] = t->H[i];
    s->Crtc[0x08] &= 0x1F;
    s->Crtc[0x09] = (UCHAR)(n - 1);
    s->Crtc[0x10] = t->V[0];
    s->Crtc[0x11] = t->V[1];
    s->Crtc[0x15] = t->V[2];
    s->Crtc[0x16] = t->V[3];
    lines--;
    s->Crtc[0x07] = (UCHAR)((s->Crtc[0x07] & ~0x02) | (lines >> 8 & 1) << 1);
    s->Crtc[0x12] = (UCHAR)lines;
    s->Crtc[0x14] &= 0x1F;
    if (!bGraphics) {
        if (s->Crtc[0x0A] & 0x20) {     /* a VGA can switch the cursor off */
            s->Crtc[0x0A] = 0x1F;
            s->Crtc[0x0B] = 0x1E;
        } else {
            start = (s->Crtc[0x0A] & 0x1F) * n / h;
            end   = (s->Crtc[0x0B] & 0x1F) * n / h + 1;
            s->Crtc[0x0A] = (UCHAR)start;
            s->Crtc[0x0B] = (UCHAR)(start == 0 ? n - 1 : end >= n ? 0 : end);
        }
        s->Ac[0x13] = 0;                /* characters are 8 dots wide, not 9 */
    }
    s->Gc[5] &= 0x3F;
    s->Ac[0x10] &= 0x0F;
    if (lines >= 200)
        s->Ac[0x11] = 0;                /* no border in the 350-line modes */
    s->Ac[0x14] = 0;
    return shorten;
}

/* The other way round, for NT's DOS box in a window. */
static VOID FsToVga(FS_STATE *s)
{
    static const UCHAR h80[8] = { 0x5F, 0x4F, 0x50, 0x82, 0x55, 0x81, 0xBF, 0x1F };
    static const UCHAR h40[8] = { 0x2D, 0x27, 0x28, 0x90, 0x2B, 0xA0, 0xBF, 0x1F };
    BOOLEAN bGraphics = (BOOLEAN)(s->Gc[6] & 1);
    ULONG last = s->Crtc[0x12] | (s->Crtc[0x07] & 0x02) << 7;
    ULONG h = (s->Crtc[0x09] & 0x1F) + 1, i;
    BOOLEAN b200 = (BOOLEAN)(last < 200);
    const UCHAR *t = s->Crtc[0x01] < 60 ? h40 : h80;

    if (b200) {
        last = last * 2 + 1;
        s->Crtc[0x09] |= 0x80;
    }
    for (i = 0; i < 8; i++)
        s->Crtc[i] = t[i];
    s->Crtc[0x07] = (UCHAR)(0x1D | (last >> 8 & 1) << 1);
    s->Crtc[0x09] |= 0x40;
    s->Crtc[0x10] = (UCHAR)(b200 ? 0x9C : 0x83);
    s->Crtc[0x11] = (UCHAR)(b200 ? 0x8E : 0x85);
    s->Crtc[0x12] = (UCHAR)last;
    s->Crtc[0x15] = (UCHAR)(b200 ? 0x96 : 0x63);
    s->Crtc[0x16] = (UCHAR)(b200 ? 0xB9 : 0xBA);
    s->Misc = (UCHAR)(b200 ? 0x63 : 0xA3);
    s->Seq[1] &= 0x09;
    s->Seq[4] &= 0x06;
    if (!bGraphics) {
        if ((ULONG)(s->Crtc[0x0A] & 0x1F) >= h) {
            s->Crtc[0x0A] = 0x20;
            s->Crtc[0x0B] = 0;
        } else {
            i = s->Crtc[0x0B] & 0x1F;
            s->Crtc[0x0B] = (UCHAR)(i == 0 || i > h ? h - 1 : i - 1);
        }
    }
}

#define FS_PORT(p) ((p) - 0x3B0)

static VP_STATUS FsSave(PHW_DEVICE_EXTENSION hw, PVIDEO_HARDWARE_STATE hs, ULONG cb)
{
    PVIDEO_HARDWARE_STATE_HEADER h;
    PUCHAR base, win;
    FS_STATE s;
    ULONG i, p, size;

    if (cb < sizeof(VIDEO_HARDWARE_STATE) || hs->StateLength < FS_STATE_SIZE)
        return ERROR_INSUFFICIENT_BUFFER;
    h = hs->StateHeader;
    base = (PUCHAR)h;
    EgaZero(base, FS_OFF_PLANES);

    s = hw->Fs;
    if (s.Seq[4] & 1) {                 /* text: the program may move the cursor */
        for (i = 0x0C; i <= 0x0F; i++) {
            VideoPortWritePortUchar(hw->IoBase + P_CRTC, (UCHAR)i);
            s.Crtc[i] = VideoPortReadPortUchar(hw->IoBase + P_CRTC + 1);
        }
    }
    FsToVga(&s);

    h->Length = FS_HEADER;
    h->PortValue[FS_PORT(0x3C0)] = s.AcIx;
    h->PortValue[FS_PORT(0x3C2)] = s.Misc;
    h->PortValue[FS_PORT(0x3CC)] = s.Misc;
    h->PortValue[FS_PORT(0x3C4)] = s.SeqIx;
    h->PortValue[FS_PORT(0x3C6)] = 0xFF;
    h->PortValue[FS_PORT(0x3CE)] = s.GcIx;
    h->PortValue[FS_PORT(0x3D4)] = s.CrtcIx;
    h->AttribIndexDataState  = s.AcData;
    h->BasicSequencerOffset  = FS_OFF_SEQ;
    h->BasicCrtContOffset    = FS_OFF_CRTC;
    h->BasicGraphContOffset  = FS_OFF_GC;
    h->BasicAttribContOffset = FS_OFF_AC;
    h->BasicDacOffset        = FS_OFF_DAC;
    h->BasicLatchesOffset    = FS_OFF_LATCH;
    h->PlaneLength  = FS_PLANE;
    h->Plane1Offset = FS_OFF_PLANES;
    h->Plane2Offset = FS_OFF_PLANES + FS_PLANE;
    h->Plane3Offset = FS_OFF_PLANES + 2 * FS_PLANE;
    h->Plane4Offset = FS_OFF_PLANES + 3 * FS_PLANE;
    FsCopy(base + FS_OFF_SEQ, s.Seq, 5);
    FsCopy(base + FS_OFF_CRTC, s.Crtc, 25);
    FsCopy(base + FS_OFF_GC, s.Gc, 9);
    FsCopy(base + FS_OFF_AC, s.Ac, 21);

    /* The colours an EGA has fixed: 64, or 16 in the 200-line modes. */
    for (i = 0; i < 64; i++) {
        ULONG r = (i >> 2 & 1) * 0x2A + (i >> 5 & 1) * 0x15;
        ULONG g = (i >> 1 & 1) * 0x2A + (i >> 4 & 1) * 0x15;
        ULONG b = (i & 1) * 0x2A + (i >> 3 & 1) * 0x15;
        if (s.Misc == 0x63) {           /* bit 4 is the intensity of all three */
            p = (i >> 4 & 1) * 0x15;
            r = (i >> 2 & 1) * 0x2A + p;
            g = (i >> 1 & 1) * 0x2A + p;
            b = (i & 1) * 0x2A + p;
            if ((i & 0x17) == 6)
                g = 0x15;               /* brown */
        }
        base[FS_OFF_DAC + i * 3]     = (UCHAR)r;
        base[FS_OFF_DAC + i * 3 + 1] = (UCHAR)g;
        base[FS_OFF_DAC + i * 3 + 2] = (UCHAR)b;
    }

    win = FsMapWindow(hw);
    if (win == NULL)
        return ERROR_NOT_ENOUGH_MEMORY;
    size = hw->PlaneSize;
    for (p = 0; p < 4; p++) {
        FsPlane(hw, p);
        VideoPortReadRegisterBufferUlong((PULONG)win,
            (PULONG)(base + FS_OFF_PLANES + p * FS_PLANE), size / 4);
        EgaZero(base + FS_OFF_PLANES + p * FS_PLANE + size, FS_PLANE - size);
    }
    FsPlaneEnd(hw);
    VideoPortWritePortUchar(hw->IoBase + P_CRTC, hw->Fs.CrtcIx);
    VideoPortFreeDeviceBase(hw, win);
    return NO_ERROR;
}

/* Is there a block of that size at that offset of the state? */
static BOOLEAN FsHas(PVIDEO_HARDWARE_STATE hs, ULONG off, ULONG cb)
{
    return (BOOLEAN)(off >= FS_HEADER &&
                     cb <= hs->StateLength && off <= hs->StateLength - cb);
}

/*
 * Is this "16-row font" really the 8x14 one, read as if it had 16 rows? That is
 * what FsFixFontList gives to NT's DOS box. The characters 0 and space are empty and
 * DBh is a full block; checked at the places of the 8x14 font.
 */
static UCHAR FsRomRow(const UCHAR *plane, ULONG ch, ULONG row)
{
    ULONG at = ch * 14 + row;
    return plane[(at >> 4) * 32 + (at & 15)];
}

static BOOLEAN FsIsRomFont(const UCHAR *plane)
{
    ULONG j;
    for (j = 0; j < 14; j++)
        if (FsRomRow(plane, 0, j) != 0 || FsRomRow(plane, 0x20, j) != 0 ||
            FsRomRow(plane, 0xDB, j) != 0xFF)
            return FALSE;
    return TRUE;
}

static VP_STATUS FsRestore(PHW_DEVICE_EXTENSION hw, PVIDEO_HARDWARE_STATE hs, ULONG cb)
{
    PVIDEO_HARDWARE_STATE_HEADER h;
    PUCHAR base, win;
    FS_STATE s;
    ULONG i, k, p, size, tall, n, off[4];
    UCHAR ch[32];

    if (cb < sizeof(VIDEO_HARDWARE_STATE) ||
        hs->StateLength < FS_HEADER)
        return ERROR_INVALID_PARAMETER;
    h = hs->StateHeader;
    base = (PUCHAR)h;
    if (!FsHas(hs, h->BasicSequencerOffset, 5) || !FsHas(hs, h->BasicCrtContOffset, 25) ||
        !FsHas(hs, h->BasicGraphContOffset, 9) || !FsHas(hs, h->BasicAttribContOffset, 21))
        return ERROR_INVALID_PARAMETER;

    EgaZero(&s, sizeof(s));
    s.Misc   = h->PortValue[FS_PORT(0x3CC)];
    s.AcIx   = h->PortValue[FS_PORT(0x3C0)];
    s.SeqIx  = h->PortValue[FS_PORT(0x3C4)];
    s.GcIx   = h->PortValue[FS_PORT(0x3CE)];
    s.CrtcIx = h->PortValue[FS_PORT(0x3D4)];
    s.AcData = (BOOLEAN)(h->AttribIndexDataState != 0);
    FsCopy(s.Seq, base + h->BasicSequencerOffset, 5);
    FsCopy(s.Crtc, base + h->BasicCrtContOffset, 25);
    FsCopy(s.Gc, base + h->BasicGraphContOffset, 9);
    FsCopy(s.Ac, base + h->BasicAttribContOffset, 21);
    tall = FsFromVga(&s);
    hw->Fs = s;
    hw->TextMode = FS_TEXT_400;         /* no longer the desktop */
    FsLoadCard(hw);

    win = FsMapWindow(hw);
    if (win == NULL)
        return ERROR_NOT_ENOUGH_MEMORY;
    off[0] = h->Plane1Offset;
    off[1] = h->Plane2Offset;
    off[2] = h->Plane3Offset;
    off[3] = h->Plane4Offset;
    size = h->PlaneLength < hw->PlaneSize ? h->PlaneLength : hw->PlaneSize;
    for (p = 0; p < 4; p++) {
        if (!FsHas(hs, off[p], size))
            continue;
        FsPlane(hw, p);
        if (p == 2 && tall && tall <= 32) {     /* the fonts, 32 rows a character */
            BOOLEAN bRom = FALSE;
            n = FsShortHeight(tall);
            for (i = 0; i + 32 <= size; i += 32) {
                FsCopy(ch, base + off[p] + i, 32);
                if ((i & 0x1FFF) == 0)
                    bRom = (BOOLEAN)(tall == 16 && i + 0x2000 <= size &&
                                     FsIsRomFont(base + off[p] + i));
                if (bRom) {             /* the EGA's own font, no need to shorten */
                    for (k = 0; k < 32; k++)
                        VideoPortWriteRegisterUchar(win + i + k, (UCHAR)(k < 14 ?
                            FsRomRow(base + off[p] + (i & ~0x1FFF),
                                     (i & 0x1FFF) >> 5, k) : 0));
                    continue;
                }
                for (k = 0; k < 32; k++)
                    VideoPortWriteRegisterUchar(win + i + k,
                        (UCHAR)(k < n ? FsShortRow(ch, tall, n, k) : 0));
            }
        } else {
            VideoPortWriteRegisterBufferUlong((PULONG)win, (PULONG)(base + off[p]),
                                              size / 4);
        }
    }
    FsPlaneEnd(hw);
    VideoPortFreeDeviceBase(hw, win);
    return NO_ERROR;
}

/* ------------------------------------------------------------------------ */

static VOID FsFillModeInfo(PVIDEO_MODE_INFORMATION mi, ULONG mode)
{
    EgaZero(mi, sizeof(*mi));
    mi->Length          = sizeof(*mi);
    mi->ModeIndex       = mode == FS_TEXT_400 ? 0 : 1;
    mi->VisScreenWidth  = mode == FS_TEXT_400 ? 720 : 640;
    mi->VisScreenHeight = mode == FS_TEXT_400 ? 400 : 350;
    mi->ScreenStride    = 160;
    mi->NumberOfPlanes  = 1;
    mi->BitsPerPlane    = 4;
    mi->Frequency       = 60;
    mi->XMillimeter     = 320;
    mi->YMillimeter     = 240;
    mi->NumberRedBits   = mi->NumberGreenBits = mi->NumberBlueBits = 6;
    mi->AttributeFlags  = VIDEO_MODE_COLOR;     /* and not graphics: text */
}

/* Only called when hw->FullScreen is set. FALSE: not one of these requests. */
static BOOLEAN FsStartIO(PHW_DEVICE_EXTENSION hw, PVIDEO_REQUEST_PACKET rp,
                         VP_STATUS *pStatus, PULONG pInfo)
{
    ULONG cbIn = rp->InputBufferLength, cbOut = rp->OutputBufferLength;
    VP_STATUS status = NO_ERROR;

    switch (rp->IoControlCode) {

    case IOCTL_VIDEO_ENABLE_VDM:        /* done by the port driver */
        break;

    case IOCTL_VIDEO_SAVE_HARDWARE_STATE:
        status = FsSave(hw, (PVIDEO_HARDWARE_STATE)rp->OutputBuffer, cbOut);
        if (status == NO_ERROR)
            *pInfo = sizeof(VIDEO_HARDWARE_STATE);
        break;

    case IOCTL_VIDEO_RESTORE_HARDWARE_STATE:
        status = FsRestore(hw, (PVIDEO_HARDWARE_STATE)rp->InputBuffer, cbIn);
        break;

    case IOCTL_VIDEO_LOAD_AND_SET_FONT:
        status = FsLoadFont(hw, (PVIDEO_LOAD_FONT_INFORMATION)rp->InputBuffer, cbIn);
        break;

    case IOCTL_VIDEO_SET_COLOR_REGISTERS:       /* an EGA has none */
        break;

    case IOCTL_VIDEO_SET_CURSOR_ATTR:
        if (cbIn < sizeof(VIDEO_CURSOR_ATTRIBUTES)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        {
            PVIDEO_CURSOR_ATTRIBUTES ca = (PVIDEO_CURSOR_ATTRIBUTES)rp->InputBuffer;
            hw->Cursor.Width  = ca->Width;
            hw->Cursor.Height = ca->Height;
            hw->Cursor.Enable = ca->Enable;
        }
        if (hw->TextMode)
            FsShowCursor(hw);
        break;

    case IOCTL_VIDEO_SET_CURSOR_POSITION:
        if (cbIn < sizeof(VIDEO_CURSOR_POSITION)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        hw->Cursor.Column = ((PVIDEO_CURSOR_POSITION)rp->InputBuffer)->Column;
        hw->Cursor.Row    = ((PVIDEO_CURSOR_POSITION)rp->InputBuffer)->Row;
        if (hw->TextMode)
            FsMoveCursor(hw);
        break;

    case IOCTL_VIDEO_ENABLE_CURSOR:
    case IOCTL_VIDEO_DISABLE_CURSOR:
        hw->Cursor.Enable = (UCHAR)(rp->IoControlCode == IOCTL_VIDEO_ENABLE_CURSOR);
        if (hw->TextMode)
            FsShowCursor(hw);
        break;

    case IOCTL_VIDEO_QUERY_CURSOR_ATTR:
        if (cbOut < sizeof(VIDEO_CURSOR_ATTRIBUTES)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        *(PVIDEO_CURSOR_ATTRIBUTES)rp->OutputBuffer = hw->Cursor;
        *pInfo = sizeof(VIDEO_CURSOR_ATTRIBUTES);
        break;

    case IOCTL_VIDEO_QUERY_CURSOR_POSITION:
        if (cbOut < sizeof(VIDEO_CURSOR_POSITION)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }
        ((PVIDEO_CURSOR_POSITION)rp->OutputBuffer)->Column = hw->Cursor.Column;
        ((PVIDEO_CURSOR_POSITION)rp->OutputBuffer)->Row    = hw->Cursor.Row;
        *pInfo = sizeof(VIDEO_CURSOR_POSITION);
        break;

    default:
        return FALSE;
    }
    *pStatus = status;
    return TRUE;
}

/*
 * At startup NT notes at 0:700h where the BIOS has its fonts, and every DOS box
 * copies its 8x16 font from there. The IBM EGA's BIOS has no such font but answers
 * with an address beyond its ROM, and the DOS box crashes. Name the 8x14 font, the
 * first in the list, for those; FsIsRomFont recognises it later.
 */
static VOID FsFixFontList(PHW_DEVICE_EXTENSION hw)
{
    PHYSICAL_ADDRESS phys;
    PUCHAR low, rom;
    ULONG i, end, first, font;

    phys.HighPart = 0;
    phys.LowPart = 0xC0000;
    rom = (PUCHAR)VideoPortGetDeviceBase(hw, phys, 0x1000, FALSE);
    if (rom == NULL)
        return;
    end = 0;
    if (VideoPortReadRegisterUshort((PUSHORT)rom) == 0xAA55)
        end = (ULONG)VideoPortReadRegisterUchar(rom + 2) * 512;
    VideoPortFreeDeviceBase(hw, rom);

    phys.LowPart = 0;
    low = (PUCHAR)VideoPortGetDeviceBase(hw, phys, 0x1000, FALSE);
    if (low == NULL)
        return;
    first = VideoPortReadRegisterUlong((PULONG)(low + 0x700));
    if (end != 0 && first >> 16 == 0xC000 && (first & 0xFFFF) + 16 * 256 <= end) {
        for (i = 4; i < 6; i++) {               /* 8x16 and 9x16 */
            font = VideoPortReadRegisterUlong((PULONG)(low + 0x700 + i * 4));
            if (font >> 16 == 0xC000 && (font & 0xFFFF) + 16 * 256 > end)
                VideoPortWriteRegisterUlong((PULONG)(low + 0x700 + i * 4), first);
        }
    }
    VideoPortFreeDeviceBase(hw, low);
}

/*
 * From EgaFindAdapter: take the full-screen part on NT 4.0 with a real EGA and a
 * colour monitor? A VGA is left to NT's own driver. win32k reads VgaCompatible.
 */
static VOID FsInit(PHW_DEVICE_EXTENSION hw, PVIDEO_PORT_CONFIG_INFO ConfigInfo)
{
    ULONG on;
    UCHAR info;

    if (gbPnp || ConfigInfo->Length != FS_NT4_CONFIG)
        return;
    hw->FullScreen = (BOOLEAN)(EgaDetectCard(hw, &info) == CARD_EGA && !(info & 2));
    on = hw->FullScreen;
    VideoPortSetRegistryParameters(hw, L"VgaCompatible", &on, sizeof(on));
    if (!on)
        return;
    FsFixFontList(hw);
    if (hw->AtiIo == NULL)
        EgaFindAti(hw);
    hw->PlaneSize = ((((ULONG)info >> 5) & 3) + 1) * 0x4000;
    hw->Cursor.Width  = 0x1F;
    hw->Cursor.Height = 12;
    hw->Cursor.Enable = 1;
    ConfigInfo->NumEmulatorAccessEntries     = sizeof(FsPorts) / sizeof(FsPorts[0]) -
                                               (hw->AtiIo == NULL ? FS_ATI_PORTS : 0);
    ConfigInfo->EmulatorAccessEntries        = FsPorts;
    ConfigInfo->EmulatorAccessEntriesContext = (ULONG_PTR)hw;
    ConfigInfo->VdmPhysicalVideoMemoryAddress.LowPart  = FS_WINDOW;
    ConfigInfo->VdmPhysicalVideoMemoryAddress.HighPart = 0;
    ConfigInfo->VdmPhysicalVideoMemoryLength = FS_WINDOW_SIZE;
    ConfigInfo->HardwareStateSize = FS_STATE_SIZE;
}
