#include "et4000.h"
#include <algorithm>
#include <cstring>

namespace {
enum { CRTC = 768, GDC = 832, SEQ = 848, ATC = 864, SEG = 897, MASK = 898, ATI = 899, VRAM = 1 << 20, DWORDS = VRAM / 4 };
uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

struct Mode {
    const uint8_t *c, *s, *g, *a;
    bool graphics, c256, cga, half, on;
    int dots, chars, width, height, compare, offset, start, cell;
    explicit Mode(const std::vector<uint8_t> &r) : c(&r[CRTC]), s(&r[SEQ]), g(&r[GDC]), a(&r[ATC])
    {
        graphics = a[16] & 1;
        c256 = graphics && (g[5] & 0x40);
        cga = graphics && !c256 && (g[5] & 0x20);
        dots = s[1] & 1 ? 8 : 9;
        half = c256 && (a[16] & 0x40);                                    // mode 13h: two clocks a pixel
        chars = c[1] + 1;
        width = chars * (half ? 4 : graphics ? 8 : dots);
        height = (c[0x12] | (c[7] & 2) << 7 | (c[7] & 0x40) << 3 | (c[0x35] & 4) << 8) + 1;
        compare = c[0x18] | (c[7] & 0x10) << 4 | (c[9] & 0x40) << 3 | (c[0x35] & 0x10) << 6;
        offset = (c[0x13] | (c[0x3F] & 0x80) << 1) * 2;
        start = c[0x0D] | c[0x0C] << 8 | (c[0x33] & 3) << 16;
        cell = (c[9] & 31) + 1;
        on = !(s[1] & 0x20) && (r[ATI] & 0x20) && (c[0x17] & 0x80);
    }
};
}

int Et4000::feed(const uint8_t *p, size_t n)
{
    static const uint8_t kind_[4] = {0x0F, 0x41, 0x80, 0x00};
    if (n != 16 + 65 * 16 || std::memcmp(p, "ISA5", 4) || std::memcmp(p + 8, kind_, 4) || std::memcmp(p + 16, "ET4K", 4)) return 0;
    const uint32_t seq = u32(p + 4), gap = seq - seq_ - 1;
    if (seqSeen_ && gap && !(gap & 0x80000000u)) lost += gap;
    seqSeen_ = true;
    seq_ = seq;
    const int kind = p[22], block = p[24] | p[25] << 8;
    enabled = p[23] & 1;
    if (kind == 0 && block < 1024) { std::memcpy(&vram[size_t(block) * 1024], p + 32, 1024); have[size_t(block)] = true; return 1; }
    if (kind == 1) { std::memcpy(regs.data(), p + 32, 1024); regBlocks++; return 2; }
    return 0;
}

std::string Et4000::mode() const
{
    const Mode m(regs);
    if (!m.on) return "screen off";
    if (!m.graphics) return "text " + std::to_string(m.chars) + "x" + std::to_string(m.height / m.cell);
    const int h = m.height / (m.c[9] & 0x80 ? 2 : 1) / (!m.cga && (m.c[0x17] & 1) ? m.cell : 1);
    return std::to_string(m.width) + "x" + std::to_string(h) + (m.c256 ? ", 256 colours" : m.cga ? ", 4 colours" : ", 16 colours");
}

