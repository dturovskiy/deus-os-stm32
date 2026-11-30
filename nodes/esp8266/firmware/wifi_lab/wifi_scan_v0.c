/* SDK v3.4 Wi-Fi scanning: SOURCE-ONLY, not in existing ESP v2 app.
 * NO known network credentials, no NVS persistence, no transport protocol.
 */
#include <stdint.h>
#include <string.h>
#include "wifi_scan_v0.h"
#ifdef DEUS_WIFI_STA_V1_ENABLE
#include "wifi_sta_v1.h"
#endif
#include "esp_wifi.h"
#include "esp_event_loop.h"
#include "tcpip_adapter.h"
#include "esp_err.h"
#if defined(DEUS_WIFI_RF_TRACE_V1_ENABLE) || defined(DEUS_WIFI_SERVICE_V3_ENABLE)
#include "wifi_rf_trace_v1.h"
#endif
#ifdef DEUS_WIFI_RF_TRACE_V1_ENABLE
#include "esp_attr.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* SDK .rtc_noinit is NOLOAD. Write magic last after a barrier.
 * An interrupted write yields invalid rather than invented evidence. */
RTC_NOINIT_ATTR static volatile deus_wifi_rf_trace_v1_t rf_rtc;
static deus_wifi_rf_trace_v1_t rf_previous;
static uint32_t rf_reset_reason;
static void rf_barrier(void)
{
    __asm__ volatile("memw" ::: "memory");
}
static void rf_boot(void)
{
    rf_previous=rf_rtc;
    rf_reset_reason=(uint32_t)esp_reset_reason();
    rf_rtc.magic=0u;
    rf_barrier();
}
static void rf_mark(uint32_t step)
{
    uint32_t heap=esp_get_free_heap_size();
    uint32_t stack=(uint32_t)uxTaskGetStackHighWaterMark(NULL)*sizeof(StackType_t);
    rf_rtc.magic=0u;
    rf_barrier();
    rf_rtc.step=step;
    rf_rtc.heap_bytes=heap;
    rf_rtc.stack_bytes=stack;
    rf_rtc.check=deus_rf_trace_check(step,heap,stack);
    rf_barrier();
    rf_rtc.magic=DEUS_RF_TRACE_MAGIC;
    rf_barrier();
}
uint32_t deus_wifi_scan_v0_trace_metrics(void)
{
    return deus_rf_trace_metrics(&rf_previous);
}
#define RF_MARK(step) rf_mark(step)
#else
#define RF_MARK(step) ((void)0)
#endif

#ifdef DEUS_WIFI_SERVICE_V3_ENABLE
/* On the single-core SDK, aligned 32-bit volatile publication is atomic.
 * Only the network owner writes. Stage is published BEFORE the SDK call.
 * The existing RTC recorder retains the last stage across a reset.
 * Avoid recording repeated identical boundaries on every idle poll. */
static volatile uint32_t v3_stage;
uint32_t deus_wifi_v3_last_stage(void){return v3_stage;}
void deus_wifi_v3_trace(uint32_t stage)
{
    if(v3_stage==stage)return;
    v3_stage=stage;
#ifdef DEUS_WIFI_RF_TRACE_V1_ENABLE
    rf_mark(stage);
#endif
}
#undef RF_MARK
#define RF_MARK(step) deus_wifi_v3_trace(step)
#endif
static deus_wifi_scan_v0_t g_scan;
static volatile uint8_t g_scan_done;
static volatile uint8_t g_scan_event_failed;
#ifdef DEUS_WIFI_WEB_V0_ENABLE
/* Single cold RF owner, sticky until cold app initialization. No new RF
 * attempt is permitted after a Web V0 attempt in this boot. */
