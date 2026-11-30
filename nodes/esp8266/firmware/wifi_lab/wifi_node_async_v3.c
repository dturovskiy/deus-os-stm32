#include "wifi_node_async_v3.h"
#ifdef DEUS_WIFI_SERVICE_V3_ENABLE
#include <string.h>
enum {SLOT_IDLE,SLOT_QUEUED,SLOT_RUNNING,SLOT_DONE};
enum {JOB_SCAN=1,JOB_JOIN,JOB_LEAVE,JOB_WEB};
enum {PHASE_IDLE,PHASE_REVOKE,PHASE_COMMAND,PHASE_POLL,PHASE_SNAPSHOT};
static void enter(deus_wifi_async_v3_t *a){a->lock(a->lock_ctx);}
static void exit_lock(deus_wifi_async_v3_t *a){a->unlock(a->lock_ctx);}
static void inc(uint32_t *v){if(*v!=UINT32_MAX)++*v;}
static void capture(deus_wifi_async_v3_t *a,deus_wifi_snapshot_v3_t *s)
{
    memset(s,0,sizeof *s);
    a->net.snapshot(a->net.context,&s->scan);
    a->net.sta_snapshot(a->net.context,&s->sta);
    (void)a->net.web_request(a->net.context,DEUS_WIFI_CMD_WEB_STATUS,255u,0u,0u,
        &s->pair_state,&s->pair_words,&s->pair_value);
}
static int enqueue(deus_wifi_async_v3_t *a,uint8_t kind,uint8_t op,uint8_t index,uint32_t value,uint32_t now)
{
    int rc;
    enter(a);
    if(a->completing){
        rc=a->slot==SLOT_DONE&&a->job.kind==kind&&a->job.op==op&&
           a->job.index==index&&a->job.value==value?a->job_ok:0;
    }else if(!a->available||a->slot!=SLOT_IDLE||a->revoke){
        inc(&a->diag.rejected);rc=0;
    }else{
        a->job=(deus_wifi_job_v3_t){kind,op,index,value,now};
        a->slot=SLOT_QUEUED;inc(&a->diag.submitted);rc=-1;
    }
    exit_lock(a);return rc;
}
static int scan(void *p,uint32_t now){return enqueue(p,JOB_SCAN,0,0,0,now);}
static int join(void *p,uint32_t gen,uint8_t i,uint32_t now){return enqueue(p,JOB_JOIN,0,i,gen,now);}
static int leave(void *p){return enqueue(p,JOB_LEAVE,0,0,0,0);}
static void snap(void *p,deus_wifi_scan_v0_t *s)
{
    deus_wifi_async_v3_t *a=p;
    if(!s)return;
    enter(a);
    /* A completion's first SCAN_START snapshot must still pass the
       original preflight. Subsequent snapshot is the actual result. */
    if(a->completing&&a->job.kind==JOB_SCAN&&a->scan_reads++==0u){
        *s=a->result.scan;
        s->state=(deus_wifi_scan_state_v0_t)a->pre_scan_state;
    }else {
        *s=a->completing?a->result.scan:a->published.scan;
        if(!a->completing)a->pre_scan_state=(uint8_t)s->state;
    }
    /* D8 is live BENCH telemetry, only when no scan has ever run and
       the scan service has no actual error. Preserve cold D6 and scan errors.
       stage:8, minimum free heap /256:8, minimum free task stack /16:8. */
    if(!a->completing&&!s->generation&&(s->state==DEUS_WIFI_OFF||s->state==DEUS_WIFI_READY)){
        uint32_t stage=deus_wifi_v3_last_stage();
        uint32_t heap=a->diag.heap_bytes/256u,stack=a->diag.stack_bytes/16u;
        if(stage)s->last_error=(int32_t)(UINT32_C(0xD8000000)|((stage&255u)<<16)|
            ((heap>255u?255u:heap)<<8)|(stack>255u?255u:stack));
    }
    exit_lock(a);
}
static void sta(void *p,deus_wifi_sta_snapshot_v1_t *s)
{
    deus_wifi_async_v3_t *a=p;
    if(!s)return;
    enter(a);*s=a->completing?a->result.sta:a->published.sta;exit_lock(a);
}
static int web(void *p,uint8_t op,uint8_t i,uint32_t word,uint32_t now,uint8_t *state,uint8_t *words,uint32_t *value)
{
    deus_wifi_async_v3_t *a=p;int rc;
    if(op==DEUS_WIFI_CMD_WEB_STATUS){
        enter(a);*state=a->published.pair_state;*words=a->published.pair_words;*value=a->published.pair_value;
        exit_lock(a);return 1;
    }
    rc=enqueue(a,JOB_WEB,op,i,word,now);
    if(a->completing){
        enter(a);*state=a->result.pair_state;*words=a->result.pair_words;*value=a->job_value;exit_lock(a);
    }
    return rc;
}
static void session_changed(void *p)
{
    deus_wifi_async_v3_t *a=p;
    enter(a);
    a->pending_len=0;
    if(a->slot==SLOT_RUNNING){a->abandon=1;inc(&a->diag.abandoned);}
    else if(a->slot!=SLOT_IDLE){a->slot=SLOT_IDLE;inc(&a->diag.abandoned);}
    /* A startup HELLO must not race a cold initial pair PUT. There is
     * nothing to revoke before any admitted network operation. */
    if(a->diag.submitted!=0u)a->revoke=1;
    exit_lock(a);
}
static void noop_poll(void *p,uint32_t now){(void)p;(void)now;}
void deus_wifi_async_v3_init(deus_wifi_async_v3_t *a,deus_wifi_node_dispatch_v0_t *rt,
    const deus_wifi_node_ops_v0_t *net,deus_wifi_lock_v3_t lock,deus_wifi_lock_v3_t unlock,void *ctx)
{
    deus_wifi_node_ops_v0_t ops={0};
    memset(a,0,sizeof *a);a->rt=rt;a->net=*net;a->lock=lock;a->unlock=unlock;a->lock_ctx=ctx;
    /* Initial in-memory snapshots only, before task creation. */
    capture(a,&a->published);
    ops.context=a;ops.start_scan=scan;ops.poll=noop_poll;ops.snapshot=snap;
    ops.open_join=join;ops.open_leave=leave;ops.sta_snapshot=sta;
    ops.web_request=web;ops.web_session_changed=session_changed;
    deus_wifi_node_dispatch_v0_init(rt,&ops);
}
void deus_wifi_async_v3_available(deus_wifi_async_v3_t *a,int available)
{enter(a);a->available=(uint8_t)(available!=0);exit_lock(a);}
int deus_wifi_async_v3_process(deus_wifi_async_v3_t *a,const uint8_t *raw,size_t n,uint32_t now,
    uint8_t *out,size_t cap,size_t *len)
{
    dnl_frame_t f;int rc;
    if(!a||!raw||!out||!len)return DNL_BAD_ARGUMENT;
    *len=0;
    if(dnl_decode(raw,n,&f)!=DNL_OK)return DNL_DROP;
    /* Frozen stop-and-wait: while a command is deferred, no later
       non-HELLO sequence can overtake it. Retries are not re-enqueued. */
    if(a->pending_len&&f.type!=DNL_HELLO)return DNL_DROP;
    rc=deus_wifi_node_dispatch_v0_process(a->rt,raw,n,now,out,cap,len);
    if(rc==DEUS_WIFI_DEFERRED){
        memcpy(a->pending,raw,n);a->pending_len=(uint8_t)n;
    }
    return rc;
}
int deus_wifi_async_v3_feed(deus_wifi_async_v3_t *a,uint8_t b,uint32_t now,uint8_t *out,size_t cap,size_t *len)
{
    dnl_frame_t f;uint8_t raw[DNL_MAX_FRAME];size_t n;int rc;
    if(!a||!out||!len)return DNL_BAD_ARGUMENT;
    *len=0;
    rc=dnl_stream_feed(&a->rt->stream,b,now,&f);
    if(rc!=DNL_OK){if(rc==DNL_DROP)inc(&a->rt->invalid_bytes);return rc;}
    inc(&a->rt->frames_received);
    if(dnl_encode(&f,raw,sizeof raw,&n)!=DNL_OK)return DNL_DROP;
    rc=deus_wifi_async_v3_process(a,raw,n,now,out,cap,len);
    if(rc==DNL_OK&&*len)inc(&a->rt->frames_replied);
    return rc;
}
int deus_wifi_async_v3_uart_poll(deus_wifi_async_v3_t *a,uint32_t now,uint8_t *out,size_t cap,size_t *len)
{
    int ready,rc;
    if(!a||!out||!len)return DNL_BAD_ARGUMENT;
    *len=0;
    if(!a->pending_len)return DNL_DROP;
    enter(a);ready=a->slot==SLOT_DONE;exit_lock(a);
    if(!ready)return DNL_DROP;
    if(cap<DNL_MAX_FRAME)return DNL_OUTPUT_TOO_SMALL;
    a->completing=1;a->scan_reads=0;
    rc=deus_wifi_node_dispatch_v0_process(a->rt,a->pending,a->pending_len,now,out,cap,len);
    a->completing=0;a->pending_len=0;
    enter(a);a->slot=SLOT_IDLE;exit_lock(a);
    if(rc==DNL_OK&&*len)inc(&a->rt->frames_replied);
    return rc;
}
static void phase(deus_wifi_async_v3_t *a,uint32_t p,uint32_t op,uint32_t now)
{enter(a);a->diag.phase=p;a->diag.op=op;a->diag.phase_since_ms=now;exit_lock(a);}
void deus_wifi_async_v3_worker_step(deus_wifi_async_v3_t *a,uint32_t now)
{
    deus_wifi_job_v3_t j={0};deus_wifi_snapshot_v3_t s;
    uint8_t revoke,run=0,state=0,words=0;uint32_t value=0;int ok=0;
    enter(a);
    revoke=a->revoke;a->revoke=0;
    if(!revoke&&a->slot==SLOT_QUEUED){j=a->job;a->slot=SLOT_RUNNING;run=1;}
    exit_lock(a);
    if(revoke){phase(a,PHASE_REVOKE,0,now);a->net.web_session_changed(a->net.context);}
    if(run){
        phase(a,PHASE_COMMAND,j.kind==JOB_WEB?j.op:j.kind,now);
        switch(j.kind){
        case JOB_SCAN:ok=a->net.start_scan(a->net.context,now);break;
        case JOB_JOIN:ok=a->net.open_join(a->net.context,j.value,j.index,now);break;
        case JOB_LEAVE:ok=a->net.open_leave(a->net.context);break;
        case JOB_WEB:ok=a->net.web_request(a->net.context,j.op,j.index,j.value,now,&state,&words,&value);break;
        default:break;
        }
        phase(a,PHASE_SNAPSHOT,0,now);capture(a,&s);
        enter(a);
        a->published=s;inc(&a->diag.completed);
        if(a->abandon){a->abandon=0;a->slot=SLOT_IDLE;}
        else{a->result=s;a->result.pair_state=state;a->result.pair_words=words;
             a->job_value=value;a->job_ok=ok>0;a->slot=SLOT_DONE;}
        exit_lock(a);
    }
    phase(a,PHASE_POLL,0,now);a->net.poll(a->net.context,now);
    phase(a,PHASE_SNAPSHOT,0,now);capture(a,&s);
    enter(a);a->published=s;inc(&a->diag.worker_steps);a->diag.phase=PHASE_IDLE;a->diag.phase_since_ms=now;exit_lock(a);
}
void deus_wifi_async_v3_metrics(deus_wifi_async_v3_t *a,uint32_t heap,uint32_t stack)
{enter(a);a->diag.heap_bytes=heap;a->diag.stack_bytes=stack;exit_lock(a);}
void deus_wifi_async_v3_diag(deus_wifi_async_v3_t *a,deus_wifi_diag_v3_t *out)
{if(out){enter(a);*out=a->diag;exit_lock(a);}}
#endif
