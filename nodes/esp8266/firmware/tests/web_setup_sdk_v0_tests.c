/* Actual RF owner + web SDK adapter against in-memory SDK and sockets.
 * No live RF, device, credential, or network access. */
#include "web_setup_sdk_v0.h"
#include "web_http_socket_v0.h"
#include "wifi_scan_v0.h"
#include "esp_wifi.h"
#include "esp_event_loop.h"
#include "tcpip_adapter.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned checks;
#define C(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(2);}}while(0)
static system_event_handler_t ev;
static void *evctx;
static wifi_config_t cfg;
static int mode,ram,started,ap_up,sta_up,dhcp;
static int init_n,start_n,stop_n,config_n,http_n,http_stop_n,poll_n;
static int fail_init,fail_mode,fail_config,fail_start,fail_stop,fail_http,fail_poll,fail_clear;
static uint32_t ip;
static const uint8_t fake[]="synthetic-only-test-key";
void tcpip_adapter_init(void){++init_n;}
esp_err_t esp_event_loop_init(system_event_handler_t f,void *p){ev=f;evctx=p;return ESP_OK;}
esp_err_t esp_wifi_init(const wifi_init_config_t *p){C(p&&p->magic==777);return fail_init?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_set_storage(int v){ram=v;return ESP_OK;}
esp_err_t esp_wifi_set_mode(int v){if(fail_mode)return ESP_FAIL;mode=v;return ESP_OK;}
esp_err_t esp_wifi_get_mode(wifi_mode_t *v){*v=mode;return ESP_OK;}
esp_err_t esp_wifi_set_config(int iface,const wifi_config_t *p){
    C(iface==ESP_IF_WIFI_AP&&mode==WIFI_MODE_AP&&!started&&ram==WIFI_STORAGE_RAM);
    ++config_n;
    if(p->ap.authmode==WIFI_AUTH_WPA2_PSK&&fail_config)return ESP_FAIL;
    if(p->ap.authmode==WIFI_AUTH_OPEN&&fail_clear)return ESP_FAIL;
    cfg=*p;return ESP_OK;
}
esp_err_t esp_wifi_get_config(int iface,wifi_config_t *p){C(iface==ESP_IF_WIFI_AP);*p=cfg;return ESP_OK;}
esp_err_t esp_wifi_start(void){
    ++start_n;
    if(mode==WIFI_MODE_AP){C(cfg.ap.authmode==WIFI_AUTH_WPA2_PSK&&cfg.ap.max_connection==1&&cfg.ap.channel==6&&cfg.ap.ssid_len==7&&memcmp(cfg.ap.ssid,"DEUS-OS",7)==0&&memcmp(cfg.ap.password,fake,sizeof(fake)-1)==0);}
    if(fail_start)return ESP_FAIL;
    started=1;return ESP_OK;
}
esp_err_t esp_wifi_stop(void){++stop_n;if(fail_stop)return ESP_FAIL;started=ap_up=dhcp=0;return ESP_OK;}
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *p,bool b){(void)p;(void)b;return ESP_OK;}
esp_err_t esp_wifi_scan_stop(void){return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_num(uint16_t *n){*n=0;return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_records(uint16_t *n,wifi_ap_record_t *p){(void)n;(void)p;return ESP_OK;}
bool tcpip_adapter_is_netif_up(int iface){return iface==TCPIP_ADAPTER_IF_AP?ap_up:sta_up;}
esp_err_t tcpip_adapter_dhcps_get_status(int iface,tcpip_adapter_dhcp_status_t *s){C(iface==TCPIP_ADAPTER_IF_AP);*s=dhcp?TCPIP_ADAPTER_DHCP_STARTED:TCPIP_ADAPTER_DHCP_INIT;return ESP_OK;}
esp_err_t tcpip_adapter_get_ip_info(int iface,tcpip_adapter_ip_info_t *p){C(iface==TCPIP_ADAPTER_IF_AP);p->ip.addr=ip;p->netmask.addr=0x00ffffffu;return ESP_OK;}
void deus_web_http_socket_init(deus_web_http_socket_v0_t *s){memset(s,0,sizeof(*s));s->listener=s->client=-1;}
int deus_web_http_socket_start(deus_web_http_socket_v0_t *s,uint32_t v,uint16_t port){
    C(v==0x0104a8c0u&&port==80&&ap_up&&dhcp&&!sta_up);++http_n;if(fail_http)return 0;s->listener=1;return 1;
}
int deus_web_http_socket_stop(deus_web_http_socket_v0_t *s){++http_stop_n;s->listener=-1;return 1;}
int deus_web_http_socket_poll(deus_web_http_socket_v0_t *s,uint32_t now){(void)now;C(s->listener==1);++poll_n;return !fail_poll;}
static void reset(void){
    memset(&cfg,0,sizeof(cfg));ev=NULL;evctx=NULL;mode=ram=started=ap_up=sta_up=dhcp=0;
    init_n=start_n=stop_n=config_n=http_n=http_stop_n=poll_n=0;
    fail_init=fail_mode=fail_config=fail_start=fail_stop=fail_http=fail_poll=fail_clear=0;
    ip=0x0104a8c0u;deus_wifi_scan_v0_init();deus_web_sdk_v0_init();
}
static void ap_event(void){system_event_t e={0};e.event_id=SYSTEM_EVENT_AP_START;C(ev&&ev(evctx,&e)==ESP_OK);}
static deus_web_sdk_snapshot_v0_t snap(void){deus_web_sdk_snapshot_v0_t s;deus_web_sdk_v0_snapshot(&s);return s;}
static int key_zero(void){for(size_t i=0;i<sizeof(cfg.ap.password);++i)if(cfg.ap.password[i])return 0;return 1;}
static void ready(void){ap_event();ap_up=dhcp=1;}
int main(void){
    reset();C(init_n==0&&start_n==0&&snap().state==DEUS_WEB_OFF);
    C(deus_web_sdk_v0_start(fake,sizeof(fake)-1,100));C(mode==WIFI_MODE_AP&&started&&http_n==0&&snap().state==DEUS_WEB_STARTING);
    C(!deus_wifi_scan_v0_radio_start());C(!deus_wifi_scan_v0_start(101));C(!deus_web_sdk_v0_start(fake,sizeof(fake)-1,101));
    deus_web_sdk_v0_poll(101);C(http_n==0);ap_event();ap_up=1;deus_web_sdk_v0_poll(102);C(http_n==0);
    dhcp=1;deus_web_sdk_v0_poll(103);C(http_n==1&&snap().state==DEUS_WEB_ACTIVE&&snap().ipv4==ip&&poll_n==1);
    deus_web_sdk_v0_poll(100+DEUS_WEB_V0_TTL_MS);C(snap().state==DEUS_WEB_OFF&&!snap().failed&&stop_n==1&&mode==WIFI_MODE_NULL&&key_zero());
    C(!deus_wifi_scan_v0_radio_start());C(!deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));C(start_n==1&&stop_n==1);
    reset();C(deus_wifi_scan_v0_radio_start());C(!deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));C(started&&mode==WIFI_MODE_STA&&stop_n==0);
    reset();C(deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));deus_web_sdk_v0_poll(DEUS_WEB_V0_START_MS);C(snap().failed&&http_n==0&&stop_n==1&&key_zero());
    reset();fail_init=1;C(!deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));C(snap().failed&&snap().state==DEUS_WEB_FAULT&&start_n==0);
    reset();fail_mode=1;C(!deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));C(snap().failed&&snap().state==DEUS_WEB_FAULT&&start_n==0);
    reset();fail_config=1;C(!deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));C(start_n==0&&mode==WIFI_MODE_NULL&&key_zero());
    reset();fail_start=1;C(!deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));C(stop_n==1&&key_zero()&&mode==WIFI_MODE_NULL);
    reset();C(deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));ready();ip=0x0204a8c0u;deus_web_sdk_v0_poll(1);C(snap().failed&&http_n==0&&stop_n==1);
    reset();C(deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));ready();sta_up=1;deus_web_sdk_v0_poll(1);C(snap().failed&&http_n==0&&stop_n==1);
    reset();C(deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));ready();fail_http=1;deus_web_sdk_v0_poll(1);C(snap().failed&&stop_n==1&&key_zero());
    reset();C(deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));ready();deus_web_sdk_v0_poll(1);fail_poll=1;deus_web_sdk_v0_poll(2);C(snap().failed&&stop_n==1&&key_zero());
    reset();C(deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));ready();deus_web_sdk_v0_poll(1);sta_up=1;deus_web_sdk_v0_poll(250);C(snap().failed&&stop_n==1);
    reset();C(deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));fail_stop=1;C(!deus_web_sdk_v0_stop());C(snap().failed&&snap().state==DEUS_WEB_FAULT&&config_n==1&&cfg.ap.authmode==WIFI_AUTH_WPA2_PSK);C(!deus_web_sdk_v0_stop()&&stop_n==1);
    reset();C(deus_web_sdk_v0_start(fake,sizeof(fake)-1,0));fail_clear=1;C(!deus_web_sdk_v0_stop());C(snap().failed&&snap().state==DEUS_WEB_FAULT&&!started&&mode==WIFI_MODE_NULL);
    printf("WEB_V0_RF_OWNER_MOCK %u CHECKS PASS; DEVICE_IO=NONE\n",checks);return 0;
}
