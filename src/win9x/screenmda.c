/*
 * PreVGA for Windows 95, 98 and ME - the desktop on the 80x25 text screen of an
 * MDA. Included by screen.c; after src\display\screenmda.c of the NT drivers.
 *
 * Every 6x13 pixels of the desktop become a character cell. The screen shows
 * 80x25 of the desktop's 107x37 cells and follows the mouse.
 *
 *   - Text: ExtTextOut brings the characters, which go in the cells where they
 *     were drawn. A cell keeps a checksum of its pixels, and its character counts
 *     only while these are the same. So nothing needs to say when text is erased
 *     or covered, and it comes back when Windows restores the picture under it.
 *   - The rest is judged by its pixels: line-drawing characters or shades.
 */

#define CELL_CX   6
#define CELL_CY   13
#define GRID_CX   107
#define GRID_CY   37
#define MDA_COLS  80
#define MDA_ROWS  25

#define ATTR_NORMAL  0x07       /* light on black                   */
#define ATTR_BRIGHT  0x0F       /* bright on black                  */
#define ATTR_REVERSE 0x70       /* black on light: Windows' windows */

typedef struct {                /* 40 bytes: 15 rows fit in a segment */
    ULONG ulNow;                /* checksum of the pixels now; 0: not known */
    ULONG ulText;               /* that of the text's picture */
    ULONG aulOld[4];            /* earlier texts, that may come back */
    BYTE  ajOld[4], ajOldAttr[4];
    BYTE  ch, jAttr, bValid, bLoose;
    short yText;
    WORD  us;                   /* what is shown: character, attribute */
} MDACELL;
#define SEG_ROWS  15

typedef struct { int l, t, r, b; } BOX;

static WORD awCellSel[3];
static int  xPan;
static BYTE abRow[CELL_CY][SCR_CX + 16];    /* brightness 0..16 of a row of cells */

#define CELL(cx, cy) ((MDACELL FAR *)(awCellSel[(cy) / SEG_ROWS] :> \
                      (WORD)(((cy) % SEG_ROWS * GRID_CX + (cx)) * sizeof(MDACELL))))

/* Brings the pixels of cells l..r-1 of a row into abRow. */
static void LoadRow(int cy, int l, int r)
{
    int iy, x, y, x0 = l * CELL_CX, n = ((r - l) * CELL_CX + 7) & ~7;

    for (iy = 0; iy < CELL_CY; iy++) {
        BYTE *p = &abRow[iy][x0];
        y = cy * CELL_CY + iy;
        if (y >= DESK_CY)
            y = DESK_CY - 1;
        dwFetch = (DWORD)y * wPitch +
                  (wBpp == 32 ? x0 * 4 : wBpp == 16 ? x0 * 2 : wBpp == 8 ? x0 : x0 >> 1);
        wCount = x0 + n > SCR_CX ? SCR_CX - x0 : n;
        FetchLine();
        for (x = 0; x < (int)wCount; x++)
            p[x] = (BYTE)((BYTE)awLine[x] >> 2);
        for (; x < n; x++)
            p[x] = p[x - 1];            /* off the desktop: repeat its edge */
    }
}

/* Checksum of six pixels. */
ULONG SumRow(ULONG h, const BYTE *p);
#pragma aux SumRow = ".386" "shl edx,16" "mov dx,ax" \
    "imul edx,edx,33" "xor edx,[si]" "imul edx,edx,33" "xor dx,[si+4]" \
    "mov ax,dx" "shr edx,16" parm [dx ax] [si] value [dx ax] modify exact [ax dx];

static ULONG CellSum(int cx)
{
    ULONG h = 5381;
    int y;
    for (y = 0; y < CELL_CY; y++)
        h = SumRow(h, &abRow[y][cx * CELL_CX]);
    return h ? h : 1;
}

/* A plain area of brightness 0..16. */
static WORD Shade(int level)
{
    if (level < 2)  return (ATTR_NORMAL << 8) | ' ';
    if (level < 6)  return (ATTR_NORMAL << 8) | 0xB0;
    if (level < 10) return (ATTR_NORMAL << 8) | 0xB1;
    if (level < 14) return (ATTR_NORMAL << 8) | 0xB2;
    return (ATTR_REVERSE << 8) | ' ';
}

