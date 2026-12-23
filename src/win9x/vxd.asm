; PreVGA for Windows 95, 98 and ME - prevga.vxd, for DOS programs: colors in a window, and
; full screen on an EGA, and both on a CGA, Hercules and MDA.
;
; Windows takes the colors of a DOS window from the color table (DAC) of a VGA, of which
; the VDD keeps a copy for each virtual machine. The BIOS of an older card never fills
; it, so that all colors were black. This device fills it for each new virtual machine
; with the 64 colors of an EGA. The INF names it as the mini-VDD, and the VDD loads it.
;
; For each DOS program the VDD also keeps a copy of the registers of the card. While a
; program has the whole screen it writes to the card directly, so the VDD refills the copy
; by reading the card: at the first letter the program writes, and when the screen goes back
; to Windows. The registers of an EGA cannot be read, only ones come back (some later cards
; let read all but the colors). With those the VDD wiped text and font, and the window said
; that there was not enough memory to display the program. So this device puts the right values
; in the copy, from the tables of the BIOS, before the VDD uses it.
;
; SAVE_REGISTERS comes while the copy is being filled. The VDD counts the pages of the program's memory right after that, without any call in between, so
; the return address of its routine is changed to come here first. If that routine is not the
; known one, the first of the other hooks below does it.
;
; On a Hercules or MDA, Windows refused to show a DOS program in a window at all: see MonoInit,
; CrtPort and Mirror.

.386p

; Messages
DEVICE_INIT     equ 1Bh                 ; Sys_Dynamic_Device_Init: the VDD has loaded us
STATIC_INIT     equ 1                   ; Device_Init: SYSTEM.INI names us, in ME
VM_CREATED      equ 7                   ; Create_VM
SYS_VM_READY    equ 9                   ; VM_Init: the new machine is the current one
VM_GONE         equ 0Bh                 ; VM_Not_Executeable
NEW_FOCUS       equ 0Fh                 ; Set_Device_Focus: EDX = device or 0 for all
VDD_ID          equ 0Ah
BYTE_OUTPUT     equ 4
MONO            equ 3B4h                ; the 6845 of an MDA or Hercules

; What the VDD can call in a mini-VDD
RESET_BANK      equ 3
SAVE_REGISTERS  equ 8
RESTORE_REGS    equ 9
ENABLE_TRAPS    equ 13
NOT_BUSY        equ 15
CRTC_OUT        equ 17

; The VDD's copy of the registers, the same in Windows 95, 98 and ME
C_CRTC          equ 0Ch                 ; 25 of them
C_INDEX         equ 4Ch                 ; attributes, sequencer, CRTC, graphics controller
C_ATTR          equ 50h                 ; 21
C_SEQ           equ 66h                 ; 5
C_MISC          equ 6Bh
C_GDC           equ 76h                 ; 9
C_MISCIN        equ 96h                 ; the same as C_MISC, as a VGA gives it back
C_DAC           equ 0A0h                ; number, red, green, blue

; The tables of the BIOS, 64 bytes for each mode
T_LINES         equ 2                   ; of a letter
T_SEQ           equ 5                   ; from register 1
T_MISC          equ 9
T_CRTC          equ 10
T_ATTR          equ 35
T_GDC           equ 55

VMM     macro   service
        int     20h
        dw      service, 1
        endm

HOOK    macro   number, old, new
        mov     eax, [edi + number * 4]
        mov     ds:old, eax
        mov     dword ptr [edi + number * 4], offset new
        endm

; Corrects the copy if it has just been filled, then goes on to an earlier hook.
FIXED   macro   old, new
        local   none
new:    call    Fix
        cmp     ds:old, 0
        je      short none
        jmp     dword ptr ds:old
none:   ret
        endm

_LTEXT  segment dword public use32 'LCODE'
        assume  cs:_LTEXT, ds:nothing, es:nothing, ss:nothing

        public  PREVGA_DDB
PREVGA_DDB label byte
        dd      0                       ; next
        dw      400h, 0                 ; DDK version, no device number
        db      1, 0                    ; version
        dw      0
        db      'PREVGA  '
        dd      80000000h               ; any place in the order
        dd      offset Control
        dd      0, 0, 0, 0              ; no API
        dd      0
        dd      0, 0, 0                 ; no services
        db      'verP'
        dd      80                      ; size of this
        db      '1vsR', '2vsR', '3vsR'

