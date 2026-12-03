# stm-32-adc-ethernet: AMR Processor PC ⇄ STM32H747I-DISCO over Ethernet, with power monitoring

![CI](../../actions/workflows/ci.yml/badge.svg)

A complete dual-core STM32CubeIDE project: clone it, import it, build it, flash it, and it runs. Nothing to configure.

| | |
|---|---|
| **Board** | STM32H747I-DISCO / -DISC1 (STM32H747XIH6, Cortex-M7 + Cortex-M4) |
| **Ethernet** | LAN8742A over RMII, auto-negotiation and auto-MDIX (a direct cable to the PC works) |
| **Stack** | lwIP 2.1.3, bare-metal (`NO_SYS=1`), raw TCP API, bundled: nothing to install |
| **Roles** | **STM32 = TCP server** at `192.168.1.10:5000`, **PC = client** (`PC/amr_client.py`) |
| **Power monitor** | ADC3, 16-bit, factory-calibrated: **VDDA, +3V3, VEXT** (battery or 5 V on Arduino **A1**), **MCU temperature**, sent with every STATUS / TELEMETRY message |
| **Cores** | CM7: clocks, MPU/cache, networking, power monitor. CM4: woken after init, free for motor control |

> **Status:** both cores build with zero warnings, from the Makefile and with the exact files and flags of the CubeIDE projects (Debug and Release). This is checked on every push. The ADC driver passes a simulation of the STM32H747's ADC3, and the protocol + power code pass 13 end-to-end tests against the PC client. **It has not been run on a physical board yet.** Section 5 is the first power-up checklist.

---

## 1. ⚠️ Board hardware modification (required for Ethernet)

As shipped, the DISCO board routes **PC1** to the digital MEMS microphone. The Ethernet PHY needs PC1 as **ETH_MDC**. Without it, the MCU cannot talk to the PHY over MDIO, so the link never comes up.

| Goal | Solder bridges (see UM2411, Ethernet section) |
|---|---|
| **Minimum, Ethernet only** (the microphone stops working) | **SB8 → closed (ON)**, **SB21 → open (OFF)** |
| ST's full rework (Ethernet *and* the microphone, rerouted) | open **SB21, SB45, R87** · close **SB22, SB44, SB17, SB8** |

If this rework is missing, the UART log prints `LAN8742 PHY not answering on MDIO`, and LD3 (link) never turns on. The power monitor works either way.

## 2. Quick start

```text
1. git clone https://github.com/N-G-Amar/stm-32-adc-ethernet
2. STM32CubeIDE → File → Import → General → Existing Projects into Workspace
      Root directory: the cloned folder
      ✔ Search for nested projects
      → imports AMR_Ethernet, AMR_Ethernet_CM7, AMR_Ethernet_CM4
      (leave "Copy projects into workspace" UNCHECKED: the projects use relative links)
3. Build AMR_Ethernet_CM7 and AMR_Ethernet_CM4 (hammer icon, Debug or Release)
4. Flash both cores (see section 3)
5. Plug a cable from the DISCO RJ45 into the PC
6. Set the PC NIC to 192.168.1.100 / 255.255.255.0
7. ping 192.168.1.10
8. python PC/amr_client.py status
9. python PC/amr_client.py power
```

**Don't want to build?** `prebuilt/` holds ready-made `.elf`/`.hex` images for both cores, built from this tree.

The command-line build gives the same result:

```bash
make            # build/CM7/AMR_Ethernet_CM7.{elf,hex,bin}  build/CM4/AMR_Ethernet_CM4.{elf,hex,bin}
make flash      # needs STM32_Programmer_CLI on PATH
make test       # PC tests, no board (gcc + python3)
make server     # the firmware's link + power code on your PC, for client development
```

You need `arm-none-eabi-gcc` on your PATH. On Linux, install `gcc-arm-none-eabi libnewlib-arm-none-eabi`; CubeIDE also ships its own copy.

## 3. Flashing a dual-core board

The CM7 image goes to flash bank 1 (`0x08000000`) and the CM4 image to bank 2 (`0x08100000`). You need to program both. Pick one of these:

