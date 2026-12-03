/**
 * @file    ethernetif.c
 * @brief   lwIP netif driver for STM32H747 ETH + LAN8742 (bare-metal, polled).
 *
 * Targets the reworked HAL ETH driver (STM32CubeH7 >= v1.10.0):
 *   HAL_ETH_ReadData / HAL_ETH_Transmit / Rx-allocate + Rx-link callbacks.
 *
 * Memory rules (H7 specific, enforced here + eth_mpu.c + linker):
 *   - DMA descriptors : .RxDecripSection/.TxDecripSection @ 0x30040000 (CubeMX defines them in main.c)
 *   - RX buffers      : zero-copy pbuf pool in .Rx_PoolSection (D2 SRAM3, non-cacheable)
 *   - TX              : lwIP heap in D2 SRAM2 (non-cacheable). Anything sitting in
 *                       DTCM/ITCM (ETH DMA can't reach it) is copied to the heap first.
 */
#include "stm32h7xx_hal.h"

#include <string.h>

#include "lwip/opt.h"
#include "lwip/mem.h"
#include "lwip/memp.h"
#include "lwip/pbuf.h"
#include "lwip/netif.h"
#include "lwip/etharp.h"
#include "netif/ethernet.h"

#include "ethernetif.h"
#include "amr_config.h"

/* Created by CubeMX (main.c) when ETH is enabled: RMII, MAC addr, descriptors. */
extern ETH_HandleTypeDef heth;

#define IFNAME0 's'
#define IFNAME1 't'

/* ETH DMA cannot access the CM7 tightly-coupled memories */
#define ADDR_IN_DTCM(a)  (((uint32_t)(a) >= 0x20000000UL) && ((uint32_t)(a) < 0x20020000UL))
#define ADDR_IN_ITCM(a)  ((uint32_t)(a) < 0x00010000UL)

/* ------------------------------------------------------------------------- */
/* Zero-copy RX pool                                                         */
/* ------------------------------------------------------------------------- */
typedef struct {
    struct pbuf_custom pbuf_custom;
    uint8_t buff[(ETH_RX_BUFFER_SIZE + 31u) & ~31u] __ALIGNED(32);
} RxBuff_t;

/* Put the pool's backing array into D2 SRAM3 (see linker snippet). The extern
 * declaration with the attribute is picked up by the definition inside the macro. */
__attribute__((section(".Rx_PoolSection"))) extern u8_t memp_memory_RX_POOL_base[];
LWIP_MEMPOOL_DECLARE(RX_POOL, ETH_RX_BUFFER_CNT, sizeof(RxBuff_t), "Zero-copy RX PBUF pool")

typedef enum { RX_ALLOC_OK = 0, RX_ALLOC_ERROR } rx_alloc_status_t;
static volatile rx_alloc_status_t s_rx_alloc_status = RX_ALLOC_OK;

static ETH_TxPacketConfig    s_txcfg;
static lan8742_t             s_phy;
static lan8742_link_t        s_phy_state = LAN8742_LINK_DOWN;
static ethernetif_stats_t    s_stats;

static void pbuf_free_custom(struct pbuf *p);

/* ------------------------------------------------------------------------- */
/* Cache helpers (no-ops on the non-cacheable regions, needed for anything    */
/* else the app hands to tcp_write without COPY, e.g. AXI-SRAM buffers)       */
/* ------------------------------------------------------------------------- */
static inline int dcache_on(void)
{
    return (SCB->CCR & SCB_CCR_DC_Msk) != 0u;
}

static void dcache_clean(const void *addr, uint32_t len)
{
    if (!dcache_on() || len == 0u) return;
    uint32_t start = (uint32_t)addr & ~31u;
    uint32_t end   = ((uint32_t)addr + len + 31u) & ~31u;
    SCB_CleanDCache_by_Addr((uint32_t *)start, (int32_t)(end - start));
}

