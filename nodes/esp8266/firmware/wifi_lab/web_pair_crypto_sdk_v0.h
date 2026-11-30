#ifndef DEUS_WEB_PAIR_CRYPTO_SDK_V0_H
#define DEUS_WEB_PAIR_CRYPTO_SDK_V0_H
#include <stdint.h>
#include <stddef.h>
/* Call only after qualified RF-enabled entropy source readiness. */
int deus_web_pair_crypto_sdk_v0_derive(const uint8_t peer[32],uint8_t pub[32],uint8_t psk[32]);
/* Optional single-use opposite-direction KX root (ESP TX / Host RX).
 * All buffers disjoint. Output root is zero on rejection. Caller owns
 * revocation/zeroization and must not send it over NodeLink. */
int deus_web_pair_crypto_sdk_v0_derive_with_dashboard_root(const uint8_t peer[32],
    uint8_t pub[32],uint8_t psk[32],uint8_t dashboard_root[32]);
/* Dashboard-enabled pairing must use the independently qualified RNG for
 * the ephemeral scalar as well as later TLS entropy. No fallback. */
int deus_web_pair_crypto_sdk_v0_derive_with_rng(const uint8_t peer[32],uint8_t pub[32],
    uint8_t psk[32],uint8_t root[32],int (*rng)(void *,unsigned char *,size_t),void *ctx);
#endif
