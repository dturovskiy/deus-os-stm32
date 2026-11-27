/* ESP01-016 streaming SHA-256 for source-only STM32 maintenance candidate.
 * Freestanding C11/Cortex-M3, no heap, no libc, no device access.
 * Maximum accepted input 1 MiB, strictly single FINAL; fail closed.
 */
#ifndef ESP016_SHA256_STREAM_V0_H
#define ESP016_SHA256_STREAM_V0_H
#include <stdint.h>
typedef struct {
    uint32_t h[8];
    uint32_t total;
    uint8_t block[64];
    uint8_t used;
    uint8_t state; /* 1=absorbing, 2=final, 3=error */
} esp016_sha256_stream_v0_t;
void esp016_sha256_stream_v0_init(esp016_sha256_stream_v0_t *s);
/* Returns 1 on bounded success, -1 on bad length/state/arguments.
 * All errors latch state3, never complete an authorization. */
int esp016_sha256_stream_v0_update(
    esp016_sha256_stream_v0_t *s, const uint8_t *p, uint16_t len);
int esp016_sha256_stream_v0_final(
    esp016_sha256_stream_v0_t *s, uint8_t digest[32]);
/* Constant-time digest comparison; calls final exactly once.
 * Exact 32-byte expected digest must be compiled into target source. */
int esp016_sha256_stream_v0_check(
    esp016_sha256_stream_v0_t *s, const uint8_t expected[32]);
#endif