/* ------------------------------------------------------------------------- */
/* Low level init                                                            */
/* ------------------------------------------------------------------------- */
static err_t low_level_init(struct netif *netif)
{
    if (heth.gState == HAL_ETH_STATE_RESET) {
        /* MX_ETH_Init() was not called (or failed) before netif_add() */
        return ERR_IF;
    }

    netif->hwaddr_len = ETH_HWADDR_LEN;
    memcpy(netif->hwaddr, heth.Init.MACAddr, ETH_HWADDR_LEN);
    netif->mtu   = 1500;
    netif->flags |= NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;

    LWIP_MEMPOOL_INIT(RX_POOL);

    memset(&s_txcfg, 0, sizeof(s_txcfg));
    s_txcfg.Attributes   = ETH_TX_PACKETS_FEATURES_CSUM | ETH_TX_PACKETS_FEATURES_CRCPAD;
    s_txcfg.ChecksumCtrl = ETH_CHECKSUM_IPHDR_PAYLOAD_INSERT_PHDR_CALC;
    s_txcfg.CRCPadCtrl   = ETH_CRC_PAD_INSERT;

    /* PHY: a failure here is not fatal, ethernetif_link_check() keeps retrying */
    (void)lan8742_init(&s_phy, &heth);

    /* MAC is started from ethernetif_link_check() once the PHY reports link */
    return ERR_OK;
}

/* ------------------------------------------------------------------------- */
/* TX                                                                        */
/* ------------------------------------------------------------------------- */
static int pbuf_needs_copy(const struct pbuf *p)
{
    uint32_t n = 0;
    for (const struct pbuf *q = p; q != NULL; q = q->next) {
        if (ADDR_IN_DTCM(q->payload) || ADDR_IN_ITCM(q->payload)) return 1;
        if (++n > ETH_TX_DESC_CNT) return 1;   /* too fragmented for the descriptor ring */
    }
    return 0;
}

static err_t low_level_output(struct netif *netif, struct pbuf *p)
{
    ETH_BufferTypeDef txbuf[ETH_TX_DESC_CNT];
    struct pbuf *send;
    uint32_t i = 0;
    (void)netif;

    if (heth.gState != HAL_ETH_STATE_STARTED) return ERR_IF;

    /* Free descriptors (and their pbufs) of frames that already went out */
    (void)HAL_ETH_ReleaseTxPacket(&heth);

    if (pbuf_needs_copy(p)) {
        send = pbuf_alloc(PBUF_RAW, p->tot_len, PBUF_RAM);   /* lands in D2 heap */
        if (send == NULL) { s_stats.tx_errors++; return ERR_MEM; }
        if (pbuf_copy(send, p) != ERR_OK) { pbuf_free(send); s_stats.tx_errors++; return ERR_MEM; }
        s_stats.tx_copied++;
    } else {
        send = p;
        pbuf_ref(send);   /* lwIP frees p after we return; DMA still needs it */
    }

    memset(txbuf, 0, sizeof(txbuf));
    for (struct pbuf *q = send; q != NULL; q = q->next, i++) {
        txbuf[i].buffer = (uint8_t *)q->payload;
        txbuf[i].len    = q->len;
        if (i > 0u) txbuf[i - 1u].next = &txbuf[i];
        dcache_clean(q->payload, q->len);
    }

    s_txcfg.Length   = send->tot_len;
    s_txcfg.TxBuffer = txbuf;
    s_txcfg.pData    = send;          /* returned in HAL_ETH_TxFreeCallback() */

    heth.ErrorCode = HAL_ETH_ERROR_NONE;
    if (HAL_ETH_Transmit(&heth, &s_txcfg, ETH_TX_TIMEOUT_MS) != HAL_OK) {
        s_stats.tx_errors++;
        /* BUSY/PARAM: descriptor never prepared -> HAL won't free it, we must */
        if (heth.ErrorCode & (HAL_ETH_ERROR_BUSY | HAL_ETH_ERROR_PARAM)) {
            pbuf_free(send);
        }
        /* TIMEOUT: HAL released the descriptor; ReleaseTxPacket frees the pbuf later */
        return ERR_IF;
    }

    (void)HAL_ETH_ReleaseTxPacket(&heth);
    s_stats.tx_frames++;
    return ERR_OK;
}

void HAL_ETH_TxFreeCallback(uint32_t *buff)
{
    pbuf_free((struct pbuf *)buff);
}

/* ------------------------------------------------------------------------- */
/* RX                                                                        */
/* ------------------------------------------------------------------------- */
static void pbuf_free_custom(struct pbuf *p)
{
    struct pbuf_custom *pc = (struct pbuf_custom *)p;
    LWIP_MEMPOOL_FREE(RX_POOL, pc);
    if (s_rx_alloc_status == RX_ALLOC_ERROR) {
        s_rx_alloc_status = RX_ALLOC_OK;   /* a buffer is back, RX can resume */
    }
}