; In here because the VDD refused the file when it had a data segment of its own.
dwCopy  dd      0                       ; the copy that has just been filled,
dwOwner dd      0                       ; and its machine
dwBack  dd      0                       ; where the VDD's routine returns to
hTimer  dd      0
dwScreen dd     0                       ; the machine that has the screen
dwTable dd      0                       ; the table for mini-VDDs, 0 without a mono card
dwFlags dd      0                       ; address of the VDD's flags, if there is no EGA or VGA
bRepeat dd      0                       ; the memory of the card repeats every 4 KB
dwPort  dd      0                       ; the 6845 if there is no EGA or VGA: 3D4h or MONO
bPorts  dd      0                       ; the handlers of our ports are there
Old3    dd      0
Old8    dd      0
Old9    dd      0
Old13   dd      0
Old15   dd      0
Old17   dd      0
dwOffset dd     0                       ; from a machine's handle to its copy, for a CGA

; EAX = message, EBX = virtual machine. Carry set would mean failure.
Control proc near
        cmp     eax, NEW_FOCUS
        je      focus
        cmp     eax, SYS_VM_READY
        je      ready
        cmp     eax, VM_CREATED
        je      create
        cmp     eax, VM_GONE
        je      gone
        cmp     eax, STATIC_INIT
        je      short init
        cmp     eax, DEVICE_INIT
        jne     done

init:   pushad
        cmp     byte ptr ds:[487h], 0   ; no BIOS of an EGA or VGA
        jne     short init1
        movzx   eax, word ptr ds:[463h]
        mov     ds:dwPort, eax
init1:  int     20h                     ; VDD_Get_Mini_Dispatch_Table: EDI
        dw      14, VDD_ID
        HOOK    RESET_BANK, Old3, New3
        HOOK    SAVE_REGISTERS, Old8, New8
        HOOK    RESTORE_REGS, Old9, New9
        HOOK    ENABLE_TRAPS, Old13, New13
        HOOK    NOT_BUSY, Old15, New15
        cmp     ds:dwPort, 0
        je      short init9
        lea     eax, [edi - 12]
        mov     ds:dwFlags, eax
        HOOK    CRTC_OUT, Old17, New17
        cmp     ds:dwPort, MONO
        jne     short init9
        call    MonoInit
init9:  popad
        jmp     done

ready:  test    byte ptr ds:[489h], 1   ; a VGA's BIOS runs: it fills the table itself
        jnz     done
        call    FillTable
        cmp     ds:dwPort, 0
        je      done
        call    FillRegs
        jmp     done

; The VDD lets every machine write to 3D8h and 3D9h. It installs that later than DEVICE_INIT
; (and Windows ends if they are taken), but before the first DOS program.
create: cmp     ds:dwPort, 0
        je      done
        push    edi
        mov     edi, ds:dwFlags         ; no VGA: 95 and 98 see that themselves, ME does not and
        or      dword ptr [edi], 1      ; crashed when it had an error to show
        pop     edi
        cmp     ds:dwPort, MONO
        jne     short create1
        call    MonoFlags
        call    MonoPages
create1:
        cmp     ds:bPorts, 0
        jne     done
        mov     ds:bPorts, 1
        pushad
        mov     edx, ds:dwPort          ; 3D8h and 3D9h, or 3B8h and 3BFh
        add     edx, 4
        call    TakePort
        inc     edx
        test    dl, 40h
        jnz     short create2
        mov     dl, 0BFh
create2:
        call    TakePort
        cmp     dl, 0BFh
        jne     short create3
        mov     dl, 0B4h                ; the VDD does not watch the 6845 of a mono card
        mov     esi, offset CrtPort
        call    TakeFor
        inc     edx
        mov     esi, offset CrtPort
        call    TakeFor
create3:
        popad
        jmp     done

gone:   cmp     ebx, ds:dwOwner
        jne     done
        mov     dword ptr ds:dwCopy, 0
done:   clc
        ret

focus:  test    edx, edx                ; in case that no hook comes after all
        jz      short focus1
        cmp     edx, VDD_ID
        jne     done
focus1: call    MonoFlags
        call    ShowMode
        cmp     ds:hTimer, 0
        jne     done
        pushad
        mov     eax, 1                  ; ms: before the window is drawn
        mov     esi, offset Later
        VMM     3Ch                     ; Set_Global_Time_Out
        mov     ds:hTimer, esi
        popad
        jmp     done
