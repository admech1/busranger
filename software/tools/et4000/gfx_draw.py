"""Draws the picture from the graphics card's memory and registers, as the ET4000's display side would (gfx_rx.Picture -> RGB array).
Lines come out as the monitor would get them (320x200 is 400 lines); a picture under 480 dots wide is doubled in width."""
import numpy as np

DAC, CRTC, GDC, SEQ, ATC, MISC, SEG, MASK, ATI = 0, 768, 832, 848, 864, 896, 897, 898, 899


class Mode:
    """What the registers say, in words"""
    def __init__(self, r):
        c, s, g, a = r[CRTC:CRTC + 64], r[SEQ:SEQ + 8], r[GDC:GDC + 16], r[ATC:ATC + 32]
        self.c, self.s, self.g, self.a = c, s, g, a
        self.graphics = bool(a[16] & 1)
        self.c256 = self.graphics and bool(g[5] & 0x40)
        self.cga = self.graphics and not self.c256 and bool(g[5] & 0x20)
        self.dots = 8 if s[1] & 1 else 9
        self.half = self.c256 and bool(a[16] & 0x40)                     # mode 13h: two clocks a pixel
        self.chars = c[1] + 1
        self.width = self.chars * (4 if self.half else 8 if self.graphics else self.dots)
        self.height = (c[0x12] | (c[7] & 2) << 7 | (c[7] & 0x40) << 3 | (c[0x35] & 4) << 8) + 1
        self.compare = c[0x18] | (c[7] & 0x10) << 4 | (c[9] & 0x40) << 3 | (c[0x35] & 0x10) << 6
        self.offset = (c[0x13] | (c[0x3F] & 0x80) << 1) * 2              # address counts from one row to the next
        self.start = c[0x0D] | c[0x0C] << 8 | (c[0x33] & 3) << 16
        self.cell = (c[9] & 31) + 1
        self.on = not s[1] & 0x20 and bool(r[ATI] & 0x20) and bool(c[0x17] & 0x80)

    def __str__(self):
        w = self.width * 2 if self.width <= 400 and not self.graphics and self.s[1] & 8 else self.width
        h = self.height // (2 if self.c[9] & 0x80 else 1) // (self.cell if self.graphics and not self.cga and self.c[0x17] & 1 else 1)
        if not self.on:
            return "screen off"
        return f"{w}x{h}, {'256' if self.c256 else '4' if self.cga else '16'} colours" if self.graphics else f"text {self.chars}x{self.height // self.cell}"


def palette(r):
    """256 colours, RGB 8 bits, through the pixel mask"""
    d = np.frombuffer(r, np.uint8, 768, DAC).reshape(256, 3) & 63
    d = (d << 2 | d >> 4).astype(np.uint8)
    return d[np.arange(256) & r[MASK]]


def colours16(m):
    """the attribute controller's 16 entries as DAC numbers"""
    p = np.frombuffer(m.a, np.uint8, 16).astype(np.int32)
    if m.a[16] & 0x80:
        return p & 15 | (m.a[20] & 15) << 4
    return p & 63 | (m.a[20] & 12) << 4


def rows(m):
    """for every line on the screen: the address its row starts at, the line within the row"""
    y = np.arange(m.height)
    split = y > m.compare
    ys = np.where(split, y - m.compare - 1, y)
    if m.c[9] & 0x80:
        ys = np.where(split, y - m.compare - 1, y) >> 1
    ys = ys + np.where(split, 0, m.c[8] & 31)
    return np.where(split, 0, m.start) + ys // m.cell * m.offset, ys % m.cell, split


def draw(pic, blink=True, cursor=True):
    r = pic.regs
    m = Mode(r)
    if not m.on or not pic.enabled or m.height < 2:
        return np.zeros((400, 640, 3), np.uint8)
    pal = palette(r)
    base, scan, split = rows(m)
    mem = pic.vram.reshape(-1, 4)
    pan = m.a[19] & 15
    pans = np.where(split & bool(m.a[16] & 0x20), 0, pan)
    n = len(mem) - 1
    if m.c256:
        pans = pans // 2 if m.half else pans
        x = np.arange(m.width)
        at = base[:, None] * 4 + x[None, :] + pans[:, None]
        img = pal[pic.vram[at & (len(pic.vram) - 1)]]
    else:
        col = colours16(m)
        c = np.arange(m.chars + 1)
        ma = base[:, None] + c[None, :]
        if m.graphics:
            if not m.c[0x17] & 1:
                ma13 = scan & 1
            if not m.c[0x17] & 0x40:                                    # word addresses
                ma = ma << 1 | (ma >> (15 if m.c[0x17] & 0x20 else 13)) & 1
            if not m.c[0x17] & 1:
                ma = ma & ~0x2000 | ma13[:, None] << 13
            if not m.c[0x17] & 2:
                ma = ma & ~0x4000 | (scan >> 1 & 1)[:, None] << 14
            d = mem[ma & n]                                              # lines, characters, 4 planes
            if m.cga:
                sh = np.array([6, 4, 2, 0])
                lo = d[:, :, [0, 1], None] >> sh & 3
                hi = d[:, :, [2, 3], None] >> sh & 3
                px = (lo | hi << 2).reshape(m.height, -1)
            else:
                bits = np.unpackbits(d, axis=2).reshape(m.height, m.chars + 1, 4, 8)
                px = (bits * np.array([1, 2, 4, 8], np.uint8)[:, None]).sum(axis=2, dtype=np.uint8).reshape(m.height, -1)
            px = px & m.a[18] & 15
        else:
            word = 0 if m.c[0x17] & 0x40 else 1
            cells = mem[(ma << word) & n]
            ch, at = cells[:, :, 0].astype(np.int32), cells[:, :, 1]
            s3 = m.s[3]
            fa, fb = (s3 >> 2 & 3 | s3 >> 3 & 4), (s3 & 3 | s3 >> 2 & 4)
            fa, fb = (f << 14 if f < 4 else (f - 4 << 14) + 0x2000 for f in (fa, fb))
            font = np.where(at & 8, fa, fb)
            g = mem[(font + ch * 32 + scan[:, None]) & n, 2]
            under = scan == (m.c[0x14] & 31)
            g = np.where(under[:, None] & ((at & 7) == 1), 255, g).astype(np.uint8)
            cur = m.c[0x0E] << 8 | m.c[0x0F]
            if cursor and not m.c[0x0A] & 0x20:
                in_cur = (scan >= (m.c[0x0A] & 31)) & (scan <= (m.c[0x0B] & 31))
                g = np.where((ma == cur + (m.c[0x33] >> 2 & 3 << 16)) & in_cur[:, None], 255, g).astype(np.uint8)
            fg, bg = at & 15, at >> 4
            if m.a[16] & 8:
                bg = bg & 7
                if not blink:
                    fg = np.where(at & 0x80, bg, fg)
            b = np.unpackbits(g[:, :, None], axis=2)
            if m.dots == 9:
                ninth = b[:, :, 7:] * ((ch & 0xE0) == 0xC0)[:, :, None] * (1 if m.a[16] & 4 else 0)
                b = np.concatenate([b, ninth.astype(np.uint8)], axis=2)
                pans = np.where(pans >= 8, 0, pans + 1)
            px = np.where(b, fg[:, :, None], bg[:, :, None]).reshape(m.height, -1)
        if pans.any():
            px = np.take_along_axis(px, np.arange(m.width)[None, :] + pans[:, None], 1)
        img = pal[col[px[:, :m.width]] & 255]
    return img.repeat(2, axis=1) if img.shape[1] <= 400 else img
