/* ESP network-owner-only TLS 1.2 backend for the read-only dashboard.
 * No RF, UART, credential transport or persistence. The caller admits a
 * per-boot server identity and supplies a qualified cryptographic RNG.
 * The caller must wipe its DER private-key input and never log it. */
#ifndef DEUS_WEB_DASHBOARD_MBEDTLS_V1_H
#define DEUS_WEB_DASHBOARD_MBEDTLS_V1_H
#include "web_dashboard_tls_v1.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#define DEUS_DASH_CERT_DER_MAX 1024u
#define DEUS_DASH_KEY_DER_MAX 256u
typedef int (*deus_dashboard_rng_v1_t)(void *,unsigned char *,size_t);
typedef struct {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_x509_crt certificate;
    mbedtls_pk_context key;
    uint32_t ipv4;
    int listener,client;
    uint8_t initialized,configured,ssl_live,handshake_done;
} deus_dashboard_mbedtls_v1_t;
/* Zero-initialize before first use. No listener before explicit start. */
int deus_dashboard_mbedtls_v1_prepare(deus_dashboard_mbedtls_v1_t *,uint32_t,
    const uint8_t *,size_t,const uint8_t *,size_t,deus_dashboard_rng_v1_t,void *);
deus_dashboard_tls_ops_v1_t deus_dashboard_mbedtls_v1_ops(deus_dashboard_mbedtls_v1_t *);
/* Idempotent release, including preparation without a successful start. */
int deus_dashboard_mbedtls_v1_stop(deus_dashboard_mbedtls_v1_t *);
#endif
