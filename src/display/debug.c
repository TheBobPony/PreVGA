/*
 * UniEGA display driver - debug log.
 *
 * With UNIEGA_VBOXLOG defined, messages go to I/O port 0x504, the VirtualBox
 * VMMDev backdoor log port; they show up in the VM's VBox.log as
 * "VMMDev: Guest Log: ..." lines. On real hardware the port is unused.
 */

#include "driver.h"

#ifdef UNIEGA_VBOXLOG

static VOID vPutc(CHAR c)
{
    __asm {
        mov dx, 0x504
        mov al, c
        out dx, al
    }
}

static VOID vPuts(const CHAR *psz)
{
    while (*psz) vPutc(*psz++);
}

static VOID vPutHex(ULONG ul)
{
    static const CHAR hex[] = "0123456789ABCDEF";
    LONG i;
    for (i = 28; i >= 0; i -= 4)
        vPutc(hex[(ul >> i) & 0xF]);
}

static VOID vPutDec(LONG l)
{
    CHAR buf[12];
    LONG i = 0;
    ULONG ul;
    if (l < 0) { vPutc('-'); ul = (ULONG)(-l); } else ul = (ULONG)l;
    do { buf[i++] = (CHAR)('0' + ul % 10); ul /= 10; } while (ul);
    while (i) vPutc(buf[--i]);
}

/* Supports %s, %x (8 hex digits) and %d. */
VOID vDbg(const CHAR *pszFmt, ...)
{
    va_list ap;
    va_start(ap, pszFmt);
    vPuts("uniega: ");
    for (; *pszFmt; pszFmt++) {
        if (*pszFmt != '%') { vPutc(*pszFmt); continue; }
        switch (*++pszFmt) {
        case 's': vPuts(va_arg(ap, const CHAR *)); break;
        case 'x': vPutHex(va_arg(ap, ULONG)); break;
        case 'd': vPutDec(va_arg(ap, LONG)); break;
        case 0:   pszFmt--; break;
        default:  vPutc(*pszFmt); break;
        }
    }
    va_end(ap);
    vPutc('\n');
}

#endif