static uint8_t g_ap_claimed,g_ap_mode,g_ap_start_attempted,g_ap_cleanup_failed;
static volatile uint8_t g_ap_event_started;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
#if !defined(DEUS_WIFI_STA_V1_ENABLE) || !defined(DEUS_WIFI_WEB_PAIR_V0_ENABLE)
#error "Web provisioning requires paired Web and RAM-only STA"
#endif
static uint8_t g_provision_claimed,g_provision_started;
static uint32_t g_provision_since;
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
static volatile uint8_t g_ap_stop_waiting,g_ap_stop_seen;
static uint8_t g_ap_stop_confirmed;
static uint32_t g_ap_stop_since;
#endif
#endif
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
static uint8_t g_pair_prepared,g_pair_ready_latched;
static uint32_t g_pair_started_ms;
static volatile uint8_t g_pair_sta_started,g_pair_sta_associated;
#endif
#endif

static esp_err_t deus_wifi_event(void *ctx, system_event_t *event)
{
    (void)ctx;
#ifdef DEUS_WIFI_WEB_V0_ENABLE
    if(event&&event->event_id==SYSTEM_EVENT_AP_START)g_ap_event_started=1u;
    if(event&&event->event_id==SYSTEM_EVENT_AP_STOP){
        g_ap_event_started=0u;
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
        if(g_ap_stop_waiting)g_ap_stop_seen=1u;
#endif
    }
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
    if(event&&event->event_id==SYSTEM_EVENT_STA_START)g_pair_sta_started=1u;
    if(event&&event->event_id==SYSTEM_EVENT_STA_STOP)g_pair_sta_started=0u;
    if(event&&event->event_id==SYSTEM_EVENT_STA_CONNECTED)g_pair_sta_associated=1u;
#endif
#endif
#ifdef DEUS_WIFI_STA_V1_ENABLE
    deus_wifi_sta_v1_on_event(event);
#endif
    if (event != (system_event_t *)0 &&
        event->event_id == SYSTEM_EVENT_SCAN_DONE &&
        g_scan.state == DEUS_WIFI_SCANNING) {
        /* Real SDK3.4 event_info.scan_done.status: 0 success, 1 failure.
         * Treat a failed RF scan as ERROR, never as an empty AP list.
         */
        g_scan_event_failed=(uint8_t)(event->event_info.scan_done.status!=0u);
        g_scan_done=1u;
    }
    return ESP_OK;
}
void deus_wifi_scan_v0_init(void)
{
    memset(&g_scan,0,sizeof(g_scan));
#ifdef DEUS_WIFI_SERVICE_V3_ENABLE
    v3_stage=0u;
#endif
#ifdef DEUS_WIFI_RF_TRACE_V1_ENABLE
    rf_boot();
#endif
    g_scan.state=DEUS_WIFI_OFF;
    g_scan_done=0u;
    g_scan_event_failed=0u;
#ifdef DEUS_WIFI_WEB_V0_ENABLE
    g_ap_claimed=g_ap_mode=g_ap_start_attempted=g_ap_cleanup_failed=0u;
    g_ap_event_started=0u;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    g_provision_claimed=g_provision_started=0u;g_provision_since=0u;
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
    g_ap_stop_waiting=g_ap_stop_seen=g_ap_stop_confirmed=0u;g_ap_stop_since=0u;
#endif
#endif
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
    g_pair_prepared=g_pair_ready_latched=g_pair_sta_started=g_pair_sta_associated=0u;
    g_pair_started_ms=0u;
#endif
#endif
#ifdef DEUS_WIFI_STA_V1_ENABLE
    deus_wifi_sta_v1_init();
#endif
}
static int failed(esp_err_t result)
{
    g_scan.last_error=(int32_t)result;
    g_scan.state=DEUS_WIFI_ERROR;
    g_scan_done=0u;
    g_scan_event_failed=0u;
    return 0;
}
static int init_radio_common(void)
{
    esp_err_t rc;
    wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();
    RF_MARK(DEUS_RF_TCPIP);
    tcpip_adapter_init();
    RF_MARK(DEUS_RF_EVENT_LOOP);
    rc=esp_event_loop_init(deus_wifi_event,(void *)0);
    if(rc!=ESP_OK)return failed(rc);
    RF_MARK(DEUS_RF_WIFI_INIT);
    rc=esp_wifi_init(&cfg);
    if(rc!=ESP_OK)return failed(rc);
    RF_MARK(DEUS_RF_STORAGE);
    rc=esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if(rc!=ESP_OK)return failed(rc);
    return 1;
}
int deus_wifi_scan_v0_radio_start(void)
{
    esp_err_t rc;
    if (g_scan.state != DEUS_WIFI_OFF) return 0;
#ifdef DEUS_WIFI_WEB_V0_ENABLE
    /* Web V0 owns one cold RF lifecycle. No implicit mode transition. */
    if(g_ap_claimed)return 0;
#endif
    if(!init_radio_common())return 0;
    RF_MARK(DEUS_RF_MODE);
    rc=esp_wifi_set_mode(WIFI_MODE_STA);
    if(rc!=ESP_OK)return failed(rc);
#ifdef DEUS_WIFI_STA_V1_ENABLE
    /* SDK3.4 default auto-connect is TRUE. Disable before start: an SDK
     * background reconnect after DISCONNECTED would violate single-owner
     * fail-closed semantics even without an application retry. API is
     * deprecated in v3.4 but is present and necessary for this SDK. */
    RF_MARK(DEUS_RF_AUTO_CONNECT);
    rc=esp_wifi_set_auto_connect(false);
    if(rc!=ESP_OK)return failed(rc);
#endif
    RF_MARK(DEUS_RF_WIFI_START);
    rc=esp_wifi_start();
    if(rc!=ESP_OK)return failed(rc);
    g_scan.state=DEUS_WIFI_READY;
#ifdef DEUS_WIFI_STA_V1_ENABLE
    deus_wifi_sta_v1_radio_ready();
#endif
    return 1;
}

