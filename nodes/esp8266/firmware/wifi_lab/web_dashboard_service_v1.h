/* Single network-owner adapter for Dashboard Service Word. Zero-init.
 * Caller supplies the live lease, qualified entropy and fresh KX root.
 * Root custody starts before setup AP and expires independently of RF. */
#ifndef DEUS_WEB_DASHBOARD_SERVICE_V1_H
#define DEUS_WEB_DASHBOARD_SERVICE_V1_H
#include "dashboard_service_word_v1.h"
#include "web_dashboard_enrollment_v1.h"
#define DEUS_DASH_ROOT_TTL_MS 300000u
typedef struct {
    deus_dashboard_enrollment_v1_t enrollment;
    uint8_t root[32],offer[32],message[40];
    uint32_t root_since;
    uint8_t root_ready,count;
} deus_dashboard_service_v1_t;
int deus_dashboard_service_v1_capture(deus_dashboard_service_v1_t *,uint8_t root[32],uint32_t now);
void deus_dashboard_service_v1_revoke(deus_dashboard_service_v1_t *);
void deus_dashboard_service_v1_poll(deus_dashboard_service_v1_t *,const deus_dashboard_snapshot_v1_t *,uint32_t,int);
int deus_dashboard_service_v1_word(deus_dashboard_service_v1_t *,const deus_dashboard_snapshot_v1_t *,
    uint32_t,int,deus_dashboard_rng_v1_t,void *,uint8_t,uint32_t,uint8_t *,uint8_t *,uint32_t *);
#endif