/* Line-drawing characters by the directions the line leaves the cell. */
#define DIR_L 1
#define DIR_R 2
#define DIR_U 4
#define DIR_D 8
static const BYTE abLine[16] = {
    0,    0xC4, 0xC4, 0xC4,     /*    - L R LR */
    0xB3, 0xD9, 0xC0, 0xC1,     /* U  */
    0xB3, 0xBF, 0xDA, 0xC2,     /* D  */
    0xB3, 0xB4, 0xC3, 0xC5      /* UD */
};

/* The character for a cell without text, from its pixels. */
static WORD CellFromPixels(int cx, BOOL bBackground)
{
    static int an[17];
    static BYTE abL[CELL_CY], abR[CELL_CY], abInk[CELL_CY][CELL_CX];
    int i, x, y, v, bg = 0, sum = 0, ink = 0, dirs = 0, line = 0, rows = 0, cols = 0, u, d;

    for (i = 0; i < 17; i++) an[i] = 0;
    for (y = 0; y < CELL_CY; y++)
        for (x = 0; x < CELL_CX; x++) {
            v = abRow[y][cx * CELL_CX + x];
            an[v]++;
            sum += v;
        }
    for (i = 1; i < 17; i++)
        if (an[i] > an[bg])
            bg = i;
    if (bBackground || an[bg] == CELL_CX * CELL_CY)
        return Shade(bg);

    /* Ink: what is clearly darker or lighter than the background. */
    for (y = 0; y < CELL_CY; y++) {
        abL[y] = abR[y] = 0;
        for (x = 0; x < CELL_CX; x++) {
            v = (int)abRow[y][cx * CELL_CX + x] - bg;
            abInk[y][x] = (BYTE)(v >= 6 || v <= -6);
            if (abInk[y][x]) {
                ink++;
                if (x < CELL_CX / 2) abL[y]++; else abR[y]++;
            }
        }
    }
    if (ink < CELL_CX / 2)
        return Shade(bg);
    /* Lines: thin, straight, and nearly all there is. The rest are shades. */
    for (y = 0; y < CELL_CY; y++) {
        if (abL[y] + abR[y] == CELL_CX) {
            dirs |= DIR_L | DIR_R; line += CELL_CX; rows++;
        } else if (abL[y] == CELL_CX / 2 && abR[y] >= 1) {
            dirs |= DIR_L; line += CELL_CX / 2;
        } else if (abR[y] == CELL_CX / 2 && abL[y] >= 1) {
            dirs |= DIR_R; line += CELL_CX / 2;
        }
    }
    for (x = 0; x < CELL_CX; x++) {
        u = d = 0;
        for (y = 0; y <= CELL_CY / 2; y++) {
            u += abInk[y][x];
            d += abInk[CELL_CY - 1 - y][x];
        }
        if (u >= CELL_CY / 2) { dirs |= DIR_U; line += CELL_CY / 2; }
        if (d >= CELL_CY / 2) { dirs |= DIR_D; line += CELL_CY / 2; }
        if (u >= CELL_CY / 2 || d >= CELL_CY / 2) cols++;
    }
    if (rows <= 3 && cols <= 2 && dirs &&
        CELL_CX * CELL_CY - an[bg] <= line + CELL_CX)
        return ((bg >= 8 ? ATTR_REVERSE : ATTR_NORMAL) << 8) | abLine[dirs];
    return Shade((sum + CELL_CX * CELL_CY / 2) / (CELL_CX * CELL_CY));
}

/* Works out what a cell shows. Its row is in abRow. */
static void SetCell(MDACELL FAR *pc, int cx)
{
    if (pc->bValid && pc->ch != ' ')
        pc->us = (pc->jAttr << 8) | pc->ch;
    else
        pc->us = CellFromPixels(cx, pc->bValid);
}

/* Shows one cell, if it is in view. This much may happen in an interrupt. */
static void ShowCell(int cx, int cy)
{
    int col = cx - xPan / CELL_CX, row = cy - yPan / CELL_CY;
    WORD us;

    if (!wEnabled || col < 0 || col >= MDA_COLS || row < 0 || row >= MDA_ROWS ||
        cx >= GRID_CX || cy >= GRID_CY)
        return;
    us = CELL(cx, cy)->us;
    if (bPtr && xPtr / CELL_CX == cx && yPtr / CELL_CY == cy)
        us = (us & 0xFF) | ((us >> 8) == ATTR_REVERSE ? ATTR_BRIGHT << 8 : ATTR_REVERSE << 8);
    *(WORD FAR *)(wVideoSel :> ((row * MDA_COLS + col) * 2)) = us;
}

