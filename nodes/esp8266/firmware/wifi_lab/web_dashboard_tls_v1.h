/* Network-owner-only HTTPS state machine. Backend must bind exactly to
 * the supplied STA address/443, use TLS 1.2+ with an admitted server identity
 * and implement nonblocking operations; never use a plaintext backend.
 * No RF, UART, key generation or persistence in this layer. */
#ifndef DEUS_WEB_DASHBOARD_TLS_V1_H
#define DEUS_WEB_DASHBOARD_TLS_V1_H
#include "web_dashboard_v1.h"
#define DEUS_DASH_TLS_DEADLINE_MS 15000u
#define DEUS_DASH_TLS_COOLDOWN_MS 250u
typedef struct {
    void *ctx;
    int (*listen)(void *,uint32_t);
    /* 1 accepted/handshake completed; 0 would block; negative failure. */
    int (*accept)(void *);
    int (*handshake)(void *);
    /* positive progress; 0 would block; negative EOF/failure. */
    int (*read)(void *,uint8_t *,size_t);
    int (*write)(void *,const uint8_t *,size_t);
    /* close MUST release client/TLS state, including on error. */
    int (*close_client)(void *);
    int (*stop)(void *);
} deus_dashboard_tls_ops_v1_t;
typedef enum {
    DEUS_DASH_TLS_OFF,DEUS_DASH_TLS_LISTEN,DEUS_DASH_TLS_HANDSHAKE,
    DEUS_DASH_TLS_READ,DEUS_DASH_TLS_HEADER,DEUS_DASH_TLS_BODY,
    DEUS_DASH_TLS_COOLDOWN
} deus_dashboard_tls_phase_v1_t;
typedef struct {
    deus_dashboard_tls_ops_v1_t ops;
    deus_dashboard_v1_t dashboard;
    deus_dashboard_response_v1_t response;
    uint32_t generation,accepted_ms,closed_ms;
    size_t used,header_len,sent;
    uint8_t request[DEUS_DASHBOARD_HEADER_MAX];
    char header[512];
    deus_dashboard_tls_phase_v1_t phase;
} deus_dashboard_tls_v1_t;
/* Zero-initialize before first start. A valid lease and separately admitted
 * secret/identity are required. No automatic reopen after stop/failure. */
int deus_dashboard_tls_v1_start(deus_dashboard_tls_v1_t *,
    const deus_dashboard_tls_ops_v1_t *,const deus_dashboard_snapshot_v1_t *,
    const uint8_t secret[DEUS_DASHBOARD_SECRET_BYTES]);
int deus_dashboard_tls_v1_stop(deus_dashboard_tls_v1_t *);
/* One backend operation per call, except terminal cleanup. 0 = stopped. */
int deus_dashboard_tls_v1_poll(deus_dashboard_tls_v1_t *,uint32_t,
    const deus_dashboard_snapshot_v1_t *);
#endif
