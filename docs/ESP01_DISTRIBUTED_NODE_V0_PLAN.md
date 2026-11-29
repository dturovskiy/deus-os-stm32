# ESP-01 distributed node — architecture and qualification

STM32 remains the authoritative kernel, scheduler, watchdog, USB management and local UI. The optional ESP8266 has its own CPU, RAM, SPI flash and firmware; it is not transparent shared SRAM or a second local scheduler. Keep platform-neutral framing and service code separate from MCU-specific transport.

NodeLink uses a bounded request/response frame, version, node ID, sequence, session correlation and CRC. A missing or failed node must not block STM32 local services. One outstanding request; duplicate handling is idempotent, uncertain mutation is never replayed. The portable codec is in [shared/node_link](../shared/node_link/README.md). The public node toolchain is pinned in [toolchain.lock](../nodes/esp8266/toolchain.lock).

Use a reliable separate 3.3 V ESP supply sized for Wi-Fi bursts, common GND and 3.3 V logic. STM32 A2 (PA2, USART2_TX) connects to ESP RX; A3 (PA3, USART2_RX) to ESP TX. Preserve existing USB, OLED, debug UART and SWD ownership. ROM control is a separately admitted board profile; see [wiring](ESP01_STM32_FULL_OWNERSHIP_WIRING_V1.md).

The original bounded remote CRC/HELLO milestone and later remote RAM and Wi-Fi service development are historical product milestones. For actual current capabilities and evidence limits, see [current state](CURRENT_STATE.md) and [distributed runtime architecture](ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md). Keep resource checks, explicit physical admission and independent recovery. No arbitrary remote execution or unauthenticated network control.
