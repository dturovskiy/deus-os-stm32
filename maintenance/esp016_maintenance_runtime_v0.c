/* ESP01-016 dedicated STM32 maintenance runtime dispatcher.
 * Calls a genuinely board-local intent source only; the shipped source
 * implementation returns DENY. Never accepts owner rights from USB.
 * Flash/ROM byte streams can ONLY reach USB40 AFTER successful local
 * admission, which itself requires six independently proven predicates.
 * No attempt to infer rail/current, physical pad voltages, or signed floor.
 */
#include "kernel/esp016_maintenance_runtime_v0.h"
#include "kernel/esp016_board_local_intent_v0.h"
#include "drivers/usb_device.h"
#if defined(DEUS_ESP016_RUNTIME_HOST_MOCK) && \
    (defined(__arm__) || defined(__thumb__))
#error "ESP016 runtime fixture forbidden in ARM firmware"
#endif

static int prelocal_usb_unchanged(const esp016_maintenance_runtime_v0_t *r)
{
 return r!=0 && r->usb_generation_bound==1u &&
   usb_management_is_configured()==1 &&
   usb_device_diagnostics.bus_reset_count==r->usb_reset_baseline &&
   /* Reject any stale/queued pre-GO bytes, not merely dropped frames.
    * This is intentionally stricter than the active USB40 stream. */
   usb_device_diagnostics.management_rx_byte_count==0u &&
   usb_device_diagnostics.management_rx_drop_count==0u &&
   usb_device_diagnostics.management_tx_drop_count==0u &&
   usb_device_diagnostics.error_count==0u &&
   usb_device_diagnostics.pma_overrun_count==0u;
}
void esp016_maintenance_runtime_v0_abort(
 esp016_maintenance_runtime_v0_t *r)
{
 if(r==0)return;
 if(r->phase!=ESP016_RUNTIME_FAULT)
  esp016_maintenance_boardloop_v0_abort(&r->loop);
 r->phase=ESP016_RUNTIME_FAULT;
}
void esp016_maintenance_runtime_v0_init(
 esp016_maintenance_runtime_v0_t *r)
{
 if(r==0)return;
 r->phase=ESP016_RUNTIME_FAULT;
 r->usb_generation_bound=0u;
 r->usb_reset_baseline=0u;
 esp016_maintenance_boardloop_v0_init(&r->loop);
 r->phase=ESP016_RUNTIME_LOCKED;
}
int esp016_maintenance_runtime_v0_service(
 esp016_maintenance_runtime_v0_t *r,uint32_t now)
{
 int request,rc;
 if(r==0 || r->phase==ESP016_RUNTIME_FAULT)return -1;
 if(r->phase==ESP016_RUNTIME_ROM_SESSION){
  /* Rechecks USB generation/pads/owner/transport in local admission.
   * USB40 parser is reached ONLY behind the active local state. */
  rc=esp016_maintenance_boardloop_v0_service(&r->loop,now);
  if(rc<0){esp016_maintenance_runtime_v0_abort(r);return -1;}
  return rc;
 }
 if(r->phase!=ESP016_RUNTIME_LOCKED){
  esp016_maintenance_runtime_v0_abort(r);return -1;
 }
 if(usb_management_is_configured()!=1){
  if(r->usb_generation_bound==1u){
   esp016_maintenance_runtime_v0_abort(r);return -1;
  }
  return 0;
 }
 if(r->usb_generation_bound==0u){
  r->usb_reset_baseline=usb_device_diagnostics.bus_reset_count;
  r->usb_generation_bound=1u;
 }
 if(!prelocal_usb_unchanged(r)){
  esp016_maintenance_runtime_v0_abort(r);return -1;
 }
 /* This source is always DENY in actual firmware. Only a future
  * independently attested LOCAL event may advance; never USB bytes. */
 request=esp016_board_local_intent_v0_poll();
 if(request==0)return 0;
 if(request!=1 || !prelocal_usb_unchanged(r)){
  esp016_maintenance_runtime_v0_abort(r);return -1;
 }
 /* Consume one owner event before touching the board controller:
  * missing proof and uncertain partial ROM pulses CANNOT be retried. */
 r->phase=ESP016_RUNTIME_FAULT;
 if(esp016_maintenance_boardloop_v0_local_arm_once(
       &r->loop,0x1601u,now)!=1)return -1;
 if(!prelocal_usb_unchanged(r) ||
    esp016_maintenance_boardloop_v0_local_rom_once(
      &r->loop,now)!=1){
  esp016_maintenance_boardloop_v0_abort(&r->loop);
  return -1;
 }
 r->phase=ESP016_RUNTIME_ROM_SESSION;
 return 1;
}
