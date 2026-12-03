# Hardware notes: STM32H747I-DISCO

## Pins used by this module

| Function | Pins | Notes |
|---|---|---|
| ETH RMII | PA1 REF_CLK, PA2 MDIO, PA7 CRS_DV, PC1 MDC, PC4 RXD0, PC5 RXD1, PG11 TX_EN, PG12 TXD1, PG13 TXD0 | AF11, very high speed (`CM7/Core/Src/stm32h7xx_hal_msp.c`) |
| Power monitor input | **PF10 = Arduino A1 (CN9) = ADC3_INP6** | set to analog by the driver |
| UART log | PA9 / PA10 (USART1 → ST-LINK virtual COM port) | 115200 8N1 |

## ⚠️ Required board rework: PC1 → ETH_MDC

As shipped, **PC1 drives the digital MEMS microphone**, not the PHY's MDC line. Without MDC the MCU can't talk to the LAN8742 over MDIO, so the Ethernet link never comes up.

| Goal | Solder bridges (UM2411, Ethernet section) |
|---|---|
| **Ethernet only** (the microphone stops working) | **SB8 closed**, **SB21 open** |
| Ethernet *and* microphone (ST's full rework) | open SB21, SB45, R87 · close SB22, SB44, SB17, SB8 |

Missing rework shows on the UART as `LAN8742 PHY not answering on MDIO`, and LD3 never turns on. The power monitor still works without it.
| Internal ADC3 channels | VREFINT, VBAT/4, temperature sensor | no pins. VBAT is tied to +3V3 through SB16 (default), so VBAT/4 reads the 3.3 V rail |

## Voltage divider on A1

```
 rail (+5V / battery +) ── R_TOP ──┬── R_BOT ── GND (common with the board)
                                   ├── A1 (PF10)
                                   └── 100 nF ── GND        (close to the pin)
```

| Rail | R_TOP | R_BOT | Pin voltage at nominal | Full scale (VDDA 3.3 V) |
|---|---|---|---|---|
| +5V on CN8 (default) | 10k | 10k | 2.50 V @ 5.0 V | 6.6 V |
| 3S Li-ion | 33k | 10k | 2.93 V @ 12.6 V | 14.2 V |
| 4S Li-ion | 47k | 10k | 2.95 V @ 16.8 V | 18.8 V |
| 6S Li-ion | 82k | 10k | 2.74 V @ 25.2 V | 30.4 V |

- Use 1% resistors. Their tolerance dominates the overall error, which is about ±1%.
- After changing resistors, set `ADCMON_RTOP_OHMS` and `ADCMON_RBOT_OHMS` in `amr_config.h` to match.
- **Never let the A1 pin go above VDDA (about 3.3 V).** An analog input is not 5 V tolerant.
- For a battery, add a fuse on the divider's top leg.

## Conversion

```
VDDA   = 3.3 V × VREFINT_CAL / raw_vrefint        (VREFINT_CAL: factory word at 0x1FF1E860, taken at 3.3 V)
V_pin  = VDDA × raw / 65535
VEXT   = V_pin × (R_TOP + R_BOT) / R_BOT
V_3V3  = 4 × VDDA × raw_vbat / 65535
```

Every value is scaled by the *measured* VDDA. A drifting regulator (for example 3.22 V) therefore doesn't shift the readings, whereas assuming 3.3 V would give about 2% error.

## ADC3 setup the driver applies

| Setting | Value | Why |
|---|---|---|
| Kernel clock | CLKP = **HSE 25 MHz ÷2 → 12.5 MHz** if HSE is running (this project), otherwise HSI 64 MHz ÷4 → 16 MHz (HSI is switched on if needed) | independent of the core and Ethernet PLLs; this project's `SystemClock_Config` turns HSI **off**, so the driver never assumes it |
| Resolution | 16-bit | matches the 16-bit factory calibration words |
| Sampling time | 387.5 cycles (24–62 µs) | above the minimum for VREFINT (4.3 µs) and the temperature sensor (9 µs); suits a 5k divider source |
| Calibration | offset + linearity, single-ended, once at init | |
| Averaging | 8 samples per channel | refresh blocks about 2 ms (every 100 ms by default) |
| Conversion method | polled, one channel per conversion | no DMA/BDMA, so no extra MPU or cache regions and nothing shared with the ETH buffers |

## Power and jumpers (UM2411)

- **5 V input** is selected with JP6. Options: STLINK USB (CN2), USB HS (CN1), VIN on CN8 pin 8 (E5V; 6–9 V per the manual's power section), or external USB 5V (CN14).
- **SMPS is the default.** This project selects it at startup (`USE_PWR_DIRECT_SMPS_SUPPLY`, as in ST's DISCO examples).
- **A4 and A5** are routed to ADC (PC2_C, PC3_C) by default; SB6/SB23 select this. They aren't used here.
