/**
 * @file    arch/cc.h
 * @brief   lwIP compiler/platform glue for arm-none-eabi-gcc (STM32CubeIDE).
 */
#ifndef LWIP_ARCH_CC_H
#define LWIP_ARCH_CC_H

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>

/* Cortex-M7 is little-endian: lwIP's default BYTE_ORDER is already correct. */

/* lwIP random (only used for local ports / ISN) */
#define LWIP_RAND()          ((u32_t)rand())

#define LWIP_PLATFORM_DIAG(x)   do { printf x; } while (0)
#define LWIP_PLATFORM_ASSERT(x) do { printf("lwIP assert: %s (%s:%d)\r\n", x, __FILE__, __LINE__); \
                                     while (1) { } } while (0)

#endif /* LWIP_ARCH_CC_H */
