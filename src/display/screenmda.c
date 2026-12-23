/*
 * UniMDA display driver - the Windows desktop on an 80x25 text screen.
 *
 * An MDA has no graphics, so every 6x13 pixels of the desktop (about one letter
 * of Windows' dialog font) become one character cell. The screen shows 80x25 of
 * the desktop's 107x37 cells and follows the mouse in both directions.
 *
 * What goes in a cell:
 *   - Text. DrvTextOut hands us the characters, and they are put in the cells
 *     where they were drawn. A cell remembers a checksum of its pixels, and its
 *     character counts only while the pixels are the same. So nothing needs to
 *     say when text is erased or covered, and text a menu covered comes back
 *     when Windows restores the picture under it.
 *   - Everything else is judged by its pixels: lines become line-drawing
 *     characters, the rest one of five shades.
 *
 * MDA memory: B0000, 80 characters per row, each followed by its attribute.
 */

#include "driver.h"

#ifdef UNIMDA

#define ATTR_NORMAL  0x07       /* light on black                   */
#define ATTR_BRIGHT  0x0F       /* bright on black                  */
#define ATTR_REVERSE 0x70       /* black on light: Windows' windows */

/* Brightness of the 16 Windows colours, 0..16 (as UniCGA's gajLevel). */
static const BYTE gajLevel[16] = {
     0,  2,  4,  6,  0,  4,  4, 16,  4,  4,  8, 14,  2,  6, 12, 16
};

VOID vInitPlaneTables(VOID)
{
}

/* ------------------------------------------------------------------------ */
/* Pixels of a cell.                                                         */

/* Checksum of the cell's pixels in the shadow. Never 0, which means "none". */
static ULONG ulCellSum(PPDEV ppdev, LONG cx, LONG cy)
{
    LONG x0 = cx * CELL_CX, y0 = cy * CELL_CY, x, y;
    LONG x1 = min(x0 + CELL_CX, SCR_CX), y1 = min(y0 + CELL_CY, PDEV_CY(ppdev));
    ULONG h = 5381;

    for (y = y0; y < y1; y++) {
        const BYTE *pj = ppdev->pjShadow + y * PDEV_DELTA(ppdev);
#ifdef UNI_HICOLOR
        if (ppdev->cBpp == 32) {
            for (x = x0; x < x1; x++)
                h = h * 33 + (((const ULONG *)pj)[x] & 0xFFFFFF);
            continue;
        }
        if (ppdev->cBpp == 16) {
            for (x = x0; x < x1; x++)
                h = h * 33 + ((const USHORT *)pj)[x];
            continue;
        }
#endif
        for (x = x0; x < x1; x++)
            h = h * 33 + ((x & 1) ? (pj[x >> 1] & 15) : (pj[x >> 1] >> 4));
    }
    return h ? h : 1;
}

/* Brightness of the cell's pixels, 0..16; pixels off the desktop repeat its edge. */
static VOID vCellLevels(PPDEV ppdev, LONG cx, LONG cy, BYTE aj[CELL_CY][CELL_CX])
{
    LONG x0 = cx * CELL_CX, x, y, ix, iy;
    LONG cxIn = min(CELL_CX, SCR_CX - x0);

    for (iy = 0; iy < CELL_CY; iy++) {
        const BYTE *pj;
        y = min(cy * CELL_CY + iy, PDEV_CY(ppdev) - 1);
        pj = ppdev->pjShadow + y * PDEV_DELTA(ppdev);
#ifdef UNI_HICOLOR
        if (PDEV_HICOLOR(ppdev)) {
            vHiLevels(ppdev->cBpp, pj, aj[iy], x0, x0 + cxIn);
            for (ix = 0; ix < cxIn; ix++)
                aj[iy][ix] >>= 2;
        } else
#endif
        for (ix = 0; ix < cxIn; ix++) {
            x = x0 + ix;
            aj[iy][ix] = gajLevel[(x & 1) ? (pj[x >> 1] & 15) : (pj[x >> 1] >> 4)];
        }
        for (; ix < CELL_CX; ix++)
            aj[iy][ix] = aj[iy][cxIn - 1];
    }
}

/* ------------------------------------------------------------------------ */
/* Choosing a character.                                                     */

/* A plain area of brightness 0..16. */
static USHORT usShade(ULONG level)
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
static const BYTE gajLine[16] = {
    /*        -     L     R     LR  */
              0,    0xC4, 0xC4, 0xC4,
    /* U  */  0xB3, 0xD9, 0xC0, 0xC1,
    /* D  */  0xB3, 0xBF, 0xDA, 0xC2,
    /* UD */  0xB3, 0xB4, 0xC3, 0xC5
};

