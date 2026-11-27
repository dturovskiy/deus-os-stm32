# Deus OS — ESP-01 as the STM32 Wi-Fi coprocessor: minimal working path V0

## Goal

Prove Wi-Fi via the STM32-owned NodeLink, preserving the full normal OS. Host interacts through STM32; ESP executes bounded RF and network services.

## Protocol boundary

CAPS, scan, status, bounded AP page, explicit open AP join, STA status and leave. Up to four APs, SSID 32 bytes, AP page 14 bytes. Generation and index correlate selection; no automatic reconnect or arbitrary credential transport. The STM32 remains the only owner of UART and ESP boot control. No automatic reflash or uncertain replay.

## Actual state and ordered next work

- Physical HELLO/CAPS and distributed RAM succeeded. Two SCAN attempts failed closed; SDK console suppression eliminated observed unrelated bytes but not the RF failure.
- After a fresh logical session, Wi-Fi reports OFF and STA disabled. Exact internal reset cause is unproved.
- Diagnostic ESP image physically installed through Maintenance37; MD5, automatic RETURN, signed Normal38, HELLO, CAPS and baseline trace passed. The third scan failed closed, and immediate diagnostic HELLO timed out.
- Retrieve retained RTC trace from the installed image without new scan or Flash. Try a delayed logical HELLO; only on exact silence permit a separately scoped normal ESP app reset. No automatic replay; RTC retention and original reset cause remain uncertain.
- After physical scan succeeds, explicitly select an authorized open test AP, verify DHCP and leave. Only then extend to network applications and OLED IP. Bounded session renewal remains required.

See [CURRENT_STATE.md](CURRENT_STATE.md) and [ROADMAP.md](ROADMAP.md). All hardware operations require their specific scope; offline evidence is not physical acceptance.