void Et4000::draw(std::vector<uint32_t> &out, int &w, int &h, bool blink, bool cursor) const
{
    const Mode m(regs);
    if (!m.on || !enabled || m.height < 2) { w = 640; h = 400; out.assign(size_t(w) * h, 0xFF000000u); return; }
    uint32_t pal[256], col[16];
    for (int i = 0; i < 256; i++) {
        const uint8_t *d = &regs[size_t(i & regs[MASK]) * 3];
        uint32_t v = 0xFF;
        for (int k = 0; k < 3; k++) { const uint32_t x = d[k] & 63; v = v << 8 | ((x << 2 | x >> 4) & 255); }
        pal[i] = v;
    }
    for (int i = 0; i < 16; i++) col[i] = pal[(m.a[16] & 0x80 ? (m.a[i] & 15) | (m.a[20] & 15) << 4 : (m.a[i] & 63) | (m.a[20] & 12) << 4) & 255];
    const bool twice = m.width <= 400;
    w = twice ? m.width * 2 : m.width;
    h = m.height;
    out.resize(size_t(w) * h);
    std::vector<uint8_t> px(size_t(m.chars + 1) * 9 + 16);
    std::vector<uint32_t> line(size_t(m.width));
    const uint8_t *mem = vram.data();
    for (int y = 0; y < m.height; y++) {
        const bool split = y > m.compare;
        int ys = split ? y - m.compare - 1 : y;
        if (m.c[9] & 0x80) ys >>= 1;
        if (!split) ys += m.c[8] & 31;
        const uint32_t base = uint32_t((split ? 0 : m.start) + ys / m.cell * m.offset);
        const int scan = ys % m.cell;
        int pan = split && (m.a[16] & 0x20) ? 0 : m.a[19] & 15;
        if (m.c256) {
            if (m.half) pan /= 2;
            for (int x = 0; x < m.width; x++) line[size_t(x)] = pal[mem[(base * 4 + uint32_t(x + pan)) & (VRAM - 1)]];
        } else {
            uint8_t *q = px.data();
            if (!m.graphics && m.dots == 9) pan = pan >= 8 ? 0 : pan + 1;
            for (int c = 0; c <= m.chars; c++) {
                uint32_t ma = base + uint32_t(c);
                if (m.graphics) {
                    if (!(m.c[0x17] & 0x40)) ma = ma << 1 | (ma >> (m.c[0x17] & 0x20 ? 15 : 13) & 1);   // word addresses
                    if (!(m.c[0x17] & 1)) ma = (ma & ~0x2000u) | uint32_t(scan & 1) << 13;
                    if (!(m.c[0x17] & 2)) ma = (ma & ~0x4000u) | uint32_t(scan >> 1 & 1) << 14;
                    const uint8_t *d = mem + size_t(ma & (DWORDS - 1)) * 4;
                    const uint8_t en = m.a[18] & 15;
                    if (m.cga) {
                        for (int k = 0; k < 2; k++)
                            for (int b = 6; b >= 0; b -= 2) *q++ = uint8_t((d[k] >> b & 3) | (d[k + 2] >> b & 3) << 2) & en;
                    } else
                        for (int b = 7; b >= 0; b--) *q++ = uint8_t((d[0] >> b & 1) | (d[1] >> b & 1) << 1 | (d[2] >> b & 1) << 2 | (d[3] >> b & 1) << 3) & en;
                } else {
                    const uint8_t *d = mem + size_t(ma << (m.c[0x17] & 0x40 ? 0 : 1) & (DWORDS - 1)) * 4;
                    const int ch = d[0], at = d[1], s3 = m.s[3];
                    const int f = at & 8 ? (s3 >> 2 & 3) | (s3 >> 3 & 4) : (s3 & 3) | (s3 >> 2 & 4);
                    const uint32_t font = f < 4 ? uint32_t(f) << 14 : (uint32_t(f - 4) << 14) + 0x2000;
                    int g = mem[size_t(font + uint32_t(ch) * 32 + uint32_t(scan)) % DWORDS * 4 + 2];
                    if (scan == (m.c[0x14] & 31) && (at & 7) == 1) g = 255;                              // underline
                    if (cursor && !(m.c[0x0A] & 0x20) && scan >= (m.c[0x0A] & 31) && scan <= (m.c[0x0B] & 31) &&
                        ma == uint32_t(m.c[0x0E] << 8 | m.c[0x0F] | (m.c[0x33] >> 2 & 3) << 16)) g = 255;
                    int fg = at & 15, bg = at >> 4;
                    if (m.a[16] & 8) { bg &= 7; if (!blink && (at & 0x80)) fg = bg; }
                    for (int b = 7; b >= 0; b--) *q++ = uint8_t(g >> b & 1 ? fg : bg);
                    if (m.dots == 9) *q++ = uint8_t((g & 1) && (ch & 0xE0) == 0xC0 && (m.a[16] & 4) ? fg : bg);
                }
            }
            for (int x = 0; x < m.width; x++) line[size_t(x)] = col[px[size_t(x + pan)]];
        }
        uint32_t *o = &out[size_t(y) * w];
        if (twice) for (int x = 0; x < m.width; x++) o[2 * x] = o[2 * x + 1] = line[size_t(x)];
        else std::copy(line.begin(), line.end(), o);
    }
}
