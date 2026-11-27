/* ESP01-016 real board-authority seam: PHYSICAL=1, GPIO MOCK,
 * but NOT DEUS_ESP016_LOCAL_BOARD_MOCK: forged callbacks must be denied.
 * Every fixed predicate is still unqualified, so no GPIO/TX is possible.
 */
#include <stdint.h>
#include <stdio.h>
#include "drivers/usb_device.h"
#include "kernel/esp016_board_local_authority_v0.h"
volatile uint32_t esp_gpio_mock_rcc_apb2enr;
volatile uint32_t esp_gpio_mock_gpio_b_crl;
volatile uint32_t esp_gpio_mock_gpio_b_bsrr;
volatile usb_device_diagnostics_t usb_device_diagnostics;
static unsigned usb_starts, uart_arms, usb_calls;
static esp016_local_rom_admission_v0_t a;
static esp016_usb40_platform_v0_t p;
static esp016_stm32_uart_adapter_v0_t uart;
#define CK(x) do { if(!(x)){printf("FAIL line=%d: %s\n",__LINE__,#x);return 2;} }while(0)
int usb_management_is_configured(void){return 1;}
int esp016_usb40_platform_v0_preflight_local(const esp016_usb40_platform_v0_t *x)
{++usb_calls;return x==&p && x->state==0u;}
int esp016_stm32_uart_adapter_v0_arm_rom_rx_once(esp016_stm32_uart_adapter_v0_t *x)
{++uart_arms;return x==&uart;}
int esp016_usb40_platform_v0_local_start(esp016_usb40_platform_v0_t *x,
const esp016_usb40_local_proof_v0_t *y,uint16_t tag,uint32_t now)
{(void)x;(void)y;(void)tag;(void)now;++usb_starts;return 1;}
int esp016_usb40_platform_v0_service(esp016_usb40_platform_v0_t *x,uint32_t now)
{(void)x;(void)now;++usb_starts;return 1;}
void esp016_usb40_platform_v0_abort(esp016_usb40_platform_v0_t *x)
{if(x==&p)x->state=2u;}
static int forged_true(void *v){(void)v;return 1;}
static void fresh(void)
{
 esp016_local_rom_admission_v0_init(&a);
 p.state=0u;p.uart_adapter=&uart;
 esp_gpio_mock_gpio_b_crl=0x12345678u;
 esp_gpio_mock_gpio_b_bsrr=0u;esp_gpio_mock_rcc_apb2enr=0u;
 usb_starts=uart_arms=usb_calls=0u;
 usb_device_diagnostics.bus_reset_count=7u;
}
int main(void)
{
 esp016_local_rom_qualifiers_v0_t forged={
  0,forged_true,forged_true,forged_true,forged_true,
  forged_true,forged_true
 };
 const esp016_local_rom_qualifiers_v0_t *fixed=
  esp016_board_local_authority_v0_fixed();
 CK(fixed!=0 && fixed->ctx==0);
 CK(fixed->owner_go!=0 && fixed->owner_go(fixed->ctx)==0);
 CK(fixed->signed_recovery_and_floor_ok!=0 &&
    fixed->signed_recovery_and_floor_ok(fixed->ctx)==0);
 CK(fixed->esp_power_and_current_ok!=0 &&
    fixed->esp_power_and_current_ok(fixed->ctx)==0);
 CK(fixed->esp_straps_and_pullups_ok!=0 &&
    fixed->esp_straps_and_pullups_ok(fixed->ctx)==0);
 CK(fixed->node_transport_exclusive!=0 &&
    fixed->node_transport_exclusive(fixed->ctx)==0);
 CK(fixed->esp_rom_pad_levels_ok!=0 &&
    fixed->esp_rom_pad_levels_ok(fixed->ctx)==0);
 fresh();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&forged,0x1632u,0u)==0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(esp_gpio_mock_gpio_b_crl==0x12345678u &&
    esp_gpio_mock_gpio_b_bsrr==0u && esp_gpio_mock_rcc_apb2enr==0u);
 CK(usb_starts==0u && uart_arms==0u && usb_calls==0u);
 puts("PASS_FORGED_TRUE_CALLBACK_TABLE_DENIED_PRE_GPIO");
 fresh();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,fixed,0x1632u,0u)==0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(esp_gpio_mock_gpio_b_crl==0x12345678u &&
    esp_gpio_mock_gpio_b_bsrr==0u && esp_gpio_mock_rcc_apb2enr==0u);
 CK(usb_starts==0u && uart_arms==0u);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==0);
 CK(esp016_local_rom_admission_v0_service(&a,130u)<0);
 puts("PASS_FIXED_UNATTESTED_OWNER_RECOVERY_RAIL_PADS_DENIED_NO_DEVICE");
 return 0;
}
