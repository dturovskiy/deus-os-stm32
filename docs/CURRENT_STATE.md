# Deus OS — Current Project State

Updated: 2026-11-30. This document owns current product status; [ROADMAP.md](ROADMAP.md) owns forward sequencing.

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
| ESP SDK mbedTLS backend | SDK3.4 / mbedTLS2.16.5; 12 real TLS loopback cases under ASan/UBSan PASS; exact Xtensa objects compile | No full target link, target heap/stack or physical LAN listener proof |
| Ephemeral TLS identity | P-256 self-signed leaf, IP SAN, SHA-256 fingerprint, private DER consumption; OpenSSL certificate verification and 12 real TLS loopback cases under ASan/UBSan PASS; Xtensa object 1,884 B text, 224 B generation frame, 24/24 SDK symbols present | Caller must supply qualified entropy and trusted UTC; no trust enrollment, credential delivery or target runtime proof |
| Dashboard admission | 1,486 native checks and 12 real TLS loopback cases ASan/UBSan PASS; CTR-DRBG, fingerprint confirmation, timeout/expiry and lease revocation; Xtensa 1,844 B text, 7,320 B composed context, 144 B maximum local frame, 7/7 SDK symbols present | Context excludes mbedTLS dynamic allocations and transitive stack; no full target link or actual trusted input delivery |

The Dashboard is GET-only, requires a completed TLS1.2 session and independent authentication, binds to the STA address and allows one client. An offline-qualified admission controller combines ephemeral identity, CTR-DRBG, explicit fingerprint confirmation, independent credential consumption and lease/expiry shutdown. Acquisition of authenticated UTC, qualified hardware entropy, certificate trust and independent credential delivery remain integration tasks; caller-supplied trust flags are not authentication. The selected native suite is ECDHE-ECDSA with AES128-GCM-SHA256; the old SDK requires security/patch and resource review before wider deployment.

## Next boundary

Bind the offline admission controller to authenticated per-boot activation, trusted UTC/qualified entropy, certificate trust enrollment and independent credential delivery. Integrate it with the single ESP network owner and verify runtime stop/wipe and resource bounds. Implement bounded STM32 telemetry, then qualify complete target images, stack/heap/watchdog behavior, update/recovery and the physical LAN Dashboard. Preserve the existing connected baseline until a separately authorized update. No unauthenticated or arbitrary remote command execution.

Original run evidence, protected packages, private workstation configuration and operator-specific chronology are not part of the public product source. See [development and validation guidance](DEVELOPMENT.md) for the boundary.
