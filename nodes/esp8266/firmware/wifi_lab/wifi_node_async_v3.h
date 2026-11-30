/* V3: one permanent network owner, one UART owner. No SDK in UART callbacks.
 * The frozen DNL worker owns all session, sequence and replay decisions.
 * A deferred command is committed only when its original operation returns. */
#ifndef DEUS_WIFI_NODE_ASYNC_V3_H
#define DEUS_WIFI_NODE_ASYNC_V3_H
#include "wifi_node_dispatch_v0.h"
#if defined(DEUS_WIFI_SERVICE_V3_ENABLE)
#if !defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE) || !defined(DEUS_WIFI_STA_OPEN_V1_ENABLE) || !defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE)
#error "V3 requires Service Word, STA and pairing"
#endif
#define DEUS_WIFI_DEFERRED 18
typedef void (*deus_wifi_lock_v3_t)(void *);
typedef struct {
    deus_wifi_scan_v0_t scan;
    deus_wifi_sta_snapshot_v1_t sta;
    uint8_t pair_state,pair_words;
    uint32_t pair_value;
} deus_wifi_snapshot_v3_t;
typedef struct {
    uint8_t kind,op,index;
    uint32_t value,now;
} deus_wifi_job_v3_t;
typedef struct {
    uint32_t submitted,completed,abandoned,rejected,worker_steps;
    uint32_t phase,op,phase_since_ms,heap_bytes,stack_bytes;
} deus_wifi_diag_v3_t;
typedef struct {
    deus_wifi_node_dispatch_v0_t *rt;
    deus_wifi_node_ops_v0_t net;
    deus_wifi_lock_v3_t lock,unlock;
    void *lock_ctx;
    deus_wifi_snapshot_v3_t published,result;
    deus_wifi_job_v3_t job;
    deus_wifi_diag_v3_t diag;
    int job_ok;
    uint32_t job_value;
    uint8_t slot,revoke,abandon,available;
    /* UART task exclusively owns these fields. */
    uint8_t pending[DNL_MAX_FRAME],pending_len,completing,scan_reads,pre_scan_state;
} deus_wifi_async_v3_t;
void deus_wifi_async_v3_init(deus_wifi_async_v3_t *,deus_wifi_node_dispatch_v0_t *,
    const deus_wifi_node_ops_v0_t *,deus_wifi_lock_v3_t,deus_wifi_lock_v3_t,void *);
void deus_wifi_async_v3_available(deus_wifi_async_v3_t *,int);
int deus_wifi_async_v3_process(deus_wifi_async_v3_t *,const uint8_t *,size_t,uint32_t,
    uint8_t *,size_t,size_t *);
int deus_wifi_async_v3_feed(deus_wifi_async_v3_t *,uint8_t,uint32_t,uint8_t *,size_t,size_t *);
int deus_wifi_async_v3_uart_poll(deus_wifi_async_v3_t *,uint32_t,uint8_t *,size_t,size_t *);
/* Only the permanent network task calls worker_step and metrics. */
void deus_wifi_async_v3_worker_step(deus_wifi_async_v3_t *,uint32_t);
void deus_wifi_async_v3_metrics(deus_wifi_async_v3_t *,uint32_t,uint32_t);
void deus_wifi_async_v3_diag(deus_wifi_async_v3_t *,deus_wifi_diag_v3_t *);
#endif
#endif