static void ShowAllCells(void)
{
    int cx, cy;
    for (cy = yPan / CELL_CY; cy < yPan / CELL_CY + MDA_ROWS; cy++)
        for (cx = xPan / CELL_CX; cx < xPan / CELL_CX + MDA_COLS; cx++)
            ShowCell(cx, cy);
}

/* If the cell looks as it did with an earlier text, that text is back. */
static BOOL Recall(MDACELL FAR *pc, ULONG sum)
{
    int i;
    BYTE ch, a;

    if (sum == pc->ulText) {
        if (pc->bLoose && !pc->bValid)
            return FALSE;               /* its pixels say nothing about it */
    } else {
        for (i = 0; i < 4 && pc->aulOld[i] != sum; i++)
            ;
        if (i == 4)
            return FALSE;
        ch = pc->ajOld[i];
        a  = pc->ajOldAttr[i];
        pc->aulOld[i]    = pc->bLoose ? 0 : pc->ulText;
        pc->bLoose       = 0;
        pc->ajOld[i]     = pc->ch;
        pc->ajOldAttr[i] = pc->jAttr;
        pc->ulText = sum;
        pc->ch     = ch;
        pc->jAttr  = a;
    }
    pc->bValid = 1;
    return TRUE;
}

/*
 * Loose letters stand on blank pixels, as ours are wider than those of Windows.
 * Drops those from cx on whose text, to the left, is gone.
 */
static void DropLoose(int cx, int cy)
{
#define HAS_TEXT(p) ((p)->bValid && (p)->ch != ' ')
    for (; cx < GRID_CX; cx++) {
        MDACELL FAR *pc = CELL(cx, cy);
        if (!pc->bValid || !pc->bLoose)
            continue;
        if (cx > 0 && (HAS_TEXT(pc - 1) || (cx > 1 && HAS_TEXT(pc - 2))))
            continue;
        pc->bValid = 0;
        LoadRow(cy, cx, cx + 1);
        SetCell(pc, cx);
        ShowCell(cx, cy);
    }
}

/*
 * Something was drawn in l..r-1, t..b-1. Text whose pixels are no longer the same
 * goes, except where only its edge was touched: rows of text are rarely aligned
 * with our cells, and a neighbour's background may reach into ours.
 */
static void Update(int l, int t, int r, int b)
{
    int cx, cy, x0, x1, xMid;

    if (!awCellSel[0])
        return;
    if (l < 0) l = 0;
    if (t < 0) t = 0;
    if (r > SCR_CX) r = SCR_CX;
    if (b > DESK_CY) b = DESK_CY;
    if (l >= r || t >= b)
        return;
    x0 = l / CELL_CX;
    x1 = (r + CELL_CX - 1) / CELL_CX;
    for (cy = t / CELL_CY; cy * CELL_CY < b; cy++) {
        LoadRow(cy, x0, x1);
        for (cx = x0; cx < x1; cx++) {
            MDACELL FAR *pc = CELL(cx, cy);
            ULONG sum = CellSum(cx);
            if (sum == pc->ulNow) {
                ShowCell(cx, cy);       /* a DOS program may have had the screen */
                continue;
            }
            xMid = cx * CELL_CX + CELL_CX / 2;
            if (!Recall(pc, sum)) {
                if (pc->bValid && pc->ch != ' ' &&
                    (xMid < l || xMid >= r || pc->yText < t || pc->yText >= b))
                    pc->ulText = sum;
                else
                    pc->bValid = 0;
            }
            pc->ulNow = sum;
            SetCell(pc, cx);
            ShowCell(cx, cy);
        }
        DropLoose(x0, cy);
    }
}

