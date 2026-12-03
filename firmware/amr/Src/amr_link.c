/**
 * @file    amr_link.c
 * @brief   AMR message handling, heartbeat watchdog, telemetry.
 */
#include "amr_link.h"
#include "tcp_server.h"
#include "ethernetif.h"
#include "amr_config.h"
#include "amr_power.h"

#include <string.h>
#include "stm32h7xx_hal.h"

typedef struct {
    amr_parser_t parser;
    float        v_cmd, w_cmd;
    uint8_t      estop;
    uint8_t      comm_timeout;
    uint8_t      tx_seq;
    uint32_t     last_rx_ms;
    uint32_t     tx_drops;
    uint16_t     telem_period_ms;
    uint32_t     telem_last_ms;
} amr_link_t;

static amr_link_t s;

/* ---------------- weak default hooks ---------------- */
__weak void amr_on_cmd_vel(float v, float w) { (void)v; (void)w; }
__weak void amr_on_estop(uint8_t engaged)    { (void)engaged; }
__weak void amr_on_comm_timeout(void)        { }
__weak void amr_on_client(uint8_t connected) { (void)connected; }

/* ---------------- helpers ---------------- */
int amr_link_send(uint8_t msg_id, const void *payload, uint16_t len)
{
    uint8_t frame[AMR_MAX_FRAME];
    size_t n = amr_frame_build(frame, sizeof(frame), msg_id, s.tx_seq, payload, len);
    if (n == 0u) return -10;
    int r = tcp_server_send(frame, (uint16_t)n);
    if (r == 0) s.tx_seq++;
    else if (r == -2 || r == -3) s.tx_drops++;
    return r;
}

static void send_ack(uint8_t id, uint8_t status)
{
    uint8_t pl[2] = { id, status };
    (void)amr_link_send(status == AMR_OK ? AMR_MSG_ACK : AMR_MSG_NACK, pl, sizeof(pl));
}

static void stop_motion(void)
{
    s.v_cmd = 0.0f;
    s.w_cmd = 0.0f;
    amr_on_cmd_vel(0.0f, 0.0f);
}

void amr_link_get_status(amr_status_t *st)
{
    memset(st, 0, sizeof(*st));
    st->uptime_ms    = HAL_GetTick();
    st->rx_frames    = s.parser.frames_ok;
    st->crc_errors   = s.parser.crc_errors;
    st->tx_drops     = s.tx_drops;
    st->v_cmd        = s.v_cmd;
    st->w_cmd        = s.w_cmd;
    st->estop        = s.estop;
    st->comm_timeout = s.comm_timeout;
    st->link         = (uint8_t)ethernetif_phy_state();
    st->proto_ver    = AMR_PROTO_VERSION;

    amr_power_t p;
    amr_power_get(&p);
    st->vdda_v       = p.vdda_v;
    st->v3v3_v       = p.v3v3_v;
    st->vext_v       = p.vext_v;
    st->mcu_temp_c   = p.mcu_temp_c;
    st->power_flags  = p.flags;
}

static int finite_f(float x) { return (x == x) && (x - x == 0.0f); }   /* not NaN/Inf */

/* ---------------- frame dispatcher ---------------- */
static void on_frame(void *ctx, uint8_t id, uint8_t seq, const uint8_t *pl, uint16_t len)
{
    (void)ctx; (void)seq;

    s.last_rx_ms = HAL_GetTick();
    s.comm_timeout = 0;

    switch (id) {
    case AMR_MSG_PING:
        (void)amr_link_send(AMR_MSG_PONG, pl, len);
        break;

    case AMR_MSG_CMD_VEL: {
        float v, w;
        if (len != 8u) { send_ack(id, AMR_ERR_LEN); break; }
        if (s.estop)   { send_ack(id, AMR_ERR_ESTOP_ACTIVE); break; }
        memcpy(&v, &pl[0], 4);
        memcpy(&w, &pl[4], 4);
        if (!finite_f(v) || !finite_f(w) ||
            v > AMR_MAX_LIN_VEL || v < -AMR_MAX_LIN_VEL ||
            w > AMR_MAX_ANG_VEL || w < -AMR_MAX_ANG_VEL) {
            send_ack(id, AMR_ERR_RANGE);
            break;
        }
        s.v_cmd = v;
        s.w_cmd = w;
        amr_on_cmd_vel(v, w);
        send_ack(id, AMR_OK);
        break;
    }

    case AMR_MSG_ESTOP:
        if (len != 1u) { send_ack(id, AMR_ERR_LEN); break; }
        s.estop = pl[0] ? 1u : 0u;
        if (s.estop) stop_motion();
        amr_on_estop(s.estop);
        send_ack(id, AMR_OK);
        break;

    case AMR_MSG_GET_STATUS: {
        amr_status_t st;
        amr_link_get_status(&st);
        (void)amr_link_send(AMR_MSG_STATUS, &st, sizeof(st));
        break;
    }

    case AMR_MSG_SET_TELEMETRY: {
        uint16_t per;
        if (len != 2u) { send_ack(id, AMR_ERR_LEN); break; }
        per = (uint16_t)(pl[0] | (pl[1] << 8));
        if (per != 0u && per < AMR_MIN_TELEMETRY_PERIOD_MS) per = AMR_MIN_TELEMETRY_PERIOD_MS;
        s.telem_period_ms = per;
        s.telem_last_ms   = HAL_GetTick();
        send_ack(id, AMR_OK);
        break;
    }

    default:
        send_ack(id, AMR_ERR_UNKNOWN_MSG);
        break;
    }
}

/* ---------------- tcp_server callbacks ---------------- */
static void on_connect(uint32_t ip_be, uint16_t port)
{
    (void)ip_be; (void)port;
    amr_parser_reset(&s.parser);
    s.last_rx_ms      = HAL_GetTick();
    s.comm_timeout    = 0;
    s.telem_period_ms = 0;
    amr_on_client(1);
}

static void on_data(const uint8_t *d, uint16_t n)
{
    amr_parser_feed(&s.parser, d, n);
}

static void on_disconnect(void)
{
    s.telem_period_ms = 0;
    stop_motion();                 /* no PC = no motion */
    amr_on_client(0);
}

/* ---------------- public ---------------- */
int amr_link_init(void)
{
    memset(&s, 0, sizeof(s));
    amr_parser_init(&s.parser, on_frame, NULL);

    static const tcp_server_handlers_t h = { on_connect, on_data, on_disconnect };
    return tcp_server_start(AMR_TCP_PORT, &h);
}

void amr_link_process(uint32_t now)
{
    if (!tcp_server_is_connected()) return;

#if AMR_CMD_TIMEOUT_MS > 0
    if (!s.comm_timeout && (now - s.last_rx_ms) > AMR_CMD_TIMEOUT_MS) {
        s.comm_timeout = 1;
        stop_motion();
        amr_on_comm_timeout();
    }
#endif

    if (s.telem_period_ms && (now - s.telem_last_ms) >= s.telem_period_ms) {
        s.telem_last_ms = now;
        amr_status_t st;
        amr_link_get_status(&st);
        (void)amr_link_send(AMR_MSG_TELEMETRY, &st, sizeof(st));
    }
}
