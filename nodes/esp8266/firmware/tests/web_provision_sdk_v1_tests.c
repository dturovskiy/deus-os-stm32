#include "web_setup_sdk_v0.h"
#include "web_http_socket_v0.h"
#include "wifi_scan_v0.h"
#include "wifi_sta_v1.h"
#include "esp_wifi.h"
#include "esp_event_loop.h"
#include "tcpip_adapter.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static unsigned checks;
#define C(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(2);}}while(0)
static system_event_handler_t ev;static void *ctx;
static int mode,started,ap_up,sta_up,ram,auto_off,starts,stops,joins,leaves,init_n,submit,fail_stop,fail_join,fail_sta_start,fail_ip,auth,dhcp,fail_readback;
static wifi_config_t apcfg,stacfg;
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
static int fail_live_mode,live_switches,ap_queries_after_transfer;
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
static int dashboard_test_loopback;
#endif
#endif
static const uint8_t key[]="synthetic-setup-key";
static int zero(const void *p,size_t n){const uint8_t *b=p;while(n--)if(*b++)return 0;return 1;}
static void event(int id){system_event_t e={0};e.event_id=id;C(ev&&ev(ctx,&e)==ESP_OK);}
void tcpip_adapter_init(void){++init_n;}
esp_err_t esp_event_loop_init(system_event_handler_t f,void *p){ev=f;ctx=p;return ESP_OK;}
esp_err_t esp_wifi_init(const wifi_init_config_t *p){C(p&&p->magic==777);return ESP_OK;}
esp_err_t esp_wifi_set_storage(int v){ram=v;return ESP_OK;}
esp_err_t esp_wifi_set_mode(int v){
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 if(started){C(mode==WIFI_MODE_APSTA&&v==WIFI_MODE_STA);++live_switches;if(fail_live_mode)return ESP_FAIL;}
#else
 C(!started&&v!=WIFI_MODE_APSTA);
#endif
 mode=v;return ESP_OK;
}
esp_err_t esp_wifi_get_mode(wifi_mode_t *v){*v=mode;return ESP_OK;}
esp_err_t esp_wifi_set_auto_connect(bool v){C(!v);++auto_off;return ESP_OK;}
esp_err_t esp_wifi_set_config(int iface,const wifi_config_t *p){
 C(ram==WIFI_STORAGE_RAM);
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 if(iface==ESP_IF_WIFI_AP){C(!started&&(mode==WIFI_MODE_AP||mode==WIFI_MODE_APSTA));apcfg=*p;}
 else{C((!started&&mode==WIFI_MODE_APSTA&&zero(p->sta.ssid,sizeof p->sta.ssid)&&zero(p->sta.password,sizeof p->sta.password))||(started&&mode==WIFI_MODE_STA&&!ap_up));stacfg=*p;}
#else
 if(iface==ESP_IF_WIFI_AP){C(!started&&mode==WIFI_MODE_AP);apcfg=*p;}
 else {C(started&&mode==WIFI_MODE_STA&&zero(apcfg.ap.password,sizeof apcfg.ap.password));stacfg=*p;}
#endif
 return ESP_OK;
}
esp_err_t esp_wifi_get_config(int iface,wifi_config_t *p){*p=iface==ESP_IF_WIFI_AP?apcfg:stacfg;if(iface==ESP_IF_WIFI_STA&&fail_readback)p->sta.password[0]=1;return ESP_OK;}
esp_err_t esp_wifi_start(void){
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 C(!started&&(mode==WIFI_MODE_STA||mode==WIFI_MODE_APSTA));C(starts<2);
 if(mode==WIFI_MODE_APSTA)C(auto_off==2&&zero(stacfg.sta.ssid,sizeof stacfg.sta.ssid)&&zero(stacfg.sta.password,sizeof stacfg.sta.password)&&apcfg.ap.authmode==WIFI_AUTH_WPA2_PSK&&memcmp(apcfg.ap.password,key,sizeof key-1)==0);
#else
 C(mode==WIFI_MODE_STA||mode==WIFI_MODE_AP);
 if(mode==WIFI_MODE_AP)C(apcfg.ap.authmode==WIFI_AUTH_WPA2_PSK&&memcmp(apcfg.ap.password,key,sizeof key-1)==0);
#endif
 ++starts;
 if(fail_sta_start&&mode==WIFI_MODE_STA&&starts==3)return ESP_FAIL;
 started=1;return ESP_OK;
}
esp_err_t esp_wifi_stop(void){++stops;if(fail_stop)return ESP_FAIL;started=ap_up=sta_up=0;return ESP_OK;}
esp_err_t esp_wifi_connect(void){C(started&&mode==WIFI_MODE_STA&&stacfg.sta.threshold.authmode==WIFI_AUTH_WPA2_PSK&&stacfg.sta.scan_method==WIFI_FAST_SCAN&&memcmp(stacfg.sta.ssid,"Test Home",9)==0&&memcmp(stacfg.sta.password,"test-only123",12)==0);++joins;return fail_join?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_disconnect(void){C(started&&mode==WIFI_MODE_STA);++leaves;return ESP_OK;}
esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t *p){p->authmode=auth;return ESP_OK;}
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *p,bool b){(void)p;(void)b;C(0);return ESP_FAIL;}
esp_err_t esp_wifi_scan_stop(void){return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_num(uint16_t *n){*n=0;return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_records(uint16_t *n,wifi_ap_record_t *p){(void)n;(void)p;return ESP_OK;}
bool tcpip_adapter_is_netif_up(int iface){
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 if(iface==TCPIP_ADAPTER_IF_AP&&mode==WIFI_MODE_STA&&live_switches)++ap_queries_after_transfer;
#endif
 return iface==TCPIP_ADAPTER_IF_AP?ap_up:sta_up;
}
esp_err_t tcpip_adapter_dhcps_get_status(int iface,tcpip_adapter_dhcp_status_t *p){C(iface==TCPIP_ADAPTER_IF_AP);*p=TCPIP_ADAPTER_DHCP_STARTED;return ESP_OK;}
esp_err_t tcpip_adapter_dhcpc_get_status(int iface,tcpip_adapter_dhcp_status_t *p){C(iface==TCPIP_ADAPTER_IF_STA);*p=dhcp?TCPIP_ADAPTER_DHCP_STARTED:TCPIP_ADAPTER_DHCP_STOPPED;return ESP_OK;}
esp_err_t tcpip_adapter_get_ip_info(int iface,tcpip_adapter_ip_info_t *p){memset(p,0,sizeof *p);if(iface==TCPIP_ADAPTER_IF_AP){p->ip.addr=0x0104a8c0;p->netmask.addr=0x00ffffff;return ESP_OK;}
 if(fail_ip)return ESP_FAIL;
 #ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
 if(dashboard_test_loopback){p->ip.addr=0x0100007f;p->netmask.addr=0x000000ff;p->gw.addr=0x0100007f;return ESP_OK;}
 #endif
 p->ip.addr=0x6401a8c0;p->netmask.addr=0x00ffffff;p->gw.addr=0x0101a8c0;return ESP_OK;}
void deus_web_http_socket_init(deus_web_http_socket_v0_t *s){memset(s,0,sizeof *s);s->listener=s->client=-1;}
int deus_web_http_socket_start(deus_web_http_socket_v0_t *s,uint32_t ip,uint16_t port){
#ifdef DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE
 C(ip==0x0104a8c0&&port==80&&mode==WIFI_MODE_APSTA&&ap_up&&!sta_up&&!joins);
#else
 C(ip==0x0104a8c0&&port==80&&mode==WIFI_MODE_AP&&ap_up&&!sta_up);
#endif
 s->listener=1;return 1;}
int deus_web_http_socket_stop(deus_web_http_socket_v0_t *s){s->listener=s->client=-1;return 1;}
int deus_web_http_socket_poll(deus_web_http_socket_v0_t *s,uint32_t now){(void)now;C(s->listener==1);return 1;}
int deus_web_http_socket_take_join(deus_web_http_socket_v0_t *s,deus_web_join_v1_t *j){(void)s;if(!submit)return 0;submit=0;memset(j,0,sizeof *j);memcpy(j->ssid,"Test Home",9);j->ssid_len=9;memcpy(j->psk,"test-only123",12);j->psk_len=12;return 1;}
static void poll(uint32_t t){deus_web_sdk_v0_poll(t);deus_wifi_sta_v1_poll(t);}
static deus_wifi_sta_snapshot_v1_t sta(void){deus_wifi_sta_snapshot_v1_t s;deus_wifi_sta_v1_snapshot(&s);return s;}
static deus_web_sdk_snapshot_v0_t web(void){deus_web_sdk_snapshot_v0_t s;deus_web_sdk_v0_snapshot(&s);return s;}
static void boot(void){
 mode=started=ap_up=sta_up=ram=auto_off=starts=stops=joins=leaves=init_n=submit=fail_stop=fail_join=fail_sta_start=fail_ip=fail_readback=0;auth=WIFI_AUTH_WPA2_PSK;dhcp=1;
 memset(&apcfg,0,sizeof apcfg);memset(&stacfg,0,sizeof stacfg);ev=NULL;ctx=NULL;
 deus_wifi_scan_v0_init();deus_web_sdk_v0_init();C(!starts&&!init_n);
 C(deus_wifi_scan_v0_pair_prepare(0));event(SYSTEM_EVENT_STA_START);C(deus_wifi_scan_v0_pair_ready(250)==1);
 C(deus_web_sdk_v0_start(key,sizeof key-1,251));event(SYSTEM_EVENT_STA_STOP);event(SYSTEM_EVENT_AP_START);ap_up=1;poll(252);
 C(web().state==DEUS_WEB_ACTIVE&&starts==2&&stops==1&&init_n==1&&sta().state==DEUS_STA_DISABLED);
}
static void stage(void){submit=1;poll(300);C(starts==2&&stops==1&&web().state==DEUS_WEB_ACTIVE&&!joins);poll(1049);C(starts==2&&!joins);}
static void handoff(void){stage();poll(1050);C(starts==3&&stops==2&&mode==WIFI_MODE_STA&&!ap_up&&zero(apcfg.ap.password,sizeof apcfg.ap.password)&&auto_off==2&&!joins&&web().state==DEUS_WEB_OFF);C(!deus_wifi_scan_v0_radio_start()&&!deus_wifi_scan_v0_start(1051));event(SYSTEM_EVENT_STA_START);poll(1051);}
int main(void){
 boot();handoff();C(joins==1&&sta().state==DEUS_STA_CONNECTING&&sta().generation==1);event(SYSTEM_EVENT_STA_CONNECTED);sta_up=1;poll(1052);C(sta().state==DEUS_STA_ASSOCIATED);
 event(SYSTEM_EVENT_STA_GOT_IP);poll(1053);C(sta().state==DEUS_STA_IP_READY&&sta().ipv4==0x6401a8c0&&sta().gateway==0x0101a8c0);
 C(deus_web_sdk_v1_disconnect());C(stops==3&&leaves==1&&!started&&mode==WIFI_MODE_NULL&&zero(stacfg.sta.password,sizeof stacfg.sta.password)&&sta().state==DEUS_STA_IDLE);C(!deus_web_sdk_v1_disconnect());
 boot();stage();C(deus_web_sdk_v0_stop());poll(1050);C(starts==2&&stops==2&&!joins&&zero(apcfg.ap.password,sizeof apcfg.ap.password));
 boot();stage();fail_stop=1;poll(1050);C(starts==2&&stops==2&&!joins&&sta().state==DEUS_STA_FAILED);
 boot();stage();fail_sta_start=1;poll(1050);C(starts==3&&stops==3&&!joins&&sta().state==DEUS_STA_FAILED);
 boot();stage();poll(1050);poll(4050);C(stops==3&&!joins&&sta().state==DEUS_STA_FAILED);
 boot();fail_join=1;handoff();C(joins==1&&stops==3&&sta().state==DEUS_STA_FAILED&&zero(stacfg.sta.password,sizeof stacfg.sta.password));
 boot();handoff();event(SYSTEM_EVENT_STA_DISCONNECTED);poll(1052);poll(1053);C(stops==3&&sta().state==DEUS_STA_FAILED&&zero(stacfg.sta.password,sizeof stacfg.sta.password));
 boot();handoff();event(SYSTEM_EVENT_STA_GOT_IP);sta_up=1;poll(1052);poll(1053);C(stops==3&&sta().state==DEUS_STA_FAILED&&zero(stacfg.sta.password,sizeof stacfg.sta.password));
 boot();handoff();event(SYSTEM_EVENT_STA_CONNECTED);sta_up=1;auth=WIFI_AUTH_OPEN;event(SYSTEM_EVENT_STA_GOT_IP);poll(1052);poll(1053);C(stops==3&&sta().state==DEUS_STA_FAILED&&zero(stacfg.sta.password,sizeof stacfg.sta.password));
 boot();handoff();poll(21052);poll(21053);C(stops==3&&sta().state==DEUS_STA_FAILED&&zero(stacfg.sta.password,sizeof stacfg.sta.password));
 boot();handoff();event(SYSTEM_EVENT_STA_CONNECTED);sta_up=1;event(SYSTEM_EVENT_STA_GOT_IP);poll(1052);poll(301050);C(sta().state==DEUS_STA_IDLE&&stops==3&&zero(stacfg.sta.password,sizeof stacfg.sta.password));
 boot();handoff();fail_stop=1;C(!deus_web_sdk_v1_disconnect());C(stops==3&&leaves==1&&sta().state==DEUS_STA_FAILED);C(!deus_web_sdk_v1_disconnect()&&stops==3&&leaves==1);
 boot();handoff();fail_readback=1;C(!deus_web_sdk_v1_disconnect());C(stops==3&&leaves==1&&!started&&sta().state==DEUS_STA_FAILED);C(!deus_web_sdk_v1_disconnect()&&stops==3);
 printf("WEB_V1_AP_STA_OWNER_MOCK %u CHECKS PASS DEVICE_IO=NONE\n",checks);return 0;
}
