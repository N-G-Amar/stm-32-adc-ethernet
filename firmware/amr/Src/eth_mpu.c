/**
 * @file    eth_mpu.c
 * @brief   MPU regions for ETH DMA memory on STM32H747 CM7.
 *
 * Why: the CM7 D-cache and the ETH DMA don't see the same data unless the
 * shared buffers are non-cacheable. Getting this wrong = "ping works sometimes",
 * corrupted frames, or a link that dies after a few seconds.
 *
 *  Region 13: 0x30020000 128 KB  lwIP heap (TX pbufs)    Normal, non-cacheable
 *  Region 14: 0x30040000  32 KB  ETH RX buffer pool      Normal, non-cacheable
 *  Region 15: 0x30040000 256 B   ETH DMA descriptors     Device (shareable, bufferable)
 *  Higher region number wins where they overlap.
 */
#include "stm32h7xx_hal.h"
#include "eth_mpu.h"
#include "amr_config.h"

static void mpu_region(uint8_t num, uint32_t base, uint8_t size,
                       uint8_t tex, uint8_t cacheable, uint8_t bufferable, uint8_t shareable)
{
    MPU_Region_InitTypeDef r = {0};
    r.Enable           = MPU_REGION_ENABLE;
    r.Number           = num;
    r.BaseAddress      = base;
    r.Size             = size;
    r.SubRegionDisable = 0x00;
    r.TypeExtField     = tex;
    r.AccessPermission = MPU_REGION_FULL_ACCESS;
    r.DisableExec      = MPU_INSTRUCTION_ACCESS_DISABLE;
    r.IsShareable      = shareable;
    r.IsCacheable      = cacheable;
    r.IsBufferable     = bufferable;
    HAL_MPU_ConfigRegion(&r);
}

void eth_d2sram_clk_enable(void)
{
    /* Allocates D2 SRAM1..3 to the CM7. Do this AFTER the CubeMX dual-core boot
     * sequence: if D2 is held awake before the CM4 has gone to STOP, the
     * "wait for D2CKRDY" loop in main() times out and calls Error_Handler(). */
#ifdef __HAL_RCC_D2SRAM1_CLK_ENABLE
    __HAL_RCC_D2SRAM1_CLK_ENABLE();
#endif
#ifdef __HAL_RCC_D2SRAM2_CLK_ENABLE
    __HAL_RCC_D2SRAM2_CLK_ENABLE();
#endif
#ifdef __HAL_RCC_D2SRAM3_CLK_ENABLE
    __HAL_RCC_D2SRAM3_CLK_ENABLE();
#endif
}

void eth_mpu_config(void)
{
    HAL_MPU_Disable();

    /* lwIP heap: Normal memory, non-cacheable (TEX=1, C=0, B=0) */
    mpu_region(MPU_REGION_NUMBER13, NET_LWIP_HEAP_ADDR, MPU_REGION_SIZE_128KB,
               MPU_TEX_LEVEL1, MPU_ACCESS_NOT_CACHEABLE, MPU_ACCESS_NOT_BUFFERABLE,
               MPU_ACCESS_NOT_SHAREABLE);

    /* RX buffer pool: Normal memory, non-cacheable */
    mpu_region(MPU_REGION_NUMBER14, NET_ETH_RAM_ADDR, MPU_REGION_SIZE_32KB,
               MPU_TEX_LEVEL1, MPU_ACCESS_NOT_CACHEABLE, MPU_ACCESS_NOT_BUFFERABLE,
               MPU_ACCESS_NOT_SHAREABLE);

    /* DMA descriptors: Device memory (TEX=0, C=0, B=1, S=1) */
    mpu_region(MPU_REGION_NUMBER15, NET_ETH_RAM_ADDR, MPU_REGION_SIZE_256B,
               MPU_TEX_LEVEL0, MPU_ACCESS_NOT_CACHEABLE, MPU_ACCESS_BUFFERABLE,
               MPU_ACCESS_SHAREABLE);

    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}
