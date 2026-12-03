# Changelog

## 2.0.0 — 2026-12-03
The repo is now a complete dual-core STM32CubeIDE project (clone → import → build → flash), based on the `stm-32-ethernet` project, with the power monitor built in.

- **Power monitor (ADC3):** VDDA, +3V3, VEXT on Arduino A1 (PF10) and MCU temperature, in every STATUS / TELEMETRY message. One line on the UART at boot.
- **ADC clock fix:** the driver now clocks ADC3 from whichever oscillator runs (HSE ÷2 here; HSI ÷4, switched on if needed, elsewhere). The earlier driver assumed HSI, which this project turns off. The ADC simulation now models oscillator state and covers this case.
- **Protocol v2:** `amr_status_t` is 48 B with a power block and `power_flags`; `proto_ver` replaces `reserved`. `PC/amr_client.py` decodes v1 and v2 and adds the `power` command.
- **Low-voltage alarm:** `AMR_VEXT_LOW_V` plus the `amr_on_low_voltage()` hook.
- **One settings file:** `CM7/Net/Inc/amr_config.h` replaces `net_config.h`.
- **One entry point:** `amr_app_init()` / `amr_app_process()`.
- **ST HAL ADC drivers (v1.11.7)** added and linked into the CM7 CubeIDE project.
- **Prebuilt images** rebuilt with the power monitor.
- **Tests and CI:** ADC3 simulation, 13 client ⇄ firmware e2e tests, CubeIDE build emulation, memory-layout checks, zero-warning build.

## 1.0.0 — 2026-12-03
Module-only release (Ethernet link + power monitor as a drop-in folder for your own CubeIDE project).
