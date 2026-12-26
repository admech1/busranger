/* Host unit test for the protocol library: gcc -I../include ../src/atxovp_proto.c test_proto.c */
#include "atxovp_proto.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int got_frames;
static uint8_t last_payload[AOP_MAX_PAYLOAD];
static aop_hdr_t last_hdr;

static void on_frame(void *ctx, const aop_hdr_t *h, const uint8_t *p)
{
    (void)ctx;
    got_frames++;
    last_hdr = *h;
    memcpy(last_payload, p, h->len);
}

int main(void)
{
    /* CRC-16/CCITT-FALSE check value */
    CHECK(aop_crc16((const uint8_t *)"123456789", 9, 0xFFFF) == 0x29B1);
    CHECK(aop_crc32((const uint8_t *)"123456789", 9, 0) == 0xCBF43926u);
    CHECK(aop_crc32((const uint8_t *)"56789", 5, aop_crc32((const uint8_t *)"1234", 4, 0)) == 0xCBF43926u);

    /* COBS round trip over awkward lengths and zero patterns */
    static uint8_t in[AOP_MAX_RAW], enc[AOP_MAX_WIRE], dec[AOP_MAX_WIRE];
    srand(1);
    for (int t = 0; t < 2000; t++) {
        size_t len = (size_t)(rand() % (int)AOP_MAX_RAW);
        for (size_t i = 0; i < len; i++)
            in[i] = (t % 3 == 0) ? 0 : (uint8_t)(rand() % ((t % 2) ? 256 : 3));
        size_t e = aop_cobs_encode(in, len, enc);
        CHECK(memchr(enc, 0, e) == NULL);
        CHECK(e <= len + len / 254 + 1);
        size_t d = aop_cobs_decode(enc, e, dec);
        CHECK(d == len && memcmp(in, dec, len) == 0);
    }

    /* Frame build -> streaming receive, byte at a time, with garbage in between */
    aop_rx_t rx;
    aop_rx_init(&rx, on_frame, NULL);
    aop_post_code_t pc = { .ts_us = 123456789012ull, .port = 0x80, .value = 0x2A, .flags = 0 };
    static uint8_t wire[AOP_MAX_WIRE];
    size_t n = aop_frame_build(wire, AOP_F_ACK_REQ, AOP_NODE_ISA, AOP_NODE_HOST, 7, AOP_POST_CODE, &pc, sizeof pc);
    CHECK(n > 0 && wire[n - 1] == 0);
    const uint8_t junk[] = { 0x11, 0x22, 0x00 };
    aop_rx_feed(&rx, junk, sizeof junk);
    for (size_t i = 0; i < n; i++)
        aop_rx_feed(&rx, &wire[i], 1);
    CHECK(got_frames == 1);
    CHECK(last_hdr.type == AOP_POST_CODE && last_hdr.src == AOP_NODE_ISA && last_hdr.seq == 7);
    CHECK((last_hdr.ver_flags & 0x0F) == AOP_F_ACK_REQ);
    CHECK(last_hdr.len == sizeof pc && memcmp(last_payload, &pc, sizeof pc) == 0);

    /* Corrupt one byte -> CRC or length reject, no callback */
    wire[5] ^= 0x40;
    aop_rx_feed(&rx, wire, n);
    CHECK(got_frames == 1);
    CHECK(rx.frames_bad_crc + rx.frames_bad_len >= 2);

    /* Max-size payload */
    static uint8_t big[AOP_MAX_PAYLOAD];
    for (size_t i = 0; i < sizeof big; i++)
        big[i] = (uint8_t)i;
    n = aop_frame_build(wire, 0, AOP_NODE_SENSE, AOP_NODE_HOST, 1, AOP_SNAPSHOT_DATA, big, sizeof big);
    CHECK(n > 0 && n <= AOP_MAX_WIRE);
    aop_rx_feed(&rx, wire, n);
    CHECK(got_frames == 2 && memcmp(last_payload, big, sizeof big) == 0);
    CHECK(aop_frame_build(wire, 0, 0, 0, 0, 0, big, AOP_MAX_PAYLOAD + 1) == 0);

    printf(fails ? "%d FAILED\n" : "all protocol tests passed\n", fails);
    return fails ? 1 : 0;
}
