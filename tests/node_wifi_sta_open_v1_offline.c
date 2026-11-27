/* ESP01-016 optional STM32 source-only NodeLink STA/open-only client;
 * exact DNL shared session/seq, strict reply, no repeated RF side effects.
 * No GPIO, USART, STM32, ESP, credentials, key or network operations.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kernel/node_wifi_client_v0.h"
#define CK(x) do{if(!(x)){fprintf(stderr,"STM32_WIFI_STA_FAIL:%d %s\n",__LINE__,#x);exit(2);}}while(0)
static void w32(uint8_t *p,uint32_t x)
{p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);p[2]=(uint8_t)(x>>16);p[3]=(uint8_t)(x>>24);}
static dnl_frame_t frame(const uint8_t *p,size_t n)
{
 dnl_frame_t out;
 CK(dnl_decode(p,n,&out)==DNL_OK);
 return out;
}
static size_t encode(const dnl_frame_t *f,uint8_t *out)
{
 size_t n=0u;
 CK(dnl_encode(f,out,DNL_MAX_FRAME,&n)==DNL_OK);
 return n;
}
static void fresh(deus_node_wifi_client_v0_t *w,dnl_controller_t *c)
{
 deus_node_wifi_client_v0_init(w);dnl_controller_init(c);
 c->ready=1;c->session_id=0x16320001u;c->last_sequence=3u;
}
static dnl_frame_t reply(const dnl_frame_t *req,uint8_t state,uint8_t plen)
{
 dnl_frame_t r;
 memset(&r,0,sizeof(r));
 r.type=(uint8_t)(req->type|0x80u);r.session_id=req->session_id;
 r.sequence=req->sequence;r.payload_length=plen;r.payload[0]=state;
 w32(r.payload+1,1u);return r;
}
int main(void)
{
 deus_node_wifi_client_v0_t w;
 dnl_controller_t ctl;
 dnl_frame_t req,ans;
 uint8_t wire[DNL_MAX_FRAME],rx[DNL_MAX_FRAME],replay[DNL_MAX_FRAME];
 size_t n=0u,len=0u,repeatlen=0u;
 fresh(&w,&ctl);
 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_OPEN_JOIN,0u,0u,0u,1u,wire,sizeof(wire),&n)==DNL_BAD_MESSAGE);
 CK(!ctl.pending&&ctl.last_sequence==3u);
 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_OPEN_JOIN,1u,4u,0u,1u,wire,sizeof(wire),&n)==DNL_BAD_MESSAGE);
 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_OPEN_JOIN,1u,0u,1u,1u,wire,sizeof(wire),&n)==DNL_BAD_MESSAGE);
 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    0x0Cu,0u,0u,0u,1u,wire,sizeof(wire),&n)==DNL_BAD_MESSAGE);
 puts("PASS_STM32_STA_INVALID_REQUEST_NO_TX_NO_SEQUENCE");

 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_OPEN_JOIN,5u,0u,0u,50u,wire,sizeof(wire),&n)==DNL_OK);
 req=frame(wire,n);
 CK(req.type==DEUS_WIFI_CMD_STA_OPEN_JOIN&&req.sequence==4u &&
    req.session_id==ctl.session_id&&req.payload_length==5u &&
    req.payload[0]==5u&&req.payload[4]==0u);
 CK(ctl.pending&&ctl.pending_type==DEUS_WIFI_CMD_STA_OPEN_JOIN &&
    deus_node_wifi_client_v0_pending_deadline(&ctl)==
       DEUS_NODE_WIFI_START_DEADLINE_MS);
 ans=reply(&req,2u,5u);
 len=encode(&ans,rx);
 CK(deus_node_wifi_client_v0_receive(&w,&ctl,rx,len,55u)==DNL_OK);
 CK(!ctl.pending&&ctl.ready&&w.last_reply.type==0x89u &&
    w.last_reply.state==2u&&w.last_reply.generation==1u);
 puts("PASS_STM32_STA_JOIN_EXACT_DNL_CORRELATED_RESPONSE");

 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_STATUS,0u,0u,0u,70u,wire,sizeof(wire),&n)==DNL_OK);
 req=frame(wire,n);CK(req.sequence==5u&&req.payload_length==0u);
 ans=reply(&req,4u,21u);
 w32(ans.payload+5,0u);w32(ans.payload+9,0x0302010Au);
 w32(ans.payload+13,0x00FFFFFFu);w32(ans.payload+17,0x0102010Au);
 len=encode(&ans,rx);
 CK(deus_node_wifi_client_v0_receive(&w,&ctl,rx,len,75u)==DNL_OK);
 CK(w.last_reply.type==0x8Au&&w.last_reply.state==4u&&
    w.last_reply.sta_ipv4==0x0302010Au&&
    w.last_reply.sta_netmask==0x00FFFFFFu&&
    w.last_reply.sta_gateway==0x0102010Au);
 puts("PASS_STM32_STA_STATUS_IPv4_MASK_GATEWAY_NO_CREDENTIALS");

 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_DISCONNECT,0u,0u,0u,80u,wire,sizeof(wire),&n)==DNL_OK);
 req=frame(wire,n);CK(req.sequence==6u);
 ans=reply(&req,1u,5u);len=encode(&ans,rx);
 CK(deus_node_wifi_client_v0_receive(&w,&ctl,rx,len,81u)==DNL_OK);
 CK(!ctl.pending&&w.last_reply.state==1u);
 puts("PASS_STM32_STA_EXPLICIT_DISCONNECT_REPLY");

 fresh(&w,&ctl);
 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_OPEN_JOIN,5u,0u,0u,200u,wire,sizeof(wire),&n)==DNL_OK);
 CK(deus_node_wifi_client_v0_timeout(&w,&ctl,3201u,replay,
     sizeof(replay),&repeatlen)==DNL_REHANDSHAKE_REQUIRED);
 CK(repeatlen==0u&&!ctl.ready&&!ctl.pending&&w.total_timeouts==1u);
 puts("PASS_STM32_STA_UNCERTAIN_JOIN_NEVER_RETRY");

 fresh(&w,&ctl);
 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_DISCONNECT,0u,0u,0u,500u,wire,sizeof(wire),&n)==DNL_OK);
 CK(deus_node_wifi_client_v0_timeout(&w,&ctl,3501u,replay,
    sizeof(replay),&repeatlen)==DNL_REHANDSHAKE_REQUIRED);
 CK(repeatlen==0&&!ctl.ready&&!ctl.pending);
 puts("PASS_STM32_STA_UNCERTAIN_DISCONNECT_NEVER_RETRY");

 fresh(&w,&ctl);
 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_STATUS,0u,0u,0u,500u,wire,sizeof(wire),&n)==DNL_OK);
 CK(deus_node_wifi_client_v0_timeout(&w,&ctl,1151u,replay,
    sizeof(replay),&repeatlen)==DNL_OK);
 CK(repeatlen==n&&memcmp(wire,replay,n)==0&&ctl.retry_count==1u);
 CK(deus_node_wifi_client_v0_timeout(&w,&ctl,1802u,replay,
    sizeof(replay),&repeatlen)==DNL_REHANDSHAKE_REQUIRED);
 CK(!ctl.pending&&!ctl.ready);
 puts("PASS_STM32_STA_READONLY_STATUS_ONE_BYTE_IDENTICAL_RETRY_ONLY");

 fresh(&w,&ctl);
 CK(deus_node_wifi_client_v0_request(&w,&ctl,
    DEUS_WIFI_CMD_STA_STATUS,0u,0u,0u,500u,wire,sizeof(wire),&n)==DNL_OK);
 req=frame(wire,n);
 ans=reply(&req,2u,21u);
 w32(ans.payload+9,0x0302010Au); /* IP before GOT_IP state invalid */
 len=encode(&ans,rx);
 CK(deus_node_wifi_client_v0_receive(&w,&ctl,rx,len,505u)==DNL_BAD_MESSAGE);
 CK(ctl.pending&&w.has_last_reply==0u);
 ans=reply(&req,4u,21u);
 ans.sequence++;len=encode(&ans,rx);
 CK(deus_node_wifi_client_v0_receive(&w,&ctl,rx,len,506u)==DNL_STALE_SESSION);
 CK(ctl.pending);
 puts("PASS_STM32_STA_INVALID_STATUS_AND_SEQ_FAIL_CLOSED");
 puts("ESP016_STM32_STA_OPEN_CLIENT_SHARED_DNL_OFFLINE=PASS_NO_DEVICE");
 return 0;
}
