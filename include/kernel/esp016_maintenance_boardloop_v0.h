/* ESP01-016 ONE owned STM32 maintenance state container.
 * Source integration only: not installed, signed or wired to a USB opcode.
 * A USB frame cannot call arm/rom_once and cannot provide proof callbacks.
 * Only independently qualified board-local code may invoke arm/rom_once.
 */
#ifndef ESP016_MAINTENANCE_BOARDLOOP_V0_H
#define ESP016_MAINTENANCE_BOARDLOOP_V0_H
#include <stdint.h>
#include "kernel/esp016_local_rom_admission_v0.h"
#include "kernel/esp016_board_local_authority_v0.h"

enum {
 ESP016_BOARDLOOP_COLD=0u,
 ESP016_BOARDLOOP_LOCKED=1u,
 ESP016_BOARDLOOP_ARMED=2u,
 ESP016_BOARDLOOP_ROM_ONCE=3u,
 ESP016_BOARDLOOP_FAULT=4u
};
typedef struct {
 esp016_maintenance_session_v0_t session;
 esp016_stm32_uart_adapter_v0_t uart;
 esp016_usb40_platform_v0_t usb40;
 esp016_local_rom_admission_v0_t local;
 uint8_t phase;
} esp016_maintenance_boardloop_v0_t;

void esp016_maintenance_boardloop_v0_init(
 esp016_maintenance_boardloop_v0_t *ctx);
/* LOCAL call only, not bound to Host USB, NodeLink, or a packet field.
 * Fixed immutable six-condition production callbacks (currently DENY).
 * No caller-supplied callback table; tag is anti-mixup, not credentials.
 * One invocation total until reboot, including denied attempts.
 */
int esp016_maintenance_boardloop_v0_local_arm_once(
 esp016_maintenance_boardloop_v0_t *ctx,uint16_t session_tag,
 uint32_t now_ms);
/* A distinct second LOCAL call, only after arm() succeeded and physical
 * owner GO has been freshly qualified. Not a USB request dispatcher.
 * A rejected/ambiguous request is terminal; never retry a ROM pulse.
 */
int esp016_maintenance_boardloop_v0_local_rom_once(
 esp016_maintenance_boardloop_v0_t *ctx,uint32_t now_ms);
/* One bounded cooperative thread-mode pump. Only admitted local
 * state can call the underlying USB40/USART2 service via local gate.
 */
int esp016_maintenance_boardloop_v0_service(
 esp016_maintenance_boardloop_v0_t *ctx,uint32_t now_ms);
void esp016_maintenance_boardloop_v0_abort(
 esp016_maintenance_boardloop_v0_t *ctx);
#endif
