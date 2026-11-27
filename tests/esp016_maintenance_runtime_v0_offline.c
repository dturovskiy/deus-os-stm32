/* ESP01-016 runtime proof boundary, no peripheral writes in native mock.
 * Production intent source is linked unmodified in REAL_DENY mode;
 * TEST-ONLY synthetic event mode verifies transitions/negative attacks.
 * NOT an on-target measurement, signed release or owner GO.
 */
#if defined(__arm__) || defined(__thumb__)
#error "ARM target must never compile this runtime fixture"
#endif
#include <stdint.h>
#include <stdio.h>
#include "kernel/esp016_maintenance_runtime_v0.h"
#include "kernel/esp016_board_local_intent_v0.h"
#include "drivers/usb_device.h"
#define CK(c) do{if(!(c)){printf("RUNTIME_FAIL line=%d expr=%s\n",__LINE__,#c);return 2;}}while(0)
volatile usb_device_diagnostics_t usb_device_diagnostics;
static esp016_maintenance_runtime_v0_t s;
static uint32_t config,init_n,arm_n,rom_n,service_n,abort_n,intent_n;
static int intend,arm_ok,rom_ok,svc_fail,usb_in_arm;
int usb_management_is_configured(void){return config==1u;}
#ifndef ESP016_TEST_REAL_DENY
int esp016_board_local_intent_v0_poll(void)
{
 ++intent_n;return intend;
}
#endif
void esp016_maintenance_boardloop_v0_init(
 esp016_maintenance_boardloop_v0_t *b)
{
 ++init_n;
 b->phase=ESP016_BOARDLOOP_LOCKED;
 b->local.state=ESP016_LOCAL_ROM_LOCKED;
 b->usb40.ingress.session=&b->session;
 b->usb40.uart_adapter=&b->uart;
}
void esp016_maintenance_boardloop_v0_abort(
 esp016_maintenance_boardloop_v0_t *b)
{
 ++abort_n;
 b->phase=ESP016_BOARDLOOP_FAULT;
 b->local.state=ESP016_LOCAL_ROM_FAULT;
}
int esp016_maintenance_boardloop_v0_local_arm_once(
 esp016_maintenance_boardloop_v0_t *b,uint16_t tag,uint32_t now)
{
 (void)now;
 ++arm_n;
 if(usb_in_arm)++usb_device_diagnostics.management_rx_byte_count;
 if(b!=&s.loop || tag!=0x1601u || !arm_ok)return 0;
 b->phase=ESP016_BOARDLOOP_ARMED;return 1;
}
int esp016_maintenance_boardloop_v0_local_rom_once(
 esp016_maintenance_boardloop_v0_t *b,uint32_t now)
{
 (void)now;++rom_n;
 if(b!=&s.loop || !rom_ok)return 0;
 b->phase=ESP016_BOARDLOOP_ROM_ONCE;return 1;
}
int esp016_maintenance_boardloop_v0_service(
 esp016_maintenance_boardloop_v0_t *b,uint32_t now)
{
 (void)now;++service_n;
 return b!=&s.loop || svc_fail?-1:0;
}
static void reset(void)
{
 config=init_n=arm_n=rom_n=service_n=abort_n=intent_n=0u;
 intend=0;arm_ok=1;rom_ok=1;svc_fail=0;usb_in_arm=0;
 usb_device_diagnostics.bus_reset_count=0u;
 usb_device_diagnostics.management_rx_byte_count=0u;
 usb_device_diagnostics.management_rx_drop_count=0u;
 usb_device_diagnostics.management_tx_drop_count=0u;
 usb_device_diagnostics.error_count=0u;
 usb_device_diagnostics.pma_overrun_count=0u;
 esp016_maintenance_runtime_v0_init(&s);
}
static int idle_and_preconfig(void)
{
 reset();
 CK(init_n==1u && s.phase==ESP016_RUNTIME_LOCKED);
 CK(s.loop.usb40.ingress.session==&s.loop.session);
 CK(s.loop.usb40.uart_adapter==&s.loop.uart);
 CK(esp016_maintenance_runtime_v0_service(&s,1u)==0);
 CK(s.usb_generation_bound==0u && arm_n==0u);
 config=1u;usb_device_diagnostics.bus_reset_count=3u;
 CK(esp016_maintenance_runtime_v0_service(&s,2u)==0);
 CK(s.usb_reset_baseline==3u && s.usb_generation_bound==1u);
 CK(arm_n==0u && rom_n==0u && service_n==0u);
 puts("RUNTIME_DISARMED_IDLE_NO_HOST_TO_ROM=PASS");
 return 0;
}
static int prelocal_host_rejected(void)
{
 reset();config=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,1u)==0);
 ++usb_device_diagnostics.management_rx_byte_count; /* USB OP data */
 CK(esp016_maintenance_runtime_v0_service(&s,2u)==-1);
 CK(s.phase==ESP016_RUNTIME_FAULT && abort_n==1u);
 CK(arm_n==0u && rom_n==0u && service_n==0u);
 CK(esp016_maintenance_runtime_v0_service(&s,3u)==-1);
 CK(abort_n==1u);
 reset();config=1u;
 usb_device_diagnostics.management_rx_byte_count=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,1u)==-1);
 CK(arm_n==0u && rom_n==0u);
 puts("RUNTIME_EARLY_USB_INPUT_TERMINAL_NO_GPIO=PASS");
 return 0;
}
static int generation_and_errors(void)
{
 reset();config=1u;usb_device_diagnostics.bus_reset_count=4u;
 CK(esp016_maintenance_runtime_v0_service(&s,1u)==0);
 ++usb_device_diagnostics.bus_reset_count; /* same USB config now */
 CK(esp016_maintenance_runtime_v0_service(&s,2u)==-1);
 CK(arm_n==0u);
 reset();config=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,1u)==0);
 usb_device_diagnostics.management_rx_drop_count=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,2u)==-1);
 reset();config=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,1u)==0);
 usb_device_diagnostics.management_tx_drop_count=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,2u)==-1);
 reset();config=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,1u)==0);
 usb_device_diagnostics.error_count=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,2u)==-1);
 reset();config=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,1u)==0);
 usb_device_diagnostics.pma_overrun_count=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,2u)==-1);
 reset();config=1u;
 CK(esp016_maintenance_runtime_v0_service(&s,1u)==0);
 config=0u;
 CK(esp016_maintenance_runtime_v0_service(&s,2u)==-1);
 CK(arm_n==0u && rom_n==0u);
 puts("RUNTIME_USB_RESET_DROP_ERROR_DISCONNECT_DENIED=PASS");
 return 0;
}
#ifndef ESP016_TEST_REAL_DENY
static int simulated_local_attempts(void)
{
 reset();config=1u;intend=-1;
 CK(esp016_maintenance_runtime_v0_service(&s,10u)==-1);
 CK(arm_n==0u && rom_n==0u);
 reset();config=1u;intend=1;arm_ok=0;
 CK(esp016_maintenance_runtime_v0_service(&s,10u)==-1);
 CK(arm_n==1u && rom_n==0u && s.phase==ESP016_RUNTIME_FAULT);
 CK(esp016_maintenance_runtime_v0_service(&s,11u)==-1);
 CK(arm_n==1u && rom_n==0u);
 reset();config=1u;intend=1;usb_in_arm=1;
 CK(esp016_maintenance_runtime_v0_service(&s,10u)==-1);
 CK(arm_n==1u && rom_n==0u && abort_n==1u);
 reset();config=1u;intend=1;rom_ok=0;
 CK(esp016_maintenance_runtime_v0_service(&s,10u)==-1);
 CK(arm_n==1u && rom_n==1u && abort_n==1u);
 reset();config=1u;intend=1;
 CK(esp016_maintenance_runtime_v0_service(&s,10u)==1);
 CK(s.phase==ESP016_RUNTIME_ROM_SESSION && arm_n==1u && rom_n==1u);
 CK(esp016_maintenance_runtime_v0_service(&s,11u)==0);
 CK(service_n==1u && arm_n==1u && rom_n==1u);
 svc_fail=1;
 CK(esp016_maintenance_runtime_v0_service(&s,12u)==-1);
 CK(s.phase==ESP016_RUNTIME_FAULT && abort_n==1u);
 CK(esp016_maintenance_runtime_v0_service(&s,13u)==-1);
 CK(service_n==2u && arm_n==1u && rom_n==1u);
 puts("RUNTIME_TEST_ONLY_LOCAL_EVENT_ONE_SHOT_AND_FAULT=PASS");
 return 0;
}
#endif
int main(void)
{
 CK(idle_and_preconfig()==0);
 CK(prelocal_host_rejected()==0);
 CK(generation_and_errors()==0);
#ifdef ESP016_TEST_REAL_DENY
 reset();config=1u;
 for(unsigned i=0;i<5u;i++)
  CK(esp016_maintenance_runtime_v0_service(&s,i)==0);
 CK(arm_n==0u && rom_n==0u && service_n==0u);
 CK(esp016_board_local_intent_v0_poll()==0);
 puts("RUNTIME_REAL_PRODUCT_INTENT_DENY_NO_ROM=PASS");
#else
 CK(simulated_local_attempts()==0);
#endif
 puts("ESP016_RUNTIME_SEAM=PASS_NO_DEVICE");
 return 0;
}
