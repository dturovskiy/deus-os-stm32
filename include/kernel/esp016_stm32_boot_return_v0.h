/* ESP01-016 isolated STM32 bootloader return path, SOURCE-ONLY.
 * Reuses EXACT verified normal24 bootloader BKP DR1/DR2 protocol.
 * No USB dispatcher may call prepare() from host command alone.
 * Enabling physical reset requires separately approved local owner gate,
 * electrically qualified ESP EN LOW hold, and a native-qualified build.
 */
#ifndef ESP016_STM32_BOOT_RETURN_V0_H
#define ESP016_STM32_BOOT_RETURN_V0_H
#include <stdint.h>
enum {
 ESP016_BOOT_RETURN_IDLE=0u,
 ESP016_BOOT_RETURN_WAIT_REPLY=1u,
 ESP016_BOOT_RETURN_WAIT_TX=2u,
 ESP016_BOOT_RETURN_RESET_READY=3u,
 ESP016_BOOT_RETURN_RESET_DISPATCHED=4u,
 ESP016_BOOT_RETURN_FAULT=5u,
 ESP016_BOOT_RETURN_ACK_TIMEOUT_MS=250u
};
typedef struct {
 uint32_t baseline_tx_packets;
 uint32_t accepted_at_ms;
 uint16_t request_nonce;
 uint8_t state;
} esp016_stm32_boot_return_v0_t;
void esp016_stm32_boot_return_v0_init(
 esp016_stm32_boot_return_v0_t *r);
/* Gated by SEPARATE LOCAL physical owner admission + safe ESP EN LOW.
 * Both booleans are produced by trusted firmware, NEVER taken from USB.
 * 0: invalid state/permission/USB status; 1: accepted, no BKP/RESET yet. */
int esp016_stm32_boot_return_v0_prepare(
 esp016_stm32_boot_return_v0_t *r,
 uint8_t local_owner_admitted,uint8_t esp_en_held_low_qualified,
 uint8_t usb_configured,uint16_t request_nonce,
 uint32_t tx_count,uint32_t now_ms);
/* Must follow an actually queued USB OK reply for same nonce.
 * Fault if reply enqueue failed or one-shot replay. */
int esp016_stm32_boot_return_v0_response_queued(
 esp016_stm32_boot_return_v0_t *r,uint16_t nonce);
/* Return 0 pending, 1 ready for exact BKP write+SYSRESETREQ,
 * -1 denied/fault. Same response-confirmed OR 250ms fallback as
 * normal24; receipt of a queued USB packet is not host ACK. */
int esp016_stm32_boot_return_v0_poll(
 esp016_stm32_boot_return_v0_t *r,
 uint32_t management_tx_packet_count,uint32_t now_ms);
/* This is PHYSICALLY MUTATING code (BKP registers + SYSRESETREQ).
 * NEVER called by the current DISARMED probe/USB parser.
 * The prepared local authorization and actual owner GO must be proven
 * separately before any real firmware is allowed to invoke it.
 * Production is nonreturning on accepted execution. */
int esp016_stm32_boot_return_v0_execute(
 esp016_stm32_boot_return_v0_t *r);
void esp016_stm32_boot_return_v0_abort(
 esp016_stm32_boot_return_v0_t *r);
#endif
