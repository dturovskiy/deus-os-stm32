/* Source-only seam regression. Admission/UART/platform are TEST STUBS,
 * fixed board-authority six-DENY callbacks are the ACTUAL product source.
 * Never compile this fixture into an ARM firmware or claim physical GO.
 */
#if defined(__arm__) || defined(__thumb__)
#error "ESP016 BOARDLOOP mock fixture forbidden on ARM"
#endif
#include <stdint.h>
#include <stdio.h>
#include "kernel/esp016_maintenance_boardloop_v0.h"
#define CK(cond) do{if(!(cond)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#cond);return 2;}}while(0)
static esp016_maintenance_boardloop_v0_t b;
static unsigned init_calls,arm_calls,rom_calls,service_calls,abort_calls;
static int admission_ok,rom_ok,service_fail;
static const esp016_local_rom_qualifiers_v0_t *seen_proofs;
static uint16_t seen_tag;

void esp016_usb40_platform_v0_init(esp016_usb40_platform_v0_t *p,
 esp016_maintenance_session_v0_t *s,esp016_stm32_uart_adapter_v0_t *a)
{
 ++init_calls;
 p->uart_adapter=a;p->ingress.session=s;p->state=0u;
 p->ingress.state=ESP016_USB40_STATE_LOCKED;
 s->state=ESP016_SESSION_COLD;
 a->rom_rx_armed_once=0u;
}
void esp016_local_rom_admission_v0_init(esp016_local_rom_admission_v0_t *a)
{a->state=ESP016_LOCAL_ROM_LOCKED;}
void esp016_local_rom_admission_v0_abort(esp016_local_rom_admission_v0_t *a)
{++abort_calls;a->state=ESP016_LOCAL_ROM_FAULT;}
int esp016_local_rom_admission_v0_arm(esp016_local_rom_admission_v0_t *a,
 esp016_usb40_platform_v0_t *p,const esp016_local_rom_qualifiers_v0_t *q,
 uint16_t tag,uint32_t now)
{
 (void)now;
 ++arm_calls;seen_proofs=q;seen_tag=tag;
 if(p!=&b.usb40 || a!=&b.local || !admission_ok)return 0;
 a->state=ESP016_LOCAL_ROM_ARMED;return 1;
}
int esp016_local_rom_admission_v0_rom_once(
 esp016_local_rom_admission_v0_t *a,uint32_t now)
{
 (void)now;++rom_calls;
 if(a!=&b.local || !rom_ok)return 0;
 a->state=ESP016_LOCAL_ROM_EN_LOW;return 1;
}
int esp016_local_rom_admission_v0_service(
 esp016_local_rom_admission_v0_t *a,uint32_t now)
{
 (void)now;++service_calls;
 return a!=&b.local || service_fail?-1:0;
}
static void setup(int allow,int rom)
{
 init_calls=arm_calls=rom_calls=service_calls=abort_calls=0;
 admission_ok=allow;rom_ok=rom;service_fail=0;seen_proofs=0;seen_tag=0;
 esp016_maintenance_boardloop_v0_init(&b);
}
static int real_authority_fixed_deny(void)
{
 const esp016_local_rom_qualifiers_v0_t *q=
    esp016_board_local_authority_v0_fixed();
 CK(q!=0 && q->owner_go && q->signed_recovery_and_floor_ok &&
    q->esp_power_and_current_ok && q->esp_straps_and_pullups_ok &&
    q->node_transport_exclusive && q->esp_rom_pad_levels_ok);
 CK(q->owner_go(q->ctx)==0 && q->signed_recovery_and_floor_ok(q->ctx)==0);
 CK(q->esp_power_and_current_ok(q->ctx)==0 &&
    q->esp_straps_and_pullups_ok(q->ctx)==0);
 CK(q->node_transport_exclusive(q->ctx)==0 &&
    q->esp_rom_pad_levels_ok(q->ctx)==0);
 puts("BOARDLOOP_ACTUAL_FIXED_AUTHORITY_ALL_SIX_DENY=PASS");
 return 0;
}
static int idle_and_invalid(void)
{
 setup(0,0);
 CK(init_calls==1u && b.phase==ESP016_BOARDLOOP_LOCKED);
 CK(b.usb40.ingress.session==&b.session && b.usb40.uart_adapter==&b.uart);
 CK(b.local.state==ESP016_LOCAL_ROM_LOCKED);
 CK(esp016_maintenance_boardloop_v0_service(&b,10u)==0);
 CK(arm_calls==0u && rom_calls==0u && service_calls==0u);
 CK(esp016_maintenance_boardloop_v0_local_arm_once(&b,0u,11u)==0);
 CK(b.phase==ESP016_BOARDLOOP_FAULT && abort_calls==1u);
 CK(esp016_maintenance_boardloop_v0_local_arm_once(&b,0x1632u,12u)==0);
 CK(arm_calls==0u && rom_calls==0u);
 puts("BOARDLOOP_IDLE_AND_INVALID_SESSION_TAG_DENIED=PASS");
 return 0;
}
static int denied_local_auth_sticky(void)
{
 setup(0,0);
 CK(esp016_maintenance_boardloop_v0_local_arm_once(&b,0x1632u,1u)==0);
 CK(b.phase==ESP016_BOARDLOOP_FAULT && arm_calls==1u && rom_calls==0u);
 CK(seen_proofs==esp016_board_local_authority_v0_fixed());
 CK(seen_tag==0x1632u);
 CK(esp016_maintenance_boardloop_v0_local_arm_once(&b,0x1633u,2u)==0);
 CK(esp016_maintenance_boardloop_v0_local_rom_once(&b,3u)==0);
 CK(esp016_maintenance_boardloop_v0_service(&b,4u)<0);
 CK(arm_calls==1u && rom_calls==0u && service_calls==0u);
 puts("BOARDLOOP_LOCAL_AUTH_FAIL_CLOSED_NO_ROM_NO_REPLAY=PASS");
 return 0;
}
static int forced_test_sequence(void)
{
 /* This artificial positive branch is a STUB contract check ONLY.
  * The actual product board authority in this fixture is always DENY. */
 setup(1,0);
 CK(esp016_maintenance_boardloop_v0_local_arm_once(&b,0x1632u,1u)==1);
 CK(b.phase==ESP016_BOARDLOOP_ARMED);
 CK(esp016_maintenance_boardloop_v0_service(&b,2u)==0);
 CK(service_calls==1u && rom_calls==0u);
 CK(esp016_maintenance_boardloop_v0_local_rom_once(&b,3u)==0);
 CK(b.phase==ESP016_BOARDLOOP_FAULT && rom_calls==1u);
 CK(esp016_maintenance_boardloop_v0_local_rom_once(&b,4u)==0);
 CK(rom_calls==1u);
 setup(1,1);
 CK(esp016_maintenance_boardloop_v0_local_arm_once(&b,0x1632u,10u)==1);
 CK(esp016_maintenance_boardloop_v0_local_rom_once(&b,11u)==1);
 CK(b.phase==ESP016_BOARDLOOP_ROM_ONCE);
 CK(esp016_maintenance_boardloop_v0_service(&b,12u)==0);
 CK(service_calls==1u);
 service_fail=1;
 CK(esp016_maintenance_boardloop_v0_service(&b,13u)<0);
 CK(b.phase==ESP016_BOARDLOOP_FAULT && abort_calls==1u);
 CK(esp016_maintenance_boardloop_v0_service(&b,14u)<0);
 CK(service_calls==2u);
 puts("BOARDLOOP_TEST_STUB_ONESHOT_SERVICE_FAULT_NO_REPLAY=PASS");
 return 0;
}
static int second_arm_is_terminal(void)
{
 setup(1,1);
 CK(esp016_maintenance_boardloop_v0_local_arm_once(&b,0x1632u,1u)==1);
 CK(esp016_maintenance_boardloop_v0_local_arm_once(&b,0x1632u,2u)==0);
 CK(b.phase==ESP016_BOARDLOOP_FAULT);
 CK(arm_calls==1u && rom_calls==0u && abort_calls==1u);
 puts("BOARDLOOP_DOUBLE_LOCAL_ARM_ABORTS_WITHOUT_ROM=PASS");
 return 0;
}
int main(void)
{
 CK(real_authority_fixed_deny()==0);
 CK(idle_and_invalid()==0);
 CK(denied_local_auth_sticky()==0);
 CK(forced_test_sequence()==0);
 CK(second_arm_is_terminal()==0);
 puts("ESP016_BOARDLOOP_SOURCE_SEAM_OFFLINE=PASS_NO_DEVICE");
 return 0;
}
