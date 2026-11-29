/* Per-activation TLS identity, network-owner only. No RF, clock acquisition,
 * trust enrollment, credential transport, persistence or listener startup.
 * Caller provides independently trusted UTC and a qualified CSPRNG.
 * A self-signed leaf must be authenticated out of band before browser use. */
#ifndef DEUS_WEB_DASHBOARD_IDENTITY_V1_H
#define DEUS_WEB_DASHBOARD_IDENTITY_V1_H
#include "web_dashboard_mbedtls_v1.h"
#define DEUS_DASH_ID_FINGERPRINT_BYTES 32u
#define DEUS_DASH_ID_VALID_SECONDS 86400u
#define DEUS_DASH_ID_CLOCK_SKEW_SECONDS 300u
typedef struct {
    uint32_t ipv4,generation;
    uint64_t not_before,not_after;
    uint16_t cert_len,key_len;
    uint8_t fingerprint[DEUS_DASH_ID_FINGERPRINT_BYTES];
    uint8_t cert[DEUS_DASH_CERT_DER_MAX];
    uint8_t key[DEUS_DASH_KEY_DER_MAX]; /* private RAM, never export */
    uint8_t ready;
} deus_dashboard_identity_v1_t;
/* Zero-initialize before first use. Explicit activation only. Rejected
 * generation wipes outputs. UTC seconds must be authenticated by caller.
 * Uses network-byte-order IPv4 as in the TLS backend. */
int deus_dashboard_identity_v1_generate(deus_dashboard_identity_v1_t *,
    uint32_t ipv4,uint32_t generation,uint64_t trusted_utc,
    deus_dashboard_rng_v1_t,void *);
/* Always consumes/wipes DER private key, including on rejected admission.
 * Does not listen. Lease generation/IP and trusted time must still match.
 * Public certificate/fingerprint are retained on successful preparation. */
int deus_dashboard_identity_v1_prepare(deus_dashboard_identity_v1_t *,
    deus_dashboard_mbedtls_v1_t *,uint32_t ipv4,uint32_t generation,
    uint64_t trusted_utc,deus_dashboard_rng_v1_t,void *);
void deus_dashboard_identity_v1_close(deus_dashboard_identity_v1_t *);
#endif
