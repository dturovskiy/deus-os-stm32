/* SDK integration for optional wifi_lab only. Not part of signed images.
 * SDK calls are made synchronously only in the ESP application task,
 * never by event callback or ISR. Scan itself is nonblocking.
 */
#include "wifi_node_sdk_bridge_v0.h"
#include "wifi_scan_v0.h"
#ifdef DEUS_WIFI_STA_V1_ENABLE
#include "wifi_sta_v1.h"
#endif
#include <string.h>

static int do_start(void *ctx, uint32_t now_ms)
{
    deus_wifi_scan_v0_t snapshot;
    (void)ctx;
    deus_wifi_scan_v0_snapshot(&snapshot);
    if (snapshot.state==DEUS_WIFI_OFF &&
        !deus_wifi_scan_v0_radio_start())
        return 0;
    /* Failed SDK radio setup remains ERROR and cannot be auto retried. */
    return deus_wifi_scan_v0_start(now_ms);
}
static void do_poll(void *ctx, uint32_t now_ms)
{
    (void)ctx;
    deus_wifi_scan_v0_poll(now_ms);
#ifdef DEUS_WIFI_STA_V1_ENABLE
    deus_wifi_sta_v1_poll(now_ms);
#endif
}
static void do_snapshot(void *ctx, deus_wifi_scan_v0_t *out)
{
    (void)ctx;
    if (out) deus_wifi_scan_v0_snapshot(out);
}
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
static int do_open_join(void *ctx, uint32_t gen, uint8_t index,
                        uint32_t now_ms)
{
    deus_wifi_scan_v0_t scan;
    uint8_t length=0u;
    const deus_wifi_ap_v0_t *ap;
    (void)ctx;
    deus_wifi_scan_v0_snapshot(&scan);
    if (scan.state!=DEUS_WIFI_RESULTS || gen==0u ||
        scan.generation!=gen || index>=scan.count) return 0;
    ap=&scan.aps[index];
    /* ESP8266 SDK uses WIFI_AUTH_OPEN=0. Never join a WPA/AP whose
     * passphrase would otherwise be copied into plain CRC-only DNL. */
    if (ap->authmode!=0u)return 0;
    while(length<DEUS_ESP_WIFI_SCAN_SSID_MAX &&
          ap->ssid[length]!=0u)++length;
    if(length==0u)return 0;
    return deus_wifi_sta_v1_connect_private(ap->ssid,length,
                                            (const uint8_t *)0,0u,now_ms);
}
static int do_open_leave(void *ctx)
{
    (void)ctx;
    return deus_wifi_sta_v1_disconnect_private();
}
static void do_sta_snapshot(void *ctx, deus_wifi_sta_snapshot_v1_t *out)
{
    (void)ctx;
    deus_wifi_sta_v1_snapshot(out);
#ifdef DEUS_WIFI_RF_TRACE_V1_ENABLE
    if(out && out->state==DEUS_STA_DISABLED)
        out->last_error=(int32_t)deus_wifi_scan_v0_trace_metrics();
#endif
}
#endif
void deus_wifi_node_sdk_bridge_v0_init(void)
{
    /* No Wi-Fi SDK API runs here; radio starts only at first explicit
     * application-approved SCAN_START (once per power-on init).
     */
    deus_wifi_scan_v0_init();
}
deus_wifi_node_ops_v0_t deus_wifi_node_sdk_bridge_v0_ops(void)
{
    deus_wifi_node_ops_v0_t ops;
    memset(&ops,0,sizeof(ops));
    ops.start_scan=do_start;
    ops.poll=do_poll;
    ops.snapshot=do_snapshot;
#ifdef DEUS_WIFI_STA_OPEN_V1_ENABLE
    ops.open_join=do_open_join;
    ops.open_leave=do_open_leave;
    ops.sta_snapshot=do_sta_snapshot;
#endif
    return ops;
}
