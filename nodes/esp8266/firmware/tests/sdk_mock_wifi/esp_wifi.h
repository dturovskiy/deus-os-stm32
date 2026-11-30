#ifndef ESP_WIFI_H
#define ESP_WIFI_H
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
typedef struct {int magic;} wifi_init_config_t;
#define WIFI_INIT_CONFIG_DEFAULT() ((wifi_init_config_t){.magic=777})
typedef struct {int dummy;} wifi_scan_config_t;
#define WIFI_STORAGE_RAM 1
#define WIFI_MODE_STA 1
#define WIFI_MODE_NULL 0
#define WIFI_MODE_AP 2
#define WIFI_MODE_APSTA 3
typedef int wifi_mode_t;
#define WIFI_AUTH_OPEN 0
#define WIFI_AUTH_WPA2_PSK 3
#define WIFI_FAST_SCAN 0
#define ESP_IF_WIFI_AP 1
#define ESP_IF_WIFI_STA 0
/* SDK3.4 wifi_config_t layout subset used by RAM-only STA candidate. */
typedef union {
    struct {
        uint8_t ssid[32];
        uint8_t password[64];
        uint8_t bssid_set;
        int scan_method;
        struct {int8_t rssi;int authmode;} threshold;
    } sta;
    struct {
        uint8_t ssid[32],password[64],ssid_len,channel;
        int authmode;
        uint8_t ssid_hidden,max_connection;
        uint16_t beacon_interval;
    } ap;
} wifi_config_t;
typedef struct {
 uint8_t bssid[6];
 uint8_t ssid[33];
 uint8_t primary;
 int8_t rssi;
 int authmode;
} wifi_ap_record_t;
esp_err_t esp_wifi_init(const wifi_init_config_t *cfg);
esp_err_t esp_wifi_set_storage(int storage);
esp_err_t esp_wifi_set_mode(int mode);
esp_err_t esp_wifi_start(void);
esp_err_t esp_wifi_stop(void);
esp_err_t esp_wifi_get_mode(wifi_mode_t *mode);
esp_err_t esp_wifi_get_config(int interface,wifi_config_t *config);
esp_err_t esp_wifi_set_config(int interface,const wifi_config_t *config);
esp_err_t esp_wifi_set_auto_connect(bool enable);
esp_err_t esp_wifi_connect(void);
esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t *record);
esp_err_t esp_wifi_disconnect(void);
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *cfg,bool block);
esp_err_t esp_wifi_scan_stop(void);
esp_err_t esp_wifi_scan_get_ap_num(uint16_t *count);
esp_err_t esp_wifi_scan_get_ap_records(uint16_t *count,wifi_ap_record_t *records);
#endif
