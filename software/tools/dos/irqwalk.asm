; IRQWALK.COM - ATX OVP DOS companion tool: makes the standard I/O ports raise their ISA IRQ lines, so the card's
; IRQ inputs can be checked one by one. nasm -f bin irqwalk.asm -o IRQWALK.COM. 8088+, DOS 2+.
; The IRQs are masked in the PIC while a line is raised, so the CPU never takes the interrupt.
; Port 80h markers (each step held 4 BIOS ticks = 220 ms, then 4 ticks released):
;   F5 = COM1 (3F8h) -> IRQ4   F6 = COM2 (2F8h) -> IRQ3   F7 = LPT1 (378h) -> IRQ7   F8 = LPT2 (278h) -> IRQ5
;   F9 = done. A port that is not fitted reads FFh in its status register and is skipped (message says so).
; UART: OUT2 (MCR bit 3) gates the IRQ driver on PC serial cards; IER = 02h (THR empty) asserts INTR at once.
; LPT: control bit 4 enables the IRQ driver; the line then follows nACK (idle high = IRQ low on most ports), so the
;      edge may only come when a printer acknowledges - an LPT step without an edge is not a card fault.
        cpu     8086
        org     100h

start:  mov     si, banner
        call    say
        in      al, 21h                 ; save the PIC mask, mask IRQ3/4/5/7
        mov     [pmask], al
        or      al, 0B8h
        out     21h, al

        mov     al, 0F5h
        mov     dx, 3F8h
        call    uart
        mov     al, 0F6h
        mov     dx, 2F8h
        call    uart
        mov     al, 0F7h
        mov     dx, 378h
        call    lpt
        mov     al, 0F8h
        mov     dx, 278h
        call    lpt

        mov     al, [pmask]             ; restore the PIC mask
        out     21h, al
        mov     al, 0F9h
        out     80h, al
        mov     si, m_done
        call    say
        mov     ax, 4C00h
        int     21h

; uart: marker al, base dx
uart:   out     80h, al
        push    dx
        add     dx, 5                   ; LSR
        in      al, dx
        pop     dx
        cmp     al, 0FFh
        je      .none
        mov     si, m_uart
        call    say
        call    hexdx
        push    dx
        add     dx, 4                   ; MCR: OUT2
        mov     al, 08h
        out     dx, al
        dec     dx
        dec     dx
        dec     dx                      ; IER (base + 1)
        mov     al, 02h
        out     dx, al
        mov     cx, 4
        call    ticks
        xor     al, al
        out     dx, al                  ; IER off
        add     dx, 3
        out     dx, al                  ; MCR off
        sub     dx, 2                   ; IIR (base + 2): read to clear
        in      al, dx
        pop     dx
        mov     cx, 4
        call    ticks
        ret
.none:  mov     si, m_none
        call    say
        call    hexdx
        ret

; lpt: marker al, base dx
lpt:    out     80h, al
        push    dx
        inc     dx                      ; status
        in      al, dx
        pop     dx
        cmp     al, 0FFh
        je      uart.none
        mov     si, m_lpt
        call    say
        call    hexdx
        push    dx
        add     dx, 2                   ; control
        in      al, dx
        mov     [lctl], al
        or      al, 10h                 ; IRQ enable
        out     dx, al
        mov     cx, 4
        call    ticks
        mov     al, [lctl]
        out     dx, al
        pop     dx
        mov     cx, 4
        call    ticks
        ret

; ticks: wait cx BIOS timer ticks (0040:006C) - the timer IRQ0 stays unmasked
ticks:  push    ds
        push    ax
        xor     ax, ax
        mov     ds, ax
.t:     mov     ax, [046Ch]
.w:     cmp     ax, [046Ch]
        je      .w
        loop    .t
        pop     ax
        pop     ds
        ret

; hexdx: print dx as 3 hex digits + CR LF
hexdx:  push    ax
        push    cx
        mov     cl, 8
        mov     ax, dx
        shr     ax, cl
        call    nib
        mov     al, dl
        shr     al, 1
        shr     al, 1
        shr     al, 1
        shr     al, 1
        call    nib
        mov     al, dl
        call    nib
        mov     si, m_crlf
        call    say
        pop     cx
        pop     ax
        ret
nib:    and     al, 0Fh
        add     al, '0'
        cmp     al, '9'
        jbe     .p
        add     al, 7
.p:     push    dx
        mov     dl, al
        mov     ah, 2
        int     21h
        pop     dx
        ret

say:    push    ax
        push    dx
.s:     lodsb
        or      al, al
        jz      .e
        out     0E9h, al
        mov     dl, al
        mov     ah, 2
        int     21h
        jmp     .s
.e:     pop     dx
        pop     ax
        ret

banner  db "IRQWALK v1 - COM1 IRQ4, COM2 IRQ3, LPT1 IRQ7, LPT2 IRQ5", 13, 10, 0
m_uart  db "UART at ", 0
m_lpt   db "LPT at ", 0
m_none  db "no port at ", 0
m_crlf  db "h", 13, 10, 0
m_done  db "IRQWALK DONE", 13, 10, 0
pmask   db 0
lctl    db 0
