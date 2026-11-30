/* ESP Web V0 integration, application-task only. No automatic RF at init.
 * Local admission/ephemeral key delivery deliberately outside this adapter. */
#ifndef DEUS_WEB_SETUP_SDK_V0_H
#define DEUS_WEB_SETUP_SDK_V0_H
#include "web_setup_v0.h"
typedef struct {
    deus_web_state_v0_t state;
    uint32_t ipv4;
    uint8_t failed;
} deus_web_sdk_snapshot_v0_t;
void deus_web_sdk_v0_init(void);
/* Returns accepted, not ready. Caller supplies and wipes temporary key. */
int deus_web_sdk_v0_start(const uint8_t *,size_t,uint32_t);
int deus_web_sdk_v0_stop(void);
void deus_web_sdk_v0_poll(uint32_t);
void deus_web_sdk_v0_snapshot(deus_web_sdk_snapshot_v0_t *);
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
int deus_web_sdk_v1_disconnect(void);
#ifdef DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE
int deus_web_sdk_v2_handoff_pending(void);
int deus_web_sdk_v2_handoff_done(void);
void deus_web_sdk_v2_handoff_unavailable(void);
#endif
#endif
#endif