Control endp

; With an MDA or Hercules the VDD left B0000 to every machine, the real memory, so that no
; program could run in a window. It has code for a monochrome program, but had not turned it on.
; EDI = the table for mini-VDDs; the VDD's flags for new machines are right before it.
MonoInit proc near
        mov     ds:dwTable, edi
        mov     al, ds:[0B0000h]        ; the 4 KB of an MDA are there eight times
        mov     ah, al
        not     ah
        mov     ds:[0B1000h], ah
        cmp     ds:[0B0000h], ah
        sete    byte ptr ds:bRepeat
        mov     ds:[0B1000h], al
        jne     short mono0             ; a Hercules: what was there does not matter
        mov     ds:[0B0000h], al
mono0:
        ret
MonoInit endp

; EBX = Windows, and a DOS program may be about to go to full screen on an MDA. The VDD copies
; all eight pages of its memory to the card, where they are one and the same, and what stays is
; blank. So the text is kept in the last page, and ToCard brings it back.
Mirror  proc near
        cmp     byte ptr ds:bRepeat, 0
        je      short mirr9
        VMM     4                       ; Test_Sys_VM_Handle
        jne     short mirr9
        pushad
        cld
mirr1:  VMM     3Bh                     ; Get_Next_VM_Handle
        VMM     4
        je      short mirr2
        mov     esi, ds:dwTable         ; not one that is still being made: ME then says that
        mov     esi, [esi - 4]          ; the program cannot be run in a window
        cmp     byte ptr [esi + ebx + C_CRTC], 0
        je      short mirr1
        mov     esi, [ebx + 4]
        add     esi, 0B0000h
        lea     edi, [esi + 7000h]
        mov     ecx, 400h
        rep     movsd
        jmp     short mirr1
mirr2:  mov     eax, 50                 ; ms: when the VDD has finished
        mov     esi, offset ToCard
        VMM     3Ch                     ; Set_Global_Time_Out
        popad
mirr9:  ret
Mirror  endp

; The VDD sets its flags anew after DEVICE_INIT.
MonoFlags proc near
        push    edi
        mov     edi, ds:dwTable
        test    edi, edi
        jz      short flags9
        and     dword ptr [edi - 8], not 20h
        or      dword ptr [edi - 8], 4
flags9: pop     edi
        ret
MonoFlags endp

; EBX = a new machine: its B0000 to B7FFF is for the VDD's page fault handler.
MonoPages proc near
        pushad
        mov     edi, ds:dwTable
        mov     edi, [edi - 4]          ; from the handle to the copy
        and     dword ptr [edi + ebx + 4], not 20h
        or      dword ptr [edi + ebx + 4], 4
        add     edi, ebx                ; ME writes to the screen before SYS_VM_READY, and took
        call    FillCopy                ; it for that of a VGA at A0000
        mov     byte ptr [edi + C_CRTC], 0 ; for Mirror: not ready yet
        mov     eax, 800000B8h          ; Hook_V86_Page: gives the earlier handler back.
        mov     esi, offset ModePort    ; At DEVICE_INIT the VDD had not set its own yet.
        VMM     71h
        mov     eax, 800000B8h
        push    esi
        VMM     71h
        pop     esi                     ; the VDD's
        mov     eax, 800000B0h
mono1:  push    eax
        push    esi
        VMM     71h
        pop     esi
        pop     eax
        inc     eax
        cmp     al, 0B8h
        jb      short mono1
        push    0
        push    7
        push    0
        push    -8
        push    8
        push    0B0h
        push    ebx
        VMM     60h                     ; _ModifyPageBits
        add     esp, 28
        popad
        ret
MonoPages endp

; Puts ModePort in place of the VDD's own handler. EDX = port.
TakePort proc near
        mov     esi, offset ModePort
TakeFor: push   esi
        VMM     116h                    ; Remove_IO_Handler
        pop     esi
        VMM     96h                     ; Install_IO_Handler
        ret
TakePort endp

