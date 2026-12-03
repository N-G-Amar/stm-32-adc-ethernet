# PC-side tests. No board, no ARM toolchain needed: any gcc/clang + python3.
#   make            -> build everything and run all tests
#   make host_server  -> just the firmware-on-PC server (for client development)
CC      ?= gcc
FW      := ../firmware/amr
CFLAGS  := -std=gnu11 -O1 -g -Wall -Wextra -Werror \
           -Isim/hal -Isim -Istubs -I$(FW)/Config -I$(FW)/Inc

# The host server runs with a low-voltage threshold so the alarm path can be tested.
HOST_DEFS := -DSIM_EXTERNAL_TICK -DAMR_VEXT_LOW_V=4.5f

HOST_SRC := host_server.c sim/sim_board.c \
            $(FW)/Src/amr_link.c $(FW)/Src/amr_proto.c $(FW)/Src/amr_power.c $(FW)/Src/adc_monitor.c
ADC_SRC  := sim/test_adc_monitor.c sim/sim_board.c $(FW)/Src/adc_monitor.c

.PHONY: all test unit e2e clean
all: test

host_server: $(HOST_SRC) $(wildcard $(FW)/Inc/*.h $(FW)/Config/*.h)
	$(CC) $(CFLAGS) $(HOST_DEFS) -o $@ $(HOST_SRC) -lm

adc_sim_5v: $(ADC_SRC)
	$(CC) $(CFLAGS) -o $@ $(ADC_SRC) -lm

adc_sim_batt: $(ADC_SRC)
	$(CC) $(CFLAGS) -DBATTERY_BUILD -DADCMON_RTOP_OHMS=33000.0f -DADCMON_RBOT_OHMS=10000.0f -o $@ $(ADC_SRC) -lm

unit: adc_sim_5v adc_sim_batt
	./adc_sim_5v
	./adc_sim_batt

e2e: host_server
	python3 test_e2e.py -v

test: unit e2e
	@echo "ALL TESTS PASSED"

clean:
	rm -f host_server adc_sim_5v adc_sim_batt
