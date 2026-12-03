/* Simulated factory calibration area (real chip: system memory 0x1FF1E8xx). */
#ifndef SIM_STM32H7XX_LL_ADC_H
#define SIM_STM32H7XX_LL_ADC_H
#include <stdint.h>
extern uint16_t sim_vrefint_cal, sim_ts_cal1, sim_ts_cal2;
#define VREFINT_CAL_ADDR           (&sim_vrefint_cal)
#define VREFINT_CAL_VREF           (3300UL)
#define TEMPSENSOR_CAL1_ADDR       (&sim_ts_cal1)
#define TEMPSENSOR_CAL2_ADDR       (&sim_ts_cal2)
#define TEMPSENSOR_CAL1_TEMP       (30L)
#define TEMPSENSOR_CAL2_TEMP       (130L)   /* rev V silicon */
#define TEMPSENSOR_CAL_VREFANALOG  (3300UL)
#endif
