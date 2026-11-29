# ESP8266 service node

The ESP8266 provides bounded services over NodeLink; STM32 remains the full control plane. The node firmware implements bounded request/response, session and duplicate handling, remote RAM and optional Wi-Fi services. The Wi-Fi network owner separates SDK/HTTP/RF work from UART transport.

The isolated maintenance bridge is not part of normal network operation. Keep ROM entry, update and recovery separate from the service node lifetime. See [distributed runtime architecture](../../docs/ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md), [Wi-Fi plan](../../docs/ESP01_WIFI_STM32_FIRST_V0_PLAN.md) and [current qualification](../../docs/CURRENT_STATE.md).

Private host-side operator scripts and images are not shipped here.
