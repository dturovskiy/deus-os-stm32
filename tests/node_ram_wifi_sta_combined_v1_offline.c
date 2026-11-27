/* Actual STM32 transport and ESP dispatcher, both RAM and OPEN_STA flags.
 * Radio actions are synthetic callbacks; actual SDK layer separately tested.
 * No hardware, credentials, or network access. */
#define main ram_regressions_main
#include "node_ram_transport_v0_offline.c"
#undef main
static deus_wifi_scan_v0_t scan;
static deus_wifi_sta_snapshot_v1_t sta;
static unsigned scans,joins,leaves;
static int mock_scan(void *c,uint32_t now){
 (void)c;(void)now;if(sta.state>DEUS_STA_IDLE)return 0;
 ++scans;++scan.generation;scan.state=DEUS_WIFI_SCANNING;scan.count=0;return 1;
}
static void mock_poll(void *c,uint32_t now){(void)c;(void)now;}
static void mock_scan_snapshot(void *c,deus_wifi_scan_v0_t *out){(void)c;*out=scan;}
static int mock_join(void *c,uint32_t g,uint8_t i,uint32_t now){
 (void)c;(void)now;
 if(g!=scan.generation||scan.state!=DEUS_WIFI_RESULTS||i>=scan.count||scan.aps[i].authmode)return 0;
 ++joins;++sta.generation;sta.state=DEUS_STA_CONNECTING;return 1;
}
static int mock_leave(void *c){
 (void)c;++leaves;sta.state=DEUS_STA_IDLE;sta.ipv4=sta.netmask=sta.gateway=0;return 1;
}
static void mock_sta_snapshot(void *c,deus_wifi_sta_snapshot_v1_t *out){(void)c;*out=sta;}
static node_transport_wifi_snapshot_t wifi_send(uint8_t op,uint32_t g,uint8_t i,uint8_t off,uint8_t err){
 node_transport_wifi_snapshot_t r;
 CK(node_transport_wifi_request(op,g,i,off,kernel_ticks));
 service(1);node_transport_wifi_snapshot_get(&r);
 CK(r.ready&&!r.pending&&r.valid&&r.remote_error==err);
 CK(r.result.type==(err?DNL_ERROR:(uint8_t)(op|0x80)));
 return r;
}
int main(void){
 CK(ram_regressions_main()==0);
 fresh(0);
 memset(&scan,0,sizeof(scan));memset(&sta,0,sizeof(sta));
 scan.state=DEUS_WIFI_READY;sta.state=DEUS_STA_IDLE;
 esp.ops=(deus_wifi_node_ops_v0_t){.context=0,.start_scan=mock_scan,.poll=mock_poll,
   .snapshot=mock_scan_snapshot,.open_join=mock_join,.open_leave=mock_leave,.sta_snapshot=mock_sta_snapshot};
 node_transport_wifi_snapshot_t w=wifi_send(DEUS_WIFI_CMD_CAPS,0,0,0,0);
 CK(w.result.flags==3&&w.result.max_aps==4&&scans==0);
 w=wifi_send(DEUS_WIFI_CMD_SCAN_START,0,0,0,0);
 CK(w.result.generation==1&&scans==1);
 scan.state=DEUS_WIFI_RESULTS;scan.count=2;
 memcpy(scan.aps[0].ssid,"LAB-OPEN",8);scan.aps[0].channel=6;scan.aps[0].rssi_dbm=-40;
 memcpy(scan.aps[1].ssid,"LAB-WPA",7);scan.aps[1].authmode=3;
 w=wifi_send(DEUS_WIFI_CMD_SCAN_STATUS,0,0,0,0);CK(w.result.count==2);
 w=wifi_send(DEUS_WIFI_CMD_SCAN_AP_PAGE,1,0,0,0);
 CK(w.result.page_length==8&&!memcmp(w.result.page,"LAB-OPEN",8)&&w.result.authmode==0);
 wifi_send(DEUS_WIFI_CMD_STA_OPEN_JOIN,2,0,0,DNL_ERR_NOT_READY);
 wifi_send(DEUS_WIFI_CMD_STA_OPEN_JOIN,1,1,0,DNL_ERR_NOT_READY);
 CK(joins==0);
 w=wifi_send(DEUS_WIFI_CMD_STA_OPEN_JOIN,1,0,0,0);CK(w.result.state==DEUS_STA_CONNECTING&&joins==1);
 sta.state=DEUS_STA_IP_READY;sta.ipv4=0x0302010A;sta.netmask=0x00FFFFFF;sta.gateway=0x0102010A;
 w=wifi_send(DEUS_WIFI_CMD_STA_STATUS,0,0,0,0);
 CK(w.result.state==DEUS_STA_IP_READY&&w.result.sta_ipv4==sta.ipv4&&w.result.sta_gateway==sta.gateway);
 /* Same actual shared controller and session while IP is ready. */
 send(DEUS_RAM_CAPS,0,0);send(DEUS_RAM_CLEAR,0,0);
 uint8_t bytes[]={0,0,42};send(DEUS_RAM_APPEND,bytes,3);CK(esp.ram.used==1&&esp.ram.bytes[0]==42);
 w=wifi_send(DEUS_WIFI_CMD_STA_STATUS,0,0,0,0);CK(w.result.sta_ipv4==sta.ipv4);
 w=wifi_send(DEUS_WIFI_CMD_STA_DISCONNECT,0,0,0,0);CK(w.result.state==DEUS_STA_IDLE&&leaves==1);
 CK(scans==1&&joins==1&&esp.ram.used==1);
 puts("PASS ACTUAL_SHARED_TRANSPORT_CAPS3_SCAN_PAGE_OPEN_STA_IP_RAM_LEAVE");
 return 0;
}
