/* Pure bounded wrapper: preserve frozen DNL worker state and wire rules. */
#include "wifi_node_dispatch_v0.h"
#ifdef DEUS_WIFI_SERVICE_V3_ENABLE
#include "wifi_node_async_v3.h"
#ifndef DEUS_NODE_SERVICE_WORD_V0_ENABLE
#error "V3 requires Service Word"
#endif
#endif
#include <string.h>

static int is_wifi(uint8_t type)
{
#ifdef DEUS_NODE_SERVICE_WORD_V0_ENABLE
    if(type==DEUS_SVC_WORD_OP)return 1;
#elif defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE)
    if(DEUS_WIFI_WEB_OPCODE(type))return 1;
#endif
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    return type>=DEUS_WIFI_CMD_CAPS &&
           type<=DEUS_WIFI_CMD_STA_DISCONNECT;
#else
    return type>=DEUS_WIFI_CMD_CAPS &&
           type<=DEUS_WIFI_CMD_SCAN_AP_PAGE;
#endif
}
static uint32_t r32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) |
           ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static int ops_ready(const deus_wifi_node_dispatch_v0_t *rt)
{
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    return rt->ops.start_scan && rt->ops.poll && rt->ops.snapshot &&
           rt->ops.open_join && rt->ops.open_leave && rt->ops.sta_snapshot;
#else
    return rt->ops.start_scan && rt->ops.poll && rt->ops.snapshot;
#endif
}
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
static void store_u32(uint8_t *buf, uint32_t value)
{
    buf[0]=(uint8_t)value;buf[1]=(uint8_t)(value>>8);
    buf[2]=(uint8_t)(value>>16);buf[3]=(uint8_t)(value>>24);
}
static void make_sta_reply(const dnl_frame_t *req,uint8_t type,
                           const deus_wifi_sta_snapshot_v1_t *s,
                           dnl_frame_t *out)
{
    memset(out,0,sizeof(*out));
    out->type=type;
    out->session_id=req->session_id;
    out->sequence=req->sequence;
    out->payload[0]=(uint8_t)s->state;
    out->payload_length=5u;
    store_u32(out->payload+1,s->generation);
    if (type==DEUS_WIFI_REPLY_STA_STATUS) {
        out->payload_length=21u; /* max DNL payload24, never passwords */
        store_u32(out->payload+5,(uint32_t)s->last_error);
        store_u32(out->payload+9,s->ipv4);
        store_u32(out->payload+13,s->netmask);
        store_u32(out->payload+17,s->gateway);
    }
}
#endif
static void reply_error(const dnl_frame_t *request, uint8_t err,
                        dnl_frame_t *reply)
{
    memset(reply,0,sizeof(*reply));
    reply->type=DNL_ERROR;
    reply->sequence=request->sequence;
    reply->session_id=request->session_id;
    reply->payload_length=2u;
    reply->payload[0]=err;
    reply->payload[1]=request->type;
}
void deus_wifi_node_dispatch_v0_init(deus_wifi_node_dispatch_v0_t *rt,
                                    const deus_wifi_node_ops_v0_t *ops)
{
    if (!rt) return;
    memset(rt,0,sizeof(*rt));
    dnl_worker_init(&rt->worker);
    dnl_stream_init(&rt->stream);
    if (ops) rt->ops=*ops;
}
int deus_wifi_node_dispatch_v0_process(deus_wifi_node_dispatch_v0_t *rt,
    const uint8_t *raw, size_t length, uint32_t now_ms,
    uint8_t *out, size_t cap, size_t *out_length)
{
    dnl_frame_t request,response;
    deus_wifi_scan_v0_t snapshot;
    dnl_worker_t *worker;
    size_t emitted=0u;
    uint16_t last_sequence;
    int rc;
#ifdef DEUS_WIFI_SERVICE_V3_ENABLE
    int action;
#define ACTION(expr) (action=(expr))
#define DEFER_ACTION() do { if(action<0)return DEUS_WIFI_DEFERRED; } while(0)
#else
#define ACTION(expr) (expr)
#define DEFER_ACTION() ((void)0)
#endif

    if (!rt || !raw || !out || !out_length)
        return DNL_BAD_ARGUMENT;
    *out_length=0u;
    if (dnl_decode(raw,length,&request)!=DNL_OK)
        return DNL_DROP;
    worker=&rt->worker;

    /* DNL_HELLO always belongs to the frozen worker. An identical HELLO
     * replay yields its already-cached ACK; a fresh challenge resets
     * worker sequence and Wi-Fi scan visibility, but NOT the RF device.
     */
    if (request.type==DNL_HELLO) {
        uint32_t previous=worker->session_id;
        rc=dnl_worker_process(worker,raw,length,out,cap,out_length);
        if (rc==DNL_OK && *out_length &&
            worker->session_id!=previous) {
            rt->owned_generation=0u;
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
            if(rt->ops.web_session_changed)rt->ops.web_session_changed(rt->ops.context);
#endif
#ifdef DEUS_NODE_RAM_V0_ENABLE
            deus_node_ram_v0_clear(&rt->ram);
#endif
        }
        return rc;
    }

    /* Missing ESP SDK callbacks = no advertised Wi-Fi capability.
     * Legacy worker rejects 0x05..0x08 with its UNSUPPORTED error and
     * retains exactly its own duplicate/sequence semantics.
     */
    if ((!is_wifi(request.type) || !ops_ready(rt))
#ifdef DEUS_NODE_RAM_V0_ENABLE
        && !(request.type>=DEUS_RAM_CAPS && request.type<=DEUS_RAM_CRC32)
#endif
        ) return dnl_worker_process(worker,raw,length,out,cap,out_length);

    if (worker->session_id==0u ||
        request.session_id!=worker->session_id)
        return DNL_DROP;

    /* Same idempotent replay discipline as frozen DNL worker, shared
     * across legacy packets and new Wi-Fi packets. NEVER rerun RF work.
     */
    if (request.sequence==worker->highest_sequence &&
        worker->has_last) {
        if (length==worker->last_request_length &&
            memcmp(raw,worker->last_request,length)==0) {
            if (cap<worker->last_reply_length)
                return DNL_OUTPUT_TOO_SMALL;
            memcpy(out,worker->last_reply,worker->last_reply_length);
            *out_length=worker->last_reply_length;
            return DNL_OK;
        }
        reply_error(&request,DNL_ERR_BAD_SEQUENCE,&response);
        return dnl_encode(&response,out,cap,out_length);
    }
    if (request.sequence<=worker->highest_sequence)
        return DNL_DROP;
    last_sequence=worker->highest_sequence;
    if ((uint32_t)request.sequence!=(uint32_t)last_sequence+1u) {
        reply_error(&request,DNL_ERR_BAD_SEQUENCE,&response);
        return dnl_encode(&response,out,cap,out_length);
    }

    /* A single fixed-size reservation before invoking the SDK prevents
     * output-buffer failure AFTER a scan was started. Guard even short
     * CAPS/STATUS requests to make all Wi-Fi mutations transactional.
     */
    if (cap<DNL_MAX_FRAME)
        return DNL_OUTPUT_TOO_SMALL;

    memset(&snapshot,0,sizeof(snapshot));
#ifdef DEUS_NODE_RAM_V0_ENABLE
    if (request.type>=DEUS_RAM_CAPS && request.type<=DEUS_RAM_CRC32) {
        deus_node_ram_v0_execute(&rt->ram,&request,&response);
    } else
#endif
#ifdef DEUS_NODE_SERVICE_WORD_V0_ENABLE
    if(request.type==DEUS_SVC_WORD_OP){
        uint8_t selector=0u,op=0u,i=255u,state=0u,words=0u;
        uint32_t word=0u,value=0u;
        if(request.payload_length!=DEUS_SVC_WORD_BYTES||
           !deus_service_word_valid(request.payload[5],request.payload[4],r32(request.payload)))
            reply_error(&request,DNL_ERR_BAD_PAYLOAD,&response);
        else {
            selector=request.payload[4];word=r32(request.payload);
            #ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
            if(request.payload[5]==DEUS_SVC_DASHBOARD){op=DEUS_WIFI_DASH_WORKER_OP;i=selector;}else
            #endif
            if(selector<8u){op=DEUS_WIFI_CMD_WEB_PUT;i=selector;}
            else if(selector<16u){op=DEUS_WIFI_CMD_WEB_GET;i=(uint8_t)(selector-8u);}
            else {
                static const uint8_t method[]={DEUS_WIFI_CMD_WEB_PREPARE,DEUS_WIFI_CMD_WEB_START,
                    DEUS_WIFI_CMD_WEB_STATUS,DEUS_WIFI_CMD_WEB_STOP};
                op=method[selector-16u];
            }
            if(!rt->ops.web_request||!rt->ops.web_session_changed)
                reply_error(&request,DNL_ERR_UNSUPPORTED,&response);
            else if(ACTION(rt->ops.web_request(rt->ops.context,op,i,word,now_ms,&state,&words,&value))<=0){
                DEFER_ACTION();reply_error(&request,DNL_ERR_NOT_READY,&response);
            }else {
                memset(&response,0,sizeof response);response.type=(uint8_t)(DEUS_SVC_WORD_OP|0x80u);
                response.session_id=request.session_id;response.sequence=request.sequence;
                response.payload_length=DEUS_SVC_REPLY_BYTES;
                response.payload[0]=request.payload[5];response.payload[1]=selector;
                response.payload[2]=state;response.payload[3]=words;
                response.payload[4]=(uint8_t)value;response.payload[5]=(uint8_t)(value>>8);
                response.payload[6]=(uint8_t)(value>>16);response.payload[7]=(uint8_t)(value>>24);
            }
        }
    }else
#elif defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE)
    if(DEUS_WIFI_WEB_OPCODE(request.type)){
        uint8_t i=255u,state=0u,words=0u;
        uint32_t word=0u,value=0u;
        const uint8_t op=request.type;
        int valid=0;
        if(op==DEUS_WIFI_CMD_WEB_PUT){
            if(request.payload_length==5u&&request.payload[4]<8u){
                i=request.payload[4];word=r32(request.payload);valid=1;
            }
        }else if(op==DEUS_WIFI_CMD_WEB_GET){
            if(request.payload_length==1u&&request.payload[0]<8u){i=request.payload[0];valid=1;}
        }else valid=request.payload_length==0u;
        if(!valid)reply_error(&request,DNL_ERR_BAD_PAYLOAD,&response);
        else if(!rt->ops.web_request||!rt->ops.web_session_changed)
            reply_error(&request,DNL_ERR_UNSUPPORTED,&response);
        else if(!rt->ops.web_request(rt->ops.context,op,i,word,now_ms,&state,&words,&value))
            reply_error(&request,DNL_ERR_NOT_READY,&response);
        else{
            memset(&response,0,sizeof(response));response.type=(uint8_t)(op|0x80u);
            response.session_id=request.session_id;response.sequence=request.sequence;
            response.payload_length=DEUS_WIFI_WEB_REPLY_BYTES;
            response.payload[0]=DEUS_WIFI_WEB_VERSION;response.payload[1]=state;
            response.payload[2]=words;response.payload[3]=i;
            response.payload[4]=(uint8_t)value;response.payload[5]=(uint8_t)(value>>8);
            response.payload[6]=(uint8_t)(value>>16);response.payload[7]=(uint8_t)(value>>24);
        }
    }else
#endif
    if (request.type==DEUS_WIFI_CMD_SCAN_START) {
        if (request.payload_length!=0u) {
            reply_error(&request,DNL_ERR_BAD_PAYLOAD,&response);
        } else {
            rt->ops.snapshot(rt->ops.context,&snapshot);
            if (snapshot.state==DEUS_WIFI_SCANNING) {
                reply_error(&request,DNL_ERR_BUSY,&response);
            } else if (ACTION(rt->ops.start_scan(rt->ops.context,now_ms))<=0) {
                DEFER_ACTION();
                /* No auto-retries: an unsuccessful scan start consumes
                 * this sequence and its same-seq retries return cached
                 * errors rather than issuing a second radio command.
                 */
                reply_error(&request,DNL_ERR_NOT_READY,&response);
            } else {
                rt->ops.snapshot(rt->ops.context,&snapshot);
                if (deus_wifi_ext_make_start_ack_v0(
                        &request,&snapshot,&response)!=DEUS_WIFI_EXT_OK) {
                    reply_error(&request,DNL_ERR_NOT_READY,&response);
                } else {
                    rt->owned_generation=snapshot.generation;
                }
            }
        }
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    } else if (request.type==DEUS_WIFI_CMD_STA_OPEN_JOIN) {
        deus_wifi_sta_snapshot_v1_t station;
        if (request.payload_length!=5u ||
            request.payload[4]>=DEUS_ESP_WIFI_SCAN_MAX_APS) {
            reply_error(&request,DNL_ERR_BAD_PAYLOAD,&response);
        } else if (rt->owned_generation==0u ||
                   r32(request.payload)!=rt->owned_generation) {
            reply_error(&request,DNL_ERR_NOT_READY,&response);
        } else if (ACTION(rt->ops.open_join(rt->ops.context,
                                      rt->owned_generation,
                                      request.payload[4],now_ms))<=0) {
            DEFER_ACTION();
            /* Only an OPEN network from this session's completed scan
             * may enter SDK RAM-only STA. No WPA credentials on DNL. */
            reply_error(&request,DNL_ERR_NOT_READY,&response);
        } else {
            rt->ops.sta_snapshot(rt->ops.context,&station);
            make_sta_reply(&request,DEUS_WIFI_REPLY_STA_OPEN_JOIN,
                           &station,&response);
        }
    } else if (request.type==DEUS_WIFI_CMD_STA_STATUS) {
        deus_wifi_sta_snapshot_v1_t station;
        if (request.payload_length!=0u) {
            reply_error(&request,DNL_ERR_BAD_PAYLOAD,&response);
        } else {
            rt->ops.sta_snapshot(rt->ops.context,&station);
            make_sta_reply(&request,DEUS_WIFI_REPLY_STA_STATUS,
                           &station,&response);
        }
    } else if (request.type==DEUS_WIFI_CMD_STA_DISCONNECT) {
        deus_wifi_sta_snapshot_v1_t station;
        if (request.payload_length!=0u) {
            reply_error(&request,DNL_ERR_BAD_PAYLOAD,&response);
        } else if (ACTION(rt->ops.open_leave(rt->ops.context))<=0) {
            DEFER_ACTION();
            reply_error(&request,DNL_ERR_NOT_READY,&response);
        } else {
            rt->ops.sta_snapshot(rt->ops.context,&station);
            make_sta_reply(&request,DEUS_WIFI_REPLY_STA_DISCONNECT,
                           &station,&response);
        }
#endif
    } else if (request.type==DEUS_WIFI_CMD_SCAN_AP_PAGE &&
               request.payload_length==6u &&
               (rt->owned_generation==0u ||
                r32(request.payload)!=rt->owned_generation)) {
        reply_error(&request,DNL_ERR_NOT_READY,&response);
    } else {
        /* CAPS does not require radio startup; STATUS/PAGE are snapshots.
         * INVALID payloads receive frozen DNL error with same seq/type.
         */
        rt->ops.snapshot(rt->ops.context,&snapshot);
        rc=deus_wifi_ext_respond_snapshot_v0(
            &request,&snapshot,&response);
        if (rc==DEUS_WIFI_EXT_BAD_MESSAGE) {
            reply_error(&request,DNL_ERR_BAD_PAYLOAD,&response);
        } else if (rc!=DEUS_WIFI_EXT_OK) {
            reply_error(&request,DNL_ERR_NOT_READY,&response);
        }
    }

    rc=dnl_encode(&response,out,cap,&emitted);
    if (rc!=DNL_OK)
        return rc;

    /* Commit only after successful encode. Caller owns UART delivery;
     * byte-identical retries of an acknowledged transport failure MUST
     * return cache, not repeat non-idempotent SDK scan calls.
     */
    memcpy(worker->last_request,raw,length);
    worker->last_request_length=(uint8_t)length;
    memcpy(worker->last_reply,out,emitted);
    worker->last_reply_length=(uint8_t)emitted;
    worker->has_last=1u;
    worker->highest_sequence=request.sequence;
    *out_length=emitted;
    return DNL_OK;
}
#undef ACTION
#undef DEFER_ACTION
int deus_wifi_node_dispatch_v0_feed(deus_wifi_node_dispatch_v0_t *rt,
    uint8_t byte,uint32_t now_ms,uint8_t *out,size_t cap,size_t *out_length)
{
    dnl_frame_t frame;
    uint8_t raw[DNL_MAX_FRAME];
    size_t len=0u;
    int rc;
    if (!rt || !out || !out_length)return DNL_BAD_ARGUMENT;
    *out_length=0u;
    rc=dnl_stream_feed(&rt->stream,byte,now_ms,&frame);
    if (rc!=DNL_OK) {
        if (rc==DNL_DROP && rt->invalid_bytes!=UINT32_MAX)
            ++rt->invalid_bytes;
        return rc;
    }
    if (rt->frames_received!=UINT32_MAX) ++rt->frames_received;
    rc=dnl_encode(&frame,raw,sizeof(raw),&len);
    if (rc!=DNL_OK) return rc;
    rc=deus_wifi_node_dispatch_v0_process(
        rt,raw,len,now_ms,out,cap,out_length);
    if (rc==DNL_OK && *out_length &&
        rt->frames_replied!=UINT32_MAX)
        ++rt->frames_replied;
    return rc;
}
void deus_wifi_node_dispatch_v0_poll(deus_wifi_node_dispatch_v0_t *rt,
                                     uint32_t now_ms)
{
    if (rt && rt->ops.poll)
        rt->ops.poll(rt->ops.context,now_ms);
}
