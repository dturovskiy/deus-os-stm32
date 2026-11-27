/* ESP01-016: BOARD-LOCAL, one-shot ROM qualification for USB40.
 * SOURCE ONLY. NEVER included by the disarmed maintenance USB probe.
 * Default build DISABLES ALL GPIO, ROM and USART2 start paths.
 * Owner GO and electrical evidence must originate from fixed board-local
 * code, NEVER USB frames, host sequence, tag or session payload.
 */
#ifndef ESP016_LOCAL_ROM_ADMISSION_V0_H
#define ESP016_LOCAL_ROM_ADMISSION_V0_H
#include <stdint.h>
#include "drivers/esp_gpio_board_v0.h"
#include "kernel/esp_boot_control_v0.h"
#include "kernel/esp016_usb40_platform_v0.h"
#ifndef ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL
#define ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL 0
#endif
#if ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL != 0 && \
    ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL != 1
#error "ESP016_LOCAL_ROM_ADMISSION_V0_PHYSICAL must be 0 or 1"
#endif
enum {
 ESP016_LOCAL_ROM_LOCKED=0u,
 ESP016_LOCAL_ROM_ARMED=1u,
 ESP016_LOCAL_ROM_EN_LOW=2u,
 ESP016_LOCAL_ROM_ACTIVE=3u,
 ESP016_LOCAL_ROM_FAULT=4u
};
/* Production PHYSICAL=1 MUST use the exact fixed table returned by
 * esp016_board_local_authority_v0_fixed(), never a caller-made table.
 * Arbitrary callback tables are ONLY for DEUS_ESP016_LOCAL_BOARD_MOCK
 * combined with DEUS_ESP_GPIO_MMIO_MOCK, and never in an ARM image.
 * The physically unqualified fixed table refuses every action. */
/* These callbacks are NOT measurement implementations. A future exact
 * board integration MUST independently establish owner GO, original
 * signed v26 custody + actual STM32 version floor/bootloader escape,
 * rail/current, GPIO2/15 straps and electrical pad voltages at ESP.
 * Fail closed if any proof is stale/unavailable. Fixed callback sources;
 * never populate from USB request bytes or mutable host-owned state. */
typedef struct {
 void *ctx;
 int (*owner_go)(void *);
 int (*signed_recovery_and_floor_ok)(void *);
 int (*esp_power_and_current_ok)(void *);
 int (*esp_straps_and_pullups_ok)(void *);
 int (*node_transport_exclusive)(void *);
 /* After GPIO0/EN transition, physically check ESP pad levels,
  * not only STM32 GPIOB ODR/IDR. Must attest GPIO0 LOW, EN HIGH. */
 int (*esp_rom_pad_levels_ok)(void *);
} esp016_local_rom_qualifiers_v0_t;
typedef struct {
 esp_gpio_board_v0_t gpio;
 esp_boot_control_v0_t boot;
 esp_boot_io_v0_t boot_io;
 esp016_local_rom_qualifiers_v0_t q;
 esp016_usb40_platform_v0_t *platform;
 uint16_t session_tag;
 /* USB generation bound BEFORE any GPIO configuration. A fast bus
  * reset+reenumeration is not the same admitted host session. */
 uint32_t usb_reset_baseline;
 uint32_t usb_rx_drop_baseline;
 uint32_t usb_tx_drop_baseline;
 uint32_t usb_error_baseline;
 uint32_t usb_pma_overrun_baseline;
 uint8_t state;
} esp016_local_rom_admission_v0_t;
void esp016_local_rom_admission_v0_init(
 esp016_local_rom_admission_v0_t *a);
/* Called once by a future board-local owner-qualified controller only.
 * Qualifiers are copied, never bound to a USB-provided pointer. No
 * physical actions can occur in the default (PHYSICAL=0) build. */
int esp016_local_rom_admission_v0_arm(
 esp016_local_rom_admission_v0_t *a,
 esp016_usb40_platform_v0_t *platform,
 const esp016_local_rom_qualifiers_v0_t *qualified_local,
 uint16_t tag,uint32_t now_ms);
/* The only ROM-entry trigger, NEVER mapped from USB opcodes. */
int esp016_local_rom_admission_v0_rom_once(
 esp016_local_rom_admission_v0_t *a,uint32_t now_ms);
/* Thread-mode nonblocking 20ms EN-low / 100ms settle. Exactly one
 * local_start after fresh pad checks, then bounded USB40 service. */
int esp016_local_rom_admission_v0_service(
 esp016_local_rom_admission_v0_t *a,uint32_t now_ms);
void esp016_local_rom_admission_v0_abort(
 esp016_local_rom_admission_v0_t *a);
#endif
