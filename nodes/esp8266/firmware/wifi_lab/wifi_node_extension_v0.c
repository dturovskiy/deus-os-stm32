/* Pure no-heap Node Link Wi-Fi extension codec; NOT in installed firmware.
 * Snapshot-only; never initiates scans, traffic, UART, RF or power changes.
 */
#include "wifi_node_extension_v0.h"
#include <string.h>
#if defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE) && defined(DEUS_WIFI_DASHBOARD_V1_ENABLE)
/* One bounded validator shared by STM32 command/codec and ESP dispatcher. */
__attribute__((noinline)) int deus_service_word_valid(uint8_t service,uint8_t selector,uint32_t word)
{
    if(service==DEUS_SVC_DASHBOARD)return deus_dashboard_service_word_valid(selector,word);
    return service==DEUS_SVC_SETUP&&selector<=DEUS_SVC_SETUP_LAST&&(selector<8u||!word);
}
#endif

static void wr32(uint8_t *p, uint32_t v)
{
    p[0]=(uint8_t)v;
    p[1]=(uint8_t)(v>>8);
    p[2]=(uint8_t)(v>>16);
    p[3]=(uint8_t)(v>>24);
}
static uint32_t rd32(const uint8_t *p)
{
    return ((uint32_t)p[0]) | ((uint32_t)p[1]<<8) |
           ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static int command_known(uint8_t command)
{
#ifdef DEUS_NODE_SERVICE_WORD_V0_ENABLE
    if(command==DEUS_SVC_WORD_OP)return 1;
#endif
#if defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE) && !defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE)
    if(DEUS_WIFI_WEB_OPCODE(command))return 1;
#endif
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    return command>=DEUS_WIFI_CMD_CAPS &&
           command<=DEUS_WIFI_CMD_STA_DISCONNECT;
#else
    return command>=DEUS_WIFI_CMD_CAPS &&
           command<=DEUS_WIFI_CMD_SCAN_AP_PAGE;
#endif
}
static int request_valid(const dnl_frame_t *r)
{
    if (r==0 || r->session_id==0u || r->sequence==0u ||
        !command_known(r->type)) return 0;
#ifdef DEUS_NODE_SERVICE_WORD_V0_ENABLE
    if(r->type==DEUS_SVC_WORD_OP)
        return r->payload_length==DEUS_SVC_WORD_BYTES&&deus_service_word_valid(r->payload[5],r->payload[4],rd32(r->payload));
#endif
#if defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE) && !defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE)
    if(DEUS_WIFI_WEB_OPCODE(r->type)){
        if(r->type==DEUS_WIFI_CMD_WEB_PUT)return r->payload_length==5u&&r->payload[4]<8u;
        if(r->type==DEUS_WIFI_CMD_WEB_GET)return r->payload_length==1u&&r->payload[0]<8u;
        return r->payload_length==0u;
    }
#endif
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    if (r->type==DEUS_WIFI_CMD_STA_OPEN_JOIN)
        return r->payload_length==5u &&
               rd32(r->payload)!=0u &&
               r->payload[4]<DEUS_WIFI_EXT_MAX_APS;
    if (r->type==DEUS_WIFI_CMD_STA_STATUS ||
        r->type==DEUS_WIFI_CMD_STA_DISCONNECT)
        return r->payload_length==0u;
#endif
    if (r->type!=DEUS_WIFI_CMD_SCAN_AP_PAGE)
        return r->payload_length==0u;
    return r->payload_length==6u &&
           rd32(r->payload)!=0u &&
           r->payload[4]<DEUS_WIFI_EXT_MAX_APS &&
           r->payload[5]<=DEUS_WIFI_EXT_MAX_SSID;
}
static int snapshot_valid(const deus_wifi_scan_v0_t *s)
{
    /* DEUS_WIFI_OFF is zero; enum state cannot be negative on the
     * supported target, so a redundant lower bound triggers GCC 15
     * -Wtype-limits under the required -Werror toolchain. Keep the
     * meaningful upper-bound and count/truncation checks unchanged. */
    return s!=0 && s->state<=DEUS_WIFI_ERROR &&
           s->count<=DEUS_WIFI_EXT_MAX_APS && s->truncated<=1u;
}
static void prepare_reply(const dnl_frame_t *request,
                          uint8_t response_type, dnl_frame_t *reply)
{
    memset(reply,0,sizeof(*reply));
    reply->type=response_type;
    reply->sequence=request->sequence;
    reply->session_id=request->session_id;
}
static void write_status(const deus_wifi_scan_v0_t *scan,
                         dnl_frame_t *reply)
{
    reply->payload_length=DEUS_WIFI_EXT_STATUS_BYTES;
    wr32(reply->payload,scan->generation);
    reply->payload[4]=(uint8_t)scan->state;
    reply->payload[5]=scan->count;
    reply->payload[6]=scan->truncated;
    wr32(reply->payload+7,(uint32_t)scan->last_error);
}
static void error_reply(const dnl_frame_t *request, uint8_t code,
                        dnl_frame_t *response)
{
    prepare_reply(request,DNL_ERROR,response);
    response->payload_length=2u;
    response->payload[0]=code;
    response->payload[1]=request->type;
}
int deus_wifi_ext_make_request_v0(uint8_t command,uint16_t sequence,
    uint32_t session_id,uint32_t generation,uint8_t index,uint8_t offset,
    dnl_frame_t *out)
{
    dnl_frame_t next;
    if (out==0) return DEUS_WIFI_EXT_BAD_ARGUMENT;
    if (!command_known(command) || sequence==0u || session_id==0u)
        return DEUS_WIFI_EXT_BAD_MESSAGE;
#ifdef DEUS_NODE_SERVICE_WORD_V0_ENABLE
    if(command==DEUS_SVC_WORD_OP){
        if(!deus_service_word_valid(offset,index,generation))
            return DEUS_WIFI_EXT_BAD_MESSAGE;
    }else
#endif
#if defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE) && !defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE)
    if(DEUS_WIFI_WEB_OPCODE(command)){
        if(offset||((command==DEUS_WIFI_CMD_WEB_PUT||command==DEUS_WIFI_CMD_WEB_GET)?
           (index>=8u||(command==DEUS_WIFI_CMD_WEB_GET&&generation)):(generation||index)))
            return DEUS_WIFI_EXT_BAD_MESSAGE;
    }else
#endif
    if(command==DEUS_WIFI_CMD_SCAN_AP_PAGE){
        if(!generation||index>=DEUS_WIFI_EXT_MAX_APS||offset>DEUS_WIFI_EXT_MAX_SSID)
            return DEUS_WIFI_EXT_BAD_MESSAGE;
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    }else if(command==DEUS_WIFI_CMD_STA_OPEN_JOIN){
        if(!generation||index>=DEUS_WIFI_EXT_MAX_APS||offset)
            return DEUS_WIFI_EXT_BAD_MESSAGE;
#endif
    }else if(generation||index||offset)return DEUS_WIFI_EXT_BAD_MESSAGE;
    memset(&next,0,sizeof(next));
    next.type=command;next.sequence=sequence;next.session_id=session_id;
#ifdef DEUS_NODE_SERVICE_WORD_V0_ENABLE
    if(command==DEUS_SVC_WORD_OP){wr32(next.payload,generation);next.payload[4]=index;next.payload[5]=offset;next.payload_length=DEUS_SVC_WORD_BYTES;}else
#endif
    if(command==DEUS_WIFI_CMD_SCAN_AP_PAGE
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
       ||command==DEUS_WIFI_CMD_STA_OPEN_JOIN
#endif
#if defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE) && !defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE)
       ||command==DEUS_WIFI_CMD_WEB_PUT
#endif
    ){
        wr32(next.payload,generation);next.payload[4]=index;
        next.payload_length=5u;
        if(command==DEUS_WIFI_CMD_SCAN_AP_PAGE){next.payload[5]=offset;next.payload_length=6u;}
    }
#if defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE) && !defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE)
    else if(command==DEUS_WIFI_CMD_WEB_GET){next.payload[0]=index;next.payload_length=1u;}
#endif
    *out=next;
    return DEUS_WIFI_EXT_OK;
}
int deus_wifi_ext_respond_snapshot_v0(const dnl_frame_t *request,
    const deus_wifi_scan_v0_t *snapshot, dnl_frame_t *out)
{
    dnl_frame_t reply;
    uint8_t index,offset,length,page_length;
    if (request==0 || out==0)return DEUS_WIFI_EXT_BAD_ARGUMENT;
    if (!request_valid(request))return DEUS_WIFI_EXT_BAD_MESSAGE;
#ifdef DEUS_NODE_SERVICE_WORD_V0_ENABLE
    if(request->type==DEUS_SVC_WORD_OP)return DEUS_WIFI_EXT_ACTION_REQUIRED;
#endif
#if defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE) && !defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE)
    if(DEUS_WIFI_WEB_OPCODE(request->type))return DEUS_WIFI_EXT_ACTION_REQUIRED;
#endif
    if (request->type==DEUS_WIFI_CMD_SCAN_START
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
        || request->type>=DEUS_WIFI_CMD_STA_OPEN_JOIN
#endif
    )
        return DEUS_WIFI_EXT_ACTION_REQUIRED;
    if (request->type!=DEUS_WIFI_CMD_CAPS && !snapshot_valid(snapshot))
        return DEUS_WIFI_EXT_BAD_ARGUMENT;

    prepare_reply(request,(uint8_t)(request->type|0x80u),&reply);
    if (request->type==DEUS_WIFI_CMD_CAPS) {
        reply.payload_length=8u;
        reply.payload[0]=DEUS_WIFI_EXT_MAJOR;
        reply.payload[1]=DEUS_WIFI_EXT_MINOR;
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
        reply.payload[2]=3u; /* scan + BENCH open-only join, no passwords */
#else
        reply.payload[2]=1u; /* on-demand async scan, no join/credentials */
#endif
        reply.payload[3]=DEUS_WIFI_EXT_MAX_APS;
        reply.payload[4]=DEUS_WIFI_EXT_MAX_SSID;
        reply.payload[5]=DEUS_WIFI_EXT_PAGE_MAX;
        reply.payload[6]=DNL_MAX_FRAME;
        reply.payload[7]=0u;
    } else if (request->type==DEUS_WIFI_CMD_SCAN_STATUS) {
        write_status(snapshot,&reply);
    } else {
        if (snapshot->state==DEUS_WIFI_SCANNING) {
            error_reply(request,DNL_ERR_BUSY,&reply);
        } else if (snapshot->state!=DEUS_WIFI_RESULTS) {
            error_reply(request,DNL_ERR_NOT_READY,&reply);
        } else if (rd32(request->payload)!=snapshot->generation ||
                   snapshot->generation==0u ||
                   request->payload[4]>=snapshot->count) {
            error_reply(request,DNL_ERR_BAD_PAYLOAD,&reply);
        } else {
            const deus_wifi_ap_v0_t *ap;
            uint8_t i;
            index=request->payload[4];
            offset=request->payload[5];
            ap=&snapshot->aps[index];
            /* SDK's 33-byte NUL-padded SSID field offers no separate
             * binary length: first NUL terminates, or 32 bytes max.
             * Arbitrary non-UTF8 bytes before NUL pass through as-is.
             */
            length=0u;
            while (length<DEUS_WIFI_EXT_MAX_SSID &&
                   ap->ssid[length]!=0u) ++length;
            if (offset>length) {
                error_reply(request,DNL_ERR_BAD_PAYLOAD,&reply);
            } else {
                page_length=(uint8_t)(length-offset);
                if (page_length>DEUS_WIFI_EXT_PAGE_MAX)
                    page_length=DEUS_WIFI_EXT_PAGE_MAX;
                reply.payload_length=(uint8_t)
                    (DEUS_WIFI_EXT_PAGE_HEADER+page_length);
                wr32(reply.payload,snapshot->generation);
                reply.payload[4]=index;
                reply.payload[5]=offset;
                reply.payload[6]=length;
                reply.payload[7]=ap->channel;
                reply.payload[8]=(uint8_t)ap->rssi_dbm;
                reply.payload[9]=ap->authmode;
                for (i=0u;i<page_length;++i)
                    reply.payload[DEUS_WIFI_EXT_PAGE_HEADER+i]=
                        ap->ssid[offset+i];
            }
        }
    }
    *out=reply;
    return DEUS_WIFI_EXT_OK;
}
int deus_wifi_ext_make_start_ack_v0(const dnl_frame_t *request,
    const deus_wifi_scan_v0_t *started_scan,dnl_frame_t *out)
{
    dnl_frame_t next;
    if (!request || !out || !started_scan)
        return DEUS_WIFI_EXT_BAD_ARGUMENT;
    if (!request_valid(request) ||
        request->type!=DEUS_WIFI_CMD_SCAN_START)
        return DEUS_WIFI_EXT_BAD_MESSAGE;
    /* This is an ACK builder after a separate explicit SDK scan_start
     * succeeded. No scan is started in this pure function. */
    if (!snapshot_valid(started_scan) ||
        started_scan->state!=DEUS_WIFI_SCANNING ||
        started_scan->generation==0u)
        return DEUS_WIFI_EXT_BAD_MESSAGE;
    prepare_reply(request,DEUS_WIFI_REPLY_SCAN_START,&next);
    write_status(started_scan,&next);
    *out=next;
    return DEUS_WIFI_EXT_OK;
}
int deus_wifi_ext_read_response_v0(const dnl_frame_t *request,
    const dnl_frame_t *reply,deus_wifi_ext_result_v0_t *out)
{
    deus_wifi_ext_result_v0_t next;
    uint8_t remaining,expected;
    if (!request || !reply || !out)return DEUS_WIFI_EXT_BAD_ARGUMENT;
    if (!request_valid(request))return DEUS_WIFI_EXT_BAD_MESSAGE;
    if (request->session_id!=reply->session_id ||
        request->sequence!=reply->sequence ||
        reply->payload_length>DNL_MAX_PAYLOAD)
        return DEUS_WIFI_EXT_INCOMPATIBLE;
    memset(&next,0,sizeof(next));
    next.type=reply->type;
    if (reply->type==DNL_ERROR) {
        if (dnl_validate_payload(reply)!=DNL_OK ||
            reply->payload[1]!=request->type)
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        next.error=reply->payload[0];
        *out=next;
        return DEUS_WIFI_EXT_REMOTE_ERROR;
    }
    if (reply->type!=(uint8_t)(request->type|0x80u))
        return DEUS_WIFI_EXT_INCOMPATIBLE;
#ifdef DEUS_NODE_SERVICE_WORD_V0_ENABLE
    if(request->type==DEUS_SVC_WORD_OP){
        const uint8_t *p=reply->payload;
        if(reply->payload_length!=DEUS_SVC_REPLY_BYTES||
           p[0]!=request->payload[5]||p[1]!=request->payload[4])
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        next.major=p[0];next.ap_index=p[1];next.state=p[2];next.count=p[3];next.generation=rd32(p+4);
        *out=next;return DEUS_WIFI_EXT_OK;
    }
#endif
#if defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE) && !defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE)
    if(DEUS_WIFI_WEB_OPCODE(request->type)){
        const uint8_t op=request->type;
        const uint8_t *p=reply->payload;
        if(reply->payload_length!=DEUS_WIFI_WEB_REPLY_BYTES||p[0]!=DEUS_WIFI_WEB_VERSION||p[1]>7u||p[2]>8u)
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        const uint8_t state=p[1],count=p[2],index=p[3];
        const uint32_t value=rd32(p+4);
        /* A state owns exactly one count domain. COLLECT=1..8,
         * PREPARING/READY=8, all other states=0. */
        if(state==1u){if(!count)return DEUS_WIFI_EXT_INCOMPATIBLE;}
        else if(count!=((state==2u||state==3u)?8u:0u))
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        if(op==DEUS_WIFI_CMD_WEB_PUT){
            if(state!=1u||index!=request->payload[4]||count!=index+1u||value)
                return DEUS_WIFI_EXT_INCOMPATIBLE;
        }else if(op==DEUS_WIFI_CMD_WEB_GET){
            if(state!=3u||index!=request->payload[0])return DEUS_WIFI_EXT_INCOMPATIBLE;
        }else{
            static const uint8_t expected[]={0u,2u,0u,4u,255u,6u};
            const uint8_t target=expected[op-DEUS_WIFI_CMD_WEB_PUT];
            if(index!=255u||(target!=255u&&state!=target)||
               value!=(state==5u?UINT32_C(0x0104A8C0):0u))
                return DEUS_WIFI_EXT_INCOMPATIBLE;
        }
        next.major=p[0];next.state=state;next.count=count;next.ap_index=index;next.generation=value;
        *out=next;return DEUS_WIFI_EXT_OK;
    }
#endif
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    if (request->type>=DEUS_WIFI_CMD_STA_OPEN_JOIN) {
        uint8_t need=(uint8_t)(request->type==DEUS_WIFI_CMD_STA_STATUS?
                               21u:5u);
        if(reply->payload_length!=need || reply->payload[0]>5u)
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        next.state=reply->payload[0];
        next.generation=rd32(reply->payload+1);
        if (request->type==DEUS_WIFI_CMD_STA_OPEN_JOIN &&
            (next.state!=2u || next.generation==0u))
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        if (request->type==DEUS_WIFI_CMD_STA_DISCONNECT &&
            next.state!=1u)
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        if(request->type==DEUS_WIFI_CMD_STA_STATUS) {
            next.last_error=(int32_t)rd32(reply->payload+5);
            next.sta_ipv4=rd32(reply->payload+9);
            next.sta_netmask=rd32(reply->payload+13);
            next.sta_gateway=rd32(reply->payload+17);
            if(next.state!=4u &&
               (next.sta_ipv4!=0u ||
                next.sta_netmask!=0u || next.sta_gateway!=0u))
                return DEUS_WIFI_EXT_INCOMPATIBLE;
        }
        *out=next;
        return DEUS_WIFI_EXT_OK;
    }
#endif
    if (reply->type==DEUS_WIFI_REPLY_CAPS) {
        if (reply->payload_length!=8u ||
            reply->payload[0]!=DEUS_WIFI_EXT_MAJOR ||
            reply->payload[1]!=DEUS_WIFI_EXT_MINOR ||
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
            reply->payload[2]!=3u ||
#else
            reply->payload[2]!=1u ||
#endif
            reply->payload[3]!=DEUS_WIFI_EXT_MAX_APS ||
            reply->payload[4]!=DEUS_WIFI_EXT_MAX_SSID ||
            reply->payload[5]!=DEUS_WIFI_EXT_PAGE_MAX ||
            reply->payload[6]!=DNL_MAX_FRAME ||
            reply->payload[7]!=0u)
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        next.major=reply->payload[0];
        next.minor=reply->payload[1];
        next.flags=reply->payload[2];
        next.max_aps=reply->payload[3];
        next.max_ssid=reply->payload[4];
        next.max_page=reply->payload[5];
    } else if (reply->type==DEUS_WIFI_REPLY_SCAN_START ||
               reply->type==DEUS_WIFI_REPLY_SCAN_STATUS) {
        if (reply->payload_length!=DEUS_WIFI_EXT_STATUS_BYTES ||
            reply->payload[4]>DEUS_WIFI_ERROR ||
            reply->payload[5]>DEUS_WIFI_EXT_MAX_APS ||
            reply->payload[6]>1u ||
            (reply->type==DEUS_WIFI_REPLY_SCAN_START &&
             (reply->payload[4]!=DEUS_WIFI_SCANNING ||
              rd32(reply->payload)==0u)))
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        next.generation=rd32(reply->payload);
        next.state=reply->payload[4];
        next.count=reply->payload[5];
        next.truncated=reply->payload[6];
        next.last_error=(int32_t)rd32(reply->payload+7);
    } else if (reply->type==DEUS_WIFI_REPLY_SCAN_AP_PAGE) {
        if (reply->payload_length<DEUS_WIFI_EXT_PAGE_HEADER ||
            reply->payload_length>DNL_MAX_PAYLOAD ||
            rd32(reply->payload)!=rd32(request->payload) ||
            reply->payload[4]!=request->payload[4] ||
            reply->payload[5]!=request->payload[5] ||
            reply->payload[6]>DEUS_WIFI_EXT_MAX_SSID ||
            reply->payload[5]>reply->payload[6])
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        remaining=(uint8_t)(reply->payload[6]-reply->payload[5]);
        expected=remaining<DEUS_WIFI_EXT_PAGE_MAX ?
                 remaining:DEUS_WIFI_EXT_PAGE_MAX;
        if (reply->payload_length!=
                (uint8_t)(DEUS_WIFI_EXT_PAGE_HEADER+expected))
            return DEUS_WIFI_EXT_INCOMPATIBLE;
        next.generation=rd32(reply->payload);
        next.ap_index=reply->payload[4];
        next.ssid_offset=reply->payload[5];
        next.ssid_length=reply->payload[6];
        next.channel=reply->payload[7];
        next.rssi_dbm=(int8_t)reply->payload[8];
        next.authmode=reply->payload[9];
        next.page_length=expected;
        if (expected!=0u)
            memcpy(next.page,reply->payload+DEUS_WIFI_EXT_PAGE_HEADER,
                   expected);
    } else {
        return DEUS_WIFI_EXT_INCOMPATIBLE;
    }
    *out=next;
    return DEUS_WIFI_EXT_OK;
}