/* The mouse goes to xNew, yNew, and the view follows. Only when locked. */
static void MovePointer(void)
{
    int xOld = xPtr, yOld = yPtr, col = xPan / CELL_CX, row = yPan / CELL_CY, cx, cy;

    xPtr = xNew;
    yPtr = yNew;
    cx = xPtr / CELL_CX;
    cy = yPtr / CELL_CY;
#define MARGIN_X 4
#define MARGIN_Y 2
    if (cx < col + MARGIN_X)                    col = cx - MARGIN_X;
    if (cx > col + MDA_COLS - 1 - MARGIN_X)     col = cx - MDA_COLS + 1 + MARGIN_X;
    if (cy < row + MARGIN_Y)                    row = cy - MARGIN_Y;
    if (cy > row + MDA_ROWS - 1 - MARGIN_Y)     row = cy - MDA_ROWS + 1 + MARGIN_Y;
    if (col > GRID_CX - MDA_COLS) col = GRID_CX - MDA_COLS;
    if (row > GRID_CY - MDA_ROWS) row = GRID_CY - MDA_ROWS;
    if (col < 0) col = 0;
    if (row < 0) row = 0;
    if (col * CELL_CX != xPan || row * CELL_CY != yPan) {
        xPan = col * CELL_CX;
        yPan = row * CELL_CY;
        ShowAllCells();
        return;
    }
    if (xOld / CELL_CX != cx || yOld / CELL_CY != cy) {
        ShowCell(xOld / CELL_CX, yOld / CELL_CY);
        ShowCell(cx, cy);
    }
}

/* Memory for the cells. All text is forgotten when the depth changes. */
static void CellsInit(void)
{
    int i;
    for (i = 0; i < 3; i++) {
        DWORD cb = (DWORD)SEG_ROWS * GRID_CX * sizeof(MDACELL);
        if (!awCellSel[i]) {
            HGLOBAL h = GlobalAlloc(GMEM_FIXED | GMEM_SHARE, cb);
            if (!h) {
                awCellSel[0] = 0;
                return;
            }
            awCellSel[i] = (WORD)((DWORD)GlobalLock(h) >> 16);
            GlobalPageLock(h);              /* the mouse interrupt reads them */
        }
        _fmemset(awCellSel[i] :> 0, 0, (WORD)cb);
    }
}

/* ------------------------------------------------------------------------ */
/* Text.                                                                     */

/* 80h-FFh of Windows' code page 1252 in code page 437, as far as it has them. */
static const BYTE abAnsi[128] = {
    '?',  '?',  ',',  0x9F, '"',  '.',  '+',  '+',  '^',  '%',  'S',  '<',  'O',  '?',  'Z',  '?',
    '?',  '\'', '\'', '"',  '"',  0x07, '-',  '-',  '~',  't',  's',  '>',  'o',  '?',  'z',  'Y',
    ' ',  0xAD, 0x9B, 0x9C, 'o',  0x9D, '|',  0x15, '"',  'c',  0xA6, 0xAE, 0xAA, '-',  'r',  '-',
    0xF8, 0xF1, 0xFD, '3',  '\'', 0xE6, 0x14, 0xFA, ',',  '1',  0xA7, 0xAF, 0xAC, 0xAB, '/',  0xA8,
    'A',  'A',  'A',  'A',  0x8E, 0x8F, 0x92, 0x80, 'E',  0x90, 'E',  'E',  'I',  'I',  'I',  'I',
    'D',  0xA5, 'O',  'O',  'O',  'O',  0x99, 'x',  'O',  'U',  'U',  'U',  0x9A, 'Y',  'p',  0xE1,
    0x85, 0xA0, 0x83, 'a',  0x84, 0x86, 0x91, 0x87, 0x8A, 0x82, 0x88, 0x89, 0x8D, 0xA1, 0x8C, 0x8B,
    'd',  0xA4, 0x95, 0xA2, 0x93, 'o',  0x94, 0xF6, 'o',  0x97, 0xA3, 0x96, 0x81, 'y',  'p',  0x98
};

/* Marlett has the window buttons, menu arrows and check marks. 0: use the pixels. */
static BYTE FromSymbol(BYTE c)
{
    switch (c) {
    case '0':                       return '_';     /* minimize   */
    case '1':                       return 0xFE;    /* maximize   */
    case '2':                       return 0xF0;    /* restore    */
    case 'r':                       return 'X';     /* close      */
    case '3': case 'w': case '4':
    case '8':                       return 0x10;    /* right      */
    case '5': case 't':             return 0x1E;    /* up         */
    case '6': case 'u':             return 0x1F;    /* down       */
    case 'a': case 'b':             return 0xFB;    /* check mark */
    case 'h': case 'i':             return 0x07;    /* bullet     */
    case 's':                       return '?';     /* help       */
    }
    return 0;
}

