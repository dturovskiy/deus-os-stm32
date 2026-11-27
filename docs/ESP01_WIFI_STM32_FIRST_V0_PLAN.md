# Deus OS — ESP-01 as the STM32 Wi-Fi coprocessor: minimal working path V0

## Goal

Prove Wi-Fi via the STM32-owned NodeLink, preserving the full normal OS. Host interacts through STM32; ESP executes bounded RF and network services.

## Protocol boundary

CAPS, scan, status, bounded AP page, explicit open AP join, STA status and leave. Up to four APs, SSID 32 bytes, AP page 14 bytes. Generation and index correlate selection; no automatic reconnect or arbitrary credential transport. The STM32 remains the only owner of UART and ESP boot control. No automatic reflash or uncertain replay.

## Actual state and ordered next work

- Physical HELLO/CAPS and distributed RAM succeeded. Two SCAN attempts failed closed; SDK console suppression eliminated observed unrelated bytes but not the RF failure.
- After a fresh logical session, Wi-Fi reports OFF and STA disabled. Exact internal reset cause is unproved.
- Diagnostic ESP image physically installed through Maintenance37; MD5, automatic RETURN, signed Normal38, HELLO, CAPS and baseline trace passed. The third scan failed closed, and immediate diagnostic HELLO timed out.
- Delayed logical HELLO recovered without commanded reset or new scan/Flash. Valid RTC trace identifies watchdog reset and esp_wifi_init as the last recorded stage. Narrow down the internal driver/PHY/UART/supplicant call boundary; exact failing suboperation remains unknown. Seven SDK call probes and the exact 427-block maintenance profile passed native offline checks; Windows native/signing and original evidence verification passed; physical operator native build and offline preflight passed. Maintenance40, exact SUBTRACE427 upload/MD5, RETURN, Normal41 and generation-1 scan physically passed. Four AP entries and all pages returned without UART/node errors or HELLO timeouts. The previous watchdog did not recur, but the exact causal mechanism remains unknown.
- Next, retain the installed image and explicitly select an authorized open test AP from a new correlated scan; verify DHCP and leave. The first scan returned only secured APs. Only then extend to network applications and OLED IP. Bounded session renewal remains required.

See [CURRENT_STATE.md](CURRENT_STATE.md) and [ROADMAP.md](ROADMAP.md). All hardware operations require their specific scope; offline evidence is not physical acceptance.
