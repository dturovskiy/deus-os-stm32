# Deus OS — ESP-01 as the STM32 Wi-Fi coprocessor: minimal working path V0

## Goal

Prove Wi-Fi via the STM32-owned NodeLink, preserving the full normal OS. Host interacts through STM32; ESP executes bounded RF and network services.

## Protocol boundary

CAPS, scan, status, bounded AP page, explicit open AP join, STA status and leave. Up to four APs, SSID 32 bytes, AP page 14 bytes. Generation and index correlate selection; no automatic reconnect or arbitrary credential transport. The STM32 remains the only owner of UART and ESP boot control. No automatic reflash or uncertain replay.

## Actual state and ordered next work

- Physical HELLO/CAPS and distributed RAM succeeded. Two SCAN attempts failed closed; SDK console suppression eliminated observed unrelated bytes but not the RF failure.
- After a fresh logical session, Wi-Fi reports OFF and STA disabled. Exact internal reset cause is unproved.
- Offline-qualified diagnostic ESP image stores RTC phase/reset/heap/stack telemetry. Maintenance37 and signed normal/recovery counterparts are ready; physical install is pending.
- Qualify a one-shot owner operator with exact signed floor and image verification, capture first RETURN failure if any, then establish HELLO and read the baseline trace. Execute one new scan and collect bounded post-failure trace without replay.
- After physical scan succeeds, explicitly select an authorized open test AP, verify DHCP and leave. Only then extend to network applications and OLED IP. Bounded session renewal remains required.

See [CURRENT_STATE.md](CURRENT_STATE.md) and [ROADMAP.md](ROADMAP.md). All hardware operations require their specific scope; offline evidence is not physical acceptance.
