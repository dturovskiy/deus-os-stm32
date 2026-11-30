/* ESP-local Web V1 bounded form. No SDK, storage, UART or RF calls. */
#ifndef DEUS_WEB_PROVISION_V1_H
#define DEUS_WEB_PROVISION_V1_H
#include "web_setup_v0.h"
#define DEUS_WEB_V1_HEADER_MAX 2048u
#define DEUS_WEB_V1_BODY_MAX 320u
#define DEUS_WEB_V1_REQUEST_MAX (DEUS_WEB_V1_HEADER_MAX+DEUS_WEB_V1_BODY_MAX)
typedef struct {
 uint8_t ssid[32],psk[63],ssid_len,psk_len;
} deus_web_join_v1_t;
void deus_web_join_v1_wipe(deus_web_join_v1_t *);
/* 0 incomplete, 1 exact complete, -1 malformed, -2 too large.
 * No data copied or side effect until exact complete framing. */
int deus_web_v1_frame(const uint8_t *,size_t);
deus_web_response_v0_t deus_web_v1_request(const uint8_t *,size_t,deus_web_join_v1_t *);
#endif
