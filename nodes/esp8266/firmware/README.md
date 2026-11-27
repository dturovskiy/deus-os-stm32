# Deus OS ESP-01 RTOS SDK application

The standalone legacy app implements frozen DNL REV2 NodeLink HELLO/PING/CRC/session behavior. The isolated wifi_lab candidate extends the same bounded protocol with optional RAM V0 and Wi-Fi V0/V1 services; it does not replace the legacy source by default. Build with the separately qualified ESP8266 RTOS SDK 3.4 and Xtensa toolchain. Do not flash bootloader or partition data as a side effect of an app-only operation.

## Product source

- wifi_lab/node_ram_v0.c/.h: optional 1024-byte session-local RAM object.
- wifi_lab/wifi_node_dispatch_v0.c and wifi_node_extension_v0.c: session-aware request and reply validation.
- wifi_lab/wifi_scan_v0.c, wifi_sta_v1.c and wifi_node_sdk_bridge_v0.c: bounded scan, open AP selection and STA status/leave.
- wifi_lab/sdkconfig.binary_uart_ram_sta.defaults: isolated binary-UART config without SDK console or persistent Wi-Fi settings.
- wifi_lab/wifi_rf_trace_v1.h: opt-in best-effort RTC diagnostics for SDK phase, reset cause, heap and stack.

Public C regression sources remain in tests; owner-local Python wrappers and exact native build/flash operators are held outside Git. No automatic RF start, scan retry, password transport or credential-bearing Wi-Fi operation. Physical NodeLink and distributed RAM worked; RF scan remains unresolved. See the [active STM32 Wi-Fi plan](../../../docs/ESP01_WIFI_STM32_FIRST_V0_PLAN.md). Original exact native and physical results are held in the owner workspace.