; The mode and color registers of a CGA. The VDD does not know them, so that the BIOS of a
; DOS program changed the mode under Windows. EBX = machine, EDX = port, ECX = kind, AL = value.
ModePort proc near
        cmp     ecx, BYTE_OUTPUT
        ja      short mode3
        jb      short mode2
        cmp     ebx, ds:dwScreen
        je      short mode1
        VMM     4                       ; Test_Sys_VM_Handle
        jne     short mode4
mode1:  out     dx, al
mode9:  ret
mode4:  test    dl, 7                     ; in a window: Windows shows the new mode
        jnz     short mode9
; EBX = the machine, AL = its value for 3D8h: fills its copy.
FillVM: cmp     ds:dwOffset, 0
        je      short mode9
        push    edi
        mov     edi, ds:dwOffset
        add     edi, ebx
        call    FillCopy
        pop     edi
        ret
mode2:  in      al, dx
        ret
mode3:  int     20h                     ; words and strings: Simulate_IO makes bytes of them
        dw      8094h, 1
ModePort endp

; The 6845 of a mono card: cursor and start of the page go in the machine's copy, and only the
; machine that has the screen reaches the card.
CrtPort proc near
        cmp     ecx, BYTE_OUTPUT
        ja      mode3
        push    edi
        mov     edi, ds:dwTable
        mov     edi, [edi - 4]
        add     edi, ebx
        test    dl, 1
        jnz     short crt2
        cmp     ecx, BYTE_OUTPUT
        jne     short crt4
        mov     [edi + C_INDEX + 2], al
        jmp     short crt4
crt2:   movzx   esi, byte ptr [edi + C_INDEX + 2]
        lea     edi, [edi + esi + C_CRTC]
        sub     esi, 0Ah
        cmp     esi, 5
        ja      short crt4
        cmp     ecx, BYTE_OUTPUT
        je      short crt3
        cmp     ebx, ds:dwScreen        ; our driver looks for its mark in the card itself
        je      short crt4
        VMM     4
        je      short crt4
        mov     al, [edi]
        pop     edi
        ret
crt3:   mov     [edi], al
crt4:   pop     edi
        cmp     ebx, ds:dwScreen
        je      short crt5
        VMM     4                       ; Test_Sys_VM_Handle
        jne     short crt6
crt5:   cmp     ecx, BYTE_OUTPUT
        jne     short crt7
        out     dx, al
crt6:   ret
crt7:   in      al, dx
        ret
CrtPort endp

; EBX gets the screen: a DOS program on a CGA its own mode, as its BIOS has noted it.
ShowMode proc near
        mov     ds:dwScreen, ebx
        cmp     ds:dwPort, 0
        je      show9
        VMM     4
        je      show9
        pushad
        mov     ebp, [ebx + 4]          ; CB_High_Linear
        mov     eax, [ebp + 1Dh * 4]    ; the BIOS's table for the 6845: 16 bytes each for
        call    Linear                  ; 40 columns, 80 columns and graphics
        mov     esi, eax
        mov     edx, ds:dwPort
        add     esi, 48                 ; the last one: monochrome
        cmp     dl, 0B4h
        jne     short show0
        mov     dl, 0BFh                ; a Hercules: text only
        xor     eax, eax
        out     dx, al
        mov     dl, 0B4h
        jmp     short show1
show0:  sub     esi, 48
        mov     al, [ebp + 449h]
        cmp     al, 2
        jb      short show1
        add     esi, 16
        cmp     al, 4
        jb      short show1
        add     esi, 16
show1:  mov     edi, ebx
        xor     ebx, ebx
show2:  mov     al, bl
        mov     ah, [esi + ebx]
        out     dx, ax
        inc     ebx
        cmp     ebx, 10
        jb      short show2
        cmp     dl, 0B4h
        jne     short show4
        mov     esi, ds:dwTable         ; cursor and start of the page from the copy
        add     edi, [esi - 4]
show3:  mov     al, bl
        mov     ah, [edi + ebx + C_CRTC]
        out     dx, ax
        inc     ebx
        cmp     ebx, 16
        jb      short show3
show4:
        add     edx, 4
        mov     al, [ebp + 465h]
        out     dx, al
        inc     edx
        cmp     dl, 0D9h
        jne     short show8
        mov     al, [ebp + 466h]
        out     dx, al
show8:  popad
show9:  ret
ShowMode endp

Later   proc near
        mov     dword ptr ds:hTimer, 0
        call    Fix
        ret
Later   endp

