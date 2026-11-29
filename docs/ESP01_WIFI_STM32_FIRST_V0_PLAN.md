# Deus OS — STM32-owned ESP Wi-Fi and local web services

## Goal and contracts

Preserve the full normal STM32 OS while ESP8266 provides explicitly admitted network services. STM32 owns UART, device/boot policy and typed NodeLink request/response; ESP owns all RF, SDK, credential and web-service lifecycle. See [distributed runtime architecture](ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md).

## Completed physical milestones

- Bounded Wi-Fi scan and NodeLink remote RAM.
- Explicit protected setup AP, browser form and local WPA2 credential entry.
- Permanent network owner and live APSTA→STA transition without a third driver start.
- Actual DHCP and retained NodeLink operation on the bench. Exact previous SDK watchdog root cause is not established; no suppression or blind retry.

## Pending Dashboard implementation

1. Keep the already qualified setup flow: ephemeral separately derived WPA2 key, no password on UART, bounded headers/body, single RF owner, explicit failure/stop, no automatic reconnect. Pairing assumes a trusted physical wire.
2. Add separately admitted per-boot TLS server identity and independent 128-bit Dashboard credential. No production default secret, plaintext auth, credential persistence or unverified certificate acceptance. Certificate trust and client credential delivery are distinct.
3. Use the existing network owner and nonblocking one-client TLS state machine. Bind only the confirmed STA IPv4 address. Invalidate on STA loss or lease generation change. Qualify actual SDK heap/stack, watchdog and UART scheduling before physical release.
4. Publish cached, versioned STM32 health/uptime/resource/transport telemetry over bounded NodeLink; do not issue UART queries per HTTP request. Retain 41 commands, three applications and existing resource limits.
5. Qualify healthy-idle sequence renewal, including RAM ownership, retries and failure behavior, and then complete target build/update/recovery and physical HTTPS smoke.

## Deferred

Browser control follows read-only Dashboard qualification: typed allowlisted mailbox with STM32 admission/result ownership, bounded input, replay/CSRF protection and no raw execution, Flash, reset or unauthorized GPIO. No Internet exposure by default.

Native tests must cover malformed/oversize framing, wrong/missing authentication, trust failures, timeouts, stale sessions, cleanup, resource faults and no unintended mutations. Host loopback and target object builds are not physical evidence. [CURRENT_STATE.md](CURRENT_STATE.md) owns the latest measured status.
