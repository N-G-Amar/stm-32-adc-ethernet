/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.h  (CM7)
  * @brief   AMR Ethernet — STM32H747I-DISCO, Cortex-M7 (network core)
  ******************************************************************************
  */
/* USER CODE END Header */
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32h7xx_hal.h"

/* USER CODE BEGIN Includes */
/* USER CODE END Includes */

/* ---- Board pins (STM32H747I-DISCO) ---- */
/* User LEDs are active LOW */
#define LED1_Pin            GPIO_PIN_12   /* LD1 : CM7 heartbeat (blinks 1 Hz)        */
#define LED2_Pin            GPIO_PIN_13   /* LD2 : CM4 heartbeat (driven by the CM4)  */
#define LED3_Pin            GPIO_PIN_14   /* LD3 : Ethernet link up                   */
#define LED4_Pin            GPIO_PIN_15   /* LD4 : PC client connected                */
#define LED_GPIO_Port       GPIOI

/* ST-LINK virtual COM port: USART1 PA9 (TX) / PA10 (RX), 115200 8N1 */
#define VCP_TX_Pin          GPIO_PIN_9
#define VCP_RX_Pin          GPIO_PIN_10
#define VCP_GPIO_Port       GPIOA

void Error_Handler(void);

/* USER CODE BEGIN EFP */
/* USER CODE END EFP */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
