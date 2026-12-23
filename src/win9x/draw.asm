; PreVGA for Windows 95, 98 and ME - the inner loops, and thunks to the DIB engine.
        .386

DGROUP  group _DATA

ifdef UNI_PLANAR
_PAT    segment para public 'FARDATA' use16     ; 16 pixels (4x4) per pattern
extrn   _abPat : byte
_PAT    ends
endif

_DATA   segment word public 'DATA' use16
        public  _awLine, _abPix, _abOut, _awPal, _dwFetch, _wCount, _wRow
_awLine dw      SCR_CX dup (0)
_abPix  db      SCR_CX dup (0)
_abOut  db      4 * (SCR_CX / 8 + 2) dup (0)
_awPal  dw      256 dup (0)
_dwFetch dd     0
_wCount dw      0
_wRow   dw      0
extrn   _wBpp : word
extrn   _wShadowSel : word
extrn   _wVideoSel : word
extrn   _wIndexSel : word                       ; 5:5:5 colour -> entry of awLine
extrn   _wPalettized : word
extrn   _lpDriverPDevice : dword
OUTLEN  equ     SCR_CX / 8 + 2
ifdef UNI_PLANAR
; Palette entry -> one bit in the byte of each plane.
adPlane label   dword
i       = 0
        rept    16
        dd      (i and 1) + ((i and 2) shl 7) + ((i and 4) shl 14) + ((i and 8) shl 21)
i       = i + 1
        endm
else
; Dither matrix, 8x8: a pixel is lit if its entry is below the level. See
; src\display\screencga.c for why it is not the usual one.
abThresh db     0,48,32,16, 2,50,34,18,  40,24, 8,56,42,26,10,58
        db      4,52,36,20, 6,54,38,22,  44,28,12,60,46,30,14,62
        db      3,51,35,19, 1,49,33,17,  43,27,11,59,41,25, 9,57
        db      7,55,39,23, 5,53,37,21,  47,31,15,63,45,29,13,61
endif
_DATA   ends

_TEXT   segment word public 'CODE' use16
        assume  cs:_TEXT, ds:DGROUP

; WORD ColorEntry(WORD c)
        public  ColorEntry_
ColorEntry_ proc near
        push    es
        push    bx
        mov     es, _wIndexSel
        mov     bx, ax
        and     bx, 7FFFh
        add     bx, bx
        mov     ax, es:[bx]
        pop     bx
        pop     es
        ret
ColorEntry_ endp

; void FetchLine(void): shadow pixels -> awLine
        public  FetchLine_
FetchLine_ proc near
        pushad
        push    fs
        push    gs
        mov     gs, _wIndexSel
        mov     fs, _wShadowSel
        mov     esi, _dwFetch
        mov     cx, _wCount
        mov     di, offset DGROUP:_awLine
        xor     ebx, ebx
        mov     ax, _wBpp
        cmp     ax, 4
        je      f4
        cmp     ax, 8
        je      f8
        cmp     ax, 16
        je      f16
f32:    mov     eax, fs:[esi]
        add     esi, 4
        mov     bl, al                  ; blue
        shr     bl, 3
        shr     eax, 6
        mov     dx, ax                  ; green in bits 5-9
        and     dx, 03E0h
        or      bx, dx
        shr     eax, 3
        and     ax, 7C00h
        or      bx, ax
        add     bx, bx
        mov     ax, gs:[bx]
        mov     [di], ax
        add     di, 2
        xor     bx, bx
        dec     cx
        jnz     f32
        jmp     fdone
f16:    mov     bx, fs:[esi]
        add     esi, 2
        mov     ax, bx
        and     bx, 0FFC0h              ; red, upper 5 bits of green: 2 * 5:5:5
        and     ax, 001Fh
        add     ax, ax
        or      bx, ax
        mov     ax, gs:[bx]
        mov     [di], ax
        add     di, 2
        dec     cx
        jnz     f16
        jmp     fdone
