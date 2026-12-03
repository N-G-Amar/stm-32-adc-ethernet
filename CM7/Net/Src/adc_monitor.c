/**
 * @file    adc_monitor.c
 * @brief   ADC3 supply-voltage monitor for STM32H747I-DISCO (CM7). See adc_monitor.h.
 * @version 1.2.0
 */
#include "adc_monitor.h"
#include "stm32h7xx_ll_adc.h"   /* VREFINT_CAL_ADDR, TEMPSENSOR_CALx_ADDR, ... */
#include <stdio.h>

#ifndef HAL_ADC_MODULE_ENABLED
#error "adc_monitor needs HAL_ADC_MODULE_ENABLED in stm32h7xx_hal_conf.h (and stm32h7xx_hal_adc.c / _adc_ex.c in the build)"
#endif

#if ADCMON_STANDALONE_INIT
static ADC_HandleTypeDef s_hadc3;
static uint32_t          s_prescaler = ADC_CLOCK_ASYNC_DIV4;
#endif
static ADC_HandleTypeDef *s_hadc = NULL;
static AdcMon_Data_t      s_latest;
static uint32_t           s_last_tick;

#define ADC_FULL_SCALE    65535.0f   /* 16-bit */

/* ------------------------------------------------------------------ */
/* Low-level init (only used when CubeMX does not generate ADC3 code)  */
/* ------------------------------------------------------------------ */
#if ADCMON_STANDALONE_INIT
static HAL_StatusTypeDef AdcMon_LowLevelInit(void)
{
    RCC_PeriphCLKInitTypeDef clk = {0};

    /* ADC kernel clock = CLKP (per_ck), fed from an oscillator that is actually running,
     * so it doesn't depend on the PLLs used by the core and Ethernet:
     *   HSE running (25 MHz on the DISCO)  -> CLKP = HSE, /2 -> 12.5 MHz
     *   otherwise                          -> CLKP = HSI 64 MHz (switched on if off), /4 -> 16 MHz
     * Many projects (this one included) turn HSI off in SystemClock_Config, so never assume it.
     * Note: CLKP is shared; if another peripheral uses per_ck, keep its source in mind. */
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_HSERDY)) {
        clk.CkperClockSelection = RCC_CLKPSOURCE_HSE;
        s_prescaler             = ADC_CLOCK_ASYNC_DIV2;
    } else {
        if (!__HAL_RCC_GET_FLAG(RCC_FLAG_HSIRDY)) {
            uint32_t t0 = HAL_GetTick();
            __HAL_RCC_HSI_ENABLE();
            while (!__HAL_RCC_GET_FLAG(RCC_FLAG_HSIRDY)) {
                if ((HAL_GetTick() - t0) > 5U) return HAL_TIMEOUT;
            }
        }
        clk.CkperClockSelection = RCC_CLKPSOURCE_HSI;
        s_prescaler             = ADC_CLOCK_ASYNC_DIV4;
    }
    clk.PeriphClockSelection = RCC_PERIPHCLK_ADC | RCC_PERIPHCLK_CKPER;
    clk.AdcClockSelection    = RCC_ADCCLKSOURCE_CLKP;
    if (HAL_RCCEx_PeriphCLKConfig(&clk) != HAL_OK) {
        return HAL_ERROR;
    }

    __HAL_RCC_ADC3_CLK_ENABLE();

#if ADCMON_EXT_CHANNEL_USED
    /* PF10 = Arduino A1 = ADC3_INP6 */
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOF_CLK_ENABLE();
    gpio.Pin  = GPIO_PIN_10;
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOF, &gpio);
#endif
    return HAL_OK;
}

static HAL_StatusTypeDef AdcMon_InitAdc3(void)
{
    s_hadc3.Instance                      = ADC3;
    s_hadc3.Init.ClockPrescaler           = s_prescaler;
    s_hadc3.Init.Resolution               = ADC_RESOLUTION_16B;
    s_hadc3.Init.ScanConvMode             = ADC_SCAN_DISABLE;
    s_hadc3.Init.EOCSelection             = ADC_EOC_SINGLE_CONV;
    s_hadc3.Init.LowPowerAutoWait         = DISABLE;
    s_hadc3.Init.ContinuousConvMode       = DISABLE;
    s_hadc3.Init.NbrOfConversion          = 1;
    s_hadc3.Init.DiscontinuousConvMode    = DISABLE;
    s_hadc3.Init.ExternalTrigConv         = ADC_SOFTWARE_START;
    s_hadc3.Init.ExternalTrigConvEdge     = ADC_EXTERNALTRIGCONVEDGE_NONE;
    s_hadc3.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR;
    s_hadc3.Init.Overrun                  = ADC_OVR_DATA_OVERWRITTEN;
    s_hadc3.Init.LeftBitShift             = ADC_LEFTBITSHIFT_NONE;
    s_hadc3.Init.OversamplingMode         = DISABLE;
    return HAL_ADC_Init(&s_hadc3);
}
#endif

