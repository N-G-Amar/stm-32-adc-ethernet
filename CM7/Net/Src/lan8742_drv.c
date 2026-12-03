/**
 * @file    lan8742_drv.c
 * @brief   LAN8742A PHY driver (MDIO via HAL_ETH_Read/WritePHYRegister).
 */
#include "lan8742_drv.h"

#define PHY_RESET_TIMEOUT_MS   500u

int32_t lan8742_read(lan8742_t *phy, uint32_t reg, uint32_t *val)
{
    return (HAL_ETH_ReadPHYRegister(phy->heth, phy->addr, reg, val) == HAL_OK) ? 0 : -3;
}

int32_t lan8742_write(lan8742_t *phy, uint32_t reg, uint32_t val)
{
    return (HAL_ETH_WritePHYRegister(phy->heth, phy->addr, reg, val) == HAL_OK) ? 0 : -3;
}

/* Scan all 32 MDIO addresses. A LAN8742 reports its own strap address in SMR[4:0];
 * as a fallback we accept any address returning the SMSC/Microchip OUI in PHYID1. */
static int32_t lan8742_find(lan8742_t *phy)
{
    uint32_t v;
    for (uint32_t a = 0; a < 32u; a++) {
        if (HAL_ETH_ReadPHYRegister(phy->heth, a, LAN8742_SMR, &v) != HAL_OK) continue;
        if ((v & LAN8742_SMR_ADDR_MASK) == a) { phy->addr = a; return 0; }
    }
    for (uint32_t a = 0; a < 32u; a++) {
        if (HAL_ETH_ReadPHYRegister(phy->heth, a, LAN8742_PHYID1, &v) != HAL_OK) continue;
        if (v == LAN8742_PHYID1_SMSC) { phy->addr = a; return 0; }
    }
    return -1;
}

int32_t lan8742_init(lan8742_t *phy, ETH_HandleTypeDef *heth)
{
    uint32_t v, t0;

    phy->heth  = heth;
    phy->addr  = 0;
    phy->ready = 0;

    if (lan8742_find(phy) != 0) return -1;

    /* Soft reset, wait for self-clear */
    if (lan8742_write(phy, LAN8742_BCR, LAN8742_BCR_SOFT_RESET) != 0) return -3;
    t0 = HAL_GetTick();
    do {
        if (lan8742_read(phy, LAN8742_BCR, &v) != 0) return -3;
        if ((HAL_GetTick() - t0) > PHY_RESET_TIMEOUT_MS) return -2;
    } while (v & LAN8742_BCR_SOFT_RESET);

    /* Mask all PHY interrupts (we poll), clear pending flags */
    (void)lan8742_write(phy, LAN8742_IMR, 0);
    (void)lan8742_read(phy, LAN8742_ISFR, &v);

    /* Auto-negotiation on (10/100, HD/FD advertised by default in ANAR) */
    if (lan8742_restart_autoneg(phy) != 0) return -3;

    phy->ready = 1;
    return 0;
}

int32_t lan8742_restart_autoneg(lan8742_t *phy)
{
    uint32_t bcr;
    if (lan8742_read(phy, LAN8742_BCR, &bcr) != 0) return -3;
    bcr &= ~(LAN8742_BCR_POWER_DOWN | LAN8742_BCR_ISOLATE);
    bcr |= LAN8742_BCR_AUTONEG_EN | LAN8742_BCR_RESTART_AN;
    return lan8742_write(phy, LAN8742_BCR, bcr);
}

lan8742_link_t lan8742_get_link(lan8742_t *phy)
{
    uint32_t bsr, bcr, scsr;

    if (!phy->ready) return LAN8742_ERR;

    /* Link bit is latched-low: read twice to get the current state */
    if (lan8742_read(phy, LAN8742_BSR, &bsr) != 0) return LAN8742_ERR;
    if (lan8742_read(phy, LAN8742_BSR, &bsr) != 0) return LAN8742_ERR;
    if ((bsr & LAN8742_BSR_LINK_UP) == 0u) return LAN8742_LINK_DOWN;

    if (lan8742_read(phy, LAN8742_BCR, &bcr) != 0) return LAN8742_ERR;

    if (bcr & LAN8742_BCR_AUTONEG_EN) {
        if (lan8742_read(phy, LAN8742_PHYSCSR, &scsr) != 0) return LAN8742_ERR;
        if ((scsr & LAN8742_PHYSCSR_AN_DONE) == 0u) return LAN8742_AUTONEG_PENDING;

        switch (scsr & LAN8742_PHYSCSR_SPEED_MASK) {
            case LAN8742_PHYSCSR_100_FD: return LAN8742_100_FULL;
            case LAN8742_PHYSCSR_100_HD: return LAN8742_100_HALF;
            case LAN8742_PHYSCSR_10_FD:  return LAN8742_10_FULL;
            case LAN8742_PHYSCSR_10_HD:  return LAN8742_10_HALF;
            default:                     return LAN8742_AUTONEG_PENDING;
        }
    }

    /* Forced mode */
    if (bcr & LAN8742_BCR_SPEED_100)
        return (bcr & LAN8742_BCR_FULL_DUPLEX) ? LAN8742_100_FULL : LAN8742_100_HALF;
    return (bcr & LAN8742_BCR_FULL_DUPLEX) ? LAN8742_10_FULL : LAN8742_10_HALF;
}

const char *lan8742_link_str(lan8742_link_t l)
{
    switch (l) {
        case LAN8742_100_FULL:        return "100M full";
        case LAN8742_100_HALF:        return "100M half";
        case LAN8742_10_FULL:         return "10M full";
        case LAN8742_10_HALF:         return "10M half";
        case LAN8742_AUTONEG_PENDING: return "autoneg...";
        case LAN8742_LINK_DOWN:       return "down";
        default:                      return "PHY error";
    }
}
