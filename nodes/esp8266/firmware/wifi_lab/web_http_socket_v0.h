/* Single-client HTTP transport. Call from a bounded network owner, not ISR.
 * No autonomous RF action; actual AP address must be verified by caller. */
#ifndef DEUS_WEB_HTTP_SOCKET_V0_H
#define DEUS_WEB_HTTP_SOCKET_V0_H
#include "web_setup_v0.h"
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
#include "web_provision_v1.h"
#endif
#define DEUS_WEB_HTTP_CLIENT_MS 3000u
typedef struct {
    int listener,client;
    uint16_t port;
    uint32_t accepted_ms;
    size_t used,header_length,header_sent,body_sent;
    deus_web_response_v0_t response;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    uint8_t request[DEUS_WEB_V1_REQUEST_MAX];
    deus_web_join_v1_t join;
    uint8_t join_ready;
#else
    uint8_t request[DEUS_WEB_V0_REQUEST_MAX];
#endif
    char header[256];
} deus_web_http_socket_v0_t;
void deus_web_http_socket_init(deus_web_http_socket_v0_t *);
/* IPv4 is network byte order; wildcard bind is prohibited. Port 0 permits
 * ephemeral native testing; actual ESP setup passes port 80. */
int deus_web_http_socket_start(deus_web_http_socket_v0_t *,uint32_t ipv4,uint16_t port);
int deus_web_http_socket_stop(deus_web_http_socket_v0_t *);
/* One nonblocking accept/recv/send step per call. 0 = listener failure,
 * 1 = healthy (including rejected/expired clients). No implicit restart. */
int deus_web_http_socket_poll(deus_web_http_socket_v0_t *,uint32_t now);
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
/* Transfer only after full response write and successful close; caller wipes. */
int deus_web_http_socket_take_join(deus_web_http_socket_v0_t *,deus_web_join_v1_t *);
#endif
#endif
