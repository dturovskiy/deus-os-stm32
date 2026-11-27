/* Optional ESP-side bounded RAM object service. Never expose MCU addresses.
 * DNL CRC/session is correlation, NOT authentication; nonsecret bench data only.
 * Off by default; no change to installed ESP v2 or pinned OPEN_STA432 image. */
#ifndef DEUS_NODE_RAM_V0_H
#define DEUS_NODE_RAM_V0_H
#include "deus_node_link.h"
#define DEUS_NODE_RAM_CAPACITY 1024u
#define DEUS_NODE_RAM_APPEND_MAX 22u
#define DEUS_NODE_RAM_READ_MAX 21u
enum {
 DEUS_RAM_CAPS=0x30, DEUS_RAM_CLEAR=0x31, DEUS_RAM_APPEND=0x32,
 DEUS_RAM_READ=0x33, DEUS_RAM_CRC32=0x34
};
typedef struct {
 uint16_t used;
 uint8_t bytes[DEUS_NODE_RAM_CAPACITY];
} deus_node_ram_v0_t;
void deus_node_ram_v0_clear(deus_node_ram_v0_t *r);
/* Dispatcher must validate session/sequence and reserve DNL_MAX_FRAME before
 * calling. Always returns a correlated reply/error for these opcodes. */
void deus_node_ram_v0_execute(deus_node_ram_v0_t *r,
 const dnl_frame_t *request,dnl_frame_t *reply);
#endif
