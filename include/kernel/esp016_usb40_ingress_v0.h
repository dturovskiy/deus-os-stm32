/* ESP01-016 isolated USB40 byte-stream ingress for owner-only ROM/Flash.
 * This is NOT wired into the DISARMED USB parser. No MMIO, GPIO, reset.
 * Host bytes cannot open a session, change owner rights or enter ROM.
 */
#ifndef ESP016_USB40_INGRESS_V0_H
#define ESP016_USB40_INGRESS_V0_H
#include <stdint.h>
#include "kernel/esp016_maintenance_session_v0.h"
enum {
 ESP016_USB40_FRAME_MAX=52u,
 ESP016_USB40_PAYLOAD_MAX=40u,
 ESP016_USB40_REPLY_BYTES=14u,
 ESP016_USB40_MAGIC0=0xD5u,
 ESP016_USB40_MAGIC1=0x16u,
 ESP016_USB40_VERSION=0x02u,
 ESP016_USB40_OP_STATUS=0x01u,
 ESP016_USB40_OP_MEM_BEGIN=0x20u,
 ESP016_USB40_OP_MEM_DATA=0x21u,
 ESP016_USB40_OP_APP_PREFLIGHT=0x22u,
 ESP016_USB40_OP_FLASH_DATA=0x23u,
 ESP016_USB40_STATE_LOCKED=0u,
 ESP016_USB40_STATE_ACTIVE=1u,
 ESP016_USB40_STATE_COMPLETE=2u,
 ESP016_USB40_STATE_FAULT=3u
};
/* A genuinely local firmware-qualified callback. Its implementation must
 * validate owner + ESP rail, GPIO0/EN and prior signed recovery OFF USB.
 * Never bind this callback or its ctx from any USB request data.
 * There is NO production implementation in current firmware. */
typedef struct {
 void *ctx;
 int (*qualified_local_owner_and_esp_rom)(void *);
} esp016_usb40_local_proof_v0_t;
typedef struct {
 esp016_maintenance_session_v0_t *session;
 esp016_session_uart_v0_t uart;
 uint8_t frame[ESP016_USB40_FRAME_MAX];
 uint8_t reply[ESP016_USB40_REPLY_BYTES];
 uint16_t expected_host_sequence;
 uint16_t expected_data_sequence;
 uint16_t local_session_tag;
 uint8_t used,expected_length;
 uint8_t reply_pending;
 uint8_t state;
} esp016_usb40_ingress_v0_t;
void esp016_usb40_ingress_v0_init(
 esp016_usb40_ingress_v0_t *g,
 esp016_maintenance_session_v0_t *s);
/* Only callable from separately qualified local board code. This starts
 * exact SYNC46 via trusted UART port: never call without physical GO.
 * Session tag is only an anti-mixup discriminator, NOT authorization. */
int esp016_usb40_ingress_v0_local_open(
 esp016_usb40_ingress_v0_t *g,
 const esp016_usb40_local_proof_v0_t *proof,
 const esp016_session_uart_v0_t *uart,
 const esp016_session_diag_v0_t *diag,
 uint16_t local_tag,uint32_t now_ms);
/* Framed USB stream D5 16 02 OP SEQ16 N RESERVED0 TAG16
 * followed by N bytes (N<=40) and CRC16/Modbus LE of entire header+body.
 * Whole frame length=12+N (max52). One in-flight command/reply only.
 * Return 0 incomplete, 1 reply ready, -1 fault (no replay). */
int esp016_usb40_ingress_v0_feed(
 esp016_usb40_ingress_v0_t *g,
 const esp016_session_diag_v0_t *diag,uint32_t now_ms,
 const uint8_t *bytes,uint8_t n);
/* Access pending fixed 14B reply D5 16 02 OP STATUS PHASE
 * SEQ16 NEXT_SEQ16 FLAGS RESERVED0 CRC16/Modbus. Call reply_queued()
 * only after usb_management_write_span_atomic returned success.
 * Return 1, 0 (not pending), -1 (bad args/fault). */
int esp016_usb40_ingress_v0_reply(
 const esp016_usb40_ingress_v0_t *g,
 const uint8_t **bytes,uint8_t *n);
int esp016_usb40_ingress_v0_reply_queued(
 esp016_usb40_ingress_v0_t *g);
/* Actual UART bytes come from separately owner-qualified USART2 RX256.
 * Only SYNC_REPLY, MEM_REPLY, FLASH_REPLY phases may accept UART RX.
 * No data -> 0, accepted -> 1, unexpected/fault -> -1. */
int esp016_usb40_ingress_v0_uart_rx(
 esp016_usb40_ingress_v0_t *g,
 const esp016_session_diag_v0_t *diag,uint32_t now_ms,
 const uint8_t *bytes,uint8_t n);
/* Platform-only after actual USART2 ring-empty read, NEVER USB opcode.
 * Same ROM boot: silent exact SYNC46 repeats, maximum five total. */
int esp016_usb40_ingress_v0_retry_silent_sync(
 esp016_usb40_ingress_v0_t *g,
 const esp016_session_diag_v0_t *diag,uint32_t now_ms);
int esp016_usb40_ingress_v0_watch(
 esp016_usb40_ingress_v0_t *g,
 const esp016_session_diag_v0_t *diag,uint32_t now_ms);
void esp016_usb40_ingress_v0_abort(esp016_usb40_ingress_v0_t *g);
#endif