/*
 * The cell as character | attribute << 8. ch: the text in it, 0 if none, or ' '
 * for the remains of letters that are shown in the cells next to it.
 */
static USHORT usCell(PPDEV ppdev, LONG cx, LONG cy, BYTE ch, BYTE jAttr)
{
    BYTE aj[CELL_CY][CELL_CX];
    ULONG acLevel[17], i, cInk = 0, ulSum = 0, bg = 0, dirs = 0;
    LONG x, y;
    BYTE ajRowL[CELL_CY], ajRowR[CELL_CY];
    ULONG cU, cD, cLine = 0, cRows = 0, cCols = 0;

    if (ch != 0 && ch != ' ')
        return (USHORT)((jAttr << 8) | ch);

    vCellLevels(ppdev, cx, cy, aj);
    vZero(acLevel, sizeof(acLevel));
    for (y = 0; y < CELL_CY; y++)
        for (x = 0; x < CELL_CX; x++) {
            acLevel[aj[y][x]]++;
            ulSum += aj[y][x];
        }
    for (i = 1; i < 17; i++)
        if (acLevel[i] > acLevel[bg])
            bg = i;                             /* the background */

    if (ch != 0)
        return usShade(bg);

    /* Ink: what is clearly darker or lighter than the background. */
#define INK(y, x) (aj[y][x] > bg ? aj[y][x] - bg >= 6 : bg - aj[y][x] >= 6)
    for (y = 0; y < CELL_CY; y++) {
        ajRowL[y] = ajRowR[y] = 0;
        for (x = 0; x < CELL_CX; x++)
            if (INK(y, x)) {
                cInk++;
                if (x < CELL_CX / 2) ajRowL[y]++; else ajRowR[y]++;
            }
    }
    if (cInk < CELL_CX / 2)
        return usShade(bg);

    /*
     * Lines: thin, straight, and nearly all that is in the cell. Pictures and
     * letters are better as shades.
     */
    for (y = 0; y < CELL_CY; y++) {
        if (ajRowL[y] + ajRowR[y] == CELL_CX) {
            dirs |= DIR_L | DIR_R;
            cLine += CELL_CX;
            cRows++;
        } else if (ajRowL[y] == CELL_CX / 2 && ajRowR[y] >= 1) {
            dirs |= DIR_L;
            cLine += CELL_CX / 2;
        } else if (ajRowR[y] == CELL_CX / 2 && ajRowL[y] >= 1) {
            dirs |= DIR_R;
            cLine += CELL_CX / 2;
        }
    }
    for (x = 0; x < CELL_CX; x++) {
        cU = cD = 0;
        for (y = 0; y <= CELL_CY / 2; y++) {
            cU += INK(y, x) != 0;
            cD += INK(CELL_CY - 1 - y, x) != 0;
        }
        if (cU >= CELL_CY / 2) { dirs |= DIR_U; cLine += CELL_CY / 2; }
        if (cD >= CELL_CY / 2) { dirs |= DIR_D; cLine += CELL_CY / 2; }
        if (cU >= CELL_CY / 2 || cD >= CELL_CY / 2) cCols++;
    }
    if (cRows > 3 || cCols > 2 || CELL_CX * CELL_CY - acLevel[bg] > cLine + CELL_CX)
        dirs = 0;
#undef INK
    if (dirs != 0)
        return (USHORT)(((bg >= 8 ? ATTR_REVERSE : ATTR_NORMAL) << 8) | gajLine[dirs]);
    return usShade((ulSum + CELL_CX * CELL_CY / 2) / (CELL_CX * CELL_CY));
}

/* ------------------------------------------------------------------------ */
/* Keeping the cells up to date.                                             */

/* Shows one cell, if it is in view. */
static VOID vShowCell(PPDEV ppdev, LONG cx, LONG cy)
{
    MDACELL *pc = &ppdev->aCell[cy][cx];
    LONG col = cx - ppdev->xPan / CELL_CX, row = cy - ppdev->yPan / CELL_CY;
    USHORT us;

    if (col < 0 || col >= MDA_COLS || row < 0 || row >= MDA_ROWS)
        return;
    us = usCell(ppdev, cx, cy, (BYTE)(pc->bValid ? pc->ch : 0), pc->jAttr);
    if (ppdev->bPtr && ppdev->xPtr / CELL_CX == cx && ppdev->yPtr / CELL_CY == cy) {
        /* The mouse: a cell in reverse, as in DOS programs. */
        us = (USHORT)((us & 0xFF) | ((us >> 8) == ATTR_REVERSE ? ATTR_BRIGHT << 8
                                                               : ATTR_REVERSE << 8));
    }
    ((volatile USHORT *)ppdev->pjScreen)[row * MDA_COLS + col] = us;
}

