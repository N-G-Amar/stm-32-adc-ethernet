#!/usr/bin/env bash
# Full ARM build + link check of the AMR CM7 module (what CI runs).
#   - compiles firmware/amr/Src/*.c with -Wall -Wextra -Werror for Cortex-M7
#   - builds lwIP 2.1.3 (git submodule) and the needed ST HAL drivers
#   - links a CM7 image with firmware/linker/eth_sections.ld and checks the ETH layout
# Needs: arm-none-eabi-gcc (Ubuntu: apt install gcc-arm-none-eabi libnewlib-arm-none-eabi), git.
# ST HAL / CMSIS are fetched at pinned tags into build/deps (not committed).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/arm"
DEPS="$ROOT/build/deps"
CC=arm-none-eabi-gcc

HAL_TAG=v1.11.7
CMSIS_DEV_TAG=v1.10.8
CMSIS_CORE_TAG=v5.9.0_20250520

fetch() {  # repo tag dir
    [ -d "$DEPS/$3" ] && return
    git -c advice.detachedHead=false clone -q --depth 1 --branch "$2" \
        "https://github.com/STMicroelectronics/$1.git" "$DEPS/$3"
}

mkdir -p "$DEPS" "$OUT/obj"
fetch stm32h7xx_hal_driver "$HAL_TAG"        hal
fetch cmsis_device_h7      "$CMSIS_DEV_TAG"  cmsis_dev
fetch cmsis_core           "$CMSIS_CORE_TAG" cmsis_core

LWIP="$ROOT/third_party/lwip"
[ -f "$LWIP/src/core/init.c" ] || "$ROOT/tools/fetch_lwip.sh"

CORE_INC="$(dirname "$(find "$DEPS/cmsis_core" -name core_cm7.h | head -1)")"
ARCH="-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard"
DEFS="-DSTM32H747xx -DCORE_CM7 -DUSE_HAL_DRIVER"
INCS="-I$ROOT/firmware/amr/Config -I$ROOT/firmware/amr/Inc -I$LWIP/src/include \
      -I$ROOT/tools/ci -I$DEPS/hal/Inc -I$DEPS/cmsis_dev/Include -I$CORE_INC"
BASE="$ARCH $DEFS $INCS -std=gnu11 -O2 -g -ffunction-sections -fdata-sections"

objs=()
cc() {  # file extra-flags
    local o="$OUT/obj/$(echo "$1" | sed "s#$ROOT/##; s#/#_#g").o"
    $CC $BASE $2 -c "$1" -o "$o"
    objs+=("$o")
}

echo "== AMR module (strict warnings) =="
for f in "$ROOT"/firmware/amr/Src/*.c "$ROOT"/tools/ci/link_test_main.c; do
    echo "   $(basename "$f")"
    cc "$f" "-Wall -Wextra -Werror"
done

echo "== lwIP 2.1.3 =="
for f in "$LWIP"/src/core/*.c "$LWIP"/src/core/ipv4/*.c "$LWIP"/src/netif/ethernet.c; do cc "$f" "-w"; done

echo "== ST HAL ($HAL_TAG) + CMSIS ($CMSIS_DEV_TAG) =="
for m in hal hal_cortex hal_rcc hal_rcc_ex hal_pwr hal_pwr_ex hal_gpio hal_eth hal_eth_ex \
         hal_adc hal_adc_ex hal_dma hal_mdma; do
    cc "$DEPS/hal/Src/stm32h7xx_$m.c" "-w"
done
cc "$DEPS/cmsis_dev/Source/Templates/system_stm32h7xx_dualcore_boot_cm4_cm7.c" "-w"
$CC $ARCH -c "$DEPS/cmsis_dev/Source/Templates/gcc/startup_stm32h747xx.s" -o "$OUT/obj/startup.o"
objs+=("$OUT/obj/startup.o")

# CubeIDE-style CM7 linker script: ST template + RAM_D2 + our ETH block
LD="$OUT/STM32H747XI_CM7_test.ld"
sed -e '/^RAM (xrw)/a RAM_D2 (xrw)    : ORIGIN = 0x30000000, LENGTH = 288K' \
    "$DEPS/cmsis_dev/Source/Templates/gcc/linker/stm32h747xx_flash_CM7.ld" \
  | awk -v inc="$ROOT/firmware/linker/eth_sections.ld" '
      { lines[NR] = $0 } /^}/ { last = NR }
      END { for (i = 1; i <= NR; i++) { if (i == last) print "  INCLUDE \"" inc "\""; print lines[i] } }' > "$LD"

echo "== link =="
$CC $ARCH -T"$LD" -Wl,--gc-sections -Wl,-Map="$OUT/amr_cm7.map" --specs=nano.specs --specs=nosys.specs \
    "${objs[@]}" -o "$OUT/amr_cm7.elf" -lm 2>&1 \
  | { grep -v -e "is not implemented and will always fail" -e "does not take linker garbage collection" \
              -e "in function \`_" || true; }
[ -f "$OUT/amr_cm7.elf" ] || { echo "link failed"; exit 1; }

arm-none-eabi-size "$OUT/amr_cm7.elf"

echo "== ETH memory layout =="
sym() { arm-none-eabi-nm "$OUT/amr_cm7.elf" | awk -v s="$1" '$3==s {print "0x"$1}'; }
fail=0
check() {  # name actual expected
    if [ "$2" = "$3" ]; then echo "   OK   $1 @ $2"; else echo "   FAIL $1 @ $2 (expected $3)"; fail=1; fi
}
check DMARxDscrTab "$(sym DMARxDscrTab)" 0x30040000
check DMATxDscrTab "$(sym DMATxDscrTab)" 0x30040060
check RX_POOL      "$(sym memp_memory_RX_POOL_base)" 0x30040100
echo "   power monitor linked: $(sym AdcMon_Init | grep -q . && echo yes || echo NO)"
sym AdcMon_Init | grep -q . || fail=1

echo "== AMR_POWER_ENABLE=0 variant compiles =="
for f in amr_power.c amr_link.c amr_app.c; do
    $CC $BASE -Wall -Wextra -Werror -DAMR_POWER_ENABLE=0 -c "$ROOT/firmware/amr/Src/$f" -o /dev/null && echo "   OK   $f"
done
[ $fail = 0 ] && echo "ARM BUILD: PASS" || echo "ARM BUILD: FAIL"
exit $fail
