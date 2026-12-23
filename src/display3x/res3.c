/*
 * UniEGA display driver for NT 3.x - the resources Windows loads from it.
 *
 * NT 3.1's USER takes the metrics, system colours, cursors and message icons
 * from the display driver, and window parts (arrows, buttons) if they are there;
 * NT 3.5 and 3.51 take the metrics, and ask for window parts through
 * DrvGetResourceId. On desktops of less than 480 lines these are smaller, as in
 * the EGA and CGA drivers of Windows 3.x.
 *
 * All this depends on the desktop, so there are no such resources in the file:
 * they are packed (res\nt3res.h). This code unpacks them, builds a resource
 * directory in memory and enters that in the image header, where FindResource
 * looks it up. If that fails, the file's own RCDATA 1 is still there.
 */

#include "driver.h"
#include "nt3res.h"

#define RES_BIG   0x4000                    /* only for desktops of 480 lines */
#define RES_SMALL 0x8000                    /* only for smaller ones */
#define SUBDIR    IMAGE_RESOURCE_DATA_IS_DIRECTORY
#define TYPE_BITMAP 2

extern IMAGE_DOS_HEADER __ImageBase;

typedef IMAGE_RESOURCE_DIRECTORY       DIR;
typedef IMAGE_RESOURCE_DIRECTORY_ENTRY ENTRY;

/* A resource below its type: a directory with one language, and the data's place. */
typedef struct {
    DIR   dir;
    ENTRY lang;
    IMAGE_RESOURCE_DATA_ENTRY data;
} LEAF;

typedef struct {
    WORD  type;
    WORD  id;
    DWORD cb;                               /* the data follows, padded to 4 bytes */
} ITEM;

#define MAX_TYPES 8

static struct {
    DIR   root;
    ENTRY aType[MAX_TYPES];
    BYTE  ajDirs[MAX_TYPES * sizeof(DIR) + RES3_COUNT * sizeof(ENTRY)];
    LEAF  aLeaf[RES3_COUNT];
} gTree;

static DWORD gadwRes[(RES3_SIZE + 3) / 4];
static BOOL gbLoaded, gbSmall;

static VOID vUnpack(VOID)
{
    const BYTE *pj = gajPacked, *pjEnd = gajPacked + sizeof(gajPacked);
    BYTE *pjOut = (BYTE *)gadwRes, *pjLimit = pjOut + RES3_SIZE;
    ULONG flags = 1;

    while (pj < pjEnd && pjOut < pjLimit) {
        if (flags == 1)
            flags = *pj++ | 0x100;
        if (flags & 1) {
            ULONG v = pj[0] | (pj[1] << 8), n = (v & 15) + 3;
            const BYTE *pjFrom = pjOut - (v >> 4) - 1;
            pj += 2;
            while (n-- && pjOut < pjLimit)
                *pjOut++ = *pjFrom++;
        } else {
            *pjOut++ = *pj++;
        }
        flags >>= 1;
    }
}

BOOL bLoadResources(BOOL bSmall)
{
    BYTE *pjBase = (BYTE *)&__ImageBase, *pjTree = (BYTE *)&gTree;
    IMAGE_NT_HEADERS *pnt = (IMAGE_NT_HEADERS *)(pjBase + __ImageBase.e_lfanew);
    IMAGE_DATA_DIRECTORY *pdd = &pnt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_RESOURCE];
    BYTE *pj, *pjEnd, *pjDir = gTree.ajDirs;
    LEAF *pLeaf = gTree.aLeaf;
    DIR *pDir = NULL;
    ENTRY *pe;
    DWORD type = 0, dwOld;

    if (gbLoaded)
        return gbSmall;
    gbLoaded = TRUE;
#ifndef RES3_SMALL
    bSmall = FALSE;
#endif
    vUnpack();

    pj = (BYTE *)gadwRes;
    pjEnd = pj + RES3_SIZE;
    while (pj < pjEnd) {
        ITEM *pi = (ITEM *)pj;
        BYTE *pjData = pj + sizeof(ITEM);
        pj = pjData + ((pi->cb + 3) & ~3);
        if (pi->type & (bSmall ? RES_BIG : RES_SMALL))
            continue;
        if (pDir == NULL || (DWORD)(pi->type & 0xFF) != type) {     /* the next type */
            type = pi->type & 0xFF;
            if (pDir != NULL)
                pjDir = (BYTE *)((ENTRY *)(pDir + 1) + pDir->NumberOfIdEntries);
            pDir = (DIR *)pjDir;
            pe = &gTree.aType[gTree.root.NumberOfIdEntries++];
            pe->Name = type;
            pe->OffsetToData = SUBDIR | (DWORD)(pjDir - pjTree);
        }
        pe = (ENTRY *)(pDir + 1) + pDir->NumberOfIdEntries++;
        pe->Name = pi->id;
        pe->OffsetToData = SUBDIR | (DWORD)((BYTE *)pLeaf - pjTree);
        pLeaf->dir.NumberOfIdEntries = 1;
        pLeaf->lang.Name = 0x409;
        pLeaf->lang.OffsetToData = (DWORD)((BYTE *)&pLeaf->data - pjTree);
        pLeaf->data.OffsetToData = (DWORD)(pjData - pjBase);
        pLeaf->data.Size = pi->cb;
        pLeaf++;
    }

    if (!VirtualProtect(pdd, sizeof(*pdd), PAGE_WRITECOPY, &dwOld) &&
        !VirtualProtect(pdd, sizeof(*pdd), PAGE_READWRITE, &dwOld)) {
        DBG_PRINT(("resources: header is read-only, error %d", GetLastError()));
        return FALSE;
    }
    pdd->VirtualAddress = (DWORD)(pjTree - pjBase);
    pdd->Size = sizeof(gTree);
    VirtualProtect(pdd, sizeof(*pdd), dwOld, &dwOld);
    gbSmall = bSmall;
    DBG_PRINT(("resources: small %d", bSmall));
    return gbSmall;
}

/* NT 3.5 and 3.51: our own window part for this one? 0: use Windows' own. */
ULONG APIENTRY DrvGetResourceId(ULONG iResId, ULONG iResType)
{
    return gbSmall && iResType == TYPE_BITMAP ? iResId : 0;
}
