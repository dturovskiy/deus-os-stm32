/* ESP01-016 RAM-only STA/IP SDK3.4 C source test. NO RADIO OR UART.
 * Uses the real optional wifi_scan event loop + wifi_sta_v1.c.
 * Test credentials are dummy literals and MUST NEVER enter logs.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wifi_scan_v0.h"
#include "wifi_sta_v1.h"
#include "esp_wifi.h"
#include "esp_event_loop.h"
#include "tcpip_adapter.h"
#define CHECK(x) do { if(!(x)){fprintf(stderr,"STA_MOCK_FAIL:%d:%s\n",__LINE__,#x);exit(2);} }while(0)
static system_event_handler_t handler;
static void *handler_ctx;
static uint32_t config_calls,connect_calls,disconnect_calls;
static uint32_t scan_calls,storage_ram,config_failed,connect_failed;
static uint32_t disconnect_failed,ip_failed,radio_started;
static wifi_config_t last_config;
static tcpip_adapter_ip_info_t ip_result;

void tcpip_adapter_init(void) {}
esp_err_t esp_event_loop_init(system_event_handler_t fn,void *ctx)
{handler=fn;handler_ctx=ctx;return ESP_OK;}
esp_err_t esp_wifi_init(const wifi_init_config_t *config)
{CHECK(config && config->magic==777);return ESP_OK;}
esp_err_t esp_wifi_set_storage(int storage)
{CHECK(storage==WIFI_STORAGE_RAM);storage_ram=1u;return ESP_OK;}
esp_err_t esp_wifi_set_mode(int mode)
{CHECK(mode==WIFI_MODE_STA && storage_ram);return ESP_OK;}
static uint32_t auto_connect_disabled;
esp_err_t esp_wifi_set_auto_connect(bool en)
{CHECK(!en && storage_ram);auto_connect_disabled=1u;return ESP_OK;}
esp_err_t esp_wifi_start(void)
{CHECK(storage_ram && auto_connect_disabled);radio_started=1u;return ESP_OK;}
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *config,bool block)
{CHECK(config==0 && !block && radio_started);++scan_calls;return ESP_OK;}
esp_err_t esp_wifi_scan_stop(void)
{return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_num(uint16_t *number)
{CHECK(number!=0);*number=0u;return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_records(uint16_t *n,wifi_ap_record_t *ap)
{(void)ap;CHECK(n!=0);return ESP_OK;}
esp_err_t esp_wifi_set_config(int interface,const wifi_config_t *config)
{
 CHECK(interface==ESP_IF_WIFI_STA && config!=0 && storage_ram!=0u);
 ++config_calls;
 if(config_failed)return ESP_FAIL;
 last_config=*config; /* MOCK ONLY, real SDK configured RAM not NVS */
 return ESP_OK;
}
esp_err_t esp_wifi_connect(void)
{++connect_calls;CHECK(storage_ram && radio_started);return connect_failed?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_disconnect(void)
{++disconnect_calls;return disconnect_failed?ESP_FAIL:ESP_OK;}
esp_err_t tcpip_adapter_get_ip_info(int iface,tcpip_adapter_ip_info_t *out)
{
 CHECK(iface==TCPIP_ADAPTER_IF_STA && out!=0);
 if(ip_failed)return ESP_FAIL;
 *out=ip_result;return ESP_OK;
}
static void emit(int event)
{
 system_event_t e={0};
 e.event_id=event;
 CHECK(handler!=0 && handler(handler_ctx,&e)==ESP_OK);
}
static void reset_all(void)
{
 handler=0;handler_ctx=0;
 config_calls=connect_calls=disconnect_calls=0u;
 scan_calls=storage_ram=config_failed=connect_failed=0u;
 auto_connect_disabled=0u;
 disconnect_failed=ip_failed=radio_started=0u;
 memset(&last_config,0,sizeof(last_config));
 memset(&ip_result,0,sizeof(ip_result));
 deus_wifi_scan_v0_init();
}
static deus_wifi_sta_snapshot_v1_t status(void)
{
 deus_wifi_sta_snapshot_v1_t result;
 memset(&result,0xBB,sizeof(result));
 deus_wifi_sta_v1_snapshot(&result);
 return result;
}
static const uint8_t ssid[]={'D','E','U','S','-','T','E','S','T'};
static const uint8_t psk[]={'f','a','k','e','p','a','s','s','w','o','r','d'};
int main(void)
{
 deus_wifi_sta_snapshot_v1_t s;
 uint8_t badssid[]={'D','E',0,'S'};
 reset_all();
 s=status();
 CHECK(s.state==DEUS_STA_DISABLED && !deus_wifi_sta_v1_busy() &&
       config_calls==0 && connect_calls==0);
 CHECK(!deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),psk,sizeof(psk),0u));
 CHECK(deus_wifi_scan_v0_radio_start() && storage_ram==1u && handler!=0);
 CHECK(status().state==DEUS_STA_IDLE);
 CHECK(!deus_wifi_sta_v1_connect_private(NULL,1u,psk,sizeof(psk),1u));
 CHECK(!deus_wifi_sta_v1_connect_private(badssid,sizeof(badssid),psk,sizeof(psk),1u));
 CHECK(!deus_wifi_sta_v1_connect_private(ssid,33u,psk,sizeof(psk),1u));
 CHECK(!deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),psk,7u,1u));
 CHECK(!deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),NULL,8u,1u));
 CHECK(config_calls==0 && connect_calls==0);
 puts("STA_RAM=INVALID_CREDENTIAL_SHAPES_NO_SDK_IO:PASS");

 CHECK(deus_wifi_scan_v0_start(100u));
 CHECK(!deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),psk,sizeof(psk),101u));
 CHECK(config_calls==0 && connect_calls==0);
 emit(SYSTEM_EVENT_SCAN_DONE);
 deus_wifi_scan_v0_poll(102u);
 CHECK(deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),psk,sizeof(psk),103u));
 s=status();
 CHECK(s.state==DEUS_STA_CONNECTING && s.generation==1u &&
       config_calls==1u && connect_calls==1u);
 CHECK(memcmp(last_config.sta.ssid,ssid,sizeof(ssid))==0);
 CHECK(memcmp(last_config.sta.password,psk,sizeof(psk))==0 &&
       last_config.sta.bssid_set==0);
 CHECK(!deus_wifi_scan_v0_start(105u));
 CHECK(!deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),psk,sizeof(psk),106u));
 CHECK(config_calls==1u);
 puts("STA_RAM=ONE_APPROVED_TASK_CALL_SHARED_SCANNER_EXCLUSIVE:PASS");

 emit(SYSTEM_EVENT_STA_CONNECTED);
 CHECK(status().state==DEUS_STA_CONNECTING); /* callback no SDK */
 deus_wifi_sta_v1_poll(110u);
 CHECK(status().state==DEUS_STA_ASSOCIATED);
 ip_result.ip.addr=0x0302010Au;
 ip_result.netmask.addr=0x00FFFFFFu;
 ip_result.gw.addr=0x0102010Au;
 emit(SYSTEM_EVENT_STA_GOT_IP);
 deus_wifi_sta_v1_poll(111u);
 s=status();
 CHECK(s.state==DEUS_STA_IP_READY && s.ipv4==0x0302010Au &&
       s.netmask==0x00FFFFFFu && s.gateway==0x0102010Au);
 CHECK(s.generation==1u && s.last_error==0);
 puts("STA_RAM=CONNECTED_THEN_GOT_IP_SNAPSHOT_NO_CREDENTIALS:PASS");

 emit(SYSTEM_EVENT_STA_DISCONNECTED);
 deus_wifi_sta_v1_poll(112u);
 s=status();
 CHECK(s.state==DEUS_STA_FAILED && s.ipv4==0u &&
       s.gateway==0u && s.netmask==0u);
 deus_wifi_sta_v1_poll(900000u);
 CHECK(connect_calls==1u && !deus_wifi_sta_v1_busy());
 CHECK(!deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),psk,sizeof(psk),113u));
 CHECK(deus_wifi_sta_v1_disconnect_private());
 CHECK(status().state==DEUS_STA_IDLE && status().generation==1u);
 CHECK(memcmp(&last_config,&(wifi_config_t){0},sizeof(last_config))==0);
 puts("STA_RAM=DISCONNECT_NO_AUTO_RECONNECT_AND_SDK_RAM_ERASE:PASS");

 CHECK(deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),NULL,0u,1000u));
 CHECK(status().generation==2u && status().state==DEUS_STA_CONNECTING);
 CHECK(memcmp(last_config.sta.password,(uint8_t[64]){0},64u)==0);
 deus_wifi_sta_v1_poll(1000u+DEUS_ESP_WIFI_STA_JOIN_DEADLINE_MS+1u);
 CHECK(status().state==DEUS_STA_FAILED && connect_calls==2u &&
       disconnect_calls>=2u);
 CHECK(deus_wifi_sta_v1_disconnect_private());
 puts("STA_RAM=OPEN_AP_EXPLICIT_ONLY_TIMEOUT_FAIL_CLOSED:PASS");

 config_failed=1u;
 CHECK(!deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),psk,sizeof(psk),1u));
 CHECK(status().state==DEUS_STA_FAILED && connect_calls==2u);
 config_failed=0u;
 CHECK(deus_wifi_sta_v1_disconnect_private());
 connect_failed=1u;
 CHECK(!deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),psk,sizeof(psk),2u));
 CHECK(status().state==DEUS_STA_FAILED && connect_calls==3u);
 connect_failed=0u;
 CHECK(deus_wifi_sta_v1_disconnect_private());
 puts("STA_RAM=SDK_CONFIG_AND_CONNECT_ERRORS_STICKY_NO_RETRY:PASS");

 CHECK(deus_wifi_sta_v1_connect_private(ssid,sizeof(ssid),psk,sizeof(psk),100u));
 emit(SYSTEM_EVENT_STA_CONNECTED);
 deus_wifi_sta_v1_poll(101u);
 ip_failed=1u;
 emit(SYSTEM_EVENT_STA_GOT_IP);
 deus_wifi_sta_v1_poll(102u);
 CHECK(status().state==DEUS_STA_FAILED && status().ipv4==0u);
 ip_failed=0u;
 CHECK(deus_wifi_sta_v1_disconnect_private());
 CHECK(config_calls>=8u);
 puts("STA_RAM=IP_INFORMATION_ERROR_FAILS_CLOSED:PASS");
 puts("ESP016_STA_IP_SDK_V34_MOCK=PASS_NO_UART_NO_RF_NO_FLASH_NO_REAL_PASSWORD");
 return 0;
}