/* Desktop rectangle -> cells, all of them; FALSE if empty. */
static BOOL bCellRect(PPDEV ppdev, const RECTL *prcl, RECTL *prc)
{
    LONG l = max(prcl->left, 0), t = max(prcl->top, 0);
    LONG r = min(prcl->right, SCR_CX), b = min(prcl->bottom, PDEV_CY(ppdev));

    if (l >= r || t >= b)
        return FALSE;
    prc->left   = l / CELL_CX;
    prc->top    = t / CELL_CY;
    prc->right  = (r + CELL_CX - 1) / CELL_CX;
    prc->bottom = (b + CELL_CY - 1) / CELL_CY;
    return TRUE;
}

/* If the cell looks as it did with an earlier text, that text is back. */
static BOOL bRecall(MDACELL *pc, ULONG sum)
{
    ULONG i;
    BYTE ch, jAttr;

    if (sum == pc->ulText) {
        if (pc->bLoose && !pc->bValid)
            return FALSE;               /* its pixels say nothing about it */
    } else {
        for (i = 0; i < 4 && pc->aulOld[i] != sum; i++)
            ;
        if (i == 4)
            return FALSE;
        ch    = pc->ajOld[i];
        jAttr = pc->ajOldAttr[i];
        pc->aulOld[i]    = pc->bLoose ? 0 : pc->ulText;
        pc->bLoose       = FALSE;
        pc->ajOld[i]     = pc->ch;
        pc->ajOldAttr[i] = pc->jAttr;
        pc->ulText = sum;
        pc->ch     = ch;
        pc->jAttr  = jAttr;
    }
    pc->bValid = TRUE;
    return TRUE;
}

/*
 * Loose letters stand on blank pixels, as our letters are wider than those of
 * Windows. Drops those from cx on whose text, to the left, is gone.
 */
static VOID vDropLoose(PPDEV ppdev, LONG cx, LONG cy)
{
#define HAS_TEXT(pc) ((pc)->bValid && (pc)->ch != ' ')
    for (; cx < GRID_CX; cx++) {
        MDACELL *pc = &ppdev->aCell[cy][cx];
        if (!pc->bValid || !pc->bLoose)
            continue;
        if (cx > 0 && (HAS_TEXT(pc - 1) || (cx > 1 && HAS_TEXT(pc - 2))))
            continue;
        pc->bValid = FALSE;
        if (ppdev->bEnabled && ppdev->pjScreen != NULL)
            vShowCell(ppdev, cx, cy);
    }
}

/* Are all pixels of the cell the same? */
static BOOL bBlank(PPDEV ppdev, LONG cx, LONG cy)
{
    BYTE aj[CELL_CY][CELL_CX];
    LONG x, y;
    vCellLevels(ppdev, cx, cy, aj);
    for (y = 0; y < CELL_CY; y++)
        for (x = 0; x < CELL_CX; x++)
            if (aj[y][x] != aj[0][0])
                return FALSE;
    return TRUE;
}

/*
 * Something was drawn in prcl. Text whose pixels are no longer the same goes,
 * except where only the edge of the text was touched: rows of text are rarely
 * aligned with our cells, and a neighbour's background may reach into ours.
 */
VOID vUpdateRect(PPDEV ppdev, RECTL *prcl)
{
    RECTL rc;
    LONG cx, cy, xMid;

    if (!bCellRect(ppdev, prcl, &rc) || ppdev->pjShadow == NULL)
        return;
    for (cy = rc.top; cy < rc.bottom; cy++) {
        for (cx = rc.left; cx < rc.right; cx++) {
            MDACELL *pc = &ppdev->aCell[cy][cx];
            ULONG sum = ulCellSum(ppdev, cx, cy);
            if (sum != pc->ulNow) {
                xMid = cx * CELL_CX + CELL_CX / 2;
                if (bRecall(pc, sum)) {
                    ;
                } else if (pc->bValid && pc->ch != ' ' &&
                           (xMid < prcl->left || xMid >= prcl->right ||
                            pc->yText < prcl->top || pc->yText >= prcl->bottom)) {
                    pc->ulText = sum;
                } else {
                    pc->bValid = FALSE;
                }
                pc->ulNow = sum;
            }
            if (ppdev->bEnabled && ppdev->pjScreen != NULL)
                vShowCell(ppdev, cx, cy);
        }
        vDropLoose(ppdev, rc.left, cy);
    }
}

VOID vUpdateAll(PPDEV ppdev)
{
    RECTL rcl;
    rcl.left = 0; rcl.top = 0; rcl.right = SCR_CX; rcl.bottom = PDEV_CY(ppdev);
    vUpdateRect(ppdev, &rcl);
}

