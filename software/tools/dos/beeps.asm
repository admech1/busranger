; BEEPS.COM - ATX OVP DOS companion tool: speaker tones of known pitch and length for the card's beep decoder.
; nasm -f bin beeps.asm -o BEEPS.COM. 8088+, DOS 2+. Timing from the BIOS tick (55 ms), so it also runs on an XT.
; Port 80h marker before each tone: E1 = 440 Hz, E2 = 1000 Hz, E3 = 2000 Hz (each 6 ticks = 330 ms, 4 ticks = 220 ms
; gap), E4 = done. Expect on the card: 3 beeps, 330 ms each, at 440 / 1000 / 2000 Hz.
        cpu     8086
        org     100h

start:  mov     si, banner
        call    say
        mov     al, 0E1h
        mov     bx, 2712                ; 1193182 / 440
        call    tone
        mov     al, 0E2h
        mov     bx, 1193                ; 1000 Hz
        call    tone
        mov     al, 0E3h
        mov     bx, 597                 ; 2000 Hz
        call    tone
        mov     al, 0E4h
        out     80h, al
        mov     si, m_done
        call    say
        mov     ax, 4C00h
        int     21h

; tone: marker al to port 80h, PIT channel 2 divisor bx, on for 6 ticks, off for 4 ticks
tone:   out     80h, al
        mov     al, 0B6h                ; ch 2, lo/hi, mode 3, binary
        out     43h, al
        mov     al, bl
        out     42h, al
        mov     al, bh
        out     42h, al
        in      al, 61h
        or      al, 3
        out     61h, al
        mov     cx, 6
        call    ticks
        in      al, 61h
        and     al, 0FCh
        out     61h, al
        mov     cx, 4
        call    ticks
        ret

; ticks: wait cx BIOS timer ticks (0040:006C)
ticks:  push    ds
        xor     ax, ax
        mov     ds, ax
.t:     mov     ax, [046Ch]
.w:     cmp     ax, [046Ch]
        je      .w
        loop    .t
        pop     ds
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

banner  db "BEEPS v1 - 440 / 1000 / 2000 Hz, 330 ms each", 13, 10, 0
m_done  db "BEEPS DONE", 13, 10, 0