/* Gives a cell its text; what it had before stays on file. */
static void PutText(MDACELL FAR *pc, BYTE ch, BYTE a, int yText, ULONG sum)
{
    int i;
    if (pc->ulText != 0 && pc->ulText != sum && !pc->bLoose) {
        for (i = 3; i > 0; i--) {
            pc->ajOld[i]     = pc->ajOld[i - 1];
            pc->ajOldAttr[i] = pc->ajOldAttr[i - 1];
            pc->aulOld[i]    = pc->aulOld[i - 1];
        }
        pc->ajOld[0]     = pc->ch;
        pc->ajOldAttr[0] = pc->jAttr;
        pc->aulOld[0]    = pc->ulText;
    }
    pc->ch     = ch;
    pc->jAttr  = a;
    pc->yText  = yText;
    pc->bLoose = 0;
    pc->bValid = 1;
    pc->ulText = pc->ulNow = sum;
}

static int  xClip;                      /* right end of what may be drawn */
/* Are all pixels of a cell in abRow the same? */
static BOOL IsBlank(int cx)
{
    int x, y;
    for (y = 0; y < CELL_CY; y++)
        for (x = 0; x < CELL_CX; x++)
            if (abRow[y][cx * CELL_CX + x] != abRow[0][cx * CELL_CX])
                return FALSE;
    return TRUE;
}

static BYTE abNew[GRID_CX];             /* new characters of the text's row */

/*
 * Puts a string just drawn in the cells, before the update of that area. pb: the
 * part of the text's box that is visible.
 */
/*
 * For TrueType text GDI passes numbers of glyphs, and instead of a FONTINFO its own
 * record of the font: height at 14, ascent at 16, name at 42. It has no widths. So
 * the letters share the width of the whole string as they do in Arial.
 */
static const BYTE abWidth[95] = {
    28, 28, 36, 56, 56, 89, 67, 19, 33, 33, 39, 58, 28, 33, 28, 28,
    56, 56, 56, 56, 56, 56, 56, 56, 56, 56, 28, 28, 58, 58, 58, 56,
    101,67, 67, 72, 72, 67, 61, 78, 72, 28, 50, 67, 56, 83, 72, 78,
    67, 78, 72, 67, 61, 72, 67, 94, 67, 67, 61, 28, 28, 28, 47, 56,
    33, 56, 56, 50, 56, 56, 28, 56, 56, 22, 22, 50, 22, 83, 56, 56,
    56, 56, 33, 50, 28, 56, 50, 72, 50, 50, 50, 33, 26, 33, 58
};
#define TT_HEIGHT(p) (((const short FAR *)(p))[7])
#define TT_ASCENT(p) (((const short FAR *)(p))[8])
#define TT_NAME(p)   ((const char FAR *)(p) + 42)

/* Fonts for Windows have the characters 20h-7Eh in order, from glyph 3 on. */
static BYTE FromGlyph(WORD g)
{
    return (BYTE)(g >= 3 && g <= 97 ? g + 29 : '?');
}