/* Scrolls so that the mouse stays in view. TRUE if the view moved. */
BOOL bMdaPan(PPDEV ppdev, LONG x, LONG y)
{
    LONG col = ppdev->xPan / CELL_CX, row = ppdev->yPan / CELL_CY;
    LONG cx = x / CELL_CX, cy = y / CELL_CY;
#define MARGIN_X 4
#define MARGIN_Y 2
    if (cx < col + MARGIN_X)                    col = cx - MARGIN_X;
    if (cx > col + MDA_COLS - 1 - MARGIN_X)     col = cx - MDA_COLS + 1 + MARGIN_X;
    if (cy < row + MARGIN_Y)                    row = cy - MARGIN_Y;
    if (cy > row + MDA_ROWS - 1 - MARGIN_Y)     row = cy - MDA_ROWS + 1 + MARGIN_Y;
    col = max(0, min(col, GRID_CX - MDA_COLS));
    row = max(0, min(row, GRID_CY - MDA_ROWS));
    if (col * CELL_CX == ppdev->xPan && row * CELL_CY == ppdev->yPan)
        return FALSE;
    ppdev->xPan = col * CELL_CX;
    ppdev->yPan = row * CELL_CY;
    return TRUE;
}

/* ------------------------------------------------------------------------ */
/* Text.                                                                     */

/* U+00A0..U+00FF in code page 437, as far as it has them. */
static const BYTE gajLatin1[96] = {
    ' ',  0xAD, 0x9B, 0x9C, 'o',  0x9D, '|',  0x15, '"',  'c',  0xA6, 0xAE, 0xAA, '-',  'r',  '-',
    0xF8, 0xF1, 0xFD, '3',  '\'', 0xE6, 0x14, 0xFA, ',',  '1',  0xA7, 0xAF, 0xAC, 0xAB, '/',  0xA8,
    'A',  'A',  'A',  'A',  0x8E, 0x8F, 0x92, 0x80, 'E',  0x90, 'E',  'E',  'I',  'I',  'I',  'I',
    'D',  0xA5, 'O',  'O',  'O',  'O',  0x99, 'x',  'O',  'U',  'U',  'U',  0x9A, 'Y',  'p',  0xE1,
    0x85, 0xA0, 0x83, 'a',  0x84, 0x86, 0x91, 0x87, 0x8A, 0x82, 0x88, 0x89, 0x8D, 0xA1, 0x8C, 0x8B,
    'd',  0xA4, 0x95, 0xA2, 0x93, 'o',  0x94, 0xF6, 'o',  0x97, 0xA3, 0x96, 0x81, 'y',  'p',  0x98
};

/* Text characters; 0 = does not belong in a cell. */
static BYTE jFromUnicode(WCHAR wc)
{
    if (wc >= 0x20 && wc < 0x7F)    return (BYTE)wc;
    if (wc >= 0xA0 && wc <= 0xFF)   return gajLatin1[wc - 0xA0];
    switch (wc) {
    case 0x2013: case 0x2014:       return '-';
    case 0x2018: case 0x2019:       return '\'';
    case 0x201C: case 0x201D:       return '"';
    case 0x2022: case 0x25CF:       return 0x07;
    case 0x2026:                    return '.';
    case 0x2122:                    return 't';
    }
    return wc < 0x20 ? ' ' : '?';
}

/*
 * Symbol fonts: from NT 4.0 on, Windows draws its window buttons, menu arrows
 * and check marks as letters of the font Marlett.
 */
static BYTE jFromSymbol(WCHAR wc)
{
    switch ((BYTE)wc) {
    case '0':                       return '_';     /* minimize       */
    case '1':                       return 0xFE;    /* maximize       */
    case '2':                       return 0xF0;    /* restore        */
    case 'r':                       return 'X';     /* close          */
    case '3': case 'w': case '4':   return 0x10;    /* right          */
    case '5': case 't':             return 0x1E;    /* up             */
    case '6': case 'u':             return 0x1F;    /* down           */
    case '8':                       return 0x10;    /* submenu        */
    case 'a': case 'b':             return 0xFB;    /* check mark     */
    case 'h': case 'i':             return 0x07;    /* bullet         */
    case 's':                       return '?';     /* help           */
    }
    return 0;                                       /* leave it to the pixels */
}

#define MAX_TEXT 200

#ifdef UNIEGA_NT5
/*
 * Vista and 7 mostly pass glyph numbers of the font instead of characters. The
 * font's list of characters tells which is which.
 */
