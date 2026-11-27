/* ESP01-016 STM32 USBFS/USART2 polling adapter for isolated USB40 ingress.
 * Source-only, not referenced by DISARMED kernel_main. The platform has
 * NO implementation of local ESP GPIO/EN/owner proof. Do not install.
 */
#ifndef ESP016_USB40_PLATFORM_V0_H
#define ESP016_USB40_PLATFORM_V0_H
#include <stdint.h>
#include "kernel/esp016_usb40_ingress_v0.h"
#include "kernel/esp016_stm32_uart_adapter_v0.h"
typedef struct {
 esp016_usb40_ingress_v0_t ingress;
 esp016_stm32_uart_adapter_v0_t *uart_adapter;
 uint8_t state; /* 0 unadmitted, 1 admitted, 2 terminal fault */
} esp016_usb40_platform_v0_t;
void esp016_usb40_platform_v0_init(
 esp016_usb40_platform_v0_t *p,
 esp016_maintenance_session_v0_t *existing_session,
 esp016_stm32_uart_adapter_v0_t *existing_uart);
/* READ ONLY, for trusted local code BEFORE any ESP GPIO mutation.
 * Requires configured USB40, original COLD coordinator, UNARMED USART2
 * adapter and no existing session. Never grants owner or ROM permission. */
int esp016_usb40_platform_v0_preflight_local(
 const esp016_usb40_platform_v0_t *p);
/* Must be called only by independently owner-qualified board-local
 * firmware AFTER RXNEIE enabled by THIS adapter (not a borrowed
 * NodeLink UART) and separate ESP ROM preconditions proven; never
 * reachable from USB payload. */
int esp016_usb40_platform_v0_local_start(
 esp016_usb40_platform_v0_t *p,
 const esp016_usb40_local_proof_v0_t *local_proof,
 uint16_t session_tag,uint32_t now_ms);
/* Single bounded thread-mode USB/RX pump. Reads <=40 USB stream bytes
 * and <=40 UART RX bytes per invocation; actual USB TX enqueue failure
 * latches FAULT. UART spans/TC recheck live USB/UART diagnostics before
 * and after each callback; never retransmit ambiguous UART TX. */
int esp016_usb40_platform_v0_service(
 esp016_usb40_platform_v0_t *p,uint32_t now_ms);
void esp016_usb40_platform_v0_abort(
 esp016_usb40_platform_v0_t *p);
#endif
