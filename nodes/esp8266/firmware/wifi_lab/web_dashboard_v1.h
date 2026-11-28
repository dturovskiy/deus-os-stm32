/* ESP-only read-only Dashboard core. No sockets, RF, hardware or persistence.
 * Transport MUST be a completed authenticated-server TLS channel, not a
 * caller-controlled HTTP header. TLS identity/admission are separate work. */
#ifndef DEUS_WEB_DASHBOARD_V1_H
#define DEUS_WEB_DASHBOARD_V1_H
#include <stddef.h>
#include <stdint.h>
typedef struct {
    unsigned status;
    const char *content_type,*body;
    size_t length;
} deus_dashboard_response_v1_t;
#define DEUS_DASHBOARD_HEADER_MAX 2048u
#define DEUS_DASHBOARD_SECRET_BYTES 16u
typedef struct {
    uint32_t ipv4,netmask,gateway,generation;
    uint32_t uptime_ms,heap_min,network_stack_min;
    uint32_t node_frames_received,node_frames_replied,node_invalid_bytes;
    uint8_t sta_state;
} deus_dashboard_snapshot_v1_t;
typedef struct {
    uint32_t ipv4;
    uint8_t active;
    char expected_basic[52]; /* equivalent to password: private RAM only */
    char host[16];
    char body[2048];
} deus_dashboard_v1_t;
/* Random independent per-boot credential supplied by trusted owner path.
 * Username "deus", password lower-case hex(secret). Caller wipes secret.
 * Do not use setup AP PSK or household Wi-Fi credentials. */
int deus_dashboard_v1_init(deus_dashboard_v1_t *,uint32_t ipv4,
                          const uint8_t secret[DEUS_DASHBOARD_SECRET_BYTES]);
void deus_dashboard_v1_close(deus_dashboard_v1_t *);
/* 0 incomplete; 1 complete; -1 malformed/extra body; -2 oversized. */
int deus_dashboard_v1_frame(const uint8_t *,size_t);
/* Only GET / or GET /api/status. Response owned by context until next call.
 * 401 requires WWW-Authenticate: Basic realm="DEUS OS" on TLS only.
 * No CORS, cache, redirects, mutation, or unauthenticated telemetry. */
deus_dashboard_response_v1_t deus_dashboard_v1_request(
    deus_dashboard_v1_t *,int tls_channel,const uint8_t *,size_t,
    const deus_dashboard_snapshot_v1_t *);
#endif
