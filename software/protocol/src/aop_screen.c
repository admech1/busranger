#include "aop_screen.h"
#include <string.h>

void aop_scr_clear(aop_screen_t *s) { memset(s, 0, sizeof *s); }
int aop_scr_known(const aop_screen_t *s, uint32_t off) { return off < AOP_SCR_BYTES && ((s->known[off >> 3] >> (off & 7u)) & 1); }

static void mark(aop_screen_t *s, uint32_t g)
{
    const uint8_t m = (uint8_t)(1u << (g & 7u));
    if (!(s->dirty[g >> 3] & m)) { s->dirty[g >> 3] |= m; s->ndirty++; }
}

int aop_scr_put(aop_screen_t *s, uint32_t off, uint8_t v)
{
    if (off >= AOP_SCR_BYTES || (aop_scr_known(s, off) && s->mem[off] == v)) return 0;
    s->mem[off] = v;
    s->known[off >> 3] |= (uint8_t)(1u << (off & 7u));
    mark(s, off >> 2);
    return 1;
}

static uint8_t group_mask(const aop_screen_t *s, uint32_t g) { return (uint8_t)((s->known[g >> 1] >> ((g & 1u) * 4u)) & 0xFu); }

void aop_scr_all(aop_screen_t *s)
{
    for (uint32_t g = 0; g < AOP_SCR_BYTES / 4u; g++) if (group_mask(s, g)) mark(s, g);
}

size_t aop_scr_take(aop_screen_t *s, uint8_t window, uint8_t *out, size_t max)
{
    if (!s->ndirty || max < sizeof(aop_screen_hdr_t) + sizeof(aop_screen_group_t)) return 0;
    size_t n = 0, cap = (max - sizeof(aop_screen_hdr_t)) / sizeof(aop_screen_group_t);
    if (cap > 255u) cap = 255u;
    uint8_t *o = out + sizeof(aop_screen_hdr_t);
    uint32_t g = s->pos;
    for (uint32_t i = 0; i < AOP_SCR_BYTES / 4u && n < cap && s->ndirty; i++, g = (g + 1u) % (AOP_SCR_BYTES / 4u)) {
        const uint8_t m = (uint8_t)(1u << (g & 7u));
        if (!(s->dirty[g >> 3] & m)) continue;
        s->dirty[g >> 3] &= (uint8_t)~m;
        s->ndirty--;
        aop_screen_group_t e;
        e.group = (uint16_t)g;
        e.mask = group_mask(s, g);
        memcpy(e.data, s->mem + g * 4u, 4);
        memcpy(o + n++ * sizeof e, &e, sizeof e);
    }
    s->pos = (uint16_t)g;
    const aop_screen_hdr_t h = {window, (uint8_t)n, 0};
    memcpy(out, &h, sizeof h);
    return sizeof h + n * sizeof(aop_screen_group_t);
}

int aop_scr_apply(aop_screen_t *s, const uint8_t *p, size_t len)
{
    aop_screen_hdr_t h;
    if (len < sizeof h) return -1;
    memcpy(&h, p, sizeof h);
    if (len < sizeof h + h.count * sizeof(aop_screen_group_t)) return -1;
    int changed = 0;
    for (unsigned i = 0; i < h.count; i++) {
        aop_screen_group_t e;
        memcpy(&e, p + sizeof h + i * sizeof e, sizeof e);
        for (unsigned b = 0; b < 4; b++) if ((e.mask >> b) & 1) changed += aop_scr_put(s, e.group * 4u + b, e.data[b]);
    }
    return changed;
}

void aop_scr_geom(const aop_screen_regs_t *r, aop_scr_geom_t *g)
{
#define K(n) ((r->known >> (n)) & 1u)
    const uint8_t *c = r->crtc;
    const int vga = K(0x12) != 0;            /* the 6845 (CGA, mono) has no register 12h */
    memset(g, 0, sizeof *g);
    g->cols = K(1) ? c[1] + (c[1] & 1) : 80;   /* VGA holds columns - 1, the 6845 the columns */
    if (g->cols != 40 && g->cols != 80 && g->cols != 132) g->cols = 80;
    g->cell_lines = K(9) ? (c[9] & 0x1F) + 1 : 16;
    g->rows = 25;
    if (vga && K(7) && K(9)) {
        int lines = (c[0x12] | (c[7] & 0x02) << 7 | (c[7] & 0x40) << 3) + 1;
        if (c[9] & 0x80) lines /= 2;           /* every line shown twice */
        g->rows = lines / g->cell_lines;
    } else if (!vga && K(6)) g->rows = c[6] & 0x7F;
    if (g->rows < 10 || g->rows > 60) g->rows = 25;
    g->stride = vga && K(0x13) ? c[0x13] * 2 : g->cols;
    if (g->stride < g->cols) g->stride = g->cols;
    g->start = K(0x0C) && K(0x0D) ? (c[0x0C] << 8 | c[0x0D]) & 0x1FFF : 0;
    g->cursor = K(0x0E) && K(0x0F) ? ((c[0x0E] << 8 | c[0x0F]) & 0x3FFF) - g->start : -1;
    if (K(0x0A) && (c[0x0A] & 0x20)) g->cursor = -1;
    if (g->cursor < 0 || g->cursor >= g->stride * g->rows) g->cursor = -1;
    g->cursor_top = K(0x0A) ? c[0x0A] & 0x1F : g->cell_lines - 2;
    g->cursor_bottom = K(0x0B) ? c[0x0B] & 0x1F : g->cell_lines - 1;
    g->graphics = (r->known >> AOP_SCR_K_GC6) & 1u ? r->gc6 & 1 : 0;
#undef K
}
