# Roadmap

The active priority is a working authenticated local Web Dashboard while retaining full normal STM32 functionality.

## Current sequence

1. Completed on the development bench: STM32-owned ESP app update and verified return to normal operation; NodeLink HELLO, remote RAM and Wi-Fi scan.
2. Completed on the bench: explicitly enabled protected setup AP, local WPA2 provisioning, APSTA to STA transition, actual DHCP and retained NodeLink connection.
3. Implemented offline: planned healthy-idle NodeLink session renewal with explicit session-local RAM ownership guard. Qualify physical long-running renewal and bounded failure behavior.
4. Implemented offline: read-only HTML/JSON Dashboard, bounded request parser, TLS transport state machine and pinned SDK mbedTLS backend. Ephemeral P-256 server identity generation and lease/time-bound preparation are offline-qualified. The offline admission controller adds qualified-entropy CTR-DRBG, monotonic UTC anchoring, explicit fingerprint confirmation, independent credential consumption and lease/expiry shutdown. Host/ESP enrollment now authenticates UTC, lease and certificate using a one-use directional setup KX root and derives the Dashboard credential independently. Native cross-language TLS interop passes. Typed NodeLink and STA-owner integration now passes native tests and the full ESP link; activation stays disabled without a qualified provider. Close the 12 B STM32 Flash overflow, qualify Host USB/KX, hardware entropy and browser trust, and measure full resources.
5. Add compact authenticated STM32 health, uptime, memory and UART telemetry snapshots. Qualify Flash/SRAM/stack/heap, complete target builds, update/recovery compatibility and physical browser access without degrading Wi-Fi or NodeLink.
6. Only after read-only qualification, add a versioned typed mailbox, STM32 admission and correlated results; start with a safe allowlisted operation. No raw terminal, arbitrary UART, reset or Flash through the Dashboard.
7. Expand Display, GPIO, scheduler/application and remote RAM views as measured resource budgets allow. Persistent network profiles and Internet-facing services are separate scopes.

## Constraints

Preserve USB, authenticated bootloader/update, application runtime, scheduler, OLED and asset/persistence. STM32 owns hardware and policy; ESP owns network protocol, authentication and UI. Retain existing resource limits, independent recovery and fail-closed ownership. No secret or operator-specific artifact belongs in the public repository. See [CURRENT_STATE.md](CURRENT_STATE.md) and [ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md](ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md).
