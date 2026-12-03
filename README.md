# AMR Processor firmware: STM32H747I-DISCO (CM7) ⇄ PC over Ethernet

![CI](../../actions/workflows/ci.yml/badge.svg)

A drop-in firmware module for the AMR Processor. The Cortex-M7 runs the PC link (TCP server, framed protocol, safety watchdog) and the power monitor, which measures the board's supply voltages and an external rail such as the robot battery. The CM4 stays free for motor control.

```
 PC                                     STM32H747 CM7  (this repo: firmware/amr)
 ──────────────                         ──────────────────────────────────────────────────────
 pc/amr_client.py ──TCP:5000──► LAN8742 ─RMII─► ETH ─► lwIP ─► tcp_server ─► amr_proto ─► amr_link ─► amr_on_cmd_vel()
                                                                                             ▲         (your motors / CM4)
                                                    ADC3 ─► adc_monitor ─► amr_power ────────┘
                                                    VREFINT, VBAT/4, temp, PF10 (A1)    voltages in every STATUS / TELEMETRY
```

| | |
|---|---|
| Board | STM32H747I-DISCO / -DISC1, Cortex-M7 core |
| PHY / stack | LAN8742A over RMII, lwIP 2.1.3, `NO_SYS=1` (bare metal), raw TCP API |
| Server | `192.168.1.10:5000`; the PC is the client |
| Power monitor | ADC3, 16-bit, factory-calibrated: VDDA, +3V3, VEXT on Arduino **A1 (PF10)**, MCU temperature |
| Your code | 4 lines in `main.c` plus whichever of the 5 hooks you need |

---

## Quick start

```bash
git clone --recursive https://github.com/N-G-Amar/stm-32-adc-ethernet.git   # --recursive pulls lwIP
cd stm-32-adc-ethernet
make test          # PC tests, no board needed (gcc + python3)
```

If you already cloned without `--recursive`, run `git submodule update --init`.

**Develop the PC side without a board.** `make server` runs the real firmware link and power code on your PC, with a simulated ADC underneath:

```bash
make server                                        # terminal 1  (or: ./test/host_server --vext 11.1)
python pc/amr_client.py --ip 127.0.0.1 --port 55000 power
python pc/amr_client.py --ip 127.0.0.1 --port 55000 telemetry --period 100
```

---

## Repository layout

```
firmware/
  amr/Config/amr_config.h     ← the ONE settings file (IP, port, safety, power, divider). Working defaults.
  amr/Config/lwipopts.h, arch/cc.h   lwIP configuration
  amr/Inc, amr/Src            the module: amr_app (entry), net_app, ethernetif, lan8742_drv, eth_mpu,
                              tcp_server, amr_proto, amr_link, amr_power, adc_monitor
  linker/eth_sections.ld      ETH DMA memory block for the CM7 linker script
  examples/main_integration.c exactly what to add to the CubeMX main.c
third_party/lwip              lwIP STABLE-2_1_3_RELEASE (git submodule)
pc/amr_client.py              PC client: CLI + Python library, standard library only
test/                         ADC3 simulation, firmware-on-PC host server, e2e tests (make test)
tools/ci/build_arm.sh         ARM compile + link check against ST HAL (make arm, runs in CI)
docs/hardware.md              wiring, divider values, jumper and solder-bridge notes
```

---

## Using it in your STM32CubeIDE project

### 1. CubeMX (dual-core project, board selector "STM32H747I-DISCO")
1. Use firmware package **STM32Cube_FW_H7 v1.10.0 or newer**. The new ETH HAL API is required.
2. **Connectivity → ETH**:
   - Context: **Cortex-M7**
   - Mode: **RMII**
   - MAC address: e.g. `00:80:E1:00:00:10`
   - Rx Buffers Length: leave at 1524
   - Pins (the board preset gives these): PA1, PA2, PA7, PC1, PC4, PC5, PG11, PG12, PG13, all at *Very High* speed
   - No ETH interrupt needed: the driver polls.
3. **Middleware → LwIP: leave it DISABLED.** This repo brings its own `ethernetif.c` and `lwipopts.h`.
4. **ADC: nothing to do.** The power monitor configures ADC3, its clock (CLKP = HSI ÷ 4) and PF10 itself.
   - Don't enable ADC3 in CubeMX.
   - If you need ADC3 for something else, set `ADCMON_STANDALONE_INIT 0` and see `adc_monitor_conf.h`.
5. **CORTEX_M7:** enable the I-Cache and D-Cache. CubeMX's MPU setup can stay; this module only uses regions 13–15.
6. Generate the code.

### 2. Bring the module in
Add this repo as a submodule of your CubeIDE project, so updates come with `git pull`:
```bash
cd <your CubeIDE project>
git submodule add https://github.com/N-G-Amar/stm-32-adc-ethernet.git Middlewares/AMR
git submodule update --init --recursive
```
Then make these settings in the **CM7** project:

