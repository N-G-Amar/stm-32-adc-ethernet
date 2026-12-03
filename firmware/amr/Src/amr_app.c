/**
 * @file    amr_app.c
 * @brief   Top-level init/process for the AMR CM7 module.
 */
#include "amr_app.h"
#include "amr_config.h"
#include "stm32h7xx_hal.h"
#include <stdio.h>

void amr_app_init(void)
{
    /* Power first: the very first STATUS frame already carries real voltages. */
    if (amr_power_init() != 0) {
        printf("[amr] power monitor init failed: STATUS will report ADC_FAULT\r\n");
    }
    net_app_init();
}

void amr_app_process(void)
{
    net_app_process();
    amr_power_process(HAL_GetTick());
}
