# Deus OS / STM32 OS

A small bare-metal operating system for STM32F103 / ARM Cortex-M3, written in C and ARM Assembly, with a C#/.NET host control application and optional ESP8266 service node.

The STM32 target uses direct-register drivers, a bounded static scheduler/runtime, native USB management, UART diagnostics and SSD1306 local UI. It does not depend on STM32 HAL, Arduino, FreeRTOS, a heap or a dynamic process loader. The optional ESP8266 node uses its own SDK.

## Start here

- [Current product state](docs/CURRENT_STATE.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Roadmap](docs/ROADMAP.md)
- [Documentation model](docs/DOCUMENTATION_MODEL.md)
- [Build scripts](scripts/README.md)
- [Distributed runtime architecture](docs/ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md)

## Target and foundations

STM32F103 medium-density, Cortex-M3 / ARMv7-M, 64 KiB Flash, 20 KiB SRAM; SWD recovery, USART1 diagnostics, USB Management IF0 (runtime VID:PID 1209:000E), SSD1306-class OLED. Earlier composite USB configurations are documented in the USB architecture contracts.

Implemented foundations include startup/fault handling, clock and monotonic time, PSP scheduler/blocking/IWDG, USART1 IRQ console, native USB, transport-neutral commands, binary RPC, OLED/UI, static applications, Windows/Linux Host, bounded asset transfer/A-B persistence and recoverable authenticated firmware update. ESP8266 remote RAM/Wi-Fi and the staged LAN Dashboard are described in the current state.

## Source layout

`src/`, `include/`, `linker/`, `bootloader/`: STM32 firmware. `maintenance/`: isolated recovery/maintenance profile. `nodes/`, `shared/`: node firmware and shared protocol. `host/`: C# Host. `scripts/`, `tests/`, `.github/`: reproducible product build and regression tooling. `docs/`: public architecture, technical contracts and status.

Do not commit local credentials, protected packages, operator-specific runbooks, generated outputs or private logs. Historical Git commits are not guaranteed to be sanitized.

## Design principles

Bare metal first, explicit ownership, bounded state, fail-closed update/recovery, measure before optimizing and qualify real hardware separately from offline tests.

## License

MIT
