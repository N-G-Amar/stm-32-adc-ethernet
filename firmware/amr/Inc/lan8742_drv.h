/**
 * @file    lan8742_drv.h
 * @brief   Minimal LAN8742A PHY driver over the STM32H7 HAL MDIO interface.
 *
 * Named lan8742_drv.* so it never clashes with ST's BSP "lan8742.c" if that
 * component happens to be in your project too.
 */
#ifndef LAN8742_DRV_H
#define LAN8742_DRV_H

#include "stm32h7xx_hal.h"
#include <stdint.h>

/* ---- Registers ---- */
#define LAN8742_BCR             0x00u   /* Basic Control            */
#define LAN8742_BSR             0x01u   /* Basic Status             */
#define LAN8742_PHYID1          0x02u
#define LAN8742_PHYID2          0x03u
#define LAN8742_ANAR            0x04u
#define LAN8742_SMR             0x12u   /* Special Modes (PHY addr) */
#define LAN8742_ISFR            0x1Du   /* Interrupt Source Flags   */
#define LAN8742_IMR             0x1Eu   /* Interrupt Mask           */
#define LAN8742_PHYSCSR         0x1Fu   /* Special Control/Status   */

/* ---- Bits ---- */
#define LAN8742_BCR_SOFT_RESET      0x8000u
#define LAN8742_BCR_SPEED_100       0x2000u
#define LAN8742_BCR_AUTONEG_EN      0x1000u
#define LAN8742_BCR_POWER_DOWN      0x0800u
#define LAN8742_BCR_ISOLATE         0x0400u
#define LAN8742_BCR_RESTART_AN      0x0200u
#define LAN8742_BCR_FULL_DUPLEX     0x0100u

#define LAN8742_BSR_LINK_UP         0x0004u
#define LAN8742_BSR_AN_COMPLETE     0x0020u

#define LAN8742_PHYSCSR_AN_DONE     0x1000u
#define LAN8742_PHYSCSR_SPEED_MASK  0x001Cu
#define LAN8742_PHYSCSR_10_HD       0x0004u
#define LAN8742_PHYSCSR_10_FD       0x0014u
#define LAN8742_PHYSCSR_100_HD      0x0008u
#define LAN8742_PHYSCSR_100_FD      0x0018u

#define LAN8742_SMR_ADDR_MASK       0x001Fu
#define LAN8742_PHYID1_SMSC         0x0007u   /* OUI part of LAN8742A ID */

typedef enum {
    LAN8742_ERR             = -1,
    LAN8742_LINK_DOWN       = 0,
    LAN8742_AUTONEG_PENDING = 1,
    LAN8742_100_FULL        = 2,
    LAN8742_100_HALF        = 3,
    LAN8742_10_FULL         = 4,
    LAN8742_10_HALF         = 5,
} lan8742_link_t;

typedef struct {
    ETH_HandleTypeDef *heth;
    uint32_t           addr;      /* discovered MDIO address (0..31) */
    uint8_t            ready;
} lan8742_t;

/** Find the PHY on MDIO, soft-reset it, enable auto-negotiation.
 *  @return 0 on success, <0 on error (-1 not found, -2 reset timeout, -3 MDIO error) */
int32_t        lan8742_init(lan8742_t *phy, ETH_HandleTypeDef *heth);

/** Current link state (non-blocking, ~4 MDIO reads). */
lan8742_link_t lan8742_get_link(lan8742_t *phy);

/** Restart auto-negotiation (e.g. after cable swap). */
int32_t        lan8742_restart_autoneg(lan8742_t *phy);

/** Raw register access helpers. */
int32_t        lan8742_read(lan8742_t *phy, uint32_t reg, uint32_t *val);
int32_t        lan8742_write(lan8742_t *phy, uint32_t reg, uint32_t val);

const char    *lan8742_link_str(lan8742_link_t l);

#endif /* LAN8742_DRV_H */