; The screen belongs to a DOS program on an MDA: puts its text on the card where that is blank.
ToCard  proc near
        pushad
        mov     ebx, ds:dwScreen
        test    ebx, ebx
        jz      short later8
        VMM     4
        je      short later8
        mov     esi, [ebx + 4]          ; what Mirror has kept goes to the card
        add     esi, 0B7000h
        VMM     3                       ; Get_Sys_VM_Handle: its B0000 is the card
        mov     edi, [ebx + 4]
        add     edi, 0B0000h
        cld
        mov     ecx, 2000
card1:  lodsw
        test    byte ptr [edi], 0DFh    ; the program may have written something new
        jnz     short card2
        mov     [edi], ax
card2:  add     edi, 2
        loop    card1
later8: popad
        ret
ToCard  endp

        FIXED   Old3, New3
        FIXED   Old9, New9
        FIXED   Old13, New13
        FIXED   Old15, New15

; SAVE_REGISTERS: EBX = the machine. The VDD has read the CRTC, and its copy is the last thing
; it put on the stack; the other registers follow.
New8    proc near
        pushfd
        pushad
        call    Mirror
        mov     eax, [esp + 40]         ; behind these, the flags and the return address
        cmp     eax, ebx
        jbe     short new81
        mov     ds:dwCopy, eax
        mov     ds:dwOwner, ebx

; The routine: pushad, ..., call (this one), call, call, call, test, je, call, popad, ret
        cmp     ds:dwBack, 0
        jne     short new81
        mov     eax, [esp + 44]         ; back in the routine
        cmp     byte ptr [eax], 0E8h
        jne     short new81
        cmp     byte ptr [eax + 5], 0E8h
        jne     short new81
        cmp     byte ptr [eax + 10], 0E8h
        jne     short new81
        cmp     word ptr [eax + 1Dh], 0C361h
        jne     short new81
        mov     eax, offset Filled      ; behind what its pushad saved
        xchg    eax, [esp + 80]
        mov     ds:dwBack, eax
new81:  popad
        popfd
        cmp     ds:Old8, 0
        je      short new82
        jmp     dword ptr ds:Old8
new82:  ret
New8    endp

; The VDD's routine has filled the copy and returns here.
Filled  proc near
        push    dword ptr ds:dwBack
        mov     dword ptr ds:dwBack, 0
        call    Fix
        ret
Filled  endp

; Fills the copy with what the registers of the card really are, as far as the BIOS knows.
; Only what could not be read: each group is checked for ones.
Fix     proc near
        pushfd
        cmp     ds:dwCopy, 0
        je      fix9
        pushad
        xor     edi, edi
        xchg    edi, ds:dwCopy
        mov     ebx, ds:dwOwner
        cld
        mov     ebp, [ebx + 4]
        cmp     ds:dwPort, 0
        je      short fix0
        mov     al, [ebp + 465h]
        call    FillCopy
        jmp     fix3g
fix0:   call    Table
        jc      fix8
        mov     ebx, esi                ; the table
        cmp     dword ptr [edi + C_CRTC], -1
        jne     fix3
        mov     byte ptr [edi + C_INDEX + 2], 0Fh
        mov     eax, [edi + C_CRTC + 0Ch] ; page and cursor: these can be read
        push    edi
        lea     esi, [ebx + T_CRTC]
        lea     edi, [edi + C_CRTC]
        mov     ecx, 25
        rep     movsb
        pop     edi
        mov     [edi + C_CRTC + 0Ch], eax

        mov     al, [ebp + 449h]
        cmp     al, 7
        je      short fix1
        cmp     al, 3
        ja      fix3                    ; graphics
fix1:   mov     cl, [ebp + 485h]        ; lines of a letter: 8 if there are 43 rows
        cmp     byte ptr [ebx + T_LINES], 14
        jne     short fix2
        cmp     cl, 8
        jne     short fix2
        mov     byte ptr [edi + C_CRTC + 9], 7
fix2:   mov     dx, [ebp + 460h]        ; the cursor: end, start
        test    dh, 20h
        jz      short fix2a
        mov     dx, 1E00h               ; none: it starts below its end
fix2a:  and     dx, 1F1Fh
        jz      short fix3
        cmp     cl, 14                  ; the BIOS keeps it for letters of 8 lines
        jb      short fix2b
        test    dx, 1818h
        jnz     short fix2b
        add     dx, 506h
