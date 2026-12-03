/**
 * @file    adc_monitor.h
 * @brief   AMR Processor - supply-voltage monitor driver for STM32H747I-DISCO (CM7)
 * @version 1.1.0
 *
 * Uses ADC3 only (16-bit), polled, one channel per conversion:
 *   - VREFINT      -> real VDDA / VREF+ (no external hardware)
 *   - VBAT/4       -> +3V3 rail (VBAT is tied to +3V3 by SB16 on the DISCO)
 *   - TEMPSENSOR   -> die temperature
 *   - INP6 (PF10)  -> Arduino A1 (CN9), external rail through a resistor divider
 *
 * Every reading is scaled with the measured VDDA, not a hard-coded 3.3 V.
 * Configuration lives in adc_monitor_conf.h.
 */
#ifndef ADC_MONITOR_H
#define ADC_MONITOR_H

#include "stm32h7xx_hal.h"
#include "adc_monitor_conf.h"
#include <stdint.h>
#include <stddef.h>

#define ADCMON_VERSION "1.1.0"

/* Status flags in AdcMon_Data_t.flags */
#define ADCMON_FLAG_EXT_SATURATED   (1U << 0)  /* A1 pin at/above VDDA: rail is over full scale */
#define ADCMON_FLAG_VBAT_FAIL       (1U << 1)
#define ADCMON_FLAG_EXT_FAIL        (1U << 2)
#define ADCMON_FLAG_TEMP_FAIL       (1U << 3)

typedef struct {
    float    vdda_v;       /* ADC reference (VDDA = VREF+ on this board)        */
    float    v3v3_v;       /* +3V3 rail through VBAT/4                           */
    float    vext_v;       /* External rail via divider on A1 (0 if unused)      */
    float    temp_c;       /* MCU die temperature                                */
    uint16_t raw_vrefint;  /* Raw 16-bit averages, for debugging                 */
    uint16_t raw_vbat;
    uint16_t raw_ext;
    uint16_t raw_temp;
    uint32_t tick_ms;      /* HAL_GetTick() at measurement                       */
    uint8_t  valid;        /* 1 = VDDA measured OK (all other values depend on it) */
    uint8_t  flags;        /* ADCMON_FLAG_* bits                                 */
} AdcMon_Data_t;

/** Initialise + calibrate. hadc may be NULL when ADCMON_STANDALONE_INIT == 1. */
HAL_StatusTypeDef AdcMon_Init(ADC_HandleTypeDef *hadc);

/** Blocking measurement of all channels (~2 ms with defaults). */
HAL_StatusTypeDef AdcMon_Measure(AdcMon_Data_t *out);

/** Call from the main loop; measures every period_ms. Returns 1 when new data was taken. */
uint8_t AdcMon_Task(uint32_t period_ms);

/** Latest result (copy). */
AdcMon_Data_t AdcMon_GetLatest(void);

/** One text line for TCP, e.g. "VDDA=3.301,V3V3=3.297,VEXT=5.012,TEMP=41.3\n".
 *  A saturated external input is reported as "VEXT=OVR".
 *  Returns length written, or -1 if buf is too small. */
int AdcMon_FormatLine(char *buf, size_t len);

#endif /* ADC_MONITOR_H */
