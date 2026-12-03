# Changelog

## 1.0.0 — 2026-12-03
First combined release: Ethernet link + power monitor as one module.

- `amr_app_init()` / `amr_app_process()`: the single entry point (replaces direct `net_app_*` calls).
- Power monitor (ADC3): VDDA, +3V3, VEXT on Arduino A1 (PF10), MCU temperature. Self-configuring; nothing to set up in CubeMX.
- Protocol v2: `amr_status_t` grows to 48 B with a power block and `power_flags`. `proto_ver` replaces `reserved`. The PC client decodes v1 and v2.
- New hook `amr_on_low_voltage()` and the `AMR_VEXT_LOW_V` threshold.
- One settings file: `firmware/amr/Config/amr_config.h` (was `net_config.h` + `adc_monitor_conf.h`); every setting is `#ifndef`-guarded.
- `amr_client.py power` command; telemetry prints voltages; `connect()` is safe to call twice.
- Tests: ADC3 simulation, firmware-on-PC host server, 13 e2e tests, ARM build/link check, GitHub Actions CI.