static WCHAR wcFromGlyph(FD_GLYPHSET *pfdg, ULONG g)
{
    ULONG i, j;
    if (pfdg == NULL)
        return 0;
    for (i = 0; i < pfdg->cRuns; i++) {
        const WCRUN *prun = &pfdg->awcrun[i];
        if (prun->wcLow >= 0x2200 && prun->wcLow < 0xF000)
            continue;                           /* nothing we could show */
        if (prun->phg == NULL) {
            if (g >= prun->wcLow && g < (ULONG)prun->wcLow + prun->cGlyphs)
                return (WCHAR)g;
            continue;
        }
        for (j = 0; j < prun->cGlyphs; j++)
            if (prun->phg[j] == g)
                return (WCHAR)(prun->wcLow + j);
    }
    return 0;
}
#endif

/* Lists the characters of a string. Returns how many. */
static ULONG cGetGlyphs(STROBJ *pstro, FONTOBJ *pfo, MDAGLYPH *pg)
{
    GLYPHPOS *pgp;
    ULONG c, i, n = 0;
    BOOL bMore, bSymbol = FALSE;
    LONG x = 0, xNext;
#ifdef UNIEGA_NT5
    BOOL bIndex;
    FD_GLYPHSET *pfdg = NULL;
#endif

    if (pstro->pwszOrg == NULL)
        return 0;
#ifndef UNIEGA_NT3
    {
        IFIMETRICS *pifi = FONTOBJ_pifi(pfo);
        bSymbol = pifi != NULL && pifi->jWinCharSet == SYMBOL_CHARSET;
    }
#endif
#ifdef UNIEGA_NT5
    bIndex = (pstro->flAccel & SO_GLYPHINDEX_TEXTOUT) != 0;
    if (bIndex)
        pfdg = FONTOBJ_pfdg(pfo);
#endif
    if (pstro->pgp == NULL)
        STROBJ_vEnumStart(pstro);
    do {
        if (pstro->pgp != NULL) {
            pgp = pstro->pgp;
            c = pstro->cGlyphs;
            bMore = FALSE;
        } else {
            c = 0;
            pgp = NULL;
            bMore = STROBJ_bEnum(pstro, &c, &pgp);
            if (c == 0 || pgp == NULL)
                break;
        }
        for (i = 0; i < c && n < pstro->cGlyphs && n < MAX_TEXT; i++, n++, pg++) {
            WCHAR wc = pstro->pwszOrg[n];
#ifdef UNIEGA_NT5
            if (bIndex)
                wc = wcFromGlyph(pfdg, wc);
#endif

            /* Fixed pitch: only the first position is given. */
            if (pstro->ulCharInc == 0 || n == 0)
                x = pgp[i].ptl.x;
            else
                x += pstro->ulCharInc;
            if (pstro->ulCharInc != 0)
                xNext = x + pstro->ulCharInc;
            else if (i + 1 < c && pgp[i + 1].ptl.x > x)
                xNext = pgp[i + 1].ptl.x;
            else
                xNext = x + CELL_CX;
            pg->x       = (SHORT)x;
            pg->xNext   = (SHORT)xNext;
            pg->yTop    = (SHORT)pstro->rclBkGround.top;
            pg->yBottom = (SHORT)pstro->rclBkGround.bottom;
            pg->ch      = bSymbol ? jFromSymbol(wc) : jFromUnicode(wc);
            pg->fl      = (BYTE)((n == 0 ? GLYPH_START : 0) | (bSymbol ? GLYPH_SYMBOL : 0));
        }
    } while (bMore && n < pstro->cGlyphs && n < MAX_TEXT);
    return n;
}

/* Gives a cell its text; what it had before stays on file. */
static VOID vPutText(MDACELL *pc, BYTE ch, BYTE jAttr, LONG yText, ULONG sum)
{
    ULONG i;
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
    pc->jAttr  = jAttr;
    pc->yText  = (SHORT)yText;
    pc->bLoose = FALSE;
    pc->bValid = TRUE;
    pc->ulText = pc->ulNow = sum;
}

/*
 * After a string appeared on the screen (before the update of that area): puts
 * its characters in the cells. prcl: the area drawn. prclAll: everything drawn,
 * more than the string if it came with a bitmap. prclSure: where the drawing is
 * certainly visible. Elsewhere only characters whose own pixels changed count, so
 * text behind another window stays hidden.
 */
