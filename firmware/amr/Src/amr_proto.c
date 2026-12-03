/**
 * @file    amr_proto.c
 * @brief   AMR framing: CRC16, frame builder, byte-stream parser (resyncs on garbage).
 */
#include "amr_proto.h"
#include <string.h>

enum { ST_SOF0 = 0, ST_SOF1, ST_ID, ST_SEQ, ST_LEN0, ST_LEN1, ST_PAYLOAD, ST_CRC0, ST_CRC1 };

uint16_t amr_crc16(uint16_t crc, const uint8_t *data, size_t n)
{
    while (n--) {
        crc ^= (uint16_t)(*data++) << 8;
        for (int i = 0; i < 8; i++) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

void amr_parser_init(amr_parser_t *p, amr_frame_cb cb, void *ctx)
{
    memset(p, 0, sizeof(*p));
    p->cb  = cb;
    p->ctx = ctx;
}

void amr_parser_reset(amr_parser_t *p)
{
    p->state = ST_SOF0;
    p->idx   = 0;
}

void amr_parser_feed(amr_parser_t *p, const uint8_t *data, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        uint8_t b = data[i];
        switch (p->state) {
        case ST_SOF0:
            if (b == AMR_SOF0) p->state = ST_SOF1;
            break;
        case ST_SOF1:
            if (b == AMR_SOF1)      p->state = ST_ID;
            else if (b != AMR_SOF0) p->state = ST_SOF0;   /* 0xAA 0xAA 0x55 still syncs */
            break;
        case ST_ID:   p->msg_id = b; p->state = ST_SEQ;  break;
        case ST_SEQ:  p->seq    = b; p->state = ST_LEN0; break;
        case ST_LEN0: p->len    = b; p->state = ST_LEN1; break;
        case ST_LEN1:
            p->len |= (uint16_t)b << 8;
            p->idx  = 0;
            if (p->len > AMR_MAX_PAYLOAD) { p->len_errors++; p->state = ST_SOF0; }
            else p->state = (p->len == 0u) ? ST_CRC0 : ST_PAYLOAD;
            break;
        case ST_PAYLOAD:
            p->buf[p->idx++] = b;
            if (p->idx >= p->len) p->state = ST_CRC0;
            break;
        case ST_CRC0: p->crc_rx = b; p->state = ST_CRC1; break;
        case ST_CRC1: {
            p->crc_rx |= (uint16_t)b << 8;
            uint8_t hdr[4] = { p->msg_id, p->seq, (uint8_t)(p->len & 0xFFu), (uint8_t)(p->len >> 8) };
            uint16_t crc = amr_crc16(0xFFFFu, hdr, sizeof(hdr));
            crc = amr_crc16(crc, p->buf, p->len);
            if (crc == p->crc_rx) {
                p->frames_ok++;
                if (p->cb) p->cb(p->ctx, p->msg_id, p->seq, p->buf, p->len);
            } else {
                p->crc_errors++;
            }
            p->state = ST_SOF0;
            break;
        }
        default:
            p->state = ST_SOF0;
            break;
        }
    }
}

size_t amr_frame_build(uint8_t *out, size_t out_size, uint8_t msg_id, uint8_t seq,
                       const void *payload, uint16_t len)
{
    size_t total = AMR_HDR_LEN + (size_t)len + AMR_CRC_LEN;
    if (len > AMR_MAX_PAYLOAD || out_size < total) return 0;

    out[0] = AMR_SOF0;
    out[1] = AMR_SOF1;
    out[2] = msg_id;
    out[3] = seq;
    out[4] = (uint8_t)(len & 0xFFu);
    out[5] = (uint8_t)(len >> 8);
    if (len) memcpy(&out[AMR_HDR_LEN], payload, len);

    uint16_t crc = amr_crc16(0xFFFFu, &out[2], 4u + (size_t)len);
    out[AMR_HDR_LEN + len]      = (uint8_t)(crc & 0xFFu);
    out[AMR_HDR_LEN + len + 1u] = (uint8_t)(crc >> 8);
    return total;
}
