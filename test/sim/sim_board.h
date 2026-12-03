#ifndef SIM_BOARD_H
#define SIM_BOARD_H
#include "stm32h7xx_hal.h"

typedef struct {
    double vdda;            /* true VDDA = VREF+ (V)          */
    double v3v3;            /* true +3V3 rail (V)              */
    double vrail;           /* true rail on the divider (V)    */
    double rtop, rbot;      /* resistors actually fitted (ohm) */
    double temp_c;          /* true die temperature            */
    double noise_lsb_rms;   /* ADC noise                       */
    int    pf10_connected;
    unsigned fail_poll_at;  /* >0: poll times out from this conversion on */
    unsigned conversions;
    unsigned violations;
} SimBoard;

extern SimBoard sim;
void   sim_reset(void);
double sim_now_ms(void);
void   sim_advance_ms(double ms);
#endif
