/* sim_board.c - behavioural model of STM32H747 ADC3 on the STM32H747I-DISCO.
 *
 * Modelled:
 *  - factory calibration words (VREFINT_CAL, TS_CAL1/2) of a "typical" chip
 *  - analog sources: VREFINT, VBAT/4 (= +3V3/4 via SB16), temp sensor, PF10 behind a divider
 *  - 16-bit quantisation, Gaussian noise, clipping at 0 / 65535 when Vin > VDDA
 *  - timing: CLKP 64 MHz / prescaler / 2 (rev V), sample + 8.5 cycle conversion
 *  - hardware rules a real H7 enforces or silently breaks on (counted as violations)
 *  - fault injection: conversion timeout
 */
#include "sim_board.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

ADC_TypeDef  SIM_ADC3;
GPIO_TypeDef SIM_GPIOF;

/* "Typical" silicon: VREFINT = 1.216 V, temp sensor 620 mV @30C, 2.0 mV/C */
#define CHIP_VREFINT_V   1.216
#define CHIP_TS_V30      0.620
#define CHIP_TS_SLOPE    0.0020
uint16_t sim_vrefint_cal, sim_ts_cal1, sim_ts_cal2;

SimBoard sim;

static struct {
    uint32_t ckper_src;
    int clk_cfg, adc_clk, gpiof_clk, pf10_analog;
    int initialised, calibrated, converting, eoc;
    uint32_t channel, sampling, prescaler;
    uint32_t data;
} hw;

static double now_us;
static unsigned rng = 12345;

static double gauss(void)
{
    /* Box-Muller with a tiny deterministic LCG (reproducible runs) */
    double u1, u2;
    rng = rng * 1103515245u + 12345u; u1 = ((rng >> 8) + 1.0) / 16777217.0;
    rng = rng * 1103515245u + 12345u; u2 = ((rng >> 8) + 1.0) / 16777217.0;
    return sqrt(-2.0 * log(u1)) * cos(6.283185307 * u2);
}

static void violation(const char *msg)
{
    sim.violations++;
    printf("    !! HW RULE VIOLATION: %s\n", msg);
}

void sim_reset(void)
{
    hw = (typeof(hw)){0};
    now_us = 0;
    rng = 12345;
    sim.violations = 0;
    sim.conversions = 0;
    sim.fail_poll_at = 0;
    sim.hse_on = 1;              /* default = this project's SystemClock_Config: HSE on, HSI off */
    sim.hsi_on = 0;
    sim_vrefint_cal = (uint16_t)lround(CHIP_VREFINT_V / 3.3 * 65535.0);
    sim_ts_cal1     = (uint16_t)lround(CHIP_TS_V30 / 3.3 * 65535.0);
    sim_ts_cal2     = (uint16_t)lround((CHIP_TS_V30 + CHIP_TS_SLOPE * 100.0) / 3.3 * 65535.0);
}

double sim_now_ms(void) { return now_us / 1000.0; }

static double ckper_hz(void)  { return hw.ckper_src == RCC_CLKPSOURCE_HSE ? 25e6 : 64e6; }
static int    ckper_running(void) { return hw.ckper_src == RCC_CLKPSOURCE_HSE ? sim.hse_on : sim.hsi_on; }
static double adc_clk_hz(void) { return ckper_hz() / (double)hw.prescaler / 2.0; }

int  sim_rcc_get_flag(uint32_t f) { return f == RCC_FLAG_HSERDY ? sim.hse_on : f == RCC_FLAG_HSIRDY ? sim.hsi_on : 0; }
void sim_rcc_hsi_enable(void)     { sim.hsi_on = 1; }

static double channel_voltage(uint32_t ch)
{
    switch (ch) {
    case ADC_CHANNEL_VREFINT:    return CHIP_VREFINT_V * (1.0 + 10e-6 * (sim.temp_c - 30.0));
    case ADC_CHANNEL_VBAT:       return sim.v3v3 / 4.0;
    case ADC_CHANNEL_TEMPSENSOR: return CHIP_TS_V30 + CHIP_TS_SLOPE * (sim.temp_c - 30.0);
    case ADC_CHANNEL_6:          return sim.pf10_connected
                                        ? sim.vrail * sim.rbot / (sim.rtop + sim.rbot) : 0.0;
    default:                     return 0.0;
    }
}

/* ---------------- simulated HAL ---------------- */
void sim_rcc_adc3_clk_enable(void)  { hw.adc_clk = 1; }
void sim_rcc_gpiof_clk_enable(void) { hw.gpiof_clk = 1; }

