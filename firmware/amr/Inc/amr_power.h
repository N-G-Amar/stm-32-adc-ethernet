/**
 * @file    amr_power.h
 * @brief   Power monitor glue: ADC3 readings -> amr_status_t (STATUS / TELEMETRY).
 *
 * Called by amr_app.c. You only need this header to read the values in your own
 * code (e.g. to throttle motors on low battery).
 */
#ifndef AMR_POWER_H
#define AMR_POWER_H

#include <stdint.h>

typedef struct {
    float   vdda_v;
    float   v3v3_v;
    float   vext_v;
    float   mcu_temp_c;
    uint8_t flags;        /* AMR_PWR_* bits from amr_proto.h */
} amr_power_t;

/** Initialise + calibrate ADC3 (no-op when AMR_POWER_ENABLE == 0). Returns 0 on success. */
int  amr_power_init(void);

/** Refresh every AMR_POWER_PERIOD_MS; call from the main loop. */
void amr_power_process(uint32_t now_ms);

/** Latest values. flags == 0 means "no measurement" (disabled or not yet taken). */
void amr_power_get(amr_power_t *out);

/* ---- Weak hook: override in your application ---- */
/** Called once when VEXT drops below AMR_VEXT_LOW_V; re-armed after it recovers by 0.2 V. */
void amr_on_low_voltage(float vext_v);

#endif /* AMR_POWER_H */