static VOID vPlaceString(PPDEV ppdev, const MDAGLYPH *pg, ULONG c, const RECTL *prcl,
                         const RECTL *prclAll, const RECTL *prclSure)
{
    RECTL rc;
    BYTE ajCh[GRID_CX];                 /* new characters of the text's row */
    ULONG n;
    BOOL bSpace = TRUE, bSure;
    BYTE jAttr;
    LONG row, yText, cx, cy, x, col = -1, colInk, colFirst = GRID_CX, colLast = -1;

    if (c == 0 || !bCellRect(ppdev, prcl, &rc))
        return;
    yText = (pg->yTop + pg->yBottom) / 2;
    if (yText < 0)
        return;
    row = yText / CELL_CY;
    if (row < rc.top || row >= rc.bottom)
        return;
    vZero(ajCh, sizeof(ajCh));

#define CHANGED(cx, cy) (ulCellSum(ppdev, cx, cy) != ppdev->aCell[cy][cx].ulNow)

    for (n = 0; n < c; n++) {
        /*
         * Within a word the letters go in successive cells, so that wide ones
         * leave no gaps; each word starts where it belongs.
         */
        x = pg[n].x;
        if (bSpace && (x + 1) / CELL_CX > col)
            col = (x + 1) / CELL_CX;
        else
            col++;
        bSpace = pg[n].ch == ' ';
        if (pg[n].ch == 0 || bSpace || x < 0)
            continue;
        colInk = (x + pg[n].xNext) / 2 / CELL_CX;
        if (colInk >= GRID_CX || col >= GRID_CX || col < 0)
            continue;
        if (colInk < rc.left || colInk >= rc.right)
            continue;
        bSure = prclSure != NULL && yText >= prclSure->top && yText < prclSure->bottom &&
                (x + pg[n].xNext) / 2 >= prclSure->left &&
                (x + pg[n].xNext) / 2 < prclSure->right;
        if (!bSure && !CHANGED(colInk, row) &&
            !(row > rc.top && CHANGED(colInk, row - 1)) &&
            !(row + 1 < rc.bottom && CHANGED(colInk, row + 1)))
            continue;
        ajCh[col] = pg[n].ch;
        if (col < colFirst) colFirst = col;
        if (col > colLast)  colLast  = col;
    }
    if (colLast < 0 && (pg->fl & GLYPH_SYMBOL))
        return;                                     /* leave it to the pixels */

    /* Dark on light or light on dark? Whatever most of the text stands on. */
    {
        BYTE aj[CELL_CY][CELL_CX];
        ULONG cLight = 0, cDark = 0;
        for (cx = max(colFirst, rc.left); cx <= colLast && cx < rc.right; cx++) {
            vCellLevels(ppdev, cx, row, aj);
            for (cy = 0; cy < CELL_CY; cy++)
                for (x = 0; x < CELL_CX; x++)
                    if (aj[cy][x] >= 8) cLight++; else cDark++;
        }
        jAttr = cLight >= cDark ? ATTR_REVERSE : ATTR_BRIGHT;
    }

    for (cy = rc.top; cy < rc.bottom; cy++)
        for (cx = 0; cx < GRID_CX; cx++) {
            MDACELL *pc = &ppdev->aCell[cy][cx];
            BOOL bIn = cx >= rc.left && cx < rc.right;
            BYTE ch = cy == row ? ajCh[cx] : 0;
            ULONG sum;

            if (!bIn && ch == 0)
                continue;
            sum = ulCellSum(ppdev, cx, cy);
            if (ch == 0) {
                /* A space, or bits of letters that stand in other cells. */
                if (sum == pc->ulNow && !(cy == row && cx > colFirst && cx < colLast))
                    continue;                       /* not touched */
                if (bRecall(pc, sum)) {
                    pc->ulNow = sum;
                    continue;
                }
                if (cy != row && pc->bValid && pc->ch != ' ' &&
                    (pc->yText < prclAll->top || pc->yText >= prclAll->bottom)) {
                    pc->ulText = pc->ulNow = sum;   /* a neighbour's text stays */
                    continue;
                }
                ch = ' ';
            } else if (!bIn && pc->bValid && pc->ch != ' ' && sum == pc->ulNow) {
                continue;                           /* too long: others go first */
            }
            vPutText(pc, ch, jAttr, yText, sum);
            pc->bLoose = (BYTE)(ch != ' ' && (!bIn || bBlank(ppdev, cx, cy)));
            if (!bIn && ppdev->bEnabled && ppdev->pjScreen != NULL)
                vShowCell(ppdev, cx, cy);           /* vUpdateRect does the others */
        }
#undef CHANGED
    if (colLast >= 0)
        vDropLoose(ppdev, colLast + 1, row);
}

/* The one rectangle that pco lets through, or NULL if there are more. */
static const RECTL *prclClip(PPDEV ppdev, CLIPOBJ *pco, RECTL *prclScreen)
{
    if (pco == NULL || pco->iDComplexity == DC_TRIVIAL) {
        prclScreen->left = 0; prclScreen->top = 0;
        prclScreen->right = SCR_CX; prclScreen->bottom = PDEV_CY(ppdev);
        return prclScreen;
    }
    return pco->iDComplexity == DC_RECT ? &pco->rclBounds : NULL;
}