- **Properties → C/C++ General → Paths and Symbols → Includes** (in this order):
  - `Middlewares/AMR/firmware/amr/Config`
  - `Middlewares/AMR/firmware/amr/Inc`
  - `Middlewares/AMR/third_party/lwip/src/include`
- **Source Location**: add `Middlewares/AMR/firmware/amr/Src` and `Middlewares/AMR/third_party/lwip/src`. Then right-click `lwip/src` → *Resource Configurations → Exclude from Build* for everything **except**:
  - `core/*.c`
  - `core/ipv4/*.c`
  - `netif/ethernet.c`

### 3. Linker scripts
- **CM7** `STM32H747XIHX_FLASH.ld`: add one line inside `SECTIONS { }`, just before its closing `}`:
  ```ld
  INCLUDE "../Middlewares/AMR/firmware/linker/eth_sections.ld"
  ```
  The path is relative to the build folder; pasting the file's contents works too. It needs `RAM_D2` (0x30000000, 288K) in `MEMORY`, which CubeIDE's script already has.
- **CM4** linker script: shrink `RAM_D2` to `LENGTH = 128K`. The CM7 Ethernet buffers live in D2 SRAM2 and SRAM3, and by default the CM4 stack would overwrite them.

### 4. main.c (CM7): four lines
```c
#include "amr_app.h"                                   /* USER CODE Includes */
/* USER CODE BEGIN 1 */        eth_mpu_config();       // before the caches are enabled
/* USER CODE BEGIN SysInit */  eth_d2sram_clk_enable();// after the dual-core boot sync
/* USER CODE BEGIN 2 */        amr_app_init();         // after MX_ETH_Init()
/* while(1) USER CODE 3 */     amr_app_process();      // every loop; never block > a few ms
```
Override only the hooks you need. Each one has a weak default, so leaving them out still builds:
```c
void amr_on_cmd_vel(float v_mps, float w_radps);  // new setpoint → kinematics / CM4
void amr_on_comm_timeout(void);                   // PC silent > 500 ms → motors already set to 0
void amr_on_estop(uint8_t engaged);
void amr_on_client(uint8_t connected);
void amr_on_low_voltage(float vext_v);            // VEXT < AMR_VEXT_LOW_V (off by default)
```
`firmware/examples/main_integration.c` shows all of it in place.

### 5. PC side
1. Set the PC NIC to **192.168.1.100 / 255.255.255.0**.
2. `ping 192.168.1.10` should answer.
3. Try the client:
```bash
python pc/amr_client.py status
python pc/amr_client.py power --watch 5            # VDDA / +3V3 / VEXT / MCU temp
python pc/amr_client.py vel 0.3 0.0 --rate 20 --duration 5
python pc/amr_client.py telemetry --period 50 --duration 3
python pc/amr_client.py estop on
```
As a library, for example in a ROS 2 node:
```python
from amr_client import AmrClient
with AmrClient("192.168.1.10") as amr:
    amr.on_telemetry = lambda s: print(s["vext_v"], s["power_str"])
    amr.set_telemetry(100)
    amr.cmd_vel(0.2, 0.1)
```

---

## Configuration

Everything is in `firmware/amr/Config/amr_config.h`, and every value has a working default. Each setting is `#ifndef`-guarded, so you can override it from the compiler (`-DAMR_TCP_PORT=6000u`) without touching the file.

| Setting | Default | Meaning |
|---|---|---|
| `NET_IP_ADDR0..3`, `NET_USE_DHCP` | 192.168.1.10, static | board address |
| `AMR_TCP_PORT` | 5000 | server port |
| `AMR_CMD_TIMEOUT_MS` | 500 | heartbeat timeout: motion forced to 0 |
| `AMR_POWER_ENABLE` | 1 | 0 = no ADC code at all |
| `AMR_POWER_PERIOD_MS` | 100 | voltage refresh period (each refresh blocks ~1.6 ms) |
| `ADCMON_RTOP_OHMS` / `ADCMON_RBOT_OHMS` | 10k / 10k | A1 divider: +5V rail. 3S pack: 33k/10k. 6S: 82k/10k |
| `ADCMON_EXT_CHANNEL_USED` | 1 | 0 = nothing wired to A1 |
| `AMR_VEXT_LOW_V` | 0 (off) | low-voltage alarm threshold, e.g. 10.5 for 3S |

Wiring and divider details are in [`docs/hardware.md`](docs/hardware.md).

---

## Protocol (v2)

Each frame is laid out as `AA 55 | ID | SEQ | LEN (u16 LE) | PAYLOAD | CRC16-CCITT-FALSE (LE, over ID..PAYLOAD)`. Everything is little-endian, and floats are float32.

