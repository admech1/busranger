; BUSWALK.COM - ATX OVP DOS companion tool: walks every slot data and address line with known cycles, so the ISA
; card's capture can prove each line works. nasm -f bin buswalk.asm -o BUSWALK.COM. 8088+, DOS 2+.
; Each section starts with a marker written to port 80h (F1h, F2h, F3h), done = F4h. Text also goes to port E9h.
;   F1  data lines:  port 80h <- 01 02 04 08 10 20 40 80, FE FD FB F7 EF DF BF 7F, 00 FF 55 AA
;   F2  I/O address SA0-9: IN from port 300h XOR (1 << k), k = 0..9  (301 302 304 ... 380 200 100; reads only)
;   F3  memory address SA0-19: byte reads at D0000h XOR (1 << k), k = 0..19 (ISA memory window; on many boards
;       the high-bit addresses are on-board RAM/ROM and show only SA lines, no SMEMR)
;   F4  done
        cpu     8086
        org     100h

start:  mov     si, banner
        call    say
        ; ---- F1: data lines
        mov     al, 0F1h
        out     80h, al
        mov     si, dpat
        mov     cx, dpat_n
.d:     lodsb
        out     80h, al
        call    pause
        loop    .d
        mov     si, m_data
        call    say
        ; ---- F2: I/O address lines (reads)
        mov     al, 0F2h
        out     80h, al
        mov     cx, 10
        mov     bx, 1
.io:    mov     dx, 300h
        xor     dx, bx
        in      al, dx
        call    pause
        shl     bx, 1
        loop    .io
        mov     si, m_io
        call    say
        ; ---- F3: memory address lines (reads)
        mov     al, 0F3h
        out     80h, al
        mov     si, mtab
        mov     cx, 20
.m:     push    ds
        mov     ax, [si]
        mov     bx, [si+2]
        mov     ds, ax
        mov     al, [bx]
        pop     ds
        call    pause
        add     si, 4
        loop    .m
        mov     si, m_mem
        call    say
        mov     al, 0F4h
        out     80h, al
        mov     si, m_done
        call    say
        mov     ax, 4C00h
        int     21h

pause:  push    cx                      ; ~ a few us between cycles, so they are easy to tell apart
        mov     cx, 20
.p:     loop    .p
        pop     cx
        ret

; say: print the 0-terminated string at si on the screen (DOS) and to the debug port E9h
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

banner  db "BUSWALK v1 - ATX OVP slot line walk", 13, 10, 0
m_data  db "F1 data lines SD0-7 walked (port 80h)", 13, 10, 0
m_io    db "F2 I/O address lines SA0-9 walked (reads of 3xxh/200h/100h)", 13, 10, 0
m_mem   db "F3 memory address lines SA0-19 walked (reads around D0000h)", 13, 10, 0
m_done  db "BUSWALK DONE", 13, 10, 0
dpat    db 01h, 02h, 04h, 08h, 10h, 20h, 40h, 80h, 0FEh, 0FDh, 0FBh, 0F7h, 0EFh, 0DFh, 0BFh, 07Fh, 00h, 0FFh, 55h, 0AAh
dpat_n  equ $ - dpat
mtab:
%assign k 0
%rep 20
  %assign p (0D0000h ^ (1 << k))
        dw      p >> 4, p & 0Fh
  %assign k k+1
%endrep