f8:     mov     bl, fs:[esi]
        inc     esi
        mov     bh, 0
        add     bx, bx
        mov     ax, _awPal[bx]
        mov     [di], ax
        add     di, 2
        dec     cx
        jnz     f8
        jmp     fdone
f4:     shr     cx, 1
f4a:    mov     al, fs:[esi]
        inc     esi
        mov     bl, al
        shr     bl, 4
        add     bx, bx
        mov     dx, _awPal[bx]
        mov     [di], dx
        mov     bl, al
        and     bx, 15
        add     bx, bx
        mov     dx, _awPal[bx]
        mov     [di + 2], dx
        xor     bx, bx
        add     di, 4
        dec     cx
        jnz     f4a
fdone:  pop     gs
        pop     fs
        popad
        ret
FetchLine_ endp

ifdef UNI_PLANAR
; void DitherLine(void): patterns -> palette entries
        public  DitherLine_
DitherLine_ proc near
        pusha
        push    es
        mov     ax, seg _abPat
        mov     es, ax
        mov     dx, _wRow
        and     dx, 3
        shl     dx, 2
        mov     cx, _wCount
        shr     cx, 2
        mov     si, offset DGROUP:_awLine
        mov     di, offset DGROUP:_abPix
d1:     mov     bx, [si]
        add     bx, dx
        mov     al, es:_abPat[bx]
        mov     bx, [si + 2]
        add     bx, dx
        mov     ah, es:_abPat[bx + 1]
        mov     [di], ax
        mov     bx, [si + 4]
        add     bx, dx
        mov     al, es:_abPat[bx + 2]
        mov     bx, [si + 6]
        add     bx, dx
        mov     ah, es:_abPat[bx + 3]
        mov     [di + 2], ax
        add     si, 8
        add     di, 4
        dec     cx
        jnz     d1
        pop     es
        popa
        ret
DitherLine_ endp

; void PlanesLine(void): palette entries -> a line for each plane
        public  PlanesLine_
PlanesLine_ proc near
        pushad
        mov     cx, _wCount
        shr     cx, 3
        mov     si, offset DGROUP:_abPix
        mov     di, offset DGROUP:_abOut
        xor     ebx, ebx
p1:     xor     eax, eax
        rept    8
        mov     bl, [si]
        inc     si
        add     eax, eax
        or      eax, adPlane[ebx * 4]
        endm
        mov     [di], al
        mov     [di + OUTLEN], ah
        shr     eax, 16
        mov     [di + 2 * OUTLEN], al
        mov     [di + 3 * OUTLEN], ah
        inc     di
        dec     cx
        jnz     p1
        popad
        ret
PlanesLine_ endp

; void PutPlanes(WORD dest). Planes that are alike (black, white, gray, text on
; white) are written together: the card is far slower than the comparison.
        public  PutPlanes_
PutPlanes_ proc near
        pusha
        push    es
        push    bp
        mov     bp, ax                  ; destination
        mov     bh, 0                   ; planes done
        mov     bl, 1                   ; the plane at hand
        mov     si, offset DGROUP:_abOut
        cld
q1:     test    bh, bl
        jnz     q5
        mov     al, bl                  ; planes to write
        mov     ah, bl
        mov     dx, si
q2:     add     ah, ah                  ; the others after it
        add     dx, OUTLEN
        cmp     ah, 16
        jae     q3
        push    si
        mov     di, dx
        push    ds
        pop     es
        mov     cx, _wCount
        shr     cx, 3
        repe    cmpsb
        pop     si
        jne     q2
        or      al, ah
        jmp     q2
q3:     or      bh, al
        mov     dx, 3C4h
        mov     ah, al
        mov     al, 2
        out     dx, al
        inc     dx
        mov     al, ah
        out     dx, al
        push    si
        mov     es, _wVideoSel
        mov     di, bp
        mov     cx, _wCount
        shr     cx, 3
        shr     cx, 1
        jnc     q4
        movsb
