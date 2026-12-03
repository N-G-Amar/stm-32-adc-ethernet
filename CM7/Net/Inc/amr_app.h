/**
 * @file    amr_app.h
 * @brief   Top-level entry for the AMR CM7 module: Ethernet/lwIP TCP link + power monitor.
 *
 * Already wired into CM7/Core/Src/main.c of this project. In another project,
 * main.c (CM7) needs exactly these four lines:
 *
 *   USER CODE BEGIN 1        eth_mpu_config();          // before the caches are enabled
 *   USER CODE BEGIN SysInit  eth_d2sram_clk_enable();   // after the dual-core boot sync
 *   USER CODE BEGIN 2        amr_app_init();            // after MX_ETH_Init()
 *   while(1) USER CODE 3     amr_app_process();         // every loop, never block long
 *
 * Settings: amr_config.h. Hooks to override: amr_link.h, amr_power.h.
 */
#ifndef AMR_APP_H
#define AMR_APP_H

#include "eth_mpu.h"
#include "net_app.h"
#include "amr_link.h"
#include "amr_power.h"

/** Start the power monitor, lwIP, the LAN8742 PHY and the TCP server. */
void amr_app_init(void);

/** Ethernet RX, lwIP timers, link poll, heartbeat, telemetry, ADC refresh. */
void amr_app_process(void);

#endif /* AMR_APP_H */