#ifdef DEUS_WIFI_WEB_V0_ENABLE
static void web_wipe(void *p,size_t n)
{
    volatile uint8_t *q=(volatile uint8_t *)p;
    while(n--)*q++=0;
}
static void web_ap_config(wifi_config_t *cfg)
{
    memset(cfg,0,sizeof(*cfg));
    memcpy(cfg->ap.ssid,"DEUS-OS",7u);
    cfg->ap.ssid_len=7u;
    cfg->ap.channel=6u;
    cfg->ap.max_connection=1u;
    cfg->ap.beacon_interval=100u;
}
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
/* Explicit RF entropy preparation, no STA association and no scan.
 * Keep the scan/STA service disabled and the RF claim sticky. */
int deus_wifi_scan_v0_pair_prepare(uint32_t now)
{
    esp_err_t rc;
    if(g_ap_claimed||g_scan.state!=DEUS_WIFI_OFF)return 0;
    g_ap_claimed=1u;g_pair_started_ms=now;
    g_pair_sta_started=g_pair_sta_associated=0u;
    if(!init_radio_common()){g_ap_cleanup_failed=1u;return 0;}
    RF_MARK(30u);
    rc=esp_wifi_set_mode(WIFI_MODE_STA);
    if(rc!=ESP_OK){g_ap_cleanup_failed=1u;return failed(rc);}
    g_pair_prepared=1u;
    RF_MARK(31u);
    rc=esp_wifi_set_auto_connect(false);
    if(rc!=ESP_OK)return failed(rc);
    g_ap_start_attempted=1u;
    RF_MARK(32u);
    rc=esp_wifi_start();
    if(rc!=ESP_OK)return failed(rc);
    return 1;
}
int deus_wifi_scan_v0_pair_ready(uint32_t now)
{
    wifi_mode_t mode;
    if(!g_pair_prepared||!g_ap_start_attempted||g_ap_cleanup_failed||
       g_scan.state==DEUS_WIFI_ERROR||g_pair_sta_associated)return -1;
    if(!g_pair_ready_latched&&(uint32_t)(now-g_pair_started_ms)>=3000u)return -1;
    if(!g_pair_sta_started||(uint32_t)(now-g_pair_started_ms)<250u)return 0;
    if(esp_wifi_get_mode(&mode)!=ESP_OK||mode!=WIFI_MODE_STA||
       tcpip_adapter_is_netif_up(TCPIP_ADAPTER_IF_AP))return -1;
    /* SDK hardware RNG use in RF-enabled state; entropy sufficiency still
       requires BENCH qualification. No key is emitted by this function. */
    if(!g_pair_ready_latched){RF_MARK(33u);g_pair_ready_latched=1u;}
    return 1;
}
#endif

