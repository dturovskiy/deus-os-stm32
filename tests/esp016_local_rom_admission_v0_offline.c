/* ESP01-016 board-local admission negative/positive tests, NO DEVICE.
 * Compile twice: PHYSICAL=0 default proves permanent disarm, PHYSICAL=1
 * uses MOCK GPIOB/MMIO + MOCK USB40 platform only (not an install build).
 */
#include <stdint.h>
#include <stdio.h>
#include "kernel/esp016_local_rom_admission_v0.h"
#include "drivers/usb_device.h"
volatile usb_device_diagnostics_t usb_device_diagnostics;
#define CK(x) do {if(!(x)){printf("FAIL line=%d expr=%s\n",__LINE__,#x);return 1;}}while(0)
volatile uint32_t esp_gpio_mock_rcc_apb2enr=0u;
volatile uint32_t esp_gpio_mock_gpio_b_crl=0u;
volatile uint32_t esp_gpio_mock_gpio_b_bsrr=0u;
static esp016_local_rom_admission_v0_t a;
static esp016_usb40_platform_v0_t p;
static int owner=1,recovery=1,power_good=1,straps=1,exclusive=1,pads=1;
static unsigned sync_calls=0u,service_calls=0u,aborts=0u,rx_arms=0u;
static unsigned fail_rx_arm=0u;
static int platform_preflight_ok=1;
static unsigned platform_preflight_calls=0u;
int usb_management_is_configured(void){return platform_preflight_ok;}
int esp016_usb40_platform_v0_preflight_local(
 const esp016_usb40_platform_v0_t *platform)
{
 ++platform_preflight_calls;
 return platform==&p && p.state==0u &&
        p.uart_adapter!=0 && platform_preflight_ok;
}
static int service_fails=0;
static int value_owner(void *ctx){(void)ctx;return owner;}
static int value_recovery(void *ctx){(void)ctx;return recovery;}
static int value_power(void *ctx){(void)ctx;return power_good;}
static int value_straps(void *ctx){(void)ctx;return straps;}
static int value_exclusive(void *ctx){(void)ctx;return exclusive;}
static int value_pads(void *ctx){(void)ctx;return pads;}
static esp016_local_rom_qualifiers_v0_t q={
 0,value_owner,value_recovery,value_power,value_straps,
 value_exclusive,value_pads
};
/* Real USART2 arming is tested against the production adapter separately. */
int esp016_stm32_uart_adapter_v0_arm_rom_rx_once(
 esp016_stm32_uart_adapter_v0_t *u)
{
 if(u!=p.uart_adapter || fail_rx_arm)return 0;
 ++rx_arms;return 1;
}
/* The real platform and ingress already have separate native tests.
 * Here local_start verifies the exact callback proof, time, tag and count. */
