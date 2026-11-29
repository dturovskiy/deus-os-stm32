# Changelog

This is a product milestone summary, not a private execution ledger. Detailed version history is available in Git. See [current state](docs/CURRENT_STATE.md) for qualification limits and [roadmap](docs/ROADMAP.md) for next work.

## November 2026

- Added optional ESP8266 NodeLink remote RAM, STM32-controlled maintenance/update and guarded return to normal runtime.
- Bench-qualified bounded Wi-Fi scanning and protected setup provisioning; the APSTA-to-STA transition and DHCP were verified with the NodeLink connection retained.
- Added offline candidates for idle session renewal and a bounded authenticated read-only HTTPS dashboard, including TLS transport and SDK backend. Target resource and physical Dashboard qualification remain pending.

## October 2026

- Added the Management-only USB runtime profile; retained the separate authenticated bootloader and diagnostic UART.
- Hardened Host request/session correlation, transport lifetime, typed management operations and asset transaction recovery.
- Added read-only Desktop published-asset inspection and the deterministic Host CI/PowerShell portability checks.

## September 2026

- Established Cortex-M3 boot/fault handling, clock, scheduler, task ownership, wait/wake, priorities and watchdog liveness.
- Added native USB device support, transport-neutral commands, framed binary RPC and Windows/Linux Host control.
- Implemented SSD1306 UI, static applications, OLED dirty-region optimization and bounded asset/configuration transfer and A/B persistence.
- Established authenticated firmware update and recovery, retaining explicit Flash ownership.

All physical results apply only to their tested configuration; historical milestones are not release authorization.