int deus_wifi_scan_v0_ap_start(const uint8_t *key,size_t len)
{
    wifi_config_t cfg;
    esp_err_t rc;
    size_t i;
    if(!key||len<16u||len>63u||g_scan.state!=DEUS_WIFI_OFF)return 0;
    for(i=0;i<len;++i)if(key[i]<33u||key[i]>126u)return 0;
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
    if(g_pair_prepared){
        if(g_ap_cleanup_failed||!g_pair_ready_latched||!g_ap_start_attempted||!g_pair_sta_started||g_pair_sta_associated)return 0;
        RF_MARK(34u);
        rc=esp_wifi_stop();
        if(rc!=ESP_OK){g_ap_cleanup_failed=1u;return failed(rc);}
        g_ap_start_attempted=0u;
        g_pair_prepared=0u;
    }else
#endif
    {
        if(g_ap_claimed)return 0;
        g_ap_claimed=1u;
        if(!init_radio_common()){g_ap_cleanup_failed=1u;return 0;}
    }
    g_ap_event_started=0u;
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
    g_pair_sta_started=g_pair_sta_associated=0u;
    DEUS_V3_TRACE(DEUS_V5_APSTA_CONFIG);
    /* Configure both interfaces while stopped. No default open AP and
       no saved STA association, even if SDK had loaded old settings. */
    rc=esp_wifi_set_mode(WIFI_MODE_APSTA);
#else
    RF_MARK(DEUS_RF_MODE);
    rc=esp_wifi_set_mode(WIFI_MODE_AP);
#endif
    /* Configure WPA2 before the first esp_wifi_start; never broadcast
       the SDK default open AP. On ambiguous mode failure do not retry. */
    if(rc!=ESP_OK){g_ap_cleanup_failed=1u;return failed(rc);}
    g_ap_mode=1u;
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
    DEUS_V3_TRACE(DEUS_V5_STA_BLANK);
    if(esp_wifi_set_auto_connect(false)!=ESP_OK)return failed(ESP_FAIL);
    memset(&cfg,0,sizeof cfg);
    rc=esp_wifi_set_config(ESP_IF_WIFI_STA,&cfg);
    if(rc==ESP_OK)rc=esp_wifi_get_config(ESP_IF_WIFI_STA,&cfg);
    if(rc==ESP_OK){
        for(i=0;i<sizeof cfg.sta.ssid;i++)if(cfg.sta.ssid[i])rc=ESP_FAIL;
        for(i=0;i<sizeof cfg.sta.password;i++)if(cfg.sta.password[i])rc=ESP_FAIL;
        if(cfg.sta.bssid_set)rc=ESP_FAIL;
    }
    web_wipe(&cfg,sizeof cfg);
    if(rc!=ESP_OK)return failed(rc);
#endif
    web_ap_config(&cfg);
    cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;
    memcpy(cfg.ap.password,key,len);
    RF_MARK(26u);
    rc=esp_wifi_set_config(ESP_IF_WIFI_AP,&cfg);
    web_wipe(&cfg,sizeof(cfg));
    if(rc!=ESP_OK)return failed(rc);
    g_ap_start_attempted=1u;
    RF_MARK(DEUS_RF_WIFI_START);
    rc=esp_wifi_start();
    if(rc!=ESP_OK)return failed(rc);
    return 1;
}
int deus_wifi_scan_v0_ap_ready(uint32_t *ipv4)
{
    tcpip_adapter_ip_info_t ip;
    tcpip_adapter_dhcp_status_t dhcp;
    wifi_mode_t mode;
    if(!ipv4||!g_ap_claimed||!g_ap_start_attempted||g_ap_cleanup_failed||
       g_scan.state==DEUS_WIFI_ERROR)return -1;
    *ipv4=0u;
    DEUS_V3_TRACE(DEUS_V3_AP_VERIFY);
    if(!g_ap_event_started||!tcpip_adapter_is_netif_up(TCPIP_ADAPTER_IF_AP))return 0;
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
    if(g_pair_sta_associated)return -1;
    if(!g_pair_sta_started)return 0;
    if(esp_wifi_get_mode(&mode)!=ESP_OK||mode!=WIFI_MODE_APSTA||
       tcpip_adapter_is_netif_up(TCPIP_ADAPTER_IF_STA))return -1;
#else
    if(esp_wifi_get_mode(&mode)!=ESP_OK||mode!=WIFI_MODE_AP||
       tcpip_adapter_is_netif_up(TCPIP_ADAPTER_IF_STA))return -1;
#endif
    if(tcpip_adapter_dhcps_get_status(TCPIP_ADAPTER_IF_AP,&dhcp)!=ESP_OK)return -1;
    if(dhcp!=TCPIP_ADAPTER_DHCP_STARTED)return 0;
    if(tcpip_adapter_get_ip_info(TCPIP_ADAPTER_IF_AP,&ip)!=ESP_OK)return -1;
    /* Actual SDK little-endian raw IPv4 = 192.168.4.1. Fail closed on drift. */
    if(ip.ip.addr!=UINT32_C(0x0104A8C0)||ip.netmask.addr!=UINT32_C(0x00FFFFFF))return -1;
    *ipv4=ip.ip.addr;
    return 1;
}
int deus_wifi_scan_v0_ap_stop(void)
{
    wifi_config_t cfg;
    esp_err_t rc;
    int ok=1;
    size_t i;
    if(!g_ap_claimed)return 1; /* rejected admission must not touch STA */
    if(g_ap_cleanup_failed)return 0;
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
    /* An explicit STOP while a handoff is draining must never bypass
       the SDK event barrier, repeat stop, or mutate an ambiguous mode. */
    if(g_ap_stop_waiting&&!g_ap_stop_confirmed){
        g_ap_cleanup_failed=1u;
        DEUS_V3_TRACE(DEUS_V4_AP_STOP_FAULT);
        return failed(ESP_FAIL);
    }
#endif
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
    /* AP_STOP and netif-down already proved. Transfer ownership of the
       STILL RUNNING station to provisioning, not to full radio cleanup.
       The disabled AP's ephemeral key remains in SDK RAM until final
       deliberate stop; never enable AP again during this boot. */
    if(g_ap_stop_waiting&&g_ap_stop_confirmed&&g_ap_mode){
        DEUS_V3_TRACE(DEUS_V5_TRANSFER);
        g_ap_mode=0u;g_ap_start_attempted=0u;g_ap_stop_waiting=0u;
        g_provision_claimed=g_provision_started=1u;
        return 1;
    }
#endif
    if(g_ap_start_attempted){
        RF_MARK(27u);
        rc=esp_wifi_stop();
        if(rc!=ESP_OK){g_ap_cleanup_failed=1u;return failed(rc);}
        g_ap_start_attempted=0u;
    }
    if(g_ap_mode){
        /* Only AFTER successful RF stop. Replace the SDK RAM config,
           verify zero password, then select NULL (no radio start). */
        web_ap_config(&cfg);
        cfg.ap.authmode=WIFI_AUTH_OPEN;
        RF_MARK(28u);
        rc=esp_wifi_set_config(ESP_IF_WIFI_AP,&cfg);
        web_wipe(&cfg,sizeof(cfg));
        if(rc!=ESP_OK)ok=0;
        if(esp_wifi_get_config(ESP_IF_WIFI_AP,&cfg)!=ESP_OK)ok=0;
        else for(i=0;i<sizeof(cfg.ap.password);++i)if(cfg.ap.password[i]!=0u)ok=0;
        web_wipe(&cfg,sizeof(cfg));
        RF_MARK(29u);
        if(esp_wifi_set_mode(WIFI_MODE_NULL)!=ESP_OK)ok=0;
        if(!ok){g_ap_cleanup_failed=1u;return failed(ESP_FAIL);}
        g_ap_mode=0u;
    }
    g_ap_event_started=0u;
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
    if(g_pair_prepared){
        RF_MARK(35u);
        if(esp_wifi_set_mode(WIFI_MODE_NULL)!=ESP_OK){g_ap_cleanup_failed=1u;return failed(ESP_FAIL);}
        g_pair_prepared=0u;
    }
#endif
    return 1;
}
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
int deus_wifi_scan_v0_web_claimed(void){return g_ap_claimed!=0u;}
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
static int ap_stop_fault(void)
{
    g_ap_cleanup_failed=1u;
    DEUS_V3_TRACE(DEUS_V4_AP_STOP_FAULT);
    (void)failed(ESP_FAIL);
    return -1;
}
int deus_wifi_scan_v4_ap_stop_begin(uint32_t now)
{
    if(!g_ap_claimed||!g_ap_mode||!g_ap_start_attempted||
       g_ap_cleanup_failed||g_ap_stop_waiting||g_provision_claimed)return -1;
    g_ap_stop_seen=0u;g_ap_stop_confirmed=0u;
    g_ap_stop_since=now;g_ap_stop_waiting=1u;
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
    if(!g_pair_sta_started||g_pair_sta_associated)return ap_stop_fault();
    DEUS_V3_TRACE(DEUS_V5_LIVE_STA_MODE);
    if(esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK)return ap_stop_fault();
    /* Keep STA running. AP_STOP must still be observed before connect. */
#else
    DEUS_V3_TRACE(DEUS_V4_AP_STOP_CALL);
    if(esp_wifi_stop()!=ESP_OK)return ap_stop_fault();
    g_ap_start_attempted=0u; /* consume stop; no subsequent stop replay */
#endif
    DEUS_V3_TRACE(DEUS_V4_AP_STOP_EVENT);
    return 1;
}
int deus_wifi_scan_v4_ap_stop_ready(uint32_t now)
{
    if(!g_ap_stop_waiting||g_ap_cleanup_failed)return -1;
    if((uint32_t)(now-g_ap_stop_since)>=3000u)return ap_stop_fault();
    if(!g_ap_stop_seen||g_ap_event_started)return 0;
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
    if(!g_pair_sta_started||g_pair_sta_associated)return ap_stop_fault();
#endif
    DEUS_V3_TRACE(DEUS_V4_AP_NETIF_DOWN);
    if(tcpip_adapter_is_netif_up(TCPIP_ADAPTER_IF_AP))return 0;
    g_ap_stop_confirmed=1u;
    DEUS_V3_TRACE(DEUS_V4_AP_QUIESCENT);
    return 1;
}
#endif
int deus_wifi_scan_v0_provision_begin(uint32_t now)
{
    wifi_mode_t mode;
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
    /* No esp_wifi_stop/start, no NULL mode in the admitted handoff. */
    if(!g_ap_claimed||g_ap_mode||g_ap_start_attempted||g_ap_cleanup_failed||
       !g_ap_stop_confirmed||!g_provision_claimed||!g_provision_started||
       g_scan.state!=DEUS_WIFI_OFF||!g_pair_sta_started||g_pair_sta_associated)return 0;
    g_provision_since=now;
    DEUS_V3_TRACE(DEUS_V4_STA_MODE_CHECK);
    return esp_wifi_get_mode(&mode)==ESP_OK&&mode==WIFI_MODE_STA;
#else
    if(!g_ap_claimed||g_ap_mode||g_ap_start_attempted||g_ap_cleanup_failed||
       g_pair_prepared||g_provision_claimed||g_scan.state!=DEUS_WIFI_OFF)return 0;
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
    if(!g_ap_stop_confirmed)return 0;
    g_ap_stop_waiting=0u;
#endif
    g_provision_claimed=1u;g_provision_since=now;
    DEUS_V3_TRACE(DEUS_V3_PROVISION_MODE);
    if(esp_wifi_get_mode(&mode)!=ESP_OK||mode!=WIFI_MODE_NULL)return failed(ESP_FAIL);
    /* No AP+STA, no second init, no auto-association. */
    if(esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK)return failed(ESP_FAIL);
    DEUS_V3_TRACE(DEUS_V3_PROVISION_AUTO);
    if(esp_wifi_set_auto_connect(false)!=ESP_OK)return failed(ESP_FAIL);
    g_pair_sta_started=g_pair_sta_associated=0u;
    g_provision_started=1u; /* failed start also requires one cleanup */
    DEUS_V3_TRACE(DEUS_V3_PROVISION_START);
    if(esp_wifi_start()!=ESP_OK)return failed(ESP_FAIL);
    return 1;
#endif
}
int deus_wifi_scan_v0_provision_ready(uint32_t now)
{
    wifi_mode_t mode;
    if(!g_provision_started||g_scan.state!=DEUS_WIFI_OFF||g_pair_sta_associated||
       (uint32_t)(now-g_provision_since)>=3000u)return -1;
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
    if(!g_pair_sta_started||!g_ap_stop_confirmed||g_ap_event_started)return -1;
    DEUS_V3_TRACE(DEUS_V4_STA_MODE_CHECK);
    if(esp_wifi_get_mode(&mode)!=ESP_OK||mode!=WIFI_MODE_STA)return -1;
    DEUS_V3_TRACE(DEUS_V5_STA_READY);
#elif defined(DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE)
    if(!g_pair_sta_started){DEUS_V3_TRACE(DEUS_V4_STA_START_EVENT);return 0;}
    DEUS_V3_TRACE(DEUS_V4_STA_AP_NETIF);
    if(tcpip_adapter_is_netif_up(TCPIP_ADAPTER_IF_AP))return 0;
    DEUS_V3_TRACE(DEUS_V4_STA_MODE_CHECK);
    if(esp_wifi_get_mode(&mode)!=ESP_OK||mode!=WIFI_MODE_STA)return -1;
    DEUS_V3_TRACE(DEUS_V4_STA_READY);
#else
    DEUS_V3_TRACE(DEUS_V3_PROVISION_VERIFY);
    if(!g_pair_sta_started||tcpip_adapter_is_netif_up(TCPIP_ADAPTER_IF_AP))return 0;
    if(esp_wifi_get_mode(&mode)!=ESP_OK||mode!=WIFI_MODE_STA)return -1;
#endif
    g_scan.state=DEUS_WIFI_READY;deus_wifi_sta_v1_radio_ready();return 1;
}
int deus_wifi_scan_v0_provision_stop(void)
{
    int ok=1;
    if(!g_provision_claimed)return 0;
    if(g_provision_started){g_provision_started=0u;DEUS_V3_TRACE(DEUS_V3_PROVISION_STOP);if(esp_wifi_stop()!=ESP_OK)ok=0;}
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
    /* Full stop is deliberate/terminal only. Re-enable AP configuration
       access while stopped, clear and read back the old RAM-only key.
       Never start AP or switch to open authentication while radio runs. */
    if(ok){
        DEUS_V3_TRACE(DEUS_V5_AP_KEY_CLEAR);
        if(esp_wifi_set_mode(WIFI_MODE_AP)!=ESP_OK)ok=0;
        else{
            g_ap_mode=1u;
            if(!deus_wifi_scan_v0_ap_stop())ok=0;
        }
    }
#else
    if(ok){DEUS_V3_TRACE(DEUS_V3_PROVISION_NULL);if(esp_wifi_set_mode(WIFI_MODE_NULL)!=ESP_OK)ok=0;}
#endif
    if(!ok)g_ap_cleanup_failed=1u;
    if(ok){g_scan.state=DEUS_WIFI_OFF;g_scan.last_error=0;}
    else (void)failed(ESP_FAIL);
    return ok;
}
#endif
#endif

