/* ESP01-016 real source composition of one session/UART/USB40/local ROM
 * admission object. No USB request handler, GPIO write, TX, I/O or timer
 * exists in this file. Real physical permission remains fixed DENY.
 *
 * This module is NOT linked into the signed normal24 or disarmed probe.
 * A separately reviewed boot-time owner control (NOT USB input) and
 * independently measured pad/rail/recovery-floor proofs are still missing.
 */
#include "kernel/esp016_maintenance_boardloop_v0.h"

void esp016_maintenance_boardloop_v0_init(
 esp016_maintenance_boardloop_v0_t *ctx)
{
 if(ctx==(esp016_maintenance_boardloop_v0_t *)0)return;
 ctx->phase=ESP016_BOARDLOOP_COLD;
 esp016_usb40_platform_v0_init(&ctx->usb40,&ctx->session,&ctx->uart);
 esp016_local_rom_admission_v0_init(&ctx->local);
 ctx->phase=ESP016_BOARDLOOP_LOCKED;
}

void esp016_maintenance_boardloop_v0_abort(
 esp016_maintenance_boardloop_v0_t *ctx)
{
 if(ctx==(esp016_maintenance_boardloop_v0_t *)0)return;
 if(ctx->phase==ESP016_BOARDLOOP_LOCKED ||
    ctx->phase==ESP016_BOARDLOOP_ARMED ||
    ctx->phase==ESP016_BOARDLOOP_ROM_ONCE)
  esp016_local_rom_admission_v0_abort(&ctx->local);
 ctx->phase=ESP016_BOARDLOOP_FAULT;
}

int esp016_maintenance_boardloop_v0_local_arm_once(
 esp016_maintenance_boardloop_v0_t *ctx,uint16_t tag,uint32_t now)
{
 if(ctx==(esp016_maintenance_boardloop_v0_t *)0)return 0;
 if(ctx->phase!=ESP016_BOARDLOOP_LOCKED || tag==0u){
  esp016_maintenance_boardloop_v0_abort(ctx);return 0;
 }
 /* Latch the one-shot BEFORE touching even the board-local admission.
  * An unsuccessful authorization cannot be retried with different input. */
 ctx->phase=ESP016_BOARDLOOP_FAULT;
 if(esp016_local_rom_admission_v0_arm(&ctx->local,&ctx->usb40,
       esp016_board_local_authority_v0_fixed(),tag,now)!=1)return 0;
 ctx->phase=ESP016_BOARDLOOP_ARMED;
 return 1;
}

int esp016_maintenance_boardloop_v0_local_rom_once(
 esp016_maintenance_boardloop_v0_t *ctx,uint32_t now)
{
 if(ctx==(esp016_maintenance_boardloop_v0_t *)0)return 0;
 if(ctx->phase!=ESP016_BOARDLOOP_ARMED){
  esp016_maintenance_boardloop_v0_abort(ctx);return 0;
 }
 /* A failed/partial EN/GPIO0 pulse may have occurred. Never replay. */
 ctx->phase=ESP016_BOARDLOOP_FAULT;
 if(esp016_local_rom_admission_v0_rom_once(&ctx->local,now)!=1)return 0;
 ctx->phase=ESP016_BOARDLOOP_ROM_ONCE;
 return 1;
}

int esp016_maintenance_boardloop_v0_service(
 esp016_maintenance_boardloop_v0_t *ctx,uint32_t now)
{
 int result;
 if(ctx==(esp016_maintenance_boardloop_v0_t *)0)return -1;
 if(ctx->phase==ESP016_BOARDLOOP_LOCKED)return 0;
 if(ctx->phase!=ESP016_BOARDLOOP_ARMED &&
    ctx->phase!=ESP016_BOARDLOOP_ROM_ONCE)return -1;
 result=esp016_local_rom_admission_v0_service(&ctx->local,now);
 if(result<0)esp016_maintenance_boardloop_v0_abort(ctx);
 return result;
}