int esp016_usb40_platform_v0_local_start(
 esp016_usb40_platform_v0_t *platform,
 const esp016_usb40_local_proof_v0_t *proof,uint16_t tag,uint32_t now)
{
 (void)now;
 if(platform!=&p || rx_arms!=1u || tag!=0x1632u ||
    platform->state!=0u ||
    proof==0 || proof->qualified_local_owner_and_esp_rom==0 ||
    proof->qualified_local_owner_and_esp_rom(proof->ctx)!=1)return -1;
 ++sync_calls;platform->state=1u;return 1;
}
int esp016_usb40_platform_v0_service(
 esp016_usb40_platform_v0_t *platform,uint32_t now)
{
 (void)now;
 if(platform!=&p || platform->state!=1u || service_fails)return -1;
 ++service_calls;return 0;
}
void esp016_usb40_platform_v0_abort(esp016_usb40_platform_v0_t *platform)
{
 if(platform==&p){++aborts;platform->state=2u;}
}
static void reset_all(void)
{
 esp016_local_rom_admission_v0_init(&a);
 p.state=0u;
 static esp016_stm32_uart_adapter_v0_t adapter;
 p.uart_adapter=&adapter;
 owner=1;recovery=1;power_good=1;straps=1;exclusive=1;pads=1;
 sync_calls=0u;service_calls=0u;aborts=0u;service_fails=0;
 rx_arms=0u;fail_rx_arm=0u;
 platform_preflight_ok=1;platform_preflight_calls=0u;
 usb_device_diagnostics.bus_reset_count=7u;
 usb_device_diagnostics.management_rx_drop_count=0u;
 usb_device_diagnostics.management_tx_drop_count=0u;
 usb_device_diagnostics.error_count=0u;
 usb_device_diagnostics.pma_overrun_count=0u;
 esp_gpio_mock_rcc_apb2enr=0x90000000u;
 esp_gpio_mock_gpio_b_crl=0x12345678u;
 esp_gpio_mock_gpio_b_bsrr=0u;
}
#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
static int deny_missing_prerequisites(void)
{
 int *conditions[]={&owner,&recovery,&power_good,&straps,&exclusive};
 unsigned i;
 for(i=0u;i<sizeof(conditions)/sizeof(conditions[0]);++i){
  reset_all();*conditions[i]=0;
  CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,100u)==0);
  CK(a.state==ESP016_LOCAL_ROM_FAULT);
  CK(esp_gpio_mock_gpio_b_crl==0x12345678u);
  CK(esp_gpio_mock_gpio_b_bsrr==0u);
  CK(sync_calls==0u);
 }
 reset_all();CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0u,100u)==0);
 CK(esp_gpio_mock_gpio_b_bsrr==0u);
 reset_all();q.esp_rom_pad_levels_ok=0;
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,100u)==0);
 CK(esp_gpio_mock_gpio_b_bsrr==0u);
 q.esp_rom_pad_levels_ok=value_pads;
 reset_all();p.state=1u;
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,100u)==0);
 CK(esp_gpio_mock_gpio_b_bsrr==0u);
 reset_all();platform_preflight_ok=0;
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,100u)==0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(platform_preflight_calls==1u);
 CK(esp_gpio_mock_gpio_b_crl==0x12345678u);
 CK(esp_gpio_mock_gpio_b_bsrr==0u);
 CK(rx_arms==0u && sync_calls==0u);
 puts("PASS LOCAL_MISSING_GO_RECOVERY_POWER_STRAPS_EXCLUSIVE_PROOF_USB_PREFLIGHT");
 return 0;
}
static int positive_sequence(void)
{
 reset_all();
 CK(esp016_local_rom_admission_v0_service(&a,100u)==0);
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,100u)==1);
 CK(a.state==ESP016_LOCAL_ROM_ARMED);
 CK(platform_preflight_calls==1u);
 CK(esp_gpio_mock_rcc_apb2enr==0x90000008u);
 CK(esp_gpio_mock_gpio_b_crl==0x12345666u);
 CK(esp_gpio_mock_gpio_b_bsrr==2u); /* final provision() EN release */
 CK(esp016_local_rom_admission_v0_service(&a,101u)==0);
 CK(esp016_local_rom_admission_v0_rom_once(&a,102u)==1);
 CK(a.boot.state==ESP_BOOT_ROM_EN_LOW);
 CK(esp_gpio_mock_gpio_b_bsrr==(1u<<16));
 CK(esp016_local_rom_admission_v0_service(&a,121u)==0);
 CK(a.boot.state==ESP_BOOT_ROM_EN_LOW && sync_calls==0u);
 CK(esp016_local_rom_admission_v0_service(&a,122u)==0);
 CK(a.boot.state==ESP_BOOT_ROM_SETTLING);
 CK(esp_gpio_mock_gpio_b_bsrr==2u); /* release EN */
 CK(esp016_local_rom_admission_v0_service(&a,221u)==0);
 CK(a.boot.state==ESP_BOOT_ROM_SETTLING && sync_calls==0u);
 CK(esp016_local_rom_admission_v0_service(&a,222u)==1);
 CK(a.boot.state==ESP_BOOT_ROM_AWAIT_SYNC);
 CK(a.state==ESP016_LOCAL_ROM_ACTIVE && sync_calls==1u && rx_arms==1u);
 CK(esp016_local_rom_admission_v0_service(&a,223u)==0);
 CK(service_calls==1u && sync_calls==1u);
 /* No second physical ROM pulse and no second SYNC even after success. */
 CK(esp016_local_rom_admission_v0_rom_once(&a,224u)==0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT && sync_calls==1u);
 CK(esp_gpio_mock_gpio_b_bsrr==1u); /* EN held LOW best effort,
  * then GPIO0 released (last write) */
 puts("PASS LOCAL_ONESHOT_GPIO_EN_20MS_SETTLE_100MS_SYNC_ONCE");
 return 0;
}
static int deny_pad_or_drift(void)
{
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 pads=0;
 CK(esp016_local_rom_admission_v0_service(&a,130u)==-1);
 CK(sync_calls==0u && rx_arms==0u &&
    a.state==ESP016_LOCAL_ROM_FAULT);
 CK(p.state==2u);
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 power_good=0;
 CK(esp016_local_rom_admission_v0_service(&a,11u)==-1);
 CK(sync_calls==0u && a.boot.state==ESP_BOOT_FAULT);
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 CK(esp016_local_rom_admission_v0_service(&a,130u)==1);
 owner=0;
 CK(esp016_local_rom_admission_v0_service(&a,131u)==-1);
 CK(service_calls==0u && sync_calls==1u);
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 CK(esp016_local_rom_admission_v0_service(&a,130u)==1);
 service_fails=1;
 CK(esp016_local_rom_admission_v0_service(&a,131u)==-1);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 puts("PASS ROM_PAD_POWER_OWNER_USB_SERVICE_DRIFT_STICKY_DENIED");
 return 0;
}
static int deny_usb_disappear_before_and_during_rom(void)
{
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 platform_preflight_ok=0;
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(esp_gpio_mock_gpio_b_bsrr==1u); /* abort releases BOOT, EN low */
 CK(sync_calls==0u && rx_arms==0u);
 puts("PASS USB_LOST_AFTER_ARM_BEFORE_ROM_PULSE_NO_SYNC");
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 platform_preflight_ok=0;
 CK(esp016_local_rom_admission_v0_service(&a,31u)==-1);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(sync_calls==0u && rx_arms==0u);
 puts("PASS USB_LOST_DURING_EN_SETTLE_FAULT_NO_SYNC");
 return 0;
}
static int deny_usb_reset_reconfigure_without_disconnect(void)
{
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 CK(a.usb_reset_baseline==7u);
 ++usb_device_diagnostics.bus_reset_count; /* already reconfigured */
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT && sync_calls==0u);
 CK(rx_arms==0u && esp_gpio_mock_gpio_b_bsrr==1u);
 puts("PASS_USB_RESET_RECONFIGURED_BEFORE_EN_DENIED_NO_SYNC");
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 ++usb_device_diagnostics.bus_reset_count;
 CK(esp016_local_rom_admission_v0_service(&a,31u)==-1);
 CK(a.state==ESP016_LOCAL_ROM_FAULT && sync_calls==0u);
 CK(rx_arms==0u);
 puts("PASS_USB_RESET_RECONFIGURED_DURING_SETTLE_DENIED_NO_SYNC");
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 CK(esp016_local_rom_admission_v0_service(&a,130u)==1);
 CK(sync_calls==1u);
 ++usb_device_diagnostics.management_tx_drop_count;
 CK(esp016_local_rom_admission_v0_service(&a,131u)==-1);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(service_calls==0u && sync_calls==1u);
 puts("PASS_USB_DROP_AFTER_ROM_OPEN_DENIED_BEFORE_MORE_TRANSPORT");
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 ++usb_device_diagnostics.pma_overrun_count;
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==0);
 CK(sync_calls==0u && rx_arms==0u);
 puts("PASS_USB_PMA_OVERRUN_DENIED_BEFORE_EN");
 return 0;
}
static int deny_rx_arm_failure(void)
{
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 fail_rx_arm=1u;
 CK(esp016_local_rom_admission_v0_service(&a,130u)==-1);
 CK(a.state==ESP016_LOCAL_ROM_FAULT && p.state==2u);
 CK(sync_calls==0u && rx_arms==0u);
 puts("PASS LOCAL_ROM_PAD_VERIFIED_BUT_USART_RX_ARM_FAILURE_STOPS_SYNC");
 return 0;
}
static int deny_stale_or_repeated(void)
{
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,4294967290u)==1);
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,1u)==0);
 CK(sync_calls==0u);
 reset_all();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,4294967290u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,4294967291u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,15u)==0);
 CK(esp016_local_rom_admission_v0_service(&a,16u)==0);
 CK(esp016_local_rom_admission_v0_service(&a,114u)==0);
 CK(esp016_local_rom_admission_v0_service(&a,115u)==1);
 CK(sync_calls==1u);
 puts("PASS NONCELESS_USB_NOT_OWNER_AND_U32_WRAP_TIMING");
 return 0;
}
#endif
int main(void)
{
 reset_all();
#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
 CK(deny_missing_prerequisites()==0);
 CK(positive_sequence()==0);
 CK(deny_pad_or_drift()==0);
 CK(deny_rx_arm_failure()==0);
 CK(deny_usb_disappear_before_and_during_rom()==0);
 CK(deny_usb_reset_reconfigure_without_disconnect()==0);
 CK(deny_stale_or_repeated()==0);
 puts("ESP016_LOCAL_ROM_ADMISSION_MOCK=PASS_SOURCE_ONLY_NO_DEVICE");
#else
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&q,0x1632u,100u)==0);
 CK(esp016_local_rom_admission_v0_rom_once(&a,101u)==0);
 CK(esp016_local_rom_admission_v0_service(&a,222u)==-1);
 CK(sync_calls==0u && service_calls==0u && aborts==0u);
 CK(esp_gpio_mock_gpio_b_crl==0x12345678u);
 CK(esp_gpio_mock_gpio_b_bsrr==0u);
 puts("ESP016_LOCAL_ROM_ADMISSION_DEFAULT_DISABLED=PASS_NO_MMIO_NO_SYNC");
#endif
 return 0;
}
