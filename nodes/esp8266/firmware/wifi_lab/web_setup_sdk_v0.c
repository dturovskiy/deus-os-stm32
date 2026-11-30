#include "web_setup_sdk_v0.h"
#include "web_http_socket_v0.h"
#include "wifi_scan_v0.h"
static deus_web_v0_t web;
static deus_web_http_socket_v0_t http;
static uint32_t address,last_check;
static uint8_t failed;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
#include "wifi_sta_v1.h"
static deus_web_join_v1_t join;
static uint8_t provision; /* 0 idle, 1 waiting STA_START, 2 joining/IP, 3 terminal, 4 response grace, V4: 5 AP_STOP wait, 6 STA begin */
static uint32_t provision_since;
#ifdef DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE
static uint8_t listener_closed;
#endif
int deus_web_sdk_v1_disconnect(void)
{
    int a,b;
    if(provision!=2u)return 0;
    provision=3u;
    a=deus_wifi_sta_v1_disconnect_private();
    b=deus_wifi_scan_v0_provision_stop();
    if(!a||!b){deus_wifi_sta_v1_provision_fail();return 0;}
    return 1;
}
static void provision_fault(void)
{
    deus_web_join_v1_wipe(&join);
    deus_wifi_sta_v1_provision_fail();
    (void)deus_wifi_scan_v0_provision_stop();
    provision=3u;
}
#ifdef DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE
/* Transfer the single RF owner only after POST has completed. */
int deus_web_sdk_v2_handoff_pending(void){return provision==4u;}
int deus_web_sdk_v2_handoff_done(void)
{
    deus_wifi_sta_snapshot_v1_t s;
    deus_wifi_sta_v1_snapshot(&s);
    return provision==3u||(provision==2u&&s.state==DEUS_STA_IP_READY);
}
void deus_web_sdk_v2_handoff_unavailable(void)
{
    /* No worker, no STA attempt. Distinct explicit failure cleanup. */
    (void)deus_web_sdk_v0_stop();
    failed=1u;deus_wifi_sta_v1_provision_fail();provision=3u;
}
#endif
static void provision_poll(uint32_t now)
{
    if(provision==4u){
        uint32_t ip;
#ifdef DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE
        if(!listener_closed){
            if(!deus_web_http_socket_stop(&http)){deus_web_sdk_v2_handoff_unavailable();return;}
            listener_closed=1u;provision_since=now;
        }
#endif
        if(
#ifndef DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE
           (uint32_t)(now-web.started_ms)>=DEUS_WEB_V0_TTL_MS||
#endif
           deus_wifi_scan_v0_ap_ready(&ip)!=1||ip!=address){
            (void)deus_web_sdk_v0_stop();deus_wifi_sta_v1_provision_fail();return;
        }
        if((uint32_t)(now-provision_since)<750u)return;
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
        if(deus_wifi_scan_v4_ap_stop_begin(now)!=1){
            failed=1u;deus_web_join_v1_wipe(&join);
            deus_wifi_sta_v1_provision_fail();provision=3u;return;
        }
        provision=5u;
    }else if(provision==5u){
        int r=deus_wifi_scan_v4_ap_stop_ready(now);
        if(r==0)return;
        if(r<0){
            failed=1u;deus_web_join_v1_wipe(&join);
            deus_wifi_sta_v1_provision_fail();provision=3u;return;
        }
#endif
        if(!deus_web_v0_stop(&web)){
            failed=1u;deus_web_join_v1_wipe(&join);
            deus_wifi_sta_v1_provision_fail();provision=3u;return;
        }
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
        /* End the AP cleanup iteration before making any STA SDK call. */
        provision=6u;
    }else if(provision==6u){
#endif
        if(!deus_wifi_scan_v0_provision_begin(now)){provision_fault();return;}
        provision_since=now;provision=1u;
    }else if(provision==1u){
        int r=deus_wifi_scan_v0_provision_ready(now);
        if(r<0){provision_fault();return;}
        if(r==1){
            int ok=deus_wifi_sta_v1_connect_private(join.ssid,join.ssid_len,join.psk,join.psk_len,now);
            deus_web_join_v1_wipe(&join);
            if(!ok){provision_fault();return;}
            provision=2u;
        }
    }else if(provision==2u){
        deus_wifi_sta_snapshot_v1_t s;deus_wifi_sta_v1_snapshot(&s);
        if(s.state==DEUS_STA_FAILED)provision_fault();
#ifndef DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE
        else if((uint32_t)(now-provision_since)>=300000u)(void)deus_web_sdk_v1_disconnect();
#endif
    }
}
#endif
static int ap_start(void *ctx,const uint8_t *key,size_t len)
{(void)ctx;return deus_wifi_scan_v0_ap_start(key,len);}
static int ap_ready(void *ctx)
{(void)ctx;return deus_wifi_scan_v0_ap_ready(&address);}
static int ap_stop(void *ctx)
{(void)ctx;address=0u;return deus_wifi_scan_v0_ap_stop();}
static int http_start(void *ctx)
{(void)ctx;return deus_web_http_socket_start(&http,address,80u);}
static int http_stop(void *ctx)
{(void)ctx;return deus_web_http_socket_stop(&http);}
void deus_web_sdk_v0_init(void)
{
    const deus_web_ops_v0_t ops={0,ap_start,ap_stop,http_start,http_stop,ap_ready};
    deus_web_http_socket_init(&http);
    deus_web_v0_init(&web,&ops);
    address=last_check=0u;failed=0u;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    deus_web_join_v1_wipe(&join);provision=0u;
#ifdef DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE
    listener_closed=0u;
#endif
#endif
}
int deus_web_sdk_v0_start(const uint8_t *key,size_t len,uint32_t now)
{
    if(failed||web.state!=DEUS_WEB_OFF)return 0;
    if(!deus_web_v0_start(&web,key,len,now)){failed=1u;return 0;}
    last_check=now;
    return 1;
}
int deus_web_sdk_v0_stop(void)
{
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    if(provision==4u
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
       ||provision==5u||provision==6u
#endif
       ){deus_web_join_v1_wipe(&join);provision=3u;}
#endif
    int ok=deus_web_v0_stop(&web);
    if(!ok)failed=1u;
    return ok;
}
void deus_web_sdk_v0_poll(uint32_t now)
{
    deus_web_state_v0_t prior=web.state;
    uint32_t current;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    if(provision){provision_poll(now);return;}
#endif
    deus_web_v0_poll(&web,now);
    if(prior==DEUS_WEB_STARTING&&web.state!=DEUS_WEB_STARTING&&web.state!=DEUS_WEB_ACTIVE)failed=1u;
    if(web.state==DEUS_WEB_FAULT)failed=1u;
    if(web.state!=DEUS_WEB_ACTIVE)return;
    /* Revalidate isolation periodically; no unbounded SDK loop. */
    if((uint32_t)(now-last_check)>=250u){
        last_check=now;
        if(deus_wifi_scan_v0_ap_ready(&current)!=1||current!=address){
            failed=1u;(void)deus_web_v0_stop(&web);return;
        }
    }
    if(!deus_web_http_socket_poll(&http,now)){
        failed=1u;(void)deus_web_v0_stop(&web);return;
    }
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    if(deus_web_http_socket_take_join(&http,&join)){
        /* Socket accepted the full response. Stop admitting clients and
           allow bounded TCP drain before disabling the AP. No ACK guarantee. */
        #ifndef DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE
        if(!deus_web_http_socket_stop(&http)){
            failed=1u;deus_web_join_v1_wipe(&join);
            (void)deus_web_v0_stop(&web);deus_wifi_sta_v1_provision_fail();provision=3u;return;
        }
        #endif
        provision_since=now;provision=4u;
    }
#endif
}
void deus_web_sdk_v0_snapshot(deus_web_sdk_snapshot_v0_t *s)
{
    if(s){
        s->state=web.state;s->failed=failed;
        s->ipv4=web.state==DEUS_WEB_ACTIVE?address:0u;
    }
}
