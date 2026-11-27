# Deus OS — Current Project State

Updated: 2026-11-27. Mode: single-board BENCH development. This file owns current product status; [ROADMAP.md](ROADMAP.md) owns ordering. Original operator evidence, protected packages, full historical logs and owner-specific paths are maintained outside the product repository.

## Current product boundary

- Normal STM32 runtime retains the full OS application, scheduler, SVC, watchdog, OLED/UI, asset/persistence, USB management and command registry. The isolated maintenance profile is not a replacement for the normal OS.
- STM32 owns control and UART transport; ESP8266 provides bounded session-local services. The physical 1024-byte remote RAM test completed successfully. The host observer's original arithmetic failure was independently reconciled.
- Installed STM32 Normal38 and ESP RF-trace image booted and established NodeLink HELLO, CAPS and initial diagnostic STATUS/IP. Three RF SCAN attempts failed closed. SDK console suppression removed extra UART bytes but did not fix SCAN. Earlier attempts recovered after a fresh HELLO; the latest attempt remained silent after the immediate diagnostic HELLO. The STM32 watchdog and management interface remain healthy. No IP address or actual reset cause established.
- Normal32/35 support the open-AP STA command path and typed status/IP. No physical scan, open-AP association or DHCP success is claimed; no password transport, TCP/IP application API or OLED IP proof.
- The 16-bit NodeLink sequence ceiling has been reached during periodic PING. Recovery must preserve session ownership; automatic session renewal remains open.
- Maintenance29 and Maintenance34 both completed the exact ESP app-only upload and final MD5, but automatic return to the STM32 bootloader timed out before BKP preparation. Scoped recovery via the existing bootloader-entry procedure and a signed normal update succeeded. Do not replay consumed upload/return operations.

## Qualified diagnostic firmware and physical result

Maintenance37, Normal38 and Recovery39 have passed native Windows compilation and protected signing. Maintenance37 Flash 23,780 / 53,248 bytes, static SRAM 7,436 / 11,264 bytes, conservative MSP bound 936 / 1,984 bytes. Native C#/C lifecycle simulation passed seven cases, including delayed physical input and stuck input with first-fault preservation. The RF-trace ESP candidate records the last SDK initialization step, reset reason, heap and stack in best-effort RTC telemetry. Its image and partition geometry are validated offline; it is not a proven Wi-Fi fix. Normal38 retains the Normal35 payload; recovery retains a known normal runtime. Physical Maintenance37 app-only upload, final MD5, automatic RETURN and signed Normal38 installation succeeded. Initial diagnostic STATUS confirmed the RF-trace image; scan failed and the retained record could not yet be retrieved. Recovery39 remains unused.

## Next boundary

Recover the existing diagnostic image without another Flash or scan. Attempt a new delayed logical HELLO; if exact silence persists, one separately owner-scoped normal ESP application reset may allow retained RTC phase retrieval. Preserve uncertainty about RTC retention and external reset reason. No scan replay. Follow [ESP01_WIFI_STM32_FIRST_V0_PLAN.md](ESP01_WIFI_STM32_FIRST_V0_PLAN.md). After RF works, verify explicit open test AP association, DHCP and leave. Formal migration/release acceptance remains separate and is not implied by BENCH results.

## Source and custody

Product C, assembly, C#, necessary build scripts and public CI remain in Git. Internal operators, diagnostics, original evidence, protected firmware, historical working copies and machine-specific configuration are outside Git. The complete prior operational record was preserved in the workspace archive; public documents contain engineering state rather than local execution identities. See [DOCUMENTATION_MODEL.md](DOCUMENTATION_MODEL.md) and [ARTIFACT_CUSTODY_AND_RECOVERY.md](ARTIFACT_CUSTODY_AND_RECOVERY.md).
