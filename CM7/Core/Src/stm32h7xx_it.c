/**
  * @file    stm32h7xx_it.c
  * @brief   Exception handlers. Ethernet is polled, so no ETH_IRQHandler is needed.
  */
#include "main.h"
#include "stm32h7xx_it.h"

void NMI_Handler(void)        { while (1) { } }
void HardFault_Handler(void)  { while (1) { } }   /* set a breakpoint here when debugging */
void MemManage_Handler(void)  { while (1) { } }   /* MPU violation: check eth_mpu.c / linker map */
void BusFault_Handler(void)   { while (1) { } }
void UsageFault_Handler(void) { while (1) { } }
void SVC_Handler(void)        { }
void DebugMon_Handler(void)   { }
void PendSV_Handler(void)     { }

void SysTick_Handler(void)
{
  HAL_IncTick();
}
