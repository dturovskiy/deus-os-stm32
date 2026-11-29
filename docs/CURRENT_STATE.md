# Deus OS — Current Project State

Updated: 2026-11-29. This document owns current product status; [ROADMAP.md](ROADMAP.md) owns forward sequencing.

## Product boundary

STM32F103 is the authoritative OS/control plane. The normal image retains the static scheduler, SVC, watchdog, OLED/UI, application runtime, asset/persistence, native USB management and command services (41 commands, three applications). ESP8266 provides bounded remote RAM and network services over NodeLink. The independent maintenance image and authenticated update/recovery path are not replacements for normal operation.

## Verified development state

- Remote RAM: physical 1024-byte write/readback/CRC passed.
- Wi-Fi: bounded scanning and WPA2 setup/provisioning have passed on the bench. The permanent network owner separates SDK/HTTP/RF operations from UART framing and session handling.
- APSTA to STA: live mode change without a third driver start resolved the observed provisioning failure in the tested configuration. Actual router-issued DHCP address, mask and gateway were retained; a later observation recorded 857/857 NodeLink frames without UART errors, losses or commanded reset. The exact internal watchdog cause is not proven. No automatic Wi-Fi reconnect or persistent credentials.
- The installed Normal59 / Web V5 bench configuration remains the last verified physical baseline; the new Dashboard is not installed.

## Current offline source candidates

| Boundary | Result | Qualification limit |
|---|---|---|
| Planned idle NodeLink renewal | Native regressions PASS, including two renewals, lost ACK, nonce wrap and RAM guard | No physical renewal proof; nonempty session-local RAM defers renewal and can eventually exhaust the sequence space |
| STM32 renewal candidate | ARM GCC14: 53,156 / 53,248 B Flash; 9,276 / 11,264 B SRAM; task0 1,148 / 1,536 B, task1 76 / 512 B, MSP 1,304 / 1,984 B conservative bounds | Native Windows target build/signing and physical validation pending |
| Read-only Dashboard core | 12,294 native checks PASS | ESP-observed telemetry only |
| Bounded HTTPS state machine | 574 mock-backend checks; 55 real TLS MemoryBIO checks PASS | Host qualification |
| ESP SDK mbedTLS backend | SDK3.4 / mbedTLS2.16.5; 12 real TLS loopback cases under ASan/UBSan PASS; three exact Xtensa objects compile | No full target link, target heap/stack or physical LAN listener proof |

The Dashboard is GET-only, requires a completed TLS1.2 session and independent authentication, binds to the STA address, allows one client and closes on lease/session change. Certificate identity and credential admission are separate pending work. The selected native suite is ECDHE-ECDSA with AES128-GCM-SHA256; the old SDK requires security/patch and resource review before wider deployment.

## Next boundary

Integrate the authenticated per-boot identity and credential path with the single ESP network owner, implement bounded STM32 telemetry, then qualify complete target images, stack/heap/watchdog behavior, update/recovery and the physical LAN Dashboard. Preserve the existing connected baseline until a separately authorized update. No unauthenticated or arbitrary remote command execution.

Original run evidence, protected packages, private workstation configuration and operator-specific chronology are not part of the public product source. See [ARTIFACT_CUSTODY_AND_RECOVERY.md](ARTIFACT_CUSTODY_AND_RECOVERY.md) for the boundary.
