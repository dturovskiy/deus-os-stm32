/* SDK integration for optional wifi_lab only. Not part of signed images.
 * SDK calls are made synchronously only in the ESP application task,
 * never by event callback or ISR. Scan itself is nonblocking.
 */
#include "wifi_node_sdk_bridge_v0.h"
#include "wifi_scan_v0.h"
#ifdef DEUS_WIFI_STA_V1_ENABLE
#include "wifi_sta_v1.h"
#endif
#include <string.h>
#ifdef DEUS_WIFI_WEB_V0_ENABLE
#include "web_setup_sdk_v0.h"
#endif
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
#include "web_pair_v0.h"
#include "web_pair_crypto_sdk_v0.h"
static deus_web_pair_v0_t pair;
#endif
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
#if !defined(DEUS_WIFI_WEB_PROVISION_V1_ENABLE) || !defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE)
#error "Async handoff requires Web provisioning and pairing"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
/* One RF writer at any instant. UART reads only completed snapshots while
 * the SDK worker owns the handoff. No SDK operation inside critical section. */
static volatile uint8_t handoff_active,handoff_revoke;
static deus_wifi_scan_v0_t handoff_scan;
static deus_wifi_sta_snapshot_v1_t handoff_sta;
static uint8_t handoff_pair_state,handoff_pair_words;
static uint32_t handoff_pair_ip;
static void handoff_publish(void)
{
    deus_wifi_scan_v0_t scan;
    deus_wifi_sta_snapshot_v1_t sta;
    deus_wifi_scan_v0_snapshot(&scan);deus_wifi_sta_v1_snapshot(&sta);
#ifdef DEUS_WIFI_RF_TRACE_V1_ENABLE
    if(sta.state==DEUS_STA_DISABLED)sta.last_error=(int32_t)deus_wifi_scan_v0_trace_metrics();
#endif
    taskENTER_CRITICAL();
    handoff_scan=scan;handoff_sta=sta;
    handoff_pair_state=pair.state;handoff_pair_words=pair.words;handoff_pair_ip=pair.ipv4;
    taskEXIT_CRITICAL();
}
static void handoff_task(void *ctx)
{
    (void)ctx;
    for(;;){
        uint8_t revoke;
        uint32_t now=(uint32_t)xTaskGetTickCount()*(uint32_t)portTICK_PERIOD_MS;
        taskENTER_CRITICAL();revoke=handoff_revoke;handoff_revoke=0;taskEXIT_CRITICAL();
        if(revoke)deus_web_pair_session_changed(&pair);
        deus_web_sdk_v0_poll(now);deus_web_pair_poll(&pair,now);deus_wifi_sta_v1_poll(now);
        handoff_publish();
        if(deus_web_sdk_v2_handoff_done()){
            taskENTER_CRITICAL();
            if(!handoff_revoke){handoff_active=0;taskEXIT_CRITICAL();break;}
            taskEXIT_CRITICAL();
        }
        vTaskDelay(1);
    }
    /* No RF access after ownership release. */
    vTaskDelete(NULL);
}
static void handoff_start(void)
{
    handoff_publish();
    taskENTER_CRITICAL();handoff_active=1;handoff_revoke=0;taskEXIT_CRITICAL();
    if(xTaskCreate(handoff_task,"deus_wifi",4096u/sizeof(StackType_t),NULL,tskIDLE_PRIORITY+1,NULL)!=pdPASS){
        taskENTER_CRITICAL();handoff_active=0;taskEXIT_CRITICAL();
        deus_web_sdk_v2_handoff_unavailable();
    }
}
#endif

#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
#if !defined(DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE) || !defined(DEUS_WIFI_SERVICE_V3_ENABLE) || !defined(DEUS_NODE_SERVICE_WORD_V0_ENABLE)
#error "Dashboard requires permanent V3 owner, V5 handoff and typed service"
#endif
static deus_dashboard_service_v1_t dashboard;
static deus_wifi_dashboard_provider_v1_t dashboard_provider;
static int dashboard_qualified(void)
{return dashboard_provider.qualified&&dashboard_provider.entropy&&dashboard_provider.metrics&&
    dashboard_provider.qualified(dashboard_provider.context)==1;}
