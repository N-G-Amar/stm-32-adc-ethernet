/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.c  (CM4)
  * @brief   CM4 core of the AMR Ethernet project.
  *
  * Waits in STOP until the CM7 has finished system init (HSEM0 notification),
  * then blinks LD2. This is where motor control / odometry can live.
  *
  * MEMORY: this core's RAM is D2 SRAM1 only (0x10000000, 128K). D2 SRAM2/3
  * (0x30020000..) hold the CM7 lwIP heap and Ethernet DMA buffers — don't touch.
  * For CM7<->CM4 data use D3 SRAM (0x38000000) + HSEM.
  ******************************************************************************
  */
/* USER CODE END Header */
#include "main.h"

#ifndef HSEM_ID_0
#define HSEM_ID_0 (0U)
#endif

int main(void)
{
  /* Wait for the CM7 to configure clocks/power, then continue */
  __HAL_RCC_HSEM_CLK_ENABLE();
  HAL_HSEM_ActivateNotification(__HAL_HSEM_SEMID_TO_MASK(HSEM_ID_0));
  HAL_PWREx_ClearPendingEvent();
  HAL_PWREx_EnterSTOPMode(PWR_MAINREGULATOR_ON, PWR_STOPENTRY_WFE, PWR_D2_DOMAIN);
  __HAL_HSEM_CLEAR_FLAG(__HAL_HSEM_SEMID_TO_MASK(HSEM_ID_0));

  HAL_Init();

  /* USER CODE BEGIN 2 */
  /* LD2 pin was already configured as output by the CM7 before waking us.
   * Allocate GPIOI to this CPU too so it stays clocked if the CM7 sleeps. */
  __HAL_RCC_GPIOI_CLK_ENABLE();
  /* USER CODE END 2 */

  while (1)
  {
    /* USER CODE BEGIN 3 */
    HAL_GPIO_TogglePin(LED_GPIO_Port, LED2_Pin);
    HAL_Delay(250);
    /* USER CODE END 3 */
  }
}

void Error_Handler(void)
{
  __disable_irq();
  while (1) { }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line) { (void)file; (void)line; }
#endif