fix2b:  mov     [edi + C_CRTC + 0Ah], dh
        mov     [edi + C_CRTC + 0Bh], dl

fix3:   cmp     byte ptr [edi + C_MISCIN], -1
        jne     short fix3a
        mov     al, [ebx + T_MISC]
        mov     [edi + C_MISC], al
        mov     [edi + C_MISCIN], al
fix3a:  cmp     dword ptr [edi + C_SEQ + 1], -1
        jne     short fix3b
        mov     byte ptr [edi + C_INDEX + 1], 0
        mov     byte ptr [edi + C_SEQ], 3
        mov     eax, [ebx + T_SEQ]
        mov     [edi + C_SEQ + 1], eax
fix3b:  cmp     dword ptr [edi + C_ATTR], -1
        je      short fix3e
        mov     ecx, 21                 ; read, but a SuperEGA sets bit 7: colors above 127
fix3f:  and     byte ptr [edi + ecx + C_ATTR - 1], 7Fh
        loop    fix3f
        jmp     short fix3c
fix3e:
        mov     byte ptr [edi + C_INDEX], 20h
        push    edi
        lea     esi, [ebx + T_ATTR]
        lea     edi, [edi + C_ATTR]
        mov     ecx, 20
        rep     movsb
        mov     byte ptr [edi], 0
        pop     edi
fix3c:  cmp     dword ptr [edi + C_GDC], -1
        jne     short fix3d
        mov     byte ptr [edi + C_INDEX + 3], 8
        push    edi
        lea     esi, [ebx + T_GDC]
        lea     edi, [edi + C_GDC]
        mov     ecx, 9
        rep     movsb
        pop     edi

fix3d:  cmp     word ptr [edi + C_DAC + 1], -1 ; color 0 is black
        jne     short fix8
fix3g:  add     edi, C_DAC
        xor     ebx, ebx
fix4:   mov     eax, ebx
        stosb
        mov     ecx, 2
fix5:   call    Part
        stosb
        dec     ecx
        jns     short fix5
        inc     ebx
        cmp     ebx, 64
        jb      short fix4
fix8:   popad
fix9:   popfd
        ret
Fix     endp

; A program in a window writes AL to register CL of the 6845 of a CGA. Those values are not
; what an EGA or VGA has in there (81 columns, for the VDD), so they are left out: FillCopy
; puts in others. EBX = the machine, which is the current one; the address of the copy is on
; the stack. Returns carry if there is nothing left to do.
New17   proc near
        cmp     cl, 9
        ja      short crtc9
        cmp     ebx, ds:dwScreen
        je      short crtc9
        pushad
        mov     edi, [esp + 36]
        mov     eax, edi
        sub     eax, ebx                ; in the machine's block: 3DCh in 98, 7F114h in 95
        cmp     eax, 200000h
        jae     short crtc8
        cmp     [edi + C_INDEX + 2], cl
        jne     short crtc8
        mov     ds:dwOffset, eax
        popad
        stc
        ret
crtc8:  popad
crtc9:  cmp     ds:Old17, 0
        je      short crtc10
        jmp     dword ptr ds:Old17
crtc10: clc
        ret
New17   endp

; EDI = the copy, AL = what is in the mode register 3D8h of the CGA: puts in what an EGA has
; for that mode, except for the cursor and the start of the page.
FillCopy proc near
        pushad
        cld
        mov     ah, 1                   ; text: bit 0 for 80 columns
        test    al, 2
        jz      short copy1
        shr     al, 3                   ; graphics: bit 4 for 640 pixels
        and     al, 2
        or      al, 4
        shr     al, 1
        mov     ah, 3
copy1:  and     al, ah
        cmp     ds:dwPort, MONO
        jne     short copy2
        mov     al, 4
