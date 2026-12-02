# AMR Processor firmware: STM32H747I-DISCO (CM7) ⇄ PC over Ethernet

A drop-in firmware module for the AMR Processor. The Cortex-M7 runs the PC link (TCP server, framed protocol, safety watchdog) and the power monitor, which measures the board's supply voltages and an external rail such as the robot battery. The CM4 stays free for motor control.

## Quick start

```bash
git clone --recursive https://github.com/N-G-Amar/stm-32-adc-ethernet.git
cd stm-32-adc-ethernet
make test
```

If you already cloned without `--recursive`, run `git submodule update --init --recursive`.

The firmware targets the STM32H747I-DISCO / -DISC1 board (Cortex-M7), using the LAN8742A PHY over RMII, lwIP 2.1.3, and ADC3 power monitoring. The TCP server defaults to `192.168.1.10:5000`.

## Repository layout

- `firmware/amr/`: Ethernet, TCP server, framed protocol, ADC monitor and power reporting modules
- `firmware/linker/`: Ethernet DMA linker section
- `firmware/examples/`: CubeIDE integration example
- `third_party/lwip/`: lwIP 2.1.3 Git submodule
- `pc/amr_client.py`: PC-side client and CLI
- `test/`: ADC simulation and firmware/client end-to-end tests
- `tools/ci/`: ARM compile/link validation
- `docs/hardware.md`: wiring and divider notes

## Build and test

```bash
make test   # Host tests (gcc + Python 3)
make arm    # Cortex-M7 cross-compile/link check (arm-none-eabi-gcc)
make server # Run the firmware-on-PC server
```

See `docs/hardware.md` for board-specific wiring and divider information.