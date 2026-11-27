/* ESP01-016: no-device STM32 ROM reply streaming gate.
 * Invalid ROM reply/SLIP payloads latch fault before advancing a stage.
 * Handles 8 consecutive SYNC replies and coalesced MEM_END ACK + OHAI.
 */
#include "kernel/esp016_rom_reply_gate_v0.h"

static int stop(esp016_rom_reply_gate_v0_t *g)
{
    if (g != (esp016_rom_reply_gate_v0_t *)0)
        g->state = ESP016_ROM_RX_FAULT;
    return -1;
}
void esp016_rom_reply_gate_v0_init(esp016_rom_reply_gate_v0_t *g)
{
    if (g == (esp016_rom_reply_gate_v0_t *)0) return;
    /* No libc dependency: the decoded bytes are never observed until
     * decoded_len is published by the stream parser. */
    g->decoded_len = 0u;
    g->wire_len = 0u;
    g->state = ESP016_ROM_RX_SYNC8;
    g->in_frame = 0u;
    g->escape = 0u;
    g->sync_replies = 0u;
    g->mem_step = 0u;
    g->mem_end_ack_seen = 0u;
}
void esp016_rom_reply_gate_v0_abort(esp016_rom_reply_gate_v0_t *g)
{
    (void)stop(g);
}
int esp016_rom_reply_gate_v0_note_mem_tx(
    esp016_rom_reply_gate_v0_t *g, uint8_t step)
{
    if (g == (esp016_rom_reply_gate_v0_t *)0 ||
        g->state != ESP016_ROM_RX_MEM_READY ||
        step != g->mem_step || step > 6u ||
        g->in_frame != 0u || g->escape != 0u)
        return stop(g);
    g->state = step == 6u ?
        ESP016_ROM_RX_MEM_END_ACK_OR_OHAI : ESP016_ROM_RX_MEM_ACK;
    return 1;
}
static int frame_ready(esp016_rom_reply_gate_v0_t *g)
{
    const uint8_t *p = g->decoded;
    const uint8_t n = g->decoded_len;
    if (g->state == ESP016_ROM_RX_SYNC8)
    {
        if (n < 10u || p[0] != 1u || p[1] != 8u ||
            p[2] != (uint8_t)(n - 8u) || p[3] != 0u ||
            p[n - 2u] != 0u || p[n - 1u] != 0u ||
            g->sync_replies >= 8u) return stop(g);
        ++g->sync_replies;
        if (g->sync_replies == 8u)
            g->state = ESP016_ROM_RX_MEM_READY;
        return 1;
    }
    if (g->state == ESP016_ROM_RX_MEM_ACK ||
        g->state == ESP016_ROM_RX_MEM_END_ACK_OR_OHAI)
    {
        const uint8_t op = (g->mem_step == 0u ||
            g->mem_step == 4u) ? 5u :
            g->mem_step == 6u ? 6u : 7u;
        if (n == 10u && p[0] == 1u && p[1] == op &&
            p[2] == 2u && p[3] == 0u &&
            p[8] == 0u && p[9] == 0u)
        {
            if (g->state == ESP016_ROM_RX_MEM_END_ACK_OR_OHAI)
            {
                if (g->mem_end_ack_seen != 0u) return stop(g);
                g->mem_end_ack_seen = 1u;
            }
            else
            {
                ++g->mem_step;
                g->state = ESP016_ROM_RX_MEM_READY;
            }
            return 1;
        }
        if (g->state == ESP016_ROM_RX_MEM_END_ACK_OR_OHAI &&
            n == 4u && p[0] == (uint8_t)'O' &&
            p[1] == (uint8_t)'H' &&
            p[2] == (uint8_t)'A' &&
            p[3] == (uint8_t)'I')
        {
            g->mem_step = 7u;
            g->state = ESP016_ROM_RX_DONE;
            return 1;
        }
    }
    return stop(g);
}
int esp016_rom_reply_gate_v0_feed(
    esp016_rom_reply_gate_v0_t *g, const uint8_t *b, uint8_t n)
{
    uint8_t i;
    int frames = 0;
    if (g == (esp016_rom_reply_gate_v0_t *)0 ||
        b == (const uint8_t *)0 || n == 0u ||
        n > ESP016_ROM_REPLY_MAX_USB_CHUNK ||
        g->state == ESP016_ROM_RX_FAULT ||
        g->state == ESP016_ROM_RX_DONE)
        return stop(g);
    for (i = 0u; i < n; ++i)
    {
        const uint8_t v = b[i];
        if (g->state == ESP016_ROM_RX_DONE) return stop(g);
        if (v == 0xC0u)
        {
            if (g->escape != 0u) return stop(g);
            if (g->in_frame == 0u)
            {
                g->in_frame = 1u;
                g->wire_len = 1u;
                g->decoded_len = 0u;
                continue;
            }
            if (g->wire_len >= ESP016_ROM_REPLY_MAX_WIRE ||
                g->decoded_len == 0u) return stop(g);
            ++g->wire_len;
            if (frame_ready(g) < 0) return -1;
            ++frames;
            g->in_frame = 0u;
            g->decoded_len = 0u;
            g->wire_len = 0u;
            continue;
        }
        if (g->in_frame == 0u ||
            g->wire_len + 1u >= ESP016_ROM_REPLY_MAX_WIRE)
            return stop(g);
        ++g->wire_len;
        if (g->escape != 0u)
        {
            if (v != 0xDCu && v != 0xDDu) return stop(g);
            g->escape = 0u;
            if (g->decoded_len >= ESP016_ROM_REPLY_MAX_DECODED)
                return stop(g);
            g->decoded[g->decoded_len++] =
                v == 0xDCu ? 0xC0u : 0xDBu;
        }
        else if (v == 0xDBu) g->escape = 1u;
        else
        {
            if (g->decoded_len >= ESP016_ROM_REPLY_MAX_DECODED)
                return stop(g);
            g->decoded[g->decoded_len++] = v;
        }
    }
    return frames;
}
