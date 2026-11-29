# Optional ESP8266 node — runtime contract

The STM32 normal OS must remain functional with no ESP connected, an unpowered node, a failed handshake or a lost NodeLink session. ESP is not required for boot, scheduler/SVC, watchdog, local display, USB management, normal application service or asset persistence.

Node state and transport failure are local to the optional service. Do not block task0 or watchdog feeding waiting for a node, confuse UART presence with a network connection, automatically retry uncertain mutations or use a stale session. Use bounded RX, explicit session establishment and fail-closed correlation. Fresh HELLO revokes session-local work according to the protocol; established network ownership is separate.

Software-only absence and timeout tests do not establish electrical behavior of a floating/unpowered USART RX line. Actual hardware qualification must retain USB, watchdog, OLED and stack margins without ESP. A board-specific GPIO/IRQ change needs fresh target build and physical verification.

Preserve the authenticated STM32 update/recovery floor: a normal update must advance the committed version; an equal-version recovery candidate is eligible only under the bootloader's explicit recovery conditions. Do not treat historical signed images as current recovery packages.

See [distributed runtime](ESP016_DISTRIBUTED_RUNTIME_ARCHITECTURE_20261125.md), [current product state](CURRENT_STATE.md) and [wiring](ESP01_STM32_FULL_OWNERSHIP_WIRING_V1.md).