/* Text was drawn on the screen, in prcl. */
VOID vMdaText(PPDEV ppdev, STROBJ *pstro, FONTOBJ *pfo, CLIPOBJ *pco, RECTL *prcl)
{
    RECTL rclScreen;
    ULONG c = cGetGlyphs(pstro, pfo, ppdev->aGlyph);
    vPlaceString(ppdev, ppdev->aGlyph, c, prcl, prcl, prclClip(ppdev, pco, &rclScreen));
}

#ifdef MDA_BITMAPS

static __inline BOOL bGlyphIn(const MDAGLYPH *pg, const RECTL *prcl)
{
    LONG x = (pg->x + pg->xNext) / 2, y = (pg->yTop + pg->yBottom) / 2;
    return x >= prcl->left && x < prcl->right && y >= prcl->top && y < prcl->bottom;
}

/* Something was drawn over part of a bitmap: forget the text there. */
VOID vMdaBitmapForget(DSURF *pds, const RECTL *prcl)
{
    ULONG i, n = 0;
    for (i = 0; i < pds->cGlyphs; i++)
        if (!bGlyphIn(&pds->pGlyphs[i], prcl))
            pds->pGlyphs[n++] = pds->pGlyphs[i];
    pds->cGlyphs = n;
}

/* Remembers text of a bitmap, as far as it is inside prclClip. */
static VOID vRemember(DSURF *pds, const MDAGLYPH *pg, ULONG c, const RECTL *prclClip)
{
    ULONG i;
    if (c == 0)
        return;
    if (pds->pGlyphs == NULL) {
        pds->pGlyphs = (MDAGLYPH *)EngAllocMem(0, MDA_BITMAP_GLYPHS * sizeof(MDAGLYPH), ALLOC_TAG);
        if (pds->pGlyphs == NULL)
            return;
    }
    for (i = 0; i < c && pds->cGlyphs < MDA_BITMAP_GLYPHS; i++)
        if (bGlyphIn(&pg[i], prclClip))
            pds->pGlyphs[pds->cGlyphs++] = pg[i];
}

VOID vMdaBitmapText(DSURF *pds, STROBJ *pstro, FONTOBJ *pfo, RECTL *prclClip)
{
    MDAGLYPH *pg = (MDAGLYPH *)EngAllocMem(0, MAX_TEXT * sizeof(MDAGLYPH), ALLOC_TAG);
    if (pg == NULL)
        return;
    vRemember(pds, pg, cGetGlyphs(pstro, pfo, pg), prclClip);
    EngFreeMem(pg);
}

/* Next character that belongs to prcl after a move by dx, dy. */
static BOOL bNextMoved(const DSURF *pds, ULONG *pi, const RECTL *prcl, LONG dx, LONG dy,
                       MDAGLYPH *pg)
{
    while (*pi < pds->cGlyphs) {
        *pg = pds->pGlyphs[(*pi)++];
        pg->x       = (SHORT)(pg->x + dx);
        pg->xNext   = (SHORT)(pg->xNext + dx);
        pg->yTop    = (SHORT)(pg->yTop + dy);
        pg->yBottom = (SHORT)(pg->yBottom + dy);
        if (bGlyphIn(pg, prcl))
            return TRUE;
    }
    return FALSE;
}

/* A bitmap was copied into prcl of another; dx, dy: source to destination. */
VOID vMdaBitmapToBitmap(DSURF *pdsDst, DSURF *pdsSrc, const RECTL *prcl, LONG dx, LONG dy)
{
    MDAGLYPH g;
    ULONG i = 0;
    if (pdsDst == pdsSrc)
        return;
    while (bNextMoved(pdsSrc, &i, prcl, dx, dy, &g))
        vRemember(pdsDst, &g, 1, prcl);
}

/* The same to the screen, string by string. */
VOID vMdaBitmapToScreen(PPDEV ppdev, DSURF *pds, CLIPOBJ *pco, const RECTL *prcl,
                        LONG dx, LONG dy)
{
    RECTL rclScreen;
    MDAGLYPH *pg = ppdev->aGlyph, g;
    ULONG i = 0, n = 0;
    BOOL b;

    do {
        b = bNextMoved(pds, &i, prcl, dx, dy, &g);
        if (n != 0 && (!b || (g.fl & GLYPH_START) || g.x < pg[n - 1].x ||
                       g.yTop != pg[0].yTop || n == MAX_TEXT)) {
            RECTL rcl;
            rcl.left   = max(pg[0].x, prcl->left);
            rcl.right  = min(pg[n - 1].xNext, prcl->right);
            rcl.top    = max(pg[0].yTop, prcl->top);
            rcl.bottom = min(pg[0].yBottom, prcl->bottom);
            vPlaceString(ppdev, pg, n, &rcl, prcl, prclClip(ppdev, pco, &rclScreen));
            n = 0;
        }
        if (b)
            pg[n++] = g;
    } while (b);
}

