/**
 * @file    net_app.c
 * @brief   lwIP init (NO_SYS), static IP / DHCP, link polling, AMR TCP server.
 */
#include "net_app.h"
#include "amr_config.h"
#include "ethernetif.h"
#include "amr_link.h"

#include "stm32h7xx_hal.h"
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/ip4_addr.h"
#include "lwip/dhcp.h"
#include "netif/ethernet.h"

#include <stdio.h>

static struct netif s_netif;
static uint32_t     s_last_link_poll;

/* lwIP NO_SYS time base */
u32_t sys_now(void)
{
    return HAL_GetTick();
}

static void link_cb(struct netif *nif)
{
    if (netif_is_link_up(nif)) {
        printf("[net] link up (%s)\r\n", lan8742_link_str(ethernetif_phy_state()));
#if NET_USE_DHCP
        dhcp_start(nif);
#endif
    } else {
        printf("[net] link down\r\n");
#if NET_USE_DHCP
        dhcp_release_and_stop(nif);
#endif
    }
}

static void status_cb(struct netif *nif)
{
    if (netif_is_up(nif) && !ip4_addr_isany_val(*netif_ip4_addr(nif))) {
        printf("[net] IP %s  -> TCP server on port %u\r\n",
               ip4addr_ntoa(netif_ip4_addr(nif)), (unsigned)AMR_TCP_PORT);
    }
}

void net_app_init(void)
{
    ip4_addr_t ip, mask, gw;

    lwip_init();

#if NET_USE_DHCP
    ip4_addr_set_zero(&ip);
    ip4_addr_set_zero(&mask);
    ip4_addr_set_zero(&gw);
#else
    IP4_ADDR(&ip,   NET_IP_ADDR0, NET_IP_ADDR1, NET_IP_ADDR2, NET_IP_ADDR3);
    IP4_ADDR(&mask, NET_NETMASK0, NET_NETMASK1, NET_NETMASK2, NET_NETMASK3);
    IP4_ADDR(&gw,   NET_GW_ADDR0, NET_GW_ADDR1, NET_GW_ADDR2, NET_GW_ADDR3);
#endif

    if (netif_add(&s_netif, &ip, &mask, &gw, NULL, ethernetif_init, ethernet_input) == NULL) {
        printf("[net] netif_add failed (was MX_ETH_Init() called?)\r\n");
        return;
    }
    netif_set_default(&s_netif);
    netif_set_link_callback(&s_netif, link_cb);
    netif_set_status_callback(&s_netif, status_cb);
    netif_set_up(&s_netif);

    ethernetif_link_check(&s_netif);      /* start MAC now if cable is already in */
    if (ethernetif_phy_state() == LAN8742_ERR) {
        printf("[net] LAN8742 PHY not answering on MDIO.\r\n"
               "      STM32H747I-DISCO: PC1 must reach ETH_MDC -> SB8 closed, SB21 open (see README)\r\n");
    }
    s_last_link_poll = HAL_GetTick();

    if (amr_link_init() != 0) {
        printf("[net] TCP server start failed\r\n");
    }
}

void net_app_process(void)
{
    uint32_t now = HAL_GetTick();

    ethernetif_input(&s_netif);
    sys_check_timeouts();

    if ((now - s_last_link_poll) >= NET_LINK_POLL_MS) {
        s_last_link_poll = now;
        ethernetif_link_check(&s_netif);
    }

    amr_link_process(now);
}

struct netif *net_app_netif(void)
{
    return &s_netif;
}
