/**
 * @file    amr_proto.h
 * @brief   AMR PC <-> STM32 framing over TCP. Portable C (no HAL / lwIP deps).
 *
 * TCP is a byte stream: one recv() can hold half a frame or three frames.
 * This framing makes message boundaries explicit and detects corruption.
 *
 *  +------+------+--------+-----+---------+-----------+-----------+
 *  | 0xAA | 0x55 | MSG_ID | SEQ | LEN(LE) |  PAYLOAD  | CRC16(LE) |
 *  |  1   |  1   |   1    |  1  |    2    |  LEN B    |     2     |
 *  +------+------+--------+-----+---------+-----------+-----------+
 *  CRC16-CCITT-FALSE (poly 0x1021, init 0xFFFF) over MSG_ID..end of PAYLOAD.
 *  All multi-byte fields little-endian; floats are IEEE-754 float32 LE.
 */
#ifndef AMR_PROTO_H
#define AMR_PROTO_H

#include <stdint.h>
#include <stddef.h>

#define AMR_SOF0            0xAAu
#define AMR_SOF1            0x55u
#define AMR_HDR_LEN         6u      /* SOF0 SOF1 ID SEQ LENL LENH */
#define AMR_CRC_LEN         2u
#define AMR_MAX_PAYLOAD     256u
#define AMR_MAX_FRAME       (AMR_HDR_LEN + AMR_MAX_PAYLOAD + AMR_CRC_LEN)

/* ---- Message IDs: PC -> STM32 ---- */
#define AMR_MSG_PING            0x01u   /* any payload, echoed back in PONG          */
#define AMR_MSG_CMD_VEL         0x10u   /* float v [m/s], float w [rad/s]             */
#define AMR_MSG_ESTOP           0x11u   /* u8 1=engage, 0=release                     */
#define AMR_MSG_GET_STATUS      0x20u   /* no payload                                 */
#define AMR_MSG_SET_TELEMETRY   0x21u   /* u16 period_ms (0 = off)                    */

/* ---- Message IDs: STM32 -> PC ---- */
#define AMR_MSG_PONG            0x81u
#define AMR_MSG_ACK             0x90u   /* u8 acked_msg_id, u8 status (0 = OK)        */
#define AMR_MSG_STATUS          0xA0u   /* amr_status_t                               */
#define AMR_MSG_TELEMETRY       0xB0u   /* amr_status_t, pushed periodically          */
#define AMR_MSG_NACK            0xFFu   /* u8 bad_msg_id, u8 error code               */

/* ACK/NACK status codes */
#define AMR_OK                  0u
#define AMR_ERR_LEN             1u
#define AMR_ERR_UNKNOWN_MSG     2u
#define AMR_ERR_ESTOP_ACTIVE    3u
#define AMR_ERR_RANGE           4u

/* STATUS / TELEMETRY payload (packed, 48 bytes, protocol v2)
 * v1 (28 B) ended at `proto_ver` (then called `reserved`, always 0).
 * v2 appends the power block. Clients can tell them apart by payload length
 * or by proto_ver.                                                        */
#define AMR_PROTO_VERSION       2u

/* power_flags bits */
#define AMR_PWR_VALID           0x01u   /* power block holds a real measurement      */
#define AMR_PWR_EXT_SATURATED   0x02u   /* A1 input at/over full scale: VEXT >= shown */
#define AMR_PWR_LOW             0x04u   /* VEXT below AMR_VEXT_LOW_V                  */
#define AMR_PWR_ADC_FAULT       0x08u   /* a conversion failed or timed out           */

#pragma pack(push, 1)
typedef struct {
    uint32_t uptime_ms;
    uint32_t rx_frames;       /* valid frames received this session */
    uint32_t crc_errors;
    uint32_t tx_drops;        /* frames we couldn't queue (TCP buffer full) */
    float    v_cmd;           /* last accepted linear velocity  [m/s]   */
    float    w_cmd;           /* last accepted angular velocity [rad/s] */
    uint8_t  estop;           /* 1 = e-stop engaged                     */
    uint8_t  comm_timeout;    /* 1 = heartbeat timeout tripped          */
    uint8_t  link;            /* lan8742_link_t                         */
    uint8_t  proto_ver;       /* AMR_PROTO_VERSION (v1 sent 0 here)     */
    /* ---- v2: power monitor ---- */
    float    vdda_v;          /* ADC reference / analog supply [V]      */
    float    v3v3_v;          /* +3V3 rail [V]                          */
    float    vext_v;          /* rail on Arduino A1 via divider [V]     */
    float    mcu_temp_c;      /* die temperature [degC]                 */
    uint8_t  power_flags;     /* AMR_PWR_* bits                         */
    uint8_t  pad[3];
} amr_status_t;

#pragma pack(pop)

/* Wire-format guard: the PC client decodes exactly this layout. */
typedef char amr_status_size_check[(sizeof(amr_status_t) == 48u) ? 1 : -1];

/* ---- Stream parser ---- */
typedef void (*amr_frame_cb)(void *ctx, uint8_t msg_id, uint8_t seq,
                             const uint8_t *payload, uint16_t len);

typedef struct {
    uint8_t      state;
    uint8_t      msg_id;
    uint8_t      seq;
    uint16_t     len;
    uint16_t     idx;
    uint16_t     crc_rx;
    uint8_t      buf[AMR_MAX_PAYLOAD];
    uint32_t     frames_ok;
    uint32_t     crc_errors;
    uint32_t     len_errors;
    amr_frame_cb cb;
    void        *ctx;
} amr_parser_t;

void     amr_parser_init(amr_parser_t *p, amr_frame_cb cb, void *ctx);
void     amr_parser_reset(amr_parser_t *p);
void     amr_parser_feed(amr_parser_t *p, const uint8_t *data, size_t n);

/** Build a frame into out[]. Returns frame length, 0 if it doesn't fit. */
size_t   amr_frame_build(uint8_t *out, size_t out_size, uint8_t msg_id, uint8_t seq,
                         const void *payload, uint16_t len);

uint16_t amr_crc16(uint16_t crc, const uint8_t *data, size_t n);

#endif /* AMR_PROTO_H */
