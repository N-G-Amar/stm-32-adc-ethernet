/**
 * @file    tcp_server.c
 * @brief   Single-client lwIP raw-API TCP server (NO_SYS, main-loop context only).
 */
#include "tcp_server.h"
#include "amr_config.h"

#include "lwip/tcp.h"
#include "lwip/ip_addr.h"

static struct tcp_pcb       *s_listen;
static struct tcp_pcb       *s_client;
static tcp_server_handlers_t s_h;
static uint8_t               s_in_recv;
static uint8_t               s_kick_pending;

static void detach(struct tcp_pcb *pcb)
{
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_sent(pcb, NULL);
    tcp_err(pcb, NULL);
    tcp_poll(pcb, NULL, 0);
}

static void notify_disconnect(void)
{
    s_client = NULL;
    s_kick_pending = 0;
    if (s_h.on_disconnect) s_h.on_disconnect();
}

/* Graceful close; falls back to abort. Returns ERR_ABRT if the pcb was aborted. */
static err_t close_client(struct tcp_pcb *pcb)
{
    detach(pcb);
    notify_disconnect();
    if (tcp_close(pcb) != ERR_OK) {
        tcp_abort(pcb);
        return ERR_ABRT;
    }
    return ERR_OK;
}

static void srv_err(void *arg, err_t err)
{
    (void)arg; (void)err;
    /* pcb is already freed by lwIP here — just forget it */
    notify_disconnect();
}

static err_t srv_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    (void)arg;

    if (p == NULL) {                      /* PC closed the connection */
        return close_client(pcb);
    }
    if (err != ERR_OK) {
        pbuf_free(p);
        return err;
    }

    s_in_recv = 1;
    for (struct pbuf *q = p; q != NULL; q = q->next) {
        if (s_h.on_data) s_h.on_data((const uint8_t *)q->payload, q->len);
    }
    s_in_recv = 0;

    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);

    if (s_kick_pending) {
        detach(pcb);
        notify_disconnect();
        tcp_abort(pcb);
        return ERR_ABRT;
    }
    return ERR_OK;
}

static err_t srv_poll(void *arg, struct tcp_pcb *pcb)
{
    (void)arg;
    tcp_output(pcb);                      /* flush anything left over */
    return ERR_OK;
}

static err_t srv_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    (void)arg;
    if (err != ERR_OK || newpcb == NULL) return ERR_VAL;

    if (s_client != NULL) {               /* newest PC wins */
        struct tcp_pcb *old = s_client;
        detach(old);
        notify_disconnect();
        tcp_abort(old);
    }

    s_client = newpcb;
    tcp_setprio(newpcb, TCP_PRIO_MAX);
    tcp_arg(newpcb, NULL);
    tcp_recv(newpcb, srv_recv);
    tcp_err(newpcb, srv_err);
    tcp_poll(newpcb, srv_poll, 2);        /* every ~1 s */

    tcp_nagle_disable(newpcb);            /* small control frames: send immediately */

    ip_set_option(newpcb, SOF_KEEPALIVE);
    newpcb->keep_idle  = AMR_KEEPALIVE_IDLE_MS;
    newpcb->keep_intvl = AMR_KEEPALIVE_INTVL_MS;
    newpcb->keep_cnt   = AMR_KEEPALIVE_CNT;

    if (s_h.on_connect) {
        s_h.on_connect(ip4_addr_get_u32(ip_2_ip4(&newpcb->remote_ip)), newpcb->remote_port);
    }
    return ERR_OK;
}

int tcp_server_start(uint16_t port, const tcp_server_handlers_t *h)
{
    if (h) s_h = *h;

    struct tcp_pcb *pcb = tcp_new_ip_type(IPADDR_TYPE_V4);
    if (pcb == NULL) return -1;

    ip_set_option(pcb, SOF_REUSEADDR);
    if (tcp_bind(pcb, IP4_ADDR_ANY, port) != ERR_OK) {
        tcp_close(pcb);
        return -2;
    }

    s_listen = tcp_listen_with_backlog(pcb, 1);
    if (s_listen == NULL) {
        tcp_close(pcb);
        return -3;
    }
    tcp_accept(s_listen, srv_accept);
    return 0;
}

int tcp_server_send(const uint8_t *data, uint16_t len)
{
    if (s_client == NULL) return -1;
    if (tcp_sndbuf(s_client) < len || tcp_sndqueuelen(s_client) >= (TCP_SND_QUEUELEN - 1)) return -2;

    if (tcp_write(s_client, data, len, TCP_WRITE_FLAG_COPY) != ERR_OK) return -3;
    /* Inside the recv callback lwIP sends right after we return; elsewhere push now. */
    if (!s_in_recv) tcp_output(s_client);
    return 0;
}

int tcp_server_is_connected(void)
{
    return s_client != NULL;
}

void tcp_server_kick(void)
{
    if (s_client == NULL) return;
    if (s_in_recv) {                      /* can't abort from inside on_data: defer */
        s_kick_pending = 1;
        return;
    }
    struct tcp_pcb *pcb = s_client;
    detach(pcb);
    notify_disconnect();
    tcp_abort(pcb);
}
