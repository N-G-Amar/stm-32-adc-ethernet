/**
 * @file    amr_link.h
 * @brief   AMR command/telemetry layer on top of tcp_server + amr_proto.
 *
 * Override the weak hooks below in your motor-control code (or forward them
 * to the CM4 through shared memory + HSEM).
 */
#ifndef AMR_LINK_H
#define AMR_LINK_H

#include <stdint.h>
#include "amr_proto.h"

/* Accepted command limits (out-of-range CMD_VEL -> NACK AMR_ERR_RANGE) */
#ifndef AMR_MAX_LIN_VEL
#define AMR_MAX_LIN_VEL   2.0f    /* m/s   */
#endif
#ifndef AMR_MAX_ANG_VEL
#define AMR_MAX_ANG_VEL   4.0f    /* rad/s */
#endif
#define AMR_MIN_TELEMETRY_PERIOD_MS  10u

/** Start TCP server on AMR_TCP_PORT. Call once after lwIP/netif init. */
int  amr_link_init(void);

/** Heartbeat watchdog + periodic telemetry. Call from the main loop. */
void amr_link_process(uint32_t now_ms);

/** Snapshot of the current status (same content as STATUS frames). */
void amr_link_get_status(amr_status_t *st);

/** Push any message to the PC. Returns 0 if queued. */
int  amr_link_send(uint8_t msg_id, const void *payload, uint16_t len);

/* ---- Weak hooks: override in your application ---- */
void amr_on_cmd_vel(float v_mps, float w_radps);   /* new velocity setpoint       */
void amr_on_estop(uint8_t engaged);                /* e-stop engaged / released   */
void amr_on_comm_timeout(void);                    /* heartbeat lost -> STOP!     */
void amr_on_client(uint8_t connected);             /* PC connected / disconnected */

#endif /* AMR_LINK_H */
