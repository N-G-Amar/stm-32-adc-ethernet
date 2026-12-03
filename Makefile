# =============================================================================
#  stm-32-ethernet — command-line build (alternative to STM32CubeIDE)
#
#  make            -> build/CM7/AMR_Ethernet_CM7.{elf,hex,bin} + build/CM4/...
#  make flash      -> program both cores with STM32CubeProgrammer CLI
#  make test       -> PC tests, no board: ADC simulation + client <-> firmware e2e (gcc + python3)
#  make server     -> firmware link + power code running on the PC, 127.0.0.1:55000
#  make clean
#
#  Needs arm-none-eabi-gcc (GNU Arm Embedded / STM32CubeIDE's bundled one) on PATH.
# =============================================================================
PREFIX ?= arm-none-eabi-
CC      = $(PREFIX)gcc
OBJCOPY = $(PREFIX)objcopy
SIZE    = $(PREFIX)size
BUILD  ?= build
OPT    ?= -Og -g3

# ---------------- shared ----------------
HAL_DIR  = Drivers/STM32H7xx_HAL_Driver
LWIP_DIR = Middlewares/Third_Party/LwIP/src
HAL_SRC  = $(wildcard $(HAL_DIR)/Src/*.c)
LWIP_SRC = $(wildcard $(LWIP_DIR)/core/*.c) $(wildcard $(LWIP_DIR)/core/ipv4/*.c) $(LWIP_DIR)/netif/ethernet.c
COMMON_INC = -IDrivers/CMSIS/Include -IDrivers/CMSIS/Device/ST/STM32H7xx/Include -I$(HAL_DIR)/Inc
COMMON_DEF = -DUSE_HAL_DRIVER -DSTM32H747xx -DUSE_PWR_DIRECT_SMPS_SUPPLY
CFLAGS_COMMON = -std=gnu11 $(OPT) -Wall -ffunction-sections -fdata-sections -fstack-usage -MMD -MP
LDFLAGS_COMMON = --specs=nano.specs -Wl,--gc-sections -Wl,--start-group -lc -lm -Wl,--end-group

# ---------------- CM7 ----------------
CM7_MCU  = -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard
CM7_SRC  = $(wildcard CM7/Core/Src/*.c) $(wildcard CM7/Net/Src/*.c) Common/Src/system_stm32h7xx.c $(HAL_SRC) $(LWIP_SRC)
CM7_ASM  = CM7/Core/Startup/startup_stm32h747xihx.s
CM7_INC  = -ICM7/Core/Inc -ICM7/Net/Inc $(COMMON_INC) -I$(LWIP_DIR)/include
CM7_OBJ  = $(addprefix $(BUILD)/CM7/,$(CM7_SRC:.c=.o)) $(addprefix $(BUILD)/CM7/,$(CM7_ASM:.s=.o))
CM7_ELF  = $(BUILD)/CM7/AMR_Ethernet_CM7.elf

# ---------------- CM4 ----------------
CM4_MCU  = -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
CM4_SRC  = $(wildcard CM4/Core/Src/*.c) Common/Src/system_stm32h7xx.c $(HAL_SRC)
CM4_ASM  = CM4/Core/Startup/startup_stm32h747xihx.s
CM4_INC  = -ICM4/Core/Inc $(COMMON_INC)
CM4_OBJ  = $(addprefix $(BUILD)/CM4/,$(CM4_SRC:.c=.o)) $(addprefix $(BUILD)/CM4/,$(CM4_ASM:.s=.o))
CM4_ELF  = $(BUILD)/CM4/AMR_Ethernet_CM4.elf

all: $(CM7_ELF) $(CM4_ELF)

$(BUILD)/CM7/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) -c $(CM7_MCU) $(CFLAGS_COMMON) $(COMMON_DEF) -DCORE_CM7 $(CM7_INC) $< -o $@
$(BUILD)/CM7/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) -c $(CM7_MCU) -x assembler-with-cpp $< -o $@
$(CM7_ELF): $(CM7_OBJ) CM7/STM32H747XIHX_FLASH.ld
	$(CC) $(CM7_MCU) $(CM7_OBJ) -TCM7/STM32H747XIHX_FLASH.ld $(LDFLAGS_COMMON) -Wl,-Map=$(BUILD)/CM7/AMR_Ethernet_CM7.map -o $@
	$(OBJCOPY) -O ihex $@ $(@:.elf=.hex)
	$(OBJCOPY) -O binary $@ $(@:.elf=.bin)
	$(SIZE) $@

$(BUILD)/CM4/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) -c $(CM4_MCU) $(CFLAGS_COMMON) $(COMMON_DEF) -DCORE_CM4 $(CM4_INC) $< -o $@
$(BUILD)/CM4/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) -c $(CM4_MCU) -x assembler-with-cpp $< -o $@
$(CM4_ELF): $(CM4_OBJ) CM4/STM32H747XIHX_FLASH.ld
	$(CC) $(CM4_MCU) $(CM4_OBJ) -TCM4/STM32H747XIHX_FLASH.ld $(LDFLAGS_COMMON) -Wl,-Map=$(BUILD)/CM4/AMR_Ethernet_CM4.map -o $@
	$(OBJCOPY) -O ihex $@ $(@:.elf=.hex)
	$(OBJCOPY) -O binary $@ $(@:.elf=.bin)
	$(SIZE) $@

flash: all
	STM32_Programmer_CLI -c port=SWD -w $(CM7_ELF) -w $(CM4_ELF) -rst

test:
	$(MAKE) -C test test

server:
	$(MAKE) -C test host_server && ./test/host_server

clean:
	rm -rf $(BUILD)
	$(MAKE) -C test clean

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
.PHONY: all flash test server clean
