/**
 * @file    tcp_server.h
 * @brief   Single-client TCP server on lwIP raw API (STM32 = server, PC = client).
 *
 * One PC at a time. If a new PC connects while one is active, the old
 * connection is aborted and the new one wins (handy when the PC app
 * crashes and reconnects before the old socket times out).
 */
#ifndef TCP_SERVER_H
#define TCP_SERVER_H

#include <stdint.h>

typedef struct {
    void (*on_connect)(uint32_t remote_ip_be, uint16_t remote_port);
    void (*on_data)(const uint8_t *data, uint16_t len);   /* may be called per pbuf segment */
    void (*on_disconnect)(void);
} tcp_server_handlers_t;

/** Create the listening socket. Returns 0 on success. */
int  tcp_server_start(uint16_t port, const tcp_server_handlers_t *h);

/** Queue bytes to the PC (copied). Non-blocking.
 *  Returns 0 ok, -1 no client, -2 TCP send buffer full, -3 lwIP error. */
int  tcp_server_send(const uint8_t *data, uint16_t len);

int  tcp_server_is_connected(void);

/** Drop the current client (e.g. protocol violation). */
void tcp_server_kick(void);

#endif /* TCP_SERVER_H */