static int dashboard_entropy(void *unused,unsigned char *p,size_t n)
{(void)unused;return dashboard_qualified()?dashboard_provider.entropy(dashboard_provider.context,p,n):-1;}
int deus_wifi_node_sdk_bridge_dashboard_configure(const deus_wifi_dashboard_provider_v1_t *p)
{
    if(!p||!p->qualified||!p->entropy||!p->metrics||dashboard_provider.qualified)return 0;
    dashboard_provider=*p;return 1;
}
static int dashboard_snapshot(deus_dashboard_snapshot_v1_t *d,uint32_t now)
{
    deus_wifi_sta_snapshot_v1_t s;
    memset(d,0,sizeof *d);
    if(!dashboard_qualified()||dashboard_provider.metrics(dashboard_provider.context,d)!=1)return 0;
    deus_wifi_sta_v1_snapshot(&s);
    d->ipv4=s.ipv4;d->netmask=s.netmask;d->gateway=s.gateway;d->generation=s.generation;
    d->sta_state=(uint8_t)s.state;d->uptime_ms=now;
    return 1;
}
static void dashboard_poll(uint32_t now)
{
    deus_dashboard_snapshot_v1_t d;
    deus_wifi_sta_snapshot_v1_t sta;
    if(!dashboard.root_ready&&dashboard.enrollment.phase==DEUS_DASH_ENROLL_OFF)return;
    deus_wifi_sta_v1_snapshot(&sta);
    if(pair.state==DEUS_PAIR_FAULT||sta.state==DEUS_STA_FAILED){
        deus_dashboard_service_v1_revoke(&dashboard);return;
    }
    if(dashboard.root_ready||dashboard.enrollment.phase!=DEUS_DASH_ENROLL_OFF){
        int ready=dashboard_snapshot(&d,now);
        deus_dashboard_service_v1_poll(&dashboard,&d,now,ready);
    }
}
#endif
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
static int pair_prepare(void *ctx,uint32_t now)
{(void)ctx;return deus_wifi_scan_v0_pair_prepare(now);}
static int pair_ready(void *ctx,uint32_t now)
{(void)ctx;return deus_wifi_scan_v0_pair_ready(now);}
static int pair_derive(void *ctx,const uint8_t *peer,uint8_t *pub,uint8_t *psk)
{
    (void)ctx;DEUS_V3_TRACE(DEUS_V3_KX);
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
    if(dashboard_provider.qualified){
        uint8_t root[32]={0};int ok;
        if(!dashboard_qualified())return 0;
        ok=deus_web_pair_crypto_sdk_v0_derive_with_rng(peer,pub,psk,root,dashboard_entropy,NULL);
        if(ok)ok=deus_dashboard_service_v1_capture(&dashboard,root,pair.since);
        if(!ok)deus_dashboard_service_v1_revoke(&dashboard);
        return ok;
    }
#endif
    return deus_web_pair_crypto_sdk_v0_derive(peer,pub,psk);
}
static int pair_start(void *ctx,const uint8_t *psk,size_t n,uint32_t now)
{
    int ok;(void)ctx;ok=deus_web_sdk_v0_start(psk,n,now);
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
    if(!ok)deus_dashboard_service_v1_revoke(&dashboard);
#endif
    return ok;
}
static int pair_stop(void *ctx)
{
    deus_web_sdk_snapshot_v0_t s;
    (void)ctx;
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
    deus_dashboard_service_v1_revoke(&dashboard);
#endif
    deus_web_sdk_v0_snapshot(&s);
    if(s.state==DEUS_WEB_FAULT)return 0; /* do not retry ambiguous stop */
    if(s.state==DEUS_WEB_OFF)return deus_wifi_scan_v0_ap_stop();
    return deus_web_sdk_v0_stop();
}
static int pair_status(void *ctx,uint32_t *ip)
{
    deus_web_sdk_snapshot_v0_t s;
    (void)ctx;deus_web_sdk_v0_snapshot(&s);
    *ip=s.ipv4;
    if(s.failed||s.state==DEUS_WEB_FAULT)return -1;
    if(s.state==DEUS_WEB_ACTIVE)return 1;
    return s.state==DEUS_WEB_OFF?2:0;
}
static void pair_session_changed(void *ctx)
{
    (void)ctx;
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
    deus_dashboard_service_v1_revoke(&dashboard);
#endif
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
    taskENTER_CRITICAL();
    if(handoff_active){handoff_revoke=1;taskEXIT_CRITICAL();return;}
    taskEXIT_CRITICAL();
#endif
#ifdef DEUS_WIFI_SERVICE_V3_ENABLE
    /* Transport renewal is not an RF lifetime. Preserve an admitted
     * START and established AP/STA; revoke only incomplete pairing. */
    if(pair.state>=DEUS_PAIR_STARTING)return;
#endif
    deus_web_pair_session_changed(&pair);
}
static int pair_request(void *ctx,uint8_t op,uint8_t i,uint32_t word,
    uint32_t now,uint8_t *state,uint8_t *words,uint32_t *value)
{
    int ok=0;
    (void)ctx;*value=0u;
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
    taskENTER_CRITICAL();
    if(handoff_active){
        if(op==DEUS_WIFI_CMD_WEB_STATUS){
            *state=handoff_pair_state;*words=handoff_pair_words;*value=handoff_pair_ip;
            taskEXIT_CRITICAL();return 1;
        }
        taskEXIT_CRITICAL();return 0;
    }
    taskEXIT_CRITICAL();
#endif
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
    if(op==DEUS_WIFI_DASH_WORKER_OP){
        deus_dashboard_snapshot_v1_t d;
        int qualified=dashboard_snapshot(&d,now);
        if(!dashboard_provider.qualified)return 0;
        if(i!=DEUS_DASH_SVC_STOP&&i!=DEUS_DASH_SVC_STATUS&&
           (pair.state!=DEUS_PAIR_CLOSED||d.sta_state!=DEUS_STA_IP_READY))return 0;
        return deus_dashboard_service_v1_word(&dashboard,&d,now,qualified,dashboard_entropy,NULL,
            i,word,state,words,value);
    }
    if(op==DEUS_WIFI_CMD_WEB_STOP)deus_dashboard_service_v1_revoke(&dashboard);
#endif
    switch(op){
    case DEUS_WIFI_CMD_WEB_PUT:ok=deus_web_pair_put(&pair,i,word,now);break;
    case DEUS_WIFI_CMD_WEB_PREPARE:ok=deus_web_pair_prepare(&pair,now);break;
    case DEUS_WIFI_CMD_WEB_GET:ok=deus_web_pair_get(&pair,i,value);break;
    case DEUS_WIFI_CMD_WEB_START:ok=deus_web_pair_start(&pair,now);break;
    case DEUS_WIFI_CMD_WEB_STOP:ok=deus_web_pair_stop(&pair);break;
    case DEUS_WIFI_CMD_WEB_STATUS:*value=pair.ipv4;ok=1;break;
    default:return 0;
    }
    *state=pair.state;*words=pair.words;
    return ok;
}
#endif