q4:     rep     movsw
        pop     si
q5:     add     si, OUTLEN
        add     bl, bl
        cmp     bl, 16
        jb      q1
        pop     bp
        pop     es
        popa
        ret
PutPlanes_ endp

else
; void BitsLine(WORD high): levels -> one bit per pixel in abOut[high]
        public  BitsLine_
BitsLine_ proc near
        pusha
        mov     si, offset DGROUP:_awLine
        add     si, ax
        mov     di, offset DGROUP:_abOut
        or      ax, ax
        jz      b0
        add     di, OUTLEN
b0:     mov     bx, _wRow
        and     bx, 7
        shl     bx, 3
        mov     cx, _wCount
        shr     cx, 3
b1:
n       = 0
        rept    8
        mov     al, [si + n * 2]
        cmp     abThresh[bx + n], al    ; carry if the pixel is lit
        adc     ah, ah
n       = n + 1
        endm
        mov     [di], ah
        inc     di
        add     si, 16
        dec     cx
        jnz     b1
        popa
        ret
BitsLine_ endp
endif

; ---------------------------------------------------------------------------
; Screen switches to and from full-screen DOS programs, from interrupt 2Fh.
; (After sswhook.asm of boxv9x.)

extrn   SwitchToBgnd_ : far
extrn   SwitchToFgnd_ : far
        public  _OldInt2Fh, SWHook_
_OldInt2Fh dd   0
SWHook_ proc    far
        cmp     ax, 4001h
        je      hk
        cmp     ax, 4002h
        je      hk
        jmp     cs:_OldInt2Fh
hk:     push    ds
        push    es
        pushad
        mov     bp, sp
        and     word ptr [bp + 4 + 4 + 32], not 1       ; carry clear: allowed
        mov     bx, DGROUP
        mov     ds, bx
        cmp     ax, 4001h
        jne     hk2
        call    SwitchToBgnd_
        jmp     short hk3
hk2:    call    SwitchToFgnd_
hk3:    popad
        pop     es
        pop     ds
        iret
SWHook_ endp

; ---------------------------------------------------------------------------
; Functions the DIB engine does for us. Some take one more argument, always the
; last: it goes below the return address. (After dibthunk.asm of boxv9x.)

FWD     macro   name
extrn   DIB_&name : far
        public  name
name:   jmp     DIB_&name
        endm
THK     macro   name, param
extrn   DIB_&name&Ext : far
        public  name
name:   mov     ax, DGROUP
        mov     es, ax
        pop     ecx
        push    es:param
        push    ecx
        jmp     DIB_&name&Ext
        endm

ifndef UNIMDA                           ; screenmda.c has its own
        FWD     BitBlt
        FWD     ExtTextOut
endif
        FWD     ColorInfo
        FWD     EnumDFonts
        FWD     Output
        FWD     Pixel
        FWD     StrBlt
        FWD     ScanLR
        FWD     DeviceMode
        FWD     GetCharWidth
        FWD     DeviceBitmap
        FWD     FastBorder
        FWD     SetAttribute
        FWD     CreateDIBitmap
        FWD     DibToDevice
        FWD     StretchBlt
        FWD     StretchDIBits
        FWD     SelectBitmap
        FWD     BitmapBits
        FWD     Inquire
        THK     EnumObj, _lpDriverPDevice
        THK     RealizeObject, _lpDriverPDevice
        THK     DibBlt, _wPalettized
        THK     GetPalette, _lpDriverPDevice
        THK     SetPaletteTranslate, _lpDriverPDevice
        THK     GetPaletteTranslate, _lpDriverPDevice
        THK     UpdateColors, _lpDriverPDevice

extrn   PVSETCURSOR : far
        public  SetCursor
SetCursor: jmp  PVSETCURSOR             ; windows.h has its own SetCursor
_TEXT   ends
        end
