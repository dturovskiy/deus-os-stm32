/* ESP01-016: bounded ESP8266 ROM reply admission - OFFLINE TARGET CANDIDATE.
 * NO UART/USB/Flash/GPIO. NOT LINKED TO INSTALLED NORMAL24.
 * The trusted target firmware (not USB input) must own MEM TX progression,
 * exact stock-stub integrity, and same-session ROM-maintenance admission.
 */
#ifndef ESP016_ROM_REPLY_GATE_V0_H
#define ESP016_ROM_REPLY_GATE_V0_H
#include <stdint.h>
#define ESP016_ROM_REPLY_MAX_DECODED 96u
#define ESP016_ROM_REPLY_MAX_WIRE 194u
#define ESP016_ROM_REPLY_MAX_USB_CHUNK 40u
enum {
    ESP016_ROM_RX_SYNC8=1,
    ESP016_ROM_RX_MEM_READY=2,
    ESP016_ROM_RX_MEM_ACK=3,
    ESP016_ROM_RX_MEM_END_ACK_OR_OHAI=4,
    ESP016_ROM_RX_DONE=5,
    ESP016_ROM_RX_FAULT=6
};
typedef struct {
    uint8_t decoded[ESP016_ROM_REPLY_MAX_DECODED];
    uint8_t decoded_len;
    uint8_t wire_len;
    uint8_t state;
    uint8_t in_frame;
    uint8_t escape;
    uint8_t sync_replies;
    uint8_t mem_step;
    uint8_t mem_end_ack_seen;
} esp016_rom_reply_gate_v0_t;
void esp016_rom_reply_gate_v0_init(esp016_rom_reply_gate_v0_t *g);
/* RX bytes are already pulled from bounded USART2 ring by privileged
 * task0, MUST have no UART FE/ORE/NE/PE or dropped-count delta.
 * -1: sticky fault; 0: bytes accepted, no completed frame;
 * >0: completed frame count in this input fragment. */
int esp016_rom_reply_gate_v0_feed(
    esp016_rom_reply_gate_v0_t *g, const uint8_t *b, uint8_t n);
/* Call ONLY after the trusted target-side EXACT MEM command was emitted.
 * step 0..6; step 6 may produce MEM_END ACK followed by OHAI within a
 * single USB40 chunk, or OHAI alone. This API does NOT transmit UART. */
int esp016_rom_reply_gate_v0_note_mem_tx(
    esp016_rom_reply_gate_v0_t *g, uint8_t step);
/* Idempotent close is prohibited; fail-latched until MCU reinitialization.
 * No auto-retry, no fallback to generic USART2 bridge. */
void esp016_rom_reply_gate_v0_abort(esp016_rom_reply_gate_v0_t *g);
#endif
