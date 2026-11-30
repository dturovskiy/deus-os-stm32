/* Web V0 isolated service core. No SDK, UART, heap, storage or boot side effects. */
#ifndef DEUS_WEB_SETUP_V0_H
#define DEUS_WEB_SETUP_V0_H
#include <stddef.h>
#include <stdint.h>
#define DEUS_WEB_V0_TTL_MS 300000u
#define DEUS_WEB_V0_START_MS 3000u
#define DEUS_WEB_V0_KEY_MIN 16u
#define DEUS_WEB_V0_KEY_MAX 63u
#define DEUS_WEB_V0_REQUEST_MAX 1024u
typedef enum { DEUS_WEB_OFF=0, DEUS_WEB_ACTIVE=1, DEUS_WEB_FAULT=2, DEUS_WEB_STARTING=3 } deus_web_state_v0_t;
typedef struct {
    void *context;
    /* All callbacks run in the single owner task. start_ap MUST enforce WPA2,
       AP-only, RAM config, no automatic retry. stop_ap clears SDK RAM key
       even after partial startup. No callback may retain key outside SDK RAM. */
    int (*start_ap)(void *,const uint8_t *,size_t);
    int (*stop_ap)(void *);
    /* Bind only to actual AP address. stop_http must close owned sockets. */
    int (*start_http)(void *);
    int (*stop_http)(void *);
    /* Optional async readiness: 0=pending, 1=ready, negative=fault. */
    int (*ap_ready)(void *);
} deus_web_ops_v0_t;
typedef struct {
    deus_web_state_v0_t state;
    uint32_t started_ms;
    deus_web_ops_v0_t ops;
} deus_web_v0_t;
typedef struct {
    unsigned status;
    const char *content_type;
    const char *body;
    size_t length;
} deus_web_response_v0_t;
void deus_web_v0_init(deus_web_v0_t *,const deus_web_ops_v0_t *);
/* Caller supplies owner-generated random setup key via qualified local path;
   caller MUST wipe its own mutable buffer. Never home-network credentials. */
int deus_web_v0_start(deus_web_v0_t *,const uint8_t *,size_t,uint32_t);
int deus_web_v0_stop(deus_web_v0_t *);
void deus_web_v0_poll(deus_web_v0_t *,uint32_t);
/* Pure read-only response selection. Request must be complete and <= limit.
   Adapter owns absolute deadline, AP binding, socket close, response framing. */
deus_web_response_v0_t deus_web_v0_request(const uint8_t *,size_t);
#endif
