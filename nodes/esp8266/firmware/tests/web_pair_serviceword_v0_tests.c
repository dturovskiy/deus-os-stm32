/* Actual RF owner + web SDK adapter against in-memory SDK and sockets.
 * No live RF, device, credential, or network access. */
#include "web_setup_sdk_v0.h"
#include "web_pair_v0.h"
#include "wifi_node_sdk_bridge_v0.h"
#include "kernel/node_wifi_client_v0.h"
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
static const uint8_t fake[]="0123456789abcdef0123456789abcdef";
static int derive_n,fail_derive,auto_off;
static uint8_t expected_peer[32];
esp_err_t esp_wifi_set_auto_connect(bool v){C(!v);++auto_off;return ESP_OK;}
esp_err_t esp_wifi_connect(void){C(0);return ESP_FAIL;}
esp_err_t esp_wifi_disconnect(void){C(0);return ESP_FAIL;}
int deus_web_pair_crypto_sdk_v0_derive(const uint8_t *peer,uint8_t *pub,uint8_t *psk){
 C(started&&mode==WIFI_MODE_STA&&auto_off==1&&memcmp(peer,expected_peer,32)==0);
 ++derive_n;if(fail_derive)return 0;for(unsigned i=0;i<32;i++)pub[i]=(uint8_t)(0xa0u+i);
 memcpy(psk,fake,32);return 1;
}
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
    if(mode==WIFI_MODE_STA)C(auto_off==1);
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
    derive_n=fail_derive=auto_off=0;
    for(unsigned i=0;i<32u;i++)expected_peer[i]=(uint8_t)(i+1u);
    ip=0x0104a8c0u;deus_wifi_node_sdk_bridge_v0_init();
}
static void ap_event(void){system_event_t e={0};e.event_id=SYSTEM_EVENT_AP_START;C(ev&&ev(evctx,&e)==ESP_OK);}
static int key_zero(void){for(size_t i=0;i<sizeof(cfg.ap.password);++i)if(cfg.ap.password[i])return 0;return 1;}
static void ready(void){ap_event();ap_up=dhcp=1;}
static deus_wifi_node_dispatch_v0_t rt;
static dnl_controller_t ctrl;
static deus_node_wifi_client_v0_t client;
static uint32_t clock_ms;
static void hello(uint32_t session)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME];size_t n,m;
 dnl_controller_init(&ctrl);deus_node_wifi_client_v0_init(&client);
 C(dnl_controller_hello(&ctrl,session,req,sizeof req,&n)==DNL_OK);
 C(deus_wifi_node_dispatch_v0_process(&rt,req,n,clock_ms,rep,sizeof rep,&m)==DNL_OK);
 C(dnl_controller_receive(&ctrl,rep,m)==DNL_OK);
}
static void boot(void)
{
 deus_wifi_node_ops_v0_t ops;
 reset();clock_ms=100;ops=deus_wifi_node_sdk_bridge_v0_ops();deus_wifi_node_dispatch_v0_init(&rt,&ops);
 hello(0x1234u);
}
static int send_op(uint8_t op,uint8_t idx,uint32_t word,int duplicate)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME],again[DNL_MAX_FRAME];size_t n,m,z;int rc;
 uint8_t selector=op==DEUS_WIFI_CMD_WEB_PUT?idx:op==DEUS_WIFI_CMD_WEB_GET?(uint8_t)(8u+idx):
     op==DEUS_WIFI_CMD_WEB_PREPARE?16u:op==DEUS_WIFI_CMD_WEB_START?17u:op==DEUS_WIFI_CMD_WEB_STATUS?18u:19u;
 C(deus_node_wifi_client_v0_request(&client,&ctrl,DEUS_SVC_WORD_OP,word,selector,DEUS_SVC_SETUP,clock_ms,req,sizeof req,&n)==DNL_OK);
 {dnl_frame_t f;C(dnl_decode(req,n,&f)==DNL_OK&&f.payload_length==6u&&f.payload[4]==selector&&f.payload[5]==1u);}

 C(deus_wifi_node_dispatch_v0_process(&rt,req,n,clock_ms,rep,sizeof rep,&m)==DNL_OK);
 if(duplicate){C(deus_wifi_node_dispatch_v0_process(&rt,req,n,clock_ms,again,sizeof again,&z)==DNL_OK);
 C(z==m&&memcmp(rep,again,m)==0);}
 rc=deus_node_wifi_client_v0_receive(&client,&ctrl,rep,m,clock_ms);
 C(rc==DNL_OK||rc==DNL_REMOTE_ERROR);C(!ctrl.pending);
 return rc==DNL_OK;
}
static uint32_t word_at(const uint8_t *b,unsigned i)
{return (uint32_t)b[4*i]|((uint32_t)b[4*i+1]<<8)|((uint32_t)b[4*i+2]<<16)|((uint32_t)b[4*i+3]<<24);}
static void put_all(void){for(uint8_t i=0;i<8;i++)C(send_op(DEUS_WIFI_CMD_WEB_PUT,i,word_at(expected_peer,i),i==0));}
static void event(int type){system_event_t e={0};e.event_id=type;C(ev&&ev(evctx,&e)==ESP_OK);}
static void poll_at(uint32_t now){clock_ms=now;deus_wifi_node_dispatch_v0_poll(&rt,now);}
static void state(uint8_t expect)
{C(send_op(DEUS_WIFI_CMD_WEB_STATUS,0,0,0));C(client.last_reply.state==expect&&client.last_reply.major==1u);}
static void prepare_ready(void)
{
 put_all();C(send_op(DEUS_WIFI_CMD_WEB_PREPARE,0,0,1));
 C(start_n==1&&init_n==1&&auto_off==1&&mode==WIFI_MODE_STA&&http_n==0);
 state(DEUS_PAIR_PREPARING);poll_at(101u);C(derive_n==0);
 event(SYSTEM_EVENT_STA_START);poll_at(349u);C(derive_n==0);
 poll_at(350u);C(derive_n==1);state(DEUS_PAIR_READY);
}
int main(void)
{
 boot();state(DEUS_PAIR_IDLE);C(start_n==0&&init_n==0);
 C(!send_op(DEUS_WIFI_CMD_WEB_PUT,1,0x99u,0));C(!send_op(DEUS_WIFI_CMD_WEB_PREPARE,0,0,0));C(!send_op(DEUS_WIFI_CMD_WEB_START,0,0,0));
 prepare_ready();
 C(!send_op(DEUS_WIFI_CMD_WEB_START,0,0,0));
 for(uint8_t i=0;i<8;i++){
  uint8_t pub[32];for(unsigned j=0;j<32;j++)pub[j]=(uint8_t)(0xa0u+j);
  C(send_op(DEUS_WIFI_CMD_WEB_GET,i,0,i==3));C(client.last_reply.generation==word_at(pub,i)&&client.last_reply.ap_index==8u+i);
 }
 C(send_op(DEUS_WIFI_CMD_WEB_START,0,0,1));C(start_n==2&&stop_n==1&&mode==WIFI_MODE_AP);
 C(client.last_reply.state==DEUS_PAIR_STARTING&&http_n==0);
 event(SYSTEM_EVENT_STA_STOP);poll_at(351);C(http_n==0);
 ready();poll_at(352);state(DEUS_PAIR_ACTIVE);C(client.last_reply.generation==0x0104a8c0u&&http_n==1);
 C(send_op(DEUS_WIFI_CMD_WEB_STOP,0,0,1));state(DEUS_PAIR_CLOSED);C(stop_n==2&&key_zero()&&mode==WIFI_MODE_NULL);
 C(!send_op(DEUS_WIFI_CMD_WEB_PREPARE,0,0,0));C(!deus_wifi_scan_v0_radio_start());
 boot();prepare_ready();hello(0x9999u);state(DEUS_PAIR_CLOSED);C(stop_n==1&&mode==WIFI_MODE_NULL&&derive_n==1);
 boot();put_all();C(send_op(DEUS_WIFI_CMD_WEB_PREPARE,0,0,0));poll_at(3100u);state(DEUS_PAIR_FAULT);C(stop_n==1&&derive_n==0);
 boot();put_all();C(send_op(DEUS_WIFI_CMD_WEB_PREPARE,0,0,0));event(SYSTEM_EVENT_STA_CONNECTED);poll_at(101);state(DEUS_PAIR_FAULT);C(stop_n==1&&derive_n==0);
 boot();put_all();fail_derive=1;C(send_op(DEUS_WIFI_CMD_WEB_PREPARE,0,0,0));event(SYSTEM_EVENT_STA_START);poll_at(350);state(DEUS_PAIR_FAULT);C(stop_n==1&&derive_n==1&&http_n==0);
 boot();put_all();poll_at(100+DEUS_WEB_PAIR_TIMEOUT_MS);state(DEUS_PAIR_FAULT);C(start_n==0&&stop_n==0);
 boot();prepare_ready();event(SYSTEM_EVENT_STA_CONNECTED);poll_at(351);state(DEUS_PAIR_FAULT);C(stop_n==1);
 boot();{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME];size_t n,m;
 C(deus_node_wifi_client_v0_request(&client,&ctrl,DEUS_SVC_WORD_OP,0u,0u,DEUS_SVC_SETUP,100,req,sizeof req,&n)==DNL_OK);
 C(deus_wifi_node_dispatch_v0_process(&rt,req,n,100,rep,DNL_MAX_FRAME-1,&m)==DNL_OUTPUT_TOO_SMALL);
 C(rt.worker.highest_sequence==1u);
 C(deus_node_wifi_client_v0_timeout(&client,&ctrl,3101,rep,sizeof rep,&m)==DNL_REHANDSHAKE_REQUIRED&&m==0u&&!ctrl.ready);
 C(start_n==0&&init_n==0);
 }
 /* Invalid service/selector/word rejected before TX. Correlated reply must
    echo the exact service and selector; wrong identity cannot consume pending. */
 boot();{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME];size_t n,m;
 C(deus_node_wifi_client_v0_request(&client,&ctrl,DEUS_SVC_WORD_OP,0,18,2,100,req,sizeof req,&n)==DNL_BAD_MESSAGE&&n==0);
 C(deus_node_wifi_client_v0_request(&client,&ctrl,DEUS_SVC_WORD_OP,0,20,1,100,req,sizeof req,&n)==DNL_BAD_MESSAGE&&n==0);
 C(deus_node_wifi_client_v0_request(&client,&ctrl,DEUS_SVC_WORD_OP,1,18,1,100,req,sizeof req,&n)==DNL_BAD_MESSAGE&&n==0);
 C(deus_node_wifi_client_v0_request(&client,&ctrl,DEUS_SVC_WORD_OP,0,18,1,100,req,sizeof req,&n)==DNL_OK);
 C(deus_wifi_node_dispatch_v0_process(&rt,req,n,100,rep,sizeof rep,&m)==DNL_OK);
 dnl_frame_t f;C(dnl_decode(rep,m,&f)==DNL_OK);f.payload[0]=2;
 C(dnl_encode(&f,rep,sizeof rep,&m)==DNL_OK);C(deus_node_wifi_client_v0_receive(&client,&ctrl,rep,m,100)==DNL_BAD_MESSAGE&&ctrl.pending);
 f.payload[0]=1;f.payload[1]=17;
 C(dnl_encode(&f,rep,sizeof rep,&m)==DNL_OK);C(deus_node_wifi_client_v0_receive(&client,&ctrl,rep,m,100)==DNL_BAD_MESSAGE&&ctrl.pending);
 f.payload[1]=18;C(dnl_encode(&f,rep,sizeof rep,&m)==DNL_OK);C(deus_node_wifi_client_v0_receive(&client,&ctrl,rep,m,100)==DNL_OK&&!ctrl.pending);
 C(start_n==0&&init_n==0);
 }
 printf("SERVICE_WORD_DNL_RF_OWNER %u CHECKS PASS; DEVICE_IO=NONE\n",checks);return 0;
}