HBITMAP APIENTRY DrvCreateDeviceBitmap(DHPDEV dhpdev, SIZEL sizl, ULONG iFormat)
{
    PPDEV ppdev = (PPDEV)dhpdev;
    DSURF *pds;
    HBITMAP hbm;

    /* Others GDI makes itself. */
    if (iFormat != ppdev->iFormat || sizl.cx <= 0 || sizl.cy <= 0 ||
        sizl.cx > 2 * SCR_CX || sizl.cy > 2 * PAN_CY)
        return NULL;
    pds = (DSURF *)EngAllocMem(FL_ZERO_MEMORY, sizeof(DSURF), ALLOC_TAG);
    if (pds == NULL)
        return NULL;
    pds->hbmShadow = EngCreateBitmap(sizl, ((sizl.cx * ppdev->cBpp + 31) / 32) * 4,
                                     iFormat, BMF_TOPDOWN, NULL);
    if (pds->hbmShadow == NULL)
        goto fail;
    if (!EngAssociateSurface((HSURF)pds->hbmShadow, ppdev->hdevEng, 0) ||
        (pds->psoShadow = EngLockSurface((HSURF)pds->hbmShadow)) == NULL)
        goto fail;
    hbm = EngCreateDeviceBitmap((DHSURF)pds, sizl, iFormat);
    if (hbm == NULL)
        goto fail;
    if (!EngAssociateSurface((HSURF)hbm, ppdev->hdevEng, HOOKS_FLAGS)) {
        EngDeleteSurface((HSURF)hbm);
        return NULL;                    /* pds went with it */
    }
    return hbm;

fail:
    DrvDeleteDeviceBitmap((DHSURF)pds);
    return NULL;
}

VOID APIENTRY DrvDeleteDeviceBitmap(DHSURF dhsurf)
{
    DSURF *pds = (DSURF *)dhsurf;
    if (pds->psoShadow)
        EngUnlockSurface(pds->psoShadow);
    if (pds->hbmShadow)
        EngDeleteSurface((HSURF)pds->hbmShadow);
    if (pds->pGlyphs)
        EngFreeMem(pds->pGlyphs);
    EngFreeMem(pds);
}

#endif /* MDA_BITMAPS */
/*
 * Part of the screen was copied to prcl from ptlSrc (scrolling, moving a
 * window), before the update of that area: its text moves along.
 */
VOID vMdaMoveText(PPDEV ppdev, RECTL *prcl, POINTL *pptlSrc, RECTL *prclClip)
{
    RECTL rc;
    LONG cx, cy, x, y, dx = pptlSrc->x - prcl->left, dy = pptlSrc->y - prcl->top;
    LONG ix, iy, w, h;

    if (!bCellRect(ppdev, prclClip, &rc))
        return;
    w = rc.right - rc.left;
    h = rc.bottom - rc.top;
    /* Walk away from the source, so that no cell is overwritten before use. */
    for (iy = 0; iy < h; iy++)
        for (ix = 0; ix < w; ix++) {
            MDACELL *pc, *pcSrc;
            ULONG sum;
            cy = dy < 0 ? rc.bottom - 1 - iy : rc.top + iy;
            cx = dx < 0 ? rc.right - 1 - ix : rc.left + ix;
            x = cx * CELL_CX + CELL_CX / 2;
            y = cy * CELL_CY + CELL_CY / 2;
            pc = &ppdev->aCell[cy][cx];
            if (x < prclClip->left || x >= prclClip->right ||
                y < prclClip->top || y >= prclClip->bottom)
                continue;
            sum = ulCellSum(ppdev, cx, cy);
            if (sum == pc->ulNow)
                continue;
            x += dx;
            y += dy;
            if (x < 0 || y < 0 || x >= SCR_CX || y >= PDEV_CY(ppdev))
                continue;
            pcSrc = &ppdev->aCell[y / CELL_CY][x / CELL_CX];
            if (pcSrc->bValid)
                vPutText(pc, pcSrc->ch, pcSrc->jAttr, pcSrc->yText - dy, sum);
            else
                pc->bValid = FALSE;
            pc->ulNow = sum;
        }
}

#endif /* UNIMDA */
