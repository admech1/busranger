; BRDISK.COM - checks the disks the BUSRANGER card shows the PC, and any other disk behind the BIOS. Only reads, never writes.
; BRDISK      looks for the card's hard disk driver (its boot ROM), checks its sum and its ports, then reads up to 512 KB from every hard disk
; BRDISK A    reads every sector of the disk in drive A (or B)
; Text to the screen and to port E9h. Port 80h: B0 start, B1 driver, B2 disks, BF end. ERRORLEVEL 0 = all good, 1 = something failed, 2 = nothing to test.
; Runs on an 8088 and up. nasm -f bin brdisk.asm -o BRDISK.COM
cpu 8086
bits 16
org 100h
        cld
        mov al, 0xB0
        out 0x80, al
        mov dx, t_name
        call print
        ; a 9 KB buffer that does not cross a 64 KB border: the floppy's DMA can't
        mov ax, ds
        mov cl, 4
        shl ax, cl
        add ax, buf
        mov bx, buf
        neg ax                          ; bytes up to the border
        jz .fits
        cmp ax, 9216
        jae .fits
        add bx, ax
.fits:  mov [bufp], bx
        mov si, 0x81
.arg:   lodsb
        cmp al, ' '
        je .arg
        and al, 0xDF
        cmp al, 'A'
        je floppy
        cmp al, 'B'
        je floppy

; ---------------------------------------------------------------- the card's driver
        mov al, 0xB1
        out 0x80, al
        mov bx, 0xC800
.scan:  mov es, bx
        cmp word [es:0], 0xAA55
        jne .next
        cmp word [es:0x12], 'BR'
        jne .next
        cmp word [es:0x14], 'CB'
        je .found
.next:  add bx, 0x80                    ; every 2 KB
        cmp bx, 0xEE80
        jb .scan
        mov dx, t_norom
        call print
        jmp disks
.found: mov dx, t_rom
        call print
        mov ax, bx
        call hex4
        mov ch, [es:2]                  ; length in 512 bytes
        mov cl, 0
        shl ch, 1
        xor si, si
        mov ah, 0
.sum:   es lodsb
        add ah, al
        loop .sum
        mov dx, t_good
        or ah, ah
        jz .sumok
        mov dx, t_sum
        call bad
.sumok: call print
        mov dx, t_port
        call print
        mov ax, [es:0x10]
        call hex4
        mov dx, [es:0x10]
        inc dx
        in al, dx
        and al, 0x8F
        cmp al, 0x0A
        mov dx, t_good
        je .portok
        mov dx, t_dead
        call bad
.portok: call print

; ---------------------------------------------------------------- every hard disk of the BIOS
disks:  push ds
        pop es
        mov al, 0xB2
        out 0x80, al
        push ds
        mov ax, 0x40
        mov ds, ax
        mov al, [0x75]
        pop ds
        or al, al
        jnz .have
        mov dx, t_nohd
        call print
        cmp byte [failed], 0
        jne finish
        mov byte [failed], 2
        jmp finish
.have:  cmp al, 8
        jbe .few
        mov al, 8
.few:   mov [left], al
        mov byte [drive], 0x80
.disk:  mov dx, t_disk
        call print
        mov al, [drive]
        and al, 0x7F
        inc ax
        mov ah, 0
        call dec
        mov ah, 8
        mov dl, [drive]
        push es
        int 0x13
        pop es
        jc .nogeo
        mov al, cl
        and ax, 63
        jz .nogeo
        mov [spt], ax
        mov al, dh
        mov ah, 0
        inc ax
        mov [heads], ax
        mov al, ch
        mov ah, cl
        mov cl, 6
        shr ah, cl
        inc ax
        mov [cyls], ax
        mov dx, t_c
        call print
        call dec
        mov dx, t_h
        call print
        mov ax, [heads]
        call dec
        mov dx, t_s
        call print
        mov ax, [spt]
        call dec
        mov dx, t_nl
        call print
        mov ax, [spt]
        cmp ax, 16
        jbe .cnt
        mov ax, 16
.cnt:   mov [count], al
        mov word [reads], 64
        call run
.on:    inc byte [drive]
        dec byte [left]
        jnz .disk
        jmp finish
.nogeo: mov dx, t_nogeo
        call bad
        call print
        jmp .on

; ---------------------------------------------------------------- a whole floppy
floppy: sub al, 'A'
        mov [drive], al
        push ds
        pop es
        mov dx, t_flop
        call print
        mov al, 0xB2
        out 0x80, al
        mov byte [count], 1             ; the start sector knows the size
        mov word [cyl], 0
        mov word [head], 0
        call read
        jnc .got
        mov dx, t_nodisk
        call bad
        call print
        jmp finish
.got:   mov bx, [bufp]
        mov ax, [bx+0x18]
        mov cx, [bx+0x1A]
        dec ax
        cmp ax, 36
        jae .odd
        inc ax
        dec cx
        cmp cx, 2
        jae .odd
        inc cx
        mov [spt], ax
        mov [heads], cx
        mul cx
        mov cx, ax
        mov ax, [bx+0x13]
        xor dx, dx
        div cx
        or ax, ax
        jz .odd
        cmp ax, 84
        ja .odd
        mov [cyls], ax
        mul word [heads]
        mov [reads], ax                 ; sides to read; one side is one or two reads
        mov ax, [spt]
        cmp ax, 18
        jbe .one
        shr ax, 1                       ; 2.88 MB: two halves
        shl word [reads], 1
        mov byte [halves], 1
.one:   mov [count], al
        call run
        jmp finish
.odd:   mov dx, t_odd
        call bad
        call print

