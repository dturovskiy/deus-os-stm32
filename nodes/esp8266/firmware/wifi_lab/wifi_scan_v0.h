#ifndef DEUS_ESP_WIFI_SCAN_V0_H
#define DEUS_ESP_WIFI_SCAN_V0_H
#include <stdint.h>
#include <stddef.h>

/* ESP8266 RTOS SDK v3.4 Wi-Fi STA / bounded AP scan service.
 * SOURCE-ONLY candidate; NOT wired to existing Node Link REV2, NOT
 * built/flashed or run on ESP hardware. No SSID/password stored.
 * All functions called in an ESP application TASK, not ISR / callback.
 */
#define DEUS_ESP_WIFI_SCAN_MAX_APS 4u
#define DEUS_ESP_WIFI_SCAN_SSID_MAX 32u
#define DEUS_ESP_WIFI_SCAN_TIMEOUT_MS 8000u
/* V3 diagnostic stages are local numeric identifiers, never credentials.
 * The UART owner only reads the last boundary; it never calls the SDK. */
#ifdef DEUS_WIFI_SERVICE_V3_ENABLE
enum {
 DEUS_V3_HTTP_OPEN=36,DEUS_V3_HTTP_BIND,DEUS_V3_HTTP_ACCEPT,
 DEUS_V3_HTTP_RECV,DEUS_V3_HTTP_SEND,DEUS_V3_HTTP_CLOSE,
 DEUS_V3_AP_VERIFY,DEUS_V3_PROVISION_MODE,DEUS_V3_PROVISION_AUTO,
 DEUS_V3_PROVISION_START,DEUS_V3_PROVISION_VERIFY,
 DEUS_V3_STA_CONFIG,DEUS_V3_STA_CONNECT,DEUS_V3_STA_DISCONNECT,
 DEUS_V3_STA_CLEAR,DEUS_V3_STA_READBACK,DEUS_V3_STA_IP,
 DEUS_V3_STA_DHCP,DEUS_V3_STA_AP_INFO,DEUS_V3_PROVISION_STOP,
 DEUS_V3_PROVISION_NULL,DEUS_V3_KX,DEUS_V3_SCAN_COLLECT,
 DEUS_V4_AP_STOP_CALL=59,DEUS_V4_AP_STOP_EVENT,DEUS_V4_AP_NETIF_DOWN,
 DEUS_V4_AP_QUIESCENT,DEUS_V4_STA_START_EVENT,DEUS_V4_STA_AP_NETIF,
 DEUS_V4_STA_MODE_CHECK,DEUS_V4_STA_READY,DEUS_V4_AP_STOP_FAULT,
 DEUS_V5_APSTA_CONFIG=68,DEUS_V5_STA_BLANK,DEUS_V5_LIVE_STA_MODE,
 DEUS_V5_TRANSFER,DEUS_V5_STA_READY,DEUS_V5_AP_KEY_CLEAR
};
void deus_wifi_v3_trace(uint32_t stage);
uint32_t deus_wifi_v3_last_stage(void);
#define DEUS_V3_TRACE(n) deus_wifi_v3_trace(n)
#else
#define DEUS_V3_TRACE(n) ((void)0)
#endif
typedef enum {
    DEUS_WIFI_OFF=0,
    DEUS_WIFI_READY=1,
    DEUS_WIFI_SCANNING=2,
    DEUS_WIFI_RESULTS=3,
    DEUS_WIFI_ERROR=4
} deus_wifi_scan_state_v0_t;
typedef struct {
    uint8_t ssid[DEUS_ESP_WIFI_SCAN_SSID_MAX+1u];
    uint8_t channel;
    int8_t rssi_dbm;
    uint8_t authmode;
} deus_wifi_ap_v0_t;
typedef struct {
    deus_wifi_scan_state_v0_t state;
    uint8_t count;
    uint8_t truncated;
    uint8_t reserved;
    int32_t last_error;
    uint32_t generation;
    uint32_t started_ms;
    deus_wifi_ap_v0_t aps[DEUS_ESP_WIFI_SCAN_MAX_APS];
} deus_wifi_scan_v0_t;

void deus_wifi_scan_v0_init(void);
/* Enters STA-only mode, no credentials, no AP join, no TCP, no NodeLink TX. */
int deus_wifi_scan_v0_radio_start(void);
/* Starts one nonblocking scan, never scans automatically or retries errors. */
int deus_wifi_scan_v0_start(uint32_t now_ms);
/* Call periodically from a future dedicated ESP task; no UART starvation. */
void deus_wifi_scan_v0_poll(uint32_t now_ms);
void deus_wifi_scan_v0_snapshot(deus_wifi_scan_v0_t *out);
#ifdef DEUS_WIFI_WEB_V0_ENABLE
/* Cold-only, single owner. No autonomous RF or STA transition. */
int deus_wifi_scan_v0_ap_start(const uint8_t *,size_t);
int deus_wifi_scan_v0_ap_ready(uint32_t *ipv4);
int deus_wifi_scan_v0_ap_stop(void);
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
/* Explicit handoff after proven AP stop and key clear. One attempt per boot. */
#ifdef DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE
#if !defined(DEUS_WIFI_SERVICE_V3_ENABLE) || !defined(DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE)
#error "V4 requires permanent V3 network owner and untimed V2 setup"
#endif
#if defined(DEUS_WIFI_WEB_LIVE_STA_V5_ENABLE) && !defined(DEUS_WIFI_WEB_EVENT_BARRIER_V4_ENABLE)
#error "V5 requires V4 event barrier"
#endif
/* 1 accepted/complete, 0 waiting (poll only), -1 failed. No retry. */
int deus_wifi_scan_v4_ap_stop_begin(uint32_t now);
int deus_wifi_scan_v4_ap_stop_ready(uint32_t now);
#endif
int deus_wifi_scan_v0_provision_begin(uint32_t now);
int deus_wifi_scan_v0_provision_ready(uint32_t now);
int deus_wifi_scan_v0_provision_stop(void);
int deus_wifi_scan_v0_web_claimed(void);
#endif
#ifdef DEUS_WIFI_WEB_PAIR_V0_ENABLE
int deus_wifi_scan_v0_pair_prepare(uint32_t);
int deus_wifi_scan_v0_pair_ready(uint32_t);
#endif
#endif
#ifdef DEUS_WIFI_RF_TRACE_V1_ENABLE
uint32_t deus_wifi_scan_v0_trace_metrics(void);
#endif
#endif
