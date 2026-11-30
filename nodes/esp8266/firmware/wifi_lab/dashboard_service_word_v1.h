/* Typed Dashboard service on the existing 6/8-byte Service Word ABI.
 * Only public offer, proof, DER and HMAC transcript words cross the wire.
 * Selector is an explicit allowlist; certificate offset is a word index. */
#ifndef DEUS_DASHBOARD_SERVICE_WORD_V1_H
#define DEUS_DASHBOARD_SERVICE_WORD_V1_H
#include <stdint.h>
#define DEUS_SVC_DASHBOARD 4u
#define DEUS_DASH_SVC_OPEN 0u
#define DEUS_DASH_SVC_OFFER 1u
#define DEUS_DASH_SVC_TIME_FIRST 2u
#define DEUS_DASH_SVC_TIME_LAST 11u
#define DEUS_DASH_SVC_TIME_COMMIT 12u
#define DEUS_DASH_SVC_CERT_LENGTH 13u
#define DEUS_DASH_SVC_CERT_WORD 14u
#define DEUS_DASH_SVC_PROOF 15u
#define DEUS_DASH_SVC_CONFIRM_FIRST 16u
#define DEUS_DASH_SVC_CONFIRM_LAST 23u
#define DEUS_DASH_SVC_CONFIRM_COMMIT 24u
#define DEUS_DASH_SVC_STATUS 25u
#define DEUS_DASH_SVC_STOP 26u
/* Internal network-worker opcode, never a DNL frame type. */
#define DEUS_WIFI_DASH_WORKER_OP 0xF0u
static inline int deus_dashboard_service_word_valid(uint8_t selector,uint32_t word)
{
    if(selector>DEUS_DASH_SVC_STOP)return 0;
    if(!word)return 1;
    if((selector>=DEUS_DASH_SVC_TIME_FIRST&&selector<=DEUS_DASH_SVC_TIME_LAST)||
       (selector>=DEUS_DASH_SVC_CONFIRM_FIRST&&selector<=DEUS_DASH_SVC_CONFIRM_LAST))return 1;
    if(selector==DEUS_DASH_SVC_OFFER)return word<8u;
    if(selector==DEUS_DASH_SVC_CERT_WORD)return word<256u;
    if(selector==DEUS_DASH_SVC_PROOF)return word<16u;
    return 0;
}
#endif