static int do_start(void *ctx, uint32_t now_ms)
{
    deus_wifi_scan_v0_t snapshot;
    (void)ctx;
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
    if(handoff_active)return 0;
#endif
    deus_wifi_scan_v0_snapshot(&snapshot);
    if (snapshot.state==DEUS_WIFI_OFF &&
        !deus_wifi_scan_v0_radio_start())
        return 0;
    /* Failed SDK radio setup remains ERROR and cannot be auto retried. */
    return deus_wifi_scan_v0_start(now_ms);
}
static void do_poll(void *ctx, uint32_t now_ms)
{
    (void)ctx;
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
    if(handoff_active)return;
#endif
    deus_wifi_scan_v0_poll(now_ms);
#ifdef DEUS_WIFI_WEB_V0_ENABLE
    deus_web_sdk_v0_poll(now_ms);
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
    if(deus_web_sdk_v2_handoff_pending()){handoff_start();return;}
#endif
#endif
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
    deus_web_pair_poll(&pair,now_ms);
#endif
#ifdef DEUS_WIFI_STA_V1_ENABLE
    deus_wifi_sta_v1_poll(now_ms);
#endif
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
    dashboard_poll(now_ms);
#endif
}
static void do_snapshot(void *ctx, deus_wifi_scan_v0_t *out)
{
    (void)ctx;
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
    taskENTER_CRITICAL();
    if(handoff_active){if(out)*out=handoff_scan;taskEXIT_CRITICAL();return;}
    taskEXIT_CRITICAL();
#endif
    if (out) deus_wifi_scan_v0_snapshot(out);
}
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
static int do_open_join(void *ctx, uint32_t gen, uint8_t index,
                        uint32_t now_ms)
{
    deus_wifi_scan_v0_t scan;
    uint8_t length=0u;
    const deus_wifi_ap_v0_t *ap;
    (void)ctx;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
    if(handoff_active)return 0;
#endif
    if(deus_wifi_scan_v0_web_claimed())return 0;
#endif
    deus_wifi_scan_v0_snapshot(&scan);
    if (scan.state!=DEUS_WIFI_RESULTS || gen==0u ||
        scan.generation!=gen || index>=scan.count) return 0;
    ap=&scan.aps[index];
    /* ESP8266 SDK uses WIFI_AUTH_OPEN=0. Never join a WPA/AP whose
     * passphrase would otherwise be copied into plain CRC-only DNL. */
    if (ap->authmode!=0u)return 0;
    while(length<DEUS_ESP_WIFI_SCAN_SSID_MAX &&
          ap->ssid[length]!=0u)++length;
    if(length==0u)return 0;
    return deus_wifi_sta_v1_connect_private(ap->ssid,length,
                                            (const uint8_t *)0,0u,now_ms);
}
static int do_open_leave(void *ctx)
{
    (void)ctx;
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
    deus_dashboard_service_v1_revoke(&dashboard);
#endif
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
    if(handoff_active)return 0;
#endif
    if(deus_wifi_scan_v0_web_claimed())return deus_web_sdk_v1_disconnect();
#endif
    return deus_wifi_sta_v1_disconnect_private();
}
static void do_sta_snapshot(void *ctx, deus_wifi_sta_snapshot_v1_t *out)
{
    (void)ctx;
#if defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE) && !defined(DEUS_WIFI_SERVICE_V3_ENABLE)
    taskENTER_CRITICAL();
    if(handoff_active){if(out)*out=handoff_sta;taskEXIT_CRITICAL();return;}
    taskEXIT_CRITICAL();
#endif
    deus_wifi_sta_v1_snapshot(out);
#ifdef DEUS_WIFI_RF_TRACE_V1_ENABLE
    if(out && out->state==DEUS_STA_DISABLED)
        out->last_error=(int32_t)deus_wifi_scan_v0_trace_metrics();
#endif
}
#endif
void deus_wifi_node_sdk_bridge_v0_init(void)
{
    /* No Wi-Fi SDK API runs here; radio starts only at first explicit
     * application-approved SCAN_START (once per power-on init).
     */
    deus_wifi_scan_v0_init();
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
    deus_dashboard_service_v1_revoke(&dashboard);
    memset(&dashboard_provider,0,sizeof dashboard_provider);
#endif
#ifdef DEUS_WIFI_WEB_V0_ENABLE
    deus_web_sdk_v0_init();
#endif
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
    {const deus_web_pair_ops_t ops={0,pair_prepare,pair_ready,pair_derive,pair_start,pair_stop,pair_status};
     deus_web_pair_init(&pair,&ops);}
#endif
}
deus_wifi_node_ops_v0_t deus_wifi_node_sdk_bridge_v0_ops(void)
{
    deus_wifi_node_ops_v0_t ops;
    memset(&ops,0,sizeof(ops));
    ops.start_scan=do_start;
    ops.poll=do_poll;
    ops.snapshot=do_snapshot;
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    ops.open_join=do_open_join;
    ops.open_leave=do_open_leave;
    ops.sta_snapshot=do_sta_snapshot;
#endif
    #ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
    ops.web_request=pair_request;
    ops.web_session_changed=pair_session_changed;
    #endif
    return ops;
}
