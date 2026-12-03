/**
 * @file    ethernetif.h
 * @brief   lwIP <-> STM32H7 HAL ETH (v2 API) glue, LAN8742 PHY, bare-metal.
 */
#ifndef ETHERNETIF_H
#define ETHERNETIF_H

#include "lwip/err.h"
#include "lwip/netif.h"
#include "lan8742_drv.h"

/** netif init callback for netif_add(). Expects heth already initialised by
 *  CubeMX's MX_ETH_Init(). Finds/reset the PHY, starts the MAC if the cable
 *  is already plugged in. */
err_t ethernetif_init(struct netif *netif);

/** Drain all received frames into lwIP. Call as often as possible from the main loop. */
void  ethernetif_input(struct netif *netif);

/** Poll the PHY; brings the MAC + netif link up/down. Call every ~100 ms. */
void  ethernetif_link_check(struct netif *netif);

/** Last known PHY state (for status/telemetry). */
lan8742_link_t ethernetif_phy_state(void);

/** Driver counters (for debugging). */
typedef struct {
    uint32_t rx_frames;
    uint32_t tx_frames;
    uint32_t tx_errors;
    uint32_t tx_copied;       /* frames that had to be copied out of DTCM/ITCM */
    uint32_t rx_alloc_fail;   /* RX pool exhausted (app not freeing pbufs fast enough) */
} ethernetif_stats_t;

const ethernetif_stats_t *ethernetif_get_stats(void);

#endif /* ETHERNETIF_H */
