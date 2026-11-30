# ESP01-016 — distributed runtime architecture

## Ownership

STM32 owns the normal OS, control plane, device permissions, hardware, UART/NodeLink and boot/update admission. ESP8266 owns bounded network services, Wi-Fi/SDK, authentication and local UI. The separate maintenance image provides an independently recoverable app-only update path; it is not the normal OS.

## NodeLink

The existing request/response protocol has a maximum 24-byte payload and 16-byte overhead (40-byte frame). Session-local 1024-byte RAM supports bounded CAPS/CLEAR/APPEND/READ/CRC. Session and sequence correlate operations, not authentication. Duplicate requests must not repeat mutation. Fresh HELLO invalidates cached results and incomplete pairing. Planned healthy-idle renewal starts at sequence >= 0xff00 only without pending work or maintenance ownership; nonempty remote RAM blocks renewal until explicit clear. No ambiguous-request automatic replay or RF changes on renewal.

## Wi-Fi and service interface

Wi-Fi exposes CAPS, bounded scan/AP pages (four entries, 32-byte SSID, 14-byte page payload), typed STA state and leave. Open-AP join is explicit; protected credentials remain within ESP RAM/SDK and never travel over CRC-only NodeLink. Service Word V0 uses a six-byte request and eight-byte correlated reply; service 1 is setup pairing with bounded selectors 0–19. No arbitrary RPC.

The permanent network task owns SDK/HTTP/crypto/RF, publishes completed snapshots under short critical sections and uses a bounded mailbox; UART task owns framing, sequence/session and cache. No SDK operations in ISR or critical section. Allocation failure rejects network mutation while transport remains available. HELLO cancels queued stale work or abandons stale completion; established AP/STA remains independent of NodeLink session lifetime.

## Protected provisioning

Explicit setup activation, independently derived temporary WPA2 key from ephemeral X25519/BLAKE2b, public words only over physically trusted USB/UART. This does not authenticate an actively substituted wired peer. Bind provisioning HTTP only to setup AP, bounded 2048-byte header and 320-byte POST body, strict framing/Host/Origin, no credential echo/persistence. Drain and close setup HTTP before the live APSTA→STA switch; wait for AP_STOP/netif barrier and verify STA DHCP. Do not restart the driver for the transition. No browser countdown or automatic success disconnect; retain bounded SDK operations and explicit leave. Preserve watchdog and first-fault diagnostics. No WAN exposure.

## LAN Dashboard

Read-only GET / and /api/status, independent 128-bit credential, TLS-only Basic authentication, strict Host/Origin and bounded 2048-byte headers. A single-client nonblocking transport has a 15 s absolute deadline and 250 ms cooldown; stop and wipe on lease invalidation/change. Backend pins TLS1.2 ECDHE-ECDSA/P-256/AES128-GCM-SHA256, exact STA IPv4:443, disables renegotiation and no plaintext fallback. The offline identity module creates an ephemeral self-signed P-256 leaf with a single IPv4 SAN, digital-signature key usage, serverAuth EKU, CA:FALSE and SHA-256 fingerprint. Validity is supplied trusted UTC minus 300 s through UTC plus 86,400 s. Preparation requires the same lease generation/IP and time within validity and consumes the private DER input on success or rejection. It does not start the listener. The admission controller seeds SDK CTR-DRBG from 48 bytes of independently qualified entropy, with reseed interval 128 calls; catastrophic repeated/flat samples or source failure reject activation or revoke the session. These checks are not entropy estimation. Trusted UTC is anchored once to owner-supplied monotonic milliseconds, with a 60 s enrollment deadline and maximum poll gap, 32-bit tick wrap permitted, no clock resynchronization, and absolute expiry before further TLS I/O. The explicit local enrollment confirmation must match the generated certificate fingerprint and supply an independently admitted 128-bit credential; the writable credential input is consumed/wiped. A change in IP, generation, netmask, gateway, STA state or entropy qualification revokes admission. No listener before confirmation and no automatic rearm. The caller must authenticate UTC, enrollment and credential delivery and provide qualified entropy; a trust flag is not a peer-authentication mechanism. No trust-on-first-use or insecure browser bypass. The exact target composed context is 7,320 B before dynamic TLS/crypto allocation; owner RAM allocation, full target integration and resource qualification remain pending. ESP-observed counters are not STM32 readiness; add a cached, bounded kernel snapshot separately.

## Future typed control

ESP holds a bounded versioned mailbox polled by STM32. STM32 validates allowlisted requests, owns execution and correlated result. No arbitrary UART, unrestricted terminal, reset, Flash or watchdog suppression through web control.

Maintain the [functional preservation budget](ESP016_FULL_OS_FUNCTIONAL_PRESERVATION_BUDGET_20261125.md) and existing ABI/ownership/recovery. See [Wi-Fi plan](ESP01_WIFI_STM32_FIRST_V0_PLAN.md) and [current state](CURRENT_STATE.md) for qualification limits.