static void PlaceString(int x, int y, const BYTE FAR *psz, int c, BOOL bGlyphs, FONTINFO FAR *pf,
                        const short FAR *pdx, LPDRAWMODE pdm, LPTEXTXFORM pxf, const BOX *pb)
{
    int n, w, i, cx, cy, row, yText, col = -1, ink, first = GRID_CX, last = -1;
    int x0 = pb->l / CELL_CX, x1 = (pb->r + CELL_CX - 1) / CELL_CX, lo, hi;
    int light = 0, dark = 0, extra = pdm ? pdm->CharExtra : 0;
    BOOL bSpace = TRUE, bSymbol, bMarlett;
    BOOL bFixed = !bGlyphs && pf->dfPixWidth && pdm && pdm->bkMode == 2;
    BYTE ch, code, attr;
    int cyFont, total, xStart = x;
    long lAll = 0, lSoFar = 0;

    /* y: the line the letters stand on */
    if (bGlyphs) {
        const char FAR *pn = TT_NAME(pf);
        cyFont   = TT_HEIGHT(pf);
        yText    = y - TT_ASCENT(pf) + cyFont / 2;
        bMarlett = pn[0] == 'M' && pn[1] == 'a' && pn[2] == 'r' && pn[3] == 'l';
        bSymbol  = bMarlett || (pn[0] == 'W' && (pn[1] == 'i' || pn[1] == 'e')) ||
                   (pn[0] == 'S' && pn[1] == 'y' && pn[2] == 'm');
        for (n = 0; n < c; n++)
            lAll += abWidth[FromGlyph(((const WORD FAR *)psz)[n]) - 0x20];
        /* Is the end of the string visible? If not, its length follows from the height. */
        n = rDirty + 1 - x;
        if (rDirty + 1 >= pb->r && (rDirty + 1 >= xClip || n <= 0))
            n = (int)(lAll * cyFont / 118);
        ink = n;                        /* the whole string's width */
    } else {
        cyFont   = pf->dfPixHeight;
        yText    = y - pf->dfAscent + cyFont / 2;
        bMarlett = bSymbol = pf->dfCharSet == 2;
        ink      = 0;
    }
    total = ink;
    if (yText < pb->t || yText >= pb->b)
        return;
    row = yText / CELL_CY;
    for (i = 0; i < GRID_CX; i++) abNew[i] = 0;
    if (bGlyphs)
        LoadRow(row, x0, x1);

    for (n = 0; n < c; n++, x += w) {
        if (bGlyphs) {
            code = FromGlyph(((const WORD FAR *)psz)[n]);
        } else {
            code = psz[n];
        }
        if (pdx != NULL)
            w = pdx[n];
        else if (bGlyphs) {
            lSoFar += abWidth[code - 0x20];
            w = xStart + (int)(lSoFar * total / lAll) - x;
        }
        else if (pf->dfPixWidth)
            w = pf->dfPixWidth + extra;
        else {
            /*
             * Windows 9x gives its fonts a layout of its own, version 4.0: at 10 in
             * the file header (before what pf points to) is where the widths start.
             */
            const BYTE FAR *pb0 = (const BYTE FAR *)pf - 66;
            w = pf->dfAvgWidth;
            if ((WORD)(DWORD)pf >= 66 && *(const WORD FAR *)pb0 == 0x0400)
                w = *(const short FAR *)(pb0 + *(const WORD FAR *)(pb0 + 10) + code * 2);
            w += extra;
        }
        ch = bSymbol ? (BYTE)(bMarlett ? FromSymbol(code) : 0)
                     : (BYTE)(code < 0x20 ? ' ' : code < 0x7F ? code : code < 0x80 ? '?'
                                                                     : abAnsi[code - 0x80]);
        /* Within a word one cell after the other; each word where it belongs. */
        if (bSpace && (x + 1) / CELL_CX > col)
            col = (x + 1) / CELL_CX;
        else
            col++;
        /* Where a word starts in TrueType text is an estimate: not on blank pixels. */
        if (bGlyphs && bSpace && ch != ' ' && col >= x0 && col + 1 < x1 &&
            IsBlank(col) && !IsBlank(col + 1))
            col++;
        bSpace = ch == ' ';
        if (ch == 0 || bSpace || x < 0 || col < 0 || col >= GRID_CX)
            continue;
        ink = x + w / 2;
        if (ink < pb->l || ink >= pb->r)
            continue;
        abNew[col] = ch;
        if (col < first) first = col;
        if (col > last)  last = col;
    }
    if (last < 0 && bSymbol)
        return;

    lo = first < x0 ? first : x0;
    hi = last >= x1 ? last + 1 : x1;
    if (hi > GRID_CX) hi = GRID_CX;

    /* Dark on light or light on dark? Whatever most of the text stands on. */
    LoadRow(row, lo, hi);
    for (cx = first; cx <= last; cx++)
        for (cy = 0; cy < CELL_CY; cy++)
            for (i = 0; i < CELL_CX; i++)
                if (abRow[cy][cx * CELL_CX + i] >= 8) light++; else dark++;
    attr = (BYTE)(light >= dark ? ATTR_REVERSE : ATTR_BRIGHT);

    for (cy = pb->t / CELL_CY; cy * CELL_CY < pb->b; cy++) {
        LoadRow(cy, lo, hi);
        for (cx = lo; cx < hi; cx++) {
            MDACELL FAR *pc = CELL(cx, cy);
            BOOL bIn = cx >= x0 && cx < x1;
            ULONG sum;
            ch = cy == row ? abNew[cx] : 0;
            if (!bIn && ch == 0)
                continue;
            sum = CellSum(cx);
            if (ch == 0) {
                /* A space, or bits of letters that stand in other cells. */
                if (sum == pc->ulNow && !(cy == row && cx > first && cx < last))
                    continue;
                if (bFixed && cy == row)
                    goto space;                 /* a DOS window: rows close together */
                if (Recall(pc, sum)) {
                    pc->ulNow = sum;
                    goto show;
                }
                if (cy != row && pc->bValid && pc->ch != ' ' &&
                    (pc->yText < tDirty || pc->yText > bDirty)) {
                    pc->ulText = pc->ulNow = sum;   /* a neighbour's text stays */
                    goto show;
                }
        space:
                ch = ' ';
            } else if (!bIn && pc->bValid && pc->ch != ' ' && sum == pc->ulNow) {
                continue;                           /* too long: others go first */
            }
            PutText(pc, ch, attr, yText, sum);
            if (ch != ' ') {
                pc->bLoose = (BYTE)(!bIn || IsBlank(cx));
            }
        show:
            SetCell(pc, cx);
            ShowCell(cx, cy);
        }
    }
    if (last >= 0)
        DropLoose(last + 1, row);
}

