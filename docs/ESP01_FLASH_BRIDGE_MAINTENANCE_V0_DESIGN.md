# ESP8266 maintenance bridge — design and safety

The Host prepares the firmware image and correlated ROM/SLIP operations. STM32 owns exclusive UART and board control. The ESP owns its ROM loader. Keep the normal runtime and independently versioned maintenance/update profile separate so that uploader code and buffers do not displace full OS services.

The v0 Management bridge uses framed request/response types 0x05/0x87. Its bounded payload contains operation, little-endian session (u32) and sequence (u16), response status, count and up to 40 data bytes. The original OPEN/TX/RX/CLOSE operations are 1/2/3/4. Request/reply correlation, exact lengths, CRC and duplicate/replay checks remain mandatory. Later ROM-only admission and maintenance lifecycle extend this original contract; see the actual versioned source and [current state](CURRENT_STATE.md).

Do not equate UART transmission with ROM acceptance. Inactive/uncertain sessions fail closed; do not blindly retransmit partial writes. Stop periodic NodeLink traffic before admitting exclusive maintenance; use bounded UART waits and preserve USB/watchdog behavior. USB reset, disconnect or timeout must not imply successful return to normal firmware. Require explicit verified application return, a fresh HELLO and independently recoverable STM32 state.

Board ownership must be electrically qualified before GPIO0/EN operation; no concurrent adapter drive, no implicit reset, erase or Flash. See [wiring](ESP01_STM32_FULL_OWNERSHIP_WIRING_V1.md). Do not relax linker limits or protected recovery requirements. The active architecture is in [distributed runtime](ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md).
