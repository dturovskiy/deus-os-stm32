/* ESP01-016 STM32 owner-only ROM->Flash transaction coordinator.
 * OFFLINE SOURCE. Never bind USB commands to begin() without a locally
 * qualified owner, signed recovery floor, ESP rail and physical GO.
 * No MMIO/GPIO/Flash/USB calls; caller supplies trusted USART2 TX/TC.
 */
#ifndef ESP016_MAINTENANCE_SESSION_V0_H
#define ESP016_MAINTENANCE_SESSION_V0_H
#include <stdint.h>
#include "kernel/esp016_rom_reply_gate_v0.h"
#include "kernel/esp016_rom_tx_gate_v0.h"
#include "kernel/esp016_app_flash_gate_v0.h"
enum {
 ESP016_SESSION_COLD=0u,
 ESP016_SESSION_SYNC_REPLY=1u,
 ESP016_SESSION_MEM_READY=2u,
 ESP016_SESSION_MEM_STREAM=3u,
 ESP016_SESSION_MEM_REPLY=4u,
 ESP016_SESSION_APP_PREFLIGHT=5u,
 ESP016_SESSION_FLASH_READY=6u,
 ESP016_SESSION_FLASH_REPLY=7u,
 ESP016_SESSION_DONE=8u,
 ESP016_SESSION_FAULT=9u
};
enum {
 ESP016_SESSION_TIMEOUT_MS=15000u,
 ESP016_SESSION_SYNC_MAX_TX=5u,
 ESP016_SESSION_SYNC_SILENCE_MS=150u
};
typedef struct {
 uint32_t usb_resets,usb_dropped,usb_errors;
 uint32_t uart_dropped,uart_errors;
} esp016_session_diag_v0_t;
/* trusted callback contract: sync46 sends exactly 46B and sees TC;
 * send40 submits ALL bytes to USART2 DR or returns -1 (failure may be
 * partial, session MUST abort, NEVER replay); tc verifies last byte fully
 * shifted, not ESP RX voltage or a ROM ACK.
 * No implementation in DISARMED firmware. */
typedef struct {
 void *ctx;
 int (*sync46)(void *,const uint8_t *,uint8_t);
 int (*send40)(void *,const uint8_t *,uint8_t);
 int (*tc)(void *);
} esp016_session_uart_v0_t;
typedef struct {
 esp016_rom_reply_gate_v0_t rom_rx;
 esp016_rom_tx_gate_v0_t rom_tx;
 esp016_app_flash_gate_v0_t flash;
 esp016_session_diag_v0_t baseline;
 uint32_t last_ms;
 uint32_t sync_last_sent_ms;
 uint16_t expected_usb_sequence;
 uint8_t state,session_opened;
 uint8_t sync_attempts,sync_any_rx;
} esp016_maintenance_session_v0_t;
/* begin: only callable from trusted local board admission, never USB RPC.
 * Starts exact fixed 46B SYNC using callback; NO direct GPIO/reset here.
 * A failure latches FAULT. No subsequent begin until MCU boot/reinit. */
void esp016_maintenance_session_v0_init(esp016_maintenance_session_v0_t *);
int esp016_maintenance_session_v0_begin(
 esp016_maintenance_session_v0_t *,
 const esp016_session_uart_v0_t *,
 const esp016_session_diag_v0_t *,uint32_t now_ms);
/* Same-boot ROM SYNC train: one exact SYNC46 at begin, at most
 * four more ONLY after 150ms of COMPLETE USART2 silence, no GPIO/reset,
 * and only in a locally admitted session. Called after real UART ring drain.
 * Returns 1 for actual TX, 0 for none, -1 for sticky fault. */
int esp016_maintenance_session_v0_retry_silent_sync(
 esp016_maintenance_session_v0_t *,
 const esp016_session_uart_v0_t *,
 const esp016_session_diag_v0_t *,uint32_t now_ms);
/* Every operation audits USB reset/drop/error and USART2 RX drop/error and
 * 15s sliding inactivity deadline, including unsigned uint32 wrap. */
int esp016_maintenance_session_v0_watch(
 esp016_maintenance_session_v0_t *,
 const esp016_session_diag_v0_t *,uint32_t now_ms);
int esp016_maintenance_session_v0_rom_rx(
 esp016_maintenance_session_v0_t *,
 const esp016_session_diag_v0_t *,uint32_t now_ms,
 const uint8_t *uart_bytes,uint8_t n);
int esp016_maintenance_session_v0_mem_begin(
 esp016_maintenance_session_v0_t *,
 const esp016_session_diag_v0_t *,uint32_t now_ms);
int esp016_maintenance_session_v0_mem_usb40(
 esp016_maintenance_session_v0_t *,
 const esp016_session_uart_v0_t *,
 const esp016_session_diag_v0_t *,uint32_t now_ms,
 uint16_t sequence,const uint8_t *chunk,uint8_t n);
int esp016_maintenance_session_v0_app_preflight40(
 esp016_maintenance_session_v0_t *,
 const esp016_session_diag_v0_t *,uint32_t now_ms,
 uint16_t sequence,const uint8_t *app,uint8_t n);
int esp016_maintenance_session_v0_flash_usb40(
 esp016_maintenance_session_v0_t *,
 const esp016_session_uart_v0_t *,
 const esp016_session_diag_v0_t *,uint32_t now_ms,
 uint16_t sequence,const uint8_t *chunk,uint8_t n);
int esp016_maintenance_session_v0_flash_rx(
 esp016_maintenance_session_v0_t *,
 const esp016_session_diag_v0_t *,uint32_t now_ms,
 const uint8_t *uart_bytes,uint8_t n);
void esp016_maintenance_session_v0_abort(esp016_maintenance_session_v0_t *);
#endif