/*
 * Part of the screen was copied (scrolling, moving a window): its text moves
 * along, before the update of that area. dx, dy: destination to source.
 */
static void MoveText(const BOX *pb, int dx, int dy)
{
    int x0 = pb->l / CELL_CX, x1 = (pb->r + CELL_CX - 1) / CELL_CX;
    int y0 = pb->t / CELL_CY, y1 = (pb->b + CELL_CY - 1) / CELL_CY;
    int ix, iy, cx, cy, x, y;

    /* Walk away from the source, so that no cell is overwritten before use. */
    for (iy = 0; iy < y1 - y0; iy++) {
        cy = dy < 0 ? y1 - 1 - iy : y0 + iy;
        LoadRow(cy, x0, x1);
        for (ix = 0; ix < x1 - x0; ix++) {
            MDACELL FAR *pc, FAR *ps;
            ULONG sum;
            cx = dx < 0 ? x1 - 1 - ix : x0 + ix;
            x = cx * CELL_CX + CELL_CX / 2;
            y = cy * CELL_CY + CELL_CY / 2;
            if (x < pb->l || x >= pb->r || y < pb->t || y >= pb->b)
                continue;
            pc = CELL(cx, cy);
            sum = CellSum(cx);
            if (sum == pc->ulNow)
                continue;
            x += dx;
            y += dy;
            if (x < 0 || y < 0 || x >= SCR_CX || y >= DESK_CY)
                continue;
            ps = CELL(x / CELL_CX, y / CELL_CY);
            if (ps->bValid)
                PutText(pc, ps->ch, ps->jAttr, ps->yText - dy, sum);
            else
                pc->bValid = 0;
            pc->ulNow = sum;
            SetCell(pc, cx);
            ShowCell(cx, cy);
        }
    }
}
/* ------------------------------------------------------------------------ */
/* The two functions of GDI that we want to see. The DIB engine does the work. */

/* The screen, or a bitmap in memory? GDI does not always pass Enable's pointer. */
#define IS_SCREEN(p) ((p) != NULL && ((LPDIBENGINE)(p))->deType == TYPE_DIBENG && \
                      ((LPDIBENGINE)(p))->deBitsSelector == wShadowSel)

static void ClipBox(BOX *pb, const RECT FAR *prc)
{
    if (prc != NULL) {
        if (pb->l < prc->left)   pb->l = prc->left;
        if (pb->t < prc->top)    pb->t = prc->top;
        if (pb->r > prc->right)  pb->r = prc->right;
        if (pb->b > prc->bottom) pb->b = prc->bottom;
    }
    if (pb->l < 0) pb->l = 0;
    if (pb->t < 0) pb->t = 0;
    if (pb->r > SCR_CX)  pb->r = SCR_CX;
    if (pb->b > DESK_CY) pb->b = DESK_CY;
}

