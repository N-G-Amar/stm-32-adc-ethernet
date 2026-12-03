/**
 * @file    amr_config.h
 * @brief   The ONE settings file for the AMR firmware module (STM32H747I-DISCO, CM7):
 *          network, safety, telemetry and power monitoring.
 *
 * Every value has a working default. A fresh clone builds and runs without edits.
 * Any setting can also be overridden from the compiler command line (-DNAME=value).
 *
 * PC = TCP client, STM32 = TCP server.
 * Default: direct cable PC <-> board, static IPs.
 *   STM32 : 192.168.1.10 : 5000
 *   PC    : 192.168.1.100 / 255.255.255.0  (set manually on the PC NIC)
 */
#ifndef AMR_CONFIG_H
#define AMR_CONFIG_H

/* ---------------- IP configuration ---------------- */
#ifndef NET_USE_DHCP
#define NET_USE_DHCP            0       /* 1 = get IP from router, 0 = static below */
#endif

#ifndef NET_IP_ADDR0
#define NET_IP_ADDR0            192
#endif
#ifndef NET_IP_ADDR1
#define NET_IP_ADDR1            168
#endif
#ifndef NET_IP_ADDR2
#define NET_IP_ADDR2            1
#endif
#ifndef NET_IP_ADDR3
#define NET_IP_ADDR3            10
#endif

#ifndef NET_NETMASK0
#define NET_NETMASK0            255
#endif
#ifndef NET_NETMASK1
#define NET_NETMASK1            255
#endif
#ifndef NET_NETMASK2
#define NET_NETMASK2            255
#endif
#ifndef NET_NETMASK3
#define NET_NETMASK3            0
#endif

#ifndef NET_GW_ADDR0
#define NET_GW_ADDR0            192
#endif
#ifndef NET_GW_ADDR1
#define NET_GW_ADDR1            168
#endif
#ifndef NET_GW_ADDR2
#define NET_GW_ADDR2            1
#endif
#ifndef NET_GW_ADDR3
#define NET_GW_ADDR3            1
#endif

/* ---------------- TCP server ---------------- */
#ifndef AMR_TCP_PORT
#define AMR_TCP_PORT            5000u
#endif

/* If no valid frame arrives from the PC for this long, amr_on_comm_timeout()
 * fires (stop the motors!). Set 0 to disable. The PC client sends CMD_VEL or
 * PING faster than this as a heartbeat. */
#ifndef AMR_CMD_TIMEOUT_MS
#define AMR_CMD_TIMEOUT_MS      500u
#endif

/* TCP keepalive: detects a PC that vanished without FIN (cable pulled, crash). */
#ifndef AMR_KEEPALIVE_IDLE_MS
#define AMR_KEEPALIVE_IDLE_MS   2000u
#endif
#ifndef AMR_KEEPALIVE_INTVL_MS
#define AMR_KEEPALIVE_INTVL_MS  1000u
#endif
#ifndef AMR_KEEPALIVE_CNT
#define AMR_KEEPALIVE_CNT       3u
#endif

/* ---------------- Polling ---------------- */
#ifndef NET_LINK_POLL_MS
#define NET_LINK_POLL_MS        100u    /* PHY link check period */
#endif

/* ---------------- Memory map (must match linker + MPU) ----------------
 * D2 SRAM1 0x30000000 128K : left for CM4 (its 0x10000000 alias)
 * D2 SRAM2 0x30020000 128K : lwIP heap        (MPU: normal, non-cacheable)
 * D2 SRAM3 0x30040000  32K : ETH descriptors (first 256 B, MPU: device)
 *                            + RX buffer pool (MPU: normal, non-cacheable)
 */
#ifndef NET_LWIP_HEAP_ADDR
#define NET_LWIP_HEAP_ADDR      0x30020000UL
#endif
#ifndef NET_LWIP_HEAP_SIZE
#define NET_LWIP_HEAP_SIZE      (128UL * 1024UL)
#endif
#ifndef NET_ETH_RAM_ADDR
#define NET_ETH_RAM_ADDR        0x30040000UL
#endif
#ifndef NET_ETH_RAM_SIZE
#define NET_ETH_RAM_SIZE        (32UL * 1024UL)
#endif

/* Rx buffers handed to the ETH DMA (zero-copy pbufs) */
#ifndef ETH_RX_BUFFER_SIZE
#define ETH_RX_BUFFER_SIZE      1536u
#endif
#ifndef ETH_RX_BUFFER_CNT
#define ETH_RX_BUFFER_CNT       12u
#endif

/* Blocking TX timeout */
#ifndef ETH_TX_TIMEOUT_MS
#define ETH_TX_TIMEOUT_MS       20u
#endif

/* ---------------- Power monitor (ADC3) ----------------
 * Reports VDDA, +3V3, an external rail on Arduino A1 (PF10) and the die temperature
 * inside every STATUS / TELEMETRY frame. The driver configures ADC3 itself:
 * nothing to enable in CubeMX.                                                    */
#ifndef AMR_POWER_ENABLE
#define AMR_POWER_ENABLE        1       /* 0 = drop the ADC code entirely           */
#endif
#ifndef AMR_POWER_PERIOD_MS
#define AMR_POWER_PERIOD_MS     100u    /* refresh rate; ~1.6 ms blocking each time */
#endif

/* Divider on A1:  rail -- R_TOP --+-- R_BOT -- GND,  A1 + 100 nF to GND.
 *   +5V rail  (default): 10k / 10k    3S Li-ion: 33k / 10k    6S: 82k / 10k   */
#ifndef ADCMON_RTOP_OHMS
#define ADCMON_RTOP_OHMS        10000.0f
#endif
#ifndef ADCMON_RBOT_OHMS
#define ADCMON_RBOT_OHMS        10000.0f
#endif
#ifndef ADCMON_EXT_CHANNEL_USED
#define ADCMON_EXT_CHANNEL_USED 1       /* 0 = nothing wired to A1                  */
#endif

/* Low-voltage alarm on the A1 rail: below this the AMR_PWR_LOW flag is set and
 * amr_on_low_voltage() is called once. 0 = disabled. 3S pack example: 10.5f    */
#ifndef AMR_VEXT_LOW_V
#define AMR_VEXT_LOW_V          0.0f
#endif

#endif /* AMR_CONFIG_H */
