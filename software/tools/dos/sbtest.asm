; SBTEST.COM - Sound Blaster 16 / ViBRA self test with LINE OUT looped to LINE IN (R16). nasm -f bin sbtest.asm -o SBTEST.COM
; Written for the CT4170 (ViBRA 16XV, ISA Plug and Play). Without a PnP card it tries a jumperless SB16 at 220h.
; 1. PnP: find the Creative card, set 220h / FM 388h / IRQ / DMA itself.   2. DSP reset + version.
; 3. IRQ5+DMA1, IRQ7+DMA3, IRQ9+DMA1: play 2048 bytes by DMA, IRQ seen in the PIC's request register (IRQs stay masked).
; 4. Loop: 1 kHz from the FM synth, recorded through LINE IN: silence, left only, right only -> level and frequency.
; Port 80h markers: D0 start, D1 PnP, D2 DSP, D3/D4/D5 the IRQ/DMA steps, D6 silence, D7 left, D8 right, DF done.
; TO CHECK (Claude's picks): limits (level >= 24 of 256, 970-1030 Hz, other side < 1/4), PnP read port 273h, master -8 dB.
        cpu     8086
        org     100h
BASE    equ     220h
RATE    equ     22050
FRAMES  equ     4096                    ; stereo frames per recording
RECLEN  equ     FRAMES * 2
PLAYLEN equ     2048

start:  cld
        mov     al, 0D0h
        out     80h, al
        mov     si, m_ban
        call    say
        in      al, 21h                 ; IRQ5, 7, 9 stay masked all the time
        mov     [mask1], al
        or      al, 0A0h
        out     21h, al
        in      al, 0A1h
        mov     [mask2], al
        or      al, 02h
        out     0A1h, al
        call    getbuf

        mov     al, 0D1h
        out     80h, al
        call    pnp_find
        mov     si, m_nopnp
        cmp     byte [csn], 0
        je      .p1
        mov     si, m_pnp
.p1:    call    say
        cmp     byte [csn], 0
        je      .p2
        mov     si, serid               ; vendor / product number, 4 bytes
        mov     cx, 4
.p3:    lodsb
        call    hex8
        loop    .p3
        call    crlf
.p2:
        ; --- IRQ / DMA steps
        mov     al, 0D2h
        out     80h, al
        mov     bx, steps
.st:    mov     al, [bx]
        mov     [irq], al
        mov     al, [bx + 1]
        mov     [dma], al
        mov     al, [bx + 2]
        mov     [dma2], al
        push    bx
        call    setcard
        call    dsp_reset
        jc      .nodsp
        cmp     byte [shown], 0
        jne     .v
        inc     byte [shown]
        call    version
.v:     pop     bx
        push    bx
        mov     al, [bx + 3]
        out     80h, al
        call    irqstep
        pop     bx
        add     bx, 4
        cmp     bx, steps_end
        jb      .st
        jmp     loopt
.nodsp: pop     bx
        mov     si, m_nodsp
        call    say
        inc     byte [fails]
        jmp     finish

        ; --- loop test, on IRQ5 / DMA1
loopt:  mov     byte [irq], 5
        mov     byte [dma], 1
        mov     byte [dma2], 3
        call    setcard
        call    dsp_reset
        call    mixer
        call    fm_init

        mov     al, 0D6h                ; silence
        out     80h, al
        mov     si, m_quiet
        call    say
        mov     ax, 0000h
        call    fmvol
        call    record
        jc      .recbad
        call    measure
        call    showlr
        mov     al, [ppl]
        cmp     al, [ppr]
        jae     .q1
        mov     al, [ppr]
.q1:    mov     si, m_ok
        cmp     al, 24
        jb      .q2
        inc     byte [fails]
        mov     si, m_noisy
.q2:    call    say

        call    fm_on
        mov     al, 0D7h                ; left only
        out     80h, al
        mov     si, m_left
        call    say
        mov     ax, 00F8h               ; al = left, ah = right
        call    fmvol
        call    record
        jc      .recbad
        call    measure
        call    showlr
        mov     al, [ppl]
        mov     ah, [ppr]
        mov     cx, [fql]
        call    judge

        mov     al, 0D8h                ; right only
        out     80h, al
        mov     si, m_right
        call    say
        mov     ax, 0F800h
        call    fmvol
        call    record
        jc      .recbad
        call    measure
        call    showlr
        mov     al, [ppr]
        mov     ah, [ppl]
        mov     cx, [fqr]
        call    judge
        jmp     .fmoff
.recbad:
        inc     byte [fails]
        mov     si, m_norec
        call    say
.fmoff: call    fm_off

finish: mov     al, [mask1]
        out     21h, al
        mov     al, [mask2]
        out     0A1h, al
        mov     al, 0DFh
        out     80h, al
        mov     si, m_pass
        cmp     byte [fails], 0
        je      .f1
        mov     si, m_fail
.f1:    call    say
        cmp     byte [fails], 0
        je      .f2
        mov     al, [fails]
        call    dec8
.f2:    call    crlf
        mov     al, [fails]
        or      al, al
        jz      .f3
        mov     al, 1
.f3:    mov     ah, 4Ch
        int     21h

; judge: al = level of the driven side, ah = other side, cx = frequency of the driven side
judge:  mov     si, m_none
        cmp     al, 24
        jae     .lv
        cmp     ah, 24
        jb      .bad
        mov     si, m_swap              ; the tone came back on the other side
        jmp     .bad
.lv:    mov     si, m_freq
        cmp     cx, 970
        jb      .bad
        cmp     cx, 1030
        ja      .bad
        mov     si, m_cross
        shr     al, 1
        shr     al, 1
        cmp     ah, al
        ja      .bad
        mov     si, m_ok
        jmp     say
.bad:   inc     byte [fails]
        jmp     say

; ---------------------------------------------------------------- IRQ + DMA step
irqstep:
        mov     si, m_irq
        call    say
        mov     al, [irq]
        call    dec8
        mov     si, m_dma
        call    say
        mov     al, [dma]
        call    dec8
        mov     si, m_colon
        call    say
        call    irr                     ; line must be quiet before
        mov     si, m_stuck
        jnz     .bad
        mov     di, [buf]               ; 1 kHz-ish square, quiet: +-16 around 80h, 11 samples each half
        mov     cx, PLAYLEN
        mov     al, 90h
        mov     ah, 11
.g:     stosb
        dec     ah
        jnz     .g1
        mov     ah, 11
        xor     al, 0E0h                ; 90h <-> 70h
.g1:    loop    .g
        mov     cx, PLAYLEN
        mov     ah, 48h                 ; memory -> card
        call    dmaset
        mov     al, 41h                 ; output rate
        call    rate
        mov     al, 0C0h                ; 8-bit, single cycle, D/A
        call    dspw
        mov     al, 00h                 ; mono, unsigned
        call    dspw
        mov     ax, PLAYLEN - 1
        call    dspw
        mov     al, ah
        call    dspw
        call    waitirq
        mov     si, m_noirq
        jc      .dmacheck
        call    dmadone
        mov     si, m_nodma
        jnz     .bad
        call    ack
        call    irr                     ; and quiet again after the acknowledge
        mov     si, m_stuck
        jnz     .bad
        mov     si, m_ok
        jmp     say
.dmacheck:
        call    dmadone
        jz      .bad                    ; data moved, no interrupt
        mov     si, m_neither
.bad:   inc     byte [fails]
        call    say
        jmp     dsp_reset

; waitirq: CF = 1 when the IRQ line did not rise within ~1 s
waitirq:
        mov     cx, 18
.t:     call    tick
        call    irr
        jnz     .y
        loop    .t
        stc
        ret
.y:     clc
        ret

; irr: ZF = 0 when the PIC sees the current IRQ line high (request register, IRQ masked)
irr:    push    ax
        push    bx
        push    cx
        push    dx
        mov     dx, 20h
        mov     cl, [irq]
        cmp     cl, 8
        jb      .m
        mov     dl, 0A0h
        sub     cl, 8
.m:     mov     bl, 1
        shl     bl, cl
        mov     al, 0Ah                 ; OCW3: read IRR
        out     dx, al
        call    iod
        in      al, dx
        test    al, bl
        pop     dx
        pop     cx
        pop     bx
        pop     ax
        ret

ack:    mov     dx, BASE + 0Eh
        in      al, dx
        jmp     iod

; dmaset: ah = mode (48h play, 44h record), cx = length; buffer = [buf], channel = [dma]
dmaset: mov     bl, [dma]
        xor     bh, bh
        mov     al, bl
        or      al, 4
        out     0Ah, al                 ; mask
        call    iod
        out     0Ch, al                 ; flip-flop
        call    iod
        mov     al, ah
        or      al, bl
        out     0Bh, al
        call    iod
        mov     dx, bx
        shl     dx, 1                   ; address port
        mov     ax, [physlo]
        out     dx, al
        call    iod
        mov     al, ah
        out     dx, al
        call    iod
        inc     dx
        mov     ax, cx
        dec     ax
        out     dx, al
        call    iod
        mov     al, ah
        out     dx, al
        call    iod
        mov     dl, [pageport + bx]
        xor     dh, dh
        mov     al, [physhi]
        out     dx, al
        call    iod
        in      al, 08h                 ; clear old terminal counts
        mov     al, bl
        out     0Ah, al                 ; unmask
        jmp     iod

; dmadone: ZF = 1 when the channel's count ran out (reads FFFFh)
dmadone:
        push    ax
        push    dx
        out     0Ch, al
        call    iod
        mov     dl, [dma]
        xor     dh, dh
        shl     dx, 1
        inc     dx
        in      al, dx
        call    iod
        mov     ah, al
        in      al, dx
        and     al, ah
        cmp     al, 0FFh
        pop     dx
        pop     ax
        ret

; record: FRAMES stereo frames into [buf]. CF = 1 when it did not finish
record: mov     cx, 3                   ; let the level settle
.s:     call    tick
        loop    .s
        mov     di, [buf]
        mov     cx, RECLEN
        mov     al, 80h
        rep     stosb
        mov     cx, RECLEN
        mov     ah, 44h                 ; card -> memory
        call    dmaset
        mov     al, 42h                 ; input rate
        call    rate
        mov     al, 0C8h                ; 8-bit, single cycle, A/D
        call    dspw
        mov     al, 20h                 ; stereo, unsigned
        call    dspw
        mov     ax, RECLEN - 1
        call    dspw
        mov     al, ah
        call    dspw
        call    waitirq
        jc      .e
        call    ack
        call    dmadone
        jz      .o
.e:     call    dsp_reset
        stc
        ret
.o:     clc
        ret

; ---------------------------------------------------------------- measuring
measure:
        mov     si, [buf]
        call    chan
        mov     [ppl], al
        mov     [fql], bx
        mov     si, [buf]
        inc     si
        call    chan
        mov     [ppr], al
        mov     [fqr], bx
        ret

; chan: si = first sample of one side (step 2). al = peak to peak, bx = frequency (0 = no steady tone)
chan:   add     si, 512 * 2             ; skip the start
        mov     [cp], si
        mov     cx, FRAMES - 512
        mov     dx, 00FFh               ; dl = min, dh = max
.mm:    lodsb
        inc     si
        cmp     al, dl
        jae     .m1
        mov     dl, al
.m1:    cmp     al, dh
        jbe     .m2
        mov     dh, al
.m2:    loop    .mm
        mov     al, dh
        sub     al, dl
        mov     [pp], al
        xor     bx, bx
        cmp     al, 8
        jb      .out
        mov     ah, al                  ; thresholds: middle +- 1/8 of the swing
        mov     cl, 3
        shr     ah, cl
        mov     al, dl
        add     al, dh
        rcr     al, 1
        mov     dl, al
        sub     dl, ah
        mov     dh, al
        add     dh, ah
        mov     si, [cp]
        mov     word [ncr], 0
        xor     cx, cx                  ; frame number
        mov     ah, 1                   ; 1 = was high: wait for a low first
.z:     lodsb
        inc     si
        or      ah, ah
        jz      .low
        cmp     al, dl
        jae     .nx
        xor     ah, ah
        jmp     .nx
.low:   cmp     al, dh
        jbe     .nx
        mov     ah, 1
        mov     [lastc], cx
        cmp     word [ncr], 0
        jne     .n1
        mov     [firstc], cx
.n1:    inc     word [ncr]
.nx:    inc     cx
        cmp     cx, FRAMES - 512
        jb      .z
        mov     cx, [lastc]
        sub     cx, [firstc]
        cmp     word [ncr], 8
        jb      .out
        cmp     cx, 512
        jb      .out
        mov     ax, [ncr]
        dec     ax
        mov     dx, RATE
        mul     dx
        mov     bx, cx                  ; rounded
        shr     bx, 1
        add     ax, bx
        adc     dx, 0
        div     cx
        mov     bx, ax
.out:   mov     al, [pp]
        ret

showlr: mov     si, m_l
        call    say
        mov     al, [ppl]
        call    dec8
        mov     si, m_sl
        call    say
        mov     ax, [fql]
        call    dec16
        mov     si, m_r
        call    say
        mov     al, [ppr]
        call    dec8
        mov     si, m_sl
        call    say
        mov     ax, [fqr]
        call    dec16
        mov     si, m_hz
        jmp     say

; ---------------------------------------------------------------- card
dsp_reset:                              ; CF = 1: no answer
        mov     dx, BASE + 6
        mov     al, 1
        out     dx, al
        mov     cx, 50
        call    dly
        xor     al, al
        out     dx, al
        mov     cx, 2000
.w:     call    iod
        mov     dx, BASE + 0Eh
        in      al, dx
        test    al, 80h
        jz      .n
        mov     dx, BASE + 0Ah
        in      al, dx
        cmp     al, 0AAh
        je      .ok
.n:     loop    .w
        stc
        ret
.ok:    clc
        ret

dspw:   push    cx                      ; write al to the DSP
        push    dx
        push    ax
        mov     dx, BASE + 0Ch
        xor     cx, cx
.w:     in      al, dx
        test    al, 80h
        loopnz  .w
        pop     ax
        out     dx, al
        pop     dx
        pop     cx
        ret

dspr:   push    cx                      ; read al from the DSP
        push    dx
        mov     dx, BASE + 0Eh
        xor     cx, cx
.w:     in      al, dx
        test    al, 80h
        loopz   .w
        mov     dx, BASE + 0Ah
        in      al, dx
        pop     dx
        pop     cx
        ret

rate:   call    dspw                    ; al = 41h / 42h
        mov     al, RATE >> 8
        call    dspw
        mov     al, RATE & 0FFh
        jmp     dspw

version:
        mov     al, 0E1h
        call    dspw
        mov     si, m_ver
        call    say
        call    dspr
        push    ax
        call    dec8
        mov     al, '.'
        call    putc
        call    dspr
        cmp     al, 10                  ; 4.05, not 4.5
        jae     .two
        push    ax
        mov     al, '0'
        call    putc
        pop     ax
.two:   call    dec8
        call    crlf
        pop     ax
        cmp     al, 4
        jae     .o
        mov     si, m_old               ; no C0h / C8h commands and no rate commands before the SB16
        call    say
        inc     byte [fails]
        jmp     finish
.o:     ret

mixw:   push    dx                      ; mixer: ah = value, al = register
        mov     dx, BASE + 4
        out     dx, al
        call    iod
        inc     dx
        mov     al, ah
        out     dx, al
        call    iod
        pop     dx
        ret

mixer:  mov     si, mixtab
.n:     lodsw
        cmp     al, 0FFh
        je      .e
        call    mixw
        jmp     .n
.e:     ret

fmvol:  push    ax                      ; al = left, ah = right
        mov     ah, al
        mov     al, 34h
        call    mixw
        pop     ax
        mov     al, 35h
        jmp     mixw

fm:     push    cx                      ; FM chip: al = register, ah = value
        push    dx
        mov     dx, 388h
        out     dx, al
        mov     cx, 10
        call    dly
        inc     dx
        mov     al, ah
        out     dx, al
        mov     cx, 60
        call    dly
        pop     dx
        pop     cx
        ret

fm_init:
        mov     al, 1                   ; clear registers 01-F5
.c:     xor     ah, ah
        push    ax
        call    fm
        pop     ax
        inc     al
        cmp     al, 0F6h
        jb      .c
        mov     si, fmtab
.n:     lodsw
        cmp     al, 0FFh
        je      .e
        call    fm
        jmp     .n
.e:     ret
fm_on:  mov     ax, 36B0h               ; key on, block 5, fnum 293h: 1000 Hz
        jmp     fm
fm_off: mov     ax, 16B0h
        jmp     fm

; setcard: program [irq] [dma] [dma2]
setcard:
        cmp     byte [csn], 0
        je      .jl
        call    pnp_key
        mov     al, 3                   ; wake our card -> config state
        mov     ah, [csn]
        call    pnpw
        mov     si, cfgtab
.n:     lodsw
        cmp     al, 0FFh
        je      .r
        call    pnpw
        jmp     .n
.r:     mov     al, 70h
        mov     ah, [irq]
        call    pnpw
        mov     al, 74h
        mov     ah, [dma]
        call    pnpw
        mov     al, 75h
        mov     ah, [dma2]
        call    pnpw
        mov     ax, 0130h               ; activate
        call    pnpw
        mov     ax, 0202h               ; back to wait-for-key
        call    pnpw
        jmp     tick
.jl:    mov     ah, 01h                 ; jumperless SB16: mixer 80h / 81h. IRQ 2/9 = b0, 5 = b1, 7 = b2
        cmp     byte [irq], 9
        je      .j1
        mov     ah, 02h
        cmp     byte [irq], 5
        je      .j1
        mov     ah, 04h
.j1:    mov     al, 80h
        call    mixw
        mov     cl, [dma]
        mov     ah, 1
        shl     ah, cl
        or      ah, 20h
        mov     al, 81h
        call    mixw
        jmp     tick

; ---------------------------------------------------------------- ISA Plug and Play
pnpw:   push    dx                      ; al = register, ah = value
        mov     dx, 279h
        out     dx, al
        call    iod
        mov     dx, 0A79h
        mov     al, ah
        out     dx, al
        call    iod
        pop     dx
        ret

pnp_key:
        mov     dx, 279h
        xor     al, al
        out     dx, al
        call    iod
        out     dx, al
        call    iod
        mov     al, 6Ah
        mov     cx, 32
.k:     out     dx, al
        call    iod
        call    lfsr0
        loop    .k
        ret

lfsr0:  push    bx                      ; al = next LFSR value, data bit 0
        mov     bl, al
        shr     bl, 1
        xor     bl, al
        shr     al, 1
        and     bl, 1
        jz      .z
        or      al, 80h
.z:     pop     bx
        ret

; pnp_find: numbers all PnP cards, keeps the first Creative one in [csn] / [serid]
pnp_find:
        call    pnp_key
        mov     ax, 0402h               ; reset all card numbers
        call    pnpw
        mov     cx, 4000
        call    dly
        mov     byte [ncsn], 0
.card:  mov     ax, 0003h               ; wake[0]: isolation
        call    pnpw
        mov     ax, ((273h >> 2) << 8)  ; read port 273h
        call    pnpw
        mov     dx, 279h
        mov     al, 1                   ; serial isolation register
        out     dx, al
        mov     cx, 2000
        call    dly
        mov     dx, 273h
        mov     byte [chk], 6Ah
        mov     byte [any], 0
        mov     di, ser
        mov     bh, 9                   ; 8 bytes + checksum
.byte:  mov     bl, 8
        xor     ah, ah
.bit:   in      al, dx
        mov     ch, al
        mov     cl, al
        push    cx
        mov     cx, 500
        call    dly
        pop     cx
        in      al, dx
        push    cx
        mov     cx, 500
        call    dly
        pop     cx
        shr     ah, 1
        cmp     ch, 55h
        jne     .zero
        cmp     al, 0AAh
        jne     .zero
        or      ah, 80h
        mov     byte [any], 1
.zero:  cmp     bh, 1
        je      .nochk
        push    ax                      ; checksum LFSR: (b0 ^ b1 ^ data) in at bit 7
        mov     cl, 7
        shr     ah, cl
        mov     al, [chk]
        call    lfsr0
        shl     ah, cl
        xor     al, ah
        mov     [chk], al
        pop     ax
.nochk: dec     bl
        jnz     .bit
        mov     [di], ah
        inc     di
        dec     bh
        jnz     .byte
        cmp     byte [any], 0
        je      .end
        mov     al, [chk]
        cmp     al, [ser + 8]
        jne     .end
        inc     byte [ncsn]
        mov     al, 6                   ; give it a number -> config state
        mov     ah, [ncsn]
        call    pnpw
        cmp     byte [csn], 0
        jne     .next
        cmp     word [ser], 8C0Eh       ; 0E 8C = "CTL"
        jne     .next
        mov     al, [ncsn]
        mov     [csn], al
        mov     ax, [ser]
        mov     [serid], ax
        mov     ax, [ser + 2]
        mov     [serid + 2], ax
.next:  cmp     byte [ncsn], 8
        jb      .card
.end:   mov     ax, 0202h               ; wait for key
        jmp     pnpw

; ---------------------------------------------------------------- small helpers
getbuf: mov     di, bufs                ; buffer that does not cross a 64 KB DMA page
.a:     mov     ax, ds
        mov     cl, 4
        rol     ax, cl
        mov     dl, al
        and     dl, 0Fh
        and     al, 0F0h
        add     ax, di
        adc     dl, 0
        cmp     ax, 0 - RECLEN
        jbe     .ok
        add     di, RECLEN
        jmp     .a
.ok:    mov     [buf], di
        mov     [physlo], ax
        mov     [physhi], dl
        ret

iod:    push    ax                      ; ~1 us: one ISA read
        in      al, 61h
        pop     ax
        ret
dly:    call    iod                     ; cx times
        loop    dly
        ret
tick:   push    ax                      ; until the next BIOS tick
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     ax, [46Ch]
.w:     cmp     ax, [46Ch]
        je      .w
        pop     ds
        pop     ax
        ret

dec8:   xor     ah, ah
dec16:  push    bx
        push    cx
        push    dx
        mov     bx, 10
        xor     cx, cx
.d:     xor     dx, dx
        div     bx
        push    dx
        inc     cx
        or      ax, ax
        jnz     .d
.p:     pop     ax
        add     al, '0'
        call    putc
        loop    .p
        pop     dx
        pop     cx
        pop     bx
        ret
hex8:   push    cx
        push    ax
        mov     cl, 4
        shr     al, cl
        call    .n
        pop     ax
        call    .n
        pop     cx
        ret
.n:     push    ax
        and     al, 0Fh
        add     al, '0'
        cmp     al, '9'
        jbe     .o
        add     al, 7
.o:     call    putc
        pop     ax
        ret
crlf:   mov     si, m_crlf
say:    lodsb
        or      al, al
        jz      .e
        call    putc
        jmp     say
.e:     ret
putc:   push    ax
        push    dx
        out     0E9h, al
        mov     dl, al
        mov     ah, 2
        int     21h
        pop     dx
        pop     ax
        ret

steps   db 5, 1, 3, 0D3h,  7, 3, 1, 0D4h,  9, 1, 3, 0D5h       ; IRQ, DMA, second DMA, marker
steps_end:
pageport db 87h, 83h, 81h, 82h
; PnP registers: logical device 0, off, SB 220h, MPU off, FM 388h, IRQ edge high
cfgtab  db 07h, 0, 30h, 0, 60h, 02h, 61h, 20h, 62h, 0, 63h, 0, 64h, 03h, 65h, 88h, 71h, 2, 0FFh, 0
; mixer: reset, master -8 dB, voice off, FM off, line full, other sources off, nothing from the inputs to the output
; (no howling), record left <- line left, right <- line right, gains 0 dB, tone controls flat
mixtab  db 00h, 0, 30h, 0D8h, 31h, 0D8h, 32h, 0, 33h, 0, 34h, 0, 35h, 0, 36h, 0, 37h, 0, 38h, 0F8h, 39h, 0F8h, 3Ah, 0
        db 3Bh, 0, 3Ch, 0, 3Dh, 10h, 3Eh, 08h, 3Fh, 0, 40h, 0, 41h, 0, 42h, 0, 44h, 80h, 45h, 80h, 46h, 80h, 47h, 80h, 0FFh, 0
; FM channel 0: modulator silent, carrier a steady sine at full level, both sides
fmtab   db 01h, 20h, 20h, 21h, 40h, 3Fh, 60h, 0F0h, 80h, 0Fh, 23h, 21h, 43h, 0, 63h, 0F0h, 83h, 0Fh, 0C0h, 30h, 0A0h, 93h, 0FFh, 0

m_ban   db "SBTEST v1 - connect LINE OUT to LINE IN", 13, 10, 0
m_pnp   db "Plug and Play card found, ID ", 0
m_nopnp db "No Creative Plug and Play card, trying 220h", 13, 10, 0
m_nodsp db "DSP does not answer at 220h", 13, 10, 0
m_old   db "Older than a Sound Blaster 16: not supported", 13, 10, 0
m_ver   db "DSP version ", 0
m_irq   db "IRQ", 0
m_dma   db " DMA", 0
m_colon db ": ", 0
m_noirq db "FAIL, data moved but no interrupt", 13, 10, 0
m_nodma db "FAIL, interrupt but DMA did not finish", 13, 10, 0
m_neither db "FAIL, no interrupt and no DMA", 13, 10, 0
m_stuck db "FAIL, interrupt line stays high", 13, 10, 0
m_quiet db "Silence:    ", 0
m_left  db "Left only:  ", 0
m_right db "Right only: ", 0
m_l     db "L ", 0
m_sl    db "/256 ", 0
m_r     db " Hz, R ", 0
m_hz    db " Hz  ", 0
m_none  db "FAIL, no tone - check the loop cable", 13, 10, 0
m_swap  db "FAIL, tone on the other side - left/right swapped", 13, 10, 0
m_freq  db "FAIL, wrong frequency", 13, 10, 0
m_cross db "FAIL, too much on the other side - mono cable?", 13, 10, 0
m_noisy db "FAIL, noisy", 13, 10, 0
m_norec db "FAIL, recording did not finish", 13, 10, 0
m_ok    db "OK"
m_crlf  db 13, 10, 0
m_pass  db "SBTEST PASS", 0
m_fail  db "SBTEST FAIL ", 0

csn     db 0
shown   db 0
fails   db 0
serid   db 0, 0, 0, 0
        absolute $
mask1   resb 1
mask2   resb 1
irq     resb 1
dma     resb 1
dma2    resb 1
ncsn    resb 1
chk     resb 1
any     resb 1
ser     resb 9
pp      resb 1
ppl     resb 1
ppr     resb 1
fql     resw 1
fqr     resw 1
cp      resw 1
ncr     resw 1
firstc  resw 1
lastc   resw 1
buf     resw 1
physlo  resw 1
physhi  resb 1
        alignb 16
bufs    resb RECLEN * 2
