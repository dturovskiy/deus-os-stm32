/* ESP01-016 STM32 exact ROM MEM TX gate, source-only. NO DEVICE I/O. */
#include "kernel/esp016_rom_tx_gate_v0.h"

/* Exact vendor esptool4.7 ESP8266 text7808||data904 digest from pinned
 * original private Debian stub JSON. No host-supplied digest is accepted. */
static const uint8_t pinned_stock_stub_sha256[32] = {
 0x91,0xC0,0xFB,0xCC,0x69,0x51,0xD8,0xC1,
 0xE9,0x0F,0xAA,0x3D,0x85,0x5A,0xB8,0xDB,
 0x73,0xDF,0xA9,0x3E,0x6A,0x1E,0x76,0x9A,
 0x9A,0xFF,0x64,0x50,0x48,0x40,0xB7,0x41
};

static int deny(esp016_rom_tx_gate_v0_t *g)
{
    if (g != (esp016_rom_tx_gate_v0_t *)0)
        g->phase = ESP016_ROM_TX_FAULT;
    return -1;
}
static uint16_t length_for_step(uint8_t step)
{
    if (step == 0u || step == 4u) return 16u;
    if (step == 6u) return 8u;
    if (step == 1u || step == 2u) return (uint16_t)(16u + 3072u);
    if (step == 3u) return (uint16_t)(16u + 1664u);
    if (step == 5u) return (uint16_t)(16u + 904u);
    return 0u;
}
static uint8_t opcode_for_step(uint8_t step)
{
    if (step == 0u || step == 4u) return 5u;
    if (step == 6u) return 6u;
    return 7u;
}
static uint32_t u32_parameter(uint8_t step, uint8_t field)
{
    if (step == 0u) {
        if (field == 0u) return 7808u;
        if (field == 1u) return 3u;
        if (field == 2u) return 3072u;
        return 0x4010D000u;
    }
    if (step == 4u) {
        if (field == 0u) return 904u;
        if (field == 1u) return 1u;
        if (field == 2u) return 3072u;
        return 0x3FFFACA8u;
    }
    if (step == 6u)
        return field == 1u ? 0x4010D004u : 0u;
    if (field == 0u)
        return length_for_step(step) - 16u;
    if (field == 1u)
        return step == 5u ? 0u : (uint32_t)(step - 1u);
    return 0u;
}
static int match_decoded(esp016_rom_tx_gate_v0_t *g, uint8_t v)
{
    const uint16_t p = g->decoded_length;
    const uint8_t step = g->step;
    const uint16_t body = length_for_step(step);
    uint8_t expected;
    uint32_t value;
    if (p >= (uint16_t)(8u + body)) return deny(g);
    if (p == 0u) expected = 0u;
    else if (p == 1u) expected = opcode_for_step(step);
    else if (p == 2u) expected = (uint8_t)body;
    else if (p == 3u) expected = (uint8_t)(body >> 8);
    else if (p >= 4u && p <= 7u)
    {
        /* ESP ROM packet checksum appears BEFORE MEM_DATA bytes.
         * Keep four little-endian header bytes; validate only on final
         * SLIP delimiter against XOR(0xEF, exact pinned stub payload). */
        g->received_checksum |= (uint32_t)v << (8u * (p - 4u));
        ++g->decoded_length;
        return 1;
    }
    else if (p >= 8u && p < 8u + (step == 6u ? 8u : 16u))
    {
        uint16_t rel = p - 8u;
        value = u32_parameter(step, (uint8_t)(rel / 4u));
        expected = (uint8_t)(value >> (8u * (rel & 3u)));
    }
    else
    {
        /* Only MEM_DATA has a body beyond the 16-byte parameter set.
         * Identity is checked byte-for-byte using TRUSTED internal bytes.
         * ROM cannot execute uploaded RAM before MEM_END is completed. */
        uint16_t image_offset = (uint16_t)(p - 24u);
        if (step >= 1u && step <= 3u)
            image_offset = (uint16_t)(image_offset +
                (uint16_t)(step - 1u) * 3072u);
        else if (step == 5u)
            image_offset = (uint16_t)(7808u + image_offset);
        else return deny(g);
        if (image_offset >= ESP016_ROM_TX_STUB_BYTES)
            return deny(g);
        if (g->mode == 2u)
        {
            /* ROM receives staging RAM bytes. Hash all four DATA blocks
             * continuously and deny MEM_END if any byte is different,
             * even if a malicious sender recomputed the simple XOR. */
            expected = v;
            if (esp016_sha256_stream_v0_update(&g->sha, &v, 1u) != 1)
                return deny(g);
        }
        else if (g->mode == 1u)
        {
            if (g->trusted_byte == (esp016_rom_tx_trusted_byte_t)0 ||
                g->trusted_byte(g->trusted_context,
                                image_offset, &expected) != 1)
                return deny(g);
        }
        else return deny(g);
        g->xor_checksum ^= expected;
    }
    if (v != expected) return deny(g);
    ++g->decoded_length;
    return 1;
}
int esp016_rom_tx_gate_v0_init(esp016_rom_tx_gate_v0_t *g,
    esp016_rom_tx_trusted_byte_t trusted, void *ctx)
{
    if (g == (esp016_rom_tx_gate_v0_t *)0)
        return -1;
    g->trusted_byte = trusted;
    g->trusted_context = ctx;
    g->step = 0u;
    g->mode = 1u;
    g->sha_verified = 0u;
    g->phase = trusted != (esp016_rom_tx_trusted_byte_t)0 ?
        ESP016_ROM_TX_READY : ESP016_ROM_TX_FAULT;
    g->decoded_length = 0u;
    g->wire_length = 0u;
    g->received_checksum = 0u;
    g->xor_checksum = 0xEFu;
    g->started = 0u;
    g->escape = 0u;
    g->completed = 0u;
    return g->phase == ESP016_ROM_TX_READY ? 1 : -1;
}
int esp016_rom_tx_gate_v0_init_sha256_stream(
    esp016_rom_tx_gate_v0_t *g)
{
    if (g == (esp016_rom_tx_gate_v0_t *)0) return -1;
    g->trusted_byte = (esp016_rom_tx_trusted_byte_t)0;
    g->trusted_context = (void *)0;
    g->step = 0u;
    g->mode = 2u;
    g->sha_verified = 0u;
    g->phase = ESP016_ROM_TX_READY;
    g->decoded_length = 0u;
    g->wire_length = 0u;
    g->received_checksum = 0u;
    g->xor_checksum = 0xEFu;
    g->started = 0u;
    g->escape = 0u;
    g->completed = 0u;
    esp016_sha256_stream_v0_init(&g->sha);
    return 1;
}
int esp016_rom_tx_gate_v0_begin(esp016_rom_tx_gate_v0_t *g,
    const esp016_rom_reply_gate_v0_t *rx)
{
    if (g == (esp016_rom_tx_gate_v0_t *)0 ||
        rx == (const esp016_rom_reply_gate_v0_t *)0 ||
        g->phase != ESP016_ROM_TX_READY ||
        g->step > 6u ||
        (g->step == 6u && g->mode == 2u &&
         g->sha_verified != 1u) ||
        rx->state != ESP016_ROM_RX_MEM_READY ||
        rx->sync_replies != 8u || rx->mem_step != g->step ||
        rx->in_frame != 0u || rx->escape != 0u)
        return deny(g);
    g->phase = ESP016_ROM_TX_STREAM;
    g->decoded_length = 0u;
    g->wire_length = 0u;
    g->expected_decoded = (uint16_t)(8u + length_for_step(g->step));
    g->received_checksum = 0u;
    g->xor_checksum = 0xEFu;
    g->started = 0u;
    g->escape = 0u;
    g->completed = 0u;
    return 1;
}
int esp016_rom_tx_gate_v0_validate_usb40(
    esp016_rom_tx_gate_v0_t *g, const uint8_t *b, uint8_t n)
{
    uint8_t i;
    if (g == (esp016_rom_tx_gate_v0_t *)0 ||
        b == (const uint8_t *)0 || n == 0u ||
        n > ESP016_ROM_TX_USB_MAX ||
        g->phase != ESP016_ROM_TX_STREAM)
        return deny(g);
    for (i = 0u; i < n; ++i)
    {
        uint8_t v = b[i];
        if (g->completed != 0u ||
            g->wire_length == 0xFFFFu)
            return deny(g);
        ++g->wire_length;
        if (g->started == 0u)
        {
            if (v != 0xC0u) return deny(g);
            g->started = 1u;
            continue;
        }
        if (g->escape != 0u)
        {
            if (v != 0xDCu && v != 0xDDu) return deny(g);
            g->escape = 0u;
            if (match_decoded(g, v == 0xDCu ? 0xC0u : 0xDBu) < 0)
                return -1;
        }
        else if (v == 0xDBu) g->escape = 1u;
        else if (v == 0xC0u)
        {
            if (g->decoded_length != g->expected_decoded ||
                g->received_checksum !=
                    (g->step == 1u || g->step == 2u ||
                     g->step == 3u || g->step == 5u ?
                     g->xor_checksum : 0u))
                return deny(g);
            g->completed = 1u;
        }
        else if (match_decoded(g, v) < 0) return -1;
    }
    if (g->completed != 0u)
    {
        g->phase = ESP016_ROM_TX_FRAME_READY;
        return 1;  /* Caller must send this final fragment only ONCE. */
    }
    return 0;
}
int esp016_rom_tx_gate_v0_uart_complete(esp016_rom_tx_gate_v0_t *g,
    esp016_rom_reply_gate_v0_t *rx)
{
    if (g == (esp016_rom_tx_gate_v0_t *)0 ||
        rx == (esp016_rom_reply_gate_v0_t *)0 ||
        g->phase != ESP016_ROM_TX_FRAME_READY ||
        g->completed != 1u ||
        esp016_rom_reply_gate_v0_note_mem_tx(rx, g->step) != 1)
        return deny(g);
    g->phase = ESP016_ROM_TX_ACK_PENDING;
    return 1;
}
int esp016_rom_tx_gate_v0_advance(esp016_rom_tx_gate_v0_t *g,
    const esp016_rom_reply_gate_v0_t *rx)
{
    if (g == (esp016_rom_tx_gate_v0_t *)0 ||
        rx == (const esp016_rom_reply_gate_v0_t *)0 ||
        g->phase != ESP016_ROM_TX_ACK_PENDING ||
        rx->state == ESP016_ROM_RX_FAULT)
        return deny(g);
    if (g->step == 6u)
    {
        if (rx->state != ESP016_ROM_RX_DONE ||
            rx->mem_step != 7u)
            return 0; /* Await exact OHAI; no auto-retry. */
        g->step = 7u;
        g->phase = ESP016_ROM_TX_STUB_STARTED;
        return 1;
    }
    if (rx->state != ESP016_ROM_RX_MEM_READY ||
        rx->mem_step != g->step + 1u)
        return 0; /* No ACK yet; poll with bounded external deadline. */
    if (g->step == 5u && g->mode == 2u)
    {
        if (g->sha.total != ESP016_ROM_TX_STUB_BYTES ||
            esp016_sha256_stream_v0_check(
                &g->sha, pinned_stock_stub_sha256) != 1)
            return deny(g);
        g->sha_verified = 1u; /* only signed digest authorizes MEM_END */
    }
    ++g->step;
    g->phase = ESP016_ROM_TX_READY;
    return 1;
}
void esp016_rom_tx_gate_v0_abort(esp016_rom_tx_gate_v0_t *g)
{
    (void)deny(g);
}
