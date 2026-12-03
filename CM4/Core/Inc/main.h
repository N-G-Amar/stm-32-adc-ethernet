/**
  * @file    main.h  (CM4)
  */
#ifndef __MAIN_H
#define __MAIN_H
#ifdef __cplusplus
extern "C" {
#endif
#include "stm32h7xx_hal.h"

#define LED2_Pin        GPIO_PIN_13      /* LD2, active low, configured by the CM7 */
#define LED_GPIO_Port   GPIOI

void Error_Handler(void);
#ifdef __cplusplus
}
#endif
#endif
