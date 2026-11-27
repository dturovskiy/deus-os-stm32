/* ESP01-016 STM32-owned restricted ESP8266 FLASH TX + short RX grammar.
 * SOURCE-ONLY; not deployed to signed normal24. No direct device I/O.
 * Erase is denied before pinned complete-app SHA256; DATA is not allowed
 * onto UART before each exact per-block SHA256/128 + full SLIP staging.
 * Image region 0x10000: legacy scan 436448B/427 blocks by default;
 * optional *compile-time* exact OPEN_STA profile 441360B/432 blocks.
 * Never select either image by untrusted USB input or runtime fallback.
 * An actual hardware owner GO + independent on-chip MD5 are separate.
 * Generic stub ACK never proves durable image integrity.
 */
#ifndef ESP016_APP_FLASH_GATE_V0_H
#define ESP016_APP_FLASH_GATE_V0_H
#include <stdint.h>
#include "kernel/esp016_rom_reply_gate_v0.h"
#include "kernel/esp016_sha256_stream_v0.h"
/* An unsupported profile selector must fail the build, not silently
 * select the legacy 427-block image. Unset or 0 means legacy; 1 means
 * the exact source-pinned 432-block OPEN_STA image. */
#if defined(ESP016_APPFLASH_OPEN_STA_V1) && \
    (ESP016_APPFLASH_OPEN_STA_V1 != 0) && \
    (ESP016_APPFLASH_OPEN_STA_V1 != 1)
#error "ESP016_APPFLASH_OPEN_STA_V1 must be 0 or 1"
#endif
/* One and only one source-locked app profile per STM32 firmware image.
 * The v1 profile requires the separate generated v1 SHA128 source; keeping
 * the old table out of that link avoids wasting scarce STM32 Flash. */
#if defined(ESP016_APPFLASH_OPEN_STA_V1) && ESP016_APPFLASH_OPEN_STA_V1==1
enum { ESP016_APPFLASH_BYTES=441360u,
       ESP016_APPFLASH_BLOCKS=432u, ESP016_APPFLASH_FINAL_BYTES=16u };
#else
enum { ESP016_APPFLASH_BYTES=436448u,
       ESP016_APPFLASH_BLOCKS=427u, ESP016_APPFLASH_FINAL_BYTES=224u };
#endif
enum {
 ESP016_APPFLASH_OFFSET=0x10000u,
 ESP016_APPFLASH_BLOCK=1024u,
 ESP016_APPFLASH_USB_MAX=40u,
 ESP016_APPFLASH_RX_MAX=26u,
 ESP016_APPFLASH_WIRE_MAX=2098u
};
enum {
 ESP016_APPFLASH_BEGIN_READY=1u,
 ESP016_APPFLASH_DATA_READY=2u,
 ESP016_APPFLASH_END_READY=3u,
 ESP016_APPFLASH_MD5_READY=4u,
 ESP016_APPFLASH_TX_STREAM=5u,
 ESP016_APPFLASH_TX_COMPLETE=6u,
 ESP016_APPFLASH_RX_WAIT=7u,
 ESP016_APPFLASH_FINISHED=8u,
 ESP016_APPFLASH_FAULT=9u,
 ESP016_APPFLASH_PREFLIGHT=10u
};
typedef struct {
 uint32_t checksum_rx;
 uint16_t block;
 uint16_t tx_decoded;
 uint16_t tx_expected;
 uint16_t tx_wire;
 uint8_t phase;
 uint8_t op;
 uint8_t tx_started,tx_escape,tx_ended,tx_xor;
 uint8_t rx_started,rx_escape,rx_count,rx_wire;
 uint8_t rx[ESP016_APPFLASH_RX_MAX];
 /* Verified complete SLIP before any UART write. */
 uint8_t tx_frame[ESP016_APPFLASH_WIRE_MAX];
 uint16_t tx_staged,uart_submitted;
 esp016_sha256_stream_v0_t preflight_sha;
 esp016_sha256_stream_v0_t block_sha;
} esp016_app_flash_gate_v0_t;
/* Only after exact OHAI. Starts mandatory full-image SHA256 preflight. */
int esp016_app_flash_gate_v0_init(
 esp016_app_flash_gate_v0_t *g,
 const esp016_rom_reply_gate_v0_t *rom);
/* Exact image pre-erase verification (1..40 raw app bytes per call).
 * Returns 0 partial, 1 exact full SHA256 matches pinned image, -1 fault.
 * NO UART, ROM or Flash operation is performed by this function. */
int esp016_app_flash_gate_v0_preflight(
 esp016_app_flash_gate_v0_t *g,const uint8_t *app,uint8_t n);
/* Each USB40 chunk is staged and checked BEFORE any UART transmission.
 * 0 accepted partial, 1 accepted last frame fragment, -1 sticky deny.
 * Forbidden opcode/address/erase/seq/padding/XOR never closes a UART frame. */
int esp016_app_flash_gate_v0_tx(
 esp016_app_flash_gate_v0_t *g,const uint8_t *wire,uint8_t n);
/* Access only the fully verified staged frame, in <=40-byte slices.
 * Real UART caller MUST call note_write only after successful hardware TX,
 * then uart_complete only once after USART2 TC and error checks. */
int esp016_app_flash_gate_v0_uart_span(
 const esp016_app_flash_gate_v0_t *g,uint16_t offset,
 const uint8_t **p,uint8_t *n);
int esp016_app_flash_gate_v0_uart_note_write(
 esp016_app_flash_gate_v0_t *g,uint8_t n);
/* Call only after all bytes are written and USART2 TC observed. */
int esp016_app_flash_gate_v0_uart_complete(
 esp016_app_flash_gate_v0_t *g);
/* Feed ONLY actual UART bytes from task0 USART2 RX after ring/error
 * checks. 0 partial; 1 accepted one fresh short reply; -1 sticky deny.
 * Successful final MD5 must match exact immutable app digest. */
int esp016_app_flash_gate_v0_rx(
 esp016_app_flash_gate_v0_t *g,const uint8_t *wire,uint8_t n);
void esp016_app_flash_gate_v0_abort(esp016_app_flash_gate_v0_t *g);
#endif
