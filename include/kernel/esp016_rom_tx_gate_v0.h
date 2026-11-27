/* ESP01-016 STM32 restricted ESP8266 RAM-stub TX stream, SOURCE-ONLY.
 *
 * Proof boundary: trusted_byte() MUST be supplied by signed STM32 firmware
 * from a local, pinned stock ESP8266 stub image, NEVER from a USB packet.
 * It MUST NOT read attacker-controlled RAM or callback into the Host.
 * No actual UART, ROM, GPIO, Flash, USB, reset, or RF operations here.
 * This gate is NOT wired into installed signed normal24/opcode6.
 */
#ifndef ESP016_ROM_TX_GATE_V0_H
#define ESP016_ROM_TX_GATE_V0_H
#include <stdint.h>
#include "kernel/esp016_rom_reply_gate_v0.h"
#include "kernel/esp016_sha256_stream_v0.h"

enum {
    ESP016_ROM_TX_READY = 1u,
    ESP016_ROM_TX_STREAM = 2u,
    ESP016_ROM_TX_FRAME_READY = 3u,
    ESP016_ROM_TX_ACK_PENDING = 4u,
    ESP016_ROM_TX_STUB_STARTED = 5u,
    ESP016_ROM_TX_FAULT = 6u
};
enum {
    ESP016_ROM_TX_STUB_TEXT_BYTES = 7808u,
    ESP016_ROM_TX_STUB_DATA_BYTES = 904u,
    ESP016_ROM_TX_STUB_BYTES = 8712u,
    ESP016_ROM_TX_USB_MAX = 40u,
    ESP016_ROM_TX_RAM_BLOCK = 3072u,
    ESP016_ROM_TX_MEM_STEPS = 7u
};
typedef int (*esp016_rom_tx_trusted_byte_t)(
    void *signed_firmware_context, uint16_t index, uint8_t *value);
typedef struct {
    void *trusted_context;
    esp016_rom_tx_trusted_byte_t trusted_byte;
    uint32_t received_checksum;
    uint8_t xor_checksum;
    uint16_t decoded_length;
    uint16_t wire_length;
    uint16_t expected_decoded;
    uint8_t phase;
    uint8_t step;
    uint8_t started;
    uint8_t escape;
    uint8_t completed;
    /* Stream mode: permit fixed-address RAM staging, but NEVER execute
     * until the complete 8712-byte SHA-256 matches the pinned stock stub.
     * No copy of vendor RAM image is held in STM32 Flash/SRAM. */
    uint8_t mode; /* 1=legacy trusted callback, 2=SHA256 stream */
    uint8_t sha_verified;
    esp016_sha256_stream_v0_t sha;
} esp016_rom_tx_gate_v0_t;

/* Do not enable if trusted_byte is NULL. Called at the start of a newly
 * approved exclusive STM32 maintenance session, never a generic bridge. */
int esp016_rom_tx_gate_v0_init(
    esp016_rom_tx_gate_v0_t *g,
    esp016_rom_tx_trusted_byte_t trusted_byte,
    void *signed_firmware_context);
/* Preferred maintenance profile: no externally supplied byte callback.
 * SHA-256 is authenticated at the DATA step6 boundary, BEFORE MEM_END.
 * ROM RAM writes are staging only, not code execution. */
int esp016_rom_tx_gate_v0_init_sha256_stream(
    esp016_rom_tx_gate_v0_t *g);
/* Begin exactly next MEM step, after full ROM SYNC8 or prior MEM ACK;
 * derived from the already verified STM32-side ROM RX state. */
int esp016_rom_tx_gate_v0_begin(
    esp016_rom_tx_gate_v0_t *g, const esp016_rom_reply_gate_v0_t *rx);
/* Prevalidate complete 1..40 byte USB fragment BEFORE caller sends to
 * STM32 USART2. 0: accepted partial, 1: accepted including final 0xC0;
 * -1: sticky uncertainty. No early end delimiter is passed. */
int esp016_rom_tx_gate_v0_validate_usb40(
    esp016_rom_tx_gate_v0_t *g, const uint8_t *fragment, uint8_t n);
/* Only once AFTER last fragment was fully accepted by UART hardware
 * without RX error, timeout or reset. Never synthesizes an ACK. */
int esp016_rom_tx_gate_v0_uart_complete(
    esp016_rom_tx_gate_v0_t *g, esp016_rom_reply_gate_v0_t *rx);
/* Check fresh acknowledged step / final OHAI, without replaying TX. */
int esp016_rom_tx_gate_v0_advance(
    esp016_rom_tx_gate_v0_t *g, const esp016_rom_reply_gate_v0_t *rx);
void esp016_rom_tx_gate_v0_abort(esp016_rom_tx_gate_v0_t *g);
#endif
