#ifndef ESP016_APP_BLOCK_SHA128_V0_H
#define ESP016_APP_BLOCK_SHA128_V0_H
#include <stdint.h>
/* First 16 bytes of SHA256 of each 1024B source application block.
 * Last block has 224 original bytes + 800 FF bytes. */
int esp016_app_block_sha128_v0_match(uint16_t index, const uint8_t digest[32]);
#endif
