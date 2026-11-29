# Deus OS ESP-01 RTOS SDK application

The standalone legacy app implements NodeLink HELLO/PING/CRC/session behavior. The isolated wifi_lab source extends the bounded protocol with remote RAM, scan, STA provisioning and local network services. Build with the separately pinned ESP8266 RTOS SDK 3.4 and Xtensa toolchain. Use one canonical NodeLink implementation in shared/node_link. App-only updates must not change bootloader or partition data.

## Product source

- NodeLink dispatch/extension, RAM and Wi-Fi scan/STA modules are bounded and session-aware.
- The Dashboard core, TLS state machine and SDK backend are offline candidates; server identity, credentials and network task integration remain pending.
- No automatic reconnect or persistent credentials. Provisioning and network service ownership remain separate from UART framing.

Public C regression sources remain in tests. Exact installed baseline and limits are in [CURRENT_STATE.md](../../../docs/CURRENT_STATE.md); the last verified bench retained DHCP and NodeLink after protected provisioning. Source candidates in this checkout are not necessarily the installed image. See [Wi-Fi design](../../../docs/ESP01_WIFI_STM32_FIRST_V0_PLAN.md) and [distributed architecture](../../../docs/ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md). Private native authoring and physical operators are outside Git.
