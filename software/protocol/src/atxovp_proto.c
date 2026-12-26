/* ATX OVP wire protocol v1 - framing, COBS, CRC. See protocol/PROTOCOL.md. */
#include "atxovp_proto.h"
#include <string.h>

uint16_t aop_crc16(const uint8_t *data, size_t len, uint16_t crc)
{
    while (len--) {
        crc ^= (uint16_t)(*data++) << 8;
        for (int i = 0; i < 8; i++)
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
    }
    return crc;
}

uint32_t aop_crc32(const uint8_t *data, size_t len, uint32_t crc)
{
    crc = ~crc;
    while (len--) {
        crc ^= *data++;
        for (int i = 0; i < 8; i++) crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}

size_t aop_cobs_encode(const uint8_t *in, size_t len, uint8_t *out)
{
    size_t o = 1, code_pos = 0;
    uint8_t code = 1;
    for (size_t i = 0; i < len; i++) {
        if (in[i] == 0) {
            out[code_pos] = code;
            code_pos = o++;
            code = 1;
        } else {
            out[o++] = in[i];
            if (++code == 0xFF) {
                out[code_pos] = code;
                code_pos = o++;
                code = 1;
            }
        }
    }
    out[code_pos] = code;
    return o;
}

size_t aop_cobs_decode(const uint8_t *in, size_t len, uint8_t *out)
{
    size_t i = 0, o = 0;
    while (i < len) {
        uint8_t code = in[i++];
        if (code == 0)
            return 0;
        for (uint8_t k = 1; k < code; k++) {
            if (i >= len)
                return 0;
            uint8_t b = in[i++];
            if (b == 0)
                return 0;
            out[o++] = b;
        }
        if (code != 0xFF && i < len)
            out[o++] = 0;
    }
    return o;
}

size_t aop_frame_build(uint8_t *out, uint8_t flags, uint8_t src, uint8_t dst, uint8_t seq,
                       uint16_t type, const void *payload, uint16_t len)
{
    if (len > AOP_MAX_PAYLOAD)
        return 0;
    uint8_t raw[AOP_MAX_RAW];
    raw[0] = (uint8_t)((AOP_VERSION << 4) | (flags & 0x0Fu));
    raw[1] = src;
    raw[2] = dst;
    raw[3] = seq;
    raw[4] = (uint8_t)type;
    raw[5] = (uint8_t)(type >> 8);
    raw[6] = (uint8_t)len;
    raw[7] = (uint8_t)(len >> 8);
    if (len)
        memcpy(raw + AOP_HDR_LEN, payload, len);
    uint16_t crc = aop_crc16(raw, AOP_HDR_LEN + len, 0xFFFFu);
    raw[AOP_HDR_LEN + len]     = (uint8_t)crc;
    raw[AOP_HDR_LEN + len + 1] = (uint8_t)(crc >> 8);
    size_t n = aop_cobs_encode(raw, AOP_HDR_LEN + len + AOP_CRC_LEN, out);
    out[n++] = 0;
    return n;
}

void aop_rx_init(aop_rx_t *rx, aop_frame_cb cb, void *ctx)
{
    memset(rx, 0, sizeof *rx);
    rx->cb = cb;
    rx->ctx = ctx;
}

static void rx_complete(aop_rx_t *rx)
{
    size_t n = aop_cobs_decode(rx->buf, rx->n, rx->buf);
    if (n < AOP_HDR_LEN + AOP_CRC_LEN) {
        rx->frames_bad_len++;
        return;
    }
    aop_hdr_t hdr;
    memcpy(&hdr, rx->buf, AOP_HDR_LEN);
    if ((hdr.ver_flags >> 4) != AOP_VERSION || (size_t)hdr.len + AOP_HDR_LEN + AOP_CRC_LEN != n) {
        rx->frames_bad_len++;
        return;
    }
    uint16_t crc = aop_crc16(rx->buf, AOP_HDR_LEN + hdr.len, 0xFFFFu);
    uint16_t got = (uint16_t)(rx->buf[n - 2] | (rx->buf[n - 1] << 8));
    if (crc != got) {
        rx->frames_bad_crc++;
        return;
    }
    rx->frames_ok++;
    if (rx->cb)
        rx->cb(rx->ctx, &hdr, rx->buf + AOP_HDR_LEN);
}

void aop_rx_feed(aop_rx_t *rx, const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        if (b == 0) {
            if (rx->overflow)
                rx->frames_overflow++;
            else if (rx->n)
                rx_complete(rx);
            rx->n = 0;
            rx->overflow = 0;
        } else if (rx->n < sizeof rx->buf) {
            rx->buf[rx->n++] = b;
        } else {
            rx->overflow = 1;
        }
    }
}