void HAL_ETH_RxAllocateCallback(uint8_t **buff)
{
    struct pbuf_custom *p = LWIP_MEMPOOL_ALLOC(RX_POOL);
    if (p != NULL) {
        *buff = (uint8_t *)p + offsetof(RxBuff_t, buff);
        p->custom_free_function = pbuf_free_custom;
        pbuf_alloced_custom(PBUF_RAW, 0, PBUF_REF, p, *buff, ETH_RX_BUFFER_SIZE);
    } else {
        s_rx_alloc_status = RX_ALLOC_ERROR;
        s_stats.rx_alloc_fail++;
        *buff = NULL;
    }
}

void HAL_ETH_RxLinkCallback(void **pStart, void **pEnd, uint8_t *buff, uint16_t Length)
{
    struct pbuf **ppStart = (struct pbuf **)pStart;
    struct pbuf **ppEnd   = (struct pbuf **)pEnd;
    struct pbuf *p = (struct pbuf *)(buff - offsetof(RxBuff_t, buff));

    p->next    = NULL;
    p->tot_len = 0;
    p->len     = Length;

    if (*ppStart == NULL) *ppStart = p;
    else                  (*ppEnd)->next = p;
    *ppEnd = p;

    /* Update tot_len of every pbuf in the chain */
    for (p = *ppStart; p != NULL; p = p->next) {
        p->tot_len += Length;
    }

    /* Pool is MPU non-cacheable; this is a safety net only (buff is 32-B aligned). */
    if (dcache_on()) {
        SCB_InvalidateDCache_by_Addr((uint32_t *)buff, (int32_t)((Length + 31u) & ~31u));
    }
}

void ethernetif_input(struct netif *netif)
{
    if (heth.gState != HAL_ETH_STATE_STARTED) return;

    (void)HAL_ETH_ReleaseTxPacket(&heth);

    for (uint32_t n = 0; n < 16u; n++) {          /* bounded: keep the main loop alive */
        struct pbuf *p = NULL;
        if (s_rx_alloc_status != RX_ALLOC_OK) break;
        if (HAL_ETH_ReadData(&heth, (void **)&p) != HAL_OK || p == NULL) break;
        s_stats.rx_frames++;
        if (netif->input(p, netif) != ERR_OK) {
            pbuf_free(p);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Link management                                                           */
/* ------------------------------------------------------------------------- */
void ethernetif_link_check(struct netif *netif)
{
    if (!s_phy.ready) {
        if (lan8742_init(&s_phy, &heth) != 0) { s_phy_state = LAN8742_ERR; return; }
    }

    lan8742_link_t st = lan8742_get_link(&s_phy);
    s_phy_state = st;
    int up = (st >= LAN8742_100_FULL);

    if (up && !netif_is_link_up(netif)) {
        ETH_MACConfigTypeDef mac;
        if (HAL_ETH_GetMACConfig(&heth, &mac) != HAL_OK) return;

        mac.Speed      = (st == LAN8742_100_FULL || st == LAN8742_100_HALF) ? ETH_SPEED_100M : ETH_SPEED_10M;
        mac.DuplexMode = (st == LAN8742_100_FULL || st == LAN8742_10_FULL) ? ETH_FULLDUPLEX_MODE
                                                                           : ETH_HALFDUPLEX_MODE;
        if (HAL_ETH_SetMACConfig(&heth, &mac) != HAL_OK) return;
        if (HAL_ETH_Start(&heth) != HAL_OK) return;

        netif_set_link_up(netif);
    } else if (!up && netif_is_link_up(netif)) {
        (void)HAL_ETH_Stop(&heth);
        netif_set_link_down(netif);
    }
}

lan8742_link_t ethernetif_phy_state(void)            { return s_phy_state; }
const ethernetif_stats_t *ethernetif_get_stats(void) { return &s_stats; }

/* ------------------------------------------------------------------------- */
/* netif init                                                                */
/* ------------------------------------------------------------------------- */
err_t ethernetif_init(struct netif *netif)
{
    LWIP_ASSERT("netif != NULL", (netif != NULL));

#if LWIP_NETIF_HOSTNAME
    netif->hostname = "amr-stm32h747";
#endif
    netif->name[0]    = IFNAME0;
    netif->name[1]    = IFNAME1;
    netif->output     = etharp_output;
    netif->linkoutput = low_level_output;

    return low_level_init(netif);
}
