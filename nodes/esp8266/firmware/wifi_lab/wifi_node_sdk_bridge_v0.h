/* SDK v3.4 service adapter for SOURCE-ONLY ESP Wi-Fi candidate.
 * Called only from ESP application task, no credentials/persistence.
 * Not linked into production ESP v2 (firmware/main/component.mk).
 */
#ifndef DEUS_WIFI_NODE_SDK_BRIDGE_V0_H
#define DEUS_WIFI_NODE_SDK_BRIDGE_V0_H
#include "wifi_node_dispatch_v0.h"

/* Initializes in-memory scan state; no SDK radio operations on init. */
void deus_wifi_node_sdk_bridge_v0_init(void);
/* Installs callbacks from existing SDK Wi-Fi scan v0. */
deus_wifi_node_ops_v0_t deus_wifi_node_sdk_bridge_v0_ops(void);
#ifdef DEUS_WIFI_DASHBOARD_V1_ENABLE
#include "web_dashboard_service_v1.h"
/* Startup-only trusted owner configuration, before task creation. No
 * default qualification of SDK raw RNG. Metrics callback supplies current
 * ESP-observed values; lease fields always come from live STA snapshot.
 * The provider must remain valid for the lifetime of the network owner. */
typedef struct {
    void *context;
    int (*qualified)(void *);
    deus_dashboard_rng_v1_t entropy;
    int (*metrics)(void *,deus_dashboard_snapshot_v1_t *);
} deus_wifi_dashboard_provider_v1_t;
int deus_wifi_node_sdk_bridge_dashboard_configure(const deus_wifi_dashboard_provider_v1_t *);
#endif
#endif