/* While GDI draws, EndAccess only collects; Leave does the update. */
static void Enter(void)
{
    if (nAccess == 0) {
        lDirty = SCR_CX; tDirty = DESK_CY; rDirty = bDirty = -1;
    }
    nAccess++;
}

static void Leave(void)
{
    if (nAccess == 1 && !bLocked)
        ScreenRecover();
    if (nAccess > 0 && --nAccess == 0 && rDirty >= lDirty)
        Update(lDirty, tDirty, rDirty + 1, bDirty + 1);
    Unlock();
}

DWORD WINAPI __loadds ExtTextOut(LPPDEVICE lpDest, WORD x, WORD y, LPRECT lpClip, LPSTR lpString,
                                 int c, LPFONTINFO lpFont, LPDRAWMODE lpMode, LPTEXTXFORM lpXform,
                                 LPSHORT lpdx, LPRECT lpOpaque, WORD wOptions)
{
    DWORD rc;
    static BOX b;                       /* the stack is in another segment */


    if (!IS_SCREEN(lpDest) || c < 0)     /* memory, or only measuring */
        return DIB_ExtTextOut(lpDest, x, y, lpClip, lpString, c, lpFont, lpMode, lpXform,
                              lpdx, lpOpaque, wOptions);
    Enter();
    rc = DIB_ExtTextOut(lpDest, x, y, lpClip, lpString, c, lpFont, lpMode, lpXform,
                        lpdx, lpOpaque, wOptions);
    bLocked = 1;
    if (c > 0 && lpFont != NULL && lpString != NULL && rDirty >= lDirty && awCellSel[0]) {
        b.l = (int)x; b.r = SCR_CX;
        if (wOptions & 0x10) {
            b.t = (int)y - TT_ASCENT(lpFont); b.b = b.t + TT_HEIGHT(lpFont);
        } else {
            b.t = (int)y - lpFont->dfAscent;  b.b = b.t + lpFont->dfPixHeight;
        }
        ClipBox(&b, lpClip);
        if ((wOptions & 4) && lpOpaque != NULL)                 /* ETO_CLIPPED */
            ClipBox(&b, lpOpaque);
        xClip = b.r;
        if (b.r > rDirty + 1)
            b.r = rDirty + 1;
        if (b.l < b.r && b.t < b.b)
            PlaceString((int)x, (int)y, (const BYTE FAR *)lpString, c,
                        (wOptions & 0x10) != 0, lpFont,
                        (const short FAR *)lpdx, lpMode, lpXform, &b);
    }
    Leave();
    return rc;
}

BOOL WINAPI __loadds BitBlt(LPPDEVICE lpDest, WORD wDestX, WORD wDestY, LPPDEVICE lpSrc,
                            WORD wSrcX, WORD wSrcY, WORD cx, WORD cy, DWORD dwRop,
                            LPBRUSH lpBrush, LPDRAWMODE lpMode)
{
    BOOL rc;
    static BOX b;

    if (!IS_SCREEN(lpDest) || !IS_SCREEN(lpSrc) ||
        dwRop != 0x00CC0020)
        return DIB_BitBlt(lpDest, wDestX, wDestY, lpSrc, wSrcX, wSrcY, cx, cy, dwRop,
                          lpBrush, lpMode);
    Enter();
    rc = DIB_BitBlt(lpDest, wDestX, wDestY, lpSrc, wSrcX, wSrcY, cx, cy, dwRop, lpBrush, lpMode);
    bLocked = 1;
    b.l = (int)wDestX; b.r = (int)wDestX + (int)cx;
    b.t = (int)wDestY; b.b = (int)wDestY + (int)cy;
    ClipBox(&b, NULL);
    if (b.l < b.r && b.t < b.b && awCellSel[0])
        MoveText(&b, (int)wSrcX - (int)wDestX, (int)wSrcY - (int)wDestY);
    Leave();
    return rc;
}

/* The pointer is a cell in reverse, whatever its shape. */
void ScreenSetPointer(CURSORSHAPE FAR *pc)
{
    bLocked = 1;
    bPtr = pc != NULL;
    ShowCell(xPtr / CELL_CX, yPtr / CELL_CY);
    Unlock();
}