int deus_wifi_scan_v0_start(uint32_t now_ms)
{
    esp_err_t rc;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    if(g_ap_claimed)return 0; /* local provisioning owns RF, not DNL scan */
#endif
    if(g_scan.state!=DEUS_WIFI_READY &&
       g_scan.state!=DEUS_WIFI_RESULTS) return 0;
#ifdef DEUS_WIFI_STA_V1_ENABLE
    if(deus_wifi_sta_v1_busy()) return 0;
#endif
    /* Generation 0 is forbidden on the wire. Do not silently wrap an
     * already valid UINT32_MAX scan ID and allow stale AP pages.
     */
    if(g_scan.generation==UINT32_MAX)return failed(ESP_FAIL);
    g_scan.count=0u;
    g_scan.truncated=0u;
    g_scan_done=0u;
    g_scan_event_failed=0u;
    g_scan.started_ms=now_ms;
    g_scan.state=DEUS_WIFI_SCANNING;
    RF_MARK(DEUS_RF_SCAN_START);
    rc=esp_wifi_scan_start((const wifi_scan_config_t *)0,0);
    if(rc!=ESP_OK)return failed(rc);
    RF_MARK(DEUS_RF_SCAN_ACCEPTED);
    ++g_scan.generation;
    return 1;
}
void deus_wifi_scan_v0_poll(uint32_t now_ms)
{
    wifi_ap_record_t found[DEUS_ESP_WIFI_SCAN_MAX_APS];
    uint16_t total=0u,request=DEUS_ESP_WIFI_SCAN_MAX_APS;
    esp_err_t rc;
    uint32_t i;
    if(g_scan.state!=DEUS_WIFI_SCANNING) return;
    if(g_scan_done==0u) {
        if((uint32_t)(now_ms-g_scan.started_ms)>DEUS_ESP_WIFI_SCAN_TIMEOUT_MS) {
            (void)esp_wifi_scan_stop();
            (void)failed(ESP_FAIL);
        }
        return;
    }
    g_scan_done=0u;
    if(g_scan_event_failed!=0u){(void)failed(ESP_FAIL);return;}
    DEUS_V3_TRACE(DEUS_V3_SCAN_COLLECT);
    rc=esp_wifi_scan_get_ap_num(&total);
    if(rc!=ESP_OK){(void)failed(rc);return;}
    if(total<request)request=total;
    if(request!=0u){
        memset(found,0,sizeof(found));
        rc=esp_wifi_scan_get_ap_records(&request,found);
        if(rc!=ESP_OK){(void)failed(rc);return;}
        for(i=0u;i<(uint32_t)request;++i){
            /* Preserve SSID bytes; never assume it is UTF-8. */
            memcpy(g_scan.aps[i].ssid,found[i].ssid,
                   DEUS_ESP_WIFI_SCAN_SSID_MAX);
            g_scan.aps[i].ssid[DEUS_ESP_WIFI_SCAN_SSID_MAX]=0u;
            g_scan.aps[i].channel=found[i].primary;
            g_scan.aps[i].rssi_dbm=found[i].rssi;
            g_scan.aps[i].authmode=(uint8_t)found[i].authmode;
        }
    } else {
        /* Some SDK builds require read-all to release scan dynamic storage;
         * defer this branch to SDK native validation if empty-list cleanup differs. */
    }
    g_scan.count=(uint8_t)request;
    g_scan.truncated=(uint8_t)(total>request ? 1u:0u);
    g_scan.state=DEUS_WIFI_RESULTS;
}
void deus_wifi_scan_v0_snapshot(deus_wifi_scan_v0_t *out)
{
    if(out!=(deus_wifi_scan_v0_t *)0) {
        *out=g_scan;
#ifdef DEUS_WIFI_RF_TRACE_V1_ENABLE
        if(out->state==DEUS_WIFI_OFF)
            out->last_error=(int32_t)deus_rf_trace_status(rf_reset_reason,&rf_previous);
#endif
    }
}
