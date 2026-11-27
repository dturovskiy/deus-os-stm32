# ESP01-016 — distributed runtime architecture

## Decision

STM32 remains the full OS control plane; ESP8266 executes bounded remote services. Avoid permanently integrating a large ESP uploader into the normal firmware image. Maintenance is an independently versioned and recoverable profile, not a replacement for the normal product.

## First ESP-side service: RAM object V0

One session-local 1024-byte scratch object with bounded CAPS/CLEAR/APPEND/READ/CRC operations. The NodeLink protocol carries at most 24 payload bytes plus 16 bytes of overhead, for a 40-byte frame. Explicit session ownership and sequence tracking prohibit replay or silent mutation. The actual 1024-byte application test verified readback and remote CRC; exact physical payload totals were 1265 TX and 1277 RX bytes over 99 RAM requests, excluding framing. The observer's initially incorrect RX total was not a target failure.

## Wi-Fi STA

The Wi-Fi service exposes capabilities, bounded scan and AP pages, explicitly selected open-AP join, STA status and leave. Maximum four AP entries, SSID 32 bytes, page payload 14 bytes. Radio remains off until explicitly requested. Configuration is RAM-only and automatic reconnect is disabled. Passwords are not carried over the current CRC-only transport. Deferred initial RAM/CAPS admission waits for an existing periodic PING within a bounded interval; no request replay.

Native normal-image integration preserves the 41-command product ABI and normal source set. The physical Normal35/ESP pair supports HELLO and CAPS, but scan fails closed; physical association/DHCP is unproved. Opt-in RF trace records the last SDK call before failure, reset reason, heap and stack. Best-effort RTC retention requires physical confirmation.

## Resource and safety boundaries

See the [functional preservation budget](ESP016_FULL_OS_FUNCTIONAL_PRESERVATION_BUDGET_20261125.md). Maintain the existing signed update floor, recovery and independent normal/maintenance roles. No generic reset, arbitrary UART write or unbounded RF retry. Automatic session renewal must retain explicit RAM/AP ownership semantics; sequence exhaustion is an open defect.