HAL_StatusTypeDef HAL_RCCEx_PeriphCLKConfig(RCC_PeriphCLKInitTypeDef *c)
{
    if ((c->PeriphClockSelection & RCC_PERIPHCLK_ADC) && c->AdcClockSelection == RCC_ADCCLKSOURCE_CLKP &&
        (c->PeriphClockSelection & RCC_PERIPHCLK_CKPER)) {
        hw.ckper_src = c->CkperClockSelection;
        hw.clk_cfg = 1;
    }
    return HAL_OK;
}

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *g)
{
    if (port == GPIOF && !hw.gpiof_clk) violation("GPIOF configured before its clock was enabled");
    if (port == GPIOF && (g->Pin & GPIO_PIN_10) && g->Mode == GPIO_MODE_ANALOG && g->Pull == GPIO_NOPULL)
        hw.pf10_analog = 1;
}

HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h)
{
    if (h->Instance != ADC3)               { violation("driver used an ADC other than ADC3"); return HAL_ERROR; }
    if (!hw.clk_cfg || !hw.adc_clk)        { violation("ADC_Init before ADC kernel/bus clock set"); return HAL_ERROR; }
    if (h->Init.Resolution != ADC_RESOLUTION_16B) violation("resolution is not 16-bit (formulas assume 16-bit)");
    hw.prescaler = h->Init.ClockPrescaler ? h->Init.ClockPrescaler : 1;
    if (ckper_hz() / hw.prescaler > 36e6)  violation("ADC kernel clock above 36 MHz");
    hw.initialised = 1;
    now_us += 10.0;                         /* regulator start-up */
    return HAL_OK;
}

HAL_StatusTypeDef HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *h, uint32_t mode, uint32_t sd)
{
    (void)h;
    if (!hw.initialised)  { violation("calibration before ADC_Init"); return HAL_ERROR; }
    if (!ckper_running()) {                 /* real H7: calibration never ends -> HAL timeout */
        violation("ADC kernel clock source (CLKP oscillator) is not running");
        return HAL_ERROR;
    }
    if (hw.converting)    { violation("calibration while ADC enabled/converting"); return HAL_ERROR; }
    if (mode != ADC_CALIB_OFFSET_LINEARITY || sd != ADC_SINGLE_ENDED)
        violation("calibration mode is not offset+linearity / single-ended");
    hw.calibrated = 1;
    now_us += 1000.0;                       /* linearity calibration is slow */
    return HAL_OK;
}

HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c)
{
    (void)h;
    if (hw.converting) { violation("ConfigChannel while a conversion is running"); return HAL_ERROR; }
    if (c->Channel == ADC_CHANNEL_6 && !hw.pf10_analog) violation("PF10 not in analog mode");
    hw.channel  = c->Channel;
    hw.sampling = c->SamplingTime;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h)
{
    (void)h;
    if (!hw.initialised) return HAL_ERROR;
    if (!hw.calibrated) violation("conversion started before calibration");

    double ts_us = (hw.sampling / 10.0) / adc_clk_hz() * 1e6;
    if (hw.channel == ADC_CHANNEL_VREFINT    && ts_us < 4.3) violation("VREFINT sampling < 4.3 us");
    if (hw.channel == ADC_CHANNEL_TEMPSENSOR && ts_us < 9.0) violation("temp sensor sampling < 9 us");

    double vin  = channel_voltage(hw.channel);
    double code = vin / sim.vdda * 65535.0 + gauss() * sim.noise_lsb_rms;
    if (code < 0) code = 0;
    if (code > 65535) code = 65535;
    hw.data = (uint32_t)lround(code);
    hw.converting = 1;
    hw.eoc = 0;
    now_us += ts_us + 8.5 / adc_clk_hz() * 1e6;
    sim.conversions++;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t timeout)
{
    (void)h;
    if (sim.fail_poll_at && sim.conversions >= sim.fail_poll_at) {
        now_us += timeout * 1000.0;
        return HAL_TIMEOUT;
    }
    hw.eoc = 1;
    return HAL_OK;
}

uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h)
{
    (void)h;
    if (!hw.eoc) violation("GetValue before end of conversion");
    hw.eoc = 0;
    return hw.data;
}

HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h) { (void)h; hw.converting = 0; return HAL_OK; }
#ifndef SIM_EXTERNAL_TICK   /* host_server supplies real-time HAL_GetTick/HAL_Delay */
uint32_t HAL_GetTick(void)        { return (uint32_t)(now_us / 1000.0); }
void     HAL_Delay(uint32_t ms)   { now_us += (ms + 1) * 1000.0; }
#endif
void     sim_advance_ms(double ms){ now_us += ms * 1000.0; }
