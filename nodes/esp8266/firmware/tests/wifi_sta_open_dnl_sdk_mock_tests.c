/* ESP01-016 new opt-in OPEN_AP join over DNL with zero password bytes,
 * shared SDK scan-event loop and frozen REV2 session/sequence/replay.
 * OFFDEVICE GCC mock. No credential provision, network or RF usage.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "deus_node_link.h"
#include "wifi_node_dispatch_v0.h"
#include "wifi_node_sdk_bridge_v0.h"
#include "esp_wifi.h"
#include "esp_event_loop.h"
#include "tcpip_adapter.h"
#define OK(v) do {if(!(v)){fprintf(stderr,"STA_OPEN_DISPATCH_FAIL:%d %s\n",__LINE__,#v);exit(2);}}while(0)
static system_event_handler_t handler;
static void *hctx;
static wifi_ap_record_t aps[2];
static uint32_t config_calls,connect_calls,disconnect_calls,scan_calls,storage_calls;
static uint32_t auto_connect_off,ip_reads;
static wifi_config_t sdk_cfg;
static tcpip_adapter_ip_info_t observed_ip;
static deus_wifi_node_dispatch_v0_t rt;

esp_err_t esp_event_loop_init(system_event_handler_t cb,void *ctx)
{OK(handler==0);handler=cb;hctx=ctx;return ESP_OK;}
void tcpip_adapter_init(void){}
esp_err_t esp_wifi_init(const wifi_init_config_t *p)
{OK(p&&p->magic==777);return ESP_OK;}
esp_err_t esp_wifi_set_storage(int storage)
{OK(storage==WIFI_STORAGE_RAM);++storage_calls;return ESP_OK;}
esp_err_t esp_wifi_set_mode(int mode){OK(mode==WIFI_MODE_STA);return ESP_OK;}
esp_err_t esp_wifi_set_auto_connect(bool en)
{OK(en==false&&storage_calls==1);++auto_connect_off;return ESP_OK;}
esp_err_t esp_wifi_start(void)
{OK(storage_calls==1&&auto_connect_off==1);return ESP_OK;}
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *cfg,bool block)
{OK(cfg==0&&!block);++scan_calls;return ESP_OK;}
esp_err_t esp_wifi_scan_stop(void){return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_num(uint16_t *n)
{OK(n);*n=2;return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_records(uint16_t *n,wifi_ap_record_t *p)
{OK(n&&p&&*n>=2);memcpy(p,aps,sizeof(aps));*n=2;return ESP_OK;}
esp_err_t esp_wifi_set_config(int id,const wifi_config_t *cfg)
{OK(id==ESP_IF_WIFI_STA&&cfg&&storage_calls==1);sdk_cfg=*cfg;++config_calls;return ESP_OK;}
esp_err_t esp_wifi_connect(void)
{++connect_calls;OK(auto_connect_off);return ESP_OK;}
esp_err_t esp_wifi_disconnect(void){++disconnect_calls;return ESP_OK;}
esp_err_t tcpip_adapter_get_ip_info(int id,tcpip_adapter_ip_info_t *p)
{OK(id==TCPIP_ADAPTER_IF_STA&&p);++ip_reads;*p=observed_ip;return ESP_OK;}
static void event(int id)
{
 system_event_t e={0};e.event_id=id;OK(handler&&handler(hctx,&e)==ESP_OK);
}
static void wr32(uint8_t *p,uint32_t u)
{p[0]=(uint8_t)u;p[1]=(uint8_t)(u>>8);p[2]=(uint8_t)(u>>16);p[3]=(uint8_t)(u>>24);}
static uint32_t rd32(const uint8_t *p)
{return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static dnl_frame_t request(uint8_t type,uint16_t seq,uint32_t session)
{
 dnl_frame_t r;
 memset(&r,0,sizeof(r));r.type=type;r.sequence=seq;r.session_id=session;
 return r;
}
static dnl_frame_t send(const dnl_frame_t *f,uint32_t ms)
{
 uint8_t input[DNL_MAX_FRAME],wire[DNL_MAX_FRAME];
 dnl_frame_t out;
 size_t len=0u,n=0u;
 OK(dnl_encode(f,input,sizeof(input),&len)==DNL_OK);
 OK(deus_wifi_node_dispatch_v0_process(&rt,input,len,ms,wire,sizeof(wire),&n)==DNL_OK);
 OK(n!=0&&dnl_decode(wire,n,&out)==DNL_OK);
 return out;
}
static dnl_frame_t send_same_raw(const dnl_frame_t *r,uint32_t ms)
{return send(r,ms);}
static void error(const dnl_frame_t *f,uint8_t expected,uint32_t ms)
{
 dnl_frame_t out=send(f,ms);
 OK(out.type==DNL_ERROR&&out.payload_length==2u);
 OK(out.payload[0]==expected && out.payload[1]==f->type);
}
int main(void)
{
 const uint32_t sid=0x16320001u;
 deus_wifi_node_ops_v0_t ops;
 dnl_frame_t r,o,old;
 uint32_t gen;
 memset(&rt,0,sizeof(rt));memset(aps,0,sizeof(aps));
 memcpy(aps[0].ssid,"FREE-LAB",8);
 aps[0].authmode=0;aps[0].primary=6;aps[0].rssi=-42;
 memcpy(aps[1].ssid,"WPA-LAB",7);
 aps[1].authmode=3;aps[1].primary=11;aps[1].rssi=-35;
 deus_wifi_node_sdk_bridge_v0_init();
 ops=deus_wifi_node_sdk_bridge_v0_ops();
 OK(ops.start_scan && ops.snapshot && ops.poll &&
    ops.open_join && ops.open_leave && ops.sta_snapshot);
 deus_wifi_node_dispatch_v0_init(&rt,&ops);
 OK(config_calls==0&&connect_calls==0&&scan_calls==0&&handler==0);
 r=request(DEUS_WIFI_CMD_STA_OPEN_JOIN,2,sid);
 r.payload_length=5u;wr32(r.payload,1);r.payload[4]=0;
 {
  uint8_t buf[DNL_MAX_FRAME],wire[DNL_MAX_FRAME];
  size_t len=0u,outlen=0u;
  OK(dnl_encode(&r,buf,sizeof(buf),&len)==DNL_OK);
  OK(deus_wifi_node_dispatch_v0_process(&rt,buf,len,1,
            wire,sizeof(wire),&outlen)==DNL_DROP);
  OK(scan_calls==0&&connect_calls==0);
 }
 puts("PASS_DNL_STA_NO_HELLO_NO_RF");

 r=request(DNL_HELLO,1,0);
 r.payload_length=4u;wr32(r.payload,sid);
 o=send(&r,10);OK(o.type==DNL_HELLO_ACK && o.session_id==sid);
 r=request(DEUS_WIFI_CMD_CAPS,2,sid);
 o=send(&r,11);
 OK(o.type==DEUS_WIFI_REPLY_CAPS && o.payload_length==8u &&
    o.payload[2]==3u && scan_calls==0);
 r=request(DEUS_WIFI_CMD_STA_STATUS,3,sid);
 o=send(&r,12);
 OK(o.type==DEUS_WIFI_REPLY_STA_STATUS&&o.payload_length==21u &&
    o.payload[0]==DEUS_STA_DISABLED&&connect_calls==0);
 puts("PASS_DNL_STA_DISABLED_STATUS_NO_SDK_MUTATION");

 r=request(DEUS_WIFI_CMD_SCAN_START,4,sid);
 o=send(&r,20);
 OK(o.type==DEUS_WIFI_REPLY_SCAN_START && scan_calls==1 &&
    auto_connect_off==1 && storage_calls==1);
 gen=rd32(o.payload);
 OK(gen==1u);
 event(SYSTEM_EVENT_SCAN_DONE);
 deus_wifi_node_dispatch_v0_poll(&rt,100);
 r=request(DEUS_WIFI_CMD_SCAN_STATUS,5,sid);
 o=send(&r,101);
 OK(o.type==DEUS_WIFI_REPLY_SCAN_STATUS &&
    o.payload[4]==DEUS_WIFI_RESULTS && o.payload[5]==2);
 puts("PASS_DNL_SCAN_TWO_APS_READY");

 r=request(DEUS_WIFI_CMD_STA_OPEN_JOIN,6,sid);
 r.payload_length=5u;wr32(r.payload,gen+1);r.payload[4]=0;
 error(&r,DNL_ERR_NOT_READY,102);
 OK(config_calls==0&&connect_calls==0);
 r.sequence=7;wr32(r.payload,gen);r.payload[4]=1;
 error(&r,DNL_ERR_NOT_READY,103); /* WPA not exposed over CRC link */
 OK(config_calls==0&&connect_calls==0);
 puts("PASS_DNL_STALE_SCAN_AND_WPA_DENIED");

 r.sequence=8;r.payload[4]=0;old=r;
 o=send(&r,104);
 OK(o.type==DEUS_WIFI_REPLY_STA_OPEN_JOIN &&
    o.payload_length==5 && o.payload[0]==DEUS_STA_CONNECTING &&
    rd32(o.payload+1)==1);
 OK(connect_calls==1 && config_calls==1 && scan_calls==1);
 OK(memcmp(sdk_cfg.sta.ssid,"FREE-LAB",8)==0);
 OK(memcmp(sdk_cfg.sta.password,(uint8_t[64]){0},64)==0);
 o=send_same_raw(&old,105); /* replay cached, never rejoin */
 OK(o.type==DEUS_WIFI_REPLY_STA_OPEN_JOIN&&connect_calls==1);
 r.payload[4]=1; /* conflicting same sequence */
 error(&r,DNL_ERR_BAD_SEQUENCE,106);
 OK(connect_calls==1);
 puts("PASS_DNL_OPEN_AP_ONLY_CONFIG_NULL_PSK_ONE_JOIN_REPLAY_CACHE");

 r=request(DEUS_WIFI_CMD_STA_STATUS,9,sid);
 o=send(&r,107);
 OK(o.type==DEUS_WIFI_REPLY_STA_STATUS &&
    o.payload_length==21 && o.payload[0]==DEUS_STA_CONNECTING);
 event(SYSTEM_EVENT_STA_CONNECTED);
 deus_wifi_node_dispatch_v0_poll(&rt,108);
 observed_ip.ip.addr=0x0302010Au;
 observed_ip.netmask.addr=0x00FFFFFFu;
 observed_ip.gw.addr=0x0102010Au;
 event(SYSTEM_EVENT_STA_GOT_IP);
 deus_wifi_node_dispatch_v0_poll(&rt,109);
 r=request(DEUS_WIFI_CMD_STA_STATUS,10,sid);
 o=send(&r,110);
 OK(o.payload_length==21&&o.payload[0]==DEUS_STA_IP_READY &&
    rd32(o.payload+9)==observed_ip.ip.addr &&
    rd32(o.payload+13)==observed_ip.netmask.addr &&
    rd32(o.payload+17)==observed_ip.gw.addr && ip_reads==1);
 puts("PASS_DNL_STA_CONNECTED_GOT_IP_WITH_NO_CREDENTIAL_LEAK");

 r=request(DEUS_WIFI_CMD_SCAN_START,11,sid);
 error(&r,DNL_ERR_NOT_READY,111);
 OK(scan_calls==1); /* no scanner action while STA connected */
 r=request(DEUS_WIFI_CMD_STA_DISCONNECT,12,sid);
 o=send(&r,112);
 OK(o.type==DEUS_WIFI_REPLY_STA_DISCONNECT &&
    o.payload[0]==DEUS_STA_IDLE);
 OK(disconnect_calls==1&&config_calls==2 &&
    memcmp(&sdk_cfg,&(wifi_config_t){0},sizeof(sdk_cfg))==0);
 puts("PASS_DNL_STA_LEAVE_CLEAR_SDK_RAM");

 /* HELLO new session revokes scan generation; no stale network rejoin. */
 r=request(DNL_HELLO,1,0);r.payload_length=4u;wr32(r.payload,0x16320002);
 o=send(&r,200);OK(o.type==DNL_HELLO_ACK);
 r=request(DEUS_WIFI_CMD_STA_OPEN_JOIN,2,0x16320002);
 r.payload_length=5u;wr32(r.payload,gen);r.payload[4]=0;
 error(&r,DNL_ERR_NOT_READY,201);
 OK(connect_calls==1&&scan_calls==1);
 puts("PASS_DNL_REHELLO_REVOKES_SCAN_JOIN_PERMISSION");

 puts("ESP016_WIFI_OPEN_AP_DNL_STA_EVENT_LOOP=PASS_OFFLINE_NO_RF_NO_SECRETS");
 return 0;
}
