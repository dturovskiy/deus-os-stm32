/* ESP01-016 isolated RAM-only ESP8266 STA/IP service.
 * No password serialization/storage, no UART command, no auto-connect.
 * SDK3.4 active Wi-Fi event loop is exclusively owned by wifi_scan_v0.c.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "wifi_sta_v1.h"
#include "wifi_scan_v0.h"
#include "esp_wifi.h"
#include "esp_event_loop.h"
#include "tcpip_adapter.h"
#include "esp_err.h"

static deus_wifi_sta_snapshot_v1_t g;
static volatile uint8_t ev_connected,ev_got_ip,ev_disconnected;

static void wipe(void *p,size_t n)
{
    volatile uint8_t *b=(volatile uint8_t *)p;
    while(n--!=0u)*b++=0u;
}
static void clear_address(void)
{
    g.ipv4=0u;g.netmask=0u;g.gateway=0u;
}
/* The SDK was configured with WIFI_STORAGE_RAM at radio init. This
 * updates its in-RAM STA config without ever writing NVS. */
static esp_err_t clear_sdk_ram_credentials(void)
{
    wifi_config_t blank;
    esp_err_t rc;
    memset(&blank,0,sizeof(blank));
    rc=esp_wifi_set_config(ESP_IF_WIFI_STA,&blank);
    wipe(&blank,sizeof(blank));
    return rc;
}
static void fault(esp_err_t error)
{
    clear_address();
    g.last_error=(int32_t)error;
    g.state=DEUS_STA_FAILED;
    ev_connected=ev_got_ip=ev_disconnected=0u;
}
void deus_wifi_sta_v1_init(void)
{
    memset(&g,0,sizeof(g));
    g.state=DEUS_STA_DISABLED;
    ev_connected=ev_got_ip=ev_disconnected=0u;
}
void deus_wifi_sta_v1_radio_ready(void)
{
    if(g.state==DEUS_STA_DISABLED)
        g.state=DEUS_STA_IDLE;
}
static int legal_bytes(const uint8_t *b,uint8_t len)
{
    uint8_t i;
    if(b==0)return len==0u;
    for(i=0u;i<len;++i)
        if(b[i]==0u)return 0;
    return 1;
}
int deus_wifi_sta_v1_busy(void)
{
    return g.state==DEUS_STA_CONNECTING ||
           g.state==DEUS_STA_ASSOCIATED ||
           g.state==DEUS_STA_IP_READY;
}
int deus_wifi_sta_v1_connect_private(
    const uint8_t *ssid,uint8_t ssid_len,
    const uint8_t *psk,uint8_t psk_len,uint32_t now_ms)
{
    wifi_config_t cfg;
    deus_wifi_scan_v0_t scan;
    esp_err_t rc;
    if(g.state!=DEUS_STA_IDLE || g.generation==UINT32_MAX ||
       ssid==0 || ssid_len==0u || ssid_len>DEUS_ESP_WIFI_STA_MAX_SSID ||
       !legal_bytes(ssid,ssid_len) ||
       (psk_len!=0u && (psk_len<8u || psk_len>DEUS_ESP_WIFI_STA_MAX_PSK)) ||
       !legal_bytes(psk,psk_len))
        return 0;
    deus_wifi_scan_v0_snapshot(&scan);
    if(scan.state!=DEUS_WIFI_READY && scan.state!=DEUS_WIFI_RESULTS)
        return 0; /* no Wi-Fi join during asynchronous scan */
    memset(&cfg,0,sizeof(cfg));
    memcpy(cfg.sta.ssid,ssid,ssid_len);
    if(psk_len!=0u)memcpy(cfg.sta.password,psk,psk_len);
    cfg.sta.bssid_set=0;
    rc=esp_wifi_set_config(ESP_IF_WIFI_STA,&cfg);
    wipe(&cfg,sizeof(cfg));
    if(rc!=ESP_OK) {
        fault(rc);
        return 0;
    }
    clear_address();
    ev_connected=ev_got_ip=ev_disconnected=0u;
    g.started_ms=now_ms;
    g.state=DEUS_STA_CONNECTING;
    ++g.generation;
    rc=esp_wifi_connect();
    if(rc!=ESP_OK) {
        (void)clear_sdk_ram_credentials();
        fault(rc);
        return 0;
    }
    return 1;
}
int deus_wifi_sta_v1_disconnect_private(void)
{
    esp_err_t a,b;
    if(g.state==DEUS_STA_DISABLED)
        return 0;
    /* SDK storage was explicitly set to WIFI_STORAGE_RAM at radio init;
     * replacing the current config erases the in-RAM SDK PSK. */
    a=esp_wifi_disconnect();
    b=clear_sdk_ram_credentials();
    clear_address();
    ev_connected=ev_got_ip=ev_disconnected=0u;
    if(a!=ESP_OK || b!=ESP_OK) {
        fault(a!=ESP_OK?a:b);
        return 0;
    }
    g.last_error=0;
    g.state=DEUS_STA_IDLE;
    return 1;
}
void deus_wifi_sta_v1_on_event(const void *sdk_event)
{
    const system_event_t *e=(const system_event_t *)sdk_event;
    if(e==0 || !deus_wifi_sta_v1_busy())return;
    if(e->event_id==SYSTEM_EVENT_STA_CONNECTED)
        ev_connected=1u;
    else if(e->event_id==SYSTEM_EVENT_STA_GOT_IP)
        ev_got_ip=1u;
    else if(e->event_id==SYSTEM_EVENT_STA_DISCONNECTED)
        ev_disconnected=1u;
}
void deus_wifi_sta_v1_poll(uint32_t now_ms)
{
    tcpip_adapter_ip_info_t ip;
    esp_err_t rc;
    if(!deus_wifi_sta_v1_busy())return;
    if(ev_disconnected) {
        (void)clear_sdk_ram_credentials();
        fault(ESP_FAIL);
        return; /* never auto reconnect, SDK RAM PSK cleared */
    }
    if(ev_connected) {
        ev_connected=0u;
        if(g.state==DEUS_STA_CONNECTING)
            g.state=DEUS_STA_ASSOCIATED;
    }
    if(ev_got_ip) {
        ev_got_ip=0u;
        memset(&ip,0,sizeof(ip));
        rc=tcpip_adapter_get_ip_info(TCPIP_ADAPTER_IF_STA,&ip);
        if(rc!=ESP_OK || ip.ip.addr==0u) {
            fault(rc==ESP_OK?ESP_FAIL:rc);
            return;
        }
        g.ipv4=ip.ip.addr;
        g.netmask=ip.netmask.addr;
        g.gateway=ip.gw.addr;
        g.state=DEUS_STA_IP_READY;
    }
    if(g.state!=DEUS_STA_IP_READY &&
       (uint32_t)(now_ms-g.started_ms)>DEUS_ESP_WIFI_STA_JOIN_DEADLINE_MS)
    {
        (void)esp_wifi_disconnect(); /* one fail-closed disconnect only */
        (void)clear_sdk_ram_credentials();
        fault(ESP_FAIL);
    }
}
void deus_wifi_sta_v1_snapshot(deus_wifi_sta_snapshot_v1_t *out)
{
    if(out!=0)*out=g; /* never contain SSID or password */
}
