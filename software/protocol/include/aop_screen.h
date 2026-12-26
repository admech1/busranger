/* Screen mirror (R9): copy of the PC's text video memory, built from the writes the ISA card sees. Used by the card (collects
 * and sends changes), the app (applies them) and the simulator. Offsets are bytes from the window start (B8000 / B0000):
 * even = character, odd = colour. A 16-bit video card gets both in one write and the Rev 2.17 card sees only the even byte. */
#ifndef AOP_SCREEN_H
#define AOP_SCREEN_H
#include "atxovp_proto.h"
#ifdef __cplusplus
extern "C" {
#endif

#define AOP_SCR_BYTES 16384u
typedef struct {
    uint8_t  mem[AOP_SCR_BYTES];
    uint8_t  known[AOP_SCR_BYTES / 8u];     /* byte has been written since the last clear */
    uint8_t  dirty[AOP_SCR_BYTES / 32u];    /* one bit per 4-byte group: not sent yet */
    uint32_t ndirty;
    uint16_t pos;                           /* next group to look at, so that every part of the screen gets its turn */
} aop_screen_t;

void aop_scr_clear(aop_screen_t *s);
int  aop_scr_known(const aop_screen_t *s, uint32_t off);
int  aop_scr_put(aop_screen_t *s, uint32_t off, uint8_t v);      /* 1 = new or changed */
void aop_scr_all(aop_screen_t *s);                               /* send everything known again */
/* Next SCREEN_DATA payload (max >= header + one group); takes the groups off the list. 0 = nothing to send. */
size_t aop_scr_take(aop_screen_t *s, uint8_t window, uint8_t *out, size_t max);
int  aop_scr_apply(aop_screen_t *s, const uint8_t *p, size_t len);   /* app side: bytes changed, -1 = bad frame */

typedef struct { int cols, rows, stride, start, cursor, cursor_top, cursor_bottom, cell_lines, graphics; } aop_scr_geom_t;
/* Text layout from the CRT controller registers (VGA, EGA or CGA / mono 6845); 80 x 25 for what is not known.
 * start / cursor are in characters; cursor = -1 when it is off, not known or outside the page. */
void aop_scr_geom(const aop_screen_regs_t *r, aop_scr_geom_t *g);

#ifdef __cplusplus
}
#endif
#endif