* **STM32CubeProgrammer (simplest):** connect over ST-LINK, open `AMR_Ethernet_CM7.elf` and click *Download*. Then open `AMR_Ethernet_CM4.elf` and click *Download*. Then reset the board.
* **CubeIDE debug session:** in the `AMR_Ethernet_CM7` debug configuration, go to *Startup* → *Add…*, pick project `AMR_Ethernet_CM4`, tick *Download* and untick *Load symbols*. After that, one launch programs both cores.
* **CLI:** run `make flash`.

The default DISCO option bytes boot both cores. The CM7 never waits for the CM4, so networking still comes up even if the CM4 image is missing.

## 4. What runs where

```
CM4 boots ─► arms HSEM0 notification ─► STOP  ············► wakes ─► HAL_Init ─► blinks LD2
CM7 boots ─► MPU (+ETH regions) ─► I/D-cache ─► HAL ─► 400 MHz ─► GPIO ─► release HSEM0 ─┘
          ─► USART1 log ─► MX_ETH_Init (RMII, MAC from UID)
          ─► amr_app_init(): ADC3 power monitor (calibrate, first reading → UART) ─► lwIP + LAN8742 ─► TCP :5000
          ─► loop: amr_app_process()  (RX, lwIP timers, link poll, heartbeat, telemetry, ADC refresh every 100 ms)
```

| LED | Meaning |
|---|---|
| LD1 | CM7 heartbeat (1 Hz). Blinks fast if `Error_Handler()` was hit |
| LD2 | CM4 heartbeat (2 Hz) |
| LD3 | Ethernet link up (PHY reports 10/100) |
| LD4 | A PC client is connected |

**UART log:** ST-LINK virtual COM port (USART1 on PA9/PA10), **115200 8N1**. At boot it prints, for example:
```
=== AMR Ethernet | STM32H747I-DISCO CM7 @ 400 MHz ===
MAC 00:80:E1:xx:xx:xx  IP 192.168.1.10  TCP port 5000
[pwr] VDDA 3.301 V  +3V3 3.298 V  VEXT 5.012 V  MCU 38.5 C
```

