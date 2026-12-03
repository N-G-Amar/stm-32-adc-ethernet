/**
 * @file    adc_monitor_conf.h
 * @brief   Defaults for the ADC monitor driver.
 *          Don't edit here: set the values in amr_config.h, which is included first.
 */
#ifndef ADC_MONITOR_CONF_H
#define ADC_MONITOR_CONF_H

#include "amr_config.h"

/* Divider on Arduino A1 (PF10, ADC3_INP6):
 *     Vrail -- R_TOP --+-- R_BOT -- GND
 *                      +-- A1 (PF10), plus 100 nF to GND
 *   +5V rail (default) : 10k / 10k   (5 V -> 2.5 V, full scale ~6.6 V)
 *   3S Li-ion 12.6 V   : 33k / 10k   (full scale ~14.2 V)
 *   6S 25.2 V          : 82k / 10k   (full scale ~30 V)                     */
#ifndef ADCMON_RTOP_OHMS
#define ADCMON_RTOP_OHMS          10000.0f
#endif
#ifndef ADCMON_RBOT_OHMS
#define ADCMON_RBOT_OHMS          10000.0f
#endif

/* Samples averaged per channel on every refresh. */
#ifndef ADCMON_AVG_SAMPLES
#define ADCMON_AVG_SAMPLES        8U
#endif

/* 1 = driver sets up the ADC3 clock, PF10 and HAL_ADC_Init itself.
 * 0 = CubeMX generates MX_ADC3_Init(); call AdcMon_Init(&hadc3).          */
#ifndef ADCMON_STANDALONE_INIT
#define ADCMON_STANDALONE_INIT    1
#endif

/* 0 = nothing wired to A1; only the internal channels are reported.       */
#ifndef ADCMON_EXT_CHANNEL_USED
#define ADCMON_EXT_CHANNEL_USED   1
#endif

/* A raw value at or above this counts as "pin at/above VDDA" (saturated). */
#ifndef ADCMON_SATURATION_RAW
#define ADCMON_SATURATION_RAW     65000U
#endif

#endif /* ADC_MONITOR_CONF_H */
