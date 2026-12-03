/**
 * @file    amr_power.c
 * @brief   Power monitor glue between adc_monitor (ADC3) and the AMR link.
 */
#include "amr_power.h"
#include "amr_proto.h"
#include "amr_config.h"
#include "stm32h7xx_hal.h"
#include <string.h>

#define AMR_LOW_V_HYST   0.2f

static amr_power_t s_pwr;

__weak void amr_on_low_voltage(float vext_v) { (void)vext_v; }

#if AMR_POWER_ENABLE
#include "adc_monitor.h"

static uint8_t s_ok;          /* AdcMon_Init succeeded         */
static uint8_t s_low_latched; /* low-voltage alarm already fired */
static uint32_t s_last_ms;

static void update_from_adc(void)
{
    const AdcMon_Data_t d = AdcMon_GetLatest();
    amr_power_t p;

    memset(&p, 0, sizeof(p));
    if (!d.valid) {
        p.flags = AMR_PWR_ADC_FAULT;            /* VALID cleared: values are 0 */
        s_pwr = p;
        return;
    }
    p.vdda_v     = d.vdda_v;
    p.v3v3_v     = d.v3v3_v;
    p.vext_v     = d.vext_v;
    p.mcu_temp_c = d.temp_c;
    p.flags      = AMR_PWR_VALID;
    if (d.flags & ADCMON_FLAG_EXT_SATURATED) p.flags |= AMR_PWR_EXT_SATURATED;
    if (d.flags & (ADCMON_FLAG_VBAT_FAIL | ADCMON_FLAG_EXT_FAIL | ADCMON_FLAG_TEMP_FAIL))
        p.flags |= AMR_PWR_ADC_FAULT;

#if ADCMON_EXT_CHANNEL_USED
    if (AMR_VEXT_LOW_V > 0.0f && !(d.flags & ADCMON_FLAG_EXT_FAIL)) {
        if (d.vext_v < AMR_VEXT_LOW_V) {
            p.flags |= AMR_PWR_LOW;
            if (!s_low_latched) {
                s_low_latched = 1;
                s_pwr = p;                      /* hook sees the new state */
                amr_on_low_voltage(d.vext_v);
            }
        } else if (d.vext_v > AMR_VEXT_LOW_V + AMR_LOW_V_HYST) {
            s_low_latched = 0;
        } else if (s_low_latched) {
            p.flags |= AMR_PWR_LOW;             /* inside hysteresis band: stay low */
        }
    }
#endif
    s_pwr = p;
}

int amr_power_init(void)
{
    memset(&s_pwr, 0, sizeof(s_pwr));
    s_low_latched = 0;
    s_ok = (AdcMon_Init(NULL) == HAL_OK) ? 1u : 0u;
    s_last_ms = HAL_GetTick();
    update_from_adc();                          /* VALID or ADC_FAULT straight away */
    return s_ok ? 0 : -1;
}

void amr_power_process(uint32_t now_ms)
{
    if (!s_ok) return;
    if ((uint32_t)(now_ms - s_last_ms) < AMR_POWER_PERIOD_MS) return;
    s_last_ms = now_ms;
    (void)AdcMon_Task(0);        /* measure now; on failure s_latest.valid = 0 */
    update_from_adc();           /* so a failed refresh shows ADC_FAULT, never stale data */
}

#else  /* AMR_POWER_ENABLE == 0 */

int  amr_power_init(void)              { memset(&s_pwr, 0, sizeof(s_pwr)); return 0; }
void amr_power_process(uint32_t now_ms) { (void)now_ms; }

#endif

void amr_power_get(amr_power_t *out)
{
    *out = s_pwr;
}