finish: mov al, 0xBF
        out 0x80, al
        mov dx, t_allok
        mov al, [failed]
        cmp al, 0
        je .say
        mov dx, t_notok
        cmp al, 1
        je .say
        mov dx, t_nl
.say:   call print
        mov al, [failed]
        mov ah, 0x4C
        int 0x21

; ---------------------------------------------------------------- [reads] times [count] sectors from the start of the disk, with the time it takes
run:    mov word [cyl], 0
        mov word [head], 0
        mov word [errs], 0
        mov word [done], 0
        mov byte [half], 0
        call ticks
        mov [t0], ax
.loop:  call read
        jc .err
        mov al, [count]
        mov ah, 0
        add [done], ax
        jmp .step
.err:   inc word [errs]
.step:  cmp byte [halves], 0
        je .side
        xor byte [half], 1
        jnz .more
.side:  mov ax, [head]
        inc ax
        cmp ax, [heads]
        jb .sameh
        inc word [cyl]
        xor ax, ax
.sameh: mov [head], ax
        mov ax, [cyl]
        cmp ax, [cyls]
        jae .end
.more:  dec word [reads]
        jnz .loop
.end:   call ticks
        sub ax, [t0]
        jnz .t
        inc ax
.t:     mov [t0], ax
        mov dx, t_read
        call print
        mov ax, [done]
        shr ax, 1
        call dec
        mov dx, t_kb
        call print
        cmp word [errs], 0
        je .speed
        mov ax, [errs]
        call dec
        mov dx, t_errs
        call bad
        jmp print
.speed: mov ax, [t0]                    ; KB/s = sectors * 9.1 / ticks
        mov cx, 10
        mul cx
        or dx, dx
        jz .d
        mov ax, 0xFFFF
.d:     mov cx, ax
        mov ax, [done]
        mov dx, 91
        mul dx
        cmp dx, cx
        jae .quick
        div cx
        call dec
        mov dx, t_kbs
        jmp print
.quick: mov dx, t_quick
        jmp print

; one read, three tries. carry = no good
read:   mov di, 3
.try:   mov ax, [cyl]
        mov ch, al
        mov cl, 6
        shl ah, cl
        mov cl, ah
        inc cx                          ; sector 1
        cmp byte [half], 0
        je .first
        add cl, [count]
.first: mov dh, [head]
        mov dl, [drive]
        mov bx, [bufp]
        mov al, [count]
        mov ah, 2
        push di
        int 0x13
        sti
        pop di
        jnc .ok
        mov ah, 0
        mov dl, [drive]
        int 0x13
        dec di
        jnz .try
        stc
.ok:    ret

ticks:  push ds
        mov ax, 0x40
        mov ds, ax
        mov ax, [0x6C]
        pop ds
        ret

bad:    mov byte [failed], 1
        ret

print:  push ax
        push si
        mov si, dx
.l:     lodsb
        cmp al, 0
        je .e
        call putc
        jmp .l
.e:     pop si
        pop ax
        ret
putc:   push ax
        push dx
        out 0xE9, al
        mov dl, al
        mov ah, 2
        int 0x21
        pop dx
        pop ax
        ret
dec:    push ax
        push bx
        push cx
        push dx
        mov bx, 10
        xor cx, cx
.d:     xor dx, dx
        div bx
        push dx
        inc cx
        or ax, ax
        jnz .d
.p:     pop ax
        add al, '0'
        call putc
        loop .p
        pop dx
        pop cx
        pop bx
        pop ax
        ret
hex4:   push ax
        push cx
        mov cx, 4
.h:     rol ax, 1
        rol ax, 1
        rol ax, 1
        rol ax, 1
        push ax
        and al, 15
        add al, 0x90
        daa
        adc al, 0x40
        daa
        call putc
        pop ax
        loop .h
        pop cx
        pop ax
        ret

t_name  db "BRDISK 1.0 - checks disks, only reads", 13, 10, 0
t_rom   db "Hard disk driver of the BUSRANGER card at ", 0
t_norom db "Hard disk driver of the BUSRANGER card: not there (hard disk off, or address in use)", 13, 10, 0
t_sum   db ": DAMAGED, wrong checksum", 13, 10, 0
t_port  db "Card's disk ports at ", 0
t_dead  db ": NO ANSWER", 13, 10, 0
t_good  db ": good", 13, 10, 0
t_nohd  db "The BIOS has no hard disk", 13, 10, 0
t_disk  db "Hard disk ", 0
t_c     db ": cylinders ", 0
t_h     db ", heads ", 0
t_s     db ", sectors ", 0
t_nogeo db ": NO ANSWER from the BIOS", 13, 10, 0
t_flop  db "Floppy, every sector", 13, 10, 0
t_nodisk db "  NO DISK, or it can't be read", 13, 10, 0
t_odd   db "  UNKNOWN disk format", 13, 10, 0
t_read  db "  read ", 0
t_kb    db " KB, ", 0
t_kbs   db " KB per second, good", 13, 10, 0
t_quick db "good, too quick to time", 13, 10, 0
t_errs  db " READS FAILED", 13, 10, 0
t_allok db "BRDISK PASS", 13, 10, 0
t_notok db "BRDISK FAIL"
t_nl    db 13, 10, 0
failed  db 0
halves  db 0
half    db 0

section .bss
bufp    resw 1
drive   resb 1
left    resb 1
count   resb 1
cyls    resw 1
heads   resw 1
spt     resw 1
cyl     resw 1
head    resw 1
reads   resw 1
errs    resw 1
done    resw 1
t0      resw 1
buf     resb 18432
