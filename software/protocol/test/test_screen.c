/* Screen mirror: card side -> frames -> app side must give the same screen; text layout from real register sets. */
#include "aop_screen.h"
#include <stdio.h>
#include <string.h>
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static aop_screen_t a, b;
static int pump(size_t max, int *frames)   /* send all pending changes, as frames of at most max bytes */
{
    uint8_t o[AOP_MAX_PAYLOAD]; size_t n; int ch = 0;
    while ((n = aop_scr_take(&a, 0, o, max)) != 0) { const int c = aop_scr_apply(&b, o, n); CHECK(c >= 0); CHECK(n <= max); ch += c; ++*frames; }
    return ch;
}
static void set(aop_screen_regs_t *r, int i, int v) { r->crtc[i] = (uint8_t)v; r->known |= 1u << i; }
int main(void)
{
    int f = 0;
    uint8_t o[AOP_MAX_PAYLOAD];
    CHECK(sizeof(aop_screen_cfg_t) == 4 && sizeof(aop_screen_hdr_t) == 4 && sizeof(aop_screen_group_t) == 7 && sizeof(aop_screen_regs_t) == 32);
    CHECK(aop_scr_take(&a, 0, o, sizeof o) == 0);
    for (unsigned i = 0; i < 4000; i += 2) aop_scr_put(&a, i, (uint8_t)(0x20 + i % 90));      /* characters only (16-bit card) */
    CHECK(a.ndirty == 1000);
    CHECK(pump(sizeof o, &f) == 2000 && f == 7);                                               /* 145 groups in 1024 bytes */
    CHECK(!memcmp(a.mem, b.mem, sizeof a.mem) && !memcmp(a.known, b.known, sizeof a.known));
    CHECK(aop_scr_known(&b, 0) && !aop_scr_known(&b, 1) && !aop_scr_known(&b, 4000));
    CHECK(aop_scr_put(&a, 10, a.mem[10]) == 0 && a.ndirty == 0);                               /* same value: nothing to send */
    aop_scr_put(&a, 11, 0x1F); aop_scr_put(&a, 11, 0x2F);
    f = 0; CHECK(pump(sizeof o, &f) == 1 && f == 1 && b.mem[11] == 0x2F);
    CHECK(aop_scr_put(&a, AOP_SCR_BYTES, 1) == 0);
    aop_scr_put(&a, AOP_SCR_BYTES - 1, 0x55); f = 0; CHECK(pump(11, &f) == 1 && b.mem[AOP_SCR_BYTES - 1] == 0x55);
    aop_scr_clear(&b); aop_scr_all(&a); f = 0;                                                 /* app connects later */
    CHECK(pump(60, &f) == 2002 && !memcmp(a.mem, b.mem, sizeof a.mem));
    CHECK(aop_scr_apply(&b, o, 3) == -1);
    o[0] = 0; o[1] = 2; o[2] = o[3] = 0; CHECK(aop_scr_apply(&b, o, 4 + 7) == -1);              /* shorter than its count */
    o[1] = 1; o[4] = 0xFF; o[5] = 0xFF; o[6] = 0xF; CHECK(aop_scr_apply(&b, o, 11) == 0);      /* outside the memory */

    aop_screen_regs_t r; aop_scr_geom_t g;
    memset(&r, 0, sizeof r); aop_scr_geom(&r, &g);
    CHECK(g.cols == 80 && g.rows == 25 && g.stride == 80 && g.start == 0 && g.cursor == -1 && !g.graphics);
    set(&r, 1, 0x4F); set(&r, 7, 0x1F); set(&r, 9, 0x4F); set(&r, 0x12, 0x8F); set(&r, 0x13, 0x28);   /* VGA mode 3 */
    set(&r, 0x0C, 0); set(&r, 0x0D, 0); set(&r, 0x0E, 7); set(&r, 0x0F, 0x80); set(&r, 0x0A, 13); set(&r, 0x0B, 14);
    aop_scr_geom(&r, &g); CHECK(g.cols == 80 && g.rows == 25 && g.stride == 80 && g.cursor == 1920 && g.cell_lines == 16);
    set(&r, 0x0D, 160); aop_scr_geom(&r, &g); CHECK(g.start == 160 && g.cursor == 1760);
    set(&r, 0x0A, 0x20); aop_scr_geom(&r, &g); CHECK(g.cursor == -1);
    set(&r, 9, 0x47); aop_scr_geom(&r, &g); CHECK(g.rows == 50);                                      /* 80 x 50, 8-line font */
    set(&r, 9, 0x4F); set(&r, 1, 0x27); set(&r, 0x13, 0x14); aop_scr_geom(&r, &g); CHECK(g.cols == 40 && g.stride == 40);
    r.gc6 = 5; r.known |= 1u << AOP_SCR_K_GC6; aop_scr_geom(&r, &g); CHECK(g.graphics);
    memset(&r, 0, sizeof r); set(&r, 1, 80); set(&r, 6, 25); set(&r, 9, 7); aop_scr_geom(&r, &g);     /* CGA 6845 */
    CHECK(g.cols == 80 && g.rows == 25 && g.stride == 80 && g.cell_lines == 8);
    printf("screen: %d fail(s)\n", fails);
    return fails != 0;
}