copy2:
        movzx   eax, al
        imul    eax, eax, 59
        lea     ebx, [eax + offset Modes - T_SEQ]
        mov     edx, edi
        mov     eax, 20h
        mov     [edx + C_INDEX], ax     ; not the number for the CRTC: it is in use
        mov     byte ptr [edx + C_INDEX + 3], 8
        mov     byte ptr [edx + C_SEQ], 3
        mov     eax, [ebx + T_SEQ]
        mov     [edx + C_SEQ + 1], eax
        mov     al, [ebx + T_MISC]
        mov     [edx + C_MISC], al
        mov     [edx + C_MISCIN], al
        lea     esi, [ebx + T_CRTC]
        lea     edi, [edx + C_CRTC]
        mov     ecx, 10
        rep     movsb
        cmp     dword ptr [edi + 2], -1 ; page and cursor were never read: a mono card
        jne     short copy3
        push    edx
        mov     edx, MONO               ; the cursor can be read from the card
        mov     al, 0Eh
        out     dx, al
        inc     edx
        in      al, dx
        mov     ah, al
        dec     edx
        mov     al, 0Fh
        out     dx, al
        inc     edx
        in      al, dx
        xchg    al, ah
        pop     edx
        shl     eax, 16
        mov     word ptr [edi], 0C0Bh
        mov     [edi + 2], eax
copy3:  add     esi, 6
        add     edi, 6
        mov     cl, 9
        rep     movsb
        lea     edi, [edx + C_ATTR]
        mov     cl, 20
        rep     movsb
        mov     byte ptr [edi], 0
        lea     edi, [edx + C_GDC]
        mov     cl, 9
        rep     movsb
        popad
        ret
FillCopy endp

; Sequencer 1 to 4, misc, CRTC, attributes, graphics controller. The bright colors are those
; of an EGA with 64 colors, for the table of FillTable.
Modes   db      0Bh, 3, 0, 3, 23h
        db      37h, 27h, 2Dh, 37h, 31h, 15h, 4, 11h, 0, 7, 6, 7, 0, 0, 0, 0
        db      0E1h, 24h, 0C7h, 14h, 8, 0E0h, 0F0h, 0A3h, 0FFh
        db      0, 1, 2, 3, 4, 5, 14h, 7, 38h, 39h, 3Ah, 3Bh, 3Ch, 3Dh, 3Eh, 3Fh, 8, 0, 0Fh, 0
        db      0, 0, 0, 0, 0, 10h, 0Eh, 0, 0FFh
        db      1, 3, 0, 3, 23h
        db      70h, 4Fh, 5Ch, 2Fh, 5Fh, 7, 4, 11h, 0, 7, 6, 7, 0, 0, 0, 0
        db      0E1h, 24h, 0C7h, 28h, 8, 0E0h, 0F0h, 0A3h, 0FFh
        db      0, 1, 2, 3, 4, 5, 14h, 7, 38h, 39h, 3Ah, 3Bh, 3Ch, 3Dh, 3Eh, 3Fh, 8, 0, 0Fh, 0
        db      0, 0, 0, 0, 0, 10h, 0Eh, 0, 0FFh
        db      0Bh, 3, 0, 2, 23h
        db      37h, 27h, 2Dh, 37h, 30h, 14h, 4, 11h, 0, 1, 0, 0, 0, 0, 0, 0
        db      0E1h, 24h, 0C7h, 14h, 0, 0E0h, 0F0h, 0A2h, 0FFh
        db      0, 3Bh, 3Dh, 3Fh, 2, 4, 14h, 7, 38h, 39h, 3Ah, 3Bh, 3Ch, 3Dh, 3Eh, 3Fh, 1, 0, 3, 0
        db      0, 0, 0, 0, 0, 30h, 0Fh, 0, 0FFh
        db      1, 1, 0, 6, 23h
        db      70h, 4Fh, 59h, 2Dh, 5Eh, 6, 4, 11h, 0, 1, 0, 0, 0, 0, 0, 0
        db      0E0h, 23h, 0C7h, 28h, 0, 0DFh, 0EFh, 0C2h, 0FFh
        db      0, 15 dup (3Fh), 1, 0, 1, 0
        db      0, 0, 0, 0, 0, 0, 0Dh, 0, 0FFh
        db      0, 3, 0, 3, 0A6h        ; monochrome
        db      60h, 4Fh, 56h, 3Ah, 51h, 60h, 70h, 1Fh, 0, 0Dh, 0Bh, 0Ch, 0, 0, 0, 0
        db      5Eh, 2Eh, 5Dh, 28h, 0Dh, 5Eh, 6Eh, 0A3h, 0FFh
        db      0, 7 dup (3Fh), 38h, 7 dup (3Fh), 0Eh, 0, 0Fh, 8
        db      0, 0, 0, 0, 0, 10h, 0Ah, 0, 0FFh

