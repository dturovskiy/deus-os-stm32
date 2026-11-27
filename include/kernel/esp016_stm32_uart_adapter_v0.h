/* ESP01-016 STM32 USART2 <-> privileged maintenance coordinator adapter.
 * SOURCE ONLY. DISARMED firmware may link this code but MUST NOT bind
 * it to any USB request or invoke session_begin. No GPIO0/EN changes.
 * RX ring is a pre-existing 256B IRQ38 producer; max drain 40B/call.
 */
#ifndef ESP016_STM32_UART_ADAPTER_V0_H
#define ESP016_STM32_UART_ADAPTER_V0_H
#include <stdint.h>
#include "kernel/esp016_maintenance_session_v0.h"
enum {
 ESP016_STM32_UART_115200_BRR=0x0139u,
 ESP016_STM32_UART_TXE_TC_SPINS=30000u,
 ESP016_STM32_UART_MAX_RX_SPAN=40u
};
typedef struct {
 uint32_t tx_bytes_at_start,rx_errors_at_start,rx_dropped_at_start;
 /* ISR-accepted RX bytes, independent of the software ring's draining.
  * A late ACK after an empty-ring read may never authorize another SYNC. */
 uint32_t sync_rx_bytes_baseline;
 uint8_t faulted;
 uint8_t rom_rx_armed_once,sync_sent_once;
} esp016_stm32_uart_adapter_v0_t;
/* One session only, must reinit MCU to clear a latched adapter fault.
 * Initialization itself does not arm RXNEIE or transmit a byte. */
void esp016_stm32_uart_adapter_v0_init(
 esp016_stm32_uart_adapter_v0_t *a);
/* READ ONLY before any ESP GPIO mutation: real USART2 BRR/CR1/SR and
 * driver counters, including foreign NodeLink RXNEIE ownership. No
 * register writes, IRQ/ring reset or sticky-fault mutation.
 * Transport safety alone is NOT physical owner authorization. */
int esp016_stm32_uart_adapter_v0_preflight_disarmed(
 const esp016_stm32_uart_adapter_v0_t *a);
/* Only AFTER separately qualified board-local ROM state and exclusive
 * NodeLink maintenance ownership: arm RXNEIE exactly once, clearing stale
 * 74880 boot bytes while keeping 115200 BRR. A pre-armed UART, wrong BRR,
 * missing UE/TE/RE, counters drift or failed readback is terminal.
 * No GPIO/EN/reset or TX; never call from USB dispatcher. */
int esp016_stm32_uart_adapter_v0_arm_rom_rx_once(
 esp016_stm32_uart_adapter_v0_t *);
/* Called on any owner-local session abort. Disarms USART2 IRQ38 ONLY if
 * this adapter actually armed it; never touches preexisting NodeLink RX.
 * Sticky failure, never permits re-arm or silent retry. */
void esp016_stm32_uart_adapter_v0_abort(
 esp016_stm32_uart_adapter_v0_t *);
/* Assemble trusted local callback interface, not a USB access token.
 * Caller must separately prove ESP supply and owner/local physical
 * admission before allowing ROM transition. No hardware action here. */
esp016_session_uart_v0_t esp016_stm32_uart_adapter_v0_port(
 esp016_stm32_uart_adapter_v0_t *a);
/* Checks real USB bus and USART2 dropped/error counters; no clearing.
 * Returns -1 if adapter already faulted, null, or malformed. */
int esp016_stm32_uart_adapter_v0_snapshot(
 const esp016_stm32_uart_adapter_v0_t *a,
 esp016_session_diag_v0_t *out);
/* Drains existing USART2 IRQ38 RX ring, at most 40 bytes per call.
 * Returns 0 no data, 1..40 accepted, -1 sticky failure. Not a
 * certification of ESP pad voltage; caller feeds ROM RX grammar. */
int esp016_stm32_uart_adapter_v0_read(
 esp016_stm32_uart_adapter_v0_t *a,uint8_t out[40]);
#endif
