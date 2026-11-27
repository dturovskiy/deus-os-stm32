/* ESP01-016 explicit local ROM admission. No USB wire can invoke arm,
 * rom_once or furnish the callback table. Never linked into installed
 * signed normal24 or the DISARMED maintenance probe.
 */
#include "kernel/esp016_local_rom_admission_v0.h"
#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
#include "kernel/esp016_board_local_authority_v0.h"
#endif
#if defined(DEUS_ESP016_LOCAL_BOARD_MOCK) && \
    !defined(DEUS_ESP_GPIO_MMIO_MOCK)
#error "ESP016 board authority mock is permitted ONLY with mock GPIO MMIO"
#endif
#if defined(DEUS_ESP016_LOCAL_BOARD_MOCK) && \
    (defined(__arm__) || defined(__thumb__))
#error "ESP016 fixture authority is FORBIDDEN in any ARM target build"
#endif
#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
#include "drivers/usb_device.h"
#endif

#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
/* A USB configuration boolean alone is inadequate: the bus can reset
 * and be reconfigured while ESP EN is low. Bind the exact generation
 * and diagnostic counters before the first GPIO instruction. */
static void capture_usb_baseline(esp016_local_rom_admission_v0_t *a)
{
 a->usb_reset_baseline=usb_device_diagnostics.bus_reset_count;
 a->usb_rx_drop_baseline=
     usb_device_diagnostics.management_rx_drop_count;
 a->usb_tx_drop_baseline=
     usb_device_diagnostics.management_tx_drop_count;
 a->usb_error_baseline=usb_device_diagnostics.error_count;
 a->usb_pma_overrun_baseline=usb_device_diagnostics.pma_overrun_count;
}
static int usb_still_same_session(const esp016_local_rom_admission_v0_t *a)
{
 return a!=(const esp016_local_rom_admission_v0_t *)0 &&
   usb_management_is_configured()==1 &&
   usb_device_diagnostics.bus_reset_count==a->usb_reset_baseline &&
   usb_device_diagnostics.management_rx_drop_count==
       a->usb_rx_drop_baseline &&
   usb_device_diagnostics.management_tx_drop_count==
       a->usb_tx_drop_baseline &&
   usb_device_diagnostics.error_count==a->usb_error_baseline &&
   usb_device_diagnostics.pma_overrun_count==
       a->usb_pma_overrun_baseline;
}
static int qualifier_set(const esp016_local_rom_qualifiers_v0_t *q)
{
 return q!=(const esp016_local_rom_qualifiers_v0_t *)0 &&
  q->owner_go!=0 && q->signed_recovery_and_floor_ok!=0 &&
  q->esp_power_and_current_ok!=0 &&
  q->esp_straps_and_pullups_ok!=0 &&
  q->node_transport_exclusive!=0 && q->esp_rom_pad_levels_ok!=0;
}
static int local_checks(const esp016_local_rom_admission_v0_t *a)
{
 const esp016_local_rom_qualifiers_v0_t *q=&a->q;
 return qualifier_set(q) &&
  q->owner_go(q->ctx)==1 &&
  q->signed_recovery_and_floor_ok(q->ctx)==1 &&
  q->esp_power_and_current_ok(q->ctx)==1 &&
  q->esp_straps_and_pullups_ok(q->ctx)==1 &&
  q->node_transport_exclusive(q->ctx)==1;
}
static int rail(void *ctx)
{
 esp016_local_rom_admission_v0_t *a=(esp016_local_rom_admission_v0_t *)ctx;
 return a->q.esp_power_and_current_ok(a->q.ctx)==1;
}
static int exclusive(void *ctx)
{
 esp016_local_rom_admission_v0_t *a=(esp016_local_rom_admission_v0_t *)ctx;
 return a->q.node_transport_exclusive(a->q.ctx)==1;
}
static int gpio0(void *ctx,uint8_t low)
{
 esp016_local_rom_admission_v0_t *a=(esp016_local_rom_admission_v0_t *)ctx;
 return esp_gpio_board_v0_gpio0_pull_low(&a->gpio,low);
}
static int en(void *ctx,uint8_t low)
{
 esp016_local_rom_admission_v0_t *a=(esp016_local_rom_admission_v0_t *)ctx;
 return esp_gpio_board_v0_en_pull_low(&a->gpio,low);
}
static int rom_pad_proof(void *ctx)
{
 esp016_local_rom_admission_v0_t *a=(esp016_local_rom_admission_v0_t *)ctx;
 if(a->state!=ESP016_LOCAL_ROM_EN_LOW ||
    a->boot.state!=ESP_BOOT_ROM_AWAIT_SYNC ||
    !local_checks(a))return 0;
 return a->q.esp_rom_pad_levels_ok(a->q.ctx)==1;
}
#endif
void esp016_local_rom_admission_v0_init(
 esp016_local_rom_admission_v0_t *a)
{
 if(a==(esp016_local_rom_admission_v0_t *)0)return;
 esp_gpio_board_v0_reset(&a->gpio);
 esp_boot_control_v0_init(&a->boot);
 a->boot_io.ctx=0;
 a->boot_io.gpio0_pull_low=0;
 a->boot_io.en_pull_low=0;
 a->boot_io.rail_verified=0;
 a->boot_io.node_quiescent=0;
 a->q.ctx=0;
 a->q.owner_go=0;
 a->q.signed_recovery_and_floor_ok=0;
 a->q.esp_power_and_current_ok=0;
 a->q.esp_straps_and_pullups_ok=0;
 a->q.node_transport_exclusive=0;
 a->q.esp_rom_pad_levels_ok=0;
 a->platform=0;
 a->session_tag=0u;
 a->usb_reset_baseline=0u;a->usb_rx_drop_baseline=0u;
 a->usb_tx_drop_baseline=0u;a->usb_error_baseline=0u;
 a->usb_pma_overrun_baseline=0u;
 a->state=ESP016_LOCAL_ROM_LOCKED;
}
void esp016_local_rom_admission_v0_abort(
 esp016_local_rom_admission_v0_t *a)
{
 if(a==(esp016_local_rom_admission_v0_t *)0)return;
#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
 if(a->gpio.qualified==1u)
  esp_boot_control_v0_fault(&a->boot,&a->boot_io);
 if(a->platform!=(esp016_usb40_platform_v0_t *)0)
  esp016_usb40_platform_v0_abort(a->platform);
#endif
 a->state=ESP016_LOCAL_ROM_FAULT;
}
int esp016_local_rom_admission_v0_arm(
 esp016_local_rom_admission_v0_t *a,
 esp016_usb40_platform_v0_t *platform,
 const esp016_local_rom_qualifiers_v0_t *q,
 uint16_t tag,uint32_t now)
{
#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
 if(a==(esp016_local_rom_admission_v0_t *)0)return 0;
 if(a->state!=ESP016_LOCAL_ROM_LOCKED ||
    platform==(esp016_usb40_platform_v0_t *)0 ||
    platform->state!=0u || tag==0u || !qualifier_set(q)
#ifndef DEUS_ESP016_LOCAL_BOARD_MOCK
    || q!=esp016_board_local_authority_v0_fixed()
#endif
    ){
  esp016_local_rom_admission_v0_abort(a);return 0;
 }
 a->platform=platform;
 a->session_tag=tag;
 a->q=*q;
 /* Baseline is captured before the first GPIO write and checked again
  * immediately after the read-only transport preflight. */
 capture_usb_baseline(a);
 /* Preflight USB and exclusive UART ownership BEFORE the first GPIO
  * register write. A missing/disconnected USB adapter may not enter
  * ROM just to fail at platform_local_start() after EN was pulsed. */
 if(!local_checks(a) ||
    esp016_usb40_platform_v0_preflight_local(platform)!=1 ||
    !usb_still_same_session(a)) {
  esp016_local_rom_admission_v0_abort(a);return 0;
 }
 /* GPIO initialization itself is a physical action: it is impossible
  * in a default build and forbidden until all fixed-local proofs pass.
  * The existing board adapter releases both ODR bits BEFORE enabling
  * open-drain outputs; it never drives push-pull high. */
 if(esp_gpio_board_v0_init(&a->gpio,1u)!=1){
  esp016_local_rom_admission_v0_abort(a);return 0;
 }
 a->boot_io.ctx=a;
 a->boot_io.gpio0_pull_low=gpio0;
 a->boot_io.en_pull_low=en;
 a->boot_io.rail_verified=rail;
 a->boot_io.node_quiescent=exclusive;
 if(esp_boot_control_v0_provision(&a->boot,&a->boot_io,1u,now)!=1){
  esp016_local_rom_admission_v0_abort(a);return 0;
 }
 a->state=ESP016_LOCAL_ROM_ARMED;
 return 1;
#else
 (void)a;(void)platform;(void)q;(void)tag;(void)now;
 return 0;
#endif
}
int esp016_local_rom_admission_v0_rom_once(
 esp016_local_rom_admission_v0_t *a,uint32_t now)
{
#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
 if(a==(esp016_local_rom_admission_v0_t *)0)return 0;
 /* USB may have disappeared after arm(), but before the EN pulse.
  * Do not mutate the ESP when the transport no longer exists. */
 if(a->state!=ESP016_LOCAL_ROM_ARMED || !local_checks(a) ||
    !usb_still_same_session(a) ||
    esp016_usb40_platform_v0_preflight_local(a->platform)!=1 ||
    esp_boot_control_v0_recovery_rom_start(
       &a->boot,&a->boot_io,1u,now)!=1){
  esp016_local_rom_admission_v0_abort(a);return 0;
 }
 a->state=ESP016_LOCAL_ROM_EN_LOW;
 return 1;
#else
 (void)a;(void)now;return 0;
#endif
}
int esp016_local_rom_admission_v0_service(
 esp016_local_rom_admission_v0_t *a,uint32_t now)
{
#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
 esp016_usb40_local_proof_v0_t proof;
 int r;
 if(a==(esp016_local_rom_admission_v0_t *)0)return -1;
 if(a->state==ESP016_LOCAL_ROM_LOCKED ||
    a->state==ESP016_LOCAL_ROM_ARMED)return 0;
 if(a->state==ESP016_LOCAL_ROM_FAULT)return -1;
 if(!local_checks(a) || !usb_still_same_session(a)){
  esp016_local_rom_admission_v0_abort(a);return -1;
 }
 if(a->state==ESP016_LOCAL_ROM_EN_LOW){
  /* A bus reset/disconnect during EN-low/settle must terminate before
   * any further transition or the first ROM SYNC byte. */
  if(esp016_usb40_platform_v0_preflight_local(a->platform)!=1){
   esp016_local_rom_admission_v0_abort(a);return -1;
  }
  esp_boot_control_v0_service(&a->boot,&a->boot_io,now);
  if(a->boot.state==ESP_BOOT_FAULT){
   esp016_local_rom_admission_v0_abort(a);return -1;
  }
  if(a->boot.state!=ESP_BOOT_ROM_AWAIT_SYNC)return 0;
  /* The pad proof is independent of the GPIOB register writes.
   * A false/stale readback may NEVER emit even the ROM SYNC46. */
  if(a->q.esp_rom_pad_levels_ok(a->q.ctx)!=1){
   esp016_local_rom_admission_v0_abort(a);return -1;
  }
  /* The DISARMED probe leaves USART2 RXNEIE OFF. No SYNC46 can
   * pass the real hardware adapter until the IRQ38 ring is freshly
   * armed AFTER the ESP ROM pad proof. Host USB cannot invoke this. */
  if(a->platform==(esp016_usb40_platform_v0_t *)0 ||
     a->platform->uart_adapter==(esp016_stm32_uart_adapter_v0_t *)0 ||
     esp016_stm32_uart_adapter_v0_arm_rom_rx_once(
       a->platform->uart_adapter)!=1){
   esp016_local_rom_admission_v0_abort(a);return -1;
  }
  proof.ctx=a;
  proof.qualified_local_owner_and_esp_rom=rom_pad_proof;
  if(esp016_usb40_platform_v0_local_start(a->platform,
        &proof,a->session_tag,now)!=1){
   esp016_local_rom_admission_v0_abort(a);return -1;
  }
  a->state=ESP016_LOCAL_ROM_ACTIVE;
  return 1;
 }
 if(a->state!=ESP016_LOCAL_ROM_ACTIVE ||
    a->q.esp_rom_pad_levels_ok(a->q.ctx)!=1){
  esp016_local_rom_admission_v0_abort(a);return -1;
 }
 r=esp016_usb40_platform_v0_service(a->platform,now);
 if(r<0){esp016_local_rom_admission_v0_abort(a);return -1;}
 return r;
#else
 (void)a;(void)now;return -1;
#endif
}
