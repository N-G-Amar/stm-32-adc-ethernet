/* test_adc_monitor.c - runs the unchanged driver (firmware/amr/Src/adc_monitor.c) on the simulated board.
 * Build: make -C test unit.  Exit code 0 = all checks passed. */
#include "adc_monitor.h"
#include "sim_board.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;

static void check(int ok, const char *what)
{
    printf("    [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) fails++;
}

static double pct(double meas, double truth) { return 100.0 * (meas - truth) / truth; }

static void board(double vdda, double v3v3, double vrail, double temp)
{
    sim_reset();
    sim.vdda = vdda; sim.v3v3 = v3v3; sim.vrail = vrail; sim.temp_c = temp;
    sim.rtop = ADCMON_RTOP_OHMS; sim.rbot = ADCMON_RBOT_OHMS;
    sim.noise_lsb_rms = 6.0;     /* ~3 mV rms on a 16-bit 3.3 V range: realistic for H7 */
    sim.pf10_connected = 1;
}

static void measure_and_check(const char *name, double tol_pct, int expect_sat)
{
    char line[96];
    AdcMon_Data_t d;
    double t0;

    printf("\n== %s ==\n", name);
    printf("    truth : VDDA=%.3f  3V3=%.3f  RAIL=%.3f  T=%.1fC\n", sim.vdda, sim.v3v3, sim.vrail, sim.temp_c);

    check(AdcMon_Init(NULL) == HAL_OK, "AdcMon_Init returns HAL_OK");
    t0 = sim_now_ms();
    check(AdcMon_Measure(&d) == HAL_OK && d.valid, "AdcMon_Measure valid");
    double blk = sim_now_ms() - t0;
    AdcMon_Task(0);                       /* refresh s_latest for FormatLine */
    AdcMon_FormatLine(line, sizeof line);

    double naive = 3.3 * d.raw_ext / 65535.0 * (ADCMON_RTOP_OHMS + ADCMON_RBOT_OHMS) / ADCMON_RBOT_OHMS;
    printf("    driver: VDDA=%.4f (%+.2f%%)  3V3=%.4f (%+.2f%%)  RAIL=%.4f (%+.2f%%)  T=%.2fC\n",
           d.vdda_v, pct(d.vdda_v, sim.vdda), d.v3v3_v, pct(d.v3v3_v, sim.v3v3),
           d.vext_v, pct(d.vext_v, sim.vrail), d.temp_c);
    printf("    naive 'VREF=3.3V' rail estimate: %.4f (%+.2f%%)\n", naive, pct(naive, sim.vrail));
    printf("    TCP line: %s", line);
    printf("    blocking time per refresh: %.2f ms, conversions so far: %u\n", blk, sim.conversions);

    check(fabs(pct(d.vdda_v, sim.vdda)) < 0.5, "VDDA within 0.5%");
    check(fabs(pct(d.v3v3_v, sim.v3v3)) < 1.0, "+3V3 within 1%");
    if (expect_sat) {
        check((d.flags & ADCMON_FLAG_EXT_SATURATED) != 0, "over-range rail flagged as saturated");
        check(strstr(line, "VEXT=OVR") != NULL, "TCP line reports VEXT=OVR");
    } else {
        check(fabs(pct(d.vext_v, sim.vrail)) < tol_pct, "external rail within tolerance");
        check((d.flags & ADCMON_FLAG_EXT_SATURATED) == 0, "no false saturation flag");
    }
    check(fabs(d.temp_c - sim.temp_c) < 1.5, "temperature within 1.5 C");
    check(blk < 5.0, "refresh blocks < 5 ms (safe next to lwIP)");
    check(sim.violations == 0, "no hardware-rule violations");
}

int main(void)
{
    printf("AMR ADC monitor v%s - simulated STM32H747I-DISCO ADC3\n", ADCMON_VERSION);
    printf("Divider: R_TOP=%.0f  R_BOT=%.0f\n", (double)ADCMON_RTOP_OHMS, (double)ADCMON_RBOT_OHMS);

#ifndef BATTERY_BUILD
    board(3.300, 3.300, 5.000, 35.0); measure_and_check("1. Nominal, USB 5.00 V", 1.0, 0);
    board(3.240, 3.245, 4.750, 45.0); measure_and_check("2. Low VDDA 3.24 V (ref drift) + USB sag 4.75 V", 1.0, 0);
    board(3.330, 3.330, 5.250, 60.0); measure_and_check("3. High-side 5.25 V, warm chip 60 C", 1.0, 0);
    board(3.300, 3.300, 7.000, 35.0); measure_and_check("4. Over-range: 7 V on a 10k/10k divider", 1.0, 1);

    /* 5. fault: ADC stops responding */
    printf("\n== 5. Fault: ADC conversion timeout ==\n");
    board(3.300, 3.300, 5.000, 35.0);
    check(AdcMon_Init(NULL) == HAL_OK, "init OK before fault");
    sim.fail_poll_at = sim.conversions + 1;
    AdcMon_Data_t d;
    check(AdcMon_Measure(&d) != HAL_OK && !d.valid, "Measure reports error, valid=0");
    char line[96];
    sim_advance_ms(200);
    AdcMon_Task(100);
    AdcMon_FormatLine(line, sizeof line);
    printf("    TCP line: %s", line);
    check(strcmp(line, "ADC=ERR\n") == 0, "TCP line is ADC=ERR");

    /* 6. scheduler: AdcMon_Task(100) over 1 s of main loop */
    printf("\n== 6. AdcMon_Task(100) in a 1 s main loop (1 ms per loop) ==\n");
    board(3.300, 3.300, 5.000, 35.0);
    AdcMon_Init(NULL);
    int runs = 0; double start = sim_now_ms();
    while (sim_now_ms() - start < 1000.0) { runs += AdcMon_Task(100); sim_advance_ms(1.0); }
    printf("    refreshes in 1 s: %d\n", runs);
    check(runs >= 9 && runs <= 10, "about 10 refreshes per second");

    /* 7. formatting edge cases */
    printf("\n== 7. FormatLine buffer handling ==\n");
    char small[10];
    check(AdcMon_FormatLine(small, sizeof small) == -1, "too-small buffer returns -1 (no overflow)");
    check(AdcMon_FormatLine(NULL, 0) == -1, "NULL buffer returns -1");
    check(AdcMon_FormatLine(line, sizeof line) > 0 && line[strlen(line) - 1] == '\n', "line ends with newline");

    /* 8./9. ADC kernel clock must come from an oscillator that is running.
     * Scenarios 1-7 already ran like this project: HSE on, HSI OFF. */
    board(3.300, 3.300, 5.000, 35.0);
    sim.hse_on = 0; sim.hsi_on = 1;
    measure_and_check("8. HSI-only board (no HSE): ADC on HSI", 1.0, 0);

    printf("\n== 9. HSE and HSI both off: driver must switch HSI on ==\n");
    board(3.300, 3.300, 5.000, 35.0);
    sim.hse_on = 0; sim.hsi_on = 0;
    check(AdcMon_Init(NULL) == HAL_OK, "init OK");
    check(sim.hsi_on == 1, "HSI was enabled by the driver");
    check(sim.violations == 0, "no hardware-rule violations");
#else
    board(3.300, 3.300, 12.60, 40.0); measure_and_check("B1. 3S pack full, 12.6 V (33k/10k)", 1.0, 0);
    board(3.300, 3.300, 11.10, 40.0); measure_and_check("B2. 3S nominal 11.1 V", 1.0, 0);
    board(3.300, 3.300,  9.00, 40.0); measure_and_check("B3. 3S cut-off 9.0 V", 1.0, 0);
#endif

    printf("\n%s: %d failure(s)\n", fails ? "RESULT FAIL" : "RESULT PASS", fails);
    return fails ? 1 : 0;
}
