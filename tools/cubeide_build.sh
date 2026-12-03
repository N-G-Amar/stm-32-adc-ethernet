#!/usr/bin/env bash
# Emulates the STM32CubeIDE managed build for one core, without CubeIDE:
# compiles exactly what CubeIDE compiles (every .c under <core>/ plus the linked
# resources in <core>/.project) with its Debug (-O0) / Release (-Os) flags, then links.
# Catches a source file the Makefile builds but the CubeIDE project would miss.
#   usage: tools/cubeide_build.sh CM7|CM4 -O0|-Os      (run from the repo root)
set -euo pipefail
cd "$(dirname "$0")/.."
CORE=$1; OPT=$2; OUT=build/cubeide/$CORE$OPT; rm -rf $OUT; mkdir -p $OUT
if [ $CORE = CM7 ]; then MCU="-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard"; DEF="-DCORE_CM7"
  INC="-ICM7/Core/Inc -ICM7/Net/Inc -IMiddlewares/Third_Party/LwIP/src/include"
else MCU="-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard"; DEF="-DCORE_CM4"; INC="-ICM4/Core/Inc"; fi
INC="$INC -IDrivers/CMSIS/Include -IDrivers/CMSIS/Device/ST/STM32H7xx/Include -IDrivers/STM32H7xx_HAL_Driver/Inc"
LINKED=$(python3 -c "
import re;s=open('$CORE/.project').read()
for u in re.findall(r'PARENT-1-PROJECT_LOC/([^<]+\.c)</locationURI>',s): print(u)")
SRC="$(find $CORE -name '*.c') $LINKED"
objs=()
for f in $SRC; do o=$OUT/$(echo $f | tr / _).o
  arm-none-eabi-gcc $MCU -std=gnu11 $OPT -g3 -Wall -ffunction-sections -fdata-sections -DUSE_HAL_DRIVER -DSTM32H747xx -DUSE_PWR_DIRECT_SMPS_SUPPLY $DEF $INC -c $f -o $o 2>&1 | grep -E "warning|error" || true
  objs+=($o); done
arm-none-eabi-gcc $MCU -x assembler-with-cpp -c $(find $CORE -name '*.s') -o $OUT/startup.o; objs+=($OUT/startup.o)
arm-none-eabi-gcc $MCU -T$CORE/STM32H747XIHX_FLASH.ld --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections "${objs[@]}" -lc -lm -o $OUT/fw.elf 2>&1 | grep -v "not implemented\|garbage collection\|in function" || true
[ -f $OUT/fw.elf ] && echo "$CORE $OPT: $(echo $SRC | wc -w) files, linked OK ($(arm-none-eabi-size $OUT/fw.elf | awk 'NR==2{print $1" B text"}'))" || { echo "$CORE $OPT: LINK FAILED"; exit 1; }
