/* Dashboard enrollment V1, owner task only. Root is the unused ESP-TX /
 * Host-RX 32-byte output of one fresh physically trusted setup KX. Never
 * send root or derived password over NodeLink. KX is not peer authentication
 * against an active wired attacker. No transport, RF or clock acquisition. */
#ifndef DEUS_WEB_DASHBOARD_ENROLLMENT_V1_H
#define DEUS_WEB_DASHBOARD_ENROLLMENT_V1_H
#include "web_dashboard_admission_v1.h"
#define DEUS_DASH_ENROLL_ROOT_BYTES 32u
#define DEUS_DASH_ENROLL_OFFER_BYTES 32u
#define DEUS_DASH_ENROLL_TIME_BYTES 40u
#define DEUS_DASH_ENROLL_PROOF_BYTES 64u
#define DEUS_DASH_ENROLL_CONFIRM_BYTES 32u
typedef enum {
    DEUS_DASH_ENROLL_OFF,DEUS_DASH_ENROLL_TIME,DEUS_DASH_ENROLL_CERT,DEUS_DASH_ENROLL_ACTIVE
} deus_dashboard_enroll_phase_v1_t;
typedef struct {
    deus_dashboard_admission_v1_t admission;
    uint8_t root[32],offer[32],utc_be[8],proof[64];
    uint32_t started_ms;
    deus_dashboard_enroll_phase_v1_t phase;
} deus_dashboard_enrollment_v1_t;
/* All input/output buffers disjoint from owner context. Root consumed even
 * on rejection. One-use fresh KX root; caller must revoke on pairing abort.
 * Offer is nonce[16], IPv4/mask/gateway (network bytes), generation BE32.
 * No socket or UTC acceptance until authenticated time message. */
int deus_dashboard_enrollment_v1_open(deus_dashboard_enrollment_v1_t *,
    const deus_dashboard_snapshot_v1_t *,uint32_t now_ms,int entropy_qualified,
    deus_dashboard_rng_v1_t entropy,void *,uint8_t root[32],uint8_t offer[32]);
/* UTC BE64 || HMAC-SHA256 over label, offer, UTC. */
int deus_dashboard_enrollment_v1_time(deus_dashboard_enrollment_v1_t *,
    const deus_dashboard_snapshot_v1_t *,uint32_t now_ms,int entropy_qualified,
    deus_dashboard_rng_v1_t entropy,void *,const uint8_t message[40]);
/* Borrow public DER; copy fingerprint || authenticated receipt. */
int deus_dashboard_enrollment_v1_certificate(const deus_dashboard_enrollment_v1_t *,
    const uint8_t **cert,size_t *cert_len,uint8_t proof[64]);
/* Host confirms the exact authenticated/enrolled leaf. Credential derived
 * independently; never transported. Confirmation consumes root. */
int deus_dashboard_enrollment_v1_confirm(deus_dashboard_enrollment_v1_t *,
    const deus_dashboard_snapshot_v1_t *,uint32_t now_ms,int entropy_qualified,
    const uint8_t confirmation[32]);
int deus_dashboard_enrollment_v1_poll(deus_dashboard_enrollment_v1_t *,
    const deus_dashboard_snapshot_v1_t *,uint32_t now_ms,int entropy_qualified);
int deus_dashboard_enrollment_v1_stop(deus_dashboard_enrollment_v1_t *);
#endif
