/* Network-owner-only Dashboard activation. No RF, UART, clock acquisition,
 * trust transport or persistence. Caller must independently authenticate
 * UTC, certificate enrollment and credential delivery, and qualify entropy.
 * The caller's trust decisions are not derived from HTTP or CRC-only frames. */
#ifndef DEUS_WEB_DASHBOARD_ADMISSION_V1_H
#define DEUS_WEB_DASHBOARD_ADMISSION_V1_H
#include "web_dashboard_identity_v1.h"
#include "mbedtls/ctr_drbg.h"
#define DEUS_DASH_ADMIT_WAIT_MS 60000u
#define DEUS_DASH_ADMIT_MAX_GAP_MS 60000u
#define DEUS_DASH_ADMIT_ENTROPY_BYTES 48u
#define DEUS_DASH_ADMIT_RESEED_CALLS 128
typedef enum {
    DEUS_DASH_ADMIT_OFF,DEUS_DASH_ADMIT_ENROLL,DEUS_DASH_ADMIT_ACTIVE
} deus_dashboard_admit_phase_v1_t;
typedef struct {
    deus_dashboard_identity_v1_t identity;
    deus_dashboard_mbedtls_v1_t backend;
    deus_dashboard_tls_v1_t transport;
    mbedtls_ctr_drbg_context rng;
    deus_dashboard_rng_v1_t entropy;
    void *entropy_ctx;
    uint64_t anchor_utc;
    uint32_t last_ms,elapsed_ms,netmask,gateway;
    uint8_t previous_entropy_digest[32];
    uint8_t rng_initialized,rng_failed,entropy_seen;
    deus_dashboard_admit_phase_v1_t phase;
} deus_dashboard_admission_v1_t;
/* Zero-initialize; allocate in owner RAM, not on task stack. All inputs must
 * be disjoint from this context. The entropy callback returns 0 only on
 * success and supplies exactly the requested bytes of qualified entropy.
 * No socket until explicit authenticated enrollment confirmation. */
int deus_dashboard_admission_v1_begin(deus_dashboard_admission_v1_t *,
    const deus_dashboard_snapshot_v1_t *,uint32_t now_ms,uint64_t trusted_utc,
    int entropy_qualified,deus_dashboard_rng_v1_t entropy,void *);
/* Borrow public certificate/fingerprint only while enrollment is pending.
 * Pointers expire at the next owner operation. Never expose private DER. */
int deus_dashboard_admission_v1_public(const deus_dashboard_admission_v1_t *,
    const uint8_t **cert,size_t *cert_len,const uint8_t **fingerprint);
/* Trusted local owner must already have authenticated enrollment and delivered
 * an independent 128-bit Dashboard credential (not setup AP/Wi-Fi secret).
 * Fingerprint must match this exact leaf. Consumes/wipes writable secret on
 * every return, including invalid state. No untrusted callers. */
int deus_dashboard_admission_v1_confirm(deus_dashboard_admission_v1_t *,
    const deus_dashboard_snapshot_v1_t *,uint32_t now_ms,int entropy_qualified,
    const uint8_t fingerprint[32],uint8_t secret[DEUS_DASHBOARD_SECRET_BYTES]);
/* Call at least every MAX_GAP_MS, with live qualification and lease. Stops
 * before further TLS I/O on invalidation, timeout, time regression or expiry.
 * Tick wrap is allowed; ambiguous large jumps fail closed. No automatic rearm. */
int deus_dashboard_admission_v1_poll(deus_dashboard_admission_v1_t *,
    const deus_dashboard_snapshot_v1_t *,uint32_t now_ms,int entropy_qualified);
int deus_dashboard_admission_v1_stop(deus_dashboard_admission_v1_t *);
#endif