; EBX = a virtual machine. Returns EBP = its memory and ESI = the table of its mode, or carry.
Table   proc near
        mov     ebp, [ebx + 4]          ; CB_High_Linear
        cmp     byte ptr [ebp + 487h], 0
        je      table9                  ; not an EGA
        test    byte ptr [ebp + 489h], 1
        jnz     table9                  ; a VGA
        movzx   ecx, byte ptr [ebp + 449h]
        cmp     ecx, 10h
        ja      table9
        mov     al, [ebp + 488h]        ; the switches: does the display have 350 lines?
        and     al, 0Fh
        cmp     ecx, 3
        ja      short table1
        cmp     al, 3
        je      short table0
        cmp     al, 9
        jne     short table2
table0: add     ecx, 13h
        jmp     short table2
table1: cmp     ecx, 0Fh
        jb      short table2
        test    byte ptr [ebp + 487h], 60h ; 64 KB only?
        jz      short table2
        inc     ecx
        inc     ecx
table2: shl     ecx, 6
        mov     eax, [ebp + 4A8h]       ; the BIOS's list of tables
        call    Linear
        mov     eax, [eax]              ; the first: the modes
        call    Linear
        lea     esi, [eax + ecx]
        clc
        ret
table9: stc
        ret
Table   endp

; EAX = segment:offset in the memory at EBP. Returns the linear address.
Linear  proc near
        push    edx
        movzx   edx, ax
        shr     eax, 16
        shl     eax, 4
        add     eax, edx
        add     eax, ebp
        pop     edx
        ret
Linear  endp

; EBX = color: bits 5-3 a third, bits 2-0 two thirds of R, G, B. ECX = 2 for red, 1 for
; green, 0 for blue. Returns EAX = 0 to 63.
Part    proc near
        xor     eax, eax
        bt      ebx, ecx
        rcl     eax, 1
        add     ecx, 3
        bt      ebx, ecx
        rcl     eax, 1
        sub     ecx, 3
        imul    eax, eax, 15h
        ret
Part    endp

; The 64 colors of an EGA for the current virtual machine.
FillTable proc near
        pushad
        mov     dx, 3C6h
        mov     al, 0FFh
        call    PortOut
        mov     dx, 3C8h
        xor     eax, eax
        call    PortOut
        inc     edx
        xor     ebx, ebx
next:   mov     ecx, 2
nextp:  call    Part
        call    PortOut
        dec     ecx
        jns     short nextp
        inc     ebx
        cmp     ebx, 64
        jb      short next
        popad
        ret
FillTable endp

; A CGA has only registers 0 to 15 of the CRTC, so that the rest of the VDD's copy stayed 0.
; When a program scrolled, the VDD calculated with a line of 0 bytes, wrote ones over 128 KB
; of its memory and stopped with a blue screen that a CGA does not show. So this writes to
; the 6845 as if the virtual machine did: New17 then fills the copy.
FillRegs proc near
        pushad
        cmp     byte ptr ds:[484h], 0   ; rows - 1 and lines of a letter: the VDD uses them
        jne     short regs0
        mov     byte ptr ds:[484h], 24
regs0:  cmp     byte ptr ds:[485h], 0
        jne     short regs1
        mov     byte ptr ds:[485h], 8
        cmp     ds:dwPort, MONO
        jne     short regs1
        mov     byte ptr ds:[485h], 14
regs1:  xor     esi, esi                ; not to the card, even if this machine has it already
        xchg    esi, ds:dwScreen
        cmp     ds:dwPort, MONO
        jne     short regs2
        mov     edx, 3C2h               ; the VDD then takes 3B4h as well
        mov     al, 0A6h
        call    PortOut
regs2:  mov     edx, ds:dwPort
        xor     eax, eax
        call    PortOut
        inc     edx
        mov     al, 71h
        call    PortOut
        mov     ds:dwScreen, esi
        mov     al, ds:[465h]
        call    FillVM
        popad
        ret
FillRegs endp

; Writes AL to port DX as if the virtual machine did: the VDD notices.
PortOut proc near
        push    ecx
        movzx   edx, dx
        mov     ecx, BYTE_OUTPUT
        VMM     130h                    ; _Simulate_VM_IO
        pop     ecx
        ret
PortOut endp

_LTEXT  ends
        end
