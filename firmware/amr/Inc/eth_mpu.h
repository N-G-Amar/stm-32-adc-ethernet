/**
 * @file    eth_mpu.h
 * @brief   MPU + D2 SRAM setup required by the ETH DMA on STM32H747 (CM7).
 */
#ifndef ETH_MPU_H
#define ETH_MPU_H

/**
 * Call at the very top of main() (USER CODE BEGIN 1), i.e. BEFORE
 * SCB_EnableDCache() and BEFORE MX_ETH_Init().
 *
 * Uses MPU regions 13..15 so it never collides with regions 0..12 that the
 * CubeMX-generated MPU_Config() may use (CubeMX disables/re-enables the MPU
 * but does not clear regions it doesn't own).
 */
void eth_mpu_config(void);

/**
 * Enable the D2 SRAM1/2/3 clocks for the CM7. Call in USER CODE BEGIN SysInit
 * (after the dual-core boot sync + SystemClock_Config, BEFORE MX_ETH_Init()).
 */
void eth_d2sram_clk_enable(void);

#endif /* ETH_MPU_H */
