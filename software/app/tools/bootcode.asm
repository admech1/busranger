; Start code the app writes into its disk images (tools/make_bootcode.sh makes src/bootcode.h): first the partition table's, then the disk's.
; Loads KERNEL.SYS (FreeDOS) from the root folder to 0060:0000; the file must lie in one piece. 8086 code, one sector at a time with INT 13h AH=02,
; so that it runs with old BIOSes and never crosses a 64 KB DMA border.
cpu 8086
bits 16
mbr:    cli
        xor ax, ax
        mov ss, ax
        mov sp, 0x7C00
        mov ds, ax
        mov es, ax
        sti
        cld
        mov si, sp
        mov di, 0x600
        mov cx, 256
        rep movsw
        jmp 0:0x600+.moved-mbr
.moved: mov si, 0x600+446
        mov cx, 4
.find:  cmp byte [si], 0x80
        je .found
        add si, 16
        loop .find
.stop:  int 0x18
.found: mov dx, [si]
        mov cx, [si+2]
        mov bx, 0x7C00
        mov ax, 0x0201
        int 0x13
        jc .stop
        cmp word [0x7DFE], 0xAA55
        jne .stop
        jmp 0:0x7C00
        times 512-($-$$) db 0

%define B(x) (0x7C00+(x)-boot)
boot:   jmp short start
        nop
        times 59 db 0                   ; the disk's own data stay
start:  cli
        cld
        xor ax, ax
        mov ds, ax
        mov si, 0x7C00
        mov di, si
        mov ax, 0x1FE0
        mov es, ax
        mov cx, 256
        rep movsw
        jmp 0x1FE0:B(.high)
.high:  mov ds, ax
        mov ss, ax
        mov sp, 0x7BF0
        sti
        mov [B(drive)], dl
        test dl, dl
        jns .geo                        ; floppy: heads and sectors as formatted; hard disk: as this BIOS sees it
        mov ah, 8
        int 0x13
        jc .geo
        and cx, 0x3F
        mov [0x7C18], cx
        mov dl, dh
        xor dh, dh
        inc dx
        mov [0x7C1A], dx
.geo:   mov al, [0x7C10]                ; copies of the FAT * their size + reserved + hidden = root folder
        xor ah, ah
        mul word [0x7C16]
        add ax, [0x7C0E]
        adc dx, 0
        add ax, [0x7C1C]
        adc dx, [0x7C1E]
        mov [B(lba)], ax
        mov [B(lba)+2], dx
        mov bp, [0x7C11]
        mov cl, 4
        shr bp, cl                      ; its sectors
.dir:   mov ax, 0x27E0
        mov es, ax
        call read
        xor di, di
        mov cl, 16                      ; ch = 0 after read
.ent:   push cx
        push di
        mov si, B(name)
        mov cx, 11
        repe cmpsb
        pop di
        pop cx
        je .got
        add di, 32
        loop .ent
        dec bp
        jnz .dir
        jmp fail
.got:   dec bp                          ; behind the root folder: cluster 2
        add [B(lba)], bp
        adc word [B(lba)+2], 0
        mov ax, [es:di+26]
        dec ax
        dec ax
        mov bl, [0x7C0D]
        xor bh, bh
        mul bx
        add [B(lba)], ax
        adc [B(lba)+2], dx
        mov bp, [es:di+28]
        mov ax, [es:di+30]
        add bp, 511
        adc ax, 0
        mov cl, 9
        shr bp, cl
        mov cl, 7
        shl ax, cl
        or bp, ax                       ; its sectors
        mov ax, 0x60
.load:  mov es, ax
        call read
        mov ax, es
        add ax, 32
        dec bp
        jnz .load
        mov bl, [B(drive)]
        jmp 0x60:0
read:   mov di, 4                       ; tries. One sector to es:0, on to the next; leaves cx = 0
.again: mov ax, [B(lba)]
        mov dx, [B(lba)+2]
        div word [0x7C18]
        mov cl, dl
        inc cx
        xor dx, dx
        div word [0x7C1A]
        mov dh, dl
        mov ch, al
        ror ah, 1
        ror ah, 1
        and cl, 0x3F
        or cl, ah
        mov dl, [B(drive)]
        xor bx, bx
        mov ax, 0x0201
        int 0x13
        jnc .ok                         ; else: reset the drive, try again
        xor ax, ax
        int 0x13
        dec di
        jnz .again
        jmp short fail
.ok:    xor cx, cx
        add word [B(lba)], 1
        adc word [B(lba)+2], cx
        ret
fail:   mov si, B(text)
.next:  lodsb
        test al, al
        jz .key
        mov ah, 0x0E
        mov bx, 7
        int 0x10
        jmp short .next
.key:   xor ax, ax
        int 0x16
        int 0x19
name:   db "KERNEL  SYS"
text:   db "No KERNEL.SYS", 13, 10, 0
lba:    dw 0, 0
drive:  db 0
        times 1024-2-($-$$) db 0
        dw 0xAA55