**Clock:** HSE 25 MHz → PLL1 → 400 MHz SYSCLK, 200 MHz AXI/AHB, 100 MHz APB, VOS1, direct SMPS supply (same as ST's DISCO examples). HSI is switched off. The ADC therefore runs from **HSE ÷ 2 = 12.5 MHz** through the CLKP mux, independent of the PLLs.

**Pins:**

| Signal | Pin | Signal | Pin | Signal | Pin |
|---|---|---|---|---|---|
| ETH REF_CLK | PA1 | ETH MDIO | PA2 | ETH CRS_DV | PA7 |
| ETH MDC | PC1 (needs SB8/SB21, section 1) | ETH RXD0 | PC4 | ETH RXD1 | PC5 |
| ETH TX_EN | PG11 | ETH TXD1 | PG12 | ETH TXD0 | PG13 |
| **VEXT input** | **PF10 = Arduino A1 (ADC3_INP6)** | UART TX/RX | PA9 / PA10 | | |

### Memory map (already wired into the linker scripts and the MPU)

| Region | Use | MPU |
|---|---|---|
| DTCM `0x20000000` 128K | CM7 `.data`/`.bss`/heap/stack | default |
| D2 SRAM1 `0x30000000` (= CM4 `0x10000000`) 128K | **CM4 RAM** (the CM4 linker script is limited to 128K) | — |
| D2 SRAM2 `0x30020000` 128K | lwIP heap (`LWIP_RAM_HEAP_POINTER`) | region 13, non-cacheable |
| D2 SRAM3 `0x30040000` 256 B | ETH DMA descriptors | region 15, device |
| D2 SRAM3 `0x30040100` ~19K | ETH RX zero-copy buffers | region 14, non-cacheable |
| D3 SRAM `0x38000000` 64K | free: use it for a CM7↔CM4 mailbox | — |

The power monitor uses polled ADC3 (no DMA), so it adds no memory regions. Linker `ASSERT`s fail the build if the Ethernet buffers outgrow their regions.

## 5. First power-up checklist

1. **The UART log appears** (`=== AMR Ethernet | ... @ 400 MHz ===`). This confirms the clocks and power are OK.
2. **The `[pwr]` line shows VDDA and +3V3 at about 3.30 V.** This confirms ADC3 and its calibration work. With nothing wired to A1, VEXT reads about 0 V.
3. **LD3 turns on after you plug in the cable.** This confirms the PHY and MDIO work. If the log says `PHY not answering`, see section 1.
4. **`ping 192.168.1.10` replies.** This confirms the MAC, DMA, MPU and lwIP work.
5. **`python PC/amr_client.py status` shows `link_str 100M-FD` and `proto_ver 2`, and LD4 turns on.** This confirms TCP works.
6. **Wire the A1 divider (section 6)** and compare `python PC/amr_client.py power` with a multimeter. They should agree within about 1%.

## 6. Power monitor

| Reading | Source | Hardware |
|---|---|---|
| `vdda_v` | VREFINT + factory calibration word | none |
| `v3v3_v` | VBAT/4 channel (VBAT is tied to +3V3 by SB16) | none |
| `vext_v` | **Arduino A1 (PF10)** through a resistor divider | 2 resistors + 100 nF |
| `mcu_temp_c` | internal temperature sensor, two-point factory calibration | none |

```
 rail (+5V / battery +) ── R_TOP ──┬── R_BOT ── GND (common with the board)
                                   ├── A1 (PF10)
                                   └── 100 nF ── GND
```

| Rail | R_TOP | R_BOT | Full scale |
|---|---|---|---|
| +5V on CN8 (**default**) | 10k | 10k | 6.6 V |
| 3S Li-ion | 33k | 10k | 14.2 V |
| 4S Li-ion | 47k | 10k | 18.8 V |
| 6S Li-ion | 82k | 10k | 30.4 V |

- **Changing resistors:** after you fit different ones, set `ADCMON_RTOP_OHMS` / `ADCMON_RBOT_OHMS` in `CM7/Net/Inc/amr_config.h` to match and rebuild.
- **Low-battery alarm:** set `AMR_VEXT_LOW_V` (for example `10.5f` for 3S). When VEXT drops below it, `amr_on_low_voltage()` in `main.c` is called once and the `low-voltage` flag goes to the PC. It re-arms once VEXT recovers by 0.2 V.
- **Accuracy:** every reading is scaled by the *measured* VDDA, so a drifting 3.3 V regulator doesn't skew it. Expect about ±1%, set mainly by the resistor tolerance.
- **Never put more than about 3.3 V on the A1 pin itself.**

Wiring details are in [`docs/hardware.md`](docs/hardware.md).

## 7. PC client and protocol

```bash
python PC/amr_client.py --ip 192.168.1.10 ping -n 500
python PC/amr_client.py status
python PC/amr_client.py power --watch 10                      # VDDA / +3V3 / VEXT / MCU temp
python PC/amr_client.py vel 0.3 0.0 --rate 20 --duration 5    # streaming CMD_VEL = heartbeat
python PC/amr_client.py telemetry --period 50 --duration 3    # includes vext / 3v3 / temp
python PC/amr_client.py estop on
```

As a library, for example in a ROS 2 node:
```python
from amr_client import AmrClient
with AmrClient("192.168.1.10") as amr:
    amr.on_telemetry = lambda s: print(s["vext_v"], s["power_str"])
    amr.set_telemetry(100)
    amr.cmd_vel(0.2, 0.1)
```

**Frame:** `AA 55 | ID | SEQ | LEN u16 LE | PAYLOAD | CRC16-CCITT-FALSE LE (over ID..PAYLOAD)`

| ID | Dir | Payload | Reply |
|---|---|---|---|
| 0x01 PING | PC→MCU | ≤256 B | 0x81 PONG (echo) |
| 0x10 CMD_VEL | PC→MCU | float v [m/s], float w [rad/s] | 0x90 ACK / 0xFF NACK (length, e-stop, range, NaN) |
| 0x11 ESTOP | PC→MCU | u8 1=on, 0=off | ACK |
| 0x20 GET_STATUS | PC→MCU | — | 0xA0 STATUS (`amr_status_t`, 48 B) |
| 0x21 SET_TELEMETRY | PC→MCU | u16 period_ms (0 = off, min 10) | ACK, then 0xB0 TELEMETRY (`amr_status_t`) pushed periodically |

**`amr_status_t`, protocol v2 (48 B, little-endian):**

| Bytes | Fields |
|---|---|
| 0–15 | `u32` uptime_ms, `u32` rx_frames, `u32` crc_errors, `u32` tx_drops |
| 16–23 | `f32` v_cmd, `f32` w_cmd |
| 24–27 | `u8` estop, `u8` comm_timeout, `u8` link, `u8` proto_ver (= 2) |
| 28–43 | `f32` vdda_v, `f32` v3v3_v, `f32` vext_v, `f32` mcu_temp_c |
| 44 | `u8` power_flags |
| 45–47 | padding |

`power_flags` bits:

| Bit | Name | Meaning |
|---|---|---|
| `0x01` | valid | the power values are a real measurement |
| `0x02` | vext-over-range | A1 is at full scale, so VEXT is a lower bound |
| `0x04` | low-voltage | VEXT < `AMR_VEXT_LOW_V` |
| `0x08` | adc-fault | a conversion failed; the values are 0 |

Old v1 firmware sent only the first 28 bytes; the client decodes both versions.

**Safety:**
- **Heartbeat:** if no valid frame arrives within 500 ms, velocity is forced to 0 and `amr_on_comm_timeout()` runs.
- **Disconnect:** a client disconnect also stops motion.
- **Dead PC:** TCP keepalive detects a pulled cable within about 5 s.
- **Limits:** velocity limits are enforced on the MCU.

## 8. Where to put your code

* **Settings, all in one file:** `CM7/Net/Inc/amr_config.h`. It holds the IP, port, heartbeat timeout, keepalive, power refresh rate, divider values and low-voltage threshold. Every value has a working default.
* **Motor commands:** `CM7/Core/Src/main.c` → `amr_on_cmd_vel()`. Either drive the motors directly, or write `{v, w}` to D3 SRAM and notify the CM4 through an HSEM.
* **Battery handling:** `amr_on_low_voltage()` in the same file. Read live values anywhere with `amr_power_get()`.
* **CM4 control loop:** `CM4/Core/Src/main.c`, inside `USER CODE BEGIN 3`.
* **Keep `amr_app_process()` running every few ms.** Never block the CM7 main loop. An ADC refresh takes about 2 ms every 100 ms.

## 9. Testing without a board

| Command | What it checks |
|---|---|
| `make test` | **ADC3 simulation** of the STM32H747: the unchanged `adc_monitor.c` against modelled calibration words, noise, clipping, timing, oscillator state and HAL rules. It covers 9 scenarios plus 3 battery cases: accuracy, VDDA drift, over-range, timeout, HSE-only (this project), HSI-only, and no oscillator running. **13 end-to-end tests** then run `PC/amr_client.py` against the firmware's own `amr_link` / `amr_proto` / `amr_power` / `adc_monitor` code on the PC: ping, CMD_VEL, NACKs, e-stop, split frames, garbage resync, CRC errors, heartbeat timeout, telemetry, voltages, over-range, ADC fault, and the low-voltage alarm firing exactly once |
| `make server` | Starts that firmware-on-PC server at `127.0.0.1:55000`. Try `./test/host_server --vext 11.1 --drain 0.2` and `python PC/amr_client.py --ip 127.0.0.1 --port 55000 power --watch 10` |
| `tools/cubeide_build.sh CM7 -Os` | Compiles exactly what CubeIDE compiles (files under the core folder plus `.project` links) with CubeIDE's flags |

GitHub Actions (`.github/workflows/ci.yml`) runs all of it on every push and checks three more things: zero compiler warnings, the Ethernet buffers at 0x30040000 / 0x30040060 / 0x30040100, and that the power monitor is linked.

## 10. About `AMR_Ethernet.ioc`

The `.ioc` is a **reference** for the pinout and clock tree, so you can view them in CubeMX. **Do not run *Generate Code* into this tree.** `main.c`, `MX_ETH_Init()`, the DMA descriptor placement and the ADC set-up are maintained by hand, and CubeMX would overwrite them or add conflicting copies.

- **ADC3 is deliberately absent from the `.ioc`:** the power monitor configures it itself.
- **The project doesn't need the `.ioc` to build.** It was written by hand and has not been opened in CubeMX; if CubeMX complains, delete the file.
- **To change pins or clocks,** generate into a *separate* folder and copy the `MX_*` and `HAL_*_MspInit` changes across.

## 11. Repository layout

```
stm-32-adc-ethernet/
├── .project                  CubeIDE root project (AMR_Ethernet)
├── AMR_Ethernet.ioc          CubeMX reference (pinout/clock)
├── Makefile                  CLI build for both cores + make test / make server
├── Common/Src/system_stm32h7xx.c        dual-core SystemInit (ST)
├── Drivers/CMSIS/…  Drivers/STM32H7xx_HAL_Driver/…   (ST HAL v1.11.7, bundled, incl. ADC)
├── Middlewares/Third_Party/LwIP/…       lwIP 2.1.3 (bundled)
├── CM7/  .project .cproject STM32H747XIHX_FLASH.ld
│   ├── Core/{Inc,Src,Startup}           main (hooks, boot log), MSP (ETH/UART pins), IRQs, startup
│   └── Net/{Inc,Src}                    amr_config.h (settings) · amr_app (entry point)
│                                        LAN8742 · ethernetif · MPU · TCP server · protocol · link
│                                        adc_monitor (ADC3 driver) · amr_power (→ STATUS/TELEMETRY)
├── CM4/  .project .cproject STM32H747XIHX_FLASH.ld (RAM limited to 128K)
│   └── Core/{Inc,Src,Startup}
├── PC/amr_client.py          PC client (CLI + library, stdlib only)
├── prebuilt/                 ready-to-flash .elf/.hex for both cores
├── test/                     ADC3 simulation, firmware-on-PC host server, e2e tests
├── tools/cubeide_build.sh    CubeIDE build emulation (used by CI)
└── docs/hardware.md          rework, wiring, divider values, ADC settings
```

## 12. Troubleshooting

| Symptom | Fix |
|---|---|
| No UART output, LD1 not blinking | Both images must be flashed and the board reset. Check the ST-LINK VCP COM port at 115200 |
| LD1 blinks fast | `Error_Handler()`: clock or ETH init failed. Debug the CM7 and check the call stack |
| `PHY not answering on MDIO` | Do the SB8/SB21 rework (section 1) |
| LD3 on, but no ping | The PC NIC is not on 192.168.1.x, or a firewall is blocking ICMP. Try another cable or port |
| Ping works, then stops | Something changed the MPU or cache order. `MPU_Config()` must run before `SCB_EnableDCache()` |
| HardFault after editing the CM4 | The CM4 RAM grew past 128K into the CM7 Ethernet memory. Keep the CM4 `RAM` region at 128K |
| TCP connects, but there are no replies | The CM7 main loop is blocked. Keep `amr_app_process()` running |
| `[pwr] power monitor: ADC fault` | Check that `HAL_ADC_MODULE_ENABLED` is on in `CM7/Core/Inc/stm32h7xx_hal_conf.h`. If you changed `SystemClock_Config`, check that HSE still runs (the driver otherwise falls back to HSI) |
| VEXT reads 0 | Nothing on A1, or `ADCMON_EXT_CHANNEL_USED 0` |
| VEXT reads wrong by a fixed ratio | `ADCMON_RTOP_OHMS` / `ADCMON_RBOT_OHMS` don't match the resistors you fitted |
| `power` shows `vext-over-range` | The rail is above the divider's full scale: fit a bigger `R_TOP` (table in section 6) |

## Licenses

Project code (`CM7/Net`, `CM7/Core`, `CM4/Core`, `PC`, `test`, `tools`) is MIT, see [LICENSE](LICENSE). The bundled third-party code keeps its own licenses: STM32H7 HAL and CMSIS device files (BSD-3-Clause, STMicroelectronics), CMSIS Core (Apache-2.0, Arm), and lwIP (BSD, see `Middlewares/Third_Party/LwIP/COPYING`).