/* ------------------------------------------------------------------ */
/* One averaged conversion on one channel                              */
/* ------------------------------------------------------------------ */
static HAL_StatusTypeDef AdcMon_ReadChannel(uint32_t channel, uint32_t sampling, uint16_t *raw)
{
    ADC_ChannelConfTypeDef ch = {0};
    uint32_t sum = 0;

    ch.Channel                = channel;
    ch.Rank                   = ADC_REGULAR_RANK_1;
    ch.SamplingTime           = sampling;
    ch.SingleDiff             = ADC_SINGLE_ENDED;
    ch.OffsetNumber           = ADC_OFFSET_NONE;
    ch.Offset                 = 0;
    ch.OffsetSignedSaturation = DISABLE;
    if (HAL_ADC_ConfigChannel(s_hadc, &ch) != HAL_OK) {
        return HAL_ERROR;
    }

    for (uint32_t i = 0; i < ADCMON_AVG_SAMPLES; i++) {
        if (HAL_ADC_Start(s_hadc) != HAL_OK)                 return HAL_ERROR;
        if (HAL_ADC_PollForConversion(s_hadc, 5) != HAL_OK)  { HAL_ADC_Stop(s_hadc); return HAL_TIMEOUT; }
        sum += HAL_ADC_GetValue(s_hadc);
    }
    HAL_ADC_Stop(s_hadc);

    *raw = (uint16_t)(sum / ADCMON_AVG_SAMPLES);
    return HAL_OK;
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */
HAL_StatusTypeDef AdcMon_Init(ADC_HandleTypeDef *hadc)
{
#if ADCMON_STANDALONE_INIT
    (void)hadc;
    if (AdcMon_LowLevelInit() != HAL_OK) return HAL_ERROR;
    if (AdcMon_InitAdc3() != HAL_OK)     return HAL_ERROR;
    s_hadc = &s_hadc3;
#else
    if (hadc == NULL) return HAL_ERROR;
    s_hadc = hadc;   /* already initialised by MX_ADC3_Init() */
#endif

    /* Offset + linearity calibration: ADC must be disabled (it is, right after Init). */
    if (HAL_ADCEx_Calibration_Start(s_hadc, ADC_CALIB_OFFSET_LINEARITY, ADC_SINGLE_ENDED) != HAL_OK) {
        return HAL_ERROR;
    }

    /* Enable the internal paths once, then let VREFINT / temp sensor settle (>10 us). */
    uint16_t dummy;
    (void)AdcMon_ReadChannel(ADC_CHANNEL_VREFINT,    ADC_SAMPLETIME_387CYCLES_5, &dummy);
    (void)AdcMon_ReadChannel(ADC_CHANNEL_TEMPSENSOR, ADC_SAMPLETIME_387CYCLES_5, &dummy);
    HAL_Delay(1);

    s_last_tick = HAL_GetTick();
    return AdcMon_Measure(&s_latest);
}

HAL_StatusTypeDef AdcMon_Measure(AdcMon_Data_t *out)
{
    AdcMon_Data_t d = {0};
    const uint32_t st = ADC_SAMPLETIME_387CYCLES_5; /* 24-62 us (12.5-16 MHz kernel clock; rev V
                                                      divides by 2 internally): well above
                                                      tS_vrefint (4.3 us) and tS_temp (9 us) */
    if (s_hadc == NULL || out == NULL) return HAL_ERROR;

    /* 1. VREFINT -> real VDDA (VREFINT_CAL was taken at 3.3 V, 16-bit, 30 degC) */
    if (AdcMon_ReadChannel(ADC_CHANNEL_VREFINT, st, &d.raw_vrefint) != HAL_OK || d.raw_vrefint == 0) {
        out->valid = 0;
        return HAL_ERROR;
    }
    const float vrefint_cal = (float)(*VREFINT_CAL_ADDR);
    d.vdda_v = (VREFINT_CAL_VREF / 1000.0f) * vrefint_cal / (float)d.raw_vrefint;

    /* 2. VBAT/4 -> +3V3 rail */
    if (AdcMon_ReadChannel(ADC_CHANNEL_VBAT, st, &d.raw_vbat) == HAL_OK) {
        d.v3v3_v = 4.0f * d.vdda_v * (float)d.raw_vbat / ADC_FULL_SCALE;
    } else {
        d.flags |= ADCMON_FLAG_VBAT_FAIL;
    }

    /* 3. External rail on A1 (PF10, ADC3_INP6) through divider */
#if ADCMON_EXT_CHANNEL_USED
    if (AdcMon_ReadChannel(ADC_CHANNEL_6, st, &d.raw_ext) == HAL_OK) {
        const float vpin = d.vdda_v * (float)d.raw_ext / ADC_FULL_SCALE;
        d.vext_v = vpin * (ADCMON_RTOP_OHMS + ADCMON_RBOT_OHMS) / ADCMON_RBOT_OHMS;
        if (d.raw_ext >= ADCMON_SATURATION_RAW) {
            d.flags |= ADCMON_FLAG_EXT_SATURATED;   /* real value is >= vext_v: don't trust it */
        }
    } else {
        d.flags |= ADCMON_FLAG_EXT_FAIL;
    }
#endif

    /* 4. Die temperature (factory two-point calibration, referenced to 3.3 V) */
    if (AdcMon_ReadChannel(ADC_CHANNEL_TEMPSENSOR, st, &d.raw_temp) == HAL_OK) {
        const float cal1 = (float)(*TEMPSENSOR_CAL1_ADDR);
        const float cal2 = (float)(*TEMPSENSOR_CAL2_ADDR);
        /* rescale reading to what it would be at VREF+ = 3.3 V */
        const float t_raw = (float)d.raw_temp * d.vdda_v / (TEMPSENSOR_CAL_VREFANALOG / 1000.0f);
        d.temp_c = (float)TEMPSENSOR_CAL1_TEMP +
                   (t_raw - cal1) * (float)(TEMPSENSOR_CAL2_TEMP - TEMPSENSOR_CAL1_TEMP) / (cal2 - cal1);
    } else {
        d.flags |= ADCMON_FLAG_TEMP_FAIL;
    }

    d.tick_ms = HAL_GetTick();
    d.valid   = 1;
    *out = d;
    return HAL_OK;
}

uint8_t AdcMon_Task(uint32_t period_ms)
{
    if ((HAL_GetTick() - s_last_tick) < period_ms) return 0;
    s_last_tick = HAL_GetTick();
    return (AdcMon_Measure(&s_latest) == HAL_OK) ? 1U : 0U;
}

AdcMon_Data_t AdcMon_GetLatest(void)
{
    return s_latest;
}

/* Integer-only formatting: newlib-nano printf has no %f unless -u _printf_float */
static int fmt_milli(char *b, size_t n, const char *tag, float v, char sep)
{
    int32_t m = (int32_t)(v * 1000.0f + (v >= 0 ? 0.5f : -0.5f));
    const char *sign = (m < 0) ? "-" : "";
    if (m < 0) m = -m;
    return snprintf(b, n, "%s=%s%ld.%03ld%c", tag, sign, (long)(m / 1000), (long)(m % 1000), sep);
}

int AdcMon_FormatLine(char *buf, size_t len)
{
    const AdcMon_Data_t d = s_latest;
    int n = 0, r;

    if (buf == NULL || len == 0) return -1;
    if (!d.valid) {
        r = snprintf(buf, len, "ADC=ERR\n");
        return (r < 0 || (size_t)r >= len) ? -1 : r;
    }

    r = fmt_milli(buf + n, len - n, "VDDA", d.vdda_v, ','); if (r < 0 || (size_t)(n += r) >= len) return -1;
    r = fmt_milli(buf + n, len - n, "V3V3", d.v3v3_v, ','); if (r < 0 || (size_t)(n += r) >= len) return -1;
#if ADCMON_EXT_CHANNEL_USED
    if (d.flags & ADCMON_FLAG_EXT_SATURATED) {
        r = snprintf(buf + n, len - n, "VEXT=OVR,");
    } else {
        r = fmt_milli(buf + n, len - n, "VEXT", d.vext_v, ',');
    }
    if (r < 0 || (size_t)(n += r) >= len) return -1;
#endif
    {
        int32_t t = (int32_t)(d.temp_c * 10.0f + (d.temp_c >= 0 ? 0.5f : -0.5f));
        const char *sign = (t < 0) ? "-" : "";
        if (t < 0) t = -t;
        r = snprintf(buf + n, len - n, "TEMP=%s%ld.%ld\n", sign, (long)(t / 10), (long)(t % 10));
        if (r < 0 || (size_t)(n += r) >= len) return -1;
    }
    return n;
}
