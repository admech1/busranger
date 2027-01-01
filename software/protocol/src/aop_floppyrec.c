/* Decoder for recordings of the floppy lines (FLOPPY_REC). The format is described in atxovp_proto.h. */
#include <string.h>
#include "atxovp_proto.h"
int aop_floppyrec_decode(const uint8_t *d, uint32_t bytes, aop_frec_cb cb, void *ctx)
{
    int n = 0;
    uint32_t seq = 0;
    uint64_t at = 0;
    if (bytes % AOP_FREC_BLOCK) return -1;
    for (uint32_t o = 0; o < bytes; o += AOP_FREC_BLOCK) {
        aop_frec_block_t b;
        memcpy(&b, d + o, sizeof b);
        if (b.used > (AOP_FREC_BLOCK - sizeof b) / 2u || (o && (b.seq != seq + 1u || b.t < at))) return -1;
        seq = b.seq;
        const uint8_t *w = d + o + sizeof b;
        uint64_t t = b.t;
        uint16_t l = b.lines;
        cb(ctx, t, l, AOP_FRK_START); n++;
        for (uint32_t i = 0; i < b.used;) {
#define WORD(k) ((uint32_t)w[2u * (k)] | (uint32_t)w[2u * (k) + 1u] << 8)
            const uint32_t a = WORD(i); i++;
            t += a & 0x7FFFu;
            if (!(a & 0x8000u)) { cb(ctx, t, l, l & AOP_FL_WGATE ? AOP_FRK_WDATA : AOP_FRK_RDATA); n++; continue; }
            if (i >= b.used) return -1;
            uint32_t c = WORD(i); i++;
            if (c & 0x8000u) {
                t += (uint64_t)(c & 0x7FFFu) << 15;
                if (i >= b.used) return -1;
                c = WORD(i); i++;
            }
            l = (uint16_t)c;
            cb(ctx, t, l, AOP_FRK_CHANGE); n++;
        }
        at = t;
    }
    return n;
}
