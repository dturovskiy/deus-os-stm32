/* ESP01-016 isolated source-only STM32 maintenance runtime.
 * No USB opcode may grant local ARM/ROM authorization. The only local
 * intent provider is permanently DENY until separately designed and
 * independently attested board-local physical GO hardware is available.
 * NOT signable/installable without a fresh proof and native target checks.
 */
#ifndef ESP016_MAINTENANCE_RUNTIME_V0_H
#define ESP016_MAINTENANCE_RUNTIME_V0_H
#include <stdint.h>
#include "kernel/esp016_maintenance_boardloop_v0.h"
enum {
 ESP016_RUNTIME_LOCKED=0u,
 ESP016_RUNTIME_ROM_SESSION=1u,
 ESP016_RUNTIME_FAULT=2u
};
typedef struct {
 esp016_maintenance_boardloop_v0_t loop;
 uint32_t usb_reset_baseline;
 uint8_t usb_generation_bound;
 uint8_t phase;
} esp016_maintenance_runtime_v0_t;
void esp016_maintenance_runtime_v0_init(
 esp016_maintenance_runtime_v0_t *r);
/* Thread-mode bounded service. Returns 0 idle, 1 local ROM accepted,
 * -1 terminal fault. USB data before a genuinely local intent is a
 * terminal unsafe pre-session transaction, NOT an authorization request.
 */
int esp016_maintenance_runtime_v0_service(
 esp016_maintenance_runtime_v0_t *r,uint32_t now_ms);
void esp016_maintenance_runtime_v0_abort(
 esp016_maintenance_runtime_v0_t *r);
#endif
