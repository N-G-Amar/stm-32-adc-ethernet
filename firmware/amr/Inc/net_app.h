/**
 * @file    net_app.h
 * @brief   Network bring-up + main-loop service for the AMR link (lwIP, PHY, TCP server).
 *
 * Called by amr_app_init() / amr_app_process(). Don't call these from main.c:
 * use amr_app.h, which also runs the power monitor.
 */
#ifndef NET_APP_H
#define NET_APP_H

#include <stdint.h>
#include "lwip/netif.h"

void           net_app_init(void);
void           net_app_process(void);
struct netif  *net_app_netif(void);

#endif /* NET_APP_H */