| ID | Direction | Payload | Reply |
|---|---|---|---|
| `0x01` PING | PC→MCU | any (≤256 B) | `0x81` PONG, same payload |
| `0x10` CMD_VEL | PC→MCU | `float v, float w` | `0x90` ACK / `0xFF` NACK (length, e-stop, range, NaN) |
| `0x11` ESTOP | PC→MCU | `u8` 1/0 | ACK |
| `0x20` GET_STATUS | PC→MCU | — | `0xA0` STATUS (`amr_status_t`, 48 B) |
| `0x21` SET_TELEMETRY | PC→MCU | `u16 period_ms` (0 = off, min 10) | ACK, then `0xB0` TELEMETRY (`amr_status_t`) pushed periodically |

**`amr_status_t` (48 B):**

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
| `0x01` | VALID | the power values are a real measurement |
| `0x02` | EXT_SATURATED | the A1 rail is over the divider's full scale, so VEXT is a lower bound |
| `0x04` | LOW | VEXT < `AMR_VEXT_LOW_V` |
| `0x08` | ADC_FAULT | a conversion failed; the values are 0 |

Protocol v1 firmware sent the first 28 bytes only; `amr_client.py` decodes both versions.

**Safety behaviour:**
- **Heartbeat:** if no valid frame arrives for 500 ms, the velocity is forced to 0 and `amr_on_comm_timeout()` runs.
- **Disconnect:** when the PC disconnects, motion stops.
- **Dead PC:** TCP keepalive detects a pulled cable within about 5 s.
- **Limits:** the velocity limits are enforced on the MCU.

---

## Testing and CI

| Command | What it checks | Needs |
|---|---|---|
| `make test` | ADC driver on a simulated STM32H747 ADC3 (accuracy, VDDA drift, over-range, timeout, timing, HAL call order); 13 client ⇄ firmware e2e tests (ping, CMD_VEL, NACKs, e-stop, split frames, garbage resync, CRC, heartbeat, telemetry, power values, over-range, ADC fault, low-voltage alarm fired once) | gcc, python3 |
| `make arm` | the whole module, compiled `-Wall -Wextra -Werror` for Cortex-M7 against ST HAL v1.11.7 and lwIP 2.1.3, linked into a CM7 image; checks the ETH buffers land at 0x30040000 / 0x30040060 / 0x30040100 | `arm-none-eabi-gcc` |

GitHub Actions runs both on every push and pull request (`.github/workflows/ci.yml`).

**Not covered by CI:** real silicon. The first time you run on a board, check:
1. `ping 192.168.1.10` answers.
2. `amr_client.py power` reads about 3.30 V for VDDA and +3V3.
3. VEXT matches a multimeter to within about 1%.

---

## Troubleshooting

| Symptom | Likely cause / fix |
|---|---|
| Link LEDs off | Cable, board jumpers / solder bridges (UM2411), PHY 50 MHz clock |
| `status` shows `phy-error` | MDIO problem: check PA2/PC1, and that `MX_ETH_Init()` runs before `amr_app_init()` |
| Link up, no ping | PC not on 192.168.1.x; wrong RMII pin AF / speed; linker block missing (check the `.map` for `DMARxDscrTab @ 0x30040000`) |
| Ping works briefly, then dies or data is corrupted | MPU not applied: `eth_mpu_config()` must run before `SCB_EnableDCache()` |
| HardFault in `HAL_ETH_Init` | D2 SRAM clock off: `eth_d2sram_clk_enable()` must run before `MX_ETH_Init()` |
| `Error_Handler()` at boot | `eth_d2sram_clk_enable()` called before the dual-core boot sync: move it to SysInit |
| Breaks once the CM4 runs | The CM4 linker still has `RAM_D2` at 288K: shrink it to 128K |
| Connects, no replies | Something blocks the main loop; `amr_app_process()` must run every few ms |
| `power` shows `adc-fault` | ADC3 already configured by CubeMX (`ADCMON_STANDALONE_INIT` mismatch), or HSI turned off (the ADC clock uses CLKP = HSI) |
| VEXT reads 0 | Nothing on A1, or `ADCMON_EXT_CHANNEL_USED 0` |
| VEXT shows `vext-over-range` | Rail above the divider's full scale: use larger `R_TOP` and update `amr_config.h` |

## Forwarding commands to the CM4
1. In `amr_on_cmd_vel()`, write `{v, w, seq}` to a struct in D3 SRAM (`0x38000000`). Make it non-cacheable, or clean the D-cache after writing.
2. Signal the CM4 with `HAL_HSEM_FastTake()` / `HAL_HSEM_Release()`.

Keep the heartbeat on the CM7: when it trips, the CM4 just receives (0, 0).

## License
MIT: see [LICENSE](LICENSE). lwIP is BSD-licensed (`third_party/lwip/COPYING`). The ST HAL is fetched at build time and is not redistributed here.
