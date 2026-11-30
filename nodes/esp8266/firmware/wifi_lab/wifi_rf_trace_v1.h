#ifndef DEUS_WIFI_RF_TRACE_V1_H
#define DEUS_WIFI_RF_TRACE_V1_H
#include <stdint.h>
/* Diagnostic-only format. No protocol opcode changes. STATUS while OFF
 * carries D6/reset/step/valid; STA_STATUS while DISABLED carries D7/heap/stack.
 * RTC retention is best effort, not guaranteed across power loss. */
#define DEUS_RF_TRACE_MAGIC UINT32_C(0x44524631)
enum {
    DEUS_RF_TCPIP=1, DEUS_RF_EVENT_LOOP=2, DEUS_RF_WIFI_INIT=3,
    DEUS_RF_STORAGE=4, DEUS_RF_MODE=5, DEUS_RF_AUTO_CONNECT=6,
    DEUS_RF_WIFI_START=7, DEUS_RF_SCAN_START=8, DEUS_RF_SCAN_ACCEPTED=9
};
typedef struct {
    uint32_t magic, step, heap_bytes, stack_bytes, check;
} deus_wifi_rf_trace_v1_t;
static inline uint32_t deus_rf_trace_check(uint32_t step,uint32_t heap,uint32_t stack)
{
    return DEUS_RF_TRACE_MAGIC ^ (step * UINT32_C(0x9E3779B9)) ^
           (heap * UINT32_C(0x85EBCA6B)) ^ (stack * UINT32_C(0xC2B2AE35));
}
static inline int deus_rf_trace_valid(const deus_wifi_rf_trace_v1_t *r)
{
    return r && r->magic==DEUS_RF_TRACE_MAGIC &&
           r->step>=DEUS_RF_TCPIP &&
#if defined(DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE)
           r->step<=73u &&
#elif defined(DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE)
           r->step<=67u &&
#elif defined(DEUS_WIFI_SERVICE_V3_ENABLE)
           r->step<=58u &&
#elif defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE)
           r->step<=35u &&
#elif defined(DEUS_WIFI_WEB_V0_ENABLE)
           r->step<=29u &&
#else
           r->step<=DEUS_RF_SCAN_ACCEPTED &&
#endif
           r->check==deus_rf_trace_check(r->step,r->heap_bytes,r->stack_bytes);
}
static inline uint32_t deus_rf_trace_status(uint32_t reason,const deus_wifi_rf_trace_v1_t *r)
{
    uint32_t valid=(uint32_t)deus_rf_trace_valid(r);
    return UINT32_C(0xD6000000) | ((reason&255u)<<16) |
           (valid ? (r->step<<8)|1u : 0u);
}
static inline uint32_t deus_rf_trace_metrics(const deus_wifi_rf_trace_v1_t *r)
{
    uint32_t heap,stack;
    if(!deus_rf_trace_valid(r))return 0u;
    heap=r->heap_bytes>65535u?65535u:r->heap_bytes;
    stack=r->stack_bytes/16u;
    if(stack>255u)stack=255u;
    return UINT32_C(0xD7000000)|(heap<<8)|stack;
}
#endif
