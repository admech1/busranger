; TESTBUS.COM - ATX OVP DOS companion tool v1 (REQUESTS R15 / R56). nasm -f bin testbus.asm -o TESTBUS.COM
; Runs on any 8088+ PC under DOS 2+. The ISA card checks that it captured exactly what this program did:
;   1. COM1 set up directly (LCR DLAB on, divisor 0Ch = 9600, LCR 03h = 8N1): exercises the card's DLAB tracking.
;   2. POST codes A0h..AFh written to port 80h in order (expect post_seq A0 .. AF).
;   3. 16 KB memory pattern test in this program's segment (two patterns, write then read back).
;   4. Result line on the screen, COM1 and the debug port E9: "TESTBUS PASS" or "TESTBUS FAIL mem errors=XXXX".
; Exit code (ERRORLEVEL): 0 pass, 1 fail.
        cpu     8086
        org     100h

COM1    equ     3F8h
BUFSZ   equ     4000h

start:  mov     si, banner
        call    say
        ; ---- COM1: 9600 8N1 (direct, so the card sees DLAB toggle)
        mov     dx, COM1+3
        mov     al, 83h                 ; DLAB on, 8N1
        out     dx, al
        mov     dx, COM1
        mov     al, 0Ch                 ; divisor low (9600) - must NOT show as text on the card
        out     dx, al
        inc     dx
        xor     al, al                  ; divisor high
        out     dx, al
        mov     dx, COM1+3
        mov     al, 03h                 ; DLAB off
        out     dx, al
        mov     si, msg_com
        call    say
        ; ---- POST codes A0..AF to port 80h
        mov     al, 0A0h
.post:  out     80h, al
        call    delay
        inc     al
        cmp     al, 0B0h
        jne     .post
        mov     si, msg_post
        call    say
        ; ---- memory test: buffer after the program, two patterns
        xor     bp, bp                  ; error count
        mov     bl, 0                   ; pattern 0, then 1
.pat:   mov     di, buf
        mov     cx, BUFSZ
        xor     dx, dx                  ; index
.wr:    call    pattern
        mov     [di], al
        inc     di
        inc     dx
        loop    .wr
        mov     di, buf
        mov     cx, BUFSZ
        xor     dx, dx
.rd:    call    pattern
        cmp     [di], al
        je      .ok
        inc     bp
.ok:    inc     di
        inc     dx
        loop    .rd
        inc     bl
        cmp     bl, 2
        jne     .pat
        ; ---- result
        or      bp, bp
        jnz     .fail
        mov     si, msg_pass
        call    say
        mov     ax, 4C00h
        int     21h
.fail:  mov     si, msg_fail
        call    say
        mov     ax, bp
        call    hex4
        mov     si, crlf
        call    say
        mov     ax, 4C01h
        int     21h

; pattern byte for index DX, pattern BL: 0 = low ^ high ^ 5Ah, 1 = inverted
pattern: mov    al, dl
        xor     al, dh
        xor     al, 5Ah
        or      bl, bl
        jz      .p0
        not     al
.p0:    ret

; say: zero-terminated string at DS:SI -> screen (BIOS teletype), COM1 (polled, with timeout) and port E9
say:    lodsb
        or      al, al
        jz      .done
        push    si
        push    ax
        mov     ah, 0Eh
        mov     bx, 0007h
        int     10h
        pop     ax
        out     0E9h, al                ; debug port (Bochs / QEMU style; the card snoops it)
        mov     cx, 0FFFFh              ; wait for the UART transmit register (gives up if there is no COM1)
        mov     dx, COM1+5
        mov     ah, al
.lsr:   in      al, dx
        test    al, 20h
        jnz     .tx
        loop    .lsr
.tx:    mov     al, ah
        mov     dx, COM1
        out     dx, al
        pop     si
        jmp     say
.done:  ret

; hex4: AX as 4 hex digits (uses say)
hex4:   mov     cx, 4
.h:     push    cx
        mov     cl, 4
        rol     ax, cl
        push    ax
        and     al, 0Fh
        add     al, '0'
        cmp     al, '9'
        jbe     .d
        add     al, 7
.d:     mov     [hexch], al
        mov     si, hexch
        call    say
        pop     ax
        pop     cx
        loop    .h
        ret

delay:  push    cx
        mov     cx, 2000h
.l:     loop    .l
        pop     cx
        ret

banner  db      "ATX OVP TESTBUS v1", 13, 10, 0
msg_com db      "COM1 9600 8N1 ready", 13, 10, 0
msg_post db     "POST codes A0-AF written", 13, 10, 0
msg_pass db     "Memory 16K OK", 13, 10, "TESTBUS PASS", 13, 10, 0
msg_fail db     "TESTBUS FAIL mem errors=", 0
crlf    db      13, 10, 0
hexch   db      0, 0
buf:
