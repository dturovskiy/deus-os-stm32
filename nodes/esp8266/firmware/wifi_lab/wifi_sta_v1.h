/* ESP01-016 — RAM-only STA/IP state for a FUTURE isolated ESP8266 SDK
 * candidate. Not part of frozen installed ESP v2 or approved scan image.
 * Credentials MUST originate from a separately authenticated local owner
 * channel; plain DNL CRC/session is NOT authorization for passwords.
 * No credential bytes, SSID or password ever enter snapshots/logs/flash.
 * No TCP/UDP sockets or internet claim. All mutating calls application-task
 * only; the common SDK event callback only latches state bits.
 */
#ifndef DEUS_ESP_WIFI_STA_V1_H
#define DEUS_ESP_WIFI_STA_V1_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define DEUS_ESP_WIFI_STA_MAX_SSID 32u
#define DEUS_ESP_WIFI_STA_MAX_PSK 63u
#define DEUS_ESP_WIFI_STA_JOIN_DEADLINE_MS 20000u
typedef enum {
    DEUS_STA_DISABLED=0,
    DEUS_STA_IDLE=1,
    DEUS_STA_CONNECTING=2,
    DEUS_STA_ASSOCIATED=3,
    DEUS_STA_IP_READY=4,
    DEUS_STA_FAILED=5
} deus_wifi_sta_state_v1_t;
typedef struct {
    deus_wifi_sta_state_v1_t state;
    uint32_t generation;
    int32_t last_error;
    uint32_t ipv4;        /* network-order SDK ip4.addr, never credentials */
    uint32_t netmask;
    uint32_t gateway;
    uint32_t started_ms;
} deus_wifi_sta_snapshot_v1_t;
/* Must run once at cold startup, not on every DNL re-HELLO. */
void deus_wifi_sta_v1_init(void);
/* Only called after existing scan SDK confirms WIFI_STORAGE_RAM and STA mode. */
void deus_wifi_sta_v1_radio_ready(void);
/* This is a LOCAL internal API. Never expose directly on untrusted UART/DNL.
 * Password 0B (open), or 8..63B PSK. No embedded NUL supported.
 * No implicit radio init, retries, reconnection or nonvolatile writes. */
int deus_wifi_sta_v1_connect_private(const uint8_t *ssid,uint8_t ssid_len,
    const uint8_t *psk,uint8_t psk_len,uint32_t now_ms);
/* Explicit release clears current SDK RAM configuration. */
int deus_wifi_sta_v1_disconnect_private(void);
void deus_wifi_sta_v1_poll(uint32_t now_ms);
void deus_wifi_sta_v1_on_event(const void *sdk_event);
void deus_wifi_sta_v1_snapshot(deus_wifi_sta_snapshot_v1_t *out);
int deus_wifi_sta_v1_busy(void);
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
/* Owner-only fail-closed status. Does not repeat SDK cleanup or RF actions. */
void deus_wifi_sta_v1_provision_fail(void);
#endif
#ifdef __cplusplus
}
#endif
#endif
